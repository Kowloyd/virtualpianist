#pragma once
/// \file Transport.h  PLAY, STOP and CONTINUE as a musician understands them, and the musical position.
#include "core/audio/PlaybackEngine.h"
#include "core/projects/ProjectStore.h"
#include <optional>
#include <vector>

namespace va {

/// Everything the interface shows about a position. Bars and beats are one-based.
struct MusicalPosition {
    Tick tick = 0;
    int bar = 1, beat = 1, sixteenth = 1, beatsInBar = 4, totalBars = 1;
    int lastCompletedBar = 0;
    Tick nextBarStart = 0;
    std::string section; ///< The most recent marker.
    double progress = 0.0; ///< 0 to 1.
    double scoreBpm = 120.0, performanceBpm = 120.0;
};

/// Message thread only.
///
/// PLAY starts from the start position, which is the beginning or wherever the user last clicked.
/// STOP keeps the place. CONTINUE resumes from the next bar, or as chosen in TransportSettings.
class Transport {
public:
    enum class State { Stopped, Playing, CountIn, WaitingForContinue };

    Transport(PlaybackEngine& engine, ProjectStore& store) : engine_(engine), store_(store) {}

    void play();
    void stop();
    /// Does nothing when there is nowhere to continue from.
    void resume();
    /// Moves the start position; during playback, jumps there.
    void setStart(Tick tick);
    /// Forgets positions, for a new project.
    void reset();

    [[nodiscard]] State state() const;
    [[nodiscard]] Tick startTick() const noexcept { return start_; }
    /// Where CONTINUE will resume, after a STOP and if the piece goes on from there.
    [[nodiscard]] std::optional<Tick> continueTick() const;
    [[nodiscard]] MusicalPosition position(const TempoMap& performanceTempo) const;

    /// The rule for CONTINUE, given where the music stopped. `graceTicks` is how far into a bar (or beat)
    /// still counts as "the previous one has just ended": the bar just begun is then the one to resume from.
    static std::optional<Tick> continuationFrom(const Score& score, Tick stopped, Tick start, ContinueMode mode, Tick graceTicks);
    /// Reaction time allowed for in the rule above.
    static constexpr double kGraceSeconds = 0.10;
private:
    void begin(Tick tick, int countInBars);
    PlaybackEngine& engine_;
    ProjectStore& store_;
    Tick start_ = 0;
    std::optional<Tick> stoppedAt_;
};

/// Works out a tempo from taps on a button.
class TapTempo {
public:
    /// Returns the tempo once there are two taps. A pause of more than two seconds starts again.
    std::optional<double> tap(double seconds);
private:
    std::vector<double> taps_;
};

} // namespace va
