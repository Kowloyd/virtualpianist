#include "TestSupport.h"
#include "core/common/PreciseSleep.h"
#include "core/app/Session.h"
#include "core/audio/DiagnosticTone.h"
#include "third_party/doctest/doctest.h"
#include <map>
#include <thread>
using namespace va;
using Bytes = std::vector<std::uint8_t>;
using namespace std::chrono_literals;

namespace {
/// Simulated MIDI hardware: devices can be plugged, unplugged and played.
struct Rack {
    struct Message { std::int64_t timeNs; Bytes bytes; };
    std::mutex mutex;
    std::vector<DeviceRef> in, out;
    struct Callback { std::mutex running; MidiInputHandler handler; };
    std::map<std::string, std::shared_ptr<Callback>> handlers;
    std::map<std::string, std::vector<Message>> sent;
    void play(const std::string& id, const Bytes& b) {
        std::shared_ptr<Callback> c;
        { const std::lock_guard lock(mutex); if (const auto it = handlers.find(id); it != handlers.end()) c = it->second; }
        if (!c) return;
        const std::lock_guard lock(c->running);
        if (c->handler) c->handler(b);
    }
    std::vector<Message> received(const std::string& id) { const std::lock_guard lock(mutex); return sent[id]; }
    void forgetSent() { const std::lock_guard lock(mutex); sent.clear(); }
    /// Keys left sounding, judging only by explicit note messages as a simple piano would.
    int hanging(const std::string& id) {
        std::map<int, bool> down;
        for (const auto& m : received(id)) {
            const int kind = m.bytes[0] & 0xF0;
            if (kind == 0x90 || kind == 0x80) down[(m.bytes[0] & 15) * 128 + m.bytes[1]] = kind == 0x90 && m.bytes[2] > 0;
        }
        int n = 0;
        for (const auto& [k, d] : down) n += d ? 1 : 0;
        return n;
    }
};
class FakeBackend final : public MidiBackend {
public:
    explicit FakeBackend(std::shared_ptr<Rack> r) : rack_(std::move(r)) {}
    std::vector<DeviceRef> inputs() override { return rack_->in; }
    std::vector<DeviceRef> outputs() override { return rack_->out; }
    std::unique_ptr<MidiInPort> openInput(const std::string& id, MidiInputHandler h) override {
        struct Port final : MidiInPort {
            std::shared_ptr<Rack> rack; std::string id;
            ~Port() override {
                std::shared_ptr<Rack::Callback> c;
                { const std::lock_guard lock(rack->mutex); c = rack->handlers[id]; rack->handlers.erase(id); }
                const std::lock_guard lock(c->running); // Closing waits for a callback in progress.
                c->handler = nullptr;
            }
        };
        auto p = std::make_unique<Port>();
        p->rack = rack_; p->id = id;
        const std::lock_guard lock(rack_->mutex);
        rack_->handlers[id] = std::make_shared<Rack::Callback>();
        rack_->handlers[id]->handler = std::move(h);
        return p;
    }
    std::unique_ptr<MidiOutPort> openOutput(const std::string& id) override {
        struct Port final : MidiOutPort {
            std::shared_ptr<Rack> rack; std::string id;
            bool send(std::span<const std::uint8_t> m) override {
                const std::lock_guard lock(rack->mutex);
                rack->sent[id].push_back({MidiOutputHub::nowNs(), Bytes(m.begin(), m.end())});
                return true;
            }
        };
        auto p = std::make_unique<Port>();
        p->rack = rack_; p->id = id;
        return p;
    }
private:
    std::shared_ptr<Rack> rack_;
};

const DeviceRef kPiano{"p1", "Piano"}, kSynth{"s1", "Synth"};
struct Studio {
    std::shared_ptr<Rack> rack = std::make_shared<Rack>();
    std::unique_ptr<Session> session;
    std::vector<float> l = std::vector<float>(512), r = std::vector<float>(512);
    Studio(std::vector<DeviceRef> in, std::vector<DeviceRef> out) {
        rack->in = std::move(in);
        rack->out = std::move(out);
        session = std::make_unique<Session>([] { return std::make_unique<DiagnosticTone>(); }, std::make_unique<FakeBackend>(rack));
        session->prepareAudio(48000.0, 480);
        session->midi().refresh();
    }
    void useOutput(const DeviceRef& d) { session->midi().setOutput(d, {true, 0.0}); }
    /// Runs the audio callback in real time.
    void run(std::chrono::milliseconds time) {
        float* ch[] = {l.data(), r.data()};
        const auto start = std::chrono::steady_clock::now();
        PreciseSleeper sleeper; // Stands in for the clock of a sound card.
        for (auto t = 0ms; t < time; t += 10ms) {
            session->engine().process({ch, 2, 0, 480});
            sleeper.sleepUntil(start + t + 10ms);
        }
    }
    void loadScore(Score s) { Project p; p.score = std::make_shared<const Score>(std::move(s)); session->store().replace(p, true); }
};
std::vector<Bytes> notes(const std::vector<Rack::Message>& ms) {
    std::vector<Bytes> out;
    for (const auto& m : ms) if ((m.bytes[0] & 0xE0) == 0x80) out.push_back(m.bytes);
    return out;
}
void settle() { std::this_thread::sleep_for(20ms); }
}

