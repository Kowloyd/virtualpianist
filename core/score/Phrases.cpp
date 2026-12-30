#include "core/score/Phrases.h"
#include <algorithm>

namespace va {

bool isAudible(const Score& score, const Track& track) {
    const bool anySolo = std::any_of(score.tracks.begin(), score.tracks.end(), [](const Track& t) { return t.solo; });
    return !track.muted && (!anySolo || track.solo);
}

std::vector<MelodyNote> findMelody(const Score& score) {
    const Track* best = nullptr;
    double highest = -1.0;
    for (const auto& t : score.tracks) {
        if (t.notes.empty() || t.notes.front().channel == 9) continue;
        double sum = 0.0;
        for (const auto& n : t.notes) sum += n.pitch;
        if (const double mean = sum / static_cast<double>(t.notes.size()); mean > highest) { highest = mean; best = &t; }
    }
    std::vector<MelodyNote> line;
    if (best == nullptr) return line;
    for (const auto& n : best->notes) { // Sorted by start, then pitch: the last one at a tick is the highest.
        if (!line.empty() && line.back().start == n.start) line.back() = {n.id, n.start, n.end(), n.pitch};
        else if (line.empty() || n.start >= line.back().end || n.pitch >= line.back().pitch) line.push_back({n.id, n.start, n.end(), n.pitch});
    }
    return line;
}

std::vector<Tick> findPhrases(const Score& score) {
    const auto line = findMelody(score);
    if (line.empty()) return {};
    std::vector<Tick> gaps;
    for (std::size_t i = 0; i + 1 < line.size(); ++i) gaps.push_back(line[i + 1].start - line[i].start);
    Tick typical = kPpq;
    if (!gaps.empty()) {
        std::nth_element(gaps.begin(), gaps.begin() + static_cast<std::ptrdiff_t>(gaps.size() / 2), gaps.end());
        typical = std::max<Tick>(gaps[gaps.size() / 2], 1);
    }
    std::vector<Tick> starts{line.front().start};
    for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        const Tick next = line[i + 1].start, bar = MeterMap::ticksPerBar(score.meter.meterAt(starts.back()));
        const bool pause = next - line[i].start >= 2 * typical || next - line[i].end >= kPpq;
        if ((pause && next - starts.back() >= 3 * bar) || next - starts.back() >= 8 * bar) starts.push_back(next);
    }
    return starts;
}

} // namespace va
