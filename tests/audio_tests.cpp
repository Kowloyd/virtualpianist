#include "TestSupport.h"
#include "core/audio/DiagnosticTone.h"
#include "core/audio/OfflineRenderer.h"
#include "core/common/FileIO.h"
#include "third_party/doctest/doctest.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <thread>
using namespace va;

namespace {
const auto registry = ParameterRegistry::createDefault();
Project projectOf(Score s) { Project p; p.score = std::make_shared<const Score>(std::move(s)); return p; }
std::unique_ptr<const PlaybackPlan> planOf(const Project& p, double rate = 48000.0) {
    return std::make_unique<const PlaybackPlan>(PlaybackPlan::compile(p, registry, LiteralPerformer{}, rate));
}
struct Rig {
    PlaybackEngine engine;
    RecordingInstrument* recorder;
    std::vector<float> l = std::vector<float>(4096), r = std::vector<float>(4096);
    Rig() { auto i = std::make_unique<RecordingInstrument>(); recorder = i.get(); engine.setInstrument(std::move(i)); engine.prepare(48000.0, 4096); }
    void run(int frames, int block = 256) {
        float* ch[] = {l.data(), r.data()};
        for (int done = 0; done < frames; done += block) engine.process({ch, 2, 0, std::min(block, frames - done)});
    }
};
}

