#include "TestSupport.h"
#include "core/score/MidiConversion.h"
#include "third_party/doctest/doctest.h"
#include <random>
using namespace va;
using Bytes = std::vector<std::uint8_t>;

namespace {
Bytes fileOf(int format, int division, const std::vector<Bytes>& tracks) {
    Bytes f{'M','T','h','d',0,0,0,6,0,static_cast<std::uint8_t>(format),0,static_cast<std::uint8_t>(tracks.size()),
            static_cast<std::uint8_t>(division >> 8),static_cast<std::uint8_t>(division)};
    for (const auto& t : tracks) {
        const auto n = static_cast<std::uint32_t>(t.size());
        f.insert(f.end(), {'M','T','r','k',static_cast<std::uint8_t>(n>>24),static_cast<std::uint8_t>(n>>16),static_cast<std::uint8_t>(n>>8),static_cast<std::uint8_t>(n)});
        f.insert(f.end(), t.begin(), t.end());
    }
    return f;
}
Score import(const Bytes& b) { auto f = midi::parseSmf(b); REQUIRE(f.ok()); return scoreFromSmf(f.value()).score; }
}

TEST_CASE("SMF: running status, velocity-zero note-off and rescaling") {
    // 480 PPQ: C4 on, E4 on (running), then both off as velocity zero.
    const auto s = import(fileOf(1, 480, {{0,0x90,60,100, 0,64,90, 0x83,0x60,60,0, 0,64,0, 0,0xFF,0x2F,0}}));
    REQUIRE(s.tracks.size() == 1);
    REQUIRE(s.tracks[0].notes.size() == 2);
    CHECK(s.tracks[0].notes[0].duration == 960);
    CHECK(s.tracks[0].notes[1].pitch == 64);
    CHECK(s.tracks[0].notes[1].velocity == 90);
}
TEST_CASE("SMF: tempo, meter, key and marker") {
    const auto s = import(fileOf(1, 960, {{0,0xFF,0x51,3,0x0F,0x42,0x40, 0,0xFF,0x58,4,3,2,24,8, 0,0xFF,0x59,2,0xFD,1, 0,0xFF,0x06,1,'A', 0,0xFF,0x2F,0}}));
    CHECK(s.tempo.bpmAt(0) == doctest::Approx(60.0));
    CHECK(s.meter.meterAt(0).numerator == 3);
    REQUIRE(s.keys.size() == 1);
    CHECK(s.keys[0].fifths == -3);
    CHECK(s.keys[0].minor);
    CHECK(s.markers.at(0).text == "A");
}
TEST_CASE("SMF: format 0 is split by channel and percussion is muted") {
    const auto s = import(fileOf(0, 96, {{0,0x90,60,1, 0,0x99,36,1, 96,0x80,60,0, 0,0x89,36,0, 0,0xFF,0x2F,0}}));
    REQUIRE(s.tracks.size() == 2);
    CHECK_FALSE(s.tracks[0].muted);
    CHECK(s.tracks[1].muted);
}
TEST_CASE("SMF: overlapping notes on one key pair first-on with first-off") {
    const auto s = import(fileOf(1, 960, {{0,0x90,60,1, 100,0x90,60,2, 100,0x80,60,0, 100,0x80,60,0, 0,0xFF,0x2F,0}}));
    REQUIRE(s.tracks[0].notes.size() == 2);
    CHECK(s.tracks[0].notes[0].duration == 200);
    CHECK(s.tracks[0].notes[1].duration == 200);
}
TEST_CASE("SMF: a missing note-off is closed and reported") {
    const auto f = midi::parseSmf(fileOf(1, 960, {{0,0x90,60,1, 100,0xFF,0x2F,0}}));
    const auto r = scoreFromSmf(f.value());
    CHECK(r.score.tracks[0].notes[0].duration == 100);
    CHECK(r.warnings.size() == 1);
}
TEST_CASE("SMF: invalid files give errors") {
    CHECK_FALSE(midi::parseSmf(Bytes{}).ok());
    CHECK_FALSE(midi::parseSmf(Bytes{'R','I','F','F',0,0,0,0}).ok());
    CHECK_FALSE(midi::parseSmf(fileOf(2, 480, {{0,0xFF,0x2F,0}})).ok());
    CHECK_FALSE(midi::parseSmf(fileOf(1, 0, {{0,0xFF,0x2F,0}})).ok());
}
TEST_CASE("SMF: score survives export and import") {
    Score s = scaleScore(40, 333);
    s.tracks[0].controls = {{0, 0xB0, 64, 127}, {500, 0xC0, 5, 0}, {960, 0xE0, 1, 70}};
    s.tempo = TempoMap({{0, 97.0, false}, {1920, 140.0, false}});
    s.meter = MeterMap({{0, 6, 8}, {5760, 4, 4}});
    s.keys = {{0, 2, false}};
    const auto back = import(midi::writeSmf(smfFromScore(s)));
    CHECK(back.tracks == s.tracks);
    CHECK(back.meter == s.meter);
    CHECK(back.keys == s.keys);
    CHECK(back.tempo.secondsAt(9000) == doctest::Approx(s.tempo.secondsAt(9000)).epsilon(1e-6));
}
TEST_CASE("SMF: exported tempo ramps keep their timing") {
    Score s = scaleScore(8);
    s.tempo = TempoMap({{0, 60.0, true}, {3840, 180.0, false}});
    const auto back = import(midi::writeSmf(smfFromScore(s)));
    for (double t : {960.0, 1920.0, 3840.0, 7000.0}) CHECK(back.tempo.secondsAt(t) == doctest::Approx(s.tempo.secondsAt(t)).epsilon(1e-5));
}
TEST_CASE("SMF: 20,000 corrupted files never crash or read out of bounds") {
    Score s = scaleScore(30);
    s.tracks[0].controls = {{0, 0xB0, 64, 127}};
    const auto good = midi::writeSmf(smfFromScore(s));
    std::mt19937 rng(7);
    int accepted = 0;
    for (int i = 0; i < 20000; ++i) {
        auto bad = good;
        for (int k = 0; k < 1 + i % 6; ++k) bad[rng() % bad.size()] = static_cast<std::uint8_t>(rng());
        if (i % 5 == 0) bad.resize(rng() % bad.size());
        if (const auto f = midi::parseSmf(bad)) {
            const auto imported = scoreFromSmf(f.value());
            for (const auto& t : imported.score.tracks) for (const auto& n : t.notes) REQUIRE(n.duration > 0);
            ++accepted;
        }
    }
    CHECK(accepted > 0);
}
