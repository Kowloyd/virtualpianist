#pragma once
/// \file AutomationLane.h  Curves over musical time for any registered parameter.
#include "core/automation/Parameters.h"
#include "core/common/Types.h"
#include <map>
#include <string>
#include <vector>

namespace va {

enum class CurveShape { Step, Linear, Bezier };

/// A breakpoint. The shape and handles describe the curve from this point to the next.
/// Handles are fractions of the segment: x in time (0..1), y between the two values.
struct AutomationPoint {
    Tick tick = 0;
    double value = 0.0;
    CurveShape shape = CurveShape::Linear;
    double x1 = 0.33, y1 = 0.0, x2 = 0.67, y2 = 1.0;
    bool operator==(const AutomationPoint&) const = default;
};

struct AutomationLane {
    std::string parameterId;
    bool enabled = true;
    std::vector<AutomationPoint> points; ///< Sorted by tick, one point per tick.

    /// Inserts a point, replacing any point on the same tick.
    void setPoint(const AutomationPoint& point);
    void removePoint(Tick tick);
    /// Value at a position. Holds the first and last values outside the points; needs at least one point.
    [[nodiscard]] double valueAt(double tick) const noexcept;
    bool operator==(const AutomationLane&) const = default;
};

/// Static values plus lanes. An enabled lane with points overrides the static value.
struct AutomationState {
    std::map<std::string, double> values;
    std::vector<AutomationLane> lanes;

    [[nodiscard]] const AutomationLane* laneFor(std::string_view id) const noexcept;
    AutomationLane& getOrAddLane(const std::string& id);
    /// The value in effect, clamped to the parameter's range.
    [[nodiscard]] double effectiveValue(const ParameterDescriptor& parameter, double tick) const noexcept;
    bool operator==(const AutomationState&) const = default;
};

} // namespace va
