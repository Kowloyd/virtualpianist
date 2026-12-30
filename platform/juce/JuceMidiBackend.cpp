#include "platform/juce/JuceMidiBackend.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace va::platform {
namespace {

std::vector<DeviceRef> toRefs(const juce::Array<juce::MidiDeviceInfo>& devices) {
    std::vector<DeviceRef> out;
    for (const auto& d : devices) out.push_back({d.identifier.toStdString(), d.name.toStdString()});
    return out;
}

class InPort final : public MidiInPort, private juce::MidiInputCallback {
public:
    explicit InPort(MidiInputHandler handler) : handler_(std::move(handler)) {}
    ~InPort() override { if (input_) input_->stop(); }
    bool open(const juce::String& id) {
        input_ = juce::MidiInput::openDevice(id, this);
        if (input_) input_->start();
        return input_ != nullptr;
    }
private:
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& m) override {
        handler_({m.getRawData(), static_cast<std::size_t>(m.getRawDataSize())});
    }
    MidiInputHandler handler_;
    std::unique_ptr<juce::MidiInput> input_;
};

class OutPort final : public MidiOutPort {
public:
    explicit OutPort(std::unique_ptr<juce::MidiOutput> output) : output_(std::move(output)) {}
    bool send(std::span<const std::uint8_t> m) override {
        return output_->sendMessageNow(juce::MidiMessage(m.data(), static_cast<int>(m.size())));
    }
private:
    std::unique_ptr<juce::MidiOutput> output_;
};

class Backend final : public MidiBackend {
public:
    std::vector<DeviceRef> inputs() override { return toRefs(juce::MidiInput::getAvailableDevices()); }
    std::vector<DeviceRef> outputs() override { return toRefs(juce::MidiOutput::getAvailableDevices()); }
    std::unique_ptr<MidiInPort> openInput(const std::string& id, MidiInputHandler handler) override {
        auto port = std::make_unique<InPort>(std::move(handler));
        if (!port->open(juce::String::fromUTF8(id.c_str()))) return nullptr;
        return port;
    }
    std::unique_ptr<MidiOutPort> openOutput(const std::string& id) override {
        auto output = juce::MidiOutput::openDevice(juce::String::fromUTF8(id.c_str()));
        if (!output) return nullptr;
        return std::make_unique<OutPort>(std::move(output));
    }
};

} // namespace

std::unique_ptr<MidiBackend> createJuceMidiBackend() { return std::make_unique<Backend>(); }

} // namespace va::platform
