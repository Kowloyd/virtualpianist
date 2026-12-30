#pragma once
/// \file TempoMap.h  Conversion between musical time and seconds, and between ticks and bars.
#include "core/common/Types.h"
#include <vector>

namespace va {

/// Tempo from `tick` onwards. With `rampToNext`, BPM moves linearly (in musical time) to the next point.
struct TempoPoint {
    Tick tick = 0;
    double bpm = 120.0;
    bool rampToNext = false;
    bool operator==(const TempoPoint&) const = default;
};

/// Immutable tempo map. Both directions are closed-form, including across ramps, so converting
/// back and forth does not drift. Lookups are O(log n) and do not allocate: safe on the audio thread.
class TempoMap {
public:
    static constexpr double kMinBpm = 1.0, kMaxBpm = 2000.0;
    TempoMap() : TempoMap(std::vector<TempoPoint>{}) {}
    /// Sorts the points, keeps the last of any that share a tick, clamps BPM and ensures a point at 0.
    explicit TempoMap(std::vector<TempoPoint> points);

    [[nodiscard]] double secondsAt(double tick) const noexcept;
    [[nodiscard]] double tickAt(double seconds) const noexcept;
    [[nodiscard]] double bpmAt(double tick) const noexcept;
    [[nodiscard]] const std::vector<TempoPoint>& points() const noexcept { return points_; }
    bool operator==(const TempoMap& o) const { return points_ == o.points_; }
private:
    std::vector<TempoPoint> points_;
    std::vector<double> startSeconds_;
};

struct MeterPoint {
    Tick tick = 0;
    int numerator = 4;
    int denominator = 4;
    bool operator==(const MeterPoint&) const = default;
};

/// One-based bar and beat, plus the offset inside the beat.
struct BarPosition { int bar = 1; int beat = 1; Tick tickInBeat = 0; };

/// Immutable time-signature map. A change always starts a new bar.
class MeterMap {
public:
    MeterMap() : MeterMap(std::vector<MeterPoint>{}) {}
    explicit MeterMap(std::vector<MeterPoint> points);
    [[nodiscard]] BarPosition positionAt(Tick tick) const noexcept;
    /// First tick of a one-based bar number.
    [[nodiscard]] Tick tickOfBar(int bar) const noexcept;
    [[nodiscard]] const MeterPoint& meterAt(Tick tick) const noexcept;
    [[nodiscard]] const std::vector<MeterPoint>& points() const noexcept { return points_; }
    static Tick ticksPerBeat(const MeterPoint& m) noexcept { return kPpq * 4 / m.denominator; }
    static Tick ticksPerBar(const MeterPoint& m) noexcept { return ticksPerBeat(m) * m.numerator; }
    bool operator==(const MeterMap& o) const { return points_ == o.points_; }
private:
    std::vector<MeterPoint> points_;
    std::vector<int> firstBar_;
};

} // namespace va
