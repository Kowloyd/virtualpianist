#pragma once
/// \file DevicePanel.h  The MIDI Device Manager: every input and output, its settings, and a live monitor.
#include "core/app/Session.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace va::ui {

class DevicePanel final : public juce::Component, private juce::Timer, private juce::AsyncUpdater {
public:
    explicit DevicePanel(Session& session);
    ~DevicePanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    struct Row;
    class Monitor;
    void timerCallback() override;
    void handleAsyncUpdate() override { rebuild(); }
    void rebuild();
    void say(const juce::String& text) { message_.setText(text, juce::dontSendNotification); }
    Session& session_;
    std::vector<std::unique_ptr<Row>> rows_;
    juce::Component list_;
    juce::Viewport viewport_;
    std::unique_ptr<Monitor> monitor_;
    juce::TextButton rescan_{"Search again"}, clear_{"Clear"};
    juce::ToggleButton timing_{"Show clock messages"};
    juce::Label message_;
    EventBus::Subscription subscription_;
};

} // namespace va::ui
