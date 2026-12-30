#include "core/audio/DiagnosticTone.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace va {

void DiagnosticTone::prepare(double sampleRate, int) {
    sampleRate_ = sampleRate;
    releaseStep_ = static_cast<float>(std::exp(-1.0 / (0.07 * sampleRate)));
    attackStep_ = static_cast<float>(1.0 / (0.002 * sampleRate));
    voices_.fill({});
    pedal_.fill(false);
    clock_ = 0;
}

int DiagnosticTone::activeVoices() const noexcept {
    return static_cast<int>(std::count_if(voices_.begin(), voices_.end(), [](const Voice& v) { return v.active; }));
}

void DiagnosticTone::process(const AudioBlock& block, std::span<const BlockEvent> events) noexcept {
    int from = 0;
    for (const auto& e : events) {
        const int to = std::clamp(e.frame, from, block.numFrames);
        render(block, from, to);
        from = to;
        handle(e);
    }
    render(block, from, block.numFrames);
}

void DiagnosticTone::handle(const BlockEvent& e) noexcept {
    const std::uint8_t kind = e.status & 0xF0u, ch = e.status & 0x0Fu;
    if (kind == 0x90 && e.data2 > 0) { start(ch, e.data1, e.data2); return; }
    if (kind == 0x80 || kind == 0x90) {
        // Release the oldest held voice of this key, matching how notes are paired in the score.
        Voice* oldest = nullptr;
        for (auto& v : voices_)
            if (v.active && v.keyDown && v.channel == ch && v.pitch == e.data1 && (oldest == nullptr || v.age < oldest->age)) oldest = &v;
        if (oldest != nullptr) release(*oldest);
        return;
    }
    if (kind != 0xB0) return;
    if (e.data1 == 64) {
        pedal_[ch] = e.data2 >= 64;
        if (!pedal_[ch])
            for (auto& v : voices_)
                if (v.sustained && v.channel == ch) { v.sustained = false; v.gainStep = releaseStep_; }
    } else if (e.data1 == 123) {
        for (auto& v : voices_) if (v.active && v.keyDown && v.channel == ch) release(v);
    } else if (e.data1 == 120) {
        // A fast fade rather than a hard cut, which would click.
        for (auto& v : voices_)
            if (v.active && v.channel == ch) { v.keyDown = v.sustained = false; v.gainStep = releaseStep_; }
    }
}

void DiagnosticTone::release(Voice& v) noexcept {
    v.keyDown = false;
    if (pedal_[v.channel]) v.sustained = true;
    else v.gainStep = releaseStep_;
}

void DiagnosticTone::start(std::uint8_t channel, std::uint8_t pitch, std::uint8_t velocity) noexcept {
    // Prefer a free voice, then the quietest one that is already fading, then the oldest.
    const auto rank = [](const Voice& v) { return !v.active ? 0 : (!v.keyDown && !v.sustained ? 1 : 2); };
    auto& v = *std::min_element(voices_.begin(), voices_.end(), [&](const Voice& a, const Voice& b) {
        const int ra = rank(a), rb = rank(b);
        if (ra != rb) return ra < rb;
        return ra == 1 ? a.gain < b.gain : a.age < b.age;
    });
    v = {};
    v.active = v.keyDown = true;
    v.channel = channel;
    v.pitch = pitch;
    v.age = ++clock_;
    const double f0 = 440.0 * std::exp2((pitch - 69) / 12.0);
    const double vel = velocity / 127.0;
    const double level = 0.16 * vel * vel;
    for (int p = 0; p < kPartials; ++p) {
        const double f = f0 * (p + 1);
        if (f > 0.45 * sampleRate_) break;
        // Louder notes have stronger upper partials, and upper partials die away faster.
        const double amplitude = level * std::pow(p + 1.0, -(3.0 - 1.6 * vel));
        const double decaySeconds = 2.4 * std::exp2((60 - pitch) / 24.0) / (1.0 + 0.6 * p);
        const double r = std::exp(-1.0 / (decaySeconds * sampleRate_));
        const double w = 2.0 * std::numbers::pi * f / sampleRate_;
        v.partial[static_cast<std::size_t>(p)] = {static_cast<float>(amplitude), 0.0f,
                                                  static_cast<float>(r * std::cos(w)), static_cast<float>(r * std::sin(w))};
        v.partials = p + 1;
    }
}

void DiagnosticTone::render(const AudioBlock& block, int from, int to) noexcept {
    if (from >= to) return;
    for (auto& v : voices_) {
        if (!v.active) continue;
        const int outputs = std::min(block.numChannels, 2);
        const float pan = 0.5f + (static_cast<float>(v.pitch) - 64.0f) / 220.0f;
        const float left = outputs == 1 ? 1.0f : std::sqrt(1.0f - pan) * 1.414f, right = std::sqrt(pan) * 1.414f;
        for (int i = from; i < to; ++i) {
            float sum = 0.0f;
            for (int p = 0; p < v.partials; ++p) {
                auto& o = v.partial[static_cast<std::size_t>(p)];
                const float re = o.re * o.cosine - o.im * o.sine;
                o.im = o.re * o.sine + o.im * o.cosine;
                o.re = re;
                sum += o.im;
            }
            v.attack = std::min(1.0f, v.attack + attackStep_);
            v.gain *= v.gainStep;
            sum *= v.gain * v.attack;
            block.channel(0)[i] += sum * left;
            if (outputs > 1) block.channel(1)[i] += sum * right;
        }
        float energy = 0.0f;
        for (int p = 0; p < v.partials; ++p) {
            const auto& o = v.partial[static_cast<std::size_t>(p)];
            energy += o.re * o.re + o.im * o.im;
        }
        if (energy * v.gain * v.gain < 1e-11f) v.active = false;
    }
}

} // namespace va
