#include "apps/desktop/MainComponent.h"
#include "core/audio/DiagnosticTone.h"
#include "core/score/Phrases.h"
#include "platform/juce/JuceMidiBackend.h"

namespace va::ui {
namespace {
// Paths cross between JUCE and the core as UTF-8, which does not depend on the system locale.
std::filesystem::path toPath(const juce::File& f) { return std::filesystem::path(reinterpret_cast<const char8_t*>(f.getFullPathName().toRawUTF8())); }
juce::File toFile(const std::filesystem::path& p) { return p.empty() ? juce::File() : juce::File(juce::String::fromUTF8(reinterpret_cast<const char*>(p.u8string().c_str()))); }
const auto kCommand = juce::ModifierKeys::commandModifier;
const auto kShift = juce::ModifierKeys::shiftModifier;
}

MainComponent::MainComponent(Options options)
    : options_(std::move(options)),
      session_([] { return std::make_unique<DiagnosticTone>(); }, options_.openAudio ? platform::createJuceMidiBackend() : nullptr),
      roll_(session_, timeline_), lane_(session_, timeline_), keyboard_(session_), parts_(session_) {
    juce::LookAndFeel::setDefaultLookAndFeel(&theme_); // Dialogs and menus are separate windows and use the default.
    setWantsKeyboardFocus(true);
    addAndMakeVisible(strings_);
    setUpButton(open_, "Open", "Open a MIDI file or project (Ctrl/Cmd+O)", [this] { confirmDiscard([this] { chooseAndOpen(); }); });
    setUpButton(save_, "Save", "Save the project (Ctrl/Cmd+S)", [this] { save(false); });
    setUpButton(export_, "Export", "Export MIDI or audio", [this] { showExportMenu(); });
    setUpButton(undo_, "Undo", "Undo (Ctrl/Cmd+Z)", [this] { session_.store().undo(); });
    setUpButton(redo_, "Redo", "Redo (Ctrl/Cmd+Shift+Z)", [this] { session_.store().redo(); });
    setUpButton(audio_, "Audio", "Choose the audio output", [this] { showAudioSettings(); });
    setUpButton(piano_, "Piano", "Sound of the built-in concert grand", [this] { showPiano(); });
    piano_.setEnabled(false);
    setUpButton(devices_, "MIDI devices", "Connect digital pianos and keyboards", [this] { showDevices(); });
    setUpButton(panic_, "All notes off", "Stop every sound on every instrument (Esc twice)", [this] { session_.panic(); say("All notes off"); });
    panic_.setColour(juce::TextButton::textColourOffId, colour::felt.brighter(0.2f));

    setUpButton(play_, "PLAY", "Play from the start position (Space)", [this] { session_.transport().play(); });
    setUpButton(stop_, "STOP", "Stop and keep the place (Space)", [this] { session_.transport().stop(); });
    setUpButton(continue_, "CONTINUE", "Continue from the next bar (Enter)", [this] { session_.transport().resume(); });
    setUpButton(continueMenu_, "...", "Where to continue, and count-in", [this] { showContinueMenu(); });
    setUpButton(rewind_, "Start", "Return to the beginning (Home)", [this] { session_.transport().setStart(0); });
    continue_.setColour(juce::TextButton::buttonOnColourId, colour::brass);

    setUpButton(slower_, "-", "One beat per minute slower", [this] { nudgeTempo(-1.0); });
    setUpButton(faster_, "+", "One beat per minute faster", [this] { nudgeTempo(1.0); });
    setUpButton(tap_, "Tap", "Tap the beat to set the tempo", [this] { tapTempo(); });
    bpm_.setFont(font(34.0f, true));
    bpm_.setJustificationType(juce::Justification::centred);
    bpm_.setEditable(true);
    bpm_.setTooltip("Click to type a tempo");
    bpm_.setTitle("Tempo in beats per minute");
    bpm_.onTextChange = [this] { if (const double v = bpm_.getText().getDoubleValue(); v > 0.0) session_.setPerformanceBpm(v); updateTransport(); };
    addAndMakeVisible(bpm_);

    setUpParameter(tempo_, "Speed", params::kTempoScale);
    setUpParameter(dynamics_, "Level", params::kDynamicsLevel);
    setUpParameter(range_, "Contrast", params::kDynamicsRange);
    setUpParameter(amount_, "Amount", params::kHumanizeAmount);
    amount_.slider.setSkewFactor(1.0);

    addAndMakeVisible(volume_.label);
    addAndMakeVisible(volume_.slider);
    volume_.label.setText("Volume", juce::dontSendNotification);
    volume_.slider.setRange(-60.0, 6.0, 0.5);
    volume_.slider.setSkewFactorFromMidPoint(-12.0);
    volume_.slider.setTextValueSuffix(" dB");
    volume_.slider.setDoubleClickReturnValue(true, 0.0);
    volume_.slider.onValueChange = [this] {
        session_.store().edit("Change volume", [v = volume_.slider.getValue()](Project& p) { p.masterGainDb = v; }, "volume");
    };
    volume_.slider.onDragEnd = [this] { session_.store().endMerge(); };
    for (auto* c : {&tempo_, &dynamics_, &range_, &volume_, &amount_}) {
        c->label.setFont(font(14.0f));
        c->label.setColour(juce::Label::textColourId, colour::inkSoft);
        c->label.setBorderSize({});
        c->slider.setSliderStyle(juce::Slider::LinearHorizontal);
        c->slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 62, 24);
        c->slider.setMouseClickGrabsKeyboardFocus(false);
        c->slider.setTitle(c->label.getText());
    }

