#pragma once
/// \file ExternalMidiSink.h  How the audio thread hands MIDI to external instruments.
#include <cstdint>

namespace va {

/// Destination 0 is the internal instrument; 1 and up are external MIDI ports.
/// Each destination has its own 16 channels, so an ensemble is not limited to 16 parts.
inline constexpr int kMaxDestinations = 32;

/// A message with the moment it should leave the computer (steady clock, nanoseconds).
/// Status 0 is a marker: release every note the playback started on this destination.
struct TimedMidi {
    std::int64_t timeNs = 0;
    std::uint8_t destination = 0, status = 0, data1 = 0, data2 = 0;
};

class ExternalMidiSink {
public:
    virtual ~ExternalMidiSink() = default;
    /// Audio thread. Must not allocate, lock or block.
    virtual void schedule(const TimedMidi& message) noexcept = 0;
};

} // namespace va
