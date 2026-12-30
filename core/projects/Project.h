#pragma once
/// \file Project.h  Everything a saved project contains, as a plain value.
#include "core/automation/AutomationLane.h"
#include "core/devices/MidiPorts.h"
#include "core/score/Score.h"
#include <map>
#include <memory>
#include <string>

namespace va {

/// Where one track sounds. This is about devices, not music: tracks, channels, parts and musicians
/// stay separate ideas (see docs/architecture/ENSEMBLE_AND_MIDI.md).
struct TrackRoute {
    TrackId track = 0;
    DeviceRef output;  ///< Empty for the internal instrument.
    int channel = -1;  ///< 0 to 15, or -1 to keep the channels in the score.
    int transpose = 0; ///< For transposing or octave-shifted instruments. The score is unchanged.
    [[nodiscard]] bool isDefault() const noexcept { return output.empty() && channel < 0 && transpose == 0; }
    bool operator==(const TrackRoute&) const = default;
};

struct Routing {
    std::vector<TrackRoute> tracks; ///< Tracks without an entry use the default route.
    [[nodiscard]] TrackRoute forTrack(TrackId id) const {
        for (const auto& r : tracks) if (r.track == id) return r;
        return {id, {}, -1, 0};
    }
    void set(const TrackRoute& route) {
        std::erase_if(tracks, [&](const TrackRoute& r) { return r.track == route.track; });
        if (!route.isDefault()) tracks.push_back(route);
    }
    bool operator==(const Routing&) const = default;
};

enum class ContinueMode { NextBar, NextBeat, NextPhrase, CurrentPosition, Beginning };

struct TransportSettings {
    ContinueMode continueMode = ContinueMode::NextBar;
    int countInBars = 0; ///< Before CONTINUE; 0 for none.
    bool operator==(const TransportSettings&) const = default;
};

struct Project {
    std::string title = "Untitled";
    /// Shared and immutable: undo steps that do not touch the score share one copy.
    std::shared_ptr<const Score> score = std::make_shared<const Score>();
    AutomationState automation;
    Routing routing;
    double masterGainDb = 0.0;
    /// Identifier of the selected performance generator.
    std::string performerId = "literal";
    /// Interpretative character, for performers that have them.
    std::string character = "emotional";
    TransportSettings transport;
    /// Top-level sections this version does not know, kept verbatim so saving does not lose them.
    std::map<std::string, std::string> unknownSections;

    /// Copy-on-write access for edits.
    template <typename Fn>
    void editScore(Fn&& fn) {
        auto copy = std::make_shared<Score>(*score);
        fn(*copy);
        copy->sortEvents();
        score = std::move(copy);
    }
    bool operator==(const Project& o) const {
        return title == o.title && (score == o.score || *score == *o.score) && automation == o.automation && routing == o.routing &&
               masterGainDb == o.masterGainDb && performerId == o.performerId && character == o.character && transport == o.transport && unknownSections == o.unknownSections;
    }
};

} // namespace va