    humanize_.setButtonText("On");
    humanize_.setTitle("Humanize");
    humanize_.setTooltip("Shapes phrases, brings out the melody and breathes, using musical rules. It is not a trained AI model.");
    humanize_.setMouseClickGrabsKeyboardFocus(false);
    humanize_.onClick = [this] { setHumanize(humanize_.getToggleState()); };
    addAndMakeVisible(humanize_);
    const auto& characters = RulePerformer::characters();
    for (std::size_t i = 0; i < characters.size(); ++i) character_.addItem(characters[i].name, static_cast<int>(i) + 1);
    character_.setTitle("Interpretative character");
    character_.onChange = [this] {
        session_.store().edit("Change character", [id = std::string(RulePerformer::characters()[static_cast<std::size_t>(character_.getSelectedId() - 1)].id)](Project& p) { p.character = id; });
    };
    addAndMakeVisible(character_);

    const auto panelButton = [this](juce::TextButton& b, const char* text, const char* tip, bool open) {
        setUpButton(b, text, tip, [this] { resized(); repaint(); });
        b.setClickingTogglesState(true);
        b.setToggleState(open, juce::dontSendNotification);
    };
    panelButton(showKeyboard_, "Keyboard", "Show the piano keyboard", false);
    panelButton(showRoll_, "Piano roll", "Show and edit the notes", true);
    panelButton(showAutomation_, "Automation", "Draw tempo, dynamics and Humanize over time", false);
    panelButton(showParts_, "Parts", "Mute, solo and choose the instrument of each part", false);

    setUpButton(clearLane_, "Clear", "Remove all points from this lane", [this] { lane_.clearLane(); });
    const auto& all = session_.parameters().all();
    for (std::size_t i = 0; i < all.size(); ++i) parameter_.addItem(all[i].name, static_cast<int>(i) + 1);
    parameter_.setSelectedId(1, juce::dontSendNotification);
    parameter_.setTitle("Automation parameter");
    parameter_.onChange = [this] { lane_.setParameter(session_.parameters().all()[static_cast<std::size_t>(parameter_.getSelectedId() - 1)].id); updateControls(); };
    addAndMakeVisible(parameter_);

    status_.setFont(font(13.5f));
    status_.setMinimumHorizontalScale(1.0f);
    for (juce::Component* c : {static_cast<juce::Component*>(&status_), static_cast<juce::Component*>(&roll_), static_cast<juce::Component*>(&lane_),
                               static_cast<juce::Component*>(&keyboard_), static_cast<juce::Component*>(&parts_)}) addAndMakeVisible(c);
    lane_.setTooltip("Click to add a point, drag to move it, double-click to remove it, right-click to choose the curve");
    roll_.onSeek = [this](Tick t) { session_.transport().setStart(t); };
    roll_.onSelectionChanged = [this] {
        const auto n = roll_.selection().size();
        say(n == 0 ? juce::String() : juce::String(n) + (n == 1 ? " note" : " notes") + " selected. Delete removes, Up/Down transpose, Alt+Up/Down change velocity.");
    };
    keyboard_.setComponentID("keyboard");
    parts_.onHiddenChanged = [this](std::set<TrackId> hidden) { roll_.setHiddenTracks(std::move(hidden)); };
    parts_.onError = [this](const juce::String& e) { say(e, true); };

    subscription_ = session_.bus().subscribe<ProjectChanged>([this](const ProjectChanged& e) { projectChanged(e.replaced); });
    devicesSubscription_ = session_.bus().subscribe<MidiDevicesChanged>([this](const MidiDevicesChanged&) {
        if (options_.openAudio) deviceSettingsFile().replaceWithText(juce::String::fromUTF8(session_.midi().saveSettings().c_str()));
        parts_.refresh();
        warnAboutDevices();
    });
    options_.settingsFolder.createDirectory();
    session_.setAutosave(toPath(options_.settingsFolder.getChildFile("recovery.vaproj")), std::chrono::seconds(20));
    setSize(1240, 820);
    projectChanged(true);
    restorePianoSettings();
    loadPiano();

    if (options_.openAudio) {
        if (const auto file = deviceSettingsFile(); file.existsAsFile())
            if (const auto status = session_.midi().loadSettings(file.loadFileAsString().toStdString()); !status) say(juce::String::fromUTF8(status.error().c_str()), true);
        session_.midi().refresh();
        deviceListener_ = juce::MidiDeviceListConnection::make([safe = juce::Component::SafePointer(this)] { if (safe != nullptr) safe->session_.midi().refresh(); });
        device_ = std::make_unique<platform::JuceAudioDevice>(session_);
        const auto saved = juce::parseXML(audioSettingsFile());
        const auto error = device_->open(saved.get());
        if (error.isNotEmpty() || device_->manager().getCurrentAudioDevice() == nullptr)
            say("No audio output is available" + (error.isNotEmpty() ? ": " + error : juce::String(". Check Audio.")), true);
    }
    startTimerHz(30);
}

MainComponent::~MainComponent() {
    stopTimer();
    background_.removeAllJobs(true, 20000);
    deviceListener_.reset();
    deviceWindow_.reset();
    device_.reset(); // Audio must stop before the session goes away.
    juce::LookAndFeel::setDefaultLookAndFeel(nullptr);
}

