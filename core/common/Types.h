#pragma once
/// \file Types.h  Basic vocabulary types shared by every core subsystem.
#include <cstdint>

namespace va {

/// Position or length in musical time. All core data uses one resolution, kPpq.
using Tick = std::int64_t;

/// Internal resolution in ticks per quarter note. Imported files are rescaled to it.
inline constexpr Tick kPpq = 960;

/// Stable identity of a note inside one score. Never reused, so performance data,
/// selections and annotations can refer to notes without holding indices or pointers.
using NoteId = std::uint32_t;
using TrackId = std::uint32_t;

} // namespace va
