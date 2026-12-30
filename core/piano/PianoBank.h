#pragma once
/// \file PianoBank.h  The recordings of one piano, decoded into memory. Read-only once loaded.
#include "core/common/Result.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace va {

/// 48 kHz 16-bit stereo, interleaved.
struct PianoSample {
    std::vector<std::int16_t> data;
    [[nodiscard]] int frames() const noexcept { return static_cast<int>(data.size() / 2); }
};

struct PianoLayer {
    PianoSample sample;
    float level = 0, target = 0;            ///< Measured loudness, and the evened-out loudness, in dB.
    float bright = 0, targetBright = 0;     ///< Energy above the split (2 kHz, or 3 x the fundamental) relative to below, in dB.
};

struct PianoBank {
    static constexpr double kSampleRate = 48000.0;
    std::string name, credit;
    std::vector<int> velocities;            ///< One per layer, ascending.
    struct Zone { int key = 60; std::vector<PianoLayer> layers; };
    std::vector<Zone> zones;                ///< Ascending by key.
    std::vector<PianoSample> releases;      ///< One per key from 21.
    std::vector<PianoSample> pedalDown, pedalUp;

    [[nodiscard]] std::size_t bytes() const noexcept;
    /// Loads piano.json and its FLAC files, using several threads. Takes a second or so; never call on the audio thread.
    static Result<std::shared_ptr<const PianoBank>> load(const std::filesystem::path& folder);
};

} // namespace va