void MainComponent::warnAboutDevices() {
    const auto missing = session_.missingDevices();
    if (missing.empty()) return;
    juce::StringArray names;
    for (const auto& n : missing) names.add(juce::String::fromUTF8(n.c_str()));
    say("Not connected: " + names.joinIntoString(", ") + ". Its parts are silent until it returns.", true);
}

void MainComponent::setUpButton(juce::TextButton& b, const char* text, const char* tip, std::function<void()> action) {
    b.setButtonText(text);
    b.setTooltip(tip);
    b.setMouseClickGrabsKeyboardFocus(false); // Otherwise Space would press this button again instead of playing.
    b.onClick = std::move(action);
    addAndMakeVisible(b);
}

void MainComponent::setUpParameter(Control& c, const char* text, const char* id) {
    const auto& d = *session_.parameters().find(id);
    c.label.setText(text, juce::dontSendNotification);
    c.slider.setRange(d.minimum, d.maximum, 0.01);
    c.slider.setSkewFactorFromMidPoint(d.defaultValue);
    c.slider.setDoubleClickReturnValue(true, d.defaultValue);
    c.slider.textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v * 100.0)) + "%"; };
    c.slider.valueFromTextFunction = [](const juce::String& t) { return t.getDoubleValue() / 100.0; };
    c.slider.onValueChange = [this, &c, key = std::string(id), text] {
        session_.store().edit(std::string("Change ") + juce::String(text).toLowerCase().toStdString(),
                              [&, v = c.slider.getValue()](Project& p) { p.automation.values[key] = v; }, key);
    };
    c.slider.onDragEnd = [this] { session_.store().endMerge(); };
    addAndMakeVisible(c.label);
    addAndMakeVisible(c.slider);
}

void MainComponent::projectChanged(bool replaced) {
    const auto& p = session_.store().project();
    timeline_.setLength(static_cast<double>(p.score->length()));
    if (replaced) timeline_.scrollTo(0.0);
    roll_.projectChanged(replaced);
    lane_.repaint();
    parts_.refresh();
    updateControls();
    if (replaced) warnAboutDevices();
}

void MainComponent::updateControls() {
    const auto& store = session_.store();
    const auto& p = store.project();
    const auto show = [&](Control& c, const char* id) {
        const auto* lane = p.automation.laneFor(id);
        const bool automated = lane != nullptr && lane->enabled && !lane->points.empty();
        c.slider.setEnabled(!automated);
        c.slider.setTooltip(automated ? "Controlled by its automation lane" : "");
        c.slider.setValue(p.automation.effectiveValue(*session_.parameters().find(id), session_.engine().positionTick()), juce::dontSendNotification);
    };
    show(tempo_, params::kTempoScale);
    show(dynamics_, params::kDynamicsLevel);
    show(range_, params::kDynamicsRange);
    show(amount_, params::kHumanizeAmount);
    for (juce::Component* c : {static_cast<juce::Component*>(&slower_), static_cast<juce::Component*>(&faster_), static_cast<juce::Component*>(&tap_), static_cast<juce::Component*>(&bpm_)})
        c->setEnabled(tempo_.slider.isEnabled());
    const bool human = p.performerId == RulePerformer::kId;
    humanize_.setToggleState(human, juce::dontSendNotification);
    humanize_.setButtonText(human ? "On" : "Off");
    amount_.slider.setEnabled(amount_.slider.isEnabled() && human);
    character_.setEnabled(human);
    const auto& characters = RulePerformer::characters();
    for (std::size_t i = 0; i < characters.size(); ++i) if (p.character == characters[i].id) character_.setSelectedId(static_cast<int>(i) + 1, juce::dontSendNotification);
    volume_.slider.setValue(p.masterGainDb, juce::dontSendNotification);
    undo_.setEnabled(store.canUndo());
    redo_.setEnabled(store.canRedo());
    const auto* lane = p.automation.laneFor(lane_.parameterId());
    clearLane_.setEnabled(lane != nullptr && !lane->points.empty());
    export_.setEnabled(p.score->noteCount() > 0);
    play_.setEnabled(p.score->noteCount() > 0);
    if (onTitleChanged) {
        const auto file = toFile(session_.file());
        onTitleChanged((file == juce::File() ? juce::String::fromUTF8(p.title.c_str()) : file.getFileNameWithoutExtension()) + (store.dirty() ? " (unsaved)" : ""));
    }
    updateTransport();
}

void MainComponent::updateTransport() {
    auto& transport = session_.transport();
    position_ = session_.position();
    state_ = transport.state();
    continueAt_ = transport.continueTick();
    play_.setToggleState(state_ == Transport::State::Playing || state_ == Transport::State::CountIn, juce::dontSendNotification);
    stop_.setEnabled(session_.engine().playRequested());
    continue_.setEnabled(continueAt_.has_value());
    continue_.setToggleState(continueAt_.has_value(), juce::dontSendNotification);
    const auto at = session_.store().project().score->meter.positionAt(continueAt_.value_or(0));
    continue_.setButtonText(!continueAt_ ? "CONTINUE" : "CONTINUE\nbar " + juce::String(at.bar) + (at.beat > 1 || at.tickInBeat > 0 ? ", beat " + juce::String(at.beat) : juce::String()));
    if (!bpm_.isBeingEdited()) bpm_.setText(juce::String(position_.performanceBpm, 1), juce::dontSendNotification);
}

