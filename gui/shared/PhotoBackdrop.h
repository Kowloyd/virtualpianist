#pragma once
/// \file PhotoBackdrop.h  The photograph behind the main window. Its strings light up while their keys sound.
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

class PhotoBackdrop final : public juce::Component {
public:
    explicit PhotoBackdrop(juce::Image photo) : photo_(std::move(photo)) { setInterceptsMouseClicks(false, false); setOpaque(true); }
    /// Call regularly: strings fade after their key is released.
    void update(const KeyStates& keys);
    void paint(juce::Graphics&) override;
    void resized() override { background_ = {}; }
private:
    /// Follows the strings in the photograph, measured on it; treble at the top.
    [[nodiscard]] juce::Line<float> stringLine(int index) const;
    [[nodiscard]] juce::Rectangle<float> photoArea() const;
    juce::Image photo_, background_;
    std::array<float, 88> glow_{};
    std::array<juce::Colour, 88> colour_{};
};

} // namespace va::ui
