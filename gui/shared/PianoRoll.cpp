#include "gui/shared/PianoRoll.h"
#include "core/score/Phrases.h"
#include "gui/shared/Theme.h"

namespace va::ui {

PianoRoll::PianoRoll(Session& s, Timeline& t) : session_(s), timeline_(t) {
    setWantsKeyboardFocus(true);
    setTitle("Piano roll");
    timeline_.addChangeListener(this);
}
PianoRoll::~PianoRoll() { timeline_.removeChangeListener(this); }

void PianoRoll::projectChanged(bool replaced) {
    const auto& score = *session_.store().project().score;
    std::set<NoteId> kept;
    if (!replaced && !selection_.empty())
        for (const auto& t : score.tracks)
            for (const auto& n : t.notes)
                if (selection_.contains(n.id)) kept.insert(n.id);
    setSelection(std::move(kept));
    if (replaced) centreOnNotes();
    repaint();
}

void PianoRoll::centreOnNotes() {
    int low = 127, high = 0;
    for (const auto& t : session_.store().project().score->tracks)
        if (isAudible(*session_.store().project().score, t))
            for (const auto& n : t.notes) { low = juce::jmin<int>(low, n.pitch); high = juce::jmax<int>(high, n.pitch); }
    if (low > high) { low = 48; high = 72; }
    topRow_ = 127.0f - 0.5f * static_cast<float>(low + high) - 0.5f * static_cast<float>(getHeight() - kRuler) / rowHeight_;
    clampRows();
}

void PianoRoll::clampRows() {
    const float rows = static_cast<float>(getHeight() - kRuler) / rowHeight_;
    topRow_ = juce::jlimit(0.0f, juce::jmax(0.0f, 128.0f - rows), topRow_);
}

void PianoRoll::resized() {
    // Keep the same pitch in the middle when panels open and close.
    topRow_ += 0.5f * static_cast<float>(lastHeight_ - getHeight()) / rowHeight_;
    lastHeight_ = getHeight();
    clampRows();
}

juce::Rectangle<float> PianoRoll::boundsOf(const Note& n) const {
    const float x = timeline_.xOf(static_cast<double>(n.start)), right = timeline_.xOf(static_cast<double>(n.end()));
    return {x, yOf(n.pitch), juce::jmax(3.0f, right - x - 1.0f), rowHeight_ - 1.0f};
}

void PianoRoll::paint(juce::Graphics& g) {
    const auto& score = *session_.store().project().score;
    const auto area = getLocalBounds();
    const auto grid = area.withTrimmedTop(kRuler).withTrimmedLeft(Timeline::kLeftMargin);
    g.fillAll(colour::field);
    static constexpr bool black[] = {false, true, false, true, false, false, true, false, true, false, true, false};
    {
        const juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(area.withTrimmedTop(kRuler));
        for (int p = 0; p < 128; ++p) {
            const float y = yOf(p);
            if (y + rowHeight_ < static_cast<float>(kRuler) || y > static_cast<float>(getHeight())) continue;
            if (black[p % 12]) {
                g.setColour(colour::blackKeyRow);
                g.fillRect(static_cast<float>(Timeline::kLeftMargin), y, static_cast<float>(getWidth()), rowHeight_);
                g.setColour(colour::raised);
                g.fillRect(0.0f, y + 1.0f, 34.0f, rowHeight_ - 2.0f);
            }
            if (p % 12 == 0) {
                g.setColour(colour::line);
                g.drawHorizontalLine(juce::roundToInt(y + rowHeight_), 0.0f, static_cast<float>(getWidth()));
                g.setColour(colour::inkSoft);
                g.setFont(font(11.5f));
                g.drawText("C" + juce::String(p / 12 - 1), 24, juce::roundToInt(y) - 2, 28, juce::roundToInt(rowHeight_) + 4, juce::Justification::centredRight);
            }
        }
    }
    timeline_.drawGrid(g, score.meter, grid, false);
    {
        const juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(grid);
        const double lastVisible = timeline_.tickOf(static_cast<float>(getWidth()));
        for (std::size_t ti = 0; ti < score.tracks.size(); ++ti) {
            const auto& track = score.tracks[ti];
            if (hidden_.contains(track.id)) continue;
            const auto base = isAudible(score, track) ? colour::track(static_cast<int>(ti)) : colour::line.brighter(0.2f);
            for (const auto& n : track.notes) {
                if (static_cast<double>(n.start) > lastVisible) break; // Notes are sorted by start.
                const auto r = boundsOf(n);
                if (r.getRight() < static_cast<float>(Timeline::kLeftMargin) || r.getBottom() < 0.0f || r.getY() > static_cast<float>(getHeight())) continue;
                const bool selected = selection_.contains(n.id);
                g.setColour(selected ? colour::selection : base.withAlpha(0.40f + 0.60f * static_cast<float>(n.velocity) / 127.0f));
                g.fillRoundedRectangle(r, 1.5f);
                if (selected) { g.setColour(colour::ink); g.drawRoundedRectangle(r, 1.5f, 1.0f); }
            }
        }
        if (marquee_) {
            g.setColour(colour::accent.withAlpha(0.12f)); g.fillRect(*marquee_);
            g.setColour(colour::accent); g.drawRect(*marquee_, 1.0f);
        }
    }
    const auto ruler = area.withHeight(kRuler);
    g.setColour(colour::panel); g.fillRect(ruler);
    timeline_.drawGrid(g, score.meter, ruler.withTrimmedLeft(Timeline::kLeftMargin), true);
    g.setColour(colour::line); g.drawHorizontalLine(kRuler - 1, 0.0f, static_cast<float>(getWidth()));
    g.drawVerticalLine(Timeline::kLeftMargin - 1, 0.0f, static_cast<float>(getHeight()));
    if (const float x = timeline_.xOf(playhead_); x >= static_cast<float>(Timeline::kLeftMargin) - 1.0f) {
        g.setColour(colour::playhead); g.fillRect(x - 0.75f, 0.0f, 1.5f, static_cast<float>(getHeight()));
    }
    if (score.noteCount() == 0) {
        g.setColour(colour::inkSoft); g.setFont(font(17.0f));
        g.drawText("Open a MIDI file or a project to begin. You can also drop one here.", grid, juce::Justification::centred);
    }
}

void PianoRoll::setPlayhead(double tick, bool follow) {
    if (juce::approximatelyEqual(tick, playhead_)) return;
    const auto strip = [this](double t) { return juce::Rectangle<int>(juce::roundToInt(timeline_.xOf(t)) - 3, 0, 7, getHeight()); };
    repaint(strip(playhead_));
    playhead_ = tick;
    repaint(strip(playhead_));
    if (const float x = timeline_.xOf(tick); follow && getWidth() > 200 && (x > static_cast<float>(getWidth() - 40) || x < static_cast<float>(Timeline::kLeftMargin)))
        timeline_.scrollTo(tick - 480.0);
}

std::optional<NoteId> PianoRoll::noteAt(juce::Point<float> p) const {
    std::optional<NoteId> found;
    for (const auto& t : session_.store().project().score->tracks)
        for (const auto& n : t.notes)
            if (!hidden_.contains(t.id) && boundsOf(n).contains(p)) found = n.id; // The topmost note is drawn last.
    return found;
}

void PianoRoll::setSelection(std::set<NoteId> s) {
    if (s == selection_) return;
    selection_ = std::move(s);
    if (onSelectionChanged) onSelectionChanged();
    repaint();
}

void PianoRoll::seekTo(float x) { if (onSeek) onSeek(static_cast<Tick>(juce::jmax(0.0, timeline_.tickOf(x)))); }

void PianoRoll::selectAll() {
    std::set<NoteId> all;
    for (const auto& t : session_.store().project().score->tracks) if (!hidden_.contains(t.id)) for (const auto& n : t.notes) all.insert(n.id);
    setSelection(std::move(all));
}

void PianoRoll::mouseDown(const juce::MouseEvent& e) {
    grabKeyboardFocus();
    if (e.x < Timeline::kLeftMargin) return;
    if (e.y < kRuler) { seekTo(e.position.x); return; }
    const bool add = e.mods.isShiftDown() || e.mods.isCommandDown();
    if (const auto hit = noteAt(e.position)) {
        auto s = add ? selection_ : std::set<NoteId>{};
        if (add && s.contains(*hit)) s.erase(*hit); else s.insert(*hit);
        setSelection(std::move(s));
        return;
    }
    selectionBeforeDrag_ = add ? selection_ : std::set<NoteId>{};
    marquee_ = juce::Rectangle<float>(e.position, e.position);
    setSelection(selectionBeforeDrag_);
}

void PianoRoll::mouseDrag(const juce::MouseEvent& e) {
    if (!marquee_) {
        if (e.getMouseDownY() < kRuler && e.getMouseDownX() >= Timeline::kLeftMargin) seekTo(e.position.x);
        return;
    }
    marquee_ = juce::Rectangle<float>(e.mouseDownPosition, e.position);
    auto s = selectionBeforeDrag_;
    for (const auto& t : session_.store().project().score->tracks)
        if (!hidden_.contains(t.id)) for (const auto& n : t.notes) if (boundsOf(n).intersects(*marquee_)) s.insert(n.id);
    setSelection(std::move(s));
    repaint();
}

void PianoRoll::mouseUp(const juce::MouseEvent&) { marquee_.reset(); repaint(); }

void PianoRoll::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    if (e.mods.isCommandDown()) { timeline_.zoom(std::exp2(w.deltaY * 2.0), e.position.x); return; }
    const float dx = e.mods.isShiftDown() ? w.deltaY : w.deltaX;
    if (dx != 0.0f) timeline_.scrollBy(-dx * 400.0);
    if (!e.mods.isShiftDown() && w.deltaY != 0.0f) { topRow_ -= w.deltaY * 14.0f; clampRows(); repaint(); }
}