KeyStates MainComponent::currentKeys(double tick) {
    KeyStates keys{};
    const auto& score = *session_.store().project().score;
    if (session_.engine().isPlaying() && !session_.engine().countingIn())
        for (std::size_t ti = 0; ti < score.tracks.size(); ++ti) {
            if (!isAudible(score, score.tracks[ti])) continue;
            for (const auto& n : score.tracks[ti].notes) {
                if (static_cast<double>(n.start) > tick) break; // Sorted by start.
                if (static_cast<double>(n.end()) > tick) keys[n.pitch] = {0.35f + 0.65f * static_cast<float>(n.velocity) / 127.0f, colour::track(static_cast<int>(ti))};
            }
        }
    const auto live = session_.liveKeys();
    for (std::size_t k = 0; k < live.size(); ++k) if (live[k] > 0) keys[k] = {0.35f + 0.65f * static_cast<float>(live[k]) / 127.0f, colour::brass};
    return keys;
}

void MainComponent::timerCallback() {
    auto& engine = session_.engine();
    const double tick = engine.positionTick();
    const bool playing = engine.playRequested();
    roll_.setPlayhead(tick, playing);
    lane_.setPlayhead(tick);
    const auto keys = currentKeys(tick);
    strings_.update(keys);
    if (keyboard_.isVisible()) {
        bool pedal = session_.livePedal();
        const auto& s = *session_.store().project().score;
        if (engine.isPlaying())
            for (const auto& t : s.tracks) {
                bool down = false;
                if (isAudible(s, t))
                    for (const auto& c : t.controls) { if (static_cast<double>(c.tick) > tick) break; if ((c.status & 0xF0) == 0xB0 && c.data1 == 64) down = c.data2 >= 64; }
                pedal = pedal || down;
            }
        keyboard_.update(keys, pedal);
    }
    const auto before = position_;
    const auto stateBefore = state_;
    updateTransport();
    if (before.tick != position_.tick || stateBefore != state_ || before.performanceBpm != position_.performanceBpm || before.totalBars != position_.totalBars) { repaint(positionArea_); repaint(progress_); repaint(tempoCard_); }
    peak_ = juce::jmax(engine.takePeak(), peak_ * 0.86f);
    repaint(meter_);
    if (++ticks_ % 10 == 0) {
        session_.idle();
        if (playing && !session_.store().project().automation.lanes.empty() && !juce::Component::isMouseButtonDownAnywhere()) updateControls();
    }
}

void MainComponent::nudgeTempo(double change) { session_.setPerformanceBpm(std::round(position_.performanceBpm + change)); }

void MainComponent::tapTempo() {
    if (const auto bpm = taps_.tap(juce::Time::getMillisecondCounterHiRes() * 0.001)) session_.setPerformanceBpm(std::round(*bpm * 2.0) / 2.0, "tap");
}

void MainComponent::setHumanize(bool on) {
    session_.store().edit(on ? "Humanize on" : "Humanize off", [on](Project& p) { p.performerId = on ? RulePerformer::kId : "literal"; });
}

void MainComponent::showContinueMenu() {
    const auto now = session_.store().project().transport;
    const auto set = [this](TransportSettings t) { return [this, t] { session_.store().edit("Change continue settings", [t](Project& p) { p.transport = t; }); }; };
    juce::PopupMenu menu;
    menu.addSectionHeader("CONTINUE from");
    const std::pair<const char*, ContinueMode> modes[] = {{"Next bar", ContinueMode::NextBar}, {"Next beat", ContinueMode::NextBeat}, {"Next phrase", ContinueMode::NextPhrase},
                                                          {"Exactly where it stopped", ContinueMode::CurrentPosition}, {"The start position", ContinueMode::Beginning}};
    for (const auto& [name, mode] : modes) menu.addItem(name, true, now.continueMode == mode, set({mode, now.countInBars}));
    menu.addSeparator();
    menu.addSectionHeader("Count-in before CONTINUE");
    for (const int bars : {0, 1, 2, 3, 4}) menu.addItem(bars == 0 ? juce::String("None") : juce::String(bars) + (bars == 1 ? " bar" : " bars"), true, now.countInBars == bars, set({now.continueMode, bars}));
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(continueMenu_));
}

Session::InstrumentFactory MainComponent::instruments() const {
    if (pianoBank_ == nullptr) return [] { return std::make_unique<DiagnosticTone>(); };
    return [bank = pianoBank_, controls = pianoControls_] { return std::make_unique<SampledPiano>(bank, controls); };
}

void MainComponent::loadPiano() {
    auto folder = options_.pianoFolder;
    if (folder == juce::File()) {
        if (!options_.openAudio) return;
        const auto app = juce::File::getSpecialLocation(juce::File::currentApplicationFile);
        folder = app.isDirectory() ? app.getChildFile("Contents/Resources/piano") : app.getSiblingFile("piano");
    }
    say("Loading the piano...");
    background_.addJob([safe = juce::Component::SafePointer(this), folder] {
        auto loaded = std::make_shared<Result<std::shared_ptr<const PianoBank>>>(PianoBank::load(toPath(folder)));
        juce::MessageManager::callAsync([safe, loaded] {
            if (safe == nullptr) return;
            if (*loaded) safe->installPiano(loaded->value());
            else safe->say("The piano could not be loaded, so a test tone plays instead. " + juce::String::fromUTF8(loaded->error().c_str()), true);
        });
    });
}

