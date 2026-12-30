#include "core/performance/RenderedPerformance.h"
#include "core/performance/EffectiveTempo.h"
#include "core/score/Hands.h"
#include "core/score/Markings.h"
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
    // First the markings the composer or the user wrote, then the interpretation, then the controls.
    const auto marked = applyMarkings(score);
    const auto performance = performer.perform({marked.score, [&](Tick t) { return value(params::kHumanizeAmount, static_cast<double>(t), 0.0); }, project.character});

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
        if (!marked.holds.empty()) {
            AutomationState holds;
            auto& lane = holds.getOrAddLane(scale->id);
            lane.setPoint({0, 1.0, CurveShape::Step});
            for (const auto& h : marked.holds) { lane.setPoint({h.start, 0.5, CurveShape::Step}); lane.setPoint({h.end, 1.0, CurveShape::Step}); }
            out.tempo = buildEffectiveTempo(out.tempo, holds, *scale);
        }
    }
    std::unordered_map<NoteId, const PerformedNote*> performed;
    performed.reserve(performance.notes.size());
    for (const auto& p : performance.notes) performed[p.id] = &p;
    const double centre = dynamicCentre(marked.score);
    const auto hands = findHands(score);
    for (std::size_t ti = 0; ti < score.tracks.size(); ++ti) {
        const auto& track = score.tracks[ti];
        for (std::size_t ni = 0; ni < track.notes.size(); ++ni) {
            const auto& n = track.notes[ni];
            const Tick duration = marked.score.tracks[ti].notes[ni].duration;
            const auto it = performed.find(n.id);
            if (it == performed.end()) continue; // The interpretation leaves this note out.
            const auto& p = *it->second;
            const auto start = static_cast<double>(n.start);
            const double delay = std::max(0.0, p.delaySeconds), on = out.tempo.secondsAt(start) + delay;
            const double off = std::max(on + 0.005, out.tempo.secondsAt(start + static_cast<double>(duration) * p.durationScale) + delay);
            const auto hand = hands.of(n.id);
            const double balance = hand == Hand::Left ? value(params::kLeftHand, start, 1.0) : hand == Hand::Right ? value(params::kRightHand, start, 1.0) : 1.0;
            out.notes.push_back({&n, &track, on, off, mapDynamics(p.velocity, value(params::kDynamicsLevel, start, 1.0) * balance, value(params::kDynamicsRange, start, 1.0), centre)});
        }
    }
    return out;
}

} // namespace va
