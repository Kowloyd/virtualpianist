#include "gui/shared/DevicePanel.h"
#include "gui/shared/Theme.h"

namespace va::ui {

/// A heading, an input or an output.
struct DevicePanel::Row final : juce::Component {
    juce::String heading, name, state;
    bool connected = false, lit = false, isInput = false;
    DeviceRef device;
    juce::ToggleButton use{"Use"}, here{"Play in app"};
    juce::ComboBox channel, thru;
    juce::Slider amount; ///< Transposition for inputs, timing for outputs.
    juce::TextButton test{"Test"}, forget{"Remove"};
    [[nodiscard]] int height() const { return heading.isNotEmpty() ? 34 : 74; }
    void paint(juce::Graphics& g) override {
        if (heading.isNotEmpty()) {
            g.setColour(colour::inkSoft); g.setFont(font(14.0f, true));
            g.drawText(heading, getLocalBounds().withTrimmedBottom(4), juce::Justification::bottomLeft);
            return;
        }
        g.setColour(colour::panel); g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(0.0f, 3.0f), 6.0f);
        g.setColour(lit ? colour::brass : connected ? colour::silver : colour::line);
        g.fillEllipse(14.0f, 17.0f, 9.0f, 9.0f);
        g.setColour(colour::ink); g.setFont(font(15.5f, true));
        g.drawText(name, 34, 9, getWidth() - 200, 24, juce::Justification::centredLeft);
        g.setColour(colour::inkSoft); g.setFont(font(13.0f));
        g.drawText(state, getWidth() - 170, 9, 156, 24, juce::Justification::centredRight);
    }
    void resized() override {
        auto a = getLocalBounds().withTrimmedLeft(34).withTrimmedRight(12).withTop(36).withHeight(28);
        use.setBounds(a.removeFromLeft(82));
        if (forget.isVisible()) { forget.setBounds(a.removeFromRight(80)); a.removeFromRight(6); }
        if (isInput) {
            here.setBounds(a.removeFromLeft(130));
            thru.setBounds(a.removeFromRight(juce::jmin(200, a.getWidth() / 3))); a.removeFromRight(6);
            channel.setBounds(a.removeFromRight(130)); a.removeFromRight(6);
        } else { test.setBounds(a.removeFromRight(70)); a.removeFromRight(6); }
        amount.setBounds(a.removeFromRight(juce::jmin(250, a.getWidth())));
    }
};

class DevicePanel::Monitor final : public juce::Component {
public:
    explicit Monitor(MidiMonitor& m) : monitor_(m) {}
    void update() {
        auto fresh = monitor_.since(last_);
        if (fresh.empty()) return;
        last_ = fresh.back().number;
        for (auto& e : fresh) lines_.push_back(std::move(e));
        while (lines_.size() > 200) lines_.pop_front();
        repaint();
    }
    void clear() { monitor_.clear(); lines_.clear(); repaint(); }
    void paint(juce::Graphics& g) override {
        g.setColour(colour::field); g.fillRoundedRectangle(getLocalBounds().toFloat(), 6.0f);
        if (lines_.empty()) { g.setColour(colour::inkSoft); g.setFont(font(14.0f)); g.drawText("Play a key to see its messages here", getLocalBounds(), juce::Justification::centred); return; }
        g.setFont(font(13.5f));
        int y = getHeight() - 24;
        for (auto it = lines_.rbegin(); it != lines_.rend() && y > 0; ++it, y -= 20) {
            const bool in = it->kind == MonitorEntry::Kind::Input;
            g.setColour(colour::inkSoft);
            g.drawText(juce::String(it->seconds, 3), 10, y, 70, 20, juce::Justification::centredRight);
            g.setColour(it->kind == MonitorEntry::Kind::Echo ? colour::inkSoft : in ? colour::brass : colour::silver);
            g.drawText(it->kind == MonitorEntry::Kind::Echo ? "Echo ignored" : in ? "In" : "Out", 94, y, 84, 20, juce::Justification::centredLeft);
            g.setColour(colour::inkSoft);
            g.drawText(juce::String::fromUTF8(it->device.c_str()), 182, y, 170, 20, juce::Justification::centredLeft);
            g.setColour(colour::ink);
            g.drawText(juce::String(describeMidi(it->bytes)), 360, y, getWidth() - 370, 20, juce::Justification::centredLeft);
        }
    }
private:
    MidiMonitor& monitor_;
    std::deque<MonitorEntry> lines_;
    std::uint64_t last_ = 0;
};