TEST_CASE("Plan: notes land on the exact sample") {
    for (double rate : {44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0}) {
        const auto plan = planOf(projectOf(scaleScore(200)), rate);
        std::int64_t i = 0;
        for (const auto& e : plan->events())
            if ((e.status & 0xF0) == 0x90) { REQUIRE(e.sample == std::llround(static_cast<double>(i) * 0.5 * rate)); ++i; }
        CHECK(i == 200);
    }
}
TEST_CASE("Plan: repeated keys are released before they are struck again") {
    Score s = scaleScore(1);
    auto& n = s.tracks[0].notes;
    n.push_back(n[0]); n[1].id = 2; n[1].start = 480;            // Overlaps the first.
    n.push_back(n[0]); n[2].id = 3; n[2].start = 480; n[2].velocity = 100; // Unison with the second.
    const auto plan = planOf(projectOf(s));
    int down = 0;
    for (const auto& e : plan->events()) { down += (e.status & 0xF0) == 0x90 ? 1 : -1; REQUIRE(down >= 0); REQUIRE(down <= 1); }
    CHECK(plan->events().size() == 4);
    CHECK(plan->events()[2].data2 == 100);
}
TEST_CASE("Plan: dynamics and tempo automation change the performance") {
    Project p = projectOf(scaleScore(5));
    p.automation.getOrAddLane(params::kDynamicsLevel).setPoint({0, 0.5});
    p.automation.getOrAddLane(params::kDynamicsLevel).setPoint({3840, 1.5});
    p.automation.values[params::kTempoScale] = 2.0;
    const auto plan = planOf(p);
    std::vector<int> velocities;
    for (const auto& e : plan->events()) if ((e.status & 0xF0) == 0x90) velocities.push_back(e.data2);
    REQUIRE(velocities.size() == 5);
    CHECK(std::is_sorted(velocities.begin(), velocities.end()));
    CHECK(velocities.front() < 50);
    CHECK(velocities[2] == 80);
    CHECK(velocities.back() > 95);
    CHECK(plan->lengthSamples() == 60000);
}
TEST_CASE("Plan: interpretation offsets are applied and omitted notes stay silent") {
    struct Late final : PerformanceGenerator {
        std::string id() const override { return "late"; }
        Performance perform(const PerformanceRequest& q) const override {
            Performance p;
            for (const auto& n : q.score.tracks[0].notes) if (n.id != 2) p.notes.push_back({n.id, 0.010, 0.5, 33});
            return p;
        }
    };
    const auto plan = PlaybackPlan::compile(projectOf(scaleScore(3)), registry, Late{}, 48000.0);
    REQUIRE(plan.events().size() == 4);
    CHECK(plan.events()[0].sample == 480);
    CHECK(plan.events()[0].data2 == 33);
    CHECK(plan.events()[1].sample == 480 + 12000);
}
TEST_CASE("Plan: controller state matches a full replay at every event") {
    Score s = scaleScore(600, 100);
    for (int i = 0; i < 2000; ++i) s.tracks[0].controls.push_back({i * 30, static_cast<std::uint8_t>(0xB0 | (i % 3)), static_cast<std::uint8_t>(i % 5 == 0 ? 7 : 64), static_cast<std::uint8_t>(i % 128)});
    const auto plan = planOf(projectOf(s));
    ControllerSnapshot full;
    for (std::size_t i = 0; i < plan->events().size(); ++i) { REQUIRE(plan->controllersBefore(i) == full); full.apply(plan->events()[i]); }
}
TEST_CASE("Engine: event timing does not depend on the block size") {
    std::vector<RecordingInstrument::Event> reference;
    for (int block : {4096, 1, 64, 333, 1024}) {
        Rig rig;
        rig.engine.setPlan(planOf(projectOf(scaleScore(8, 100))));
        rig.engine.play();
        rig.run(48000, block);
        const auto notes = rig.recorder->notes();
        CHECK(notes.size() == 16);
        if (reference.empty()) reference = notes;
        CHECK(notes == reference);
    }
}
TEST_CASE("Engine: more simultaneous events than the buffer holds are all delivered") {
    Score s = scaleScore(0);
    for (int ch = 0; ch < 16; ++ch) for (int k = 0; k < 128; ++k)
        s.tracks[0].notes.push_back({s.nextNoteId++, 0, 960, static_cast<std::uint8_t>(k), 80, 64, static_cast<std::uint8_t>(ch)});
    Rig rig;
    rig.engine.setPlan(planOf(projectOf(s)));
    rig.engine.play();
    rig.run(48000);
    CHECK(rig.recorder->notes().size() == 2 * 16 * 128);
}
TEST_CASE("Engine: seeking restores the pedal and silences old notes") {
    Score s = scaleScore(16);
    s.tracks[0].controls = {{0, 0xB0, 64, 127}, {7000, 0xB0, 64, 0}};
    Rig rig;
    rig.engine.setPlan(planOf(projectOf(s)));
    rig.engine.play();
    rig.run(1000);
    rig.recorder->events.clear();
    rig.engine.seek(3840.0);
    rig.run(256);
    int pedal = -1; bool ended = false, struck = false;
    for (const auto& e : rig.recorder->events) {
        if (e.status == 0xB0 && e.data1 == 64) pedal = e.data2;
        if (e.status == 0x80 && e.data1 == 48) ended = true;
        if (e.status == 0x90) struck = e.data1 == 52;
    }
    CHECK(pedal == 127);
    CHECK(ended);
    CHECK(struck);
}
TEST_CASE("Engine: a tempo change during playback keeps the musical position") {
    Project p = projectOf(scaleScore(16));
    Rig rig;
    rig.engine.setPlan(planOf(p));
    rig.engine.play();
    rig.run(48000);
    CHECK(rig.engine.positionTick() == doctest::Approx(1920.0));
    p.automation.values[params::kTempoScale] = 0.5;
    rig.engine.setPlan(planOf(p));
    rig.run(48000);
    CHECK(rig.engine.positionTick() == doctest::Approx(2880.0).epsilon(0.001));
}
TEST_CASE("Engine: stops at the end and can start again") {
    Rig rig;
    rig.engine.setPlan(planOf(projectOf(scaleScore(1))));
    rig.engine.play();
    rig.run(30000);
    CHECK_FALSE(rig.engine.isPlaying());
    CHECK(rig.engine.atEnd());
    rig.engine.seek(0.0);
    rig.engine.play();
    rig.run(30000);
    CHECK(rig.recorder->notes().size() == 4);
}
TEST_CASE("Engine: the audio callback never uses the heap") {
    PlaybackEngine engine;
    engine.setInstrument(std::make_unique<DiagnosticTone>());
    engine.prepare(48000.0, 256);
    Score s = scaleScore(400, 60);
    s.tracks[0].controls = {{0, 0xB0, 64, 127}};
    const Project p = projectOf(s);
    std::vector<float> l(256), r(256);
    float* ch[] = {l.data(), r.data()};
    int heap = 0;
    for (int i = 0; i < 2000; ++i) {
        if (i % 50 == 0) engine.setPlan(planOf(p));
        if (i % 70 == 0) engine.seek(i * 7.0);
        if (i % 31 == 0) engine.play();
        if (i % 200 == 199) engine.stop();
        engine.postLiveMidi(0x90, 60, 90);
        const AllocationProbe probe;
        engine.process({ch, 2, 0, 256});
        heap += probe.count();
    }
    CHECK(heap == 0);
}
TEST_CASE("Engine: control calls from another thread during processing") {
    PlaybackEngine engine;
    engine.setInstrument(std::make_unique<DiagnosticTone>());
    engine.prepare(48000.0, 128);
    const Project p = projectOf(scaleScore(200, 120));
    engine.setPlan(planOf(p));
    std::atomic<bool> running{true};
    std::thread audio([&] {
        std::vector<float> l(128), r(128);
        float* ch[] = {l.data(), r.data()};
        while (running.load()) engine.process({ch, 2, 0, 128});
    });
    std::thread keyboard([&] { for (int i = 0; i < 3000; ++i) { engine.postLiveMidi(0x90, 60, 90); std::this_thread::yield(); } });
    for (int i = 0; i < 300; ++i) {
        engine.setPlan(planOf(p));
        engine.seek(i * 10.0);
        if (i % 3 == 0) engine.play(); else if (i % 7 == 0) engine.stop();
        engine.setMasterGainDb(-i % 20);
        (void)engine.positionTick();
        (void)engine.takePeak();
    }
    keyboard.join();
    running = false;
    audio.join();
    engine.collectGarbage();
}
TEST_CASE("Tone: correct pitch, velocity response and pedal") {
    const auto render = [](std::vector<BlockEvent> events, int frames) {
        DiagnosticTone t;
        t.prepare(48000.0, frames);
        std::vector<float> l(static_cast<std::size_t>(frames)), r(static_cast<std::size_t>(frames));
        float* ch[] = {l.data(), r.data()};
        t.process({ch, 2, 0, frames}, events);
        return std::pair{l, t.activeVoices()};
    };
    // Goertzel power around A4: 440 Hz must dominate its neighbours.
    const auto a4 = render({{0, 0x90, 69, 100}}, 48000).first;
    const auto power = [&](double f) {
        double re = 0, im = 0;
        for (std::size_t i = 0; i < a4.size(); ++i) { const double w = 6.283185307179586 * f * static_cast<double>(i) / 48000.0; re += a4[i] * std::cos(w); im += a4[i] * std::sin(w); }
        return re * re + im * im;
    };
    CHECK(power(440.0) > 20 * power(435.0));
    CHECK(power(440.0) > 20 * power(445.0));
    const auto rms = [](const std::vector<float>& x) { double e = 0; for (float v : x) e += v * v; return std::sqrt(e / static_cast<double>(x.size())); };
    CHECK(rms(render({{0, 0x90, 60, 120}}, 9600).first) > 3 * rms(render({{0, 0x90, 60, 40}}, 9600).first));
    CHECK(render({{0, 0x90, 60, 90}, {100, 0x80, 60, 0}}, 48000).second == 0);
    CHECK(render({{0, 0xB0, 64, 127}, {0, 0x90, 60, 90}, {100, 0x80, 60, 0}}, 48000).second == 1);
    CHECK(render({{0, 0xB0, 64, 127}, {0, 0x90, 60, 90}, {100, 0x80, 60, 0}, {200, 0xB0, 64, 0}}, 48000).second == 0);
}
TEST_CASE("Engine: very loud music is limited, normal levels are untouched") {
    struct Constant final : Instrument {
        float level = 0;
        std::string name() const override { return "constant"; }
        void prepare(double, int) override {}
        void process(const AudioBlock& b, std::span<const BlockEvent>) noexcept override { for (int i = 0; i < b.numFrames; ++i) b.channel(0)[i] += level; }
    };
    float previous = 0.0f;
    for (float in : {0.1f, 0.79f, 0.9f, 1.5f, 10.0f}) {
        PlaybackEngine e;
        auto c = std::make_unique<Constant>();
        c->level = in;
        e.setInstrument(std::move(c));
        e.prepare(48000.0, 64);
        std::vector<float> l(64), r(64);
        float* ch[] = {l.data(), r.data()};
        e.process({ch, 2, 0, 64});
        if (in < 0.8f) CHECK(l[63] == doctest::Approx(in));
        CHECK(l[63] <= 1.0f);
        CHECK(l[63] >= previous);
        previous = l[63];
    }
}
TEST_CASE("Rendering: audio is independent of block size and written correctly") {
    const Project p = projectOf(scaleScore(12, 240));
    const auto a = renderOffline(planOf(p), std::make_unique<DiagnosticTone>(), -6.0, 512);
    const auto b = renderOffline(planOf(p), std::make_unique<DiagnosticTone>(), -6.0, 97);
    REQUIRE(a.ok());
    REQUIRE(b.ok());
    float worst = 0.0f;
    for (std::size_t i = 0; i < std::min(a.value().left.size(), b.value().left.size()); ++i) worst = std::max(worst, std::abs(a.value().left[i] - b.value().left[i]));
    CHECK(worst < 1e-4f);
    CHECK(a.value().peak() > 0.01f);
    CHECK(a.value().peak() < 1.0f);
    TempDir dir;
    REQUIRE(writeWav(dir.path / "a.wav", a.value()).ok());
    const auto bytes = readFile(dir.path / "a.wav");
    REQUIRE(bytes.ok());
    CHECK(bytes.value().size() == 44 + a.value().left.size() * 6);
}
