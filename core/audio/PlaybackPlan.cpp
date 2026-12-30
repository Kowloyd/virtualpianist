#include "core/audio/PlaybackPlan.h"
#include "core/performance/RenderedPerformance.h"
#include "core/score/Phrases.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>

namespace va {

void ControllerSnapshot::apply(const PlanEvent& e) noexcept {
    auto& ch = channels[static_cast<std::size_t>(e.destination * 16 + (e.status & 0x0F))];
    switch (e.status & 0xF0) {
        case 0xB0:
            for (std::size_t i = 0; i < kControllers.size(); ++i)
                if (kControllers[i] == e.data1) ch.cc[i] = e.data2;
            break;
        case 0xC0: ch.program = e.data1; break;
        case 0xE0: ch.bendLow = e.data1; ch.bendHigh = e.data2; break;
        default: break;
    }
}

void TouchedControls::add(const PlanEvent& e) noexcept {
    destinations |= 1u << e.destination;
    auto& bits = channels[static_cast<std::size_t>(e.destination * 16 + (e.status & 0x0F))];
    const int kind = e.status & 0xF0;
    if (kind == 0xC0) bits |= kProgram;
    if (kind == 0xE0) bits |= kBend;
    if (kind == 0xB0)
        for (std::size_t i = 0; i < ControllerSnapshot::kControllers.size(); ++i)
            if (ControllerSnapshot::kControllers[i] == e.data1) bits = static_cast<std::uint16_t>(bits | (1u << i));
}

void TouchedControls::merge(const TouchedControls& o) noexcept {
    destinations |= o.destinations;
    for (std::size_t i = 0; i < channels.size(); ++i) channels[i] |= o.channels[i];
}

namespace {
struct SoundingNote { double on, off; std::uint8_t velocity, releaseVelocity; };

/// Keeps one key from being struck while it is still down: the earlier note ends first.
void resolveOverlaps(std::vector<SoundingNote>& notes) {
    std::stable_sort(notes.begin(), notes.end(), [](const auto& a, const auto& b) { return a.on < b.on; });
    std::vector<SoundingNote> out;
    for (const auto& n : notes) {
        if (!out.empty() && n.on - out.back().on < 1e-4) { // The same key struck twice at once is one note.
            out.back().off = std::max(out.back().off, n.off);
            out.back().velocity = std::max(out.back().velocity, n.velocity);
            continue;
        }
        if (!out.empty()) out.back().off = std::min(out.back().off, n.on);
        out.push_back(n);
    }
    notes = std::move(out);
}
} // namespace

PlaybackPlan PlaybackPlan::compile(const Project& project, const ParameterRegistry& registry,
                                   const PerformanceGenerator& performer, double sampleRate,
                                   const DestinationResolver& resolve) {
    PlaybackPlan plan;
    plan.sampleRate_ = sampleRate;
    const Score& score = *project.score;
    const auto rendered = renderPerformance(project, registry, performer);
    plan.tempo_ = rendered.tempo;

    // Where each track goes. An unreachable device silences its tracks instead of surprising the
    // player with sound from somewhere else.
    struct Path { int destination, channel, transpose; };
    const auto pathOf = [&](const Track& track) -> std::optional<Path> {
        if (!isAudible(score, track)) return std::nullopt;
        const auto route = project.routing.forTrack(track.id);
        if (route.output.empty()) return Path{0, route.channel, route.transpose};
        const int d = resolve ? resolve(route.output) : 0;
        if (d <= 0 || d >= kMaxDestinations) return std::nullopt;
        return Path{d, route.channel, route.transpose};
    };

    std::map<int, std::vector<SoundingNote>> keys; // One per destination, channel and pitch.
    std::map<const Track*, std::optional<Path>> paths;
    for (const auto& track : score.tracks) paths[&track] = pathOf(track);
    for (const auto& n : rendered.notes) {
        const auto& path = paths[n.track];
        if (!path) continue;
        const int pitch = n.note->pitch + path->transpose;
        if (pitch < 0 || pitch > 127) continue;
        const int channel = path->channel >= 0 ? path->channel : n.note->channel;
        keys[(path->destination * 16 + channel) * 128 + pitch].push_back({n.onSeconds, n.offSeconds, n.velocity, n.note->releaseVelocity});
    }

    struct Ordered { PlanEvent event; int order; };
    std::vector<Ordered> ordered;
    const auto toSample = [&](double seconds) { return static_cast<std::int64_t>(std::llround(seconds * sampleRate)); };
    for (auto& [key, notes] : keys) {
        resolveOverlaps(notes);
        const auto destination = static_cast<std::uint8_t>(key / 2048);
        const auto channel = static_cast<std::uint8_t>(key / 128 % 16), pitch = static_cast<std::uint8_t>(key % 128);
        for (const auto& n : notes) {
            const auto on = toSample(n.on);
            const auto off = std::max(on + 1, toSample(n.off));
            ordered.push_back({{on, static_cast<std::uint8_t>(0x90 | channel), pitch, n.velocity, destination}, 2});
            ordered.push_back({{off, static_cast<std::uint8_t>(0x80 | channel), pitch, n.releaseVelocity, destination}, 0});
        }
    }
    for (const auto& track : score.tracks) {
        const auto& path = paths[&track];
        if (!path) continue;
        for (const auto& c : track.controls) {
            const auto status = path->channel >= 0 ? static_cast<std::uint8_t>((c.status & 0xF0) | path->channel) : c.status;
            ordered.push_back({{toSample(plan.tempo_.secondsAt(static_cast<double>(c.tick))), status, c.data1, c.data2,
                                static_cast<std::uint8_t>(path->destination)}, 1});
        }
    }
    // At one instant: releases, then controllers, then attacks.
    std::stable_sort(ordered.begin(), ordered.end(), [](const Ordered& a, const Ordered& b) {
        return a.event.sample != b.event.sample ? a.event.sample < b.event.sample : a.order < b.order;
    });

    plan.events_.reserve(ordered.size());
    ControllerSnapshot running;
    for (const auto& o : ordered) {
        if (plan.events_.size() % kCheckpointInterval == 0) plan.checkpoints_.push_back(running);
        running.apply(o.event);
        plan.touched_.add(o.event);
        plan.events_.push_back(o.event);
    }
    if (plan.checkpoints_.empty()) plan.checkpoints_.push_back(running);
    plan.length_ = plan.events_.empty() ? 0 : plan.events_.back().sample;
    return plan;
}

std::int64_t PlaybackPlan::sampleAt(double tick) const noexcept {
    return static_cast<std::int64_t>(std::llround(tempo_.secondsAt(tick) * sampleRate_));
}

std::size_t PlaybackPlan::firstEventAt(std::int64_t sample) const noexcept {
    const auto it = std::lower_bound(events_.begin(), events_.end(), sample,
                                     [](const PlanEvent& e, std::int64_t s) { return e.sample < s; });
    return static_cast<std::size_t>(it - events_.begin());
}

ControllerSnapshot PlaybackPlan::controllersBefore(std::size_t index) const noexcept {
    index = std::min(index, events_.size());
    const auto slot = std::min(index / kCheckpointInterval, checkpoints_.size() - 1);
    auto state = checkpoints_[slot];
    for (std::size_t i = slot * kCheckpointInterval; i < index; ++i) state.apply(events_[i]);
    return state;
}

} // namespace va
