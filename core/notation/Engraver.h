#pragma once
/// \file Engraver.h  Turns a Score into a page of notation: a list of shapes that any interface can draw.
///
/// All measurements are in staff spaces, the distance between two staff lines; y grows downwards. Symbols are SMuFL
/// code points, drawn with a music font whose em is four staff spaces.
#include "core/score/Score.h"
#include <set>
#include <string>
#include <vector>

namespace va::notation {

/// What a shape belongs to, for selection.
struct Ref {
    enum class Kind { None, Note, Dynamic, Hairpin, Slur, Tempo } kind = Kind::None;
    std::uint32_t id = 0; ///< Note id, or index in the score's list.
    Tick tick = 0;        ///< For tempo marks.
    bool operator==(const Ref&) const = default;
};

struct Symbol { char32_t code = 0; float x = 0, y = 0, size = 1; Ref ref; };
struct Line { float x1 = 0, y1 = 0, x2 = 0, y2 = 0, width = 0.12f; Ref ref; };
struct Beam { float x1 = 0, y1 = 0, x2 = 0, y2 = 0, thickness = 0.5f; };
/// A tie or slur from end to end, bulging by `height` (negative is upwards).
struct Curve { float x1 = 0, y1 = 0, x2 = 0, y2 = 0, height = 0; Ref ref; };
struct Text { float x = 0, y = 0, size = 2; std::string text; bool italic = false, bold = false; Ref ref; };
struct Box { float x = 0, y = 0, w = 0, h = 0; Ref ref; [[nodiscard]] bool contains(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; } };

struct System {
    float top = 0, bottom = 0;           ///< Of the staves, without margins.
    float left = 0, right = 0;
    int firstBar = 1, lastBar = 1;
    struct Stop { Tick tick = 0; float x = 0; };
    std::vector<Stop> stops;             ///< Ascending; includes the end of the system.
    /// Which hand or part each staff shows, and where it is.
    struct Staff { TrackId track = 0; float y = 0; };
    std::vector<Staff> staves;
};

struct Page {
    float width = 0, height = 0;
    std::vector<System> systems;
    std::vector<Symbol> symbols;
    std::vector<Line> lines;
    std::vector<Beam> beams;
    std::vector<Curve> curves;
    std::vector<Text> texts;
    std::vector<Box> boxes; ///< Later boxes are on top.

    [[nodiscard]] int systemAt(Tick tick) const;
    [[nodiscard]] float xOf(int system, double tick) const;
    [[nodiscard]] Tick tickAt(int system, float x) const;
    [[nodiscard]] Ref hit(float x, float y) const;
};

struct Options {
    float width = 100;
    std::set<TrackId> hidden;
};

/// Lays out the whole score. Uneven playing is rounded to sixteenths, thirty-seconds or triplets for display only;
/// the notes keep their exact times. Piano music gets two staves. Up to two voices per staff are shown.
Page engrave(const Score& score, const Options& options);

/// A note as it is displayed, after rounding. Exposed for testing.
struct Shown { NoteId id = 0; Tick start = 0, end = 0; int voice = 0; std::uint8_t pitch = 60; std::uint8_t articulations = 0; };
/// Rounds the notes of one staff and gives each a voice. Within a voice nothing overlaps.
std::vector<Shown> prepareStaff(const Score& score, const std::vector<const Note*>& notes);
/// Splits a length into printable values, starting at `offset` in a bar. The values add up to `length` exactly.
std::vector<Tick> splitDuration(Tick offset, Tick length, Tick beat);
/// Letter (0 is C) and alteration (-1 flat, 0, +1 sharp) of a pitch in a key.
struct Spelling { int step = 0; int alter = 0; };  ///< `step` counts diatonic steps from C-1.
Spelling spell(int pitch, int fifths, bool minor = false);

} // namespace va::notation
