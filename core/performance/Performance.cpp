#include "core/performance/Performance.h"
#include "core/score/Phrases.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace va {

Performance LiteralPerformer::perform(const PerformanceRequest& request) const {
    Performance p;
    p.notes.reserve(request.score.noteCount());
    for (const auto& t : request.score.tracks)
        for (const auto& n : t.notes) p.notes.push_back({n.id, 0.0, 1.0, n.velocity});
    return p;
}

const std::vector<RulePerformer::Character>& RulePerformer::characters() {
    static const std::vector<Character> all{
        {"temperamental", "Temperamental", 1.5, 1.6, 1.0, 1.0, 1.0}, {"emotional", "Emotional", 1.4, 1.2, 1.3, 1.3, 1.3},
        {"rich", "Rich / Opulent", 1.0, 1.4, 1.4, 1.5, 1.1},         {"subtle", "Subtle", 0.7, 0.6, 1.0, 1.1, 1.3},
        {"restrained", "Restrained", 0.4, 0.6, 0.6, 0.6, 0.8},       {"rational", "Rational / Contemplative", 0.6, 0.9, 0.5, 0.4, 1.3}};
    return all;
}

Performance RulePerformer::perform(const PerformanceRequest& request) const {
    const auto& score = request.score;
    const auto& all = characters();
    const auto chosen = std::find_if(all.begin(), all.end(), [&](const Character& c) { return request.character == c.id; });
    const Character& c = chosen == all.end() ? all[1] : *chosen;
    const auto amount = [&](Tick t) { return request.amount ? std::clamp(request.amount(t), 0.0, 1.0) : 0.0; };

    const auto melody = findMelody(score);
    std::set<NoteId> melodyIds;
    for (const auto& m : melody) melodyIds.insert(m.id);
    auto starts = findPhrases(score);
    const Tick end = score.length();
    if (starts.empty()) starts.push_back(0);
    const auto phraseOf = [&](Tick t) {
        const auto next = std::upper_bound(starts.begin(), starts.end(), t);
        const Tick from = next == starts.begin() ? 0 : *(next - 1), to = next == starts.end() ? std::max(end, from + 1) : *next;
        return std::pair{from, to};
    };
    // 0 at both ends of a phrase, 1 a little after its middle, where phrases tend to peak.
    const auto arch = [&](Tick t) {
        const auto [from, to] = phraseOf(t);
        const double u = std::pow(static_cast<double>(t - from) / static_cast<double>(to - from), 1.2);
        return 4.0 * u * (1.0 - u);
    };

    Performance out;
    // Tempo: flowing in the middle of a phrase, yielding at its ends, broadening before the final bar line.
    const Tick lastBar = score.meter.tickOfBar(score.meter.positionAt(std::max<Tick>(end - 1, 0)).bar);
    const auto rubatoAt = [&](Tick t) {
        double f = 0.11 * c.tempo * (arch(t) - 0.6);
        if (t >= lastBar && end > lastBar) f -= 0.18 * c.tempo * static_cast<double>(t - lastBar) / static_cast<double>(end - lastBar);
        return std::clamp(1.0 + amount(t) * f, 0.5, 1.5);
    };
    for (Tick t = 0; t < end; t += kPpq / 2) out.rubato.push_back({t, rubatoAt(t)});
    out.rubato.push_back({end, rubatoAt(end)});

    // Notes that start together, over all tracks, from the highest down.
    std::map<Tick, std::vector<std::uint8_t>> chords;
    for (const auto& t : score.tracks) if (isAudible(score, t)) for (const auto& n : t.notes) chords[n.start].push_back(n.pitch);
    for (auto& [tick, pitches] : chords) std::sort(pitches.begin(), pitches.end(), std::greater<>());

    for (const auto& t : score.tracks)
        for (const auto& n : t.notes) {
            PerformedNote p{n.id, 0.0, 1.0, n.velocity};
            const double a = amount(n.start);
            if (n.channel != 9 && a > 0.0) {
                const bool lead = melodyIds.contains(n.id);
                const auto [from, to] = phraseOf(n.start);
                double loud = 16.0 * c.dynamics * (arch(n.start) - 0.5);
                loud += c.voicing * (lead ? 7.0 : -5.0);
                const auto at = score.meter.positionAt(n.start);
                if (at.tickInBeat == 0) loud += c.dynamics * (at.beat == 1 ? 3.0 : 0.0);
                else loud -= c.dynamics * 2.0;
                p.velocity = static_cast<std::uint8_t>(std::clamp(std::lround(n.velocity + a * loud), 1L, 127L));
                if (const auto chord = chords.find(n.start); chord != chords.end()) {
                    const auto rank = std::find(chord->second.begin(), chord->second.end(), n.pitch) - chord->second.begin();
                    p.delaySeconds = a * c.spread * 0.007 * static_cast<double>(std::min<std::ptrdiff_t>(rank, 4));
                }
                if (lead) p.durationScale = n.end() >= to - kPpq / 8 ? 1.0 - 0.18 * a * c.articulation : 1.0 + 0.05 * a * c.articulation;
            }
            out.notes.push_back(p);
        }
    return out;
}

} // namespace va
