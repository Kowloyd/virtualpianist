#include "core/score/TempoMap.h"
#include <algorithm>
#include <cmath>

namespace va {
namespace {

/// Sorts by tick and keeps the last-listed point of any that share a tick.
template <typename Point>
void normalise(std::vector<Point>& points) {
    for (auto& p : points) p.tick = std::max<Tick>(p.tick, 0);
    std::stable_sort(points.begin(), points.end(), [](const Point& a, const Point& b) { return a.tick < b.tick; });
    std::vector<Point> unique;
    unique.reserve(points.size() + 1);
    for (const auto& p : points) {
        if (!unique.empty() && unique.back().tick == p.tick) unique.back() = p;
        else unique.push_back(p);
    }
    points = std::move(unique);
}

constexpr double kSecondsPerTickAtOneBpm = 60.0 / static_cast<double>(kPpq);

/// Relative BPM change per tick from point a towards point b (0 when the tempo is constant).
double relativeSlope(const TempoPoint& a, const TempoPoint& b) {
    if (!a.rampToNext) return 0.0;
    return (b.bpm - a.bpm) / (a.bpm * static_cast<double>(b.tick - a.tick));
}

double secondsInto(const TempoPoint& a, double slope, double ticks) {
    const double unit = kSecondsPerTickAtOneBpm / a.bpm;
    return slope == 0.0 ? ticks * unit : unit * std::log1p(slope * ticks) / slope;
}

double ticksInto(const TempoPoint& a, double slope, double seconds) {
    const double unit = kSecondsPerTickAtOneBpm / a.bpm;
    return slope == 0.0 ? seconds / unit : std::expm1(seconds * slope / unit) / slope;
}

} // namespace

TempoMap::TempoMap(std::vector<TempoPoint> points) : points_(std::move(points)) {
    for (auto& p : points_) p.bpm = std::isfinite(p.bpm) ? std::clamp(p.bpm, kMinBpm, kMaxBpm) : 120.0;
    normalise(points_);
    if (points_.empty() || points_.front().tick > 0) points_.insert(points_.begin(), TempoPoint{0, 120.0, false});
    points_.back().rampToNext = false;
    startSeconds_.reserve(points_.size());
    double t = 0.0;
    for (std::size_t i = 0; i < points_.size(); ++i) {
        startSeconds_.push_back(t);
        if (i + 1 < points_.size())
            t += secondsInto(points_[i], relativeSlope(points_[i], points_[i + 1]),
                             static_cast<double>(points_[i + 1].tick - points_[i].tick));
    }
}

double TempoMap::secondsAt(double tick) const noexcept {
    tick = std::max(tick, 0.0);
    const auto next = std::upper_bound(points_.begin(), points_.end(), tick,
                                       [](double t, const TempoPoint& p) { return t < static_cast<double>(p.tick); });
    const auto i = static_cast<std::size_t>(next - points_.begin()) - 1;
    const double slope = next == points_.end() ? 0.0 : relativeSlope(points_[i], *next);
    return startSeconds_[i] + secondsInto(points_[i], slope, tick - static_cast<double>(points_[i].tick));
}

double TempoMap::tickAt(double seconds) const noexcept {
    seconds = std::max(seconds, 0.0);
    const auto next = std::upper_bound(startSeconds_.begin(), startSeconds_.end(), seconds);
    const auto i = static_cast<std::size_t>(next - startSeconds_.begin()) - 1;
    const double slope = i + 1 < points_.size() ? relativeSlope(points_[i], points_[i + 1]) : 0.0;
    return static_cast<double>(points_[i].tick) + ticksInto(points_[i], slope, seconds - startSeconds_[i]);
}

double TempoMap::bpmAt(double tick) const noexcept {
    tick = std::max(tick, 0.0);
    const auto next = std::upper_bound(points_.begin(), points_.end(), tick,
                                       [](double t, const TempoPoint& p) { return t < static_cast<double>(p.tick); });
    const auto& a = *(next - 1);
    const double slope = next == points_.end() ? 0.0 : relativeSlope(a, *next);
    return a.bpm * (1.0 + slope * (tick - static_cast<double>(a.tick)));
}

MeterMap::MeterMap(std::vector<MeterPoint> points) : points_(std::move(points)) {
    std::erase_if(points_, [](const MeterPoint& m) {
        const bool powerOfTwo = m.denominator > 0 && (m.denominator & (m.denominator - 1)) == 0;
        return m.numerator < 1 || m.numerator > 255 || !powerOfTwo || m.denominator > 128;
    });
    normalise(points_);
    if (points_.empty() || points_.front().tick > 0) points_.insert(points_.begin(), MeterPoint{});
    int bar = 1;
    for (std::size_t i = 0; i < points_.size(); ++i) {
        firstBar_.push_back(bar);
        if (i + 1 < points_.size()) {
            const Tick span = points_[i + 1].tick - points_[i].tick;
            const Tick perBar = ticksPerBar(points_[i]);
            bar += static_cast<int>((span + perBar - 1) / perBar); // An incomplete bar still counts.
        }
    }
}

const MeterPoint& MeterMap::meterAt(Tick tick) const noexcept {
    const auto next = std::upper_bound(points_.begin(), points_.end(), std::max<Tick>(tick, 0),
                                       [](Tick t, const MeterPoint& p) { return t < p.tick; });
    return *(next - 1);
}

BarPosition MeterMap::positionAt(Tick tick) const noexcept {
    tick = std::max<Tick>(tick, 0);
    const auto& m = meterAt(tick);
    const auto i = static_cast<std::size_t>(&m - points_.data());
    const Tick into = tick - m.tick, perBar = ticksPerBar(m), perBeat = ticksPerBeat(m);
    const Tick inBar = into % perBar;
    return {firstBar_[i] + static_cast<int>(into / perBar), static_cast<int>(inBar / perBeat) + 1, inBar % perBeat};
}

Tick MeterMap::tickOfBar(int bar) const noexcept {
    bar = std::max(bar, 1);
    const auto next = std::upper_bound(firstBar_.begin(), firstBar_.end(), bar);
    const auto i = static_cast<std::size_t>(next - firstBar_.begin()) - 1;
    return points_[i].tick + static_cast<Tick>(bar - firstBar_[i]) * ticksPerBar(points_[i]);
}

} // namespace va
