#include "gui/shared/StringField.h"
#include "gui/shared/Theme.h"

namespace va::ui {

juce::Line<float> StringField::stringLine(int i) const {
    // Bass strings are far apart in the foreground; the treble gathers towards the upper right.
    const float t = static_cast<float>(i) / 87.0f, w = static_cast<float>(getWidth()), h = static_cast<float>(getHeight());
    const float ease = 1.0f - (1.0f - t) * (1.0f - t);
    return {w * (-0.25f + 0.95f * ease), h * 1.04f, w * (0.42f + 0.60f * ease), -h * 0.04f};
}

void StringField::drawBackground() {
    const float scale = 2.0f;
    background_ = juce::Image(juce::Image::RGB, juce::jmax(1, juce::roundToInt(static_cast<float>(getWidth()) * scale)), juce::jmax(1, juce::roundToInt(static_cast<float>(getHeight()) * scale)), true);
    juce::Graphics g(background_);
    g.addTransform(juce::AffineTransform::scale(scale));
    const float w = static_cast<float>(getWidth()), h = static_cast<float>(getHeight());
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff050506), 0.0f, h, juce::Colour(0xff24272b), w, 0.0f, false));
    g.fillAll();
    for (int i = 0; i < 88; ++i) {
        const auto line = stringLine(i);
        const float t = static_cast<float>(i) / 87.0f, thick = 2.0f - 1.35f * t;
        g.setColour(juce::Colours::black.withAlpha(0.7f));
        g.drawLine(line.getStartX() + thick, line.getStartY(), line.getEndX() + thick, line.getEndY(), thick);
        g.setGradientFill(juce::ColourGradient(juce::Colour(0xff3a3e43), line.getStart(), juce::Colour(0xff8f979e), line.getEnd(), false));
        g.drawLine(line, thick);
    }
    // The strut of the iron plate crossing the strings, with its bright machined edge.
    juce::Path strut;
    strut.startNewSubPath(w * 0.70f, -2.0f);
    strut.lineTo(w * 0.755f, -2.0f);
    strut.cubicTo(w * 0.80f, h * 0.35f, w * 0.88f, h * 0.60f, w * 1.01f, h * 0.80f);
    strut.lineTo(w * 1.01f, h * 1.05f);
    strut.cubicTo(w * 0.86f, h * 0.86f, w * 0.76f, h * 0.55f, w * 0.70f, -2.0f);
    strut.closeSubPath();
    g.setColour(juce::Colours::black.withAlpha(0.55f));
    g.fillPath(strut, juce::AffineTransform::translation(-6.0f, 7.0f));
    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff4b5056), w * 0.72f, 0.0f, juce::Colour(0xff131416), w * 0.95f, h, false));
    g.fillPath(strut);
    juce::Path edge;
    edge.startNewSubPath(w * 0.755f, -2.0f);
    edge.cubicTo(w * 0.80f, h * 0.35f, w * 0.88f, h * 0.60f, w * 1.01f, h * 0.80f);
    g.setColour(juce::Colour(0xffdfe4e8).withAlpha(0.8f));
    g.strokePath(edge, juce::PathStrokeType(1.6f));
    // Shade the left side, where the controls sit, so that they stay easy to read.
    g.setGradientFill(juce::ColourGradient(colour::window.withAlpha(0.93f), w * 0.40f, 0.0f, colour::window.withAlpha(0.0f), w * 0.85f, 0.0f, false));
    g.fillAll();
}

void StringField::update(const KeyStates& keys) {
    bool changed = false;
    for (int i = 0; i < 88; ++i) {
        const auto k = static_cast<std::size_t>(i);
        const auto& key = keys[k + 21];
        const float next = key.level > 0.0f ? key.level : (glow_[k] < 0.03f ? 0.0f : glow_[k] * 0.86f);
        if (key.level > 0.0f) colour_[k] = key.colour;
        changed = changed || !juce::exactlyEqual(next, glow_[k]);
        glow_[k] = next;
    }
    if (changed) repaint();
}

void StringField::paint(juce::Graphics& g) {
    if (background_.isNull()) drawBackground();
    g.drawImage(background_, getLocalBounds().toFloat());
    for (int i = 0; i < 88; ++i) {
        const float glow = glow_[static_cast<std::size_t>(i)];
        if (glow <= 0.0f) continue;
        const auto line = stringLine(i);
        const auto c = colour_[static_cast<std::size_t>(i)];
        g.setColour(c.withAlpha(0.22f * glow)); g.drawLine(line, 7.0f);
        g.setColour(c.brighter(0.5f).withAlpha(0.35f + 0.65f * glow)); g.drawLine(line, 1.8f);
    }
}

} // namespace va::ui
