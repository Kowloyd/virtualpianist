#include "core/audio/PlaybackEngine.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <initializer_list>
#include <numbers>

namespace va {

PlaybackEngine::~PlaybackEngine() {
    collectGarbage();
    delete incomingPlan_.load();
    delete plan_;
}

void PlaybackEngine::setInstrument(std::unique_ptr<Instrument> instrument) { instrument_ = std::move(instrument); }

void PlaybackEngine::prepare(double sampleRate, int maxBlockSize) {
    gainCoefficient_ = static_cast<float>(1.0 - std::exp(-1.0 / (0.01 * sampleRate)));
    gain_ = targetGain_.load();
    sampleRate_ = sampleRate;
    nextBlockNs_ = 0.0;
    if (instrument_) instrument_->prepare(sampleRate, maxBlockSize);
    if (plan_ != nullptr) nextEvent_ = plan_->firstEventAt(position_);
}

void PlaybackEngine::setPlan(std::unique_ptr<const PlaybackPlan> plan) {
    collectGarbage();
    // A plan the audio thread never picked up comes back here and is freed.
    delete incomingPlan_.exchange(plan.release(), std::memory_order_acq_rel);
}

void PlaybackEngine::setMasterGainDb(double db) noexcept {
    targetGain_.store(db <= -100.0 ? 0.0f : static_cast<float>(std::pow(10.0, db / 20.0)), std::memory_order_release);
}

bool PlaybackEngine::postLiveMidi(std::uint8_t status, std::uint8_t data1, std::uint8_t data2) {
    const std::lock_guard lock(liveProducers_);
    return liveMidi_.push({status, data1, data2});
}

void PlaybackEngine::collectGarbage() {
    PlanPtr plan = nullptr;
    while (retiredPlans_.pop(plan)) delete plan;
}

void PlaybackEngine::renderUpTo(int frame) noexcept {
    AudioBlock part = block_;
    part.offset = block_.offset + renderedFrames_;
    part.numFrames = frame - renderedFrames_;
    if (instrument_ && (part.numFrames > 0 || pendingCount_ > 0))
        instrument_->process(part, std::span<const BlockEvent>(pending_.data(), pendingCount_));
    renderedFrames_ = frame;
    pendingCount_ = 0;
}

void PlaybackEngine::emit(int frame, std::uint8_t status, std::uint8_t d1, std::uint8_t d2, std::uint8_t destination) noexcept {
    if (destination != 0) {
        if (sink_ == nullptr) return;
        const double due = blockStartNs_ + frame * 1e9 / sampleRate_;
        sink_->schedule({static_cast<std::int64_t>(due) + latencyNs_.load(std::memory_order_relaxed), destination, status, d1, d2});
        return;
    }
    // A full buffer is flushed, never dropped: a lost note-off would leave a hanging note.
    if (pendingCount_ == pending_.size()) renderUpTo(frame);
    pending_[pendingCount_++] = {frame - renderedFrames_, status, d1, d2};
}

void PlaybackEngine::start(const StartCommand& command) noexcept {
    if (starts_.push(command)) playRequested_.store(true, std::memory_order_release);
}

void PlaybackEngine::silenceNotes() noexcept {
    // Internal notes are ended one by one, so keys the player is holding keep sounding.
    for (std::size_t key = 0; key < 16 * 128; ++key)
        if (held_[key]) emit(renderedFrames_, static_cast<std::uint8_t>(0x80 | (key / 128)), static_cast<std::uint8_t>(key % 128), 64);
    held_.reset();
    for (std::uint8_t d = 0; d < kMaxDestinations; ++d) {
        if ((touched_.destinations & (1u << d)) == 0) continue;
        if (d != 0) emit(renderedFrames_, 0, 0, 0, d); // The output hub ends what this playback started there.
        for (std::size_t ch = 0; ch < 16; ++ch)
            for (std::size_t i = 4; i < 7; ++i) // The three pedals.
                if (touched_.channels[d * 16u + ch] & (1u << i))
                    emit(renderedFrames_, static_cast<std::uint8_t>(0xB0 | ch), ControllerSnapshot::kControllers[i], 0, d);
    }
}

void PlaybackEngine::cutEverything() noexcept {
    silenceNotes();
    for (std::uint8_t ch = 0; ch < 16; ++ch)
        for (const std::uint8_t cc : std::initializer_list<std::uint8_t>{64, 123, 120}) emit(renderedFrames_, static_cast<std::uint8_t>(0xB0 | ch), cc, 0);
}

void PlaybackEngine::releaseOrphans() noexcept {
    // After a plan change, a key that is down stays down only if the new plan is going to release it.
    // The search is bounded; in the worst case a very long note ends early.
    if (held_.none()) return;
    auto undecided = held_;
    const auto& events = plan_->events();
    const auto last = std::min(events.size(), nextEvent_ + 4096);
    for (std::size_t i = nextEvent_; i < last; ++i) {
        const auto& e = events[i];
        const int kind = e.status & 0xF0;
        if (kind != 0x80 && kind != 0x90) continue;
        const auto key = static_cast<std::size_t>((e.destination * 16 + (e.status & 0x0F)) * 128 + e.data1);
        if (undecided[key] && kind == 0x80) undecided.reset(key);
        else if (undecided[key]) { // Struck again before any release: it no longer belongs to the old note.
            emit(renderedFrames_, static_cast<std::uint8_t>(0x80 | (e.status & 0x0F)), e.data1, 64, e.destination);
            undecided.reset(key);
            held_.reset(key);
        }
    }
    if (undecided.none()) return;
    for (std::size_t key = 0; key < undecided.size(); ++key)
        if (undecided[key]) {
            emit(renderedFrames_, static_cast<std::uint8_t>(0x80 | (key / 128 % 16)), static_cast<std::uint8_t>(key % 128), 64, static_cast<std::uint8_t>(key / 2048));
            held_.reset(key);
        }
}

void PlaybackEngine::beginStart(const StartCommand& c) noexcept {
    silenceNotes();
    locate(plan_->sampleAt(c.tick));
    const double beat = (plan_->tempo().secondsAt(c.tick + c.ticksPerBeat) - plan_->tempo().secondsAt(c.tick)) * sampleRate_;
    clickInterval_ = std::max<std::int64_t>(1, static_cast<std::int64_t>(std::llround(beat)));
    clickBeats_ = std::clamp(c.countInBeats, 0, 256);
    clicksPerBar_ = std::max(1, c.beatsPerBar);
    leadIn_ = clickInterval_ * clickBeats_;
}

void PlaybackEngine::renderClicks(const AudioBlock& block, std::int64_t before) noexcept {
    if (before <= 0 && clickLevel_ < 1e-4f) return;
    const float decay = static_cast<float>(std::exp(-1.0 / (0.012 * sampleRate_)));
    for (int i = 0; i < block.numFrames; ++i) {
        const std::int64_t left = before - i;
        if (left > 0 && left % clickInterval_ == 0) {
            const auto beat = clickBeats_ - left / clickInterval_;
            clickStep_ = 2.0 * std::numbers::pi * (beat % clicksPerBar_ == 0 ? 1760.0 : 1175.0) / sampleRate_;
            clickPhase_ = 0.0;
            clickLevel_ = 0.35f;
        }
        if (clickLevel_ < 1e-4f) continue;
        const float s = clickLevel_ * static_cast<float>(std::sin(clickPhase_));
        clickPhase_ += clickStep_;
        clickLevel_ *= decay;
        for (int c = 0; c < block.numChannels; ++c) block.channel(c)[i] += s;
    }
}

void PlaybackEngine::locate(std::int64_t sample) noexcept {
    position_ = sample;
    nextEvent_ = plan_->firstEventAt(sample);
    const auto state = plan_->controllersBefore(nextEvent_);
    for (std::size_t slot = 0; slot < state.channels.size(); ++slot) {
        const auto used = touched_.channels[slot];
        if (used == 0) continue;
        const auto& c = state.channels[slot];
        const auto destination = static_cast<std::uint8_t>(slot / 16), ch = static_cast<std::uint8_t>(slot % 16);
        if (used & TouchedControls::kProgram) emit(renderedFrames_, static_cast<std::uint8_t>(0xC0 | ch), c.program, 0, destination);
        for (std::size_t i = 0; i < c.cc.size(); ++i)
            if (used & (1u << i)) emit(renderedFrames_, static_cast<std::uint8_t>(0xB0 | ch), ControllerSnapshot::kControllers[i], c.cc[i], destination);
        if (used & TouchedControls::kBend) emit(renderedFrames_, static_cast<std::uint8_t>(0xE0 | ch), c.bendLow, c.bendHigh, destination);
    }
}

void PlaybackEngine::adoptPlan() noexcept {
    // Without room to hand the old plan back, wait for the next block.
    if (plan_ != nullptr && retiredPlans_.full()) return;
    const auto next = incomingPlan_.exchange(nullptr, std::memory_order_acq_rel);
    if (next == nullptr) return;
    const double tick = plan_ != nullptr ? plan_->tickAt(static_cast<double>(position_)) : 0.0;
    if (plan_ != nullptr) retiredPlans_.push(plan_);
    plan_ = next;
    touched_.merge(plan_->touched());
    if (playing_.load(std::memory_order_relaxed)) {
        locate(plan_->sampleAt(tick));
        releaseOrphans();
    } else {
        position_ = plan_->sampleAt(tick);
    }
}

void PlaybackEngine::advanceClock(std::int64_t nowNs, int frames) noexcept {
    // Callbacks arrive unevenly. Counting samples and correcting slowly towards the real clock gives
    // external instruments steady timing. A large difference means the stream was interrupted.
    const auto now = static_cast<double>(nowNs);
    const double error = now - nextBlockNs_;
    blockStartNs_ = std::abs(error) > 50e6 ? now : nextBlockNs_ + 0.02 * error;
    nextBlockNs_ = blockStartNs_ + frames * 1e9 / sampleRate_;
}

void PlaybackEngine::process(const AudioBlock& block) noexcept {
    process(block, std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

void PlaybackEngine::process(const AudioBlock& block, std::int64_t nowNs) noexcept {
    advanceClock(nowNs, block.numFrames);
    for (int c = 0; c < block.numChannels; ++c) std::fill_n(block.channel(c), block.numFrames, 0.0f);
    block_ = block;
    renderedFrames_ = 0;
    pendingCount_ = 0;

    adoptPlan();
    bool playing = playing_.load(std::memory_order_relaxed);
    if (plan_ != nullptr) {
        if (const double tick = seekRequest_.exchange(kNoSeek, std::memory_order_acq_rel); tick >= 0.0) {
            const auto target = plan_->sampleAt(tick);
            if (playing) { silenceNotes(); locate(target); leadIn_ = 0; }
            else position_ = target;
        }
        const bool wanted = playRequested_.load(std::memory_order_acquire);
        StartCommand command, latest;
        bool startNow = false;
        while (starts_.pop(command)) { latest = command; startNow = true; }
        if (wanted && startNow) { beginStart(latest); playing = true; }
        else if (wanted && !playing) { locate(position_); playing = true; }
        else if (!wanted && playing) { silenceNotes(); playing = false; leadIn_ = 0; clickLevel_ = 0.0f; }
    }
    if (panicRequested_.exchange(false, std::memory_order_acq_rel)) {
        LiveMidi dropped{};
        while (liveMidi_.pop(dropped)) {}
        cutEverything();
    }
    LiveMidi live{};
    for (int i = 0; i < 1024 && liveMidi_.pop(live); ++i) emit(0, live.status, live.data1, live.data2);

    const std::int64_t leadBefore = leadIn_;
    if (playing) {
        const auto& events = plan_->events();
        const auto wait = static_cast<int>(std::min<std::int64_t>(leadIn_, block.numFrames));
        leadIn_ -= wait;
        const std::int64_t end = position_ + block.numFrames - wait;
        while (nextEvent_ < events.size() && events[nextEvent_].sample < end) {
            const auto& e = events[nextEvent_++];
            const int kind = e.status & 0xF0;
            if (kind == 0x90 || kind == 0x80) {
                const auto key = static_cast<std::size_t>((e.destination * 16 + (e.status & 0x0F)) * 128 + e.data1);
                if (kind == 0x80 && !held_[key]) continue; // The note began before playback did, or was already ended.
                held_.set(key, kind == 0x90);
            }
            emit(wait + static_cast<int>(e.sample - position_), e.status, e.data1, e.data2, e.destination);
        }
        position_ = end;
        if (leadIn_ == 0 && nextEvent_ == events.size() && position_ > plan_->lengthSamples()) {
            position_ = plan_->lengthSamples();
            playing = false;
            playRequested_.store(false, std::memory_order_release);
        }
    }
    renderUpTo(block.numFrames);
    renderClicks(block, leadBefore);

    const float target = targetGain_.load(std::memory_order_acquire);
    float peak = 0.0f;
    for (int i = 0; i < block.numFrames; ++i) {
        gain_ += (target - gain_) * gainCoefficient_;
        for (int c = 0; c < block.numChannels; ++c) {
            float& s = block.channel(c)[i];
            s *= gain_;
            // Up to 0.8 the signal is untouched. Above that it bends instead of clipping hard.
            if (const float size = std::abs(s); size > 0.8f) s = std::copysign(0.8f + 0.2f * std::tanh((size - 0.8f) * 5.0f), s);
            peak = std::max(peak, std::abs(s));
        }
    }
    float seen = peak_.load(std::memory_order_relaxed);
    while (peak > seen && !peak_.compare_exchange_weak(seen, peak, std::memory_order_acq_rel)) {}

    countingIn_.store(playing && leadIn_ > 0, std::memory_order_release);
    playing_.store(playing, std::memory_order_release);
    if (plan_ != nullptr) {
        publishedTick_.store(plan_->tickAt(static_cast<double>(position_)), std::memory_order_release);
        const double heard = static_cast<double>(position_ - block.numFrames) - static_cast<double>(latencyNs_.load(std::memory_order_relaxed)) * 1e-9 * sampleRate_;
        heardTick_.store(leadIn_ > 0 ? plan_->tickAt(static_cast<double>(position_)) : plan_->tickAt(std::max(0.0, heard)), std::memory_order_release);
        publishedAtEnd_.store(position_ >= plan_->lengthSamples(), std::memory_order_release);
    }
}

} // namespace va
