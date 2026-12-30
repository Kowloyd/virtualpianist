#include "core/app/Transport.h"
#include "core/score/Phrases.h"
#include <algorithm>
#include <cmath>

namespace va {

std::optional<Tick> Transport::continuationFrom(const Score& score, Tick stopped, Tick start, ContinueMode mode, Tick grace) {
    std::optional<Tick> target;
    const auto at = score.meter.positionAt(stopped);
    switch (mode) {
        case ContinueMode::NextBar: {
            const Tick bar = score.meter.tickOfBar(at.bar);
            target = stopped - bar <= grace ? bar : score.meter.tickOfBar(at.bar + 1);
            break;
        }
        case ContinueMode::NextBeat: {
            const Tick beat = stopped - at.tickInBeat;
            // A new time signature can cut a bar short, so the next bar line limits the next beat.
            target = at.tickInBeat <= grace ? beat : std::min(beat + MeterMap::ticksPerBeat(score.meter.meterAt(stopped)), score.meter.tickOfBar(at.bar + 1));
            break;
        }
        case ContinueMode::NextPhrase:
            for (const Tick p : findPhrases(score)) if (!target && p >= stopped - grace) target = p;
            break;
        case ContinueMode::CurrentPosition: target = stopped; break;
        case ContinueMode::Beginning: target = start; break;
    }
    if (target && *target >= score.length()) return std::nullopt;
    return target;
}

void Transport::begin(Tick tick, int bars) {
    const auto& score = *store_.project().score;
    const auto& meter = score.meter.meterAt(tick);
    stoppedAt_.reset();
    engine_.start({static_cast<double>(tick), bars * meter.numerator, meter.numerator, static_cast<double>(MeterMap::ticksPerBeat(meter))});
}

void Transport::play() {
    // Playing from the very end would stop at once; go back instead.
    if (start_ >= store_.project().score->length()) start_ = 0;
    begin(start_, 0);
}

void Transport::stop() {
    if (!engine_.playRequested() && !engine_.isPlaying()) return;
    engine_.stop();
    stoppedAt_ = static_cast<Tick>(std::llround(engine_.heardTick()));
}

void Transport::resume() {
    if (const auto target = continueTick()) begin(*target, store_.project().transport.countInBars);
}

void Transport::setStart(Tick tick) {
    start_ = std::clamp<Tick>(tick, 0, std::max<Tick>(store_.project().score->length(), 0));
    stoppedAt_.reset();
    engine_.seek(static_cast<double>(start_));
}

void Transport::reset() {
    engine_.stop();
    start_ = 0;
    stoppedAt_.reset();
    engine_.seek(0.0);
}

std::optional<Tick> Transport::continueTick() const {
    if (!stoppedAt_ || engine_.playRequested()) return std::nullopt;
    const auto& p = store_.project();
    const double bpm = p.score->tempo.bpmAt(static_cast<double>(*stoppedAt_));
    const auto grace = static_cast<Tick>(kGraceSeconds * bpm / 60.0 * static_cast<double>(kPpq));
    return continuationFrom(*p.score, *stoppedAt_, start_, p.transport.continueMode, grace);
}

Transport::State Transport::state() const {
    if (engine_.playRequested()) return engine_.countingIn() ? State::CountIn : State::Playing;
    return continueTick() ? State::WaitingForContinue : State::Stopped;
}

MusicalPosition Transport::position(const TempoMap& tempo) const {
    const auto& score = *store_.project().score;
    MusicalPosition p;
    const double tick = engine_.positionTick();
    p.tick = static_cast<Tick>(std::llround(tick));
    const auto at = score.meter.positionAt(p.tick);
    p.bar = at.bar;
    p.beat = at.beat;
    p.sixteenth = static_cast<int>(at.tickInBeat / (kPpq / 4)) + 1;
    p.beatsInBar = score.meter.meterAt(p.tick).numerator;
    const Tick length = score.length();
    p.totalBars = score.meter.positionAt(std::max<Tick>(length - 1, 0)).bar;
    p.lastCompletedBar = at.bar - 1;
    p.nextBarStart = score.meter.tickOfBar(at.bar + 1);
    for (const auto& m : score.markers) if (m.tick <= p.tick) p.section = m.text;
    p.progress = length > 0 ? std::clamp(tick / static_cast<double>(length), 0.0, 1.0) : 0.0;
    p.scoreBpm = score.tempo.bpmAt(tick);
    p.performanceBpm = tempo.bpmAt(tick);
    return p;
}

std::optional<double> TapTempo::tap(double seconds) {
    if (!taps_.empty() && seconds - taps_.back() > 2.0) taps_.clear();
    taps_.push_back(seconds);
    if (taps_.size() > 8) taps_.erase(taps_.begin());
    if (taps_.size() < 2 || taps_.back() <= taps_.front()) return std::nullopt;
    return 60.0 * static_cast<double>(taps_.size() - 1) / (taps_.back() - taps_.front());
}

} // namespace va
