#pragma once
/// \file MidiDeviceManager.h  Knows every MIDI device, opens the ones in use, and routes keyboard input.
#include "core/common/Result.h"
#include "core/devices/MidiOutputHub.h"
#include "core/events/EventBus.h"
#include <functional>

namespace va {

/// Published when a device appears, disappears, or its settings change.
struct MidiDevicesChanged { bool outputReconnected = false; };

struct InputSettings {
    bool enabled = true;
    std::uint16_t channelMask = 0xFFFF; ///< Bit 0 is channel 1. Other channels are ignored.
    int channel = -1;                   ///< Sends everything on this channel (0 to 15), or -1 to keep it.
    int transpose = 0;
    double velocityScale = 1.0;
    bool playInternal = true;           ///< Sound the internal instrument.
    DeviceRef thru;                     ///< Also send to this output device; empty for none.
    bool operator==(const InputSettings&) const = default;
};

struct OutputSettings {
    bool enabled = false;
    double offsetMs = 0.0;
    bool operator==(const OutputSettings&) const = default;
};

/// Message thread only, apart from the input callbacks it installs.
class MidiDeviceManager {
public:
    using InternalSink = std::function<void(std::uint8_t, std::uint8_t, std::uint8_t, bool playInternal)>;
    /// Called on MIDI input threads with every message a keyboard produces, after filtering.
    MidiDeviceManager(EventBus& bus, std::unique_ptr<MidiBackend> backend, InternalSink sink);
    ~MidiDeviceManager();

    struct InputInfo { DeviceRef device; InputSettings settings; bool connected = false, open = false; std::int64_t lastActivityNs = 0; };
    struct OutputInfo { DeviceRef device; OutputSettings settings; bool connected = false, open = false; std::int64_t lastActivityNs = 0; int destination = 0; };
    [[nodiscard]] std::vector<InputInfo> inputs() const;
    [[nodiscard]] std::vector<OutputInfo> outputs() const;

    /// Compares with the system's device list; opens what is enabled and closes what has gone.
    /// Call at start and whenever the system reports a change.
    void refresh();
    /// Refuses to send a keyboard's notes back to itself.
    Status setInput(const DeviceRef& device, const InputSettings& settings);
    void setOutput(const DeviceRef& device, const OutputSettings& settings);
    /// Removes a device that is not connected.
    void forget(const DeviceRef& device);

    /// Destination number for a device, creating an entry when it is not known yet. A device that is
    /// absent keeps its number, so routing works again when it returns. Returns 0 when all are taken.
    int destinationFor(const DeviceRef& device);
    [[nodiscard]] bool outputReady(const DeviceRef& device) const;

    void panic();
    [[nodiscard]] MidiOutputHub& hub() noexcept { return hub_; }
    [[nodiscard]] MidiMonitor& monitor() noexcept { return monitor_; }

    /// Device settings belong to the computer, not to a project.
    [[nodiscard]] std::string saveSettings() const;
    Status loadSettings(const std::string& json);
private:
    struct Input;
    struct Output { DeviceRef device; OutputSettings settings; bool connected = false, open = false; int destination = 0; };
    void open(Input& input);
    void open(Output& output);
    [[nodiscard]] const Output* findOutput(const DeviceRef& device) const;
    int addOutput(const DeviceRef& device);
    void updateThru();
    EventBus& bus_;
    MidiMonitor monitor_;
    MidiOutputHub hub_;
    std::unique_ptr<MidiBackend> backend_;
    InternalSink sink_;
    std::vector<std::unique_ptr<Input>> inputs_;
    std::vector<Output> outputs_;
};

} // namespace va