void MainComponent::installPiano(std::shared_ptr<const PianoBank> bank) {
    pianoBank_ = std::move(bank);
    const auto swap = [this] { session_.setInstrumentFactory(instruments()); };
    if (device_ != nullptr) device_->whileStopped(swap); else swap();
    piano_.setEnabled(true);
    if (status_.getText().startsWith("Loading")) say("The concert grand is ready.");
}

void MainComponent::showPiano() {
    if (pianoBank_ == nullptr) return;
    auto panel = std::make_unique<PianoPanel>(pianoControls_, juce::String::fromUTF8(pianoBank_->credit.c_str()), [safe = juce::Component::SafePointer(this)] { if (safe != nullptr) safe->savePianoSettings(); });
    juce::CallOutBox::launchAsynchronously(std::move(panel), piano_.getScreenBounds(), nullptr);
}

void MainComponent::savePianoSettings() const {
    juce::XmlElement x("PIANO");
    x.setAttribute("room", static_cast<double>(pianoControls_->room.load()));
    x.setAttribute("resonance", static_cast<double>(pianoControls_->resonance.load()));
    x.setAttribute("brightness", static_cast<double>(pianoControls_->brightness.load()));
    x.setAttribute("mechanics", static_cast<double>(pianoControls_->mechanics.load()));
    x.writeTo(options_.settingsFolder.getChildFile("piano.xml"));
}

void MainComponent::restorePianoSettings() {
    const auto x = juce::parseXML(options_.settingsFolder.getChildFile("piano.xml"));
    if (x == nullptr) return;
    const auto read = [&](const char* name, std::atomic<float>& v) { v.store(juce::jlimit(0.0f, 1.0f, static_cast<float>(x->getDoubleAttribute(name, static_cast<double>(v.load()))))); };
    read("room", pianoControls_->room);
    read("resonance", pianoControls_->resonance);
    read("brightness", pianoControls_->brightness);
    read("mechanics", pianoControls_->mechanics);
}

void MainComponent::showDevices() {
    if (deviceWindow_ == nullptr) {
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned(new DevicePanel(session_));
        o.dialogTitle = "MIDI devices";
        o.dialogBackgroundColour = colour::window;
        o.componentToCentreAround = this;
        o.useNativeTitleBar = true;
        o.resizable = true;
        deviceWindow_.reset(o.create());
    }
    deviceWindow_->setVisible(true);
    deviceWindow_->toFront(true);
}

void MainComponent::setPanel(const juce::String& name, bool open) {
    for (auto* b : {&showKeyboard_, &showRoll_, &showAutomation_, &showParts_}) if (b->getButtonText() == name) b->setToggleState(open, juce::dontSendNotification);
    resized();
    repaint();
}

void MainComponent::drawCard(juce::Graphics& g, juce::Rectangle<int> area, const juce::String& title) const {
    const auto r = area.toFloat();
    g.setGradientFill(juce::ColourGradient::vertical(colour::panel.brighter(0.05f), r.getY(), colour::panel.darker(0.25f), r.getBottom()));
    g.fillRoundedRectangle(r, 8.0f);
    g.setColour(colour::line);
    g.drawRoundedRectangle(r.reduced(0.5f), 8.0f, 1.0f);
    g.setColour(colour::ink);
    g.setFont(font(16.0f, true));
    g.drawText(title, area.reduced(14, 10).removeFromTop(22), juce::Justification::centredLeft);
}

void MainComponent::paint(juce::Graphics& g) {
    g.fillAll(colour::window);
    drawCard(g, tempoCard_, "Tempo");
    drawCard(g, dynamicsCard_, "Dynamics");
    drawCard(g, humanizeCard_, "Humanize");
    g.setFont(font(13.0f));
    g.setColour(colour::inkSoft);
    g.drawText("Score " + juce::String(position_.scoreBpm, 1) + " BPM", tempoCard_.reduced(14, 10).removeFromTop(22), juce::Justification::centredRight);
    g.drawText("Musical rules, not AI", humanizeCard_.reduced(14, 10).removeFromTop(22), juce::Justification::centredRight);
    g.setColour(colour::raised);
    g.fillRoundedRectangle(meter_.toFloat(), 2.0f);
    const float db = juce::Decibels::gainToDecibels(peak_, -60.0f);
    g.setColour(peak_ >= 1.0f ? colour::felt : colour::silver);
    g.fillRoundedRectangle(meter_.toFloat().withWidth(static_cast<float>(meter_.getWidth()) * juce::jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f)), 2.0f);
}

void MainComponent::paintOverChildren(juce::Graphics& g) {
    // Drawn over the string artwork, which is a child component.
    auto a = positionArea_;
    const char* state = state_ == Transport::State::Playing ? "Playing" : state_ == Transport::State::CountIn ? "Count-in" : state_ == Transport::State::WaitingForContinue ? "Stopped, ready to continue" : "Stopped";
    g.setColour(state_ == Transport::State::WaitingForContinue || state_ == Transport::State::CountIn ? colour::brass : colour::inkSoft);
    g.setFont(font(14.0f));
    g.drawText(juce::String(state) + (position_.section.empty() ? juce::String() : "   " + juce::String::fromUTF8(position_.section.c_str())), a.removeFromTop(20), juce::Justification::centredLeft);
    g.setColour(colour::ink);
    const auto big = font(54.0f, true);
    const juce::String bar(position_.bar);
    const int w = juce::GlyphArrangement::getStringWidthInt(big, bar) + 6;
    g.setFont(big);
    auto line = a.removeFromTop(52);
    g.drawText(bar, line.removeFromLeft(w), juce::Justification::centredLeft);
    // One mark per beat, filled up to the current one.
    const int beats = juce::jmin(position_.beatsInBar, 12);
    auto marks = line.removeFromTop(30).withTrimmedLeft(8).toFloat();
    for (int b = 1; b <= beats; ++b) {
        const auto dot = marks.removeFromLeft(15.0f).withSizeKeepingCentre(b == position_.beat ? 11.0f : 7.0f, b == position_.beat ? 11.0f : 7.0f);
        g.setColour(b == position_.beat ? colour::ink : colour::inkSoft.withAlpha(b < position_.beat ? 0.9f : 0.35f));
        g.fillEllipse(dot);
    }
    g.setColour(colour::inkSoft);
    g.setFont(font(14.0f));
    g.drawText("of " + juce::String(position_.totalBars) + " bars, beat " + juce::String(position_.beat), line.withTrimmedLeft(8), juce::Justification::centredLeft);
    g.setColour(colour::line);
    g.fillRect(progress_);
    g.setColour(colour::silver);
    g.fillRect(progress_.withWidth(juce::roundToInt(static_cast<double>(progress_.getWidth()) * position_.progress)));
}

