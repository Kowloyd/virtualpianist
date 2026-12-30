#include "TestSupport.h"
#include "core/app/Session.h"
#include "core/audio/DiagnosticTone.h"
#include "core/performance/RenderedPerformance.h"
#include "core/score/Phrases.h"
#include "third_party/doctest/doctest.h"
#include <cmath>
#include <map>
#include <set>
using namespace va;

namespace {
constexpr int kBlock = 480; // 10 ms at 48 kHz.
constexpr Tick kBar = 4 * kPpq;
struct Stage {
    RecordingInstrument* recorder = nullptr;
    std::unique_ptr<Session> session;
    std::vector<float> l = std::vector<float>(kBlock), r = std::vector<float>(kBlock);
    explicit Stage(Score score) {
        session = std::make_unique<Session>([this] { auto i = std::make_unique<RecordingInstrument>(); recorder = i.get(); return i; });
        session->prepareAudio(48000.0, kBlock);
        Project p;
        p.score = std::make_shared<const Score>(std::move(score));
        session->store().replace(p, true);
        run(1);
    }
    void run(int blocks) { float* ch[] = {l.data(), r.data()}; for (int i = 0; i < blocks; ++i) session->engine().process({ch, 2, 0, kBlock}); }
    void edit(const std::function<void(Project&)>& f) { session->store().edit("test", f); }
    Transport& t() { return session->transport(); }
    /// Pitch of the first note struck after CONTINUE, and nothing left sounding by STOP.
    int firstNoteAfterContinue(int blocks = 200) {
        t().resume();
        recorder->events.clear();
        run(blocks);
        for (const auto& e : recorder->notes()) if ((e.status & 0xF0) == 0x90) return e.data1;
        return -1;
    }
    int hanging() const {
        std::map<int, int> down;
        for (const auto& e : recorder->events) { if ((e.status & 0xF0) == 0x90) down[e.data1] = 1; if ((e.status & 0xF0) == 0x80) down[e.data1] = 0; }
        int n = 0;
        for (const auto& [k, d] : down) n += d;
        return n;
    }
};
/// One long note per bar whose pitch says which bar it is: bar 1 is 21.
Score bars(int count, MeterMap meter = {}) {
    Score s;
    s.meter = std::move(meter);
    Track t;
    t.id = s.nextTrackId++;
    for (int b = 1; b <= count; ++b) t.notes.push_back({s.nextNoteId++, s.meter.tickOfBar(b), s.meter.tickOfBar(b + 1) - s.meter.tickOfBar(b), static_cast<std::uint8_t>(20 + b), 80, 64, 0});
    s.tracks.push_back(t);
    return s;
}
}

