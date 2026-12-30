#pragma once
/// \file Hands.h  Works out which hand of the pianist plays each note.
#include "core/score/Score.h"
#include <unordered_map>

namespace va {

enum class Hand { None, Left, Right };

struct HandMap {
    std::unordered_map<NoteId, Hand> notes;
    /// The tracks that belong to the piano: one shared by both hands, or one for each.
    TrackId rightTrack = 0, leftTrack = 0;
    [[nodiscard]] bool found() const noexcept { return rightTrack != 0; }
    [[nodiscard]] Hand of(NoteId id) const noexcept { const auto it = notes.find(id); return it == notes.end() ? Hand::None : it->second; }
};

/// Uses track names such as "Right hand", then a pair of piano tracks, the higher being the right hand. A single
/// piano track is divided chord by chord, following where each hand was. Other instruments have no hands.
HandMap findHands(const Score& score);

} // namespace va
