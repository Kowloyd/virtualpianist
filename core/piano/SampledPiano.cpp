#include "core/piano/SampledPiano.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace va {
namespace {
float fromDb(float db) { return std::pow(10.0f, db * 0.05f); }
constexpr float kOutputGain = 0.75f; ///< Brings the quiet recordings to a normal level with headroom for chords.
constexpr int kLastDampedKey = 88;  ///< The shortest strings have no dampers.
}

SampledPiano::SampledPiano(std::shared_ptr<const PianoBank> bank, std::shared_ptr<PianoControls> controls)
    : bank_(std::move(bank)), controls_(std::move(controls)) {}

float SampledPiano::damperLift(int pedal) noexcept {
    // The first part of the pedal's travel is play; near the top the felt has left the strings.
    return std::clamp((static_cast<float>(pedal) - 25.0f) / 60.0f, 0.0f, 1.0f);
}

void SampledPiano::prepare(double sampleRate, int) {
    sampleRate_ = sampleRate;
    const auto perSample = [&](double seconds) { return static_cast<float>(std::exp(-1.0 / (seconds * sampleRate))); };
    for (int k = 0; k < 128; ++k) // Heavy bass strings take longer to stop.
        damping_[static_cast<std::size_t>(k)] = k > kLastDampedKey ? 1.0f : perSample(0.045 + 0.11 * std::exp2(-(std::max(k, 21) - 21) / 24.0));
    quickFade_ = perSample(0.006);
    for (int k = 0; k < kKeys; ++k)
        for (int p = 0; p < 2; ++p) {
            const double f = 440.0 * std::exp2((k + kFirstKey - 69) / 12.0) * (p + 1), w = 2.0 * std::numbers::pi * f / sampleRate;
            const double ring = 3.5 * std::exp2(-k / 30.0) / (1 + 0.5 * p);
            auto& s = strings_[static_cast<std::size_t>(k)][static_cast<std::size_t>(p)];
            s = {};
            if (f < 0.4 * sampleRate) { s.c = static_cast<float>(std::cos(w)); s.s = static_cast<float>(std::sin(w)); s.free = perSample(ring); s.damped = perSample(0.05); }
        }
    // Mutually prime delays give a smooth decay without a metallic ring.
    static constexpr double times[8] = {0.0297, 0.0371, 0.0411, 0.0437, 0.0533, 0.0599, 0.0671, 0.0739};
    for (std::size_t d = 0; d < 8; ++d) {
        delays_[d].assign(static_cast<std::size_t>(times[d] * sampleRate) | 1u, 0.0f);
        delayFeedback_[d] = static_cast<float>(std::pow(10.0, -3.0 * times[d] / 1.3)); // 1.3 s to fall by 60 dB.
    }
    delayAt_.fill(0);
    delayFilter_.fill(0.0f);
    voices_.fill({});
    channels_.fill({});
    releaseLevel_.fill(0.0f);
    roomLevel_ = controls_->room.load();
    resonanceLevel_ = controls_->resonance.load();
    clock_ = 0;
}

int SampledPiano::activeVoices() const noexcept {
    return static_cast<int>(std::count_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.sample != nullptr; }));
}

float SampledPiano::lift(const Voice& v) const noexcept {
    if (v.keyDown || v.held || v.key > kLastDampedKey) return 1.0f;
    return damperLift(channels_[v.channel].sustain);
}

SampledPiano::Voice& SampledPiano::allocate() noexcept {
    Voice* best = &voices_[0];
    const auto cost = [&](const Voice& v) {
        if (v.sample == nullptr) return -1.0f;
        const float level = v.gain * v.envelope * v.fade * (v.keyDown ? 4.0f : 1.0f);
        return level / (1.0f + static_cast<float>(v.position) / 48000.0f); // Old notes have decayed inside the recording.
    };
    float lowest = cost(*best);
    for (auto& v : voices_) if (const float c = cost(v); c < lowest) { lowest = c; best = &v; }
    *best = {};
    best->age = ++clock_;
    return *best;
}

