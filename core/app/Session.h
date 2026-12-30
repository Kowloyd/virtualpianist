#pragma once
/// \file Session.h  The application without a user interface. Desktop, tablet, phone and command-line
/// front ends all drive this class, so no musical behaviour lives in GUI code.
#include "core/app/Transport.h"
#include "core/audio/OfflineRenderer.h"
#include "core/audio/PlaybackEngine.h"
#include "core/devices/MidiDeviceManager.h"
#include "core/projects/ProjectStore.h"
#include <chrono>
#include <functional>
#include <optional>

namespace va {

struct OpenResult { std::vector<std::string> warnings; };

class Session {
public:
    using InstrumentFactory = std::function<std::unique_ptr<Instrument>()>;
    /// The factory provides one instrument for playback and a separate one for each offline render.
    /// Without a MIDI backend, external devices are unavailable and tracks routed to them are silent.
    explicit Session(InstrumentFactory factory, std::unique_ptr<MidiBackend> midiBackend = nullptr);

    /// Changes the instrument for playback and later renders. Only while no audio callback can be running;
    /// call prepareAudio() before it runs again.
    void setInstrumentFactory(InstrumentFactory factory);

    EventBus& bus() noexcept { return bus_; }
    ProjectStore& store() noexcept { return store_; }
    PlaybackEngine& engine() noexcept { return engine_; }
    Transport& transport() noexcept { return transport_; }
    [[nodiscard]] MusicalPosition position() const { return transport_.position(performanceTempo_); }
    /// Performs a note from an on-screen or computer keyboard.
    void playLive(std::uint8_t status, std::uint8_t data1, std::uint8_t data2);
    /// Velocity of each key held live, from any keyboard; 0 when up.
    [[nodiscard]] std::array<std::uint8_t, 128> liveKeys() const;
    [[nodiscard]] bool livePedal() const noexcept { return livePedal_.load(std::memory_order_relaxed); }
    /// Sets the performance tempo at the current position, keeping the score's own tempo changes.
    void setPerformanceBpm(double bpm, const std::string& mergeKey = {});
    MidiDeviceManager& midi() noexcept { return midi_; }
    [[nodiscard]] const ParameterRegistry& parameters() const noexcept { return registry_; }

    void newProject();
    /// Opens a .vaproj project or imports a .mid/.midi file. On failure the current project stays open.
    Result<OpenResult> open(const std::filesystem::path& path);
    Status save(const std::filesystem::path& path);
    /// The project's file, or empty when it has not been saved (including imported MIDI).
    [[nodiscard]] const std::filesystem::path& file() const noexcept { return file_; }

    /// Exports the notation, or the performance with tempo and dynamics applied.
    Status exportMidi(const std::filesystem::path& path, bool asPerformed) const;
    Result<RenderedAudio> render(double sampleRate) const;

    /// Sends a track to a device and switches that device on. An empty route plays internally.
    Status setRoute(const TrackRoute& route);
    /// Names of devices the project needs that cannot be used right now.
    [[nodiscard]] std::vector<std::string> missingDevices() const;
    /// Number of unmuted tracks that play on external devices and so are not in an audio export.
    [[nodiscard]] int externalTrackCount() const;
    /// Stops everything everywhere.
    void panic();

    /// Play or stop, for the space bar.
    void togglePlay();
    /// Call from the audio device's start callback, before processing begins.
    void prepareAudio(double sampleRate, int maxBlockSize, double outputLatencySeconds = 0.0);
    /// Recompiles for a changed sample rate. Message thread.
    void refreshPlan();

    /// Housekeeping; call a few times per second. Frees old plans and autosaves unsaved changes.
    void idle();
    void setAutosave(std::filesystem::path file, std::chrono::milliseconds interval);
    /// Present when a previous run ended without saving or discarding its changes.
    [[nodiscard]] bool hasRecovery() const;
    Status recover();
    /// Removes the recovery file. Call when the user discards it, and at normal exit.
    void discardRecovery();
private:
    [[nodiscard]] PlaybackPlan compile(double sampleRate);
    [[nodiscard]] const PerformanceGenerator& performer() const;
    void observeLive(std::uint8_t status, std::uint8_t data1, std::uint8_t data2);
    EventBus bus_;
    ProjectStore store_{bus_};
    ParameterRegistry registry_ = ParameterRegistry::createDefault();
    InstrumentFactory factory_;
    LiteralPerformer literal_;
    RulePerformer rules_;
    PlaybackEngine engine_;
    Transport transport_{engine_, store_};
    TempoMap performanceTempo_;
    std::array<std::atomic<std::uint8_t>, 128> liveKeys_{};
    std::atomic<bool> livePedal_{false};
    MidiDeviceManager midi_; ///< After the engine: closed first, because keyboards play into the engine.
    std::atomic<double> sampleRate_{48000.0};
    std::filesystem::path file_, recoveryFile_;
    std::chrono::milliseconds autosaveInterval_{0};
    std::chrono::steady_clock::time_point lastAutosave_ = std::chrono::steady_clock::now();
    std::uint64_t autosavedRevision_ = 0;
    EventBus::Subscription subscription_, midiSubscription_;
};

} // namespace va
