#pragma once
/// \file Markings.h  Dynamics, articulation and tempo written into the score, and what they do to the sound.
#include "core/score/Score.h"
#include <set>
#include <string>
#include <vector>

namespace va {

const char* dynamicName(DynamicLevel level) noexcept;
/// The loudness a dynamic stands for, as a MIDI velocity.
int dynamicVelocity(DynamicLevel level) noexcept;

/// \name Editing. Each function keeps the score consistent.
/// @{
/// Adds the articulation to all notes, or removes it when all have it. Conflicting ones are replaced.
void toggleArticulation(Score& score, const std::set<NoteId>& notes, Articulation a);
void setDynamic(Score& score, Tick tick, TrackId track, DynamicLevel level);
/// Replaces hairpins it overlaps in the same track.
void addHairpin(Score& score, Tick start, Tick end, TrackId track, bool crescendo);
void addSlur(Score& score, NoteId first, NoteId last);
/// A new tempo from here on.
void setTempo(Score& score, Tick tick, double bpm);
/// Gradual change between two places. Afterwards the earlier tempo returns.
void addTempoChange(Score& score, Tick start, Tick end, double factor);
/// Removes a tempo mark; for a gradual change, all of it.
void removeTempo(Score& score, Tick tick);
/// @}

/// A tempo indication as printed.
struct TempoLabel { Tick tick = 0, end = 0; double bpm = 0.0; enum class Kind { Metronome, Slower, Faster } kind = Kind::Metronome; };
/// Labels for the tempo map. Tiny changes, as in recorded performances, are left out.
std::vector<TempoLabel> tempoLabels(const Score& score);

/// A place where time is held.
struct Hold { Tick start = 0, end = 0; };
struct MarkedScore { Score score; std::vector<Hold> holds; };
/// The score with its markings turned into velocities and note lengths. Notes keep their order and identity.
/// Without markings nothing changes. A dynamic moves the average of the notes it covers to its own level and
/// keeps the differences between them.
MarkedScore applyMarkings(const Score& score);

} // namespace va
