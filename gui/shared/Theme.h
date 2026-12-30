#pragma once
/// \file Theme.h  Colours and text styles used by every view.
#include <juce_gui_basics/juce_gui_basics.h>

namespace va::ui {

/// Black lacquer, graphite and the silver of strings. Colour is kept for meaning: brass for what the
/// player touches (live keys, selection), felt red for the play position and for stopping everything.
namespace colour {
inline const juce::Colour window{0xff08090a}, panel{0xff141619}, field{0xff0e1012}, raised{0xff212429};
inline const juce::Colour ink{0xfff2f4f5}, inkSoft{0xffa3aab1}, line{0xff33373d}, lineSoft{0xff1c1f23};
inline const juce::Colour blackKeyRow{0xff0a0b0c}, silver{0xffd9dee2}, brass{0xffe3b04b}, felt{0xffe0503f};
inline const juce::Colour accent = silver, playhead = felt, selection = brass;
/// Track colours: muted metals, told apart by hue and lightness. Repeated when a score has more tracks.
inline juce::Colour track(int index) {
    static const juce::Colour colours[] = {juce::Colour(0xffc9d2da), juce::Colour(0xff6f9fc4), juce::Colour(0xffc48f6a),
                                           juce::Colour(0xff7fb09a), juce::Colour(0xffa58bc4), juce::Colour(0xffb9b06e)};
    return colours[index % 6];
}
} // namespace colour

inline juce::Font font(float height, bool bold = false) {
    return juce::Font(juce::FontOptions(height, bold ? juce::Font::bold : juce::Font::plain));
}

class Theme final : public juce::LookAndFeel_V4 {
public:
    Theme();
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return font(14.5f); }
    juce::Font getLabelFont(juce::Label& l) override { return l.getFont(); }
    juce::Font getComboBoxFont(juce::ComboBox&) override { return font(14.5f); }
    juce::Font getPopupMenuFont() override { return font(15.0f); }
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawCallOutBoxBackground(juce::CallOutBox&, juce::Graphics&, const juce::Path&, juce::Image&) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool, bool) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool, int, int, int, int, juce::ComboBox&) override;
    void drawToggleButton(juce::Graphics&, juce::ToggleButton&, bool over, bool) override;
    void drawLinearSlider(juce::Graphics&, int x, int y, int w, int h, float pos, float, float, juce::Slider::SliderStyle, juce::Slider&) override;
};

} // namespace va::ui
