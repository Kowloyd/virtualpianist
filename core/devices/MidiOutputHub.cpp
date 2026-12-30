#include "core/devices/MidiOutputHub.h"
#include "core/common/PreciseSleep.h"
#include <algorithm>
#include <chrono>

namespace va {
namespace {
std::size_t messageSize(std::uint8_t status) { const int k = status & 0xF0; return k == 0xC0 || k == 0xD0 ? 2 : 3; }
}

std::int64_t MidiOutputHub::nowNs() noexcept {
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

MidiOutputHub::MidiOutputHub(MidiMonitor& monitor) : monitor_(monitor), thread_([this] { run(); }) {}

MidiOutputHub::~MidiOutputHub() {
    running_ = false;
    thread_.join();
    for (int d = 1; d < kMaxDestinations; ++d) setPort(d, {}, nullptr);
}

void MidiOutputHub::schedule(const TimedMidi& m) noexcept {
    // Losing a message could leave a note hanging, so an overflow makes the thread release everything.
    if (!queue_.push(m)) overflow_.store(true, std::memory_order_release);
}

bool MidiOutputHub::write(Slot& s, std::span<const std::uint8_t> m, std::bitset<16 * 128>& held) {
    if (!s.port || m.empty() || !s.port->send(m)) return false;
    const auto now = nowNs();
    s.activityNs.store(now, std::memory_order_relaxed);
    monitor_.add(MonitorEntry::Kind::Output, s.name, m);
    if (m[0] < 0xF0 && m.size() <= 3) {
        const int kind = m[0] & 0xF0;
        if (m.size() == 3 && (kind == 0x90 || kind == 0x80))
            held.set(static_cast<std::size_t>((m[0] & 0x0F) * 128 + (m[1] & 0x7F)), kind == 0x90 && m[2] > 0);
        Sent sent{now, {}, m.size()};
        std::copy(m.begin(), m.end(), sent.bytes.begin());
        s.recent.push_back(sent);
        while (s.recent.size() > 256 || (!s.recent.empty() && now - s.recent.front().timeNs > kEchoWindowNs)) s.recent.pop_front();
    }
    return true;
}

void MidiOutputHub::release(Slot& s, std::bitset<16 * 128>& held) {
    if (held.none()) return;
    const auto notes = held;
    for (std::size_t i = 0; i < notes.size(); ++i) {
        if (!notes[i]) continue;
        const std::uint8_t off[] = {static_cast<std::uint8_t>(0x80 | (i / 128)), static_cast<std::uint8_t>(i % 128), 64};
        write(s, off, held);
    }
    held.reset();
}

void MidiOutputHub::run() {
    PreciseSleeper sleeper;
    while (running_.load(std::memory_order_acquire)) {
        TimedMidi m;
        while (queue_.pop(m)) {
            if (!valid(m.destination)) continue;
            auto& s = slot(m.destination);
            const std::lock_guard lock(s.mutex);
            m.timeNs += s.offsetNs.load(std::memory_order_relaxed);
            // Order on one device matters more than a fraction of a millisecond.
            if (!s.pending.empty()) m.timeNs = std::max(m.timeNs, s.pending.back().timeNs);
            s.pending.push_back(m);
        }
        const bool overflowed = overflow_.exchange(false, std::memory_order_acq_rel);
        const auto now = nowNs();
        for (int d = 1; d < kMaxDestinations; ++d) {
            auto& s = slot(d);
            const std::lock_guard lock(s.mutex);
            if (overflowed) { s.pending.clear(); release(s, s.planHeld); }
            while (!s.pending.empty() && s.pending.front().timeNs <= now) {
                const auto e = s.pending.front();
                s.pending.pop_front();
                if (e.status == 0) { release(s, s.planHeld); continue; }
                const std::uint8_t bytes[] = {e.status, e.data1, e.data2};
                write(s, std::span(bytes).first(messageSize(e.status)), s.planHeld);
            }
        }
        sleeper.sleepFor(std::chrono::milliseconds(1));
    }
}

void MidiOutputHub::setPort(int d, const std::string& name, std::unique_ptr<MidiOutPort> port) {
    if (!valid(d)) return;
    auto& s = slot(d);
    const std::lock_guard lock(s.mutex);
    release(s, s.planHeld);
    release(s, s.liveHeld);
    s.pending.clear();
    s.recent.clear();
    s.name = name;
    s.port = std::move(port);
}

bool MidiOutputHub::connected(int d) const {
    if (!valid(d)) return false;
    const std::lock_guard lock(slot(d).mutex);
    return slot(d).port != nullptr;
}

void MidiOutputHub::setOffsetMs(int d, double ms) {
    if (valid(d)) slot(d).offsetNs.store(static_cast<std::int64_t>(std::clamp(ms, -500.0, 500.0) * 1e6), std::memory_order_relaxed);
}

bool MidiOutputHub::sendNow(int d, std::span<const std::uint8_t> m) {
    if (!valid(d)) return false;
    const std::lock_guard lock(slot(d).mutex);
    return write(slot(d), m, slot(d).liveHeld);
}

void MidiOutputHub::playTest(int d) {
    if (!valid(d)) return;
    auto& s = slot(d);
    const std::lock_guard lock(s.mutex);
    if (!s.port) return;
    auto t = nowNs() + 20'000'000;
    if (!s.pending.empty()) return; // Do not play into a running performance.
    for (const std::uint8_t pitch : std::initializer_list<std::uint8_t>{60, 64, 67, 72}) {
        s.pending.push_back({t, static_cast<std::uint8_t>(d), 0x90, pitch, 70});
        t += 220'000'000;
        s.pending.push_back({t, static_cast<std::uint8_t>(d), 0x80, pitch, 64});
    }
}

void MidiOutputHub::panic() {
    for (int d = 1; d < kMaxDestinations; ++d) {
        auto& s = slot(d);
        const std::lock_guard lock(s.mutex);
        s.pending.clear();
        if (!s.port) continue;
        release(s, s.planHeld);
        release(s, s.liveHeld);
        for (int ch = 0; ch < 16; ++ch)
            for (const std::uint8_t cc : std::initializer_list<std::uint8_t>{64, 66, 123, 120}) {
                const std::uint8_t m[] = {static_cast<std::uint8_t>(0xB0 | ch), cc, 0};
                write(s, m, s.liveHeld);
            }
    }
}

bool MidiOutputHub::consumeEcho(const std::string& name, std::span<const std::uint8_t> m) {
    const auto now = nowNs();
    for (int d = 1; d < kMaxDestinations; ++d) {
        auto& s = slot(d);
        const std::lock_guard lock(s.mutex);
        if (!s.port || s.name != name) continue;
        const auto it = std::find_if(s.recent.begin(), s.recent.end(), [&](const Sent& e) {
            return now - e.timeNs <= kEchoWindowNs && std::ranges::equal(std::span(e.bytes).first(e.size), m);
        });
        if (it != s.recent.end()) { s.recent.erase(it); return true; }
    }
    return false;
}

} // namespace va
