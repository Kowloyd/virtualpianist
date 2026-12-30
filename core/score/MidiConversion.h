#pragma once
/// \file MidiConversion.h  Conversion between MIDI file events and the Score model.
#include "core/midi/Smf.h"
#include "core/score/Score.h"

namespace va {

struct MidiImport { Score score; std::vector<std::string> warnings; };

/// Builds a Score, rescaling to kPpq and pairing note-ons with note-offs (first on, first off).
/// Format 0 files are split into one track per channel. Percussion-only tracks are imported muted.
/// Sysex, lyrics and other text are not kept; a warning says so when any were present.
MidiImport scoreFromSmf(const midi::SmfFile& file);

/// Builds a format 1 file at kPpq. Tempo ramps become short steps whose durations match the ramp.
midi::SmfFile smfFromScore(const Score& score);

} // namespace va
