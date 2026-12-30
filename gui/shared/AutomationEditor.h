#pragma once
/// \file AutomationEditor.h  Draws and edits the automation lane of any registered parameter.
#include "core/app/Session.h"
#include "gui/shared/Timeline.h"

namespace va::ui {

/// Click to add a point, drag to move it, double-click to remove it, right-click for curve shapes.
class AutomationEditor final : public juce::Component, public juce::SettableTooltipClient, private juce::ChangeListener {
public:
    AutomationEditor(Session& session, Timeline& timeline);
    ~AutomationEditor() override;
    void setParameter(const std::string& id) { parameterId_ = id; repaint(); }
    [[nodiscard]] const std::string& parameterId() const noexcept { return parameterId_; }
    void clearLane();
    void setPlayhead(double tick);

    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override { repaint(); }
    [[nodiscard]] const ParameterDescriptor& parameter() const { return *session_.parameters().find(parameterId_); }
    [[nodiscard]] float yOf(double value) const;
    [[nodiscard]] double valueOf(float y) const;
    [[nodiscard]] Tick snap(float x) const;
    [[nodiscard]] std::optional<Tick> pointAt(juce::Point<float> p) const;
    void changeLane(const char* label, const std::function<void(AutomationLane&)>& change, const std::string& mergeKey = {});
    void showMenu(Tick point);
    Session& session_;
    Timeline& timeline_;
    std::string parameterId_;
    std::optional<Tick> dragged_;
    double playhead_ = 0.0;
};

} // namespace va::ui
