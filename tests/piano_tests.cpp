#include "TestSupport.h"
#include "core/audio/OfflineRenderer.h"
#include "core/common/FileIO.h"
#include "core/piano/SampledPiano.h"
#include "third_party/doctest/doctest.h"
#include <algorithm>
#include <cmath>
#include <numbers>
using namespace va;

namespace {
std::shared_ptr<const PianoBank> bank() {
    static const auto loaded = PianoBank::load(VA_PIANO_FOLDER);
    REQUIRE_MESSAGE(loaded.ok(), (loaded.ok() ? "" : loaded.error()));
    return loaded.value();
}
struct Player {
    std::shared_ptr<PianoControls> controls = std::make_shared<PianoControls>();
    SampledPiano piano{bank(), controls};
    std::vector<float> l, r;
    explicit Player(double rate = 48000.0) { controls->room = 0.0f; controls->mechanics = 0.0f; controls->resonance = 0.0f; piano.prepare(rate, 512); }
    void send(int s, int a, int b) { const BlockEvent e{0, static_cast<std::uint8_t>(s), static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b)}; float* none[2] = {nullptr, nullptr}; piano.process({none, 2, 0, 0}, std::span(&e, 1)); }
    /// Renders and returns the loudness of this stretch in dB.
    double run(double seconds, double rate = 48000.0) {
        const auto n = static_cast<std::size_t>(seconds * rate);
        l.assign(n, 0.0f); r.assign(n, 0.0f);
        for (std::size_t at = 0; at < n; at += 512) { float* ch[] = {l.data() + at, r.data() + at}; piano.process({ch, 2, 0, static_cast<int>(std::min<std::size_t>(512, n - at))}, {}); }
        double e = 0;
        for (std::size_t i = 0; i < n; ++i) e += 0.5 * (l[i] * l[i] + r[i] * r[i]);
        return 10.0 * std::log10(e / static_cast<double>(n) + 1e-12);
    }
    double power(double f, double rate = 48000.0) const {
        double re = 0, im = 0;
        for (std::size_t i = 0; i < l.size(); ++i) { const double w = 2.0 * std::numbers::pi * f * static_cast<double>(i) / rate, h = 0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(l.size())), x = h * (l[i] + r[i]); re += x * std::cos(w); im += x * std::sin(w); }
        return 10.0 * std::log10(re * re + im * im + 1e-12);
    }
};
double strike(int key, int velocity) { Player p; p.send(0x90, key, velocity); return p.run(0.4); }
}

