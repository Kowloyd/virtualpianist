#pragma once
/// \file OfflineRenderer.h  Faster-than-real-time rendering through the same engine as playback.
#include "core/audio/PlaybackEngine.h"
#include "core/common/Result.h"
#include <filesystem>
#include <vector>

namespace va {

struct RenderedAudio {
    double sampleRate = 48000.0;
    std::vector<float> left, right;
    [[nodiscard]] float peak() const noexcept;
};

/// Renders the whole plan plus the decay after it: until the output is silent, at most `maxTailSeconds`.
/// Refuses material longer than four hours.
Result<RenderedAudio> renderOffline(std::unique_ptr<const PlaybackPlan> plan, std::unique_ptr<Instrument> instrument,
                                    double masterGainDb, int blockSize = 512, double maxTailSeconds = 10.0);

/// Writes a 24-bit stereo PCM WAV file. Samples beyond full scale are clipped.
Status writeWav(const std::filesystem::path& path, const RenderedAudio& audio);

} // namespace va
