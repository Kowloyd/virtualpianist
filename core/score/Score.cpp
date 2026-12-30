#include "core/score/Score.h"
#include <algorithm>
#include <tuple>

namespace va {

Tick Score::length() const noexcept {
    Tick end = 0;
    for (const auto& t : tracks) {
        for (const auto& n : t.notes) end = std::max(end, n.end());
        if (!t.controls.empty()) end = std::max(end, t.controls.back().tick);
    }
    return end;
}

std::size_t Score::noteCount() const noexcept {
    std::size_t count = 0;
    for (const auto& t : tracks) count += t.notes.size();
    return count;
}

const Note* Score::findNote(NoteId id) const noexcept {
    for (const auto& t : tracks)
        for (const auto& n : t.notes)
            if (n.id == id) return &n;
    return nullptr;
}

void Score::sortEvents() {
    for (auto& t : tracks) {
        std::stable_sort(t.notes.begin(), t.notes.end(), [](const Note& a, const Note& b) {
            return std::tie(a.start, a.pitch) < std::tie(b.start, b.pitch);
        });
        std::stable_sort(t.controls.begin(), t.controls.end(),
                         [](const ControlEvent& a, const ControlEvent& b) { return a.tick < b.tick; });
    }
    std::stable_sort(dynamics.begin(), dynamics.end(), [](const DynamicMark& a, const DynamicMark& b) { return a.tick < b.tick; });
    std::stable_sort(hairpins.begin(), hairpins.end(), [](const Hairpin& a, const Hairpin& b) { return a.start < b.start; });
    if (!slurs.empty()) std::erase_if(slurs, [this](const Slur& s) { return findNote(s.first) == nullptr || findNote(s.last) == nullptr; });
}

} // namespace va
