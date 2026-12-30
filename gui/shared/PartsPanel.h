#pragma once
/// \file PartsPanel.h  One row per track: name, mute, solo, visibility, output device and channel.
#include "core/app/Session.h"
#include <juce_gui_basics/juce_gui_basics.h>
#include <set>

namespace va::ui {

class PartsPanel final : public juce::Component {
public:
    static constexpr int kRow = 38;
    explicit PartsPanel(Session& session);
    ~PartsPanel() override;
    /// Rebuilds the rows from the project and the device list.
    void refresh();
    std::function<void(std::set<TrackId>)> onHiddenChanged;
    std::function<void(const juce::String&)> onError;
    void paint(juce::Graphics& g) override;
    void resized() override;
    [[nodiscard]] int idealHeight() const { return juce::jmin(5, static_cast<int>(rows_.size())) * kRow; }
private:
    struct Row;
    Session& session_;
    std::set<TrackId> hidden_;
    juce::Component list_;
    juce::Viewport viewport_;
    std::vector<std::unique_ptr<Row>> rows_;
};

} // namespace va::ui