void PianoRoll::mouseMagnify(const juce::MouseEvent& e, float scale) { timeline_.zoom(scale, e.position.x); }

void PianoRoll::editSelection(const juce::String& label, const std::function<void(Note&)>& change) {
    if (selection_.empty()) return;
    session_.store().edit(label.toStdString(), [&](Project& p) {
        p.editScore([&](Score& s) { for (auto& t : s.tracks) for (auto& n : t.notes) if (selection_.contains(n.id)) change(n); });
    });
}

void PianoRoll::deleteSelection() {
    if (selection_.empty()) return;
    const auto doomed = selection_;
    session_.store().edit("Delete notes", [&](Project& p) {
        p.editScore([&](Score& s) { for (auto& t : s.tracks) std::erase_if(t.notes, [&](const Note& n) { return doomed.contains(n.id); }); });
    });
}

void PianoRoll::transposeSelection(int semitones) {
    // Refuse rather than squash the chord against the end of the keyboard.
    for (const auto& t : session_.store().project().score->tracks)
        for (const auto& n : t.notes)
            if (selection_.contains(n.id) && (n.pitch + semitones < 0 || n.pitch + semitones > 127)) return;
    editSelection("Transpose notes", [=](Note& n) { n.pitch = static_cast<std::uint8_t>(n.pitch + semitones); });
}

void PianoRoll::changeSelectionVelocity(int amount) {
    editSelection("Change velocity", [=](Note& n) { n.velocity = static_cast<std::uint8_t>(juce::jlimit(1, 127, n.velocity + amount)); });
}

bool PianoRoll::keyPressed(const juce::KeyPress& k) {
    using juce::KeyPress;
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { deleteSelection(); return true; }
    if (k == KeyPress('a', juce::ModifierKeys::commandModifier, 0)) { selectAll(); return true; }
    if (k == KeyPress::escapeKey && !selection_.empty()) { setSelection({}); return true; }
    const int direction = k.isKeyCode(KeyPress::upKey) ? 1 : k.isKeyCode(KeyPress::downKey) ? -1 : 0;
    if (direction == 0 || selection_.empty()) return false;
    if (k.getModifiers().isAltDown()) changeSelectionVelocity(5 * direction);
    else transposeSelection(direction * (k.getModifiers().isShiftDown() ? 12 : 1));
    return true;
}

} // namespace va::ui
