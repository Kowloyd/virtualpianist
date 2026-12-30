#include "gui/shared/AutomationEditor.h"
#include "gui/shared/Theme.h"

namespace va::ui {

AutomationEditor::AutomationEditor(Session& s, Timeline& t) : session_(s), timeline_(t), parameterId_(params::kTempoScale) {
    setTitle("Automation");
    timeline_.addChangeListener(this);
}
AutomationEditor::~AutomationEditor() { timeline_.removeChangeListener(this); }

float AutomationEditor::yOf(double v) const {
    const auto& p = parameter();
    return 10.0f + static_cast<float>((p.maximum - v) / (p.maximum - p.minimum)) * static_cast<float>(getHeight() - 20);
}
double AutomationEditor::valueOf(float y) const {
    const auto& p = parameter();
    const double v = p.maximum - static_cast<double>(y - 10.0f) / juce::jmax(1, getHeight() - 20) * (p.maximum - p.minimum);
    return juce::jlimit(p.minimum, p.maximum, std::round(v * 100.0) / 100.0);
}
Tick AutomationEditor::snap(float x) const {
    constexpr Tick kStep = kPpq / 4;
    return juce::jmax<Tick>(0, (static_cast<Tick>(timeline_.tickOf(x)) + kStep / 2) / kStep * kStep);
}
std::optional<Tick> AutomationEditor::pointAt(juce::Point<float> at) const {
    const auto* lane = session_.store().project().automation.laneFor(parameterId_);
    if (lane == nullptr) return {};
    std::optional<Tick> best;
    float nearest = 14.0f; // Large enough for a fingertip.
    for (const auto& p : lane->points)
        if (const float d = at.getDistanceFrom({timeline_.xOf(static_cast<double>(p.tick)), yOf(p.value)}); d < nearest) { nearest = d; best = p.tick; }
    return best;
}

void AutomationEditor::changeLane(const char* label, const std::function<void(AutomationLane&)>& change, const std::string& mergeKey) {
    session_.store().edit(label, [&](Project& p) {
        change(p.automation.getOrAddLane(parameterId_));
        std::erase_if(p.automation.lanes, [](const AutomationLane& l) { return l.points.empty(); });
    }, mergeKey);
}

void AutomationEditor::clearLane() { changeLane("Clear automation", [](AutomationLane& l) { l.points.clear(); }); }

void AutomationEditor::paint(juce::Graphics& g) {
    const auto& project = session_.store().project();
    const auto& p = parameter();
    const auto grid = getLocalBounds().withTrimmedLeft(Timeline::kLeftMargin);
    g.fillAll(colour::field);
    timeline_.drawGrid(g, project.score->meter, grid, false);
    g.setFont(font(11.5f));
    for (const double v : {p.maximum, p.defaultValue, p.minimum}) {
        g.setColour(colour::line);
        g.drawHorizontalLine(juce::roundToInt(yOf(v)), static_cast<float>(Timeline::kLeftMargin), static_cast<float>(getWidth()));
        g.setColour(colour::inkSoft);
        g.drawText(juce::String(v, 2) + p.unit, 0, juce::roundToInt(yOf(v)) - 8, Timeline::kLeftMargin - 6, 16, juce::Justification::centredRight);
    }
    g.setColour(colour::line);
    g.drawVerticalLine(Timeline::kLeftMargin - 1, 0.0f, static_cast<float>(getHeight()));
    const auto* lane = project.automation.laneFor(parameterId_);
    const bool drawn = lane != nullptr && !lane->points.empty();
    {
        const juce::Graphics::ScopedSaveState state(g);
        g.reduceClipRegion(grid);
        juce::Path path;
        bool started = false;
        for (int x = Timeline::kLeftMargin; x <= getWidth(); x += 2) {
            const juce::Point<float> at(static_cast<float>(x), yOf(project.automation.effectiveValue(p, timeline_.tickOf(static_cast<float>(x)))));
            if (started) path.lineTo(at); else path.startNewSubPath(at);
            started = true;
        }
        g.setColour(drawn ? colour::accent : colour::accent.withAlpha(0.35f));
        g.strokePath(path, juce::PathStrokeType(2.0f));
        if (drawn)
            for (const auto& q : lane->points) {
                const auto dot = juce::Rectangle<float>(10.0f, 10.0f).withCentre({timeline_.xOf(static_cast<double>(q.tick)), yOf(q.value)});
                g.setColour(colour::field); g.fillEllipse(dot);
                g.setColour(colour::accent); g.drawEllipse(dot, 2.0f);
                if (dragged_ == q.tick) {
                    g.setColour(colour::ink); g.setFont(font(13.0f, true));
                    g.drawText(juce::String(q.value, 2) + p.unit, dot.translated(34.0f, 0.0f).expanded(20.0f, 4.0f), juce::Justification::centredLeft);
                }
            }
        else {
            g.setColour(colour::inkSoft); g.setFont(font(13.5f));
            g.drawText("Click to add a point", grid.withTrimmedBottom(6), juce::Justification::centredBottom);
        }
    }
    if (const float x = timeline_.xOf(playhead_); x >= static_cast<float>(Timeline::kLeftMargin) - 1.0f) {
        g.setColour(colour::playhead); g.fillRect(x - 0.75f, 0.0f, 1.5f, static_cast<float>(getHeight()));
    }
}

void AutomationEditor::setPlayhead(double tick) {
    const auto strip = [this](double t) { return juce::Rectangle<int>(juce::roundToInt(timeline_.xOf(t)) - 3, 0, 7, getHeight()); };
    repaint(strip(playhead_)); playhead_ = tick; repaint(strip(playhead_));
}

void AutomationEditor::mouseDown(const juce::MouseEvent& e) {
    if (e.x < Timeline::kLeftMargin) return;
    const auto hit = pointAt(e.position);
    if (e.mods.isPopupMenu()) { if (hit) showMenu(*hit); return; }
    if (hit) { dragged_ = hit; repaint(); return; }
    if (e.getNumberOfClicks() > 1) return;
    const AutomationPoint point{snap(e.position.x), valueOf(e.position.y)};
    dragged_ = point.tick;
    changeLane("Add automation point", [&](AutomationLane& l) { l.setPoint(point); }, "automation-drag");
}

void AutomationEditor::mouseDrag(const juce::MouseEvent& e) {
    if (!dragged_ || !e.mouseWasDraggedSinceMouseDown()) return;
    const Tick from = *dragged_, wanted = snap(juce::jmax(e.position.x, static_cast<float>(Timeline::kLeftMargin)));
    const double value = valueOf(e.position.y);
    changeLane("Move automation point", [&](AutomationLane& l) {
        const auto it = std::find_if(l.points.begin(), l.points.end(), [&](const auto& p) { return p.tick == from; });
        if (it == l.points.end()) return;
        // A point cannot pass its neighbours, so dragging never erases another point.
        const Tick low = it == l.points.begin() ? 0 : (it - 1)->tick + 1, high = it + 1 == l.points.end() ? wanted : (it + 1)->tick - 1;
        it->tick = juce::jlimit(low, juce::jmax(low, high), wanted);
        it->value = value;
        dragged_ = it->tick;
    }, "automation-drag");
}

void AutomationEditor::mouseUp(const juce::MouseEvent&) { session_.store().endMerge(); dragged_.reset(); repaint(); }

void AutomationEditor::mouseDoubleClick(const juce::MouseEvent& e) {
    if (const auto hit = pointAt(e.position)) { dragged_.reset(); changeLane("Remove automation point", [&](AutomationLane& l) { l.removePoint(*hit); }); }
}

void AutomationEditor::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) {
    if (e.mods.isCommandDown()) timeline_.zoom(std::exp2(w.deltaY * 2.0), e.position.x);
    else timeline_.scrollBy(-(w.deltaX != 0.0f ? w.deltaX : w.deltaY) * 400.0);
}

