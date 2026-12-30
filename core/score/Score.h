#pragma once
/// \file Score.h  The musical content: what is written, never how it is interpreted.
#include "core/common/Types.h"
#include "core/score/TempoMap.h"
#include <cstdint>
#include <string>
#include <vector>

namespace va {

/// Articulation signs, combined as bits in Note::articulations.
enum class Articulation : std::uint8_t { Staccato = 1, Staccatissimo = 2, Tenuto = 4, Accent = 8, Marcato = 16, Fermata = 32 };

enum class DynamicLevel { Ppp, Pp, P, Mp, Mf, F, Ff, Fff, Sf };

/// A dynamic sign. Track 0 means every track.
struct DynamicMark { Tick tick = 0; std::uint32_t track = 0; DynamicLevel level = DynamicLevel::Mf; bool operator==(const DynamicMark&) const = default; };
struct Hairpin { Tick start = 0, end = 0; std::uint32_t track = 0; bool crescendo = true; bool operator==(const Hairpin&) const = default; };
/// A legato slur over the notes of one hand or part.
struct Slur { std::uint32_t first = 0, last = 0; bool operator==(const Slur&) const = default; };

struct Note {
    NoteId id = 0;
    Tick start = 0;
    Tick duration = 0;
    std::uint8_t pitch = 60;
    std::uint8_t velocity = 80;
    std::uint8_t releaseVelocity = 64;
    std::uint8_t channel = 0;
    std::uint8_t articulations = 0;
    [[nodiscard]] Tick end() const noexcept { return start + duration; }
    bool operator==(const Note&) const = default;
};

/// A non-note channel message: controller, program change, pitch bend or pressure.
struct ControlEvent {
    Tick tick = 0;
    std::uint8_t status = 0xB0; ///< Includes the channel in the low nibble.
    std::uint8_t data1 = 0;
    std::uint8_t data2 = 0;
    bool operator==(const ControlEvent&) const = default;
};

struct Track {
    TrackId id = 0;
    std::string name;
    bool muted = false;
    bool solo = false;
    std::vector<Note> notes;            ///< Sorted by start, then pitch.
    std::vector<ControlEvent> controls; ///< Sorted by tick.
    bool operator==(const Track&) const = default;
};

/// Key signature: -7 (flats) to +7 (sharps).
struct KeyPoint { Tick tick = 0; int fifths = 0; bool minor = false; bool operator==(const KeyPoint&) const = default; };
struct Marker { Tick tick = 0; std::string text; bool operator==(const Marker&) const = default; };

struct Score {
    TempoMap tempo;
    MeterMap meter;
    std::vector<KeyPoint> keys;
    std::vector<Marker> markers;
    std::vector<DynamicMark> dynamics;
    std::vector<Hairpin> hairpins;
    std::vector<Slur> slurs;
    std::vector<Track> tracks;
    NoteId nextNoteId = 1;
    TrackId nextTrackId = 1;

    [[nodiscard]] Tick length() const noexcept; ///< End of the last note or controller.
    [[nodiscard]] std::size_t noteCount() const noexcept;
    [[nodiscard]] const Note* findNote(NoteId id) const noexcept;
    /// Restores the ordering guarantees after an edit, and drops slurs whose notes are gone.
    void sortEvents();
    bool operator==(const Score&) const = default;
};

} // namespace va