void MainComponent::resized() {
    const bool narrow = getWidth() < 940;
    constexpr int kGap = 6;
    auto area = getLocalBounds();

    // Header: artwork behind files, transport and position.
    header_ = area.removeFromTop(narrow ? 226 : 162);
    strings_.setBounds(header_);
    auto head = header_.reduced(14, 10);
    progress_ = header_.withTop(header_.getBottom() - 3);
    auto files = head.removeFromTop(32);
    for (auto* b : {&open_, &save_, &export_}) { b->setBounds(files.removeFromLeft(68)); files.removeFromLeft(kGap); }
    files.removeFromLeft(kGap);
    for (auto* b : {&undo_, &redo_}) { b->setBounds(files.removeFromLeft(60)); files.removeFromLeft(kGap); }
    panic_.setBounds(files.removeFromRight(narrow ? 96 : 104)); files.removeFromRight(kGap);
    piano_.setBounds(files.removeFromRight(62)); files.removeFromRight(kGap);
    audio_.setBounds(files.removeFromRight(62)); files.removeFromRight(kGap);
    devices_.setBounds(files.removeFromRight(narrow ? 88 : 110));
    head.removeFromTop(14);
    auto transport = head.removeFromTop(76);
    const auto placeButtons = [&](juce::Rectangle<int> row) {
        const int unit = narrow ? juce::jmin(150, (row.getWidth() - 130) / 3) : 116;
        rewind_.setBounds(row.removeFromLeft(58).withSizeKeepingCentre(58, 40)); row.removeFromLeft(kGap + 2);
        play_.setBounds(row.removeFromLeft(unit)); row.removeFromLeft(kGap);
        stop_.setBounds(row.removeFromLeft(unit)); row.removeFromLeft(kGap);
        continue_.setBounds(row.removeFromLeft(unit + (narrow ? 0 : 34))); row.removeFromLeft(kGap);
        continueMenu_.setBounds(row.removeFromLeft(36).withSizeKeepingCentre(36, 40));
        return row;
    };
    if (narrow) { positionArea_ = transport; placeButtons(head.removeFromBottom(62)); }
    else { auto rest = placeButtons(transport.withSizeKeepingCentre(transport.getWidth(), 66)); positionArea_ = rest.withTrimmedLeft(26); }

    area.reduce(14, 10);
    // Cards.
    const int cardHeight = 136;
    juce::Rectangle<int> cards[3];
    if (narrow) {
        auto top = area.removeFromTop(cardHeight);
        cards[0] = top.removeFromLeft((top.getWidth() - 8) / 2); top.removeFromLeft(8); cards[1] = top;
        area.removeFromTop(8);
        cards[2] = area.removeFromTop(92);
    } else {
        auto row = area.removeFromTop(cardHeight);
        const int w = (row.getWidth() - 20) / 3;
        for (auto& c : cards) { c = row.removeFromLeft(w); row.removeFromLeft(10); }
    }
    tempoCard_ = cards[0]; dynamicsCard_ = cards[1]; humanizeCard_ = cards[2];
    const auto placeControl = [](Control& c, juce::Rectangle<int> r) { c.label.setBounds(r.removeFromLeft(64)); c.slider.setBounds(r); };
    {
        auto c = tempoCard_.reduced(14, 10).withTrimmedTop(26);
        placeControl(tempo_, c.removeFromBottom(28));
        auto row = c.withTrimmedBottom(4);
        tap_.setBounds(row.removeFromRight(54).withSizeKeepingCentre(54, 36)); row.removeFromRight(kGap);
        slower_.setBounds(row.removeFromLeft(40).withSizeKeepingCentre(40, 36));
        faster_.setBounds(row.removeFromRight(40).withSizeKeepingCentre(40, 36));
        bpm_.setBounds(row);
    }
    {
        auto c = dynamicsCard_.reduced(14, 10).withTrimmedTop(26);
        meter_ = c.removeFromBottom(4);
        const int h = c.getHeight() / 3;
        placeControl(dynamics_, c.removeFromTop(h)); placeControl(range_, c.removeFromTop(h)); placeControl(volume_, c.removeFromTop(h));
    }
    {
        auto c = humanizeCard_.reduced(14, 10).withTrimmedTop(28);
        if (narrow) { humanize_.setBounds(c.removeFromLeft(84)); character_.setBounds(c.removeFromLeft(190).withSizeKeepingCentre(190, 32)); c.removeFromLeft(12); placeControl(amount_, c); }
        else { auto row = c.removeFromTop(c.getHeight() / 2); humanize_.setBounds(row.removeFromLeft(88)); character_.setBounds(row.withSizeKeepingCentre(row.getWidth(), 32)); placeControl(amount_, c); }
    }
    area.removeFromTop(8);

    // Panels.
    status_.setBounds(area.removeFromBottom(22));
    area.removeFromBottom(4);
    auto toggles = area.removeFromTop(32);
    for (auto* b : {&showKeyboard_, &showRoll_, &showAutomation_, &showParts_}) { b->setBounds(toggles.removeFromLeft(104)); toggles.removeFromLeft(kGap); }
    area.removeFromTop(8);
    const bool roll = showRoll_.getToggleState(), automation = showAutomation_.getToggleState(), parts = showParts_.getToggleState(), keys = showKeyboard_.getToggleState();
    if (!keys) keyboard_.releaseComputerKeys();
    roll_.setVisible(roll); lane_.setVisible(automation); parameter_.setVisible(automation); clearLane_.setVisible(automation); parts_.setVisible(parts); keyboard_.setVisible(keys);
    if (parts) { parts_.setBounds(area.removeFromTop(juce::jmin(juce::jmax(PartsPanel::kRow, parts_.idealHeight()), area.getHeight() / 2))); area.removeFromTop(6); }
    if (keys) { keyboard_.setBounds(roll || automation ? area.removeFromBottom(juce::jlimit(96, 170, area.getHeight() / 3)) : area.removeFromBottom(juce::jmin(260, area.getHeight()))); area.removeFromBottom(6); }
    if (automation) {
        auto a = roll ? area.removeFromBottom(juce::jlimit(96, 200, area.getHeight() / 2)) : area;
        auto bar = a.removeFromTop(30);
        parameter_.setBounds(bar.removeFromLeft(190)); bar.removeFromLeft(kGap); clearLane_.setBounds(bar.removeFromLeft(66));
        a.removeFromTop(4);
        lane_.setBounds(a);
        area.removeFromBottom(6);
    }
    if (roll) roll_.setBounds(area);
}

