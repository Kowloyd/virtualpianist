#pragma once
/// \file Performance.h  The boundary between the written score and an interpretation of it.
///
/// An interpretation never changes the score. It is a tempo shape plus per-note deviations, which keeps
/// editing non-destructive and lets rule-based and trained generators be exchanged freely.
#include "core/score/Score.h"
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace va {

/// How one written note is played.
struct PerformedNote {
    NoteId id = 0;
    /// Delay against the tempo, never negative, so that starting at a bar line cannot miss an early note.
    double delaySeconds = 0.0;
    double durationScale = 1.0;
    std::uint8_t velocity = 80;
};

/// Rubato: a factor on the tempo, linear between points. It moves every voice and the pedals together.
struct RubatoPoint { Tick tick = 0; double factor = 1.0; };

struct Performance {
    std::vector<PerformedNote> notes;
    std::vector<RubatoPoint> rubato;
};

struct PerformanceRequest {
    const Score& score;
    /// Strength of the interpretation at a position, 0 (as written) to 1.
    std::function<double(Tick)> amount;
    std::string character;
};

/// Produces an interpretation. Runs off the audio thread. Must be deterministic: the same request
/// always gives the same performance, so that playback, export and undo agree.
class PerformanceGenerator {
public:
    virtual ~PerformanceGenerator() = default;
    [[nodiscard]] virtual std::string id() const = 0;
    [[nodiscard]] virtual Performance perform(const PerformanceRequest& request) const = 0;
};

/// Plays exactly what is written.
class LiteralPerformer final : public PerformanceGenerator {
public:
    [[nodiscard]] std::string id() const override { return "literal"; }
    [[nodiscard]] Performance perform(const PerformanceRequest& request) const override;
};

/// Interprets with fixed musical rules. This is NOT artificial intelligence and nothing in it was learned
/// from pianists. It shapes phrases in tempo and loudness, brings out the melody, spreads chords slightly,
/// breathes between phrases, and slows down at the end. A trained model can replace it later.
class RulePerformer final : public PerformanceGenerator {
public:
    static constexpr const char* kId = "rules";
    struct Character { const char* id; const char* name; double tempo, dynamics, articulation, spread, voicing; };
    /// The six interpretative characters as rule strengths.
    static const std::vector<Character>& characters();
    [[nodiscard]] std::string id() const override { return kId; }
    [[nodiscard]] Performance perform(const PerformanceRequest& request) const override;
};

} // namespace va
