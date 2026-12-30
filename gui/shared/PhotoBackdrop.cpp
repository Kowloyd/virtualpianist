#include "gui/shared/PhotoBackdrop.h"
#include "gui/shared/Theme.h"

namespace va::ui {

juce::Rectangle<float> PhotoBackdrop::photoArea() const {
    // Fills the window, keeping the strings and the crossing of the plate in the upper part.
    const float size = juce::jmax(static_cast<float>(getWidth()), static_cast<float>(getHeight()) * 1.02f);
    return {0.5f * (static_cast<float>(getWidth()) - size), -juce::jmin(0.055f * size, size - static_cast<float>(getHeight())), size, size};
}

juce::Line<float> PhotoBackdrop::stringLine(int i) const {
    const float t = 1.0f - static_cast<float>(i) / 87.0f; // 0 is the highest key.
    const float along = juce::jmin(1.0f, t * 1.12f), past = juce::jmax(0.0f, t * 1.12f - 1.0f) / 0.12f;
    const auto a = photoArea();
    const auto at = [&](float x, float y) { return juce::Point<float>(a.getX() + x * a.getWidth(), a.getY() + y * a.getHeight()); };
    return {at(0.0f, 0.155f + 0.75f * std::pow(t, 1.25f)), at(0.196f + 0.259f * along - 0.055f * past, 0.110f + 0.225f * along + 0.085f * past)};
}

void PhotoBackdrop::update(const KeyStates& keys) {
    bool changed = false;
    for (int i = 0; i < 88; ++i) {
        const auto k = static_cast<std::size_t>(i);
        const auto& key = keys[k + 21];
        const float next = key.level > 0.0f ? key.level : (glow_[k] < 0.03f ? 0.0f : glow_[k] * 0.86f);
        if (key.level > 0.0f) colour_[k] = key.colour;
        changed = changed || !juce::exactlyEqual(next, glow_[k]);
        glow_[k] = next;
    }
    if (changed) repaint(0, 0, getWidth() / 2 + 20, getHeight());
}

void PhotoBackdrop::paint(juce::Graphics& g) {
    if (background_.isNull()) {
        constexpr float kScale = 1.5f; // Sharp enough on dense displays without a very large picture in memory.
        background_ = juce::Image(juce::Image::RGB, juce::jmax(1, juce::roundToInt(static_cast<float>(getWidth()) * kScale)), juce::jmax(1, juce::roundToInt(static_cast<float>(getHeight()) * kScale)), true);
        juce::Graphics b(background_);
        b.addTransform(juce::AffineTransform::scale(kScale));
        b.setImageResamplingQuality(juce::Graphics::highResamplingQuality);
        b.fillAll(colour::window);
        b.drawImage(photo_, photoArea(), juce::RectanglePlacement::stretchToFit);
        const float w = static_cast<float>(getWidth()), h = static_cast<float>(getHeight());
        // Quieter towards the bottom, where the controls are, and under the bar at the top.
        juce::ColourGradient shade(colour::window.withAlpha(0.55f), 0.0f, 0.0f, colour::window.withAlpha(0.90f), 0.0f, h, false);
        shade.addColour(0.10, colour::window.withAlpha(0.22f));
        shade.addColour(0.30, colour::window.withAlpha(0.25f));
        shade.addColour(0.50, colour::window.withAlpha(0.70f));
        b.setGradientFill(shade);
        b.fillAll();
        juce::ignoreUnused(w);
    }
    g.drawImage(background_, getLocalBounds().toFloat());
    for (int i = 0; i < 88; ++i) {
        const float glow = glow_[static_cast<std::size_t>(i)];
        if (glow <= 0.0f) continue;
        const auto line = stringLine(i);
        const auto c = colour_[static_cast<std::size_t>(i)];
        g.setColour(c.withAlpha(0.20f * glow)); g.drawLine(line, 9.0f);
        g.setColour(c.brighter(0.6f).withAlpha(0.30f + 0.70f * glow)); g.drawLine(line, 2.0f);
    }
}

} // namespace va::ui
