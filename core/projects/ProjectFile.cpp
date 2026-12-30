#include "core/projects/ProjectFile.h"
#include "core/common/FileIO.h"
#include "core/score/Markings.h"
#include "third_party/nlohmann/json.hpp"
#include <cmath>
#include <set>
#include <stdexcept>

namespace va {
namespace {
using nlohmann::json;

constexpr const char* kFormatName = "virtual-accompanist-project";
constexpr Tick kMaxTick = 1'000'000'000'000;

[[noreturn]] void fail(const std::string& what) { throw std::runtime_error(what); }

const json& member(const json& j, const char* key) {
    const auto it = j.find(key);
    if (it == j.end()) fail(std::string("missing field '") + key + "'");
    return *it;
}
std::int64_t integer(const json& v, std::int64_t lo, std::int64_t hi, const char* what) {
    if (!v.is_number_integer()) fail(std::string(what) + " is not a whole number");
    if (v.is_number_unsigned() && v.get<std::uint64_t>() > static_cast<std::uint64_t>(INT64_MAX)) fail(std::string(what) + " is out of range");
    const auto n = v.get<std::int64_t>();
    if (n < lo || n > hi) fail(std::string(what) + " is out of range");
    return n;
}
double real(const json& v, const char* what) {
    if (!v.is_number()) fail(std::string(what) + " is not a number");
    const double d = v.get<double>();
    if (!std::isfinite(d)) fail(std::string(what) + " is not finite");
    return d;
}
std::uint8_t byte(const json& v, int hi, const char* what) { return static_cast<std::uint8_t>(integer(v, 0, hi, what)); }
Tick tick(const json& v) { return integer(v, 0, kMaxTick, "position"); }
const json& array(const json& v, std::size_t size, const char* what) {
    if (!v.is_array() || v.size() != size) fail(std::string(what) + " has the wrong shape");
    return v;
}
/// MIDI text can be in any legacy encoding, but JSON must be valid UTF-8.
std::string utf8(const std::string& text) {
    return json::parse(json(text).dump(-1, ' ', false, json::error_handler_t::replace)).get<std::string>();
}

const char* shapeName(CurveShape s) {
    switch (s) { case CurveShape::Step: return "step"; case CurveShape::Bezier: return "bezier"; default: return "linear"; }
}
CurveShape shapeFrom(const std::string& s) {
    if (s == "step") return CurveShape::Step;
    if (s == "linear") return CurveShape::Linear;
    if (s == "bezier") return CurveShape::Bezier;
    fail("unknown curve shape '" + s + "'");
}

json scoreToJson(const Score& s) {
    json j{{"ppq", kPpq}, {"nextNoteId", s.nextNoteId}, {"nextTrackId", s.nextTrackId}};
    j["tempo"] = json::array();
    for (const auto& p : s.tempo.points()) j["tempo"].push_back({p.tick, p.bpm, p.rampToNext});
    j["meter"] = json::array();
    for (const auto& p : s.meter.points()) j["meter"].push_back({p.tick, p.numerator, p.denominator});
    j["keys"] = json::array();
    for (const auto& p : s.keys) j["keys"].push_back({p.tick, p.fifths, p.minor});
    j["markers"] = json::array();
    for (const auto& p : s.markers) j["markers"].push_back({p.tick, utf8(p.text)});
    j["dynamics"] = json::array();
    for (const auto& d : s.dynamics) j["dynamics"].push_back({d.tick, d.track, dynamicName(d.level)});
    j["hairpins"] = json::array();
    for (const auto& h : s.hairpins) j["hairpins"].push_back({h.start, h.end, h.track, h.crescendo});
    j["slurs"] = json::array();
    for (const auto& x : s.slurs) j["slurs"].push_back({x.first, x.last});
    j["tracks"] = json::array();
    for (const auto& t : s.tracks) {
        json notes = json::array(), controls = json::array();
        for (const auto& n : t.notes) notes.push_back({n.id, n.start, n.duration, n.pitch, n.velocity, n.releaseVelocity, n.channel, n.articulations});
        for (const auto& c : t.controls) controls.push_back({c.tick, c.status, c.data1, c.data2});
        j["tracks"].push_back({{"id", t.id}, {"name", utf8(t.name)}, {"muted", t.muted}, {"solo", t.solo}, {"notes", std::move(notes)}, {"controls", std::move(controls)}});
    }
    return j;
}

Score scoreFromJson(const json& j) {
    Score s;
    if (integer(member(j, "ppq"), 1, 1'000'000, "ppq") != kPpq) fail("unsupported tick resolution");
    std::vector<TempoPoint> tempo;
    for (const auto& p : member(j, "tempo")) {
        array(p, 3, "tempo point");
        tempo.push_back({tick(p[0]), real(p[1], "tempo"), p[2].get<bool>()});
    }
    s.tempo = TempoMap(std::move(tempo));
    std::vector<MeterPoint> meter;
    for (const auto& p : member(j, "meter")) {
        array(p, 3, "time signature");
        meter.push_back({tick(p[0]), static_cast<int>(integer(p[1], 1, 255, "time signature")), static_cast<int>(integer(p[2], 1, 128, "time signature"))});
    }
    s.meter = MeterMap(std::move(meter));
    for (const auto& p : member(j, "keys")) {
        array(p, 3, "key signature");
        s.keys.push_back({tick(p[0]), static_cast<int>(integer(p[1], -7, 7, "key signature")), p[2].get<bool>()});
    }
    for (const auto& p : member(j, "markers")) {
        array(p, 2, "marker");
        s.markers.push_back({tick(p[0]), p[1].get<std::string>()});
    }
    for (const auto& d : member(j, "dynamics")) {
        array(d, 3, "dynamic");
        const auto name = d[2].get<std::string>();
        DynamicMark mark{tick(d[0]), static_cast<TrackId>(integer(d[1], 0, UINT32_MAX - 1, "track id")), DynamicLevel::Mf};
        bool known = false;
        for (int l = 0; l <= static_cast<int>(DynamicLevel::Sf); ++l) if (name == dynamicName(static_cast<DynamicLevel>(l))) { mark.level = static_cast<DynamicLevel>(l); known = true; }
        if (!known) fail("unknown dynamic '" + name + "'");
        s.dynamics.push_back(mark);
    }
    for (const auto& h : member(j, "hairpins")) {
        array(h, 4, "hairpin");
        s.hairpins.push_back({tick(h[0]), tick(h[1]), static_cast<TrackId>(integer(h[2], 0, UINT32_MAX - 1, "track id")), h[3].get<bool>()});
        if (s.hairpins.back().end <= s.hairpins.back().start) fail("a hairpin has no length");
    }
    for (const auto& x : member(j, "slurs")) {
        array(x, 2, "slur");
        s.slurs.push_back({static_cast<NoteId>(integer(x[0], 1, UINT32_MAX - 1, "note id")), static_cast<NoteId>(integer(x[1], 1, UINT32_MAX - 1, "note id"))});
    }
    std::set<NoteId> ids;
    NoteId highestNote = 0;
    TrackId highestTrack = 0;
    for (const auto& jt : member(j, "tracks")) {
        Track t;
        t.id = static_cast<TrackId>(integer(member(jt, "id"), 1, UINT32_MAX - 1, "track id"));
        t.name = member(jt, "name").get<std::string>();
        t.muted = member(jt, "muted").get<bool>();
        t.solo = member(jt, "solo").get<bool>();
        for (const auto& n : member(jt, "notes")) {
            array(n, 8, "note");
            Note note;
            note.id = static_cast<NoteId>(integer(n[0], 1, UINT32_MAX - 1, "note id"));
            note.start = tick(n[1]);
            note.duration = integer(n[2], 1, kMaxTick, "note duration");
            note.pitch = byte(n[3], 127, "pitch");
            note.velocity = byte(n[4], 127, "velocity");
            note.releaseVelocity = byte(n[5], 127, "release velocity");
            note.channel = byte(n[6], 15, "channel");
            note.articulations = byte(n[7], 63, "articulation");
            if (!ids.insert(note.id).second) fail("two notes share the id " + std::to_string(note.id));
            highestNote = std::max(highestNote, note.id);
            t.notes.push_back(note);
        }
        for (const auto& c : member(jt, "controls")) {
            array(c, 4, "controller");
            const auto status = byte(c[1], 0xEF, "controller status");
            if (status < 0xA0) fail("controller status is out of range");
            t.controls.push_back({tick(c[0]), status, byte(c[2], 127, "controller"), byte(c[3], 127, "controller")});
        }
        highestTrack = std::max(highestTrack, t.id);
        s.tracks.push_back(std::move(t));
    }
    s.nextNoteId = std::max(static_cast<NoteId>(integer(member(j, "nextNoteId"), 1, UINT32_MAX, "next note id")), highestNote + 1);
    s.nextTrackId = std::max(static_cast<TrackId>(integer(member(j, "nextTrackId"), 1, UINT32_MAX, "next track id")), highestTrack + 1);
    s.sortEvents();
    return s;
}

json automationToJson(const AutomationState& a) {
    json lanes = json::array();
    for (const auto& lane : a.lanes) {
        json points = json::array();
        for (const auto& p : lane.points) {
            json jp{{"tick", p.tick}, {"value", p.value}, {"shape", shapeName(p.shape)}};
            if (p.shape == CurveShape::Bezier) jp["handles"] = {p.x1, p.y1, p.x2, p.y2};
            points.push_back(std::move(jp));
        }
        lanes.push_back({{"parameter", lane.parameterId}, {"enabled", lane.enabled}, {"points", std::move(points)}});
    }
    return {{"values", a.values}, {"lanes", std::move(lanes)}};
}

const std::map<std::string, ContinueMode> kContinueModes{{"nextBar", ContinueMode::NextBar}, {"nextBeat", ContinueMode::NextBeat},
    {"nextPhrase", ContinueMode::NextPhrase}, {"currentPosition", ContinueMode::CurrentPosition}, {"beginning", ContinueMode::Beginning}};

json routingToJson(const Routing& r) {
    json out = json::array();
    for (const auto& t : r.tracks)
        out.push_back({{"track", t.track}, {"output", {{"id", utf8(t.output.id)}, {"name", utf8(t.output.name)}}}, {"channel", t.channel}, {"transpose", t.transpose}});
    return out;
}

Routing routingFromJson(const json& j) {
    Routing r;
    if (!j.is_array()) fail("routing has the wrong shape");
    for (const auto& t : j) {
        const auto& device = member(t, "output");
        r.set({static_cast<TrackId>(integer(member(t, "track"), 1, UINT32_MAX - 1, "track id")),
               {member(device, "id").get<std::string>(), member(device, "name").get<std::string>()},
               static_cast<int>(integer(member(t, "channel"), -1, 15, "channel")),
               static_cast<int>(integer(member(t, "transpose"), -48, 48, "transposition"))});
    }
    return r;
}

AutomationState automationFromJson(const json& j) {
    AutomationState a;
    for (const auto& [id, v] : member(j, "values").items()) a.values[id] = real(v, "parameter value");
    for (const auto& jl : member(j, "lanes")) {
        AutomationLane lane;
        lane.parameterId = member(jl, "parameter").get<std::string>();
        lane.enabled = member(jl, "enabled").get<bool>();
        for (const auto& jp : member(jl, "points")) {
            AutomationPoint p;
            p.tick = tick(member(jp, "tick"));
            p.value = real(member(jp, "value"), "automation value");
            p.shape = shapeFrom(member(jp, "shape").get<std::string>());
            if (p.shape == CurveShape::Bezier) {
                const auto& h = array(member(jp, "handles"), 4, "curve handles");
                p.x1 = real(h[0], "handle"); p.y1 = real(h[1], "handle");
                p.x2 = real(h[2], "handle"); p.y2 = real(h[3], "handle");
            }
            lane.setPoint(p);
        }
        a.lanes.push_back(std::move(lane));
    }
    return a;
}

const std::set<std::string> kKnownSections{"format", "version", "title", "score", "automation", "mixer", "performance", "routing", "transport"};

} // namespace

const std::vector<ProjectMigration>& builtInMigrations() {
    static const std::vector<ProjectMigration> all{
        // 1 -> 2: routing, solo, character and transport settings were added.
        [](const std::string& text) -> Result<std::string> {
            auto j = json::parse(text);
            j["version"] = 2;
            j["routing"] = json::array();
            j["transport"] = {{"continue", "nextBar"}, {"countInBars", 0}};
            j["performance"]["character"] = "emotional";
            for (auto& t : j.at("score").at("tracks")) t["solo"] = false;
            return j.dump();
        },
        // 2 -> 3: dynamics, hairpins, slurs and articulations were added to the score.
        [](const std::string& text) -> Result<std::string> {
            auto j = json::parse(text);
            j["version"] = 3;
            auto& score = j.at("score");
            for (const char* key : {"dynamics", "hairpins", "slurs"}) score[key] = json::array();
            for (auto& t : score.at("tracks")) for (auto& n : t.at("notes")) n.push_back(0);
            return j.dump();
        }};
    return all;
}

std::string serialiseProject(const Project& p) {
    json j;
    for (const auto& [key, text] : p.unknownSections) j[key] = json::parse(text);
    j["format"] = kFormatName;
    j["version"] = kProjectFormatVersion;
    j["title"] = utf8(p.title);
    j["score"] = scoreToJson(*p.score);
    j["automation"] = automationToJson(p.automation);
    j["routing"] = routingToJson(p.routing);
    j["mixer"] = {{"masterGainDb", p.masterGainDb}};
    j["performance"] = {{"performer", p.performerId}, {"character", p.character}};
    for (const auto& [name, mode] : kContinueModes)
        if (mode == p.transport.continueMode) j["transport"] = {{"continue", name}, {"countInBars", p.transport.countInBars}};
    return j.dump();
}

Result<Project> parseProject(const std::string& text, int currentVersion, const std::vector<ProjectMigration>& migrations) {
    try {
        json j = json::parse(text);
        if (!j.is_object() || j.value("format", std::string{}) != kFormatName)
            return Error{"This is not a Virtual Accompanist project"};
        auto version = static_cast<int>(integer(member(j, "version"), 1, 1'000'000, "version"));
        if (version > currentVersion)
            return Error{"This project was saved by a newer version of Virtual Accompanist (format " + std::to_string(version) + ")"};
        while (version < currentVersion) {
            const auto index = static_cast<std::size_t>(version - 1);
            if (index >= migrations.size()) return Error{"No upgrade is available from project format " + std::to_string(version)};
            auto upgraded = migrations[index](j.dump());
            if (!upgraded) return Error{"Upgrading the project failed: " + upgraded.error()};
            j = json::parse(upgraded.value());
            const auto reached = static_cast<int>(integer(member(j, "version"), 1, 1'000'000, "version"));
            if (reached != version + 1) return Error{"Upgrading the project failed: unexpected version"};
            version = reached;
        }
        Project p;
        p.title = member(j, "title").get<std::string>();
        p.score = std::make_shared<const Score>(scoreFromJson(member(j, "score")));
        p.automation = automationFromJson(member(j, "automation"));
        p.routing = routingFromJson(member(j, "routing"));
        p.masterGainDb = std::clamp(real(member(member(j, "mixer"), "masterGainDb"), "master gain"), -120.0, 24.0);
        p.performerId = member(member(j, "performance"), "performer").get<std::string>();
        p.character = member(member(j, "performance"), "character").get<std::string>();
        const auto& transport = member(j, "transport");
        const auto mode = kContinueModes.find(member(transport, "continue").get<std::string>());
        if (mode == kContinueModes.end()) fail("unknown continue mode");
        p.transport = {mode->second, static_cast<int>(integer(member(transport, "countInBars"), 0, 8, "count-in"))};
        for (const auto& [key, value] : j.items())
            if (!kKnownSections.contains(key)) p.unknownSections[key] = value.dump();
        return p;
    } catch (const std::exception& e) {
        return Error{std::string("The project file is damaged: ") + e.what()};
    }
}

Status saveProject(const Project& project, const std::filesystem::path& path) {
    const auto text = serialiseProject(project);
    return writeFileAtomically(path, text.data(), text.size());
}

Result<Project> loadProject(const std::filesystem::path& path) {
    auto bytes = readFile(path);
    if (!bytes) return Error{bytes.error()};
    return parseProject(std::string(bytes.value().begin(), bytes.value().end()));
}

} // namespace va