TEST_CASE("STOP in bar 12, CONTINUE from bar 13") {
    Stage s(bars(20));
    s.t().play();
    s.run(11 * 200 + 77); // Bars last 2 s (200 blocks): well inside bar 12.
    CHECK(s.session->position().bar == 12);
    CHECK(s.t().state() == Transport::State::Playing);
    s.t().stop();
    s.run(5);
    CHECK(s.hanging() == 0);
    CHECK(s.session->position().bar == 12); // The place is kept.
    CHECK(s.session->position().lastCompletedBar == 11);
    CHECK(s.t().state() == Transport::State::WaitingForContinue);
    CHECK(s.t().continueTick() == 12 * kBar);
    s.recorder->events.clear();
    s.t().resume();
    s.run(1);
    REQUIRE_FALSE(s.recorder->notes().empty());
    CHECK(s.recorder->notes()[0].data1 == 33);           // Bar 13.
    CHECK(s.recorder->notes()[0].frame % kBlock <= 1);   // At once, not a moment later.
    CHECK(s.session->position().bar == 13);
}
TEST_CASE("STOP exactly on a bar line, or just after it, continues from that bar") {
    const auto score = bars(8);
    const auto from = [&](Tick stopped, ContinueMode m = ContinueMode::NextBar) { return Transport::continuationFrom(score, stopped, 0, m, 200); };
    CHECK(from(2 * kBar) == 2 * kBar);
    CHECK(from(2 * kBar + 150) == 2 * kBar);
    CHECK(from(2 * kBar + 300) == 3 * kBar);
    CHECK(from(3 * kBar - 1) == 3 * kBar);
    CHECK_FALSE(from(8 * kBar - 10).has_value()); // The last bar has no successor.
    CHECK(from(2 * kBar + 1000, ContinueMode::NextBeat) == 2 * kBar + 960);
    CHECK(from(2 * kBar + 1500, ContinueMode::NextBeat) == 2 * kBar + 1920);
    CHECK(from(2 * kBar + 1500, ContinueMode::CurrentPosition) == 2 * kBar + 1500);
    CHECK(from(2 * kBar + 1500, ContinueMode::Beginning) == 0);
}
TEST_CASE("CONTINUE respects changes of time signature") {
    // Three bars of 3/4, then 6/8.
    const auto score = bars(10, MeterMap({{0, 3, 4}, {3 * 3 * kPpq, 6, 8}}));
    const auto next = [&](Tick t) { return *Transport::continuationFrom(score, t, 0, ContinueMode::NextBar, 100); };
    CHECK(next(3 * kPpq + 500) == 6 * kPpq);
    CHECK(next(8 * kPpq) == 9 * kPpq);
    CHECK(next(9 * kPpq + 1000) == 12 * kPpq);
    CHECK(Transport::continuationFrom(score, 9 * kPpq + 500, 0, ContinueMode::NextBeat, 10) == 9 * kPpq + 960);
}
TEST_CASE("CONTINUE after changing tempo, dynamics, Humanize or the score's own tempo") {
    auto score = bars(20);
    score.tempo = TempoMap({{0, 120.0, false}, {3 * kBar, 60.0, true}, {6 * kBar, 150.0, false}});
    for (int change = 0; change < 4; ++change) {
        Stage s(score);
        s.t().play();
        s.run(700); // Inside bar 4.
        REQUIRE(s.session->position().bar == 4);
        s.t().stop();
        s.run(3);
        s.edit([&](Project& p) {
            if (change == 0) p.automation.values[params::kTempoScale] = 1.7;
            if (change == 1) p.automation.values[params::kDynamicsLevel] = 0.5;
            if (change == 2) p.performerId = RulePerformer::kId;
            if (change == 3) { p.performerId = RulePerformer::kId; p.automation.values[params::kHumanizeAmount] = 1.0; p.character = "temperamental"; }
        });
        s.run(2);
        CHECK(s.firstNoteAfterContinue(3) == 25); // Bar 5, immediately.
    }
}
TEST_CASE("PLAY after STOP starts again from the start position") {
    Stage s(bars(20));
    s.t().setStart(4 * kBar);
    s.t().play();
    s.run(250);
    s.t().stop();
    s.run(3);
    s.recorder->events.clear();
    s.t().play();
    s.run(1);
    CHECK(s.recorder->notes()[0].data1 == 25);
}
TEST_CASE("Count-in: clicks for one bar, then the music on the exact sample") {
    Stage s(bars(20));
    s.edit([](Project& p) { p.transport.countInBars = 1; });
    s.t().play();
    s.run(250);
    s.t().stop();
    s.run(3);
    s.recorder->events.clear();
    const auto from = s.recorder->clock;
    s.t().resume();
    int clicks = 0;
    bool quiet = true;
    for (int i = 0; i < 199; ++i) {
        s.run(1);
        CHECK(s.t().state() == Transport::State::CountIn);
        const float loud = *std::max_element(s.l.begin(), s.l.end());
        if (loud > 0.05f && quiet) ++clicks;
        quiet = loud < 0.05f;
    }
    CHECK(clicks == 4);
    CHECK(s.recorder->notes().empty());
    s.run(3);
    REQUIRE_FALSE(s.recorder->notes().empty());
    CHECK(s.recorder->notes()[0].frame - from == 96000);
    CHECK(s.recorder->notes()[0].data1 == 23);
    CHECK(s.t().state() == Transport::State::Playing);
}
TEST_CASE("Count-in can be stopped, and CONTINUE then goes to the same bar") {
    Stage s(bars(20));
    s.edit([](Project& p) { p.transport.countInBars = 2; });
    s.t().play(); s.run(250); s.t().stop(); s.run(2);
    s.t().resume(); s.run(50);
    s.t().stop(); s.run(2);
    CHECK(s.t().continueTick() == 2 * kBar);
}
TEST_CASE("Pressing STOP twice does not lose the place") {
    Stage s(bars(20));
    s.t().play(); s.run(250); s.t().stop(); s.run(2); s.t().stop();
    CHECK(s.t().continueTick() == 2 * kBar);
    s.t().setStart(0); // Choosing a new place does cancel it.
    CHECK_FALSE(s.t().continueTick().has_value());
}
TEST_CASE("Changing tempo while a note sounds neither cuts nor repeats it") {
    Stage s(bars(6));
    s.t().play();
    s.run(100);
    for (int i = 0; i < 30; ++i) { s.edit([&](Project& p) { p.automation.values[params::kTempoScale] = 1.0 + 0.01 * i; }); s.run(1); }
    const auto n = s.recorder->notes();
    CHECK(n.size() == 1);
    s.run(3000);
    CHECK(s.recorder->notes().size() == 12);
    CHECK(s.hanging() == 0);
}
TEST_CASE("Deleting, muting or rerouting a sounding note releases it") {
    for (int how = 0; how < 3; ++how) {
        Stage s(bars(6));
        s.t().play();
        s.run(100);
        CHECK(s.hanging() == 1);
        s.edit([&](Project& p) {
            if (how == 2) { p.routing.set({1, {"x", "Elsewhere"}, -1, 0}); return; }
            p.editScore([&](Score& x) { if (how == 0) x.tracks[0].notes.erase(x.tracks[0].notes.begin()); else x.tracks[0].muted = true; });
        });
        s.run(2);
        CHECK(s.hanging() == 0);
    }
}
TEST_CASE("Solo silences other tracks; mute wins over solo") {
    Score score = scaleScore(4);
    auto second = score.tracks[0];
    second.id = score.nextTrackId++;
    for (auto& n : second.notes) { n.id = score.nextNoteId++; n.pitch = static_cast<std::uint8_t>(n.pitch + 40); }
    score.tracks.push_back(second);
    score.tracks[1].solo = true;
    CHECK_FALSE(isAudible(score, score.tracks[0]));
    CHECK(isAudible(score, score.tracks[1]));
    score.tracks[1].muted = true;
    CHECK_FALSE(isAudible(score, score.tracks[1]));
}
TEST_CASE("Position: beat, section, progress and both tempos") {
    auto score = bars(8);
    score.markers = {{0, "A"}, {4 * kBar, "B"}};
    Stage s(score);
    s.session->setPerformanceBpm(90.0);
    s.t().setStart(5 * kBar + 2 * kPpq + 300);
    s.run(2);
    const auto p = s.session->position();
    CHECK(p.bar == 6);
    CHECK(p.beat == 3);
    CHECK(p.sixteenth == 2);
    CHECK(p.section == "B");
    CHECK(p.totalBars == 8);
    CHECK(p.progress == doctest::Approx((5 * 3840 + 2220) / 30720.0).epsilon(0.001));
    CHECK(p.scoreBpm == doctest::Approx(120.0));
    CHECK(p.performanceBpm == doctest::Approx(90.0));
}
TEST_CASE("Tap tempo") {
    TapTempo t;
    CHECK_FALSE(t.tap(10.0).has_value());
    CHECK(*t.tap(10.5) == doctest::Approx(120.0));
    CHECK(*t.tap(11.02) == doctest::Approx(117.6).epsilon(0.01));
    CHECK_FALSE(t.tap(20.0).has_value());
}
TEST_CASE("Dynamics: order is preserved at every setting and nothing collapses at the limits") {
    for (double level : {0.3, 0.6, 1.0, 1.4, 2.0})
        for (double range : {0.5, 1.0, 1.8}) {
            int previous = 0;
            for (int v = 1; v < 128; ++v) { const int m = mapDynamics(static_cast<std::uint8_t>(v), level, range, 70.0); CHECK(m >= previous); previous = m; }
        }
    for (int v = 1; v < 128; ++v) CHECK(mapDynamics(static_cast<std::uint8_t>(v), 1.0, 1.0, 64.0) == v); // Neutral changes nothing.
    CHECK(mapDynamics(110, 2.0, 1.0, 70.0) > mapDynamics(90, 2.0, 1.0, 70.0)); // An offset would clip both to 127.
    CHECK(mapDynamics(70, 1.0, 0.0, 70.0) == mapDynamics(20, 1.0, 0.0, 70.0));
}
namespace {
Score melodyWithChords() {
    Score s;
    s.tempo = TempoMap({{0, 100.0, false}});
    Track right, left;
    right.id = s.nextTrackId++; left.id = s.nextTrackId++;
    for (int b = 0; b < 16; ++b) {
        const Tick at = b * kBar;
        if (b % 4 == 3) right.notes.push_back({s.nextNoteId++, at, 3 * kPpq, 72, 70, 64, 0});
        else for (int q = 0; q < 4; ++q) right.notes.push_back({s.nextNoteId++, at + q * kPpq, kPpq, static_cast<std::uint8_t>(72 + (b + q) % 7), 70, 64, 0});
        for (const int p : {48, 55, 64}) left.notes.push_back({s.nextNoteId++, at, kBar, static_cast<std::uint8_t>(p), 70, 64, 1});
    }
    s.tracks = {right, left};
    s.sortEvents();
    return s;
}
RenderedPerformance interpret(double amount, const char* character) {
    static std::vector<std::unique_ptr<Project>> keep; // Results point into the project.
    keep.push_back(std::make_unique<Project>());
    auto& p = *keep.back();
    p.score = std::make_shared<const Score>(melodyWithChords());
    p.character = character;
    p.automation.values[params::kHumanizeAmount] = amount;
    return renderPerformance(p, ParameterRegistry::createDefault(), RulePerformer{});
}
}
TEST_CASE("Phrases are found at the long notes") {
    CHECK(findPhrases(melodyWithChords()) == std::vector<Tick>{0, 4 * kBar, 8 * kBar, 12 * kBar});
    CHECK(findPhrases(Score{}).empty());
}
TEST_CASE("Humanize: zero is exactly as written, and results are repeatable") {
    for (const auto& n : interpret(0.0, "emotional").notes) {
        CHECK(n.velocity == 70);
        CHECK(n.onSeconds == doctest::Approx(static_cast<double>(n.note->start) / 960.0 * 0.6));
    }
    const auto a = interpret(0.7, "rich"), b = interpret(0.7, "rich");
    for (std::size_t i = 0; i < a.notes.size(); ++i) { CHECK(a.notes[i].onSeconds == b.notes[i].onSeconds); CHECK(a.notes[i].velocity == b.notes[i].velocity); }
}
TEST_CASE("Humanize: follows the music, and characters differ") {
    const auto e = interpret(1.0, "emotional"), calm = interpret(1.0, "restrained");
    // The melody leads its chord and is louder.
    std::map<Tick, double> lead;
    for (const auto& n : e.notes) if (n.track->id == 1) lead[n.note->start] = n.onSeconds;
    for (const auto& n : e.notes) if (n.track->id == 2) {
        CHECK(n.onSeconds > lead[n.note->start]);
        CHECK(n.onSeconds - lead[n.note->start] < 0.045);
        CHECK(n.velocity < 70 + 10);
    }
    // Phrases move in the middle and yield at the end; the piece broadens at its close.
    CHECK(e.tempo.bpmAt(2 * 3840) > e.tempo.bpmAt(4 * 3840 - 400));
    CHECK(e.tempo.bpmAt(16 * 3840 - 100) < 0.85 * 100.0);
    // The overall length stays close to the written one.
    CHECK(e.tempo.secondsAt(12 * 3840) == doctest::Approx(12 * 2.4).epsilon(0.04));
    const auto spread = [](const RenderedPerformance& r) { double lo = 1e9, hi = 0; for (int t = 0; t < 61440; t += 240) { lo = std::min(lo, r.tempo.bpmAt(t)); hi = std::max(hi, r.tempo.bpmAt(t)); } return hi - lo; };
    CHECK(spread(e) > 2.0 * spread(calm));
    std::set<std::vector<int>> distinct;
    for (const auto& c : RulePerformer::characters()) { std::vector<int> v; for (const auto& n : interpret(1.0, c.id).notes) v.push_back(n.velocity); distinct.insert(v); }
    CHECK(distinct.size() == 6);
}
TEST_CASE("The performed MIDI export contains the interpretation") {
    TempDir dir;
    Session s([] { return std::make_unique<DiagnosticTone>(); });
    Project p;
    p.score = std::make_shared<const Score>(melodyWithChords());
    p.performerId = RulePerformer::kId;
    p.automation.values[params::kHumanizeAmount] = 1.0;
    s.store().replace(p, true);
    const auto expected = renderPerformance(p, s.parameters(), RulePerformer{});
    REQUIRE(s.exportMidi(dir.path / "x.mid", true).ok());
    REQUIRE(s.open(dir.path / "x.mid").ok());
    const auto& back = *s.store().project().score;
    REQUIRE(back.noteCount() == expected.notes.size());
    const auto& last = back.tracks[0].notes.back();
    double lastOn = 0;
    for (const auto& n : expected.notes) if (n.track->id == 1) lastOn = std::max(lastOn, n.onSeconds);
    CHECK(back.tempo.secondsAt(static_cast<double>(last.start)) == doctest::Approx(lastOn).epsilon(0.001));
}
