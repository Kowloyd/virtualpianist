#pragma once
/// \file PianoPanel.h  Sound settings of the integrated piano, with the credit its licence requires.
#include "core/piano/SampledPiano.h"
#include <juce_gui_basics/juce_gui_basics.h>

namespace va::ui {

class PianoPanel final : public juce::Component {
public:
    /// `onChange` runs after every change, for saving.
    PianoPanel(std::shared_ptr<PianoControls> controls, const juce::String& credit, std::function<void()> onChange);
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    struct Row { juce::Label label; juce::Slider slider; };
    std::shared_ptr<PianoControls> controls_;
    std::function<void()> onChange_;
    juce::String credit_;
    std::array<Row, 4> rows_;
};

} // namespace va::ui