TEST_CASE("Piano: all recordings load, and memory stays moderate") {
    CHECK(bank()->zones.size() == 30);
    CHECK(bank()->releases.size() == 88);
    CHECK(bank()->credit.find("CC BY 3.0") != std::string::npos);
    CHECK(bank()->bytes() < 300u * 1024u * 1024u);
    MESSAGE("Piano memory: ", bank()->bytes() / 1024 / 1024, " MB");
}
TEST_CASE("Piano: a missing or damaged piano gives an error") {
    TempDir dir;
    CHECK_FALSE(PianoBank::load(dir.path).ok());
    REQUIRE(writeFileAtomically(dir.path / "piano.json", "{}", 2).ok());
    CHECK_FALSE(PianoBank::load(dir.path).ok());
    const std::string j = R"({"format":"va-piano","version":1,"name":"","credit":"","velocities":[127],"releases":[],"pedalDown":[],"pedalUp":[],"notes":[{"key":60,"layers":[{"file":"x.flac","level":0,"target":0,"bright":0,"targetBright":0}]}]})";
    REQUIRE(writeFileAtomically(dir.path / "piano.json", j.data(), j.size()).ok());
    CHECK_FALSE(PianoBank::load(dir.path).ok());
    std::filesystem::create_directory(dir.path / "samples");
    REQUIRE(writeFileAtomically(dir.path / "samples" / "x.flac", "fLaCnonsense", 12).ok());
    CHECK_FALSE(PianoBank::load(dir.path).ok());
}
TEST_CASE("Piano: every key is in tune at every sample rate") {
    for (double rate : {44100.0, 48000.0, 96000.0})
        for (int key = 36; key <= 96; key += 5) {
            Player p(rate);
            p.send(0x90, key, 70);
            p.run(0.05, rate);
            p.run(1.0, rate);
            const double f = 440.0 * std::exp2((key - 69) / 12.0);
            double best = -1e9; int cents = 0;
            for (int c = -60; c <= 60; c += 4) if (const double x = p.power(f * std::exp2(c / 1200.0), rate); x > best) { best = x; cents = c; }
            CHECK_MESSAGE(std::abs(cents) <= 24, "key ", key, " is off by ", cents, " cents at ", rate);
        }
}
TEST_CASE("Piano: loudness rises smoothly with velocity, with no jump between recordings") {
    for (int key : {30, 48, 60, 72, 90}) {
        double previous = strike(key, 1);
        const double softest = previous;
        for (int v = 5; v <= 127; v += 2) {
            const double now = strike(key, v);
            CHECK_MESSAGE(now > previous - 1.2, "key ", key, " velocity ", v, ": ", previous, " to ", now);
            CHECK_MESSAGE(now - previous < 3.6, "key ", key, " velocity ", v, ": ", previous, " to ", now);
            previous = now;
        }
        CHECK(previous - softest > 18.0);
    }
}
TEST_CASE("Piano: neighbouring keys are balanced") {
    for (int v : {30, 64, 100}) for (int key = 28; key < 96; ++key) CHECK_MESSAGE(std::abs(strike(key + 1, v) - strike(key, v)) < 5.0, "keys ", key, " and ", key + 1, " at ", v);
}
TEST_CASE("Piano: louder is also brighter") {
    const auto tone = [](int v) { Player p; p.send(0x90, 60, v); p.run(0.3); double hi = 0, all = 0; float lp = 0, lp2 = 0; for (float x : p.l) { lp += 0.23f * (x - lp); const float h = x - lp; lp2 += 0.23f * (h - lp2); hi += (h - lp2) * (h - lp2); all += x * x; } return hi / all; };
    CHECK(tone(110) > 1.5 * tone(50));
    CHECK(tone(50) > tone(15));
}
TEST_CASE("Piano: dampers, half pedal, sostenuto and the undamped top") {
    const auto after = [](int pedal, int key) { Player p; p.send(0xB0, 64, pedal); p.send(0x90, key, 90); p.run(0.3); p.send(0x80, key, 64); p.run(0.5); return p.run(0.2); };
    const double full = after(127, 60), half = after(60, 60), low = after(45, 60), none = after(0, 60);
    CHECK(none < full - 50.0);
    CHECK(half < full - 1.0);
    CHECK(half > none + 20.0);
    CHECK(low < half);
    CHECK(after(0, 95) > after(127, 95) - 1.0); // The highest strings have no dampers.

    Player p;
    p.send(0x90, 48, 90); p.run(0.2);
    p.send(0xB0, 66, 127);                      // Sostenuto catches only the key that is down.
    p.send(0x90, 64, 90); p.run(0.2);
    p.send(0x80, 48, 64); p.send(0x80, 64, 64);
    p.run(0.6); p.run(0.4);
    CHECK(p.power(440.0 * std::exp2(-21 / 12.0)) > p.power(440.0 * std::exp2(-5 / 12.0)) + 30.0);
    p.send(0xB0, 66, 0); p.run(0.8);
    CHECK(p.run(0.1) < -80.0);
}
TEST_CASE("Piano: una corda is softer and darker") {
    Player a, b;
    b.send(0xB0, 67, 127);
    a.send(0x90, 60, 80); b.send(0x90, 60, 80);
    CHECK(b.run(0.4) < a.run(0.4) - 1.5);
}
TEST_CASE("Piano: free strings resonate, damped ones do not") {
    // C3 is held silently; striking C2 excites it. Without resonance, only C2's own decay remains.
    const auto ring = [](float amount, int pedal) {
        Player p;
        p.controls->resonance = amount; p.piano.prepare(48000.0, 512);
        p.send(0xB0, 64, pedal);
        p.send(0x90, 36, 110); p.run(0.4);
        p.send(0x80, 36, 64); p.run(1.0); // Time for the dampers to stop everything they touch.
        return p.run(0.5);
    };
    CHECK(ring(1.0f, 0) < -70.0);
    CHECK(ring(1.0f, 127) > ring(0.0f, 127)); // Adds to the sound...
    CHECK(ring(1.0f, 127) < ring(0.0f, 127) + 3.0); // ...without taking over.
}
TEST_CASE("Piano: many notes stay finite, silent at the end, and use no heap") {
    Player p;
    p.controls->room = 1.0f; p.controls->resonance = 1.0f; p.controls->mechanics = 1.0f;
    p.piano.prepare(48000.0, 512);
    std::vector<float> l(512), r(512);
    float* ch[] = {l.data(), r.data()};
    int heap = 0; float peak = 0;
    for (int i = 0; i < 3000; ++i) {
        std::vector<BlockEvent> es;
        for (int n = 0; n < 4; ++n) es.push_back({n * 100, static_cast<std::uint8_t>(n % 2 ? 0x80 : 0x90), static_cast<std::uint8_t>(21 + (i * 7 + n / 2 * 31) % 88), 100});
        if (i % 40 == 0) es.push_back({500, 0xB0, 64, static_cast<std::uint8_t>(i % 80 ? 0 : 127)});
        std::fill(l.begin(), l.end(), 0.0f); std::fill(r.begin(), r.end(), 0.0f);
        { const AllocationProbe probe; p.piano.process({ch, 2, 0, 512}, es); heap += probe.count(); }
        for (float x : l) { REQUIRE(std::isfinite(x)); peak = std::max(peak, std::abs(x)); }
    }
    CHECK(heap == 0);
    CHECK(peak < 20.0f); // Far beyond any music; the engine limits what reaches the output.
    p.send(0xB0, 120, 0);
    p.run(4.0);
    CHECK(p.run(0.5) < -80.0);
    CHECK(p.piano.activeVoices() == 0);
}
