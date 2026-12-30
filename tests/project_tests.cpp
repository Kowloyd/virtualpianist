#include "TestSupport.h"
#include "core/common/FileIO.h"
#include "core/projects/ProjectFile.h"
#include "core/projects/ProjectStore.h"
#include "third_party/doctest/doctest.h"
#include "third_party/nlohmann/json.hpp"
#include <random>
using namespace va;

namespace {
Project sample() {
    Project p;
    p.title = "Étude";
    Score s = scaleScore(12);
    s.tracks[0].controls = {{10, 0xB0, 64, 90}};
    s.keys = {{0, -2, true}};
    s.markers = {{960, "B"}};
    s.dynamics = {{0, 0, DynamicLevel::Pp}, {1920, 1, DynamicLevel::Sf}};
    s.hairpins = {{0, 1920, 0, true}};
    s.slurs = {{1, 4}};
    s.tracks[0].notes[2].articulations = 9;
    s.tempo = TempoMap({{0, 72.5, true}, {960, 100.0 / 3.0, false}});
    p.score = std::make_shared<const Score>(s);
    p.automation.values[params::kDynamicsLevel] = 0.7;
    p.automation.getOrAddLane(params::kTempoScale).setPoint({100, 1.25, CurveShape::Bezier, 0.1, 0.2, 0.3, 0.4});
    p.automation.getOrAddLane("future.parameter").setPoint({0, 5.0, CurveShape::Step});
    p.masterGainDb = -3.5;
    p.routing.set({1, {"port-7", "Digital Piano"}, 3, -12});
    return p;
}
}

TEST_CASE("Project survives saving and loading exactly") {
    TempDir dir;
    REQUIRE(saveProject(sample(), dir.path / "a.vaproj").ok());
    const auto back = loadProject(dir.path / "a.vaproj");
    REQUIRE(back.ok());
    CHECK(back.value() == sample());
    CHECK_FALSE(std::filesystem::exists(dir.path / "a.vaproj.tmp"));
}
TEST_CASE("Text that is not UTF-8 can still be saved") {
    Project p = sample();
    p.editScore([](Score& s) { s.tracks[0].name = "Fl\xFCgel"; });
    CHECK(parseProject(serialiseProject(p)).ok());
}
TEST_CASE("Unknown sections are preserved and newer versions refused") {
    auto j = nlohmann::json::parse(serialiseProject(sample()));
    j["pluginStates"] = {{"slot", 1}};
    const auto p = parseProject(j.dump());
    REQUIRE(p.ok());
    CHECK(nlohmann::json::parse(serialiseProject(p.value()))["pluginStates"]["slot"] == 1);
    j["version"] = kProjectFormatVersion + 1;
    const auto newer = parseProject(j.dump());
    CHECK_FALSE(newer.ok());
    CHECK(newer.error().find("newer version") != std::string::npos);
}
TEST_CASE("Migrations run in sequence and must advance the version") {
    const auto bump = [](const char* mark) {
        return ProjectMigration([mark](const std::string& text) -> Result<std::string> {
            auto j = nlohmann::json::parse(text);
            j["version"] = j["version"].get<int>() + 1;
            j["title"] = j["title"].get<std::string>() + mark;
            return j.dump();
        });
    };
    auto first = nlohmann::json::parse(serialiseProject(sample()));
    first["version"] = 1;
    const auto text = first.dump();
    const auto p = parseProject(text, 3, {bump(">2"), bump(">3")});
    REQUIRE(p.ok());
    CHECK(p.value().title == "Étude>2>3");
    CHECK_FALSE(parseProject(text, 3, {bump(">2")}).ok());
    CHECK_FALSE(parseProject(text, 2, {[](const std::string& t) -> Result<std::string> { return t; }}).ok());
}
TEST_CASE("Projects saved by earlier releases open") {
    for (const char* file : {"project_0.1.vaproj", "project_0.3.vaproj"}) {
        const auto p = loadProject(std::filesystem::path(VA_TEST_DATA) / file);
        REQUIRE_MESSAGE(p.ok(), file, ": ", (p.ok() ? "" : p.error()));
        CHECK(p.value().score->noteCount() == 112);
        CHECK(p.value().score->dynamics.empty());
        CHECK(parseProject(serialiseProject(p.value())).value() == p.value());
    }
}
TEST_CASE("Damaged project files are rejected without crashing") {
    const auto good = serialiseProject(sample());
    std::mt19937 rng(3);
    for (int i = 0; i < 5000; ++i) {
        auto bad = good;
        for (int k = 0; k < 1 + i % 4; ++k) bad[rng() % bad.size()] = static_cast<char>(32 + rng() % 95);
        (void)parseProject(bad).ok();
    }
    auto j = nlohmann::json::parse(good);
    j["score"]["tracks"][0]["notes"][0][3] = 200;
    CHECK_FALSE(parseProject(j.dump()).ok());
    j = nlohmann::json::parse(good);
    j["score"]["tracks"][0]["notes"][1][0] = j["score"]["tracks"][0]["notes"][0][0];
    CHECK_FALSE(parseProject(j.dump()).ok());
}
TEST_CASE("A failed save leaves the old file untouched") {
    TempDir dir;
    const auto file = dir.path / "a.vaproj";
    REQUIRE(saveProject(sample(), file).ok());
    std::filesystem::create_directory(dir.path / "a.vaproj.tmp"); // Blocks the temporary file.
    CHECK_FALSE(saveProject(Project{}, file).ok());
    const auto kept = loadProject(file);
    REQUIRE(kept.ok());
    CHECK(kept.value() == sample());
}
TEST_CASE("Undo, redo, merging and the unsaved flag") {
    EventBus bus;
    ProjectStore store(bus);
    int notifications = 0;
    auto sub = bus.subscribe<ProjectChanged>([&](const ProjectChanged&) { ++notifications; });
    store.replace(sample(), true);
    CHECK_FALSE(store.dirty());
    const auto original = store.project();
    store.edit("Nothing", [](Project&) {});
    CHECK_FALSE(store.canUndo());
    for (int i = 1; i <= 5; ++i) store.edit("Gain", [&](Project& p) { p.masterGainDb = -i; }, "gain");
    store.endMerge();
    store.edit("Gain", [](Project& p) { p.masterGainDb = -20; }, "gain");
    CHECK(store.dirty());
    REQUIRE(store.undo());
    CHECK(store.project().masterGainDb == -5.0);
    REQUIRE(store.undo());
    CHECK(store.project() == original);
    CHECK_FALSE(store.dirty());
    CHECK_FALSE(store.undo());
    REQUIRE(store.redo());
    CHECK(store.project().masterGainDb == -5.0);
    store.edit("Title", [](Project& p) { p.title = "x"; });
    CHECK_FALSE(store.canRedo());
    CHECK(notifications == 11);
}
TEST_CASE("Score edits do not alter earlier undo states") {
    EventBus bus;
    ProjectStore store(bus);
    store.replace(sample(), true);
    store.edit("Delete", [](Project& p) { p.editScore([](Score& s) { s.tracks[0].notes.clear(); }); });
    CHECK(store.project().score->noteCount() == 0);
    store.undo();
    CHECK(store.project().score->noteCount() == 12);
}
