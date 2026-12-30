#include "gui/shared/Theme.h"

namespace va::ui {

Theme::Theme() {
    using namespace juce;
    setColour(ResizableWindow::backgroundColourId, colour::window);
    setColour(TextButton::buttonColourId, colour::raised);
    setColour(TextButton::textColourOffId, colour::ink);
    setColour(TextButton::textColourOnId, Colours::black);
    setColour(ComboBox::backgroundColourId, colour::raised);
    setColour(ComboBox::textColourId, colour::ink);
    setColour(ComboBox::outlineColourId, colour::line);
    setColour(ComboBox::arrowColourId, colour::inkSoft);
    setColour(Label::textColourId, colour::ink);
    setColour(Slider::textBoxTextColourId, colour::ink);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(PopupMenu::backgroundColourId, colour::raised);
    setColour(PopupMenu::textColourId, colour::ink);
    setColour(PopupMenu::highlightedBackgroundColourId, colour::accent);
    setColour(PopupMenu::highlightedTextColourId, Colours::black);
    setColour(AlertWindow::backgroundColourId, colour::panel);
    setColour(AlertWindow::textColourId, colour::ink);
    setColour(AlertWindow::outlineColourId, colour::line);
    setColour(TextEditor::backgroundColourId, colour::field);
    setColour(TextEditor::textColourId, colour::ink);
    setColour(TextEditor::outlineColourId, colour::line);
    setColour(ListBox::backgroundColourId, colour::field);
    setColour(ListBox::textColourId, colour::ink);
    setColour(ToggleButton::textColourId, colour::ink);
    setColour(ToggleButton::tickColourId, colour::accent);
    setColour(ToggleButton::tickDisabledColourId, colour::inkSoft);
    setColour(PopupMenu::headerTextColourId, colour::inkSoft);
    setColour(TextEditor::highlightColourId, colour::brass.withAlpha(0.45f));
    setColour(TextEditor::focusedOutlineColourId, colour::silver);
    setColour(CaretComponent::caretColourId, colour::brass);
    setColour(Label::textWhenEditingColourId, colour::ink);
    setColour(DocumentWindow::textColourId, colour::ink);
    setColour(ScrollBar::thumbColourId, colour::inkSoft.withAlpha(0.5f));
    setColour(TooltipWindow::backgroundColourId, colour::raised);
    setColour(TooltipWindow::textColourId, Colours::white);
}

void Theme::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) {
    const auto area = b.getLocalBounds().toFloat().reduced(0.5f);
    const bool on = b.getToggleState();
    const float alpha = b.isEnabled() ? 1.0f : 0.72f; // The words fade more than the surface.
    const auto custom = b.findColour(juce::TextButton::buttonColourId);
    auto fill = on ? b.findColour(juce::TextButton::buttonOnColourId) : custom;
    if (on && fill == findColour(juce::TextButton::buttonOnColourId) && !b.isColourSpecified(juce::TextButton::buttonOnColourId)) fill = colour::silver;
    if (down) fill = fill.darker(0.25f); else if (over) fill = fill.brighter(0.10f);
    // Lacquer: a slightly lighter upper half and a thin lit edge.
    g.setGradientFill(juce::ColourGradient::vertical(fill.brighter(on ? 0.10f : 0.07f).withMultipliedAlpha(alpha), area.getY(), fill.darker(0.18f).withMultipliedAlpha(alpha), area.getBottom()));
    g.fillRoundedRectangle(area, 5.0f);
    g.setColour((b.hasKeyboardFocus(true) ? colour::brass : colour::line).withMultipliedAlpha(alpha));
    g.drawRoundedRectangle(area, 5.0f, b.hasKeyboardFocus(true) ? 1.8f : 1.0f);
}

void Theme::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool, bool) {
    const bool big = b.getHeight() >= 50;
    g.setFont(font(big ? 18.0f : 14.5f, big));
    const auto text = b.findColour(b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId);
    g.setColour(text.withMultipliedAlpha(b.isEnabled() ? 1.0f : 0.45f));
    g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(6, 2), juce::Justification::centred, big ? 2 : 1, 0.9f);
}

