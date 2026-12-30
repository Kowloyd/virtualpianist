#pragma once
/// \file AutomationPanel.h  The automation lane with its parameter chooser.
#include "gui/shared/AutomationEditor.h"
#include "gui/shared/Theme.h"

namespace va::ui {

class AutomationPanel final : public juce::Component {
public:
    AutomationPanel(Session& session, Timeline& timeline) : lane(session, timeline), session_(session) {
        setTitle("Automation");
        const auto& all = session.parameters().all();
        for (std::size_t i = 0; i < all.size(); ++i) parameter.addItem(all[i].name, static_cast<int>(i) + 1);
        parameter.setSelectedId(1, juce::dontSendNotification);
        parameter.setTitle("Automation parameter");
        parameter.onChange = [this] { lane.setParameter(session_.parameters().all()[static_cast<std::size_t>(parameter.getSelectedId() - 1)].id); refresh(); };
        clear.setTooltip("Remove all points from this lane");
        clear.onClick = [this] { lane.clearLane(); };
        lane.setTooltip("Click to add a point, drag to move it, double-click to remove it, right-click to choose the curve");
        addAndMakeVisible(parameter);
        addAndMakeVisible(clear);
        addAndMakeVisible(lane);
        setSize(1000, 280);
        refresh();
    }
    void refresh() {
        const auto* l = session_.store().project().automation.laneFor(lane.parameterId());
        clear.setEnabled(l != nullptr && !l->points.empty());
        lane.repaint();
    }
    void paint(juce::Graphics& g) override { g.fillAll(colour::window); }
    void resized() override {
        auto a = getLocalBounds().reduced(10);
        auto bar = a.removeFromTop(32);
        parameter.setBounds(bar.removeFromLeft(210)); bar.removeFromLeft(8);
        clear.setBounds(bar.removeFromLeft(70));
        a.removeFromTop(8);
        lane.setBounds(a);
    }
    AutomationEditor lane;
    juce::ComboBox parameter;
    juce::TextButton clear{"Clear"};
private:
    Session& session_;
};

} // namespace va::ui
