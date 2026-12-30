#pragma once
/// \file RenderedPerformance.h  Score, interpretation and automation combined into exact times.
/// Playback and MIDI export both use this, so what is exported is what was heard.
#include "core/automation/Parameters.h"
#include "core/performance/Performance.h"
#include "core/projects/Project.h"

namespace va {

struct RenderedNote {
    const Note* note = nullptr; ///< Points into the project's score.
    const Track* track = nullptr;
    double onSeconds = 0.0, offSeconds = 0.0;
    std::uint8_t velocity = 80;
};

struct RenderedPerformance {
    TempoMap tempo; ///< Written tempo, tempo automation and rubato together.
    std::vector<RenderedNote> notes; ///< Includes tracks that are not audible.
};

RenderedPerformance renderPerformance(const Project& project, const ParameterRegistry& registry, const PerformanceGenerator& performer);

/// Loudness mapping with two controls. `level` moves everything; `range` widens or narrows contrasts around
/// `centre`. It works on an S-shaped scale, so louder stays louder: contrasts shrink near the limits but
/// never collapse, unlike an offset that runs into 127.
std::uint8_t mapDynamics(std::uint8_t velocity, double level, double range, double centre) noexcept;
/// The loudness contrasts are measured from: the average of the audible notes.
double dynamicCentre(const Score& score);

} // namespace va
