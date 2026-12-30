#pragma once
/// \file MidiPorts.h  The platform boundary for MIDI devices. JUCE, a test double or a native
/// implementation can sit behind it; nothing else in the core knows which.
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace va {

/// Refers to a device in settings and projects. The identifier can change when a device is plugged
/// in again or used on another computer, so the name is stored as well.
struct DeviceRef {
    std::string id, name;
    [[nodiscard]] bool empty() const noexcept { return id.empty() && name.empty(); }
    bool operator==(const DeviceRef&) const = default;
};

/// Finds the best match for `wanted`, or -1. An exact match wins; otherwise the first unclaimed device
/// of that name. An identifier alone is never enough, because systems reuse them.
int findDevice(const DeviceRef& wanted, const std::vector<DeviceRef>& available, const std::vector<bool>& claimed = {});

class MidiOutPort {
public:
    virtual ~MidiOutPort() = default;
    /// Sends one complete message now. Calls are serialised by the owner. Returns false on failure.
    virtual bool send(std::span<const std::uint8_t> message) = 0;
};

class MidiInPort {
public:
    /// Closing must guarantee that no callback is running or will run afterwards.
    virtual ~MidiInPort() = default;
};

/// Receives complete messages, on any thread the platform chooses.
using MidiInputHandler = std::function<void(std::span<const std::uint8_t>)>;

class MidiBackend {
public:
    virtual ~MidiBackend() = default;
    [[nodiscard]] virtual std::vector<DeviceRef> inputs() = 0;
    [[nodiscard]] virtual std::vector<DeviceRef> outputs() = 0;
    /// Return null when the port cannot be opened.
    virtual std::unique_ptr<MidiInPort> openInput(const std::string& id, MidiInputHandler handler) = 0;
    virtual std::unique_ptr<MidiOutPort> openOutput(const std::string& id) = 0;
};

} // namespace va
