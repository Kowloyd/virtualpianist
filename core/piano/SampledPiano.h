#pragma once
/// \file SampledPiano.h  The integrated concert grand.
#include "core/audio/Instrument.h"
#include "core/piano/PianoBank.h"
#include <array>
#include <atomic>
#include <bitset>
#include <vector>

namespace va {

/// Shared between the interface and any number of pianos. Every value is 0 to 1.
struct PianoControls {
    std::atomic<float> room{0.25f};      ///< Amount of room sound.
    std::atomic<float> resonance{0.5f};  ///< Other strings sounding along when they are free.
    std::atomic<float> mechanics{0.5f};  ///< Key release and pedal noises.
    std::atomic<float> brightness{0.5f}; ///< 0.5 is the piano as recorded.
};

/// Velocity chooses the recording and shapes loudness and brightness continuously between recordings.
/// The dampers are modelled: the sustain pedal works at any depth, sostenuto holds the keys that are
/// down, una corda softens. All 16 channels play the same piano, but pedals are per channel.
class SampledPiano final : public Instrument {
public:
    SampledPiano(std::shared_ptr<const PianoBank> bank, std::shared_ptr<PianoControls> controls);
    [[nodiscard]] std::string name() const override { return bank_->name; }
    void prepare(double sampleRate, int maxBlockSize) override;
    void process(const AudioBlock& block, std::span<const BlockEvent> events) noexcept override;
    [[nodiscard]] int activeVoices() const noexcept;
    /// How far a pedal value lifts the dampers: 0 when the damper rests fully on the string, 1 when it is lifted.
    static float damperLift(int pedal) noexcept;
private:
    static constexpr int kVoices = 128, kFirstKey = 21, kKeys = 88, kChunk = 64;
    struct Voice {
        const PianoSample* sample = nullptr; ///< Null when free.
        bool keyDown = false, isNoise = false, held = false; ///< `held` by sostenuto.
        std::uint8_t channel = 0, key = 0;
        double position = 0, step = 1;
        float gain = 0, high = 1;            ///< Level, and level of the part above the split.
        float envelope = 1, fade = 1;        ///< `fade` below 1 ends the voice quickly.
        float lowLeft = 0, lowRight = 0, split = 0.2f; ///< One-pole filter state and coefficient.
        std::uint64_t age = 0;
    };
    struct Channel { int sustain = 0; bool sostenuto = false, soft = false; };
    struct String { float re = 0, im = 0, c = 1, s = 0, free = 0, damped = 0; };

    void handle(const BlockEvent& e) noexcept;
    void noteOn(int channel, int key, int velocity) noexcept;
    void noteOff(int channel, int key, int velocity) noexcept;
    void playNoise(const PianoSample& sample, int channel, float gain) noexcept;
    Voice& allocate() noexcept;
    void render(const AudioBlock& block, int from, int to) noexcept;
    void renderVoice(Voice& v, float* left, float* right, int frames) noexcept;
    void resonate(float* left, float* right, int frames) noexcept;
    void addRoom(float* left, float* right, int frames) noexcept;
    [[nodiscard]] float lift(const Voice& v) const noexcept;

    std::shared_ptr<const PianoBank> bank_;
    std::shared_ptr<PianoControls> controls_;
    double sampleRate_ = 48000.0;
    std::array<Voice, kVoices> voices_{};
    std::array<Channel, 16> channels_{};
    std::array<float, 128> damping_{};   ///< Envelope factor per sample with the damper down.
    std::array<float, 128> releaseLevel_{}; ///< Loudness of the key's last note, for its release noise.
    float quickFade_ = 0.99f;
    std::array<std::array<String, 2>, kKeys> strings_{};
    std::array<std::vector<float>, 8> delays_;
    std::array<std::size_t, 8> delayAt_{};
    std::array<float, 8> delayFeedback_{}, delayFilter_{};
    float roomLevel_ = 0, resonanceLevel_ = 0;
    std::uint64_t clock_ = 0;
    int noiseTurn_ = 0;
};

} // namespace va
