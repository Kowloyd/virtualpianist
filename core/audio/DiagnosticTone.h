#pragma once
/// \file DiagnosticTone.h  A small additive test tone for checking playback and timing.
/// It is NOT the integrated piano. That is a sample engine planned for phase 4.
#include "core/audio/Instrument.h"
#include <array>

namespace va {

class DiagnosticTone final : public Instrument {
public:
    [[nodiscard]] std::string name() const override { return "Diagnostic tone"; }
    void prepare(double sampleRate, int maxBlockSize) override;
    void process(const AudioBlock& block, std::span<const BlockEvent> events) noexcept override;
    [[nodiscard]] int activeVoices() const noexcept;
private:
    static constexpr int kVoices = 64, kPartials = 6;
    struct Partial { float re = 0, im = 0, cosine = 1, sine = 0; };
    struct Voice {
        bool active = false, keyDown = false, sustained = false;
        std::uint8_t channel = 0, pitch = 0;
        float gain = 1, gainStep = 1, attack = 0;
        std::uint64_t age = 0;
        int partials = 0;
        std::array<Partial, kPartials> partial{};
    };
    void handle(const BlockEvent& e) noexcept;
    void start(std::uint8_t channel, std::uint8_t pitch, std::uint8_t velocity) noexcept;
    void release(Voice& v) noexcept;
    void render(const AudioBlock& block, int from, int to) noexcept;
    std::array<Voice, kVoices> voices_{};
    std::array<bool, 16> pedal_{};
    double sampleRate_ = 48000.0;
    float releaseStep_ = 0.99f, attackStep_ = 0.01f;
    std::uint64_t clock_ = 0;
};

} // namespace va
