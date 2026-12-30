#include "core/score/Hands.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <optional>

namespace va {
namespace {

double meanPitch(const Track& t) {
    double sum = 0.0;
    for (const auto& n : t.notes) sum += n.pitch;
    return t.notes.empty() ? 0.0 : sum / static_cast<double>(t.notes.size());
}

Hand handFromName(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    const auto has = [&](const char* w) { return name.find(w) != std::string::npos; };
    if (has("right") || has("desna") || has("droite") || has("rechte") || has("destra") || name == "rh" || has("r.h")) return Hand::Right;
    if (has("left") || has("lijeva") || has("leva") || has("gauche") || has("linke") || has("sinistra") || name == "lh" || has("l.h")) return Hand::Left;
    return Hand::None;
}

/// True for General MIDI pianos and for tracks that do not say what they are.
bool maybePiano(const Track& t) {
    if (t.notes.empty() || t.notes.front().channel == 9) return false;
    return std::none_of(t.controls.begin(), t.controls.end(), [](const ControlEvent& c) { return (c.status & 0xF0) == 0xC0 && c.data1 > 7; });
}

void divide(const Track& t, HandMap& map) {
    double left = 48.0, right = 72.0;
    struct Held { Tick end; int pitch; };
    std::vector<Held> heldLeft, heldRight; // A hand holding a note can only reach so far from it.
    for (std::size_t i = 0; i < t.notes.size();) {
        std::size_t end = i;
        while (end < t.notes.size() && t.notes[end].start - t.notes[i].start < kPpq / 16) ++end;
        std::vector<const Note*> chord;
        for (std::size_t k = i; k < end; ++k) chord.push_back(&t.notes[k]);
        std::sort(chord.begin(), chord.end(), [](const Note* a, const Note* b) { return a->pitch < b->pitch; });
        for (auto* held : {&heldLeft, &heldRight}) std::erase_if(*held, [&](const Held& h) { return h.end <= t.notes[i].start + kPpq / 16; });
        std::size_t best = 0;
        double lowest = 1e18;
        for (std::size_t split = 0; split <= chord.size(); ++split) {
            double cost = 0.0;
            for (std::size_t k = 0; k < chord.size(); ++k) cost += std::abs(chord[k]->pitch - (k < split ? left : right));
            const auto span = [&](std::size_t a, std::size_t b, const std::vector<Held>& held) {
                if (b <= a) return 0;
                int low = chord[a]->pitch, high = chord[b - 1]->pitch;
                for (const auto& h : held) { low = std::min(low, h.pitch); high = std::max(high, h.pitch); }
                return high - low;
            };
            for (const int s : {span(0, split, heldLeft), span(split, chord.size(), heldRight)}) if (s > 14) cost += 20.0 * (s - 14); // Beyond a tenth or so.
            // A hand that is holding something prefers to leave new notes to the free one.
            if (split > 0 && !heldLeft.empty() && heldRight.empty()) cost += 8.0;
            if (split < chord.size() && !heldRight.empty() && heldLeft.empty()) cost += 8.0;
            if (cost < lowest) { lowest = cost; best = split; }
        }
        double sumLeft = 0.0, sumRight = 0.0;
        for (std::size_t k = 0; k < chord.size(); ++k) { map.notes[chord[k]->id] = k < best ? Hand::Left : Hand::Right; (k < best ? sumLeft : sumRight) += chord[k]->pitch; (k < best ? heldLeft : heldRight).push_back({chord[k]->end(), chord[k]->pitch}); }
        if (best > 0) left += 0.3 * (std::min(sumLeft / static_cast<double>(best), 66.0) - left);
        if (best < chord.size()) right += 0.3 * (std::max(sumRight / static_cast<double>(chord.size() - best), 54.0) - right);
        i = end;
    }
}

} // namespace

HandMap findHands(const Score& score) {
    HandMap map;
    const Track *left = nullptr, *right = nullptr;
    std::vector<const Track*> pianos;
    for (const auto& t : score.tracks) {
        if (t.notes.empty()) continue;
        const auto named = handFromName(t.name);
        if (named == Hand::Right && right == nullptr) right = &t;
        if (named == Hand::Left && left == nullptr) left = &t;
        if (maybePiano(t)) pianos.push_back(&t);
    }
    if (left == nullptr || right == nullptr) {
        left = right = nullptr;
        if (pianos.size() == 2 && std::abs(meanPitch(*pianos[0]) - meanPitch(*pianos[1])) >= 5.0) {
            const bool first = meanPitch(*pianos[0]) > meanPitch(*pianos[1]);
            right = pianos[first ? 0 : 1];
            left = pianos[first ? 1 : 0];
        } else if (pianos.size() == 1) left = right = pianos[0];
    }
    if (right == nullptr) return map;
    map.rightTrack = right->id;
    map.leftTrack = left->id;
    if (left == right) { divide(*right, map); return map; }
    for (const auto& n : right->notes) map.notes[n.id] = Hand::Right;
    for (const auto& n : left->notes) map.notes[n.id] = Hand::Left;
    return map;
}

} // namespace va
