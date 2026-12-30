#include "core/score/MidiConversion.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <map>

namespace va {
namespace {

constexpr std::uint8_t kDrumChannel = 9;
constexpr double kMaxTick = 1e12; // Keeps hostile files from overflowing tick arithmetic.

class TrackBuilder {
public:
    TrackBuilder(Score& score, std::string name) : score_(score) {
        track_.id = score.nextTrackId++;
        track_.name = std::move(name);
    }
    void noteOn(Tick t, std::uint8_t ch, std::uint8_t pitch, std::uint8_t velocity) {
        held_[key(ch, pitch)].push_back(track_.notes.size());
        track_.notes.push_back({score_.nextNoteId++, t, -1, pitch, velocity, 64, ch});
    }
    void noteOff(Tick t, std::uint8_t ch, std::uint8_t pitch, std::uint8_t release) {
        auto& queue = held_[key(ch, pitch)];
        if (queue.empty()) return;
        auto& note = track_.notes[queue.front()];
        queue.pop_front();
        note.duration = std::max<Tick>(t - note.start, 1);
        note.releaseVelocity = release;
    }
    void control(const ControlEvent& e) { track_.controls.push_back(e); }
    [[nodiscard]] bool empty() const { return track_.notes.empty() && track_.controls.empty(); }
    /// Closes notes that never received a note-off and adds the track to the score.
    int finish(Tick end) {
        int unclosed = 0;
        for (auto& n : track_.notes)
            if (n.duration < 0) { n.duration = std::max<Tick>(end - n.start, 1); ++unclosed; }
        track_.muted = !track_.notes.empty() &&
            std::all_of(track_.notes.begin(), track_.notes.end(), [](const Note& n) { return n.channel == kDrumChannel; });
        score_.tracks.push_back(std::move(track_));
        return unclosed;
    }
private:
    static int key(std::uint8_t ch, std::uint8_t pitch) { return ch * 128 + pitch; }
    Score& score_;
    Track track_;
    std::map<int, std::deque<std::size_t>> held_;
};

midi::SmfEvent meta(Tick tick, std::uint8_t type, std::vector<std::uint8_t> data) {
    return {static_cast<std::uint64_t>(tick), 0xFF, type, std::move(data)};
}

midi::SmfEvent tempoEvent(Tick tick, double bpm) {
    const auto micros = static_cast<std::uint32_t>(std::clamp(std::lround(60'000'000.0 / bpm), 1L, 0xFFFFFFL));
    return meta(tick, 0x51, {static_cast<std::uint8_t>(micros >> 16), static_cast<std::uint8_t>(micros >> 8),
                             static_cast<std::uint8_t>(micros)});
}

} // namespace

MidiImport scoreFromSmf(const midi::SmfFile& file) {
    MidiImport result;
    result.warnings = file.warnings;
    auto& score = result.score;
    const bool smpte = file.ticksPerQuarter == 0;
    // SMPTE files have no beats: they are laid out at a constant 120 BPM.
    const double scale = smpte ? static_cast<double>(kPpq) * 2.0 / file.smpteTicksPerSecond
                               : static_cast<double>(kPpq) / file.ticksPerQuarter;
    const auto toTick = [&](std::uint64_t t) {
        return static_cast<Tick>(std::llround(std::min(static_cast<double>(t) * scale, kMaxTick)));
    };
    std::vector<TempoPoint> tempos;
    std::vector<MeterPoint> meters;
    int unclosed = 0;
    bool dropped = false, percussion = false;

    for (const auto& source : file.tracks) {
        std::string name;
        for (const auto& e : source.events)
            if (e.status == 0xFF && e.metaType == 0x03) { name.assign(e.data.begin(), e.data.end()); break; }

        std::map<int, TrackBuilder> builders; // Format 0: one per channel. Format 1: a single one.
        const auto builderFor = [&](int channel) -> TrackBuilder& {
            const int slot = file.format == 0 ? channel : 0;
            const auto found = builders.find(slot);
            if (found != builders.end()) return found->second;
            const auto label = file.format == 0 ? "Channel " + std::to_string(channel + 1) : name;
            return builders.try_emplace(slot, score, label).first->second;
        };
        Tick end = 0;
        for (const auto& e : source.events) {
            const Tick t = toTick(e.tick);
            end = std::max(end, t);
            if (e.status == 0xFF) {
                const auto& d = e.data;
                if (e.metaType == 0x51 && d.size() == 3 && !smpte) {
                    const int micros = (d[0] << 16) | (d[1] << 8) | d[2];
                    if (micros > 0) tempos.push_back({t, 60'000'000.0 / micros, false});
                } else if (e.metaType == 0x58 && d.size() >= 2 && d[1] < 8) {
                    meters.push_back({t, d[0], 1 << d[1]});
                } else if (e.metaType == 0x59 && d.size() == 2) {
                    const int fifths = static_cast<std::int8_t>(d[0]);
                    if (fifths >= -7 && fifths <= 7) score.keys.push_back({t, fifths, d[1] != 0});
                } else if (e.metaType == 0x06) {
                    score.markers.push_back({t, std::string(d.begin(), d.end())});
                } else if (e.metaType != 0x03 && e.metaType != 0x2F && e.metaType != 0x51) {
                    dropped = true;
                }
                continue;
            }
            if (e.status >= 0xF0) { dropped = true; continue; }
            const std::uint8_t kind = e.status & 0xF0u, ch = e.status & 0x0Fu;
            auto& builder = builderFor(ch);
            if (kind == 0x90 && e.data[1] > 0) builder.noteOn(t, ch, e.data[0], e.data[1]);
            else if (kind == 0x90) builder.noteOff(t, ch, e.data[0], 64);
            else if (kind == 0x80) builder.noteOff(t, ch, e.data[0], e.data[1]);
            else builder.control({t, e.status, e.data[0], e.data.size() > 1 ? e.data[1] : std::uint8_t{0}});
        }
        for (auto& [slot, builder] : builders) {
            if (builder.empty()) continue;
            unclosed += builder.finish(end);
            percussion = percussion || score.tracks.back().muted;
        }
    }
    score.tempo = TempoMap(std::move(tempos));
    score.meter = MeterMap(std::move(meters));
    const auto byTick = [](const auto& a, const auto& b) { return a.tick < b.tick; };
    std::stable_sort(score.keys.begin(), score.keys.end(), byTick);
    std::stable_sort(score.markers.begin(), score.markers.end(), byTick);
    score.sortEvents();
    if (unclosed > 0) result.warnings.push_back(std::to_string(unclosed) + " notes had no note-off and were closed at the end of their track");
    if (dropped) result.warnings.push_back("Sysex, lyrics or other text in the file were not imported");
    if (percussion) result.warnings.push_back("Percussion tracks were imported muted");
    if (smpte) result.warnings.push_back("The file uses SMPTE time, so bars and beats are shown at a nominal 120 BPM");
    return result;
}

midi::SmfFile smfFromScore(const Score& score) {
    midi::SmfFile file;
    file.format = 1;
    file.ticksPerQuarter = static_cast<int>(kPpq);
    midi::SmfTrack conductor;
    const auto& points = score.tempo.points();
    for (std::size_t i = 0; i < points.size(); ++i) {
        if (!points[i].rampToNext) { conductor.events.push_back(tempoEvent(points[i].tick, points[i].bpm)); continue; }
        constexpr Tick kStep = kPpq / 8;
        for (Tick t = points[i].tick; t < points[i + 1].tick; t += kStep) {
            const Tick next = std::min(t + kStep, points[i + 1].tick);
            const double seconds = score.tempo.secondsAt(static_cast<double>(next)) - score.tempo.secondsAt(static_cast<double>(t));
            conductor.events.push_back(tempoEvent(t, 60.0 * static_cast<double>(next - t) / (static_cast<double>(kPpq) * seconds)));
        }
    }
    for (const auto& m : score.meter.points()) {
        std::uint8_t power = 0;
        while ((1 << power) < m.denominator) ++power;
        conductor.events.push_back(meta(m.tick, 0x58, {static_cast<std::uint8_t>(m.numerator), power, 24, 8}));
    }
    for (const auto& k : score.keys)
        conductor.events.push_back(meta(k.tick, 0x59, {static_cast<std::uint8_t>(k.fifths), static_cast<std::uint8_t>(k.minor)}));
    for (const auto& m : score.markers)
        conductor.events.push_back(meta(m.tick, 0x06, {m.text.begin(), m.text.end()}));
    const auto byTick = [](const midi::SmfEvent& a, const midi::SmfEvent& b) { return a.tick < b.tick; };
    std::stable_sort(conductor.events.begin(), conductor.events.end(), byTick);
    file.tracks.push_back(std::move(conductor));

    for (const auto& t : score.tracks) {
        midi::SmfTrack out;
        if (!t.name.empty()) out.events.push_back(meta(0, 0x03, {t.name.begin(), t.name.end()}));
        // Listing note-offs, controls, then note-ons makes a stable sort order simultaneous events correctly.
        for (const auto& n : t.notes)
            out.events.push_back({static_cast<std::uint64_t>(n.end()), static_cast<std::uint8_t>(0x80 | n.channel), 0, {n.pitch, n.releaseVelocity}});
        for (const auto& c : t.controls) {
            const auto kind = c.status & 0xF0;
            std::vector<std::uint8_t> data{c.data1};
            if (kind != 0xC0 && kind != 0xD0) data.push_back(c.data2);
            out.events.push_back({static_cast<std::uint64_t>(c.tick), c.status, 0, std::move(data)});
        }
        for (const auto& n : t.notes)
            out.events.push_back({static_cast<std::uint64_t>(n.start), static_cast<std::uint8_t>(0x90 | n.channel), 0, {n.pitch, n.velocity}});
        std::stable_sort(out.events.begin(), out.events.end(), byTick);
        file.tracks.push_back(std::move(out));
    }
    return file;
}

} // namespace va
