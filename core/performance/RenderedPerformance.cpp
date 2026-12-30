#include "core/performance/RenderedPerformance.h"
#include "core/performance/EffectiveTempo.h"
#include "core/score/Phrases.h"
#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace va {
namespace {
double toScale(double velocity) { const double x = std::clamp(velocity, 1.0, 127.0) / 128.0; return std::log(x / (1.0 - x)); }
}

std::uint8_t mapDynamics(std::uint8_t velocity, double level, double range, double centre) noexcept {
    const double c = toScale(centre);
    const double s = c + (toScale(velocity) - c) * range + 1.6 * std::log(std::max(level, 0.02));
    return static_cast<std::uint8_t>(std::clamp(std::lround(128.0 / (1.0 + std::exp(-s))), 1L, 127L));
}

double dynamicCentre(const Score& score) {
    double sum = 0.0;
    std::size_t count = 0;
    for (const auto& t : score.tracks)
        if (isAudible(score, t)) for (const auto& n : t.notes) { sum += n.velocity; ++count; }
    return count > 0 ? sum / static_cast<double>(count) : 64.0;
}

RenderedPerformance renderPerformance(const Project& project, const ParameterRegistry& registry, const PerformanceGenerator& performer) {
    const Score& score = *project.score;
    const auto value = [&](const char* id, double tick, double fallback) {
        const auto* p = registry.find(id);
        return p != nullptr ? project.automation.effectiveValue(*p, tick) : fallback;
    };
    const auto performance = performer.perform({score, [&](Tick t) { return value(params::kHumanizeAmount, static_cast<double>(t), 0.0); }, project.character});

    RenderedPerformance out;
    out.tempo = score.tempo;
    if (const auto* scale = registry.find(params::kTempoScale)) {
        out.tempo = buildEffectiveTempo(score.tempo, project.automation, *scale);
        if (!performance.rubato.empty()) {
            AutomationState rubato;
            auto& lane = rubato.getOrAddLane(scale->id);
            for (const auto& r : performance.rubato) lane.points.push_back({r.tick, r.factor});
            out.tempo = buildEffectiveTempo(out.tempo, rubato, *scale);
        }
    }
    std::unordered_map<NoteId, const PerformedNote*> performed;
    performed.reserve(performance.notes.size());
    for (const auto& p : performance.notes) performed[p.id] = &p;
    const double centre = dynamicCentre(score);
    for (const auto& track : score.tracks)
        for (const auto& n : track.notes) {
            const auto it = performed.find(n.id);
            if (it == performed.end()) continue; // The interpretation leaves this note out.
            const auto& p = *it->second;
            const auto start = static_cast<double>(n.start);
            const double delay = std::max(0.0, p.delaySeconds), on = out.tempo.secondsAt(start) + delay;
            const double off = std::max(on + 0.005, out.tempo.secondsAt(start + static_cast<double>(n.duration) * p.durationScale) + delay);
            out.notes.push_back({&n, &track, on, off, mapDynamics(p.velocity, value(params::kDynamicsLevel, start, 1.0), value(params::kDynamicsRange, start, 1.0), centre)});
        }
    return out;
}

} // namespace va
