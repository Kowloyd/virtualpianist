#include "gui/shared/PartsPanel.h"
#include "gui/shared/Theme.h"

namespace va::ui {

struct PartsPanel::Row final : juce::Component {
    juce::Colour colour;
    juce::Label name, detail;
    juce::TextButton mute{"Mute"}, solo{"Solo"}, show{"Show"};
    juce::ComboBox output, channel;
    void paint(juce::Graphics& g) override {
        g.setColour(colour::lineSoft); g.drawHorizontalLine(getHeight() - 1, 0.0f, static_cast<float>(getWidth()));
        g.setColour(colour); g.fillRoundedRectangle(4.0f, 9.0f, 5.0f, static_cast<float>(getHeight()) - 18.0f, 2.5f);
    }
    void resized() override {
        auto a = getLocalBounds().withTrimmedLeft(14).reduced(2, 4);
        channel.setBounds(a.removeFromRight(110)); a.removeFromRight(6);
        output.setBounds(a.removeFromRight(juce::jlimit(110, 230, a.getWidth() / 3))); a.removeFromRight(10);
        show.setBounds(a.removeFromRight(56)); a.removeFromRight(4);
        solo.setBounds(a.removeFromRight(54)); a.removeFromRight(4);
        mute.setBounds(a.removeFromRight(56)); a.removeFromRight(8);
        detail.setVisible(a.getWidth() > 260);
        if (detail.isVisible()) detail.setBounds(a.removeFromRight(120));
        name.setBounds(a);
    }
};

PartsPanel::PartsPanel(Session& session) : session_(session) {
    setTitle("Parts");
    viewport_.setViewedComponent(&list_, false);
    viewport_.setScrollBarsShown(true, false);
    addAndMakeVisible(viewport_);
}
PartsPanel::~PartsPanel() = default;

void PartsPanel::refresh() {
    const auto& project = session_.store().project();
    const auto outputs = session_.midi().outputs();
    rows_.clear();
    int index = 0;
    for (const auto& t : project.score->tracks) {
        auto row = std::make_unique<Row>();
        const auto id = t.id;
        const auto route = project.routing.forTrack(id);
        row->colour = colour::track(index++);
        row->name.setText(t.name.empty() ? "Part " + juce::String(index) : juce::String::fromUTF8(t.name.c_str()), juce::dontSendNotification);
        row->name.setFont(font(15.0f, true));
        std::set<int> channels;
        for (const auto& n : t.notes) channels.insert(n.channel + 1);
        row->detail.setText(channels.empty() ? "No notes" : channels.size() == 1 ? "Score channel " + juce::String(*channels.begin()) : juce::String(channels.size()) + " channels", juce::dontSendNotification);
        row->detail.setFont(font(13.0f));
        row->detail.setColour(juce::Label::textColourId, colour::inkSoft);

        const auto toggle = [&](juce::TextButton& b, bool on, juce::Colour c, auto action) {
            b.setClickingTogglesState(true);
            b.setToggleState(on, juce::dontSendNotification);
            b.setColour(juce::TextButton::buttonOnColourId, c);
            b.setMouseClickGrabsKeyboardFocus(false);
            b.onClick = [&b, action] { action(b.getToggleState()); };
            row->addAndMakeVisible(b);
        };
        toggle(row->mute, t.muted, colour::felt, [this, id](bool on) {
            session_.store().edit(on ? "Mute part" : "Unmute part", [=](Project& p) { p.editScore([=](Score& s) { for (auto& x : s.tracks) if (x.id == id) x.muted = on; }); });
        });
        toggle(row->solo, t.solo, colour::brass, [this, id](bool on) {
            session_.store().edit(on ? "Solo part" : "Unsolo part", [=](Project& p) { p.editScore([=](Score& s) { for (auto& x : s.tracks) if (x.id == id) x.solo = on; }); });
        });
        toggle(row->show, !hidden_.contains(id), colour::silver, [this, id](bool on) {
            if (on) hidden_.erase(id); else hidden_.insert(id);
            if (onHiddenChanged) onHiddenChanged(hidden_);
        });

        row->output.addItem("This app", 1);
        int selected = 1;
        for (std::size_t i = 0; i < outputs.size(); ++i) {
            row->output.addItem(juce::String::fromUTF8(outputs[i].device.name.c_str()) + (outputs[i].connected ? "" : " (not connected)"), static_cast<int>(i) + 2);
            if (!route.output.empty() && outputs[i].device.name == route.output.name && (selected == 1 || outputs[i].device == route.output)) selected = static_cast<int>(i) + 2;
        }
        row->output.setSelectedId(selected, juce::dontSendNotification);
        row->output.setTitle("Output of " + row->name.getText());
        row->channel.addItem("As written", 1);
        for (int c = 1; c <= 16; ++c) row->channel.addItem("Channel " + juce::String(c), c + 1);
        row->channel.setSelectedId(route.channel + 2, juce::dontSendNotification);
        row->channel.setTitle("Channel of " + row->name.getText());
        auto& r = *row;
        const auto apply = [this, id, outputs, &r, transpose = route.transpose] {
            const int o = r.output.getSelectedId() - 2;
            const TrackRoute next{id, o >= 0 ? outputs[static_cast<std::size_t>(o)].device : DeviceRef{}, r.channel.getSelectedId() - 2, transpose};
            // Applying rebuilds this row, so it must happen after the menu has closed.
            juce::MessageManager::callAsync([safe = juce::Component::SafePointer(this), next] {
                if (safe == nullptr) return;
                if (const auto status = safe->session_.setRoute(next); !status && safe->onError) safe->onError(juce::String::fromUTF8(status.error().c_str()));
            });
        };
        r.output.onChange = apply;
        r.channel.onChange = apply;
        for (juce::Component* c : {static_cast<juce::Component*>(&r.name), static_cast<juce::Component*>(&r.detail), static_cast<juce::Component*>(&r.output), static_cast<juce::Component*>(&r.channel)}) r.addAndMakeVisible(c);
        list_.addAndMakeVisible(r);
        rows_.push_back(std::move(row));
    }
    resized();
}

void PartsPanel::paint(juce::Graphics& g) { g.fillAll(colour::window); }

void PartsPanel::resized() {
    viewport_.setBounds(getLocalBounds().reduced(8));
    const int w = viewport_.getWidth() - (static_cast<int>(rows_.size()) * kRow > viewport_.getHeight() ? viewport_.getScrollBarThickness() : 0);
    list_.setSize(w, static_cast<int>(rows_.size()) * kRow);
    for (std::size_t i = 0; i < rows_.size(); ++i) rows_[i]->setBounds(0, static_cast<int>(i) * kRow, w, kRow);
}

} // namespace va::ui