DevicePanel::DevicePanel(Session& s) : session_(s), monitor_(std::make_unique<Monitor>(s.midi().monitor())) {
    viewport_.setViewedComponent(&list_, false);
    viewport_.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport_);
    addAndMakeVisible(*monitor_);
    rescan_.onClick = [this] { session_.midi().refresh(); };
    clear_.onClick = [this] { monitor_->clear(); };
    timing_.onClick = [this] { session_.midi().monitor().setShowTiming(timing_.getToggleState()); };
    message_.setFont(font(13.5f));
    message_.setColour(juce::Label::textColourId, colour::inkSoft);
    for (juce::Component* c : {static_cast<juce::Component*>(&rescan_), static_cast<juce::Component*>(&clear_), static_cast<juce::Component*>(&timing_), static_cast<juce::Component*>(&message_)}) addAndMakeVisible(c);
    // Rebuilding later keeps a control alive while its own callback is running.
    subscription_ = s.bus().subscribe<MidiDevicesChanged>([this](const MidiDevicesChanged&) { triggerAsyncUpdate(); });
    setSize(820, 640);
    rebuild();
    startTimerHz(15);
}
DevicePanel::~DevicePanel() { session_.midi().monitor().setShowTiming(false); }

void DevicePanel::rebuild() {
    if (juce::Component::isMouseButtonDownAnywhere()) { triggerAsyncUpdate(); return; } // Not in the middle of a drag.
    rows_.clear();
    const auto inputs = session_.midi().inputs();
    const auto outputs = session_.midi().outputs();
    const auto add = [this](std::unique_ptr<Row> r) { list_.addAndMakeVisible(*r); rows_.push_back(std::move(r)); };
    const auto heading = [&](const juce::String& t) { auto r = std::make_unique<Row>(); r->heading = t; add(std::move(r)); };
    const auto common = [this](Row& r, const DeviceRef& d, bool connected, bool open, bool enabled) {
        r.device = d;
        r.name = juce::String::fromUTF8(d.name.c_str());
        r.connected = connected;
        r.state = !connected ? "Not connected" : open ? "Ready" : enabled ? "Could not be opened" : "Off";
        r.use.setToggleState(enabled, juce::dontSendNotification);
        r.addAndMakeVisible(r.use);
        if (!connected) { r.forget.onClick = [this, d] { session_.midi().forget(d); }; r.addAndMakeVisible(r.forget); }
        r.amount.setSliderStyle(juce::Slider::LinearHorizontal);
        r.amount.setTextBoxStyle(juce::Slider::TextBoxRight, false, 96, 24);
        r.addAndMakeVisible(r.amount);
    };

    heading(inputs.empty() ? "Keyboards: none found" : "Keyboards");
    for (const auto& i : inputs) {
        auto row = std::make_unique<Row>();
        auto& r = *row;
        r.isInput = true;
        common(r, i.device, i.connected, i.open, i.settings.enabled);
        r.here.setToggleState(i.settings.playInternal, juce::dontSendNotification);
        r.here.setTooltip("Sound this keyboard in the application");
        r.channel.addItem("All channels", 1);
        int channel = 1;
        for (int c = 1; c <= 16; ++c) { r.channel.addItem("Only channel " + juce::String(c), c + 1); if (i.settings.channelMask == (1u << (c - 1))) channel = c + 1; }
        r.channel.setSelectedId(channel, juce::dontSendNotification);
        r.thru.addItem("Send to: nothing", 1);
        int thru = 1;
        for (std::size_t o = 0; o < outputs.size(); ++o)
            if (outputs[o].device.name != i.device.name) {
                r.thru.addItem("Send to: " + juce::String::fromUTF8(outputs[o].device.name.c_str()), static_cast<int>(o) + 2);
                if (!i.settings.thru.empty() && outputs[o].device.name == i.settings.thru.name) thru = static_cast<int>(o) + 2;
            }
        r.thru.setSelectedId(thru, juce::dontSendNotification);
        r.amount.setRange(-24, 24, 1);
        r.amount.setValue(i.settings.transpose, juce::dontSendNotification);
        r.amount.textFromValueFunction = [](double v) { const int n = juce::roundToInt(v); return (n > 0 ? "+" : "") + juce::String(n) + " semitones"; };
        r.amount.updateText();
        r.amount.setTooltip("Transposition");
        const auto apply = [this, &r, settings = i.settings, outputs] {
            auto next = settings;
            next.enabled = r.use.getToggleState();
            next.playInternal = r.here.getToggleState();
            next.channelMask = r.channel.getSelectedId() <= 1 ? std::uint16_t{0xFFFF} : static_cast<std::uint16_t>(1u << (r.channel.getSelectedId() - 2));
            next.transpose = juce::roundToInt(r.amount.getValue());
            const int o = r.thru.getSelectedId() - 2;
            next.thru = o >= 0 ? outputs[static_cast<std::size_t>(o)].device : DeviceRef{};
            if (o >= 0 && !outputs[static_cast<std::size_t>(o)].settings.enabled) { auto on = outputs[static_cast<std::size_t>(o)].settings; on.enabled = true; session_.midi().setOutput(next.thru, on); }
            const auto status = session_.midi().setInput(r.device, next);
            say(status ? juce::String() : juce::String::fromUTF8(status.error().c_str()));
        };
        r.use.onClick = r.here.onClick = apply;
        r.channel.onChange = r.thru.onChange = apply;
        r.amount.onValueChange = apply;
        for (juce::Component* c : {static_cast<juce::Component*>(&r.here), static_cast<juce::Component*>(&r.channel), static_cast<juce::Component*>(&r.thru)}) r.addAndMakeVisible(c);
        add(std::move(row));
    }
    heading(outputs.empty() ? "Pianos and sound modules: none found" : "Pianos and sound modules");
    for (const auto& o : outputs) {
        auto row = std::make_unique<Row>();
        auto& r = *row;
        common(r, o.device, o.connected, o.open, o.settings.enabled);
        r.amount.setRange(-200, 200, 1);
        r.amount.setValue(o.settings.offsetMs, juce::dontSendNotification);
        r.amount.setDoubleClickReturnValue(true, 0.0);
        r.amount.textFromValueFunction = [](double v) { const int n = juce::roundToInt(v); return n == 0 ? juce::String("On time") : juce::String(std::abs(n)) + (n < 0 ? " ms earlier" : " ms later"); };
        r.amount.updateText();
        r.amount.setTooltip("Shifts this instrument in time, to line it up with the others");
        r.test.setEnabled(o.open);
        r.test.setTooltip("Play four notes on this device");
        r.test.onClick = [this, d = o.destination] { session_.midi().hub().playTest(d); };
        r.addAndMakeVisible(r.test);
        const auto apply = [this, &r] { session_.midi().setOutput(r.device, {r.use.getToggleState(), r.amount.getValue()}); };
        r.use.onClick = apply;
        r.amount.onValueChange = apply;
        add(std::move(row));
    }
    resized();
}

