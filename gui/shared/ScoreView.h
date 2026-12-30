#pragma once
/// \file ScoreView.h  The score as printed music, with tools for dynamics, articulation and tempo.
#include "core/app/Session.h"
#include "core/notation/Engraver.h"
#include "core/score/Markings.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <map>
#include <set>

namespace va::ui {

/// Click a note to select it, Shift adds, dragging selects several. Click a sign to select it. Clicking an
/// empty place sets the play position. The tools act on the selection.
class ScoreView final : public juce::Component {
public:
    ScoreView(Session& session, juce::Typeface::Ptr musicFont);
    ~ScoreView() override;

    void projectChanged(bool replaced);
    void setHiddenTracks(std::set<TrackId> hidden);
    void setPlayhead(double tick, bool playing);
    void setSelection(std::set<NoteId> notes);
    [[nodiscard]] const std::set<NoteId>& selection() const noexcept { return selection_; }
    void deleteSelection();

    /// \name The tools. Each explains itself in the message line when it cannot act.
    /// @{
    void applyDynamic(DynamicLevel level);
    void applyHairpin(bool crescendo);
    void applyArticulation(Articulation a);
    void applySlur();
    void applyTempo(double bpm);
    void applyTempoChange(double factor);
    /// @}
    void zoom(float factor);
    [[nodiscard]] const notation::Page& page() const noexcept { return page_; }
    /// Centre of a shape in this component's sheet, for tests.
    [[nodiscard]] juce::Point<float> positionOf(const notation::Ref& ref) const;

    std::function<void()> onSelectionChanged;
    std::function<void(Tick)> onSeek;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
private:
    class Sheet;
    class Tool;
    void engrave();
    void say(const juce::String& text) { message_.setText(text, juce::dontSendNotification); }
    [[nodiscard]] TrackId scope() const;
    /// Start and end of the selected notes, or the caret when `allowCaret` and nothing is selected.
    [[nodiscard]] std::optional<std::pair<Tick, Tick>> range(bool allowCaret) const;
    void edit(const char* label, const std::function<void(Score&)>& change);
    const juce::Path& glyph(char32_t code);
    void refreshTools();

    Session& session_;
    juce::Typeface::Ptr musicFont_;
    std::map<char32_t, juce::Path> glyphs_; ///< In staff spaces, origin on the baseline.
    notation::Page page_;
    std::shared_ptr<const Score> engraved_;
    std::set<TrackId> hidden_;
    std::set<NoteId> selection_;
    notation::Ref mark_;
    float scale_ = 8.0f, engravedWidth_ = 0.0f;
    double playhead_ = 0.0;
    std::unique_ptr<Sheet> sheet_;
    juce::Viewport viewport_;
    std::vector<std::unique_ptr<Tool>> tools_;
    std::vector<int> groupStarts_;
    juce::Label message_, bpm_;
    juce::ToggleButton onlyPart_{"Only this part"};
};

} // namespace va::ui