bool MainComponent::keyPressed(const juce::KeyPress& k) {
    using juce::KeyPress;
    if (k == KeyPress::spaceKey) { session_.togglePlay(); return true; }
    if (k == KeyPress::returnKey) { session_.transport().resume(); return true; }
    if (k == KeyPress::homeKey) { session_.transport().setStart(0); return true; }
    if (k == KeyPress::escapeKey) {
        const auto now = juce::Time::getMillisecondCounter();
        if (now - lastEscape_ < 600) panic_.triggerClick();
        lastEscape_ = now;
        return true;
    }
    if (k == KeyPress('z', kCommand, 0)) { session_.store().undo(); return true; }
    if (k == KeyPress('z', kCommand | kShift, 0) || k == KeyPress('y', kCommand, 0)) { session_.store().redo(); return true; }
    if (k == KeyPress('s', kCommand, 0)) { save(false); return true; }
    if (k == KeyPress('s', kCommand | kShift, 0)) { save(true); return true; }
    if (k == KeyPress('o', kCommand, 0)) { open_.triggerClick(); return true; }
    return keyboard_.isVisible() && KeyboardView::isComputerKey(k); // Handled in keyStateChanged.
}

bool MainComponent::keyStateChanged(bool) { return keyboard_.isVisible() && !bpm_.isBeingEdited() && keyboard_.computerKeysChanged(); }

void MainComponent::say(const juce::String& text, bool isError) {
    status_.setColour(juce::Label::textColourId, isError ? colour::playhead : colour::inkSoft);
    status_.setText(text, juce::dontSendNotification);
}

void MainComponent::openFile(const juce::File& file) {
    const auto result = session_.open(toPath(file));
    if (!result) { say(juce::String::fromUTF8(result.error().c_str()), true); return; }
    juce::StringArray notes;
    for (const auto& w : result.value().warnings) notes.add(juce::String::fromUTF8(w.c_str()));
    say(notes.isEmpty() ? "Opened " + file.getFileName() : notes.joinIntoString(". "));
}

void MainComponent::chooseAndOpen() {
    chooser_ = std::make_unique<juce::FileChooser>("Open a MIDI file or project", toFile(session_.file()), "*.mid;*.midi;*.vaproj");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [this](const juce::FileChooser& c) { if (c.getResult() != juce::File()) openFile(c.getResult()); });
}

void MainComponent::save(bool as, std::function<void()> then) {
    const auto write = [this, then](const juce::File& file) {
        const auto status = session_.save(toPath(file));
        if (!status) { say(juce::String::fromUTF8(status.error().c_str()), true); return; }
        say("Saved " + file.getFileName());
        updateControls();
        if (then) then();
    };
    if (!as && !session_.file().empty()) { write(toFile(session_.file())); return; }
    const auto start = session_.file().empty()
        ? juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(juce::File::createLegalFileName(juce::String::fromUTF8(session_.store().project().title.c_str())) + ".vaproj")
        : toFile(session_.file());
    chooser_ = std::make_unique<juce::FileChooser>("Save the project", start, "*.vaproj");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [write](const juce::FileChooser& c) { if (c.getResult() != juce::File()) write(c.getResult().withFileExtension("vaproj")); });
}

