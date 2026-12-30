#pragma once
/// \file PianoRoll.h  Shows and edits the notes of the score.
#include "core/app/Session.h"
#include "gui/shared/Timeline.h"
#include <set>

namespace va::ui {

/// Click the ruler to move the play position. Click or drag to select notes; Shift adds.
/// Delete removes the selection, Up/Down transpose it, Alt+Up/Down change its velocity.
class PianoRoll final : public juce::Component, private juce::ChangeListener {
public:
    PianoRoll(Session& session, Timeline& timeline);
    ~PianoRoll() override;

    void projectChanged(bool replaced);
    void setPlayhead(double tick, bool follow);
    [[nodiscard]] const std::set<NoteId>& selection() const noexcept { return selection_; }
    /// Hides tracks from view; they still sound and cannot be selected.
    void setHiddenTracks(std::set<TrackId> hidden) { hidden_ = std::move(hidden); setSelection({}); repaint(); }
    void selectAll();
    void deleteSelection();
    void transposeSelection(int semitones);
    void changeSelectionVelocity(int amount);
    std::function<void()> onSelectionChanged;
    /// The user chose a position on the ruler.
    std::function<void(Tick)> onSeek;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    void mouseMagnify(const juce::MouseEvent&, float scale) override;
    bool keyPressed(const juce::KeyPress&) override;
private:
    static constexpr int kRuler = 24;
    void changeListenerCallback(juce::ChangeBroadcaster*) override { repaint(); }
    [[nodiscard]] float yOf(int pitch) const { return static_cast<float>(kRuler) + (static_cast<float>(127 - pitch) - topRow_) * rowHeight_; }
    [[nodiscard]] juce::Rectangle<float> boundsOf(const Note& n) const;
    [[nodiscard]] std::optional<NoteId> noteAt(juce::Point<float> p) const;
    void seekTo(float x);
    void clampRows();
    void centreOnNotes();
    void setSelection(std::set<NoteId> s);
    void editSelection(const juce::String& label, const std::function<void(Note&)>& change);
    Session& session_;
    Timeline& timeline_;
    std::set<TrackId> hidden_;
    std::set<NoteId> selection_, selectionBeforeDrag_;
    std::optional<juce::Rectangle<float>> marquee_;
    double playhead_ = 0.0;
    float topRow_ = 30.0f, rowHeight_ = 11.0f;
    int lastHeight_ = 0;
};

} // namespace va::ui
