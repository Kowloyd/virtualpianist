#pragma once
/// \file PlaybackPlan.h  A project compiled into a sorted, sample-accurate event list.
#include "core/audio/ExternalMidiSink.h"
#include "core/automation/Parameters.h"
#include "core/performance/Performance.h"
#include "core/projects/Project.h"
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

namespace va {

struct PlanEvent {
    std::int64_t sample = 0;
    std::uint8_t status = 0, data1 = 0, data2 = 0;
    std::uint8_t destination = 0; ///< 0 is the internal instrument; others are external MIDI ports.
};

/// The controller state of all channels of all destinations, used to resume correctly from any position.
struct ControllerSnapshot {
    static constexpr std::array<std::uint8_t, 7> kControllers{1, 7, 10, 11, 64, 66, 67};
    struct Channel {
        std::array<std::uint8_t, 7> cc{0, 100, 64, 127, 0, 0, 0};
        std::uint8_t program = 0, bendLow = 0, bendHigh = 64;
        bool operator==(const Channel&) const = default;
    };
    std::array<Channel, 16 * kMaxDestinations> channels{}; ///< Destination * 16 + channel.
    void apply(const PlanEvent& e) noexcept;
    bool operator==(const ControllerSnapshot&) const = default;
};

/// Marks which controllers a plan uses, so that a digital piano's own settings (its voice, its volume)
/// are left alone unless the score really changes them.
struct TouchedControls {
    static constexpr std::uint16_t kProgram = 1u << 7, kBend = 1u << 8; ///< Bits 0 to 6 follow kControllers.
    std::array<std::uint16_t, 16 * kMaxDestinations> channels{};
    std::uint32_t destinations = 0; ///< One bit per destination with any event.
    void add(const PlanEvent& e) noexcept;
    void merge(const TouchedControls& other) noexcept;
};

/// Turns a device into a destination number; 0 when it cannot be reached (the track is then silent).
using DestinationResolver = std::function<int(const DeviceRef&)>;

/// Immutable once built, so the audio thread can read it without synchronisation.
class PlaybackPlan {
public:
    /// Combines score, interpretation and automation. Runs on the message thread and may allocate.
    static PlaybackPlan compile(const Project& project, const ParameterRegistry& registry,
                                const PerformanceGenerator& performer, double sampleRate,
                                const DestinationResolver& resolve = {});

    [[nodiscard]] const std::vector<PlanEvent>& events() const noexcept { return events_; }
    [[nodiscard]] double sampleRate() const noexcept { return sampleRate_; }
    /// Sample position of the last event.
    [[nodiscard]] std::int64_t lengthSamples() const noexcept { return length_; }
    [[nodiscard]] const TempoMap& tempo() const noexcept { return tempo_; }
    [[nodiscard]] std::int64_t sampleAt(double tick) const noexcept;
    [[nodiscard]] double tickAt(double sample) const noexcept { return tempo_.tickAt(sample / sampleRate_); }
    [[nodiscard]] const TouchedControls& touched() const noexcept { return touched_; }
    /// Index of the first event at or after a sample position.
    [[nodiscard]] std::size_t firstEventAt(std::int64_t sample) const noexcept;
    /// Controller state just before an event. Bounded work: replays at most kCheckpointInterval events.
    [[nodiscard]] ControllerSnapshot controllersBefore(std::size_t eventIndex) const noexcept;
    static constexpr std::size_t kCheckpointInterval = 256;
private:
    std::vector<PlanEvent> events_;
    std::vector<ControllerSnapshot> checkpoints_;
    TouchedControls touched_;
    TempoMap tempo_;
    double sampleRate_ = 48000.0;
    std::int64_t length_ = 0;
};

} // namespace va
