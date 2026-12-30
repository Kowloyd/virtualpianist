#include "gui/shared/ScoreView.h"
#include "gui/shared/Theme.h"

namespace va::ui {
namespace {
const juce::Colour paper{0xfff7f6f3}, black{0xff14161a}, chosen{0xffb4691a};
}

/// The page itself.
class ScoreView::Sheet final : public juce::Component {
public:
    explicit Sheet(ScoreView& o) : owner_(o) {}
    void paint(juce::Graphics& g) override {
        const auto& page = owner_.page_;
        const float s = owner_.scale_;
        g.fillAll(paper);
        const auto clip = g.getClipBounds().toFloat();
        const float top = clip.getY() / s - 6.0f, bottom = clip.getBottom() / s + 6.0f;
        const auto visible = [&](float a, float b) { return juce::jmax(a, b) >= top && juce::jmin(a, b) <= bottom; };
        const auto colourOf = [&](const notation::Ref& r) {
            if (r.kind == notation::Ref::Kind::Note) return owner_.selection_.contains(r.id) ? chosen : black;
            return r.kind != notation::Ref::Kind::None && r == owner_.mark_ ? chosen : black;
        };
        if (page.systems.empty()) {
            g.setColour(juce::Colour(0xff6a6f75)); g.setFont(font(17.0f));
            g.drawText("Open a MIDI file or a project to see its notes.", getLocalBounds(), juce::Justification::centred);
            return;
        }
        // The play position, behind the notes.
        const int index = page.systemAt(static_cast<Tick>(owner_.playhead_));
        const auto& sys = page.systems[static_cast<std::size_t>(index)];
        const float px = page.xOf(index, owner_.playhead_) * s;
        g.setColour(colour::felt.withAlpha(0.16f));
        g.fillRect(px - 0.3f * s, (sys.top - 1.5f) * s, 1.9f * s, (sys.bottom - sys.top + 3.0f) * s);
        g.setColour(colour::felt);
        g.fillRect(px - 0.3f * s, (sys.top - 1.5f) * s, 1.5f, (sys.bottom - sys.top + 3.0f) * s);

        for (const auto& l : page.lines) if (visible(l.y1, l.y2)) { g.setColour(colourOf(l.ref)); g.drawLine(l.x1 * s, l.y1 * s, l.x2 * s, l.y2 * s, juce::jmax(0.9f, l.width * s)); }
        g.setColour(black);
        for (const auto& b : page.beams) if (visible(b.y1, b.y2)) {
            juce::Path p;
            const float h = 0.5f * b.thickness;
            p.addQuadrilateral(b.x1 * s, (b.y1 - h) * s, b.x2 * s, (b.y2 - h) * s, b.x2 * s, (b.y2 + h) * s, b.x1 * s, (b.y1 + h) * s);
            g.fillPath(p);
        }
        for (const auto& c : page.curves) if (visible(juce::jmin(c.y1, c.y2) + juce::jmin(0.0f, c.height), juce::jmax(c.y1, c.y2) + juce::jmax(0.0f, c.height))) {
            // Two arcs that meet at the ends, so the curve is thickest in the middle.
            const float dx = (c.x2 - c.x1) * 0.25f, thick = c.height < 0 ? 0.22f : -0.22f;
            juce::Path p;
            p.startNewSubPath(c.x1 * s, c.y1 * s);
            p.cubicTo((c.x1 + dx) * s, (c.y1 + c.height * 1.33f) * s, (c.x2 - dx) * s, (c.y2 + c.height * 1.33f) * s, c.x2 * s, c.y2 * s);
            p.cubicTo((c.x2 - dx) * s, (c.y2 + c.height * 1.33f + thick) * s, (c.x1 + dx) * s, (c.y1 + c.height * 1.33f + thick) * s, c.x1 * s, c.y1 * s);
            p.closeSubPath();
            g.setColour(colourOf(c.ref));
            g.fillPath(p);
            g.strokePath(p, juce::PathStrokeType(0.06f * s));
        }
        for (const auto& y : page.symbols) if (visible(y.y - 4.0f * y.size, y.y + 1.0f)) {
            g.setColour(colourOf(y.ref));
            g.fillPath(owner_.glyph(y.code), juce::AffineTransform::scale(s * y.size).translated(y.x * s, y.y * s));
        }
        for (const auto& t : page.texts) if (visible(t.y - t.size, t.y)) {
            g.setColour(colourOf(t.ref));
            g.setFont(juce::Font(juce::FontOptions(t.size * s, (t.bold ? juce::Font::bold : 0) | (t.italic ? juce::Font::italic : 0))));
            g.drawSingleLineText(juce::String::fromUTF8(t.text.c_str()), juce::roundToInt(t.x * s), juce::roundToInt(t.y * s));
        }
        if (marquee_) { g.setColour(chosen.withAlpha(0.12f)); g.fillRect(*marquee_); g.setColour(chosen); g.drawRect(*marquee_, 1.0f); }
    }
    void mouseDown(const juce::MouseEvent& e) override {
        owner_.grabKeyboardFocus();
        const float s = owner_.scale_, x = e.position.x / s, y = e.position.y / s;
        const auto ref = owner_.page_.hit(x, y);
        const bool add = e.mods.isShiftDown() || e.mods.isCommandDown();
        if (ref.kind == notation::Ref::Kind::Note) {
            auto next = add ? owner_.selection_ : std::set<NoteId>{};
            if (add && next.contains(ref.id)) next.erase(ref.id); else next.insert(ref.id);
            owner_.mark_ = {};
            owner_.setSelection(std::move(next));
            return;
        }
        if (ref.kind != notation::Ref::Kind::None) {
            owner_.setSelection({});
            owner_.mark_ = ref;
            owner_.say("Sign selected. Delete removes it.");
            repaint();
            return;
        }
        before_ = add ? owner_.selection_ : std::set<NoteId>{};
        dragging_ = true;
    }
    void mouseDrag(const juce::MouseEvent& e) override {
        if (!dragging_ || !e.mouseWasDraggedSinceMouseDown()) return;
        marquee_ = juce::Rectangle<float>(e.mouseDownPosition, e.position);
        auto next = before_;
        const auto area = *marquee_ / owner_.scale_;
        for (const auto& b : owner_.page_.boxes) if (b.ref.kind == notation::Ref::Kind::Note && area.contains(b.x + b.w * 0.5f, b.y + b.h * 0.5f)) next.insert(b.ref.id);
        owner_.mark_ = {};
        owner_.setSelection(std::move(next));
        repaint();
    }
    void mouseUp(const juce::MouseEvent& e) override {
        if (dragging_ && !marquee_) { // A plain click on an empty place.
            const float s = owner_.scale_, y = e.position.y / s;
            int best = 0;
            float nearest = 1e9f;
            for (std::size_t i = 0; i < owner_.page_.systems.size(); ++i) {
                const auto& sys = owner_.page_.systems[i];
                const float d = y < sys.top ? sys.top - y : y > sys.bottom ? y - sys.bottom : 0.0f;
                if (d < nearest) { nearest = d; best = static_cast<int>(i); }
            }
            owner_.mark_ = {};
            owner_.setSelection({});
            if (owner_.onSeek && !owner_.page_.systems.empty()) owner_.onSeek(owner_.page_.tickAt(best, e.position.x / s));
        }
        dragging_ = false;
        marquee_.reset();
        repaint();
    }
private:
    ScoreView& owner_;
    std::set<NoteId> before_;
    bool dragging_ = false;
    std::optional<juce::Rectangle<float>> marquee_;
};

/// A button showing a music symbol, or a hairpin or slur it draws itself.
class ScoreView::Tool final : public juce::Button {
public:
    enum class Shape { Symbols, Crescendo, Diminuendo, Slur, Words };
    Tool(ScoreView& o, const juce::String& name, Shape shape, std::vector<char32_t> codes, std::function<void()> action, int width = 40)
        : juce::Button(name), preferredWidth(width), owner_(o), shape_(shape), codes_(std::move(codes)) {
        setTooltip(name);
        setTitle(name);
        setMouseClickGrabsKeyboardFocus(false);
        setWantsKeyboardFocus(false);
        onClick = std::move(action);
    }
    void paintButton(juce::Graphics& g, bool over, bool down) override {
        getLookAndFeel().drawButtonBackground(g, *this, {}, over, down);
        g.setColour(getToggleState() ? juce::Colours::black : colour::ink);
        const auto area = getLocalBounds().toFloat();
        const float cx = area.getCentreX(), cy = area.getCentreY();
        if (shape_ == Shape::Words) { g.setFont(font(14.5f)); g.drawText(getName(), area, juce::Justification::centred); return; }
        if (shape_ == Shape::Crescendo || shape_ == Shape::Diminuendo) {
            const float d = shape_ == Shape::Crescendo ? 1.0f : -1.0f;
            g.drawLine(cx - 12.0f * d, cy, cx + 12.0f * d, cy - 5.0f, 1.5f);
            g.drawLine(cx - 12.0f * d, cy, cx + 12.0f * d, cy + 5.0f, 1.5f);
            return;
        }
        if (shape_ == Shape::Slur) { juce::Path p; p.startNewSubPath(cx - 12.0f, cy + 4.0f); p.quadraticTo(cx, cy - 9.0f, cx + 12.0f, cy + 4.0f); g.strokePath(p, juce::PathStrokeType(2.0f)); return; }
        juce::Path all;
        float x = 0.0f;
        for (const auto c : codes_) { auto p = owner_.glyph(c); const auto b = p.getBounds(); p.applyTransform(juce::AffineTransform::translation(x - b.getX(), 0.0f)); x += b.getWidth() * 0.92f; all.addPath(p); }
        const auto b = all.getBounds();
        const float s = juce::jmin(8.0f, 18.0f / juce::jmax(0.1f, b.getHeight()), 30.0f / juce::jmax(0.1f, b.getWidth()));
        g.fillPath(all, juce::AffineTransform::translation(-b.getCentreX(), -b.getCentreY()).scaled(s).translated(cx, cy));
    }
    int preferredWidth;
    std::optional<Articulation> articulation; ///< Lit when the selection has it.
private:
    ScoreView& owner_;
    Shape shape_;
    std::vector<char32_t> codes_;
};

ScoreView::ScoreView(Session& s, juce::Typeface::Ptr music) : session_(s), musicFont_(std::move(music)), sheet_(std::make_unique<Sheet>(*this)) {
    setWantsKeyboardFocus(true);
    setTitle("Score");
    using Shape = Tool::Shape;
    const auto group = [this] { groupStarts_.push_back(static_cast<int>(tools_.size())); };
    const auto add = [this](const char* name, Shape shape, std::vector<char32_t> codes, std::function<void()> action, int width = 40) -> Tool& {
        tools_.push_back(std::make_unique<Tool>(*this, name, shape, std::move(codes), std::move(action), width));
        addAndMakeVisible(*tools_.back());
        return *tools_.back();
    };
    constexpr char32_t p = 0xE520, m = 0xE521, f = 0xE522, sf = 0xE524;
    group();
    const std::tuple<const char*, std::vector<char32_t>, DynamicLevel> levels[] = {
        {"Pianississimo", {p, p, p}, DynamicLevel::Ppp}, {"Pianissimo", {p, p}, DynamicLevel::Pp}, {"Piano", {p}, DynamicLevel::P}, {"Mezzo piano", {m, p}, DynamicLevel::Mp},
        {"Mezzo forte", {m, f}, DynamicLevel::Mf}, {"Forte", {f}, DynamicLevel::F}, {"Fortissimo", {f, f}, DynamicLevel::Ff}, {"Fortississimo", {f, f, f}, DynamicLevel::Fff}, {"Sforzando", {sf, f}, DynamicLevel::Sf}};
    for (const auto& [name, codes, level] : levels) add(name, Shape::Symbols, codes, [this, l = level] { applyDynamic(l); });
    group();
    add("Crescendo", Shape::Crescendo, {}, [this] { applyHairpin(true); });
    add("Diminuendo", Shape::Diminuendo, {}, [this] { applyHairpin(false); });
    group();
    const std::tuple<const char*, char32_t, Articulation> signs[] = {{"Staccato", 0xE4A2, Articulation::Staccato}, {"Staccatissimo", 0xE4A6, Articulation::Staccatissimo}, {"Tenuto", 0xE4A4, Articulation::Tenuto},
                                                                     {"Accent", 0xE4A0, Articulation::Accent}, {"Marcato", 0xE4AC, Articulation::Marcato}, {"Fermata", 0xE4C0, Articulation::Fermata}};
    for (const auto& [name, code, a] : signs) add(name, Shape::Symbols, {code}, [this, x = a] { applyArticulation(x); }).articulation = a;
    add("Slur (legato)", Shape::Slur, {}, [this] { applySlur(); });
    group();
    add("Set tempo", Shape::Words, {}, [this] { applyTempo(bpm_.getText().getDoubleValue()); }, 82);
    add("rit.", Shape::Words, {}, [this] { applyTempoChange(0.72); }, 44).setTooltip("Ritardando over the selected notes, then back to tempo");
    add("accel.", Shape::Words, {}, [this] { applyTempoChange(1.3); }, 54).setTooltip("Accelerando over the selected notes, then back to tempo");
    group();
    add("Delete", Shape::Words, {}, [this] { deleteSelection(); }, 60);
    add("-", Shape::Words, {}, [this] { zoom(1.0f / 1.15f); }, 34).setTooltip("Smaller notes");
    add("+", Shape::Words, {}, [this] { zoom(1.15f); }, 34).setTooltip("Larger notes");

    bpm_.setText("100", juce::dontSendNotification);
    bpm_.setEditable(true);
    bpm_.setFont(font(17.0f, true));
    bpm_.setJustificationType(juce::Justification::centred);
    bpm_.setColour(juce::Label::backgroundColourId, colour::raised);
    bpm_.setColour(juce::Label::outlineColourId, colour::line);
    bpm_.setTitle("Tempo to set");
    bpm_.setTooltip("Tempo for the Set tempo button");
    bpm_.onTextChange = [this] { bpm_.setText(juce::String(juce::jlimit(10.0, 400.0, bpm_.getText().getDoubleValue())), juce::dontSendNotification); };
    onlyPart_.setTooltip("Dynamics apply only to the part of the selected note. Otherwise they apply to all parts.");
    onlyPart_.setMouseClickGrabsKeyboardFocus(false);
    message_.setFont(font(13.5f));
    message_.setColour(juce::Label::textColourId, colour::inkSoft);
    for (juce::Component* c : {static_cast<juce::Component*>(&bpm_), static_cast<juce::Component*>(&onlyPart_), static_cast<juce::Component*>(&message_)}) addAndMakeVisible(c);
    viewport_.setViewedComponent(sheet_.get(), false);
    viewport_.setScrollBarsShown(true, false);
    viewport_.setScrollBarThickness(12);
    addAndMakeVisible(viewport_);
    say("Click a note, then choose a sign. Drag to select several notes.");
    setSize(1080, 760);
}
ScoreView::~ScoreView() { viewport_.setViewedComponent(nullptr, false); }

const juce::Path& ScoreView::glyph(char32_t code) {
    auto it = glyphs_.find(code);
    if (it == glyphs_.end()) {
        constexpr float kEm = 400.0f; // Four staff spaces.
        juce::GlyphArrangement a;
        a.addLineOfText(juce::Font(juce::FontOptions(musicFont_).withPointHeight(kEm)), juce::String::charToString(static_cast<juce::juce_wchar>(code)), 0.0f, 0.0f);
        juce::Path p;
        a.createPath(p);
        p.applyTransform(juce::AffineTransform::scale(4.0f / kEm));
        it = glyphs_.emplace(code, std::move(p)).first;
    }
    return it->second;
}

void ScoreView::engrave() {
    const float width = static_cast<float>(viewport_.getWidth() - viewport_.getScrollBarThickness()) / scale_;
    if (width < 5.0f) return;
    engraved_ = session_.store().project().score;
    engravedWidth_ = width;
    page_ = notation::engrave(*engraved_, {width, hidden_});
    sheet_->setSize(viewport_.getWidth() - viewport_.getScrollBarThickness(), juce::jmax(viewport_.getHeight(), juce::roundToInt(page_.height * scale_)));
    sheet_->repaint();
}

void ScoreView::projectChanged(bool replaced) {
    const auto& score = session_.store().project().score;
    if (score == engraved_) return; // A slider moved; the notes are the same.
    if (replaced) { selection_.clear(); viewport_.setViewPosition(0, 0); }
    else std::erase_if(selection_, [&](NoteId id) { return score->findNote(id) == nullptr; });
    mark_ = {};
    engrave();
    refreshTools();
}

void ScoreView::setHiddenTracks(std::set<TrackId> h) { hidden_ = std::move(h); engrave(); }

void ScoreView::setPlayhead(double tick, bool playing) {
    if (juce::approximatelyEqual(tick, playhead_) || page_.systems.empty()) { playhead_ = tick; return; }
    const auto strip = [&](double t) {
        const int i = page_.systemAt(static_cast<Tick>(t));
        const auto& s = page_.systems[static_cast<std::size_t>(i)];
        return juce::Rectangle<float>(page_.xOf(i, t) * scale_ - 6.0f, (s.top - 2.0f) * scale_, 3.0f * scale_ + 8.0f, (s.bottom - s.top + 4.0f) * scale_).getSmallestIntegerContainer();
    };
    sheet_->repaint(strip(playhead_));
    playhead_ = tick;
    sheet_->repaint(strip(playhead_));
    if (!playing || juce::Component::isMouseButtonDownAnywhere()) return;
    const auto& s = page_.systems[static_cast<std::size_t>(page_.systemAt(static_cast<Tick>(tick)))];
    const auto view = viewport_.getViewArea().toFloat();
    if (s.bottom * scale_ + 20.0f > view.getBottom() || (s.top - 5.0f) * scale_ < view.getY()) viewport_.setViewPosition(0, juce::jmax(0, juce::roundToInt((s.top - 7.0f) * scale_)));
}

void ScoreView::setSelection(std::set<NoteId> s) {
    if (s == selection_) return;
    selection_ = std::move(s);
    if (!selection_.empty()) say(juce::String(selection_.size()) + (selection_.size() == 1 ? " note selected" : " notes selected"));
    refreshTools();
    sheet_->repaint();
    if (onSelectionChanged) onSelectionChanged();
}

void ScoreView::refreshTools() {
    std::uint8_t common = selection_.empty() ? 0 : 0xFF;
    for (const auto& t : session_.store().project().score->tracks) for (const auto& n : t.notes) if (selection_.contains(n.id)) common &= n.articulations;
    for (auto& t : tools_) if (t->articulation) t->setToggleState((common & static_cast<std::uint8_t>(*t->articulation)) != 0, juce::dontSendNotification);
}

std::optional<std::pair<Tick, Tick>> ScoreView::range(bool allowCaret) const {
    Tick from = std::numeric_limits<Tick>::max(), to = 0;
    for (const auto& t : session_.store().project().score->tracks)
        for (const auto& n : t.notes) if (selection_.contains(n.id)) { from = std::min(from, n.start); to = std::max(to, n.end()); }
    if (to > 0) return std::pair{from, to};
    if (!allowCaret) return std::nullopt;
    const auto at = static_cast<Tick>(playhead_ + 0.5);
    return std::pair{at, at};
}

TrackId ScoreView::scope() const {
    if (!onlyPart_.getToggleState()) return 0;
    for (const auto& t : session_.store().project().score->tracks) for (const auto& n : t.notes) if (selection_.contains(n.id)) return t.id;
    return 0;
}

void ScoreView::edit(const char* label, const std::function<void(Score&)>& change) {
    session_.store().edit(label, [&](Project& p) { p.editScore(change); });
}

void ScoreView::applyDynamic(DynamicLevel level) {
    const auto r = range(true); // Without a selection, at the play position.
    edit("Add dynamic", [&](Score& s) { setDynamic(s, r->first, scope(), level); });
    say(juce::String(dynamicName(level)) + " from bar " + juce::String(session_.store().project().score->meter.positionAt(r->first).bar));
}

void ScoreView::applyHairpin(bool crescendo) {
    auto r = range(false);
    if (!r) { say("Select the notes the hairpin should cover."); return; }
    edit(crescendo ? "Add crescendo" : "Add diminuendo", [&](Score& s) { addHairpin(s, r->first, r->second, scope(), crescendo); });
}

void ScoreView::applyArticulation(Articulation a) {
    if (selection_.empty()) { say("Select one or more notes first."); return; }
    edit("Change articulation", [&](Score& s) { toggleArticulation(s, selection_, a); });
}

void ScoreView::applySlur() {
    const Note *first = nullptr, *last = nullptr;
    const auto score = session_.store().project().score;
    for (const auto& t : score->tracks) {
        for (const auto& n : t.notes) if (selection_.contains(n.id)) { if (first == nullptr) first = &n; if (n.start > first->start) last = &n; }
        if (first != nullptr) break; // One part only.
    }
    if (last == nullptr) { say("Select at least two notes, one after the other."); return; }
    edit("Add slur", [&](Score& s) { addSlur(s, first->id, last->id); });
}

void ScoreView::applyTempo(double bpm) {
    if (bpm < 10.0) return;
    const auto r = range(true);
    edit("Set tempo", [&](Score& s) { setTempo(s, r->first, bpm); });
    say("Tempo " + juce::String(bpm) + " from bar " + juce::String(session_.store().project().score->meter.positionAt(r->first).bar));
}

void ScoreView::applyTempoChange(double factor) {
    const auto r = range(false);
    if (!r || r->second - r->first < kPpq) { say("Select the notes over which the tempo should change."); return; }
    edit(factor < 1.0 ? "Add ritardando" : "Add accelerando", [&](Score& s) { addTempoChange(s, r->first, r->second, factor); });
}

void ScoreView::deleteSelection() {
    using Kind = notation::Ref::Kind;
    if (mark_.kind != Kind::None) {
        const auto m = mark_;
        mark_ = {};
        edit("Delete sign", [&](Score& s) {
            const auto remove = [&](auto& list) { if (m.id < list.size()) list.erase(list.begin() + static_cast<std::ptrdiff_t>(m.id)); };
            if (m.kind == Kind::Dynamic) remove(s.dynamics);
            if (m.kind == Kind::Hairpin) remove(s.hairpins);
            if (m.kind == Kind::Slur) remove(s.slurs);
            if (m.kind == Kind::Tempo) removeTempo(s, m.tick);
        });
        if (m.kind == Kind::Tempo && m.tick == 0) say("The first tempo cannot be removed. Set another one instead.");
        return;
    }
    if (selection_.empty()) { say("Select a note or a sign first."); return; }
    const auto doomed = selection_;
    edit("Delete notes", [&](Score& s) { for (auto& t : s.tracks) std::erase_if(t.notes, [&](const Note& n) { return doomed.contains(n.id); }); });
}

void ScoreView::zoom(float factor) { scale_ = juce::jlimit(5.0f, 18.0f, scale_ * factor); engrave(); }

juce::Point<float> ScoreView::positionOf(const notation::Ref& ref) const {
    for (const auto& b : page_.boxes) if (b.ref == ref) return sheet_->localPointToGlobal(juce::Point<float>((b.x + b.w * 0.5f) * scale_, (b.y + b.h * 0.5f) * scale_));
    return {-1.0f, -1.0f};
}

void ScoreView::paint(juce::Graphics& g) { g.fillAll(colour::window); }

void ScoreView::resized() {
    // The tools flow into as many rows as the width needs, keeping groups together.
    constexpr int kHeight = 34, kGap = 4, kBetween = 14, kMargin = 12;
    int x = kMargin, y = 10;
    for (std::size_t g = 0; g < groupStarts_.size(); ++g) {
        const auto from = static_cast<std::size_t>(groupStarts_[g]), to = g + 1 < groupStarts_.size() ? static_cast<std::size_t>(groupStarts_[g + 1]) : tools_.size();
        const int extra = g == 3 ? 56 + kGap : g == 1 ? 142 : 0; // The tempo field, and the part switch.
        int width = extra;
        for (std::size_t i = from; i < to; ++i) width += tools_[i]->preferredWidth + kGap;
        if (x + width > getWidth() - kMargin && x > kMargin) { x = kMargin; y += kHeight + 6; }
        if (g == 3) { bpm_.setBounds(x, y, 56, kHeight); x += 56 + kGap; }
        for (std::size_t i = from; i < to; ++i) { tools_[i]->setBounds(x, y, tools_[i]->preferredWidth, kHeight); x += tools_[i]->preferredWidth + kGap; }
        if (g == 1) { onlyPart_.setBounds(x + 4, y, 138, kHeight); x += 142; }
        x += kBetween;
    }
    y += kHeight + 2;
    message_.setBounds(kMargin - 4, y, getWidth() - 2 * kMargin, 22);
    y += 24;
    viewport_.setBounds(0, y, getWidth(), juce::jmax(10, getHeight() - y));
    if (std::abs(static_cast<float>(viewport_.getWidth() - viewport_.getScrollBarThickness()) / scale_ - engravedWidth_) > 0.01f) engrave();
}

bool ScoreView::keyPressed(const juce::KeyPress& k) {
    using juce::KeyPress;
    if (k == KeyPress::deleteKey || k == KeyPress::backspaceKey) { deleteSelection(); return true; }
    if (k == KeyPress::escapeKey && (!selection_.empty() || mark_.kind != notation::Ref::Kind::None)) { mark_ = {}; setSelection({}); sheet_->repaint(); return true; }
    if (k == KeyPress('a', juce::ModifierKeys::commandModifier, 0)) {
        std::set<NoteId> all;
        for (const auto& b : page_.boxes) if (b.ref.kind == notation::Ref::Kind::Note) all.insert(b.ref.id);
        setSelection(std::move(all));
        return true;
    }
    return false;
}

} // namespace va::ui
