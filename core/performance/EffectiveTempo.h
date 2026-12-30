#pragma once
/// \file EffectiveTempo.h  Combines the written tempo map with the tempo.scale parameter.
#include "core/automation/AutomationLane.h"
#include "core/score/TempoMap.h"

namespace va {

/// Returns a tempo map for playback. Where tempo and automation both vary, the product is
/// approximated by linear ramps of 1/32 note.
TempoMap buildEffectiveTempo(const TempoMap& written, const AutomationState& automation, const ParameterDescriptor& scale);

} // namespace va