void SampledPiano::noteOn(int channel, int key, int velocity) noexcept {
    // Striking a string that still sounds stops most of the old vibration.
    for (auto& v : voices_)
        if (v.sample != nullptr && !v.isNoise && v.key == key && v.fade >= 1.0f) { v.keyDown = v.held = false; v.fade = 0.9999f; }

    const auto& zones = bank_->zones;
    const auto* zone = &zones[0];
    for (const auto& z : zones) if (std::abs(z.key - key) < std::abs(zone->key - key)) zone = &z;
    const auto& steps = bank_->velocities;
    const auto upper = static_cast<std::size_t>(std::min(std::lower_bound(steps.begin(), steps.end(), velocity) - steps.begin(), static_cast<std::ptrdiff_t>(steps.size()) - 1));
    const auto& layer = zone->layers[upper];
    const bool soft = channels_[static_cast<std::size_t>(channel)].soft;
    float level = layer.target, bright = layer.targetBright;
    if (upper > 0) {
        const auto& below = zone->layers[upper - 1];
        const float t = static_cast<float>(steps[upper] - velocity) / static_cast<float>(steps[upper] - steps[upper - 1]);
        level += (below.target - level) * t;
        bright += (below.targetBright - bright) * t;
    } else {
        level -= 0.6f * static_cast<float>(steps[0] - velocity); // Fades towards silence below the softest recording.
        bright -= 0.4f * static_cast<float>(steps[0] - velocity);
    }
    bright += 12.0f * (controls_->brightness.load(std::memory_order_relaxed) - 0.5f);
    if (soft) { level -= 2.5f; bright -= 4.0f; }
    auto& v = allocate();
    v.sample = &layer.sample;
    v.keyDown = true;
    v.channel = static_cast<std::uint8_t>(channel);
    v.key = static_cast<std::uint8_t>(key);
    v.step = std::exp2((key - zone->key) / 12.0) * PianoBank::kSampleRate / sampleRate_;
    v.gain = kOutputGain * fromDb(level - layer.level) / 32768.0f;
    const double split = std::max(2000.0, 3.0 * 440.0 * std::exp2((zone->key - 69) / 12.0));
    v.split = static_cast<float>(1.0 - std::exp(-2.0 * std::numbers::pi * split / sampleRate_));
    v.high = fromDb(std::clamp(bright - layer.bright, -18.0f, 6.0f));
    releaseLevel_[static_cast<std::size_t>(key)] = static_cast<float>(velocity) / 127.0f;
}

void SampledPiano::playNoise(const PianoSample& sample, int channel, float gain) noexcept {
    if (gain <= 0.0f) return;
    auto& v = allocate();
    v.sample = &sample;
    v.isNoise = v.keyDown = true;
    v.channel = static_cast<std::uint8_t>(channel);
    v.step = PianoBank::kSampleRate / sampleRate_;
    v.gain = kOutputGain * gain / 32768.0f;
}

void SampledPiano::noteOff(int channel, int key, int) noexcept {
    bool found = false;
    for (auto& v : voices_)
        if (v.sample != nullptr && !v.isNoise && v.keyDown && v.channel == channel && v.key == key) { v.keyDown = false; found = true; }
    const int index = key - kFirstKey;
    if (!found || index < 0 || index >= static_cast<int>(bank_->releases.size())) return;
    const float strength = releaseLevel_[static_cast<std::size_t>(key)];
    playNoise(bank_->releases[static_cast<std::size_t>(index)], channel, 2.0f * controls_->mechanics.load(std::memory_order_relaxed) * fromDb(-37.0f) * (0.3f + 0.7f * strength));
}

