#pragma once
/// \file Smf.h  Standard MIDI File container: parsing and writing, with no musical interpretation.
#include "core/common/Result.h"
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace va::midi {

/// One event with its absolute time in file ticks.
struct SmfEvent {
    std::uint64_t tick = 0;
    /// 0x80..0xEF for channel messages, 0xFF for meta, 0xF0 or 0xF7 for sysex.
    std::uint8_t status = 0;
    /// Meta type; only meaningful when status is 0xFF.
    std::uint8_t metaType = 0;
    /// Data bytes: one or two for channel messages, the payload for meta and sysex.
    std::vector<std::uint8_t> data;
};

struct SmfTrack { std::vector<SmfEvent> events; };

struct SmfFile {
    int format = 1;
    /// Ticks per quarter note, or 0 when the file uses SMPTE time.
    int ticksPerQuarter = 960;
    /// Ticks per second when ticksPerQuarter is 0.
    double smpteTicksPerSecond = 0.0;
    std::vector<SmfTrack> tracks;
    /// Recoverable problems found while parsing.
    std::vector<std::string> warnings;
};

/// Parses format 0 and 1 files. Damaged tracks are kept up to the damage, with a warning.
Result<SmfFile> parseSmf(std::span<const std::uint8_t> bytes);

/// Serialises to bytes. Events must be in time order; End of Track is added.
std::vector<std::uint8_t> writeSmf(const SmfFile& file);

} // namespace va::midi
