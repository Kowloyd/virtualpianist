#include "TestSupport.h"
#include "core/automation/Parameters.h"
#include "core/common/FileIO.h"
#include "core/notation/Engraver.h"
#include "core/performance/RenderedPerformance.h"
#include "core/score/Hands.h"
#include "core/score/Markings.h"
#include "core/score/MidiConversion.h"
#include "third_party/doctest/doctest.h"
#include <map>
#include <numeric>
#include <random>
using namespace va;
using namespace va::notation;

namespace {
Score demo() {
    const auto bytes = readFile(VA_DEMO);
    REQUIRE(bytes.ok());
    return scoreFromSmf(midi::parseSmf(bytes.value()).value()).score;
}
std::map<NoteId, RenderedNote> play(const Score& s, const std::function<void(Project&)>& change = {}) {
    static std::vector<std::unique_ptr<Project>> keep;
    keep.push_back(std::make_unique<Project>());
    keep.back()->score = std::make_shared<const Score>(s);
    if (change) change(*keep.back());
    std::map<NoteId, RenderedNote> out;
    for (const auto& n : renderPerformance(*keep.back(), ParameterRegistry::createDefault(), LiteralPerformer{}).notes) out[n.note->id] = n;
    return out;
}
double mean(const std::map<NoteId, RenderedNote>& m, Tick from, Tick to) { double s = 0; int n = 0; for (const auto& [id, r] : m) if (r.note->start >= from && r.note->start < to) { s += r.velocity; ++n; } return n > 0 ? s / n : 0; }
}