void SampledPiano::handle(const BlockEvent& e) noexcept {
    const int kind = e.status & 0xF0, ch = e.status & 0x0F;
    auto& channel = channels_[static_cast<std::size_t>(ch)];
    if (kind == 0x90 && e.data2 > 0) { noteOn(ch, e.data1, e.data2); return; }
    if (kind == 0x80 || kind == 0x90) { noteOff(ch, e.data1, e.data2); return; }
    if (kind != 0xB0) return;
    if (e.data1 == 64) {
        const bool before = damperLift(channel.sustain) > 0.5f, now = damperLift(e.data2) > 0.5f;
        channel.sustain = e.data2;
        const auto& noises = now ? bank_->pedalDown : bank_->pedalUp;
        if (before != now && !noises.empty())
            playNoise(noises[static_cast<std::size_t>(++noiseTurn_) % noises.size()], ch, 2.0f * controls_->mechanics.load(std::memory_order_relaxed) * fromDb(-26.0f));
    } else if (e.data1 == 66) {
        const bool down = e.data2 >= 64;
        if (down && !channel.sostenuto) { for (auto& v : voices_) if (v.sample != nullptr && v.keyDown && v.channel == ch) v.held = true; }
        if (!down) { for (auto& v : voices_) if (v.channel == ch) v.held = false; }
        channel.sostenuto = down;
    } else if (e.data1 == 67) {
        channel.soft = e.data2 >= 64;
    } else if (e.data1 == 123) {
        for (auto& v : voices_) if (!v.isNoise && v.channel == ch) v.keyDown = false;
    } else if (e.data1 == 120) {
        channel = {};
        for (auto& v : voices_) if (v.channel == ch) { v.keyDown = v.held = false; v.fade = std::min(v.fade, 0.9999f); }
        for (auto& s : strings_) for (auto& p : s) p.re = p.im = 0.0f;
    }
}

void SampledPiano::process(const AudioBlock& block, std::span<const BlockEvent> events) noexcept {
    int from = 0;
    for (const auto& e : events) {
        const int to = std::clamp(e.frame, from, block.numFrames);
        render(block, from, to);
        from = to;
        handle(e);
    }
    render(block, from, block.numFrames);
}

void SampledPiano::renderVoice(Voice& v, float* left, float* right, int frames) noexcept {
    const auto* d = v.sample->data.data();
    const int last = v.sample->frames() - 3;
    // The damper touches more lightly as the pedal goes down, so notes fade more slowly.
    const float up = v.isNoise ? 1.0f : lift(v);
    const float damp = up >= 1.0f ? 1.0f : std::pow(damping_[v.key], (1.0f - up) * (1.0f - up));
    const float fade = v.fade < 1.0f ? quickFade_ : 1.0f;
    for (int i = 0; i < frames; ++i) {
        const int at = static_cast<int>(v.position);
        if (at >= last) { v.sample = nullptr; return; }
        const float t = static_cast<float>(v.position - at);
        const auto* s = d + 2 * at;
        const auto read = [&](int c) { // Four-point Hermite interpolation.
            const float a = at > 0 ? static_cast<float>(s[c - 2]) : 0.0f, b = static_cast<float>(s[c]), e = static_cast<float>(s[c + 2]), f = static_cast<float>(s[c + 4]);
            const float m = 0.5f * (e - a), n = b - e, w = m + n, q = w + n + 0.5f * (f - b);
            return ((q * t - w - q) * t + m) * t + b;
        };
        const float l = read(0), r = read(1);
        v.lowLeft += v.split * (l - v.lowLeft);
        v.lowRight += v.split * (r - v.lowRight);
        v.envelope *= damp;
        v.fade *= fade;
        const float g = v.gain * v.envelope * v.fade;
        left[i] += g * (v.lowLeft + v.high * (l - v.lowLeft));
        right[i] += g * (v.lowRight + v.high * (r - v.lowRight));
        v.position += v.step;
    }
    if (v.envelope * v.fade < 2e-4f) v.sample = nullptr;
}

