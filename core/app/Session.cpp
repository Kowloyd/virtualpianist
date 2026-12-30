#include "core/app/Session.h"
#include "core/common/FileIO.h"
#include "core/performance/RenderedPerformance.h"
#include "core/projects/ProjectFile.h"
#include "core/score/MidiConversion.h"
#include "core/score/Phrases.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>

namespace va {

Session::Session(InstrumentFactory factory, std::unique_ptr<MidiBackend> backend)
    : factory_(std::move(factory)),
      midi_(bus_, std::move(backend), [this](std::uint8_t s, std::uint8_t d1, std::uint8_t d2, bool playInternal) {
          observeLive(s, d1, d2);
          if (playInternal) engine_.postLiveMidi(s, d1, d2);
      }) {
    engine_.setInstrument(factory_());
    engine_.setExternalSink(&midi_.hub());
    subscription_ = bus_.subscribe<ProjectChanged>([this](const ProjectChanged&) { refreshPlan(); });
    // A device that comes back needs its pedals and controllers again; a new plan sends them.
    midiSubscription_ = bus_.subscribe<MidiDevicesChanged>([this](const MidiDevicesChanged& e) { if (e.outputReconnected) refreshPlan(); });
    refreshPlan();
}

void Session::setInstrumentFactory(InstrumentFactory factory) {
    factory_ = std::move(factory);
    engine_.setInstrument(factory_());
}

PlaybackPlan Session::compile(double sampleRate) {
    return PlaybackPlan::compile(store_.project(), registry_, performer(), sampleRate,
                                 [this](const DeviceRef& d) { return midi_.destinationFor(d); });
}

const PerformanceGenerator& Session::performer() const {
    // An unknown performer, from a newer version, plays as written.
    if (store_.project().performerId == rules_.id()) return rules_;
    return literal_;
}

void Session::observeLive(std::uint8_t status, std::uint8_t d1, std::uint8_t d2) {
    const int kind = status & 0xF0;
    if (kind == 0x90 || kind == 0x80) liveKeys_[d1 & 0x7Fu].store(kind == 0x90 ? d2 : std::uint8_t{0}, std::memory_order_relaxed);
    if (kind == 0xB0 && d1 == 64) livePedal_.store(d2 >= 64, std::memory_order_relaxed);
}

void Session::playLive(std::uint8_t status, std::uint8_t d1, std::uint8_t d2) { observeLive(status, d1, d2); engine_.postLiveMidi(status, d1, d2); }

std::array<std::uint8_t, 128> Session::liveKeys() const {
    std::array<std::uint8_t, 128> out{};
    for (std::size_t i = 0; i < out.size(); ++i) out[i] = liveKeys_[i].load(std::memory_order_relaxed);
    return out;
}

void Session::setPerformanceBpm(double bpm, const std::string& mergeKey) {
    const double written = store_.project().score->tempo.bpmAt(engine_.positionTick());
    const auto& d = *registry_.find(params::kTempoScale);
    const double scale = std::clamp(bpm / written, d.minimum, d.maximum);
    store_.edit("Change tempo", [&](Project& p) { p.automation.values[params::kTempoScale] = scale; }, mergeKey);
}

void Session::refreshPlan() {
    engine_.setMasterGainDb(store_.project().masterGainDb);
    auto plan = std::make_unique<const PlaybackPlan>(compile(sampleRate_.load()));
    performanceTempo_ = plan->tempo();
    engine_.setPlan(std::move(plan));
}

void Session::prepareAudio(double sampleRate, int maxBlockSize, double outputLatencySeconds) {
    sampleRate_.store(sampleRate);
    engine_.setOutputLatency(outputLatencySeconds);
    engine_.prepare(sampleRate, maxBlockSize);
}

void Session::newProject() {
    transport_.reset();
    file_.clear();
    store_.replace(Project{}, true);
    transport_.reset();
}

Result<OpenResult> Session::open(const std::filesystem::path& path) {
    auto extension = pathText(path.extension());
    std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    OpenResult result;
    Project project;
    bool saved = false;
    if (extension == ".vaproj") {
        auto loaded = loadProject(path);
        if (!loaded) return Error{loaded.error()};
        project = std::move(loaded).value();
        saved = true;
        for (const auto& lane : project.automation.lanes)
            if (registry_.find(lane.parameterId) == nullptr)
                result.warnings.push_back("Automation for '" + lane.parameterId + "' is kept but has no effect in this version");
        if (project.performerId != literal_.id() && project.performerId != rules_.id())
            result.warnings.push_back("The performer '" + project.performerId + "' is not available; the score plays as written");
    } else if (extension == ".mid" || extension == ".midi") {
        auto bytes = readFile(path, 64u * 1024u * 1024u);
        if (!bytes) return Error{bytes.error()};
        auto smf = midi::parseSmf(bytes.value());
        if (!smf) return Error{smf.error()};
        auto imported = scoreFromSmf(smf.value());
        project.title = pathText(path.stem());
        project.score = std::make_shared<const Score>(std::move(imported.score));
        result.warnings = std::move(imported.warnings);
    } else {
        return Error{"Unsupported file type: " + pathText(path.filename())};
    }
    transport_.reset();
    file_ = saved ? path : std::filesystem::path{};
    store_.replace(std::move(project), saved);
    transport_.reset();
    return result;
}

Status Session::save(const std::filesystem::path& path) {
    auto status = saveProject(store_.project(), path);
    if (status) {
        file_ = path;
        store_.markSaved();
        discardRecovery();
    }
    return status;
}

Status Session::exportMidi(const std::filesystem::path& path, bool asPerformed) const {
    Score score = *store_.project().score;
    if (asPerformed) {
        const auto rendered = renderPerformance(store_.project(), registry_, performer());
        std::map<NoteId, const RenderedNote*> played;
        for (const auto& n : rendered.notes) played[n.note->id] = &n;
        score.tempo = rendered.tempo;
        for (auto& t : score.tracks) {
            std::erase_if(t.notes, [&](const Note& n) { return !played.contains(n.id); });
            for (auto& n : t.notes) {
                const auto& r = *played[n.id];
                n.start = static_cast<Tick>(std::llround(rendered.tempo.tickAt(r.onSeconds)));
                n.duration = std::max<Tick>(1, static_cast<Tick>(std::llround(rendered.tempo.tickAt(r.offSeconds))) - n.start);
                n.velocity = r.velocity;
            }
        }
        score.sortEvents();
    }
    const auto bytes = midi::writeSmf(smfFromScore(score));
    return writeFileAtomically(path, bytes.data(), bytes.size());
}

Result<RenderedAudio> Session::render(double sampleRate) const {
    return renderOffline(std::make_unique<const PlaybackPlan>(PlaybackPlan::compile(store_.project(), registry_, performer(), sampleRate)), factory_(), store_.project().masterGainDb);
}

Status Session::setRoute(const TrackRoute& route) {
    if (!route.output.empty()) {
        if (midi_.destinationFor(route.output) == 0) return Error{"No more MIDI outputs can be used at once"};
        for (const auto& o : midi_.outputs())
            if (o.device == route.output && !o.settings.enabled) { auto s = o.settings; s.enabled = true; midi_.setOutput(o.device, s); }
    }
    store_.edit("Change track output", [&](Project& p) { p.routing.set(route); });
    return okStatus();
}

std::vector<std::string> Session::missingDevices() const {
    std::vector<std::string> names;
    for (const auto& t : store_.project().score->tracks) {
        const auto route = store_.project().routing.forTrack(t.id);
        if (!isAudible(*store_.project().score, t) || route.output.empty() || midi_.outputReady(route.output)) continue;
        if (std::find(names.begin(), names.end(), route.output.name) == names.end()) names.push_back(route.output.name);
    }
    return names;
}

int Session::externalTrackCount() const {
    int count = 0;
    for (const auto& t : store_.project().score->tracks)
        if (isAudible(*store_.project().score, t) && !store_.project().routing.forTrack(t.id).output.empty()) ++count;
    return count;
}

void Session::panic() {
    transport_.stop();
    engine_.panic();
    midi_.panic();
    for (auto& k : liveKeys_) k.store(0, std::memory_order_relaxed);
    livePedal_.store(false, std::memory_order_relaxed);
}

void Session::togglePlay() {
    if (engine_.playRequested()) transport_.stop();
    else transport_.play();
}

void Session::setAutosave(std::filesystem::path file, std::chrono::milliseconds interval) {
    recoveryFile_ = std::move(file);
    autosaveInterval_ = interval;
}

void Session::idle() {
    engine_.collectGarbage();
    if (recoveryFile_.empty() || !store_.dirty() || store_.revision() == autosavedRevision_) return;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastAutosave_ < autosaveInterval_) return;
    lastAutosave_ = now;
    if (saveProject(store_.project(), recoveryFile_)) autosavedRevision_ = store_.revision();
}

bool Session::hasRecovery() const {
    std::error_code ec;
    return !recoveryFile_.empty() && std::filesystem::exists(recoveryFile_, ec);
}

Status Session::recover() {
    auto loaded = loadProject(recoveryFile_);
    if (!loaded) return Error{loaded.error()};
    file_.clear();
    store_.replace(std::move(loaded).value(), false);
    transport_.reset();
    return okStatus();
}

void Session::discardRecovery() {
    std::error_code ec;
    if (!recoveryFile_.empty()) std::filesystem::remove(recoveryFile_, ec);
    autosavedRevision_ = 0;
}

} // namespace va
