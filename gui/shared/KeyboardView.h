#pragma once
/// \file KeyboardView.h  A playable piano keyboard that also shows what is sounding.
#include "core/app/Session.h"
#include "gui/shared/PhotoBackdrop.h"
#include <map>

namespace va::ui {

/// Live keys are brass; keys played by the accompaniment have their track's colour. Brighter is louder.
/// Lower clicks on a key play louder. With the computer keyboard, A to K are white keys and the row
/// above has the black ones.
class KeyboardView final : public juce::Component {
public:
    explicit KeyboardView(Session& session);
    ~KeyboardView() override;
    void update(const KeyStates& keys, bool pedal);
    void setRange(int keys);
    void shiftOctave(int octaves);
    /// Matches sounding notes to the computer keys now held. Returns true if the event belongs to this view.
    bool computerKeysChanged();
    static bool isComputerKey(const juce::KeyPress& k);
    void releaseComputerKeys();

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override { point(e, true); }
    void mouseDrag(const juce::MouseEvent& e) override { point(e, true); }
    void mouseUp(const juce::MouseEvent& e) override { point(e, false); }
private:
    static constexpr int kHeader = 30;
    static bool isBlack(int pitch) { const int p = pitch % 12; return p == 1 || p == 3 || p == 6 || p == 8 || p == 10; }
    [[nodiscard]] juce::Rectangle<float> boundsOf(int pitch) const;
    [[nodiscard]] int keyAt(juce::Point<float> p) const;
    void point(const juce::MouseEvent& e, bool down);
    void play(int pitch, int velocity);
    Session& session_;
    KeyStates keys_{};
    bool pedal_ = false;
    int low_ = 36, count_ = 61, computerBase_ = 60;
    std::map<int, int> touches_;       ///< Finger or mouse to pitch.
    std::map<int, int> computerKeys_;  ///< Character to pitch.
    juce::ComboBox range_;
    juce::TextButton down_{"<"}, up_{">"};
};

} // namespace va::ui
