#include "TestSupport.h"
#include "core/app/Session.h"
#include "core/audio/DiagnosticTone.h"
#include "core/common/FileIO.h"
#include "core/projects/ProjectFile.h"
#include "core/score/MidiConversion.h"
#include "third_party/doctest/doctest.h"
using namespace va;

namespace {
Session::InstrumentFactory tone() { return [] { return std::make_unique<DiagnosticTone>(); }; }
void writeMidi(const std::filesystem::path& p, int notes) {
    const auto b = midi::writeSmf(smfFromScore(scaleScore(notes)));
    REQUIRE(writeFileAtomically(p, b.data(), b.size()).ok());
}
}

TEST_CASE("Session: import, edit, save, reopen") {
    TempDir dir;
    writeMidi(dir.path / "piece.mid", 9);
    Session s(tone());
    REQUIRE(s.open(dir.path / "piece.mid").ok());
    CHECK(s.store().project().title == "piece");
    CHECK(s.file().empty());
    CHECK(s.store().dirty());
    s.store().edit("Tempo", [](Project& p) { p.automation.values[params::kTempoScale] = 0.8; });
    REQUIRE(s.save(dir.path / "piece.vaproj").ok());
    CHECK_FALSE(s.store().dirty());
    Session other(tone());
    REQUIRE(other.open(dir.path / "piece.vaproj").ok());
    CHECK(other.store().project() == s.store().project());
}
TEST_CASE("Session: file names outside ASCII") {
    TempDir dir;
    const auto midi = dir.path / std::filesystem::path(u8"Dvořák – Čežnja.mid");
    writeMidi(midi, 3);
    Session s(tone());
    REQUIRE(s.open(midi).ok());
    CHECK(s.store().project().title == "Dvořák – Čežnja");
    REQUIRE(s.save(dir.path / std::filesystem::path(u8"Љубав.vaproj")).ok());
    CHECK(s.open(dir.path / std::filesystem::path(u8"Љубав.vaproj")).ok());
}
TEST_CASE("Session: a failed open keeps the current project") {
    TempDir dir;
    writeMidi(dir.path / "piece.mid", 9);
    REQUIRE(writeFileAtomically(dir.path / "bad.mid", "nonsense", 8).ok());
    Session s(tone());
    REQUIRE(s.open(dir.path / "piece.mid").ok());
    CHECK_FALSE(s.open(dir.path / "bad.mid").ok());
    CHECK_FALSE(s.open(dir.path / "absent.mid").ok());
    CHECK_FALSE(s.open(dir.path / "x.txt").ok());
    CHECK(s.store().project().score->noteCount() == 9);
}
TEST_CASE("Session: performed MIDI export carries tempo and dynamics") {
    TempDir dir;
    writeMidi(dir.path / "piece.mid", 8);
    Session s(tone());
    REQUIRE(s.open(dir.path / "piece.mid").ok());
    s.store().edit("x", [](Project& p) { p.automation.values[params::kTempoScale] = 0.5; p.automation.values[params::kDynamicsLevel] = 0.5; });
    REQUIRE(s.exportMidi(dir.path / "out.mid", true).ok());
    REQUIRE(s.open(dir.path / "out.mid").ok());
    CHECK(s.store().project().score->tempo.bpmAt(0) == doctest::Approx(60.0));
    CHECK(s.store().project().score->tracks[0].notes[0].velocity < 50);
}
TEST_CASE("Session: autosave and recovery") {
    TempDir dir;
    const auto recovery = dir.path / "recovery.vaproj";
    writeMidi(dir.path / "piece.mid", 5);
    {
        Session s(tone());
        s.setAutosave(recovery, std::chrono::milliseconds(0));
        s.idle();
        CHECK_FALSE(s.hasRecovery()); // Nothing unsaved yet.
        REQUIRE(s.open(dir.path / "piece.mid").ok());
        s.idle();
        CHECK(s.hasRecovery());
    } // Ends without saving, like a crash.
    Session s(tone());
    s.setAutosave(recovery, std::chrono::milliseconds(0));
    REQUIRE(s.hasRecovery());
    REQUIRE(s.recover().ok());
    CHECK(s.store().project().score->noteCount() == 5);
    CHECK(s.store().dirty());
    REQUIRE(s.save(dir.path / "saved.vaproj").ok());
    CHECK_FALSE(s.hasRecovery());
}