void DevicePanel::timerCallback() {
    monitor_->update();
    const auto now = MidiOutputHub::nowNs();
    const auto inputs = session_.midi().inputs();
    const auto outputs = session_.midi().outputs();
    for (auto& r : rows_) {
        std::int64_t at = 0;
        if (r->isInput) { for (const auto& i : inputs) if (i.device == r->device) at = i.lastActivityNs; }
        else for (const auto& o : outputs) if (o.device == r->device) at = o.lastActivityNs;
        if (const bool lit = at > 0 && now - at < 180'000'000; lit != r->lit) { r->lit = lit; r->repaint(0, 0, 30, 34); }
    }
}

void DevicePanel::paint(juce::Graphics& g) {
    g.fillAll(colour::window);
    g.setColour(colour::inkSoft); g.setFont(font(14.0f, true));
    g.drawText("Monitor", 14, monitor_->getY() - 32, 120, 24, juce::Justification::centredLeft);
}

void DevicePanel::resized() {
    auto a = getLocalBounds().reduced(14, 10);
    auto bottom = a.removeFromBottom(30);
    rescan_.setBounds(bottom.removeFromRight(120));
    message_.setBounds(bottom);
    a.removeFromBottom(6);
    monitor_->setBounds(a.removeFromBottom(juce::jlimit(110, 230, a.getHeight() / 3)));
    auto bar = a.removeFromBottom(34).withTrimmedBottom(6);
    clear_.setBounds(bar.removeFromRight(70)); bar.removeFromRight(10);
    timing_.setBounds(bar.removeFromRight(190));
    viewport_.setBounds(a);
    int y = 0;
    for (const auto& r : rows_) y += r->height();
    const int w = a.getWidth() - (y > a.getHeight() ? viewport_.getScrollBarThickness() + 4 : 0);
    list_.setSize(w, y);
    y = 0;
    for (auto& r : rows_) { r->setBounds(0, y, w, r->height()); y += r->height(); }
}

} // namespace va::ui