void MainComponent::confirmDiscard(std::function<void()> next) {
    if (!session_.store().dirty()) { next(); return; }
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::NoIcon)
                                     .withTitle("Save changes?").withMessage("This project has unsaved changes.")
                                     .withButton({"Save", 1})
                                     .withButton(juce::MessageBoxButtonOptions("Discard changes", 2).withRole(juce::MessageBoxButtonRole::destroy))
                                     .withButton(juce::MessageBoxButtonOptions("Cancel", 0).withRole(juce::MessageBoxButtonRole::cancel)).withAssociatedComponent(this),
                                 [safe = juce::Component::SafePointer(this), next = std::move(next)](int choice) {
        if (safe == nullptr) return;
        if (choice == 1) safe->save(false, next);
        else if (choice == 2) { safe->session_.discardRecovery(); next(); }
    });
}

void MainComponent::offerRecovery() {
    if (!session_.hasRecovery()) return;
    juce::AlertWindow::showAsync(juce::MessageBoxOptions().withIconType(juce::MessageBoxIconType::NoIcon)
                                     .withTitle("Recover unsaved work?").withMessage("The last session ended before its changes were saved.")
                                     .withButton({"Recover", 1})
                                     .withButton(juce::MessageBoxButtonOptions("Delete unsaved work", 2).withRole(juce::MessageBoxButtonRole::destroy)).withAssociatedComponent(this),
                                 [safe = juce::Component::SafePointer(this)](int choice) {
        if (safe == nullptr) return;
        if (choice == 1) {
            const auto status = safe->session_.recover();
            safe->say(status ? juce::String("Recovered. Save the project to keep it.") : juce::String::fromUTF8(status.error().c_str()), !status);
        } else if (choice == 2) safe->session_.discardRecovery();
    });
}

void MainComponent::showExportMenu() {
    juce::PopupMenu menu;
    menu.addItem("MIDI as written", [this] { exportTo("Export MIDI", "mid", [this](const auto& p) { return session_.exportMidi(p, false); }); });
    menu.addItem("MIDI as performed (tempo and dynamics applied)", [this] { exportTo("Export MIDI", "mid", [this](const auto& p) { return session_.exportMidi(p, true); }); });
    menu.addItem("Audio, WAV 24-bit 48 kHz ", !rendering_, false, [this] { exportAudio(); });
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(export_));
}

void MainComponent::exportTo(const char* title, const char* extension, std::function<Status(const std::filesystem::path&)> write) {
    const juce::String ext(extension);
    const auto start = juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                           .getChildFile(juce::File::createLegalFileName(juce::String::fromUTF8(session_.store().project().title.c_str())) + "." + ext);
    chooser_ = std::make_unique<juce::FileChooser>(title, start, "*." + ext);
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, ext, write](const juce::FileChooser& c) {
        if (c.getResult() == juce::File()) return;
        const auto file = c.getResult().withFileExtension(ext);
        const auto status = write(toPath(file));
        if (!status) say(juce::String::fromUTF8(status.error().c_str()), true);
        else if (!rendering_) say("Exported " + file.getFileName());
    });
}

void MainComponent::exportAudio() {
    exportTo("Export audio", "wav", [this](const std::filesystem::path& path) -> Status {
        rendering_ = true;
        say("Exporting audio...");
        // The job works on its own copy of the project, so editing can continue meanwhile.
        auto copy = std::make_shared<Session>(instruments());
        copy->store().replace(session_.store().project(), true);
        background_.addJob([safe = juce::Component::SafePointer(this), copy, path] {
            juce::String error;
            if (const auto audio = copy->render(48000.0); !audio) error = juce::String::fromUTF8(audio.error().c_str());
            else if (const auto status = writeWav(path, audio.value()); !status) error = juce::String::fromUTF8(status.error().c_str());
            juce::MessageManager::callAsync([safe, error, path] {
                if (safe == nullptr) return;
                safe->rendering_ = false;
                const int outside = safe->session_.externalTrackCount();
                safe->say(error.isNotEmpty() ? error : "Exported " + toFile(path).getFileName() + (outside > 0 ? ". Parts played by external instruments are not in the file." : ""), error.isNotEmpty());
            });
        });
        return okStatus();
    });
}

void MainComponent::showAudioSettings() {
    if (device_ == nullptr) return;
    auto panel = std::make_unique<juce::AudioDeviceSelectorComponent>(device_->manager(), 0, 0, 1, 2, false, false, true, false);
    panel->setSize(520, 340);
    juce::DialogWindow::LaunchOptions o;
    o.content.setOwned(panel.release());
    o.dialogTitle = "Audio settings";
    o.dialogBackgroundColour = colour::panel;
    o.componentToCentreAround = this;
    o.useNativeTitleBar = true;
    o.resizable = false;
    auto* window = o.create();
    window->enterModalState(true, juce::ModalCallbackFunction::create([safe = juce::Component::SafePointer(this)](int) {
        if (safe == nullptr || safe->device_ == nullptr) return;
        if (const auto xml = safe->device_->manager().createStateXml()) xml->writeTo(safe->audioSettingsFile());
    }), true);
    window->setVisible(true);
}

bool MainComponent::isInterestedInFileDrag(const juce::StringArray& files) {
    return files.size() == 1 && juce::File(files[0]).hasFileExtension("mid;midi;vaproj");
}
void MainComponent::filesDropped(const juce::StringArray& files, int, int) {
    confirmDiscard([this, file = juce::File(files[0])] { openFile(file); });
}

} // namespace va::ui