void AutomationEditor::showMenu(Tick tick) {
    const auto* lane = session_.store().project().automation.laneFor(parameterId_);
    if (lane == nullptr) return;
    CurveShape current = CurveShape::Linear;
    for (const auto& p : lane->points) if (p.tick == tick) current = p.shape;
    const auto setShape = [safe = juce::Component::SafePointer(this), tick](CurveShape shape) {
        return [safe, tick, shape] {
            if (safe != nullptr) safe->changeLane("Change curve", [&](AutomationLane& l) {
                for (auto& p : l.points) if (p.tick == tick) { p.shape = shape; p.x1 = 0.42; p.y1 = 0.0; p.x2 = 0.58; p.y2 = 1.0; }
            });
        };
    };
    juce::PopupMenu menu;
    menu.addSectionHeader("Curve to the next point");
    menu.addItem("Hold", true, current == CurveShape::Step, setShape(CurveShape::Step));
    menu.addItem("Straight", true, current == CurveShape::Linear, setShape(CurveShape::Linear));
    menu.addItem("Smooth", true, current == CurveShape::Bezier, setShape(CurveShape::Bezier));
    menu.addSeparator();
    menu.addItem("Remove point", [safe = juce::Component::SafePointer(this), tick] {
        if (safe != nullptr) safe->changeLane("Remove automation point", [&](AutomationLane& l) { l.removePoint(tick); });
    });
    menu.showMenuAsync(juce::PopupMenu::Options().withMousePosition());
}

} // namespace va::ui
