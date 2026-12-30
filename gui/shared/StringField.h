#pragma once
/// \file StringField.h  The header artwork: 88 strings under a cast plate. A string lights up while its key sounds.
#include <array>
#include <juce_gui_basics/juce_gui_basics.h>

namespace va::ui {

/// What a key is doing, for the views that show keys.
struct KeyState {
    float level = 0.0f; ///< 0 when silent, otherwise from the velocity.
    juce::Colour colour;
    bool operator==(const KeyState& o) const { return juce::exactlyEqual(level, o.level) && colour == o.colour; }
};
using KeyStates = std::array<KeyState, 128>;

class StringField final : public juce::Component {
public:
    StringField() { setInterceptsMouseClicks(false, false); setBufferedToImage(false); }
    /// Call regularly: strings fade after their key is released.
    void update(const KeyStates& keys);
    void paint(juce::Graphics&) override;
    void resized() override { background_ = {}; }
private:
    [[nodiscard]] juce::Line<float> stringLine(int index) const;
    void drawBackground();
    juce::Image background_;
    std::array<float, 88> glow_{};
    std::array<juce::Colour, 88> colour_{};
};

} // namespace va::ui
