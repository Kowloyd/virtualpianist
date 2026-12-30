#pragma once
/// \file Phrases.h  A first, simple view of musical structure: the top line and its phrases.
#include "core/score/Score.h"

namespace va {

/// One attack of the highest sounding line.
struct MelodyNote { NoteId id = 0; Tick start = 0, end = 0; std::uint8_t pitch = 0; };

/// True when a track is heard: not muted, and soloed if any track is.
bool isAudible(const Score& score, const Track& track);

/// The highest note at each attack of the highest-lying track. Percussion is ignored.
std::vector<MelodyNote> findMelody(const Score& score);

/// Start ticks of the phrases, in order. A phrase ends after a long note or a rest and lasts 3 to 8 bars.
/// This is a heuristic on the melody; it does not analyse harmony or read slurs yet.
std::vector<Tick> findPhrases(const Score& score);

} // namespace va
