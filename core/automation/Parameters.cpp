#include "core/automation/Parameters.h"
#include <algorithm>
#include <utility>

namespace va {

bool ParameterRegistry::add(ParameterDescriptor d) {
    const bool validRange = d.minimum < d.maximum && d.defaultValue >= d.minimum && d.defaultValue <= d.maximum;
    if (d.id.empty() || !validRange || find(d.id) != nullptr) return false;
    items_.push_back(std::move(d));
    return true;
}

const ParameterDescriptor* ParameterRegistry::find(std::string_view id) const noexcept {
    const auto it = std::find_if(items_.begin(), items_.end(), [&](const auto& d) { return d.id == id; });
    return it == items_.end() ? nullptr : &*it;
}

ParameterRegistry ParameterRegistry::createDefault() {
    ParameterRegistry r;
    r.add({params::kTempoScale, "Tempo", "Tempo & Tempo Automation", "x", 0.25, 2.0, 1.0});
    r.add({params::kDynamicsLevel, "Dynamic level", "Dynamics & Expression", "x", 0.0, 2.0, 1.0});
    r.add({params::kDynamicsRange, "Dynamic range", "Dynamics & Expression", "x", 0.0, 2.0, 1.0});
    r.add({params::kLeftHand, "Left hand", "Voicing & Balance", "x", 0.0, 2.0, 1.0});
    r.add({params::kRightHand, "Right hand", "Voicing & Balance", "x", 0.0, 2.0, 1.0});
    r.add({params::kHumanizeAmount, "Humanize amount", "Humanize & Pianist Personality", "", 0.0, 1.0, 0.6});
    return r;
}

} // namespace va
