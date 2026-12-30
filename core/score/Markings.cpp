#include "core/score/Markings.h"
#include "core/score/Hands.h"
#include <algorithm>
#include <cmath>
#include <map>

namespace va {
namespace {

double toScale(double velocity) { const double x = std::clamp(velocity, 1.0, 127.0) / 128.0; return std::log(x / (1.0 - x)); }
std::uint8_t fromScale(double s) { return static_cast<std::uint8_t>(std::clamp(std::lround(128.0 / (1.0 + std::exp(-s))), 1L, 127L)); }
constexpr std::uint8_t bit(Articulation a) { return static_cast<std::uint8_t>(a); }
bool applies(TrackId mark, TrackId track) { return mark == 0 || mark == track; }

} // namespace

const char* dynamicName(DynamicLevel l) noexcept {
    static constexpr const char* names[] = {"ppp", "pp", "p", "mp", "mf", "f", "ff", "fff", "sf"};
    return names[static_cast<std::size_t>(l)];
}
int dynamicVelocity(DynamicLevel l) noexcept {
    static constexpr int v[] = {16, 30, 44, 58, 72, 88, 105, 120, 112};
    return v[static_cast<std::size_t>(l)];
}

void toggleArticulation(Score& score, const std::set<NoteId>& ids, Articulation a) {
    bool all = true;
    for (const auto& t : score.tracks) for (const auto& n : t.notes) if (ids.contains(n.id) && !(n.articulations & bit(a))) all = false;
    std::uint8_t replaced = 0;
    if (a == Articulation::Staccato || a == Articulation::Staccatissimo) replaced = bit(Articulation::Staccato) | bit(Articulation::Staccatissimo);
    if (a == Articulation::Accent || a == Articulation::Marcato) replaced = bit(Articulation::Accent) | bit(Articulation::Marcato);
    for (auto& t : score.tracks)
        for (auto& n : t.notes) {
            if (!ids.contains(n.id)) continue;
            n.articulations = static_cast<std::uint8_t>(n.articulations & ~(replaced | bit(a)));
            if (!all) n.articulations = static_cast<std::uint8_t>(n.articulations | bit(a));
        }
}

void setDynamic(Score& s, Tick tick, TrackId track, DynamicLevel level) {
    std::erase_if(s.dynamics, [&](const DynamicMark& d) { return d.tick == tick && (track == 0 || d.track == 0 || d.track == track); });
    s.dynamics.push_back({tick, track, level});
}

void addHairpin(Score& s, Tick start, Tick end, TrackId track, bool crescendo) {
    if (end <= start) return;
    std::erase_if(s.hairpins, [&](const Hairpin& h) { return h.start < end && start < h.end && (track == 0 || h.track == 0 || h.track == track); });
    s.hairpins.push_back({start, end, track, crescendo});
}

void addSlur(Score& s, NoteId first, NoteId last) {
    if (first == last) return;
    std::erase_if(s.slurs, [&](const Slur& x) { return x.first == first; });
    s.slurs.push_back({first, last});
}

void setTempo(Score& s, Tick tick, double bpm) {
    auto points = s.tempo.points();
    const bool ramp = std::any_of(points.begin(), points.end(), [&](const TempoPoint& p) { return p.tick == tick && p.rampToNext; });
    std::erase_if(points, [&](const TempoPoint& p) { return p.tick == tick; });
    points.push_back({tick, bpm, ramp});
    s.tempo = TempoMap(std::move(points));
}

void addTempoChange(Score& s, Tick start, Tick end, double factor) {
    if (end <= start) return;
    const double before = s.tempo.bpmAt(static_cast<double>(start)), after = s.tempo.bpmAt(static_cast<double>(end));
    auto points = s.tempo.points();
    std::erase_if(points, [&](const TempoPoint& p) { return p.tick >= start && p.tick <= end; });
    // The ramp ends one tick early, so that the return to tempo is a step.
    points.push_back({start, before, true});
    points.push_back({end - 1, before * factor, false});
    points.push_back({end, after, false});
    s.tempo = TempoMap(std::move(points));
}

void removeTempo(Score& s, Tick tick) {
    auto points = s.tempo.points();
    const auto it = std::find_if(points.begin(), points.end(), [&](const TempoPoint& p) { return p.tick == tick; });
    if (it == points.end() || it == points.begin()) return; // There is always a tempo at the start.
    const auto at = it - points.begin();
    if (it->rampToNext) {
        const Tick end = (it + 1)->tick;
        std::erase_if(points, [&](const TempoPoint& p) { return p.tick == tick || p.tick == end || (p.tick == end + 1 && std::abs(p.bpm - points[static_cast<std::size_t>(at)].bpm) < 0.01); });
    } else points.erase(it);
    s.tempo = TempoMap(std::move(points));
}

std::vector<TempoLabel> tempoLabels(const Score& s) {
    std::vector<TempoLabel> out;
    const auto& points = s.tempo.points();
    double shown = 0.0;
    Tick lastAt = -kPpq * 4;
    bool afterRamp = false; // The tempo that follows is always shown, even if it is the old one.
    for (std::size_t i = 0; i < points.size(); ++i) {
        const auto& p = points[i];
        if (p.rampToNext && std::abs(points[i + 1].bpm - p.bpm) > 0.01) {
            if (i == 0) out.push_back({0, 0, p.bpm, TempoLabel::Kind::Metronome}); // The opening tempo is always printed.
            out.push_back({p.tick, points[i + 1].tick, p.bpm, points[i + 1].bpm < p.bpm ? TempoLabel::Kind::Slower : TempoLabel::Kind::Faster});
            continue;
        }
        const bool endsRamp = i > 0 && points[i - 1].rampToNext;
        if (endsRamp && i + 1 < points.size() && points[i + 1].tick == p.tick + 1) { afterRamp = true; continue; } // Only the foot of a ramp.
        if (i > 0 && (std::abs(p.bpm - shown) < 0.03 * shown || p.tick - lastAt < kPpq) && !endsRamp && !afterRamp) continue;
        out.push_back({p.tick, p.tick, p.bpm, TempoLabel::Kind::Metronome});
        afterRamp = false;
        shown = p.bpm;
        lastAt = p.tick;
    }
    return out;
}

MarkedScore applyMarkings(const Score& source) {
    MarkedScore out{source, {}};
    Score& score = out.score;
    const bool anyArticulation = std::any_of(score.tracks.begin(), score.tracks.end(), [](const Track& t) {
        return std::any_of(t.notes.begin(), t.notes.end(), [](const Note& n) { return n.articulations != 0; }); });
    if (source.dynamics.empty() && source.hairpins.empty() && source.slurs.empty() && !anyArticulation) return out;

    for (auto& track : score.tracks) {
        // Levels in force for this track.
        std::vector<DynamicMark> levels;
        std::vector<Tick> sforzandi;
        for (const auto& d : source.dynamics) {
            if (!applies(d.track, track.id)) continue;
            if (d.level == DynamicLevel::Sf) sforzandi.push_back(d.tick); else levels.push_back(d);
        }
        const auto regionOf = [&](Tick t) { return static_cast<std::size_t>(std::upper_bound(levels.begin(), levels.end(), t, [](Tick x, const DynamicMark& d) { return x < d.tick; }) - levels.begin()); };
        std::vector<double> sum(levels.size() + 1, 0.0), count(levels.size() + 1, 0.0);
        for (const auto& n : track.notes) { const auto r = regionOf(n.start); sum[r] += toScale(n.velocity); count[r] += 1.0; }
        const auto levelScale = [&](std::size_t region) { // 0 is the music before the first mark.
            return region > 0 ? toScale(dynamicVelocity(levels[region - 1].level)) : count[0] > 0.0 ? sum[0] / count[0] : toScale(64);
        };
        const auto shiftAt = [&](Tick t) {
            const auto region = regionOf(t);
            double shift = region > 0 && count[region] > 0.0 ? levelScale(region) - sum[region] / count[region] : 0.0;
            for (const auto& h : source.hairpins) {
                if (!applies(h.track, track.id) || t < h.start) continue;
                // A hairpin leads to the next level if one stands at its end; otherwise it moves by about one level and a half.
                const auto next = std::find_if(levels.begin(), levels.end(), [&](const DynamicMark& d) { return d.tick > h.start; });
                const bool leads = next != levels.end() && next->tick <= h.end + kPpq;
                const double full = leads ? toScale(dynamicVelocity(next->level)) - levelScale(regionOf(h.start)) : (h.crescendo ? 0.9 : -0.9);
                if (t < h.end && (!leads || t < next->tick)) shift += full * static_cast<double>(t - h.start) / static_cast<double>(h.end - h.start);
                else if (!leads && regionOf(t) == regionOf(h.start)) shift += full; // Stays until the next mark.
            }
            return shift;
        };
        for (auto& n : track.notes) {
            double level = toScale(n.velocity) + shiftAt(n.start);
            if (std::find(sforzandi.begin(), sforzandi.end(), n.start) != sforzandi.end()) level = std::max(level + 1.1, toScale(dynamicVelocity(DynamicLevel::Sf)) - 0.4);
            const auto has = [&](Articulation a) { return (n.articulations & bit(a)) != 0; };
            if (has(Articulation::Accent)) level += 0.55;
            if (has(Articulation::Marcato)) level += 0.85;
            if (has(Articulation::Tenuto)) level += 0.15;
            n.velocity = fromScale(level);
            double length = 1.0;
            if (has(Articulation::Staccato)) length = has(Articulation::Tenuto) ? 0.75 : 0.5; // Both together: portato.
            else if (has(Articulation::Staccatissimo)) length = 0.25;
            else if (has(Articulation::Marcato)) length = 0.8;
            if (has(Articulation::Fermata)) out.holds.push_back({n.start, n.end()});
            n.duration = std::max<Tick>(kPpq / 16, static_cast<Tick>(static_cast<double>(n.duration) * length));
        }
    }

    // Slurs: each note reaches just into the next one of the same hand.
    const auto hands = source.slurs.empty() ? HandMap{} : findHands(source);
    for (const auto& slur : source.slurs) {
        const Note *first = source.findNote(slur.first), *last = source.findNote(slur.last);
        if (first == nullptr || last == nullptr) continue;
        for (auto& track : score.tracks) {
            if (std::none_of(track.notes.begin(), track.notes.end(), [&](const Note& n) { return n.id == slur.first; })) continue;
            const auto hand = hands.of(slur.first);
            const Tick from = std::min(first->start, last->start), to = std::max(first->start, last->start);
            for (std::size_t i = 0; i < track.notes.size(); ++i) {
                auto& n = track.notes[i];
                if (n.start < from || n.start >= to || hands.of(n.id) != hand || (n.articulations & (bit(Articulation::Staccato) | bit(Articulation::Staccatissimo)))) continue;
                for (std::size_t k = i + 1; k < track.notes.size(); ++k)
                    if (track.notes[k].start > n.start + kPpq / 16 && hands.of(track.notes[k].id) == hand) {
                        n.duration = std::max(n.duration, std::min(track.notes[k].start, to) + kPpq / 24 - n.start);
                        break;
                    }
            }
        }
    }
    std::sort(out.holds.begin(), out.holds.end(), [](const Hold& a, const Hold& b) { return a.start < b.start; });
    std::vector<Hold> merged;
    for (const auto& h : out.holds) if (merged.empty() || h.start >= merged.back().end) merged.push_back(h); else merged.back().end = std::max(merged.back().end, h.end);
    out.holds = std::move(merged);
    return out;
}

} // namespace va