void SampledPiano::resonate(float* left, float* right, int frames) noexcept {
    if (resonanceLevel_ < 0.001f) return;
    float pedal = 0.0f;
    for (const auto& c : channels_) pedal = std::max(pedal, damperLift(c.sustain));
    std::bitset<128> open;
    for (const auto& v : voices_) if (v.sample != nullptr && !v.isNoise && (v.keyDown || v.held)) open.set(v.key);
    std::array<float, kChunk> input{}, output{};
    for (int i = 0; i < frames; ++i) input[static_cast<std::size_t>(i)] = 0.5f * (left[i] + right[i]);
    for (int k = 0; k < kKeys; ++k) {
        const int key = k + kFirstKey;
        // The short top strings are always free, but they are light and answer faintly.
        const float freedom = open[static_cast<std::size_t>(key)] || key > kLastDampedKey ? 1.0f : pedal;
        const float response = key > kLastDampedKey ? 0.05f : 0.9f;
        for (auto& s : strings_[static_cast<std::size_t>(k)]) {
            if (s.free <= 0.0f || (freedom <= 0.0f && s.re * s.re + s.im * s.im < 1e-14f)) continue;
            const float decay = s.damped + (s.free - s.damped) * freedom, drive = (1.0f - s.free) * response * freedom;
            const float c = s.c * decay, n = s.s * decay;
            float re = s.re, im = s.im;
            for (int i = 0; i < frames; ++i) {
                const float next = re * c - im * n + drive * input[static_cast<std::size_t>(i)];
                im = re * n + im * c;
                re = next;
                output[static_cast<std::size_t>(i)] += im;
            }
            s.re = re;
            s.im = im;
        }
    }
    for (int i = 0; i < frames; ++i) {
        left[i] += resonanceLevel_ * output[static_cast<std::size_t>(i)];
        right[i] += resonanceLevel_ * output[static_cast<std::size_t>(i)];
    }
}

void SampledPiano::addRoom(float* left, float* right, int frames) noexcept {
    for (int i = 0; i < frames; ++i) {
        std::array<float, 8> out;
        float sum = 0.0f;
        for (std::size_t d = 0; d < 8; ++d) {
            // High notes die away sooner in a room.
            delayFilter_[d] += 0.45f * (delays_[d][delayAt_[d]] * delayFeedback_[d] - delayFilter_[d]);
            out[d] = delayFilter_[d];
            sum += out[d];
        }
        for (std::size_t d = 0; d < 8; ++d) {
            delays_[d][delayAt_[d]] = out[d] - 0.25f * sum + 0.35f * (d % 2 == 0 ? left[i] : right[i]) + 1e-20f;
            if (++delayAt_[d] == delays_[d].size()) delayAt_[d] = 0;
        }
        left[i] += roomLevel_ * (out[0] - out[2] + out[4] - out[6] + 0.5f * (out[1] - out[5]));
        right[i] += roomLevel_ * (out[1] - out[3] + out[5] - out[7] + 0.5f * (out[2] - out[6]));
    }
}

void SampledPiano::render(const AudioBlock& block, int from, int to) noexcept {
    std::array<float, kChunk> left, right;
    while (from < to) {
        const int n = std::min(kChunk, to - from);
        left.fill(0.0f);
        right.fill(0.0f);
        roomLevel_ += 0.05f * (controls_->room.load(std::memory_order_relaxed) - roomLevel_);
        resonanceLevel_ += 0.05f * (controls_->resonance.load(std::memory_order_relaxed) - resonanceLevel_);
        for (auto& v : voices_) if (v.sample != nullptr) renderVoice(v, left.data(), right.data(), n);
        resonate(left.data(), right.data(), n);
        addRoom(left.data(), right.data(), n);
        for (int i = 0; i < n; ++i) {
            const auto k = static_cast<std::size_t>(i);
            if (block.numChannels > 1) { block.channel(0)[from + i] += left[k]; block.channel(1)[from + i] += right[k]; }
            else if (block.numChannels == 1) block.channel(0)[from + i] += 0.5f * (left[k] + right[k]);
        }
        from += n;
    }
}

} // namespace va