TEST_CASE("A wait of one millisecond is not ten") {
    PreciseSleeper sleeper;
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < 100; ++i) sleeper.sleepFor(1ms);
    const auto each = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() / 100;
    MESSAGE("One millisecond takes " << each << " ms");
    CHECK(each >= 0.95);
    CHECK(each < 5.0);
}
TEST_CASE("Routing: a track plays on the external piano, on time, with channel and transposition") {
    Studio s({}, {kPiano});
    s.loadScore(scaleScore(8, 120)); // One note every 62.5 ms.
    REQUIRE(s.session->setRoute({1, kPiano, 4, 12}).ok());
    CHECK(s.session->missingDevices().empty());
    CHECK(s.session->externalTrackCount() == 1);
    s.session->engine().play();
    s.run(700ms);
    settle();
    const auto all = s.rack->received("p1");
    std::vector<std::int64_t> onsets;
    int i = 0;
    for (const auto& m : all)
        if (m.bytes[0] == 0x94) { CHECK(m.bytes[1] == 60 + i++); onsets.push_back(m.timeNs); }
    REQUIRE(onsets.size() == 8);
    // Generous limits: a busy test machine can delay a thread by several milliseconds.
    for (std::size_t k = 1; k < 8; ++k) CHECK(std::abs(static_cast<double>(onsets[k] - onsets[0]) / 1e6 - 62.5 * static_cast<double>(k)) < 12.0);
    CHECK(s.rack->hanging("p1") == 0);
    CHECK(s.session->engine().takePeak() == 0.0f); // Nothing played internally.
}
TEST_CASE("Routing: a piano's own voice and volume are left alone unless the score sets them") {
    Studio s({}, {kPiano});
    auto score = scaleScore(4, 100);
    score.tracks[0].controls = {{0, 0xB0, 64, 127}};
    s.loadScore(score);
    REQUIRE(s.session->setRoute({1, kPiano, -1, 0}).ok());
    s.session->engine().play();
    s.run(50ms);
    s.session->engine().stop();
    s.run(20ms);
    settle();
    int last = -1;
    for (const auto& m : s.rack->received("p1")) {
        const int kind = m.bytes[0] & 0xF0;
        CHECK(kind != 0xC0);
        CHECK(kind != 0xE0);
        if (kind == 0xB0) { CHECK(m.bytes[1] == 64); last = m.bytes[2]; }
    }
    CHECK(last == 0); // Stopping lifts the pedal.
    CHECK(s.rack->hanging("p1") == 0);
}
TEST_CASE("Routing: more than 16 parts on two devices stay separate") {
    Studio s({}, {kPiano, kSynth});
    Score score;
    for (int t = 0; t < 20; ++t) {
        Track track;
        track.id = score.nextTrackId++;
        track.notes = {{score.nextNoteId++, 0, 240, 60, static_cast<std::uint8_t>(50 + t), 64, 0}};
        score.tracks.push_back(track);
    }
    s.loadScore(score);
    for (int t = 0; t < 20; ++t) REQUIRE(s.session->setRoute({static_cast<TrackId>(t + 1), t < 10 ? kPiano : kSynth, t % 10, 0}).ok());
    s.session->engine().play();
    s.run(200ms);
    settle();
    for (const auto* id : {"p1", "s1"}) {
        const auto n = notes(s.rack->received(id));
        CHECK(n.size() == 20);
        for (int ch = 0; ch < 10; ++ch) CHECK(std::count(n.begin(), n.end(), Bytes{static_cast<std::uint8_t>(0x90 | ch), 60, static_cast<std::uint8_t>(50 + ch + (id[0] == 's' ? 10 : 0))}) == 1);
    }
}
TEST_CASE("Devices: unplugging during playback is reported, and playback resumes after reconnection") {
    Studio s({}, {kPiano});
    auto score = scaleScore(40, 120);
    score.tracks[0].controls = {{0, 0xB0, 64, 127}};
    s.loadScore(score);
    REQUIRE(s.session->setRoute({1, kPiano, -1, 0}).ok());
    s.session->engine().play();
    s.run(150ms);
    s.rack->out.clear();
    s.session->midi().refresh();
    CHECK(s.session->missingDevices() == std::vector<std::string>{"Piano"});
    s.run(100ms);
    CHECK(s.session->engine().isPlaying());
    s.rack->forgetSent();
    s.rack->out = {{"p2", "Piano"}}; // The system gave it a new identifier.
    s.session->midi().refresh();
    CHECK(s.session->missingDevices().empty());
    s.run(150ms);
    settle();
    const auto got = s.rack->received("p2");
    REQUIRE_FALSE(got.empty());
    CHECK(got.front().bytes == Bytes{0xB0, 64, 127}); // The pedal is down again before the next note.
    CHECK(notes(got).size() > 1);
}
TEST_CASE("Devices: two identical pianos keep their own settings when plugged in the other way round") {
    const DeviceRef a{"1", "Piano"}, b{"2", "Piano"};
    Studio s({a, b}, {});
    InputSettings high;
    high.transpose = 12;
    REQUIRE(s.session->midi().setInput(b, high).ok());
    s.rack->in = {b, a};
    s.session->midi().refresh();
    for (const auto& i : s.session->midi().inputs()) CHECK(i.settings.transpose == (i.device.id == "2" ? 12 : 0));
    CHECK(s.session->midi().inputs().size() == 2);
}
TEST_CASE("Devices: an identifier reused by another device does not inherit its settings") {
    Studio s({}, {kPiano});
    s.useOutput(kPiano);
    s.rack->out = {{"p1", "Drum machine"}};
    s.session->midi().refresh();
    for (const auto& o : s.session->midi().outputs()) CHECK_FALSE(o.open);
}
TEST_CASE("Input: filter, channel, transposition and velocity") {
    Studio s({kPiano}, {kSynth});
    s.useOutput(kSynth);
    InputSettings in;
    in.channelMask = 0b10;
    in.channel = 5;
    in.transpose = -12;
    in.velocityScale = 0.5;
    in.thru = kSynth;
    REQUIRE(s.session->midi().setInput(kPiano, in).ok());
    s.rack->play("p1", {0x90, 60, 100}); // Channel 1 is filtered out.
    s.rack->play("p1", {0x91, 60, 100});
    in.transpose = 7;                    // Changed while the key is down.
    REQUIRE(s.session->midi().setInput(kPiano, in).ok());
    s.rack->play("p1", {0x91, 60, 0});
    const auto n = notes(s.rack->received("s1"));
    REQUIRE(n.size() == 2);
    CHECK(n[0] == Bytes{0x95, 48, 50});
    CHECK(n[1][1] == 48);
    CHECK(s.rack->hanging("s1") == 0);
}
TEST_CASE("Input: unplugging a keyboard releases its keys and pedal") {
    Studio s({kPiano}, {kSynth});
    s.useOutput(kSynth);
    InputSettings in;
    in.thru = kSynth;
    REQUIRE(s.session->midi().setInput(kPiano, in).ok());
    s.rack->play("p1", {0xB0, 64, 127});
    for (const std::uint8_t k : std::initializer_list<std::uint8_t>{60, 64, 67}) s.rack->play("p1", {0x90, k, 80});
    CHECK(s.rack->hanging("s1") == 3);
    s.rack->in.clear();
    s.session->midi().refresh();
    CHECK(s.rack->hanging("s1") == 0);
    CHECK(s.rack->received("s1").back().bytes == Bytes{0xB0, 64, 0});
}
TEST_CASE("Input: a keyboard sounds the internal instrument") {
    Studio s({kPiano}, {});
    s.rack->play("p1", {0x90, 60, 100});
    s.run(30ms);
    CHECK(s.session->engine().takePeak() > 0.001f);
}
TEST_CASE("Loops: a keyboard cannot be sent back to itself, and echoes are ignored") {
    Studio s({kPiano, kSynth}, {kPiano, kSynth});
    InputSettings in;
    in.thru = kPiano;
    CHECK_FALSE(s.session->midi().setInput(kPiano, in).ok());
    s.useOutput(kSynth);
    in.thru = kSynth;
    REQUIRE(s.session->midi().setInput(kPiano, in).ok());
    s.rack->play("p1", {0x90, 60, 80});
    s.rack->play("s1", {0x90, 60, 80}); // The synth repeats what it received.
    s.rack->play("s1", {0x90, 60, 80}); // The same note again is a real key press.
    int echoes = 0, inputs = 0;
    for (const auto& e : s.session->midi().monitor().since(0)) { echoes += e.kind == MonitorEntry::Kind::Echo; inputs += e.kind == MonitorEntry::Kind::Input; }
    CHECK(echoes == 1);
    CHECK(inputs == 2);
}
TEST_CASE("Panic: ends every note on instruments that ignore All Notes Off") {
    Studio s({kPiano}, {kSynth});
    s.loadScore(scaleScore(4, 9600));
    REQUIRE(s.session->setRoute({1, kSynth, -1, 0}).ok());
    InputSettings in;
    in.thru = kSynth;
    REQUIRE(s.session->midi().setInput(kPiano, in).ok());
    s.session->engine().play();
    s.run(50ms);
    s.rack->play("p1", {0x90, 90, 80});
    settle();
    CHECK(s.rack->hanging("s1") == 2);
    s.session->panic();
    s.run(30ms);
    settle();
    CHECK(s.rack->hanging("s1") == 0);
    CHECK_FALSE(s.session->engine().isPlaying());
    int allOff = 0;
    for (const auto& m : s.rack->received("s1")) allOff += m.bytes.size() == 3 && m.bytes[1] == 123 && (m.bytes[0] & 0xF0) == 0xB0;
    CHECK(allOff == 16);
}
TEST_CASE("Stopping playback does not cut the key the pianist is holding") {
    Studio s({kPiano}, {kSynth});
    s.loadScore(scaleScore(4, 9600));
    REQUIRE(s.session->setRoute({1, kSynth, -1, 0}).ok());
    InputSettings in;
    in.thru = kSynth;
    REQUIRE(s.session->midi().setInput(kPiano, in).ok());
    s.session->engine().play();
    s.run(50ms);
    s.rack->play("p1", {0x90, 90, 80});
    s.session->engine().stop();
    s.run(30ms);
    settle();
    CHECK(s.rack->hanging("s1") == 1);
}
TEST_CASE("Hub: a full queue never leaves a note hanging") {
    auto rack = std::make_shared<Rack>();
    FakeBackend backend(rack);
    MidiMonitor monitor;
    MidiOutputHub hub(monitor);
    hub.setPort(1, "Piano", backend.openOutput("p1"));
    const auto now = MidiOutputHub::nowNs();
    for (int i = 0; i < 200000; ++i) hub.schedule({now, 1, 0x90, static_cast<std::uint8_t>(i % 128), 80});
    std::this_thread::sleep_for(150ms);
    hub.setPort(1, "Piano", nullptr);
    CHECK(rack->hanging("p1") == 0);
}
TEST_CASE("Timing: the output latency and device offset shift external notes") {
    struct Catch final : ExternalMidiSink { std::vector<TimedMidi> got; void schedule(const TimedMidi& m) noexcept override { got.push_back(m); } } sink;
    sink.got.reserve(1000);
    PlaybackEngine engine;
    engine.setInstrument(std::make_unique<DiagnosticTone>());
    engine.setExternalSink(&sink);
    engine.setOutputLatency(0.020);
    engine.prepare(48000.0, 480);
    Project p;
    p.score = std::make_shared<const Score>(scaleScore(100, 60));
    p.routing.set({1, kPiano, -1, 0});
    engine.setPlan(std::make_unique<const PlaybackPlan>(PlaybackPlan::compile(p, ParameterRegistry::createDefault(), LiteralPerformer{}, 48000.0, [](const DeviceRef&) { return 1; })));
    engine.play();
    std::vector<float> l(480), r(480);
    float* ch[] = {l.data(), r.data()};
    int heap = 0;
    for (int i = 0; i < 300; ++i) {
        const std::int64_t jitter = (i * 7919 % 7 - 3) * 1'000'000; // Callbacks arrive up to 3 ms early or late.
        const AllocationProbe probe;
        engine.process({ch, 2, 0, 480}, 1'000'000'000 + i * 10'000'000LL + jitter);
        heap += probe.count();
    }
    CHECK(heap == 0);
    std::vector<std::int64_t> on;
    for (const auto& m : sink.got) if ((m.status & 0xF0) == 0x90) on.push_back(m.timeNs);
    REQUIRE(on.size() > 90);
    CHECK(static_cast<double>(on[0]) / 1e6 == doctest::Approx(1020.0).epsilon(0.004));
    // Notes are 31.25 ms apart. The smoothed clock keeps that much more even than the callbacks were.
    for (std::size_t i = 1; i < on.size(); ++i) CHECK(std::abs(static_cast<double>(on[i] - on[i - 1]) / 1e6 - 31.25) < 0.4);
}
TEST_CASE("Settings: device settings are restored, and damaged settings change nothing") {
    Studio a({kPiano}, {kSynth});
    InputSettings in;
    in.transpose = 5; in.channelMask = 3; in.thru = kSynth; in.playInternal = false;
    REQUIRE(a.session->midi().setInput(kPiano, in).ok());
    a.session->midi().setOutput(kSynth, {true, -12.5});
    const auto saved = a.session->midi().saveSettings();
    Studio b({}, {});
    REQUIRE(b.session->midi().loadSettings(saved).ok());
    CHECK_FALSE(b.session->midi().loadSettings("{\"inputs\": 3}").ok());
    b.rack->in = {kPiano};
    b.rack->out = {kSynth};
    b.session->midi().refresh();
    REQUIRE(b.session->midi().inputs().size() == 1);
    CHECK(b.session->midi().inputs()[0].settings == in);
    CHECK(b.session->midi().outputs()[0].settings == OutputSettings{true, -12.5});
    CHECK(b.session->midi().outputs()[0].open);
}
TEST_CASE("Two keyboards, playback and device changes at the same time") {
    Studio s({kPiano, {"k2", "Keys"}}, {kSynth});
    s.loadScore(scaleScore(200, 60));
    REQUIRE(s.session->setRoute({1, kSynth, -1, 0}).ok());
    InputSettings in;
    in.thru = kSynth;
    for (const auto& d : {kPiano, DeviceRef{"k2", "Keys"}}) REQUIRE(s.session->midi().setInput(d, in).ok());
    std::atomic<bool> running{true};
    const auto player = [&](const char* id) { for (std::uint8_t k = 0; running; k = static_cast<std::uint8_t>((k + 1) % 100)) { s.rack->play(id, {0x90, k, 70}); std::this_thread::sleep_for(200us); s.rack->play(id, {0x80, k, 64}); } };
    std::thread one(player, "p1"), two(player, "k2"), audio([&] { while (running) s.run(20ms); });
    s.session->engine().play();
    for (int i = 0; i < 25; ++i) {
        s.rack->out = i % 2 == 0 ? std::vector<DeviceRef>{} : std::vector<DeviceRef>{kSynth};
        s.session->midi().refresh();
        in.transpose = i % 5;
        (void)s.session->midi().setInput(kPiano, in).ok();
        if (i % 6 == 5) s.session->panic(); else s.session->engine().play();
        std::this_thread::sleep_for(8ms);
    }
    running = false;
    one.join(); two.join(); audio.join();
    s.session->panic();
    s.run(20ms);
    settle();
    CHECK(s.rack->hanging("s1") == 0);
}
