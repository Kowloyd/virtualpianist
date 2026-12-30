#include "core/performance/EffectiveTempo.h"
#include <algorithm>
#include <cmath>

namespace va {

TempoMap buildEffectiveTempo(const TempoMap& written, const AutomationState& automation, const ParameterDescriptor& scale) {
    const auto* lane = automation.laneFor(scale.id);
    if (lane != nullptr && (!lane->enabled || lane->points.empty())) lane = nullptr;
    const auto factor = [&](double t) { return automation.effectiveValue(scale, t); };
    if (lane == nullptr) {
        auto points = written.points();
        for (auto& p : points) p.bpm *= factor(static_cast<double>(p.tick));
        return TempoMap(std::move(points));
    }
    // Between consecutive boundaries both inputs are smooth.
    std::vector<Tick> boundaries;
    for (const auto& p : written.points()) boundaries.push_back(p.tick);
    for (const auto& p : lane->points) boundaries.push_back(std::max<Tick>(p.tick, 0));
    std::sort(boundaries.begin(), boundaries.end());
    boundaries.erase(std::unique(boundaries.begin(), boundaries.end()), boundaries.end());

    std::vector<TempoPoint> out;
    for (std::size_t i = 0; i < boundaries.size(); ++i) {
        const Tick start = boundaries[i];
        const auto at = static_cast<double>(start);
        const auto next = std::upper_bound(lane->points.begin(), lane->points.end(), start,
                                           [](Tick t, const AutomationPoint& p) { return t < p.tick; });
        const bool laneMoves = next != lane->points.begin() && next != lane->points.end() && (next - 1)->shape != CurveShape::Step;
        const auto& wp = written.points();
        const auto w = std::upper_bound(wp.begin(), wp.end(), start, [](Tick t, const TempoPoint& p) { return t < p.tick; });
        const bool tempoMoves = (w - 1)->rampToNext;
        if ((!laneMoves && !tempoMoves) || i + 1 == boundaries.size()) {
            out.push_back({start, written.bpmAt(at) * factor(at), false});
            continue;
        }
        const Tick end = boundaries[i + 1];
        // Values just before `end` approximate the left-hand limit, so a jump there stays a jump.
        const double limit = static_cast<double>(end) - 1e-6;
        for (Tick t = start; t < end; t += kPpq / 8)
            out.push_back({t, written.bpmAt(static_cast<double>(t)) * factor(static_cast<double>(t)), true});
        // The last ramp aims at the next point; if a jump follows, close the ramp one tick earlier.
        const double left = written.bpmAt(limit) * factor(limit);
        const double right = written.bpmAt(static_cast<double>(end)) * factor(static_cast<double>(end));
        if (std::abs(left - right) > 1e-3 && end - 1 > out.back().tick) out.push_back({end - 1, left, false});
        else if (std::abs(left - right) > 1e-3) out.back().rampToNext = false;
    }
    return TempoMap(std::move(out));
}

} // namespace va
