#include "core/devices/MidiDeviceManager.h"
#include "third_party/nlohmann/json.hpp"
#include <algorithm>
#include <cmath>

namespace va {

/// One keyboard. Its callback runs on a MIDI thread; `mutex` guards everything that thread uses.
struct MidiDeviceManager::Input {
    DeviceRef device;
    bool connected = false;
    std::atomic<std::int64_t> activityNs{0};

    std::mutex mutex;
    InputSettings settings;
    int thruDestination = 0;
    /// What each held key was sent as (channel * 128 + pitch), or -1. A note-off always matches its
    /// note-on, even when transposition or channel changed in between.
    std::array<std::int16_t, 16 * 128> held;
    std::array<bool, 16> pedalDown{};
    std::array<std::uint8_t, 16> pedalChannel{};

    std::unique_ptr<MidiInPort> port; ///< Destroyed first, so no callback can outlive the rest.

    Input() { held.fill(-1); }

    void send(MidiDeviceManager& m, std::uint8_t status, std::uint8_t d1, std::uint8_t d2) const {
        if (m.sink_) m.sink_(status, d1, d2, settings.playInternal);
        if (thruDestination > 0) {
            const std::uint8_t bytes[] = {status, d1, d2};
            const int kind = status & 0xF0;
            m.hub_.sendNow(thruDestination, std::span(bytes).first(kind == 0xC0 || kind == 0xD0 ? 2 : 3));
        }
    }
    void noteOff(MidiDeviceManager& m, std::size_t key, std::uint8_t velocity) {
        if (held[key] < 0) return;
        const int as = held[key];
        held[key] = -1;
        send(m, static_cast<std::uint8_t>(0x80 | (as / 128)), static_cast<std::uint8_t>(as % 128), velocity);
    }
    void releaseAll(MidiDeviceManager& m) {
        for (std::size_t k = 0; k < held.size(); ++k) noteOff(m, k, 64);
        for (std::size_t ch = 0; ch < 16; ++ch)
            if (pedalDown[ch]) { pedalDown[ch] = false; send(m, static_cast<std::uint8_t>(0xB0 | pedalChannel[ch]), 64, 0); }
    }
    void receive(MidiDeviceManager& m, std::span<const std::uint8_t> bytes) {
        if (bytes.empty()) return;
        activityNs.store(MidiOutputHub::nowNs(), std::memory_order_relaxed);
        const bool channelMessage = bytes[0] >= 0x80 && bytes[0] < 0xF0 && bytes.size() >= 2 && bytes.size() <= 3;
        if (channelMessage && m.hub_.consumeEcho(device.name, bytes)) { m.monitor_.add(MonitorEntry::Kind::Echo, device.name, bytes); return; }
        m.monitor_.add(MonitorEntry::Kind::Input, device.name, bytes);
        if (!channelMessage) return; // Clock, transport and system exclusive are shown but not acted on yet.

        const std::lock_guard lock(mutex);
        const int kind = bytes[0] & 0xF0, channel = bytes[0] & 0x0F;
        const std::uint8_t d1 = bytes[1] & 0x7F, d2 = bytes.size() > 2 ? static_cast<std::uint8_t>(bytes[2] & 0x7F) : std::uint8_t{0};
        const auto key = static_cast<std::size_t>(channel * 128 + d1);
        if (kind == 0x80 || (kind == 0x90 && d2 == 0)) { noteOff(m, key, kind == 0x80 ? d2 : std::uint8_t{64}); return; }
        if ((settings.channelMask & (1u << channel)) == 0) return;
        const int out = settings.channel >= 0 ? settings.channel : channel;
        if (kind == 0x90 || kind == 0xA0) {
            const int pitch = d1 + settings.transpose;
            if (pitch < 0 || pitch > 127) return;
            if (kind == 0xA0) { send(m, static_cast<std::uint8_t>(0xA0 | out), static_cast<std::uint8_t>(pitch), d2); return; }
            noteOff(m, key, 64);
            const auto velocity = static_cast<std::uint8_t>(std::clamp(std::lround(d2 * settings.velocityScale), 1L, 127L));
            held[key] = static_cast<std::int16_t>(out * 128 + pitch);
            send(m, static_cast<std::uint8_t>(0x90 | out), static_cast<std::uint8_t>(pitch), velocity);
            return;
        }
        if (kind == 0xB0 && d1 == 64) {
            pedalDown[static_cast<std::size_t>(channel)] = d2 > 0;
            pedalChannel[static_cast<std::size_t>(channel)] = static_cast<std::uint8_t>(out);
        }
        send(m, static_cast<std::uint8_t>(kind | out), d1, d2);
    }
};

MidiDeviceManager::MidiDeviceManager(EventBus& bus, std::unique_ptr<MidiBackend> backend, InternalSink sink)
    : bus_(bus), hub_(monitor_), backend_(std::move(backend)), sink_(std::move(sink)) {}

MidiDeviceManager::~MidiDeviceManager() {
    for (auto& i : inputs_) i->port.reset(); // Stop the callbacks before anything they use goes away.
    for (auto& i : inputs_) { const std::lock_guard lock(i->mutex); i->releaseAll(*this); }
}

std::vector<MidiDeviceManager::InputInfo> MidiDeviceManager::inputs() const {
    std::vector<InputInfo> out;
    for (const auto& i : inputs_) {
        const std::lock_guard lock(i->mutex);
        out.push_back({i->device, i->settings, i->connected, i->port != nullptr, i->activityNs.load(std::memory_order_relaxed)});
    }
    return out;
}

std::vector<MidiDeviceManager::OutputInfo> MidiDeviceManager::outputs() const {
    std::vector<OutputInfo> out;
    for (const auto& o : outputs_) out.push_back({o.device, o.settings, o.connected, o.open, hub_.lastActivityNs(o.destination), o.destination});
    return out;
}

void MidiDeviceManager::open(Input& i) {
    const bool wanted = i.connected && i.settings.enabled;
    if (wanted && !i.port) {
        i.port = backend_->openInput(i.device.id, [this, &i](std::span<const std::uint8_t> bytes) { i.receive(*this, bytes); });
    } else if (!wanted && i.port) {
        i.port.reset();
        const std::lock_guard lock(i.mutex);
        i.releaseAll(*this); // The keys may still be down, but their note-offs will never arrive.
    }
}

void MidiDeviceManager::open(Output& o) {
    const bool wanted = o.connected && o.settings.enabled;
    if (wanted && !o.open) {
        auto port = backend_->openOutput(o.device.id);
        o.open = port != nullptr;
        hub_.setPort(o.destination, o.device.name, std::move(port));
    } else if (!wanted && o.open) {
        hub_.setPort(o.destination, o.device.name, nullptr);
        o.open = false;
    }
    hub_.setOffsetMs(o.destination, o.settings.offsetMs);
}

int MidiDeviceManager::addOutput(const DeviceRef& device) {
    std::array<bool, kMaxDestinations> used{};
    for (const auto& o : outputs_) used[static_cast<std::size_t>(o.destination)] = true;
    for (int d = 1; d < kMaxDestinations; ++d)
        if (!used[static_cast<std::size_t>(d)]) { outputs_.push_back({device, {}, false, false, d}); return d; }
    return 0;
}

void MidiDeviceManager::refresh() {
    if (!backend_) return;
    const auto systemInputs = backend_->inputs(), systemOutputs = backend_->outputs();
    bool reconnected = false;

    // Pairs each known device with one in the system. Exact matches go first, so that of two
    // identical pianos each keeps its own settings.
    const auto match = [](const std::vector<DeviceRef>& known, const std::vector<DeviceRef>& system) {
        std::vector<int> result(known.size(), -1);
        std::vector<bool> claimed(system.size());
        for (const bool exact : {true, false})
            for (std::size_t i = 0; i < known.size(); ++i) {
                if (result[i] >= 0) continue;
                const int at = findDevice(known[i], system, claimed);
                if (at < 0 || (exact && system[static_cast<std::size_t>(at)] != known[i])) continue;
                result[i] = at;
                claimed[static_cast<std::size_t>(at)] = true;
            }
        return std::pair{result, claimed};
    };

    std::vector<DeviceRef> known;
    for (const auto& i : inputs_) known.push_back(i->device);
    const auto [inputAt, inputClaimed] = match(known, systemInputs);
    for (std::size_t k = 0; k < inputs_.size(); ++k) {
        auto& i = *inputs_[k];
        const bool present = inputAt[k] >= 0;
        const bool changed = present && systemInputs[static_cast<std::size_t>(inputAt[k])] != i.device;
        if (!present || changed) { i.connected = false; open(i); }
        // The input thread reads the name, so it may only change while the port is closed.
        if (changed) i.device = systemInputs[static_cast<std::size_t>(inputAt[k])];
        if (present) i.connected = true;
    }
    for (std::size_t s = 0; s < systemInputs.size(); ++s)
        if (!inputClaimed[s]) {
            inputs_.push_back(std::make_unique<Input>());
            inputs_.back()->device = systemInputs[s];
            inputs_.back()->connected = true;
        }

    known.clear();
    for (const auto& o : outputs_) known.push_back(o.device);
    const auto [outputAt, outputClaimed] = match(known, systemOutputs);
    for (std::size_t k = 0; k < outputs_.size(); ++k) {
        auto& o = outputs_[k];
        const bool present = outputAt[k] >= 0, wasOpen = o.open;
        if (!present || systemOutputs[static_cast<std::size_t>(outputAt[k])] != o.device) { o.connected = false; open(o); }
        if (present) { o.device = systemOutputs[static_cast<std::size_t>(outputAt[k])]; o.connected = true; }
        open(o);
        reconnected = reconnected || (o.open && !wasOpen);
    }
    for (std::size_t s = 0; s < systemOutputs.size(); ++s)
        if (!outputClaimed[s] && addOutput(systemOutputs[s]) > 0) outputs_.back().connected = true;

    updateThru();
    for (auto& i : inputs_) open(*i); // Last: notes may arrive as soon as a port is open.
    bus_.publish(MidiDevicesChanged{reconnected});
}

void MidiDeviceManager::updateThru() {
    for (auto& i : inputs_) {
        const auto* o = i->settings.thru.empty() ? nullptr : findOutput(i->settings.thru);
        const int destination = o != nullptr ? o->destination : 0;
        const std::lock_guard lock(i->mutex);
        if (destination == i->thruDestination) continue;
        i->releaseAll(*this);
        i->thruDestination = destination;
    }
}

const MidiDeviceManager::Output* MidiDeviceManager::findOutput(const DeviceRef& device) const {
    std::vector<DeviceRef> all;
    for (const auto& o : outputs_) all.push_back(o.device);
    const int at = findDevice(device, all);
    return at < 0 ? nullptr : &outputs_[static_cast<std::size_t>(at)];
}

int MidiDeviceManager::destinationFor(const DeviceRef& device) {
    if (const auto* o = findOutput(device)) return o->destination;
    return addOutput(device);
}

bool MidiDeviceManager::outputReady(const DeviceRef& device) const {
    const auto* o = findOutput(device);
    return o != nullptr && o->open;
}

Status MidiDeviceManager::setInput(const DeviceRef& device, const InputSettings& settings) {
    if (!settings.thru.empty() && settings.thru.name == device.name)
        return Error{"Notes from " + device.name + " cannot be sent back to it: every key would sound twice or loop"};
    const auto it = std::find_if(inputs_.begin(), inputs_.end(), [&](const auto& i) { return i->device == device; });
    if (it == inputs_.end()) return Error{"Unknown device: " + device.name};
    auto& i = **it;
    {
        const std::lock_guard lock(i.mutex);
        if (i.settings.playInternal != settings.playInternal) i.releaseAll(*this);
        i.settings = settings;
        i.settings.transpose = std::clamp(settings.transpose, -48, 48);
        i.settings.velocityScale = std::clamp(settings.velocityScale, 0.1, 4.0);
        i.settings.channel = std::clamp(settings.channel, -1, 15);
    }
    if (!settings.thru.empty()) destinationFor(settings.thru);
    updateThru();
    open(i);
    bus_.publish(MidiDevicesChanged{});
    return okStatus();
}

void MidiDeviceManager::setOutput(const DeviceRef& device, const OutputSettings& settings) {
    const auto it = std::find_if(outputs_.begin(), outputs_.end(), [&](const auto& o) { return o.device == device; });
    if (it == outputs_.end()) return;
    const bool wasOpen = it->open;
    it->settings = settings;
    it->settings.offsetMs = std::clamp(settings.offsetMs, -500.0, 500.0);
    open(*it);
    bus_.publish(MidiDevicesChanged{it->open && !wasOpen});
}

void MidiDeviceManager::forget(const DeviceRef& device) {
    std::erase_if(inputs_, [&](const auto& i) { return i->device == device && !i->connected; });
    std::erase_if(outputs_, [&](const auto& o) { return o.device == device && !o.connected; });
    updateThru();
    bus_.publish(MidiDevicesChanged{true}); // Destination numbers may have moved, so plans must be rebuilt.
}

void MidiDeviceManager::panic() {
    for (auto& i : inputs_) {
        const std::lock_guard lock(i->mutex);
        i->held.fill(-1);
        i->pedalDown.fill(false);
    }
    hub_.panic();
}

namespace {
using nlohmann::json;
json refToJson(const DeviceRef& d) { return {{"id", d.id}, {"name", d.name}}; }
DeviceRef refFromJson(const json& j) { return {j.at("id").get<std::string>(), j.at("name").get<std::string>()}; }
}

std::string MidiDeviceManager::saveSettings() const {
    json j{{"version", 1}, {"inputs", json::array()}, {"outputs", json::array()}};
    for (const auto& i : inputs()) {
        const auto& s = i.settings;
        j["inputs"].push_back({{"device", refToJson(i.device)}, {"enabled", s.enabled}, {"channelMask", s.channelMask}, {"channel", s.channel},
                               {"transpose", s.transpose}, {"velocityScale", s.velocityScale}, {"playInternal", s.playInternal}, {"thru", refToJson(s.thru)}});
    }
    for (const auto& o : outputs_)
        j["outputs"].push_back({{"device", refToJson(o.device)}, {"enabled", o.settings.enabled}, {"offsetMs", o.settings.offsetMs}});
    return j.dump(2, ' ', false, json::error_handler_t::replace);
}

Status MidiDeviceManager::loadSettings(const std::string& text) {
    try {
        const auto j = json::parse(text);
        std::vector<std::pair<DeviceRef, InputSettings>> in;
        std::vector<std::pair<DeviceRef, OutputSettings>> out;
        for (const auto& i : j.at("inputs")) {
            InputSettings s;
            s.enabled = i.at("enabled").get<bool>();
            s.channelMask = i.at("channelMask").get<std::uint16_t>();
            s.channel = std::clamp(i.at("channel").get<int>(), -1, 15);
            s.transpose = std::clamp(i.at("transpose").get<int>(), -48, 48);
            s.velocityScale = std::clamp(i.at("velocityScale").get<double>(), 0.1, 4.0);
            s.playInternal = i.at("playInternal").get<bool>();
            s.thru = refFromJson(i.at("thru"));
            in.emplace_back(refFromJson(i.at("device")), s);
        }
        for (const auto& o : j.at("outputs"))
            out.emplace_back(refFromJson(o.at("device")), OutputSettings{o.at("enabled").get<bool>(), std::clamp(o.at("offsetMs").get<double>(), -500.0, 500.0)});
        // Only now that everything was read: a damaged file changes nothing.
        for (const auto& [device, s] : out) {
            const int d = destinationFor(device);
            for (auto& o : outputs_) if (o.destination == d) { o.settings = s; if (backend_) open(o); }
        }
        for (const auto& [device, s] : in) {
            auto it = std::find_if(inputs_.begin(), inputs_.end(), [&, &ref = device](const auto& i) { return i->device == ref; });
            if (it == inputs_.end()) { inputs_.push_back(std::make_unique<Input>()); it = inputs_.end() - 1; (*it)->device = device; }
            { const std::lock_guard lock((*it)->mutex); (*it)->settings = s; }
            if (backend_) open(**it);
        }
        updateThru();
        return okStatus();
    } catch (const std::exception& e) {
        return Error{std::string("The device settings could not be read: ") + e.what()};
    }
}

} // namespace va
