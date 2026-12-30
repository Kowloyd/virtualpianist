#include "gui/shared/PianoPanel.h"
#include "gui/shared/Theme.h"

namespace va::ui {

PianoPanel::PianoPanel(std::shared_ptr<PianoControls> controls, const juce::String& credit, std::function<void()> onChange)
    : controls_(std::move(controls)), onChange_(std::move(onChange)), credit_(credit) {
    struct Item { const char* name; const char* tip; std::atomic<float>* value; double standard; };
    const Item items[] = {{"Room", "How much of the room you hear", &controls_->room, 0.25},
                          {"Resonance", "Free strings sounding along, mostly with the pedal down", &controls_->resonance, 0.5},
                          {"Brightness", "Darker or brighter; 50% is as recorded", &controls_->brightness, 0.5},
                          {"Mechanics", "Noise of keys and pedals", &controls_->mechanics, 0.5}};
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        auto& [label, slider] = rows_[i];
        label.setText(items[i].name, juce::dontSendNotification);
        label.setFont(font(14.0f));
        label.setColour(juce::Label::textColourId, colour::inkSoft);
        slider.setSliderStyle(juce::Slider::LinearHorizontal);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 56, 24);
        slider.setRange(0.0, 1.0, 0.01);
        slider.textFromValueFunction = [](double v) { return juce::String(juce::roundToInt(v * 100.0)) + "%"; };
        slider.valueFromTextFunction = [](const juce::String& t) { return t.getDoubleValue() / 100.0; };
        slider.setValue(static_cast<double>(items[i].value->load()), juce::dontSendNotification);
        slider.setDoubleClickReturnValue(true, items[i].standard);
        slider.setTooltip(items[i].tip);
        slider.setTitle(items[i].name);
        slider.onValueChange = [this, &s = slider, value = items[i].value] { value->store(static_cast<float>(s.getValue())); if (onChange_) onChange_(); };
        addAndMakeVisible(label);
        addAndMakeVisible(slider);
    }
    setSize(380, 262);
}

void PianoPanel::paint(juce::Graphics& g) {
    g.setColour(colour::ink);
    g.setFont(font(16.0f, true));
    g.drawText("Concert grand", 14, 10, getWidth() - 28, 24, juce::Justification::centredLeft);
    g.setColour(colour::inkSoft);
    g.setFont(font(12.5f));
    g.drawFittedText(credit_, 14, getHeight() - 52, getWidth() - 28, 42, juce::Justification::topLeft, 3);
}

void PianoPanel::resized() {
    auto a = getLocalBounds().reduced(14, 0).withTrimmedTop(42);
    for (auto& [label, slider] : rows_) { auto r = a.removeFromTop(40); label.setBounds(r.removeFromLeft(90)); slider.setBounds(r); }
}

} // namespace va::ui
