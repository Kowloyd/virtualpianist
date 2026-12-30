#include "core/audio/OfflineRenderer.h"
#include "core/common/FileIO.h"
#include <algorithm>
#include <cmath>

namespace va {

float RenderedAudio::peak() const noexcept {
    float p = 0.0f;
    for (const auto* side : {&left, &right})
        for (float s : *side) p = std::max(p, std::abs(s));
    return p;
}

Result<RenderedAudio> renderOffline(std::unique_ptr<const PlaybackPlan> plan, std::unique_ptr<Instrument> instrument,
                                    double masterGainDb, int blockSize, double maxTailSeconds) {
    if (!plan || !instrument || blockSize < 1) return Error{"Nothing to render"};
    RenderedAudio audio;
    audio.sampleRate = plan->sampleRate();
    const auto length = plan->lengthSamples();
    if (static_cast<double>(length) > 4.0 * 3600.0 * audio.sampleRate) return Error{"The piece is too long to render (over four hours)"};

    PlaybackEngine engine;
    engine.setInstrument(std::move(instrument));
    engine.setMasterGainDb(masterGainDb);
    engine.prepare(audio.sampleRate, blockSize);
    engine.setPlan(std::move(plan));
    engine.play();

    const auto maximum = length + static_cast<std::int64_t>(maxTailSeconds * audio.sampleRate);
    const auto frames = static_cast<std::size_t>(blockSize);
    std::vector<float> l(frames), r(frames);
    float* channels[] = {l.data(), r.data()};
    audio.left.reserve(static_cast<std::size_t>(maximum) + frames);
    audio.right.reserve(static_cast<std::size_t>(maximum) + frames);
    std::int64_t quiet = 0;
    for (std::int64_t done = 0; done < maximum; done += blockSize) {
        engine.process({channels, 2, 0, blockSize});
        audio.left.insert(audio.left.end(), l.begin(), l.end());
        audio.right.insert(audio.right.end(), r.begin(), r.end());
        quiet = engine.takePeak() < 1e-5f ? quiet + blockSize : 0;
        if (done > length && static_cast<double>(quiet) > 0.25 * audio.sampleRate) break;
    }
    return audio;
}

Status writeWav(const std::filesystem::path& path, const RenderedAudio& audio) {
    const std::uint64_t dataBytes = static_cast<std::uint64_t>(audio.left.size()) * 6;
    if (dataBytes > 0xFFFFFF00u) return Error{"The recording is too large for a WAV file"};
    std::vector<std::uint8_t> out;
    out.reserve(static_cast<std::size_t>(dataBytes) + 44);
    const auto little = [&](std::uint32_t v, int bytes) { for (int i = 0; i < bytes; ++i) out.push_back(static_cast<std::uint8_t>(v >> (8 * i))); };
    const auto text = [&](const char* s) { out.insert(out.end(), s, s + 4); };
    const auto rate = static_cast<std::uint32_t>(std::lround(audio.sampleRate));
    text("RIFF"); little(static_cast<std::uint32_t>(dataBytes + 36), 4); text("WAVE");
    text("fmt "); little(16, 4); little(1, 2); little(2, 2); little(rate, 4); little(rate * 6, 4); little(6, 2); little(24, 2);
    text("data"); little(static_cast<std::uint32_t>(dataBytes), 4);
    for (std::size_t i = 0; i < audio.left.size(); ++i)
        for (float s : {audio.left[i], audio.right[i]})
            little(static_cast<std::uint32_t>(std::lround(std::clamp(static_cast<double>(s), -1.0, 1.0) * 8388607.0)), 3);
    return writeFileAtomically(path, out.data(), out.size());
}

} // namespace va
