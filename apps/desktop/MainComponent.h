#pragma once
#include "gui/shared/AutomationEditor.h"
#include "gui/shared/DevicePanel.h"
#include "gui/shared/KeyboardView.h"
#include "gui/shared/PartsPanel.h"
#include "gui/shared/PianoPanel.h"
#include "gui/shared/PianoRoll.h"
#include "gui/shared/StringField.h"
#include "gui/shared/Theme.h"
#include "platform/juce/JuceAudioDevice.h"
#include <juce_audio_utils/juce_audio_utils.h>

namespace va::ui {

/// The central performance screen: transport, position, tempo, dynamics and Humanize are always visible;
/// keyboard, piano roll, automation and parts open below on demand. No musical logic lives here.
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
    AutomationEditor& automation() noexcept { return lane_; }
    void setPanel(const juce::String& name, bool open);
    void openFile(const juce::File& file);
    [[nodiscard]] bool pianoReady() const noexcept { return pianoBank_ != nullptr; }
    /// Asks about unsaved changes when there are any, then continues unless the user cancels.
    void confirmDiscard(std::function<void()> next);
    void offerRecovery();
    std::function<void(const juce::String&)> onTitleChanged;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    bool keyStateChanged(bool isKeyDown) override;
    void focusLost(FocusChangeType) override { keyboard_.releaseComputerKeys(); }
    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int, int) override;
private:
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
    void drawCard(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title) const;
    void say(const juce::String& text, bool isError = false);
    [[nodiscard]] juce::File deviceSettingsFile() const { return options_.settingsFolder.getChildFile("devices.json"); }
    [[nodiscard]] juce::File audioSettingsFile() const { return options_.settingsFolder.getChildFile("audio.xml"); }

    Options options_;
    Theme theme_;
    Session session_;
    Timeline timeline_;
    juce::TextButton open_, save_, export_, undo_, redo_, audio_, devices_, piano_, panic_, clearLane_;
    juce::TextButton play_, stop_, continue_, continueMenu_, rewind_, slower_, faster_, tap_;
    juce::TextButton showKeyboard_, showRoll_, showAutomation_, showParts_;
    juce::Label status_, bpm_;
    juce::ToggleButton humanize_;
    juce::ComboBox character_;
    Control tempo_, dynamics_, range_, volume_, amount_;
    juce::ComboBox parameter_;
    StringField strings_;
    PianoRoll roll_;
    AutomationEditor lane_;
    KeyboardView keyboard_;
    PartsPanel parts_;
    juce::TooltipWindow tooltips_{this, 600};
    std::unique_ptr<juce::FileChooser> chooser_;
    juce::ThreadPool background_{juce::ThreadPoolOptions{}.withNumberOfThreads(1)};
    std::unique_ptr<platform::JuceAudioDevice> device_;
    std::shared_ptr<PianoControls> pianoControls_ = std::make_shared<PianoControls>();
    std::shared_ptr<const PianoBank> pianoBank_;
    std::unique_ptr<juce::DialogWindow> deviceWindow_;
    std::optional<juce::MidiDeviceListConnection> deviceListener_;
    TapTempo taps_;
    MusicalPosition position_;
    Transport::State state_ = Transport::State::Stopped;
    std::optional<Tick> continueAt_;
    juce::Rectangle<int> header_, positionArea_, progress_, tempoCard_, dynamicsCard_, humanizeCard_;
    juce::Rectangle<int> meter_;
    float peak_ = 0.0f;
    int ticks_ = 0;
    std::uint32_t lastEscape_ = 0;
    bool rendering_ = false;
    EventBus::Subscription subscription_, devicesSubscription_;
};

} // namespace va::ui
