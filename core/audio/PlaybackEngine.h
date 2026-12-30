#pragma once
/// \file PlaybackEngine.h  Real-time transport and event scheduler.
///
/// Threads: process() belongs to the audio thread. Everything else belongs to one controlling
/// (message) thread, except postLiveMidi(), which any thread but the audio thread may call.
/// process() never allocates, frees, locks or waits.
#include "core/audio/ExternalMidiSink.h"
#include "core/audio/Instrument.h"
#include "core/audio/PlaybackPlan.h"
#include "core/events/SpscQueue.h"
#include <array>
#include <atomic>
#include <bitset>
#include <memory>
#include <mutex>

namespace va {

/// Starts playback at a tick, optionally after a count-in with an audible click on each beat.
struct StartCommand {
    double tick = 0.0;
    int countInBeats = 0;
    int beatsPerBar = 4;
    double ticksPerBeat = static_cast<double>(kPpq);
};

class PlaybackEngine {
public:
    PlaybackEngine() = default;
    ~PlaybackEngine();
    PlaybackEngine(const PlaybackEngine&) = delete;
    PlaybackEngine& operator=(const PlaybackEngine&) = delete;

    /// Only while no process() call can be running.
    void setInstrument(std::unique_ptr<Instrument> instrument);
    /// Only while no process() call can be running (for example from the device-start callback).
    void prepare(double sampleRate, int maxBlockSize);

    /// Receives events for external instruments; may be null. Only while no process() call can be running.
    void setExternalSink(ExternalMidiSink* sink) noexcept { sink_ = sink; }
    /// Delay between rendering a sample and hearing it. External instruments are held back by the same time.
    void setOutputLatency(double seconds) noexcept { latencyNs_.store(static_cast<std::int64_t>(seconds * 1e9), std::memory_order_relaxed); }

    /// Hands over a new plan. The musical position is kept, even when the tempo changed, and notes that
    /// are sounding continue if the new plan still has them.
    void setPlan(std::unique_ptr<const PlaybackPlan> plan);
    void play() noexcept { playRequested_.store(true, std::memory_order_release); }
    void start(const StartCommand& command) noexcept;
    void stop() noexcept { playRequested_.store(false, std::memory_order_release); }
    /// Stops playback and cuts every internal sound.
    void panic() noexcept { stop(); panicRequested_.store(true, std::memory_order_release); }
    void seek(double tick) noexcept { seekRequest_.store(tick < 0.0 ? 0.0 : tick, std::memory_order_release); }
    void setMasterGainDb(double db) noexcept;
    /// Plays a note from a keyboard. Returns false when the queue is full.
    bool postLiveMidi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2);
    /// Frees plans the audio thread has finished with. Call regularly from the controlling thread.
    void collectGarbage();

    [[nodiscard]] bool isPlaying() const noexcept { return playing_.load(std::memory_order_acquire); }
    [[nodiscard]] bool playRequested() const noexcept { return playRequested_.load(std::memory_order_acquire); }
    [[nodiscard]] double positionTick() const noexcept { return publishedTick_.load(std::memory_order_acquire); }
    /// The position the listener hears now, which is behind positionTick() by the output latency.
    [[nodiscard]] double heardTick() const noexcept { return heardTick_.load(std::memory_order_acquire); }
    [[nodiscard]] bool countingIn() const noexcept { return countingIn_.load(std::memory_order_acquire); }
    [[nodiscard]] bool atEnd() const noexcept { return publishedAtEnd_.load(std::memory_order_acquire); }
    /// Highest output sample since the last call.
    float takePeak() noexcept { return peak_.exchange(0.0f, std::memory_order_acq_rel); }

    /// Audio thread. Overwrites the block with rendered audio.
    void process(const AudioBlock& block) noexcept;
    /// The same with an explicit clock, for tests.
    void process(const AudioBlock& block, std::int64_t nowNs) noexcept;
private:
    using PlanPtr = const PlaybackPlan*;
    void adoptPlan() noexcept;
    void locate(std::int64_t sample) noexcept;
    void silenceNotes() noexcept;
    void cutEverything() noexcept;
    void releaseOrphans() noexcept;
    void beginStart(const StartCommand& command) noexcept;
    void renderClicks(const AudioBlock& block, std::int64_t leadBefore) noexcept;
    void emit(int frame, std::uint8_t status, std::uint8_t d1, std::uint8_t d2, std::uint8_t destination = 0) noexcept;
    void advanceClock(std::int64_t nowNs, int frames) noexcept;
    void renderUpTo(int frame) noexcept;

    std::unique_ptr<Instrument> instrument_;

    // Shared between threads.
    std::atomic<PlanPtr> incomingPlan_{nullptr};
    SpscQueue<PlanPtr, 64> retiredPlans_;
    std::atomic<bool> playRequested_{false}, playing_{false}, panicRequested_{false}, publishedAtEnd_{false};
    static constexpr double kNoSeek = -1.0;
    std::atomic<double> seekRequest_{kNoSeek}, publishedTick_{0.0}, heardTick_{0.0};
    std::atomic<bool> countingIn_{false};
    SpscQueue<StartCommand, 64> starts_;
    std::atomic<std::int64_t> latencyNs_{0};
    std::atomic<float> targetGain_{1.0f}, peak_{0.0f};
    struct LiveMidi { std::uint8_t status, data1, data2; };
    SpscQueue<LiveMidi, 1024> liveMidi_;
    std::mutex liveProducers_; ///< Serialises several MIDI inputs; never touched by the audio thread.

    // Audio thread only.
    ExternalMidiSink* sink_ = nullptr;
    TouchedControls touched_; ///< Everything used by any plan so far.
    double sampleRate_ = 48000.0, blockStartNs_ = 0.0, nextBlockNs_ = 0.0;
    PlanPtr plan_ = nullptr;
    std::int64_t position_ = 0;
    std::size_t nextEvent_ = 0;
    std::bitset<std::size_t{kMaxDestinations} * 16 * 128> held_; ///< Keys this playback has down.
    std::int64_t leadIn_ = 0, clickInterval_ = 0; ///< Samples of count-in still to come, and per beat.
    int clickBeats_ = 0, clicksPerBar_ = 4;
    double clickPhase_ = 0.0, clickStep_ = 0.0;
    float clickLevel_ = 0.0f;
    float gain_ = 1.0f, gainCoefficient_ = 0.002f;
    AudioBlock block_{};
    int renderedFrames_ = 0;
    std::array<BlockEvent, 512> pending_{};
    std::size_t pendingCount_ = 0;
    static_assert(std::atomic<double>::is_always_lock_free && std::atomic<PlanPtr>::is_always_lock_free);
};

} // namespace va
