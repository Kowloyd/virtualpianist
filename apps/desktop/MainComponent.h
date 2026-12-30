#pragma once
#include "gui/shared/AutomationPanel.h"
#include "gui/shared/DevicePanel.h"
#include "gui/shared/KeyboardView.h"
#include "gui/shared/PartsPanel.h"
#include "gui/shared/PianoPanel.h"
#include "gui/shared/PianoRoll.h"
#include "gui/shared/PhotoBackdrop.h"
#include "gui/shared/ScoreView.h"
#include "gui/shared/Theme.h"
#include "gui/shared/ToolWindow.h"
#include "platform/juce/JuceAudioDevice.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace va::ui {

/// The central performance screen. It holds only what is needed while playing: transport, position, tempo,
/// dynamics and Humanize. Everything else opens in its own window. No musical logic lives here.
class MainComponent final : public juce::Component, public juce::FileDragAndDropTarget, private juce::Timer {
public:
    struct Options {
        bool openAudio = true; ///< Also opens MIDI devices.
        juce::File settingsFolder;
        /// Where piano.json is; searched beside the application when empty and openAudio is set.
        juce::File pianoFolder;
    };
    explicit MainComponent(Options options);
    ~MainComponent() override;

    Session& session() noexcept { return session_; }
    PianoRoll& pianoRoll() noexcept { return roll_; }
    AutomationEditor& automation() noexcept { return automation_.lane; }
    ScoreView& score() noexcept { return score_; }
    KeyboardView& keyboard() noexcept { return keyboard_; }
    PartsPanel& parts() noexcept { return parts_; }
    /// Opens or closes a window by the name on its button, such as "Score".
    void setWindow(const juce::String& name, bool open);
    [[nodiscard]] bool windowOpen(const juce::String& name) const;
    void openFile(const juce::File& file);
    [[nodiscard]] bool pianoReady() const noexcept { return pianoBank_ != nullptr; }
    /// Asks about unsaved changes when there are any, then continues unless the user cancels.
    void confirmDiscard(std::function<void()> next);
    void offerRecovery();
    std::function<void(const juce::String&)> onTitleChanged;

    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    bool keyStateChanged(bool isKeyDown) override;
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int, int) override;
private:
    struct Tool { juce::TextButton button; juce::Component* content = nullptr; std::unique_ptr<ToolWindow> window; };
    void addTool(const char* name, const char* tip, juce::Component& content, int minimumWidth, int minimumHeight);
    void saveWindows() const;
    void restoreWindows();
    struct Control { juce::Label label; juce::Slider slider; };
    void setUpButton(juce::TextButton& b, const char* text, const char* tip, std::function<void()> action);
    void setUpParameter(Control& c, const char* text, const char* parameterId);
    void timerCallback() override;
    void projectChanged(bool replaced);
    void updateControls();
    void chooseAndOpen();
    void save(bool as, std::function<void()> then = {});
    void showExportMenu();
    void exportTo(const char* title, const char* extension, std::function<Status(const std::filesystem::path&)> write);
    void exportAudio();
    void showAudioSettings();
    void showDevices();
    void showPiano();
    void loadPiano();
    void installPiano(std::shared_ptr<const PianoBank> bank);
    void savePianoSettings() const;
    void restorePianoSettings();
    void warnAboutDevices();
    void showContinueMenu();
    void setHumanize(bool on);
    void tapTempo();
    void nudgeTempo(double bpm);
    void updateTransport();
    [[nodiscard]] Session::InstrumentFactory instruments() const;
    [[nodiscard]] KeyStates currentKeys(double tick);
    struct Layer final : juce::Component {
        explicit Layer(MainComponent& o) : owner(o) { setInterceptsMouseClicks(false, false); }
        void paint(juce::Graphics&) override;
        MainComponent& owner;
    };
    void paintLayer(juce::Graphics& g);
    void drawCard(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title) const;
    void say(const juce::String& text, bool isError = false);
    [[nodiscard]] juce::File deviceSettingsFile() const { return options_.settingsFolder.getChildFile("devices.json"); }
    [[nodiscard]] juce::File audioSettingsFile() const { return options_.settingsFolder.getChildFile("audio.xml"); }

    Options options_;
    Theme theme_;
    Session session_;
    Timeline timeline_;
    juce::TextButton open_, save_, export_, undo_, redo_, audio_, devices_, piano_, panic_;
    juce::TextButton play_, stop_, continue_, continueMenu_, rewind_, slower_, faster_, tap_;
    juce::Label status_, bpm_;
    juce::ToggleButton humanize_;
    juce::ComboBox character_;
    Control tempo_, dynamics_, range_, left_, right_, volume_, amount_;
    PhotoBackdrop backdrop_;
    Layer layer_{*this};
    PianoRoll roll_;
    AutomationPanel automation_;
    ScoreView score_;
    KeyboardView keyboard_;
    PartsPanel parts_;
    juce::TooltipWindow tooltips_{nullptr, 600};
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::ThreadPool background_{juce::ThreadPoolOptions{}.withNumberOfThreads(1)};
    std::unique_ptr<platform::JuceAudioDevice> device_;
    std::shared_ptr<PianoControls> pianoControls_ = std::make_shared<PianoControls>();
    std::shared_ptr<const PianoBank> pianoBank_;
    std::unique_ptr<juce::DialogWindow> deviceWindow_;
    std::vector<std::unique_ptr<Tool>> tools_; ///< After the contents, so the windows close first.
    std::unique_ptr<juce::XmlElement> windowPlaces_;
    std::optional<juce::MidiDeviceListConnection> deviceListener_;
    TapTempo taps_;
    MusicalPosition position_;
    Transport::State state_ = Transport::State::Stopped;
    std::optional<Tick> continueAt_;
    juce::Rectangle<int> positionArea_, progress_, tempoCard_, dynamicsCard_, humanizeCard_;
    juce::Rectangle<int> meter_;
    float peak_ = 0.0f;
    int ticks_ = 0;
    std::uint32_t lastEscape_ = 0;
    bool rendering_ = false;
    EventBus::Subscription subscription_, devicesSubscription_;
};

} // namespace va::ui
