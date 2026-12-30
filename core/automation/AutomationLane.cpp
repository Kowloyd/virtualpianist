#include "core/automation/AutomationLane.h"
#include <algorithm>

namespace va {
namespace {
double cubic(double a, double b, double t) { // Bezier through 0 and 1 with inner control values a and b.
    const double u = 1.0 - t;
    return 3.0 * u * u * t * a + 3.0 * u * t * t * b + t * t * t;
}
} // namespace

void AutomationLane::setPoint(const AutomationPoint& point) {
    const auto it = std::lower_bound(points.begin(), points.end(), point.tick,
                                     [](const AutomationPoint& p, Tick t) { return p.tick < t; });
    if (it != points.end() && it->tick == point.tick) *it = point;
    else points.insert(it, point);
}

void AutomationLane::removePoint(Tick tick) {
    std::erase_if(points, [tick](const AutomationPoint& p) { return p.tick == tick; });
}

double AutomationLane::valueAt(double tick) const noexcept {
    if (points.empty()) return 0.0;
    const auto next = std::upper_bound(points.begin(), points.end(), tick,
                                       [](double t, const AutomationPoint& p) { return t < static_cast<double>(p.tick); });
    if (next == points.begin()) return points.front().value;
    const auto& a = *(next - 1);
    if (next == points.end() || a.shape == CurveShape::Step) return a.value;
    double x = (tick - static_cast<double>(a.tick)) / static_cast<double>(next->tick - a.tick);
    if (a.shape == CurveShape::Bezier) {
        // With x handles inside 0..1 the curve is monotone in time, so bisection always converges.
        const double x1 = std::clamp(a.x1, 0.0, 1.0), x2 = std::clamp(a.x2, 0.0, 1.0);
        double lo = 0.0, hi = 1.0;
        for (int i = 0; i < 40; ++i) {
            const double mid = 0.5 * (lo + hi);
            (cubic(x1, x2, mid) < x ? lo : hi) = mid;
        }
        x = cubic(a.y1, a.y2, 0.5 * (lo + hi));
    }
    return a.value + (next->value - a.value) * x;
}

const AutomationLane* AutomationState::laneFor(std::string_view id) const noexcept {
    const auto it = std::find_if(lanes.begin(), lanes.end(), [&](const auto& l) { return l.parameterId == id; });
    return it == lanes.end() ? nullptr : &*it;
}

AutomationLane& AutomationState::getOrAddLane(const std::string& id) {
    const auto it = std::find_if(lanes.begin(), lanes.end(), [&](const auto& l) { return l.parameterId == id; });
    if (it != lanes.end()) return *it;
    lanes.push_back({id, true, {}});
    return lanes.back();
}

double AutomationState::effectiveValue(const ParameterDescriptor& p, double tick) const noexcept {
    double value = p.defaultValue;
    const auto* lane = laneFor(p.id);
    if (lane != nullptr && lane->enabled && !lane->points.empty()) value = lane->valueAt(tick);
    else if (const auto it = values.find(p.id); it != values.end()) value = it->second;
    return std::clamp(value, p.minimum, p.maximum);
}

} // namespace va