void Theme::drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) {
    const auto area = juce::Rectangle<int>(w, h).toFloat().reduced(0.5f);
    const float alpha = box.isEnabled() ? 1.0f : 0.45f;
    g.setColour(colour::raised.withMultipliedAlpha(alpha));
    g.fillRoundedRectangle(area, 5.0f);
    g.setColour(box.hasKeyboardFocus(true) ? colour::brass : colour::line);
    g.drawRoundedRectangle(area, 5.0f, 1.0f);
    juce::Path arrow;
    const float x = static_cast<float>(w) - 16.0f, y = static_cast<float>(h) * 0.5f;
    arrow.startNewSubPath(x - 4.0f, y - 2.0f); arrow.lineTo(x, y + 2.5f); arrow.lineTo(x + 4.0f, y - 2.0f);
    g.setColour(colour::inkSoft.withMultipliedAlpha(alpha));
    g.strokePath(arrow, juce::PathStrokeType(1.6f));
}

void Theme::drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool over, bool) {
    const float h = 18.0f, w = 34.0f, y = (static_cast<float>(b.getHeight()) - h) * 0.5f;
    const juce::Rectangle<float> track(1.0f, y, w, h);
    const bool on = b.getToggleState();
    const float alpha = b.isEnabled() ? 1.0f : 0.4f;
    g.setColour((on ? colour::silver : (over ? colour::line : colour::raised)).withMultipliedAlpha(alpha));
    g.fillRoundedRectangle(track, h * 0.5f);
    g.setColour(colour::line);
    g.drawRoundedRectangle(track, h * 0.5f, 1.0f);
    g.setColour((on ? juce::Colours::black : colour::inkSoft).withMultipliedAlpha(alpha));
    g.fillEllipse(juce::Rectangle<float>(h - 6.0f, h - 6.0f).withCentre({on ? track.getRight() - h * 0.5f : track.getX() + h * 0.5f, track.getCentreY()}));
    g.setColour(colour::ink.withMultipliedAlpha(alpha));
    g.setFont(font(14.5f));
    g.drawFittedText(b.getButtonText(), b.getLocalBounds().withTrimmedLeft(42), juce::Justification::centredLeft, 1);
}

void Theme::drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider& s) {
    // A string with a damper resting on it.
    const float cy = static_cast<float>(y) + static_cast<float>(h) * 0.5f, left = static_cast<float>(x), right = static_cast<float>(x + w);
    const float alpha = s.isEnabled() ? 1.0f : 0.35f;
    g.setColour(colour::line);
    g.fillRoundedRectangle(left, cy - 1.5f, right - left, 3.0f, 1.5f);
    g.setColour(colour::silver.withAlpha(alpha));
    g.fillRoundedRectangle(left, cy - 1.5f, pos - left, 3.0f, 1.5f);
    const juce::Rectangle<float> knob(pos - 7.0f, cy - 11.0f, 14.0f, 22.0f);
    g.setGradientFill(juce::ColourGradient::vertical(juce::Colours::white.withAlpha(alpha), knob.getY(), juce::Colour(0xff8d959c).withAlpha(alpha), knob.getBottom()));
    g.fillRoundedRectangle(knob, 3.5f);
    g.setColour(juce::Colours::black.withAlpha(0.55f * alpha));
    g.fillRect(knob.withSizeKeepingCentre(1.6f, 12.0f));
}

void Theme::drawCallOutBoxBackground(juce::CallOutBox&, juce::Graphics& g, const juce::Path& path, juce::Image&) {
    g.setColour(colour::panel);
    g.fillPath(path);
    g.setColour(colour::line.brighter(0.2f));
    g.strokePath(path, juce::PathStrokeType(1.0f));
}

} // namespace va::ui