TEST_CASE("Hands: two tracks, one shared track, and other instruments") {
    const auto two = demo();
    auto hands = findHands(two);
    CHECK(hands.found());
    for (const auto& n : two.tracks[0].notes) CHECK(hands.of(n.id) == Hand::Right);
    for (const auto& n : two.tracks[1].notes) CHECK(hands.of(n.id) == Hand::Left);

    // The same piece on a single track must be divided the same way, or nearly.
    Score one = two;
    auto& all = one.tracks[0].notes;
    all.insert(all.end(), one.tracks[1].notes.begin(), one.tracks[1].notes.end());
    one.tracks.pop_back();
    one.sortEvents();
    const auto divided = findHands(one);
    int same = 0;
    for (const auto& [id, h] : hands.notes) same += divided.of(id) == h ? 1 : 0;
    CHECK(same >= 106); // Of 112.

    Score violin = scaleScore(5);
    violin.tracks[0].controls = {{0, 0xC0, 40, 0}};
    CHECK_FALSE(findHands(violin).found());
    CHECK_FALSE(findHands(Score{}).found());
}
TEST_CASE("Hands: each has its own volume") {
    const auto s = demo();
    const auto plain = play(s), louder = play(s, [](Project& p) { p.automation.values[params::kLeftHand] = 1.6; p.automation.values[params::kRightHand] = 0.6; });
    for (const auto& [id, n] : plain) { if (n.track->id == 2) CHECK(louder.at(id).velocity > n.velocity + 5); else CHECK(louder.at(id).velocity < n.velocity - 5); }
}
TEST_CASE("Spelling follows the key") {
    CHECK(spell(60, 0).step == 35); CHECK(spell(60, 0).alter == 0);
    CHECK(spell(61, 2).alter == 1); CHECK(spell(61, 2).step == 35);   // C sharp in D major.
    CHECK(spell(61, -4).alter == -1); CHECK(spell(61, -4).step == 36); // D flat in A flat major.
    CHECK(spell(66, 1).alter == 1);
    CHECK(spell(68, 0, true).step == 39); CHECK(spell(68, 0, true).alter == 1); // G sharp in A minor.
    CHECK(spell(70, 0).alter == -1);
    CHECK(spell(70, -2).alter == -1);
    CHECK(spell(59, -7).step == 35); CHECK(spell(59, -7).alter == -1);  // C flat belongs to the higher octave.
    CHECK(spell(72, 7).step == 41); CHECK(spell(72, 7).alter == 1);     // B sharp belongs to the lower one.
    for (int f = -7; f <= 7; ++f) for (int p = 0; p < 128; ++p) {
        const auto s = spell(p + 12, f);
        static constexpr int semitone[] = {0, 2, 4, 5, 7, 9, 11};
        CHECK(s.step / 7 * 12 + semitone[s.step % 7] + s.alter == p + 12);
        CHECK(std::abs(s.alter) <= 2);
    }
}
TEST_CASE("Durations split into values that add up") {
    CHECK(splitDuration(0, 2880, 960) == std::vector<Tick>{2880});
    CHECK(splitDuration(480, 960, 960) == std::vector<Tick>{480, 480});
    CHECK(splitDuration(960, 1920, 960) == std::vector<Tick>{1920});
    CHECK(splitDuration(0, 640, 960) == std::vector<Tick>{640});
    std::mt19937 rng(5);
    for (int i = 0; i < 20000; ++i) {
        const Tick beat = i % 3 == 0 ? 1440 : 960, unit = i % 2 == 0 ? 120 : 160, offset = static_cast<Tick>(rng() % 24) * unit, length = static_cast<Tick>(1 + rng() % 30) * unit;
        const auto v = splitDuration(offset, length, beat);
        REQUIRE(std::accumulate(v.begin(), v.end(), Tick{0}) == length);
        REQUIRE(*std::min_element(v.begin(), v.end()) > 0);
    }
}
TEST_CASE("Uneven playing is written evenly") {
    Score s;
    Track t; t.id = 1;
    const Tick played[][2] = {{12, 900}, {950, 420}, {1450, 440}, {1931, 1850}, {3850, 300}, {4165, 290}, {4470, 300}}; // Quarter, two eighths, half, triplet.
    for (const auto& [start, length] : played) t.notes.push_back({s.nextNoteId++, start, length, 72, 80, 64, 0});
    s.tracks.push_back(t);
    std::vector<const Note*> notes;
    for (const auto& n : s.tracks[0].notes) notes.push_back(&n);
    const auto shown = prepareStaff(s, notes);
    const std::vector<Tick> starts{0, 960, 1440, 1920, 3840, 4160, 4480};
    REQUIRE(shown.size() == 7);
    for (std::size_t i = 0; i < 7; ++i) { CHECK(shown[i].start == starts[i]); if (i < 6) CHECK(shown[i].end == starts[i + 1]); CHECK(shown[i].voice == 0); }
}
TEST_CASE("A held note under a moving line gets its own voice") {
    Score s;
    Track t; t.id = 1;
    t.notes.push_back({1, 0, 3840, 60, 80, 64, 0});
    for (int i = 0; i < 4; ++i) t.notes.push_back({static_cast<NoteId>(i + 2), i * 960, 960, static_cast<std::uint8_t>(72 + i), 80, 64, 0});
    s.tracks.push_back(t);
    s.sortEvents();
    std::vector<const Note*> notes;
    for (const auto& n : s.tracks[0].notes) notes.push_back(&n);
    for (const auto& n : prepareStaff(s, notes)) { CHECK(n.voice == (n.id == 1 ? 1 : 0)); if (n.id == 1) CHECK(n.end == 3840); }
}
TEST_CASE("Engraving the demo: two staves, all bars, every note can be clicked") {
    const auto s = demo();
    const auto page = engrave(s, {110, {}});
    REQUIRE(page.systems.size() >= 2);
    CHECK(page.systems.front().staves.size() == 2);
    CHECK(page.systems.back().lastBar == 16);
    int bar = 1;
    for (const auto& sys : page.systems) { CHECK(sys.firstBar == bar); bar = sys.lastBar + 1; CHECK(sys.right <= 110.0f); CHECK(std::is_sorted(sys.stops.begin(), sys.stops.end(), [](const auto& a, const auto& b) { return a.tick < b.tick && a.x < b.x; })); }
    std::set<NoteId> clickable;
    for (const auto& b : page.boxes) if (b.ref.kind == Ref::Kind::Note) { CHECK(page.hit(b.x + b.w / 2, b.y + b.h / 2).kind == Ref::Kind::Note); clickable.insert(b.ref.id); }
    CHECK(clickable.size() == 112);
    for (const auto& b : page.boxes) { CHECK(b.x >= 0.0f); CHECK(b.x + b.w <= 112.0f); CHECK(b.y >= 0.0f); CHECK(b.y + b.h <= page.height); }
    const int second = page.systemAt(page.systems[1].stops.front().tick);
    CHECK(second == 1);
    CHECK(page.tickAt(0, page.xOf(0, 2880.0)) == 2880);
}
TEST_CASE("Notes stand on the right lines") {
    // Pitch, and height from the top line of its staff: E4 and G2 are the bottom lines, F5 and A3 the top ones.
    const auto height = [](int pitch, bool bass) {
        Score s;
        Track t; t.id = 1;
        t.controls = {{0, 0xC0, 40, 0}}; // A violin, so that there is one staff.
        t.notes = {{1, 0, 3840, static_cast<std::uint8_t>(pitch), 80, 64, 0}};
        if (bass) for (int i = 0; i < 9; ++i) t.notes.push_back({static_cast<NoteId>(i + 2), 3840 * (i + 1), 3840, 40, 80, 64, 0});
        else for (int i = 0; i < 9; ++i) t.notes.push_back({static_cast<NoteId>(i + 2), 3840 * (i + 1), 3840, 80, 80, 64, 0});
        s.tracks.push_back(t);
        const auto page = engrave(s, {100, {}});
        for (const auto& y : page.symbols) if (y.ref.kind == Ref::Kind::Note && y.ref.id == 1) return y.y - page.systems[0].staves[0].y;
        return -99.0f;
    };
    CHECK(height(77, false) == doctest::Approx(0.0f)); CHECK(height(64, false) == doctest::Approx(4.0f)); CHECK(height(67, false) == doctest::Approx(3.0f)); CHECK(height(60, false) == doctest::Approx(5.0f));
    CHECK(height(57, true) == doctest::Approx(0.0f)); CHECK(height(43, true) == doctest::Approx(4.0f)); CHECK(height(53, true) == doctest::Approx(1.0f)); CHECK(height(60, true) == doctest::Approx(-1.0f));
}
TEST_CASE("The demo is written as a waltz: quarters in the accompaniment, no stray rests") {
    const auto page = engrave(demo(), {110, {}});
    int rests = 0;
    for (const auto& y : page.symbols) if (y.code >= 0xE4E3 && y.code <= 0xE4E9) ++rests;
    CHECK(rests == 0);
}
TEST_CASE("Engraving survives any music and any width") {
    std::mt19937 rng(11);
    for (int round = 0; round < 300; ++round) {
        Score s;
        const MeterPoint meters[] = {{0, 4, 4}, {0, 3, 4}, {0, 6, 8}, {0, 7, 8}, {0, 2, 2}, {0, 12, 8}, {0, 5, 16}};
        s.meter = MeterMap({meters[rng() % 7], {static_cast<Tick>(rng() % 9000), 5, 4}});
        s.keys = {{0, static_cast<int>(rng() % 15) - 7, false}, {4000, static_cast<int>(rng() % 15) - 7, false}};
        for (unsigned k = 0; k < 1 + rng() % 3; ++k) {
            Track t; t.id = s.nextTrackId++;
            for (unsigned i = 0; i < rng() % 60; ++i) t.notes.push_back({s.nextNoteId++, static_cast<Tick>(rng() % 20000), static_cast<Tick>(1 + rng() % 5000), static_cast<std::uint8_t>(rng() % 128), 80, 64, 0, static_cast<std::uint8_t>(rng() % 64)});
            s.tracks.push_back(t);
        }
        for (int i = 0; i < 4 && s.nextNoteId > 2; ++i) {
            s.dynamics.push_back({static_cast<Tick>(rng() % 20000), 0, static_cast<DynamicLevel>(rng() % 9)});
            s.hairpins.push_back({static_cast<Tick>(rng() % 9000), 9000 + static_cast<Tick>(rng() % 9000), 0, rng() % 2 == 0});
            s.slurs.push_back({1 + static_cast<NoteId>(rng() % (s.nextNoteId - 1)), 1 + static_cast<NoteId>(rng() % (s.nextNoteId - 1))});
        }
        s.sortEvents();
        const auto page = engrave(s, {static_cast<float>(20 + rng() % 200), {}});
        std::size_t heads = 0;
        for (const auto& b : page.boxes) { REQUIRE(std::isfinite(b.x + b.y + b.w + b.h)); heads += b.ref.kind == Ref::Kind::Note ? 1 : 0; }
        if (s.noteCount() > 0) CHECK(heads > 0);
    }
}
TEST_CASE("Dynamics: a mark sets the level and keeps the balance inside chords") {
    auto s = demo();
    const Tick bar = 2880;
    setDynamic(s, 0, 0, DynamicLevel::Pp);
    setDynamic(s, 8 * bar, 0, DynamicLevel::Ff);
    const auto p = play(s);
    CHECK(mean(p, 0, 8 * bar) == doctest::Approx(30).epsilon(0.12));
    CHECK(mean(p, 8 * bar, 16 * bar) == doctest::Approx(105).epsilon(0.05));
    // Melody (74 as recorded) still stands above the accompaniment (42).
    CHECK(p.at(s.tracks[0].notes[0].id).velocity > p.at(s.tracks[1].notes[1].id).velocity);
    setDynamic(s, 0, 0, DynamicLevel::F);
    CHECK(s.dynamics.size() == 2); // Replaced, not added.
}
TEST_CASE("Dynamics: hairpins lead to the next level, or change by themselves") {
    Score s = scaleScore(32);
    setDynamic(s, 0, 0, DynamicLevel::P);
    addHairpin(s, 4 * 3840, 6 * 3840, 0, true);
    setDynamic(s, 6 * 3840, 0, DynamicLevel::F);
    auto p = play(s);
    int previous = 0;
    for (int i = 16; i <= 24; ++i) { const int v = p.at(static_cast<NoteId>(i + 1)).velocity; CHECK(v >= previous); previous = v; }
    CHECK(p.at(16).velocity == 44);
    CHECK(p.at(25).velocity == 88);
    CHECK(p.at(21).velocity > 55);
    s.dynamics.pop_back();
    p = play(s);
    CHECK(p.at(32).velocity > 60); // Stays louder afterwards.
    s.hairpins[0].crescendo = false;
    CHECK(play(s).at(32).velocity < 40);
}
TEST_CASE("Dynamics can belong to one part") {
    auto s = demo();
    const auto before = play(s);
    setDynamic(s, 0, 2, DynamicLevel::Ff);
    const auto after = play(s);
    for (const auto& [id, n] : before) { if (n.track->id == 1) CHECK(after.at(id).velocity == n.velocity); else CHECK(after.at(id).velocity > n.velocity); }
}
TEST_CASE("Articulation changes length and loudness") {
    const Score base = scaleScore(8);
    const auto plain = play(base);
    const auto with = [&](Articulation a) { Score s = base; toggleArticulation(s, {3}, a); return play(s); };
    const auto length = [](const RenderedNote& n) { return n.offSeconds - n.onSeconds; };
    CHECK(length(with(Articulation::Staccato).at(3)) == doctest::Approx(0.25));
    CHECK(length(with(Articulation::Staccatissimo).at(3)) == doctest::Approx(0.125));
    CHECK(with(Articulation::Accent).at(3).velocity > plain.at(3).velocity + 8);
    CHECK(with(Articulation::Marcato).at(3).velocity > with(Articulation::Accent).at(3).velocity);
    CHECK(with(Articulation::Staccato).at(4).velocity == plain.at(4).velocity);
    const auto held = with(Articulation::Fermata);
    CHECK(length(held.at(3)) == doctest::Approx(1.0).epsilon(0.02));
    CHECK(held.at(4).onSeconds - plain.at(4).onSeconds == doctest::Approx(0.5).epsilon(0.02)); // The music waits.
    CHECK(length(held.at(5)) == doctest::Approx(0.5).epsilon(0.02));

    Score s = base;
    toggleArticulation(s, {1, 2}, Articulation::Staccato);
    toggleArticulation(s, {1, 2}, Articulation::Staccatissimo);
    CHECK(s.tracks[0].notes[0].articulations == static_cast<int>(Articulation::Staccatissimo));
    toggleArticulation(s, {1, 2}, Articulation::Staccatissimo);
    CHECK(s.tracks[0].notes[0].articulations == 0);
}
TEST_CASE("A slur joins its notes") {
    Score s = scaleScore(8);
    for (auto& n : s.tracks[0].notes) n.duration = 600;
    const auto detached = play(s);
    CHECK(detached.at(2).offSeconds < detached.at(3).onSeconds - 0.1);
    addSlur(s, 1, 5);
    const auto joined = play(s);
    for (NoteId i = 1; i < 5; ++i) CHECK(joined.at(i).offSeconds >= joined.at(i + 1).onSeconds);
    CHECK(joined.at(5).offSeconds < joined.at(6).onSeconds - 0.1);
    s.tracks[0].notes.pop_back();
    s.tracks[0].notes.erase(s.tracks[0].notes.begin());
    s.sortEvents();
    CHECK(s.slurs.empty()); // Its first note is gone.
}
TEST_CASE("Tempo marks: set, slow down and return, remove") {
    Score s = scaleScore(32);
    setTempo(s, 3840, 80.0);
    CHECK(s.tempo.bpmAt(3839) == doctest::Approx(120.0));
    CHECK(s.tempo.bpmAt(5000) == doctest::Approx(80.0));
    addTempoChange(s, 2 * 3840, 3 * 3840, 0.7);
    CHECK(s.tempo.bpmAt(3 * 3840 - 1) == doctest::Approx(56.0));
    CHECK(s.tempo.bpmAt(3 * 3840) == doctest::Approx(80.0));
    auto labels = tempoLabels(s);
    REQUIRE(labels.size() == 4); // 120, 80, rit., and 80 again.
    CHECK(labels[2].kind == TempoLabel::Kind::Slower);
    CHECK(labels[2].end == 3 * 3840 - 1);
    removeTempo(s, 2 * 3840);
    CHECK(s.tempo.bpmAt(3 * 3840 - 1) == doctest::Approx(80.0));
    CHECK(tempoLabels(s).size() == 2);
    removeTempo(s, 3840);
    removeTempo(s, 0); // The first tempo cannot be removed.
    CHECK(tempoLabels(s).size() == 1);
}
TEST_CASE("Without markings nothing changes") {
    const auto s = demo();
    CHECK(applyMarkings(s).score == s);
}
