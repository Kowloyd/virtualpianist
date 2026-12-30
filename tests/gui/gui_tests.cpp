// Drives the real main window content with synthetic input, without an audio device.
// Usage: va_gui_tests [folder for screenshots]
#include "apps/desktop/MainComponent.h"
#include "core/common/FileIO.h"
#include "core/score/MidiConversion.h"
#include "tests/TestSupport.h"
#include <cstdio>
#include <functional>

namespace {
int failures = 0;
void check(bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); if (!ok) ++failures; }

juce::MouseEvent mouse(juce::Component& c, juce::Point<float> at, juce::Point<float> down, int mods, int clicks = 1, bool dragged = false) {
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys(mods), 1.0f, 0, 0, 0, 0, &c, &c, now, down, now, clicks, dragged};
}
template <typename C> void drag(C& c, juce::Point<float> from, juce::Point<float> to, int mods = juce::ModifierKeys::leftButtonModifier) {
    c.mouseDown(mouse(c, from, from, mods));
    if (from != to) c.mouseDrag(mouse(c, to, from, mods, 1, true));
    c.mouseUp(mouse(c, to, from, mods, 1, from != to));
}
void screenshot(juce::Component& c, const juce::File& folder, const char* name) {
    if (folder == juce::File()) return;
    const auto image = c.createComponentSnapshot(c.getLocalBounds());
    juce::FileOutputStream out(folder.getChildFile(name));
    out.setPosition(0); out.truncate();
    juce::PNGImageFormat().writeImageToStream(image, out);
}
}

int main(int argc, char** argv) {
    const juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File shots = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]) : juce::File();
    TempDir dir;
    const auto bytes = va::midi::writeSmf(va::smfFromScore(scaleScore(24)));
    const auto midi = dir.path / "piece.mid";
    if (!va::writeFileAtomically(midi, bytes.data(), bytes.size())) return 2;
    {
        va::ui::MainComponent ui({false, juce::File(juce::String(dir.path.string())).getChildFile("settings"), juce::File(VA_PIANO_FOLDER)});
        auto& store = ui.session().store();
        const auto notes = [&] { return store.project().score->noteCount(); };
        screenshot(ui, shots, "empty.png");
        std::vector<float> left(480), right(480);
        const auto play = [&](int blocks) { float* ch[] = {left.data(), right.data()}; for (int i = 0; i < blocks; ++i) ui.session().engine().process({ch, 2, 0, 480}); };
        const auto wait = [](int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); };
        const std::function<juce::Button*(juce::Component&, const juce::String&)> find = [&](juce::Component& c, const juce::String& text) -> juce::Button* {
            for (auto* child : c.getChildren()) { if (auto* b = dynamic_cast<juce::Button*>(child); b != nullptr && b->getButtonText().startsWith(text)) return b; if (auto* b = find(*child, text)) return b; }
            return nullptr;
        };
        for (int i = 0; i < 200 && !ui.pianoReady(); ++i) wait(50);
        check(ui.pianoReady(), "the piano loads in the background");
        {
            va::ui::PianoPanel panel(std::make_shared<va::PianoControls>(), "Salamander Grand Piano V3 by Alexander Holm, CC BY 3.0, shortened and converted to 16 bit", {});
            screenshot(panel, shots, "piano.png");
        }
        const auto press = [&](const char* text) { auto* b = find(ui, text);
            if (b == nullptr) for (juce::Component* c : {static_cast<juce::Component*>(&ui.parts()), static_cast<juce::Component*>(&ui.keyboard())}) if (b == nullptr) b = find(*c, text);
            if (b == nullptr || !b->isEnabled()) return false; b->triggerClick(); wait(60); return true; };
        ui.session().prepareAudio(48000.0, 480);
        ui.openFile(juce::File(juce::String(midi.string())));
        check(notes() == 24, "opens a MIDI file");

        press("Automation"); press("Piano roll"); press("Score");
        check(press("PLAY"), "PLAY can be pressed");
        play(330); wait(60); // 3.3 s: inside bar 2.
        check(press("STOP"), "STOP can be pressed while playing");
        play(3); wait(60);
        auto* next = find(ui, "CONTINUE");
        check(next != nullptr && next->isEnabled() && next->getButtonText().contains("bar 3"), "after STOP in bar 2, CONTINUE offers bar 3");
        press("CONTINUE");
        play(1);
        check(ui.session().position().bar == 3, "CONTINUE starts in bar 3");
        press("STOP"); play(3);
        press("+");
        check(std::abs(ui.session().position().performanceBpm - 121.0) < 0.01, "+ raises the tempo by one");
        store.undo();
        check(find(ui, "Off") != nullptr, "Humanize starts off");
        press("Off");
        check(store.project().performerId == va::RulePerformer::kId, "the Humanize switch selects the rule-based performer");
        press("On");
        press("Keyboard");
        ui.session().playLive(0x90, 64, 100);
        wait(80);
        {
            auto* keys = &ui.keyboard();
            const auto image = keys->createComponentSnapshot(keys->getLocalBounds());
            int brass = 0;
            for (int x = 0; x < image.getWidth(); x += 3) { const auto c = image.getPixelAt(x, image.getHeight() - 30); brass += c.getSaturation() > 0.4f && c.getHue() < 0.2f ? 1 : 0; }
            check(brass > 3, "a live note lights its key");
        }
        ui.session().playLive(0x80, 64, 0);
        press("Parts");
        press("Mute");
        check(store.project().score->tracks[0].muted, "Mute in the parts panel mutes the part");
        store.undo();
        check(ui.windowOpen("Parts") && ui.windowOpen("Keyboard"), "panels open in their own windows");
        press("Parts"); press("Keyboard");
        check(!ui.windowOpen("Parts"), "the button closes the window again");
        wait(50);
        auto& roll = ui.pianoRoll();
        roll.selectAll();
        check(roll.selection().size() == 24, "selects all notes");
        roll.keyPressed(juce::KeyPress(juce::KeyPress::upKey));
        check(store.project().score->tracks[0].notes[0].pitch == 49, "Up transposes the selection");
        roll.keyPressed(juce::KeyPress(juce::KeyPress::downKey, juce::ModifierKeys::altModifier, 0));
        check(store.project().score->tracks[0].notes[0].velocity == 75, "Alt+Down lowers the velocity");
        roll.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        const auto w = static_cast<float>(roll.getWidth()), h = static_cast<float>(roll.getHeight());
        drag(roll, {100.0f, 30.0f}, {w * 0.5f, h - 2.0f});
        const auto some = roll.selection().size();
        check(some > 0 && some < 24, "dragging selects part of the notes");
        roll.keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
        check(notes() == 24 - some && roll.selection().empty(), "Delete removes the selected notes");
        ui.keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0));
        check(notes() == 24, "undo restores them");

        auto& lane = ui.automation();
        const auto points = [&] { const auto* l = store.project().automation.laneFor(va::params::kTempoScale); return l == nullptr ? std::size_t{0} : l->points.size(); };
        drag(lane, {120.0f, 60.0f}, {120.0f, 60.0f});
        drag(lane, {400.0f, 40.0f}, {460.0f, 90.0f});
        drag(lane, {700.0f, 30.0f}, {700.0f, 30.0f});
        check(points() == 3, "clicking adds automation points");
        const auto before = store.project();
        drag(lane, {700.0f, 30.0f}, {200.0f, 20.0f});
        check(points() == 3, "a dragged point cannot pass or erase its neighbour");
        ui.keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0));
        check(store.project() == before, "one drag is one undo step");
        lane.mouseDoubleClick(mouse(lane, {700.0f, 30.0f}, {700.0f, 30.0f}, juce::ModifierKeys::leftButtonModifier, 2));
        check(points() == 2, "double-click removes a point");
        drag(lane, {700.0f, 30.0f}, {700.0f, 30.0f});
        {
            // Away from the points and grid lines, the curve itself must be visible in every column.
            const auto image = lane.createComponentSnapshot(lane.getLocalBounds());
            int columns = 0, drawn = 0;
            for (int x = 500; x < 680; x += 3, ++columns)
                for (int y = 0; y < image.getHeight(); ++y)
                    if (image.getPixelAt(x, y).getBrightness() > 0.8f) { ++drawn; break; }
            check(drawn == columns, "the automation curve is drawn between its points");
        }
        
        {
            // The score window: select with the mouse, use the tools, delete a sign.
            store.replace({}, true);
            ui.openFile(juce::File(VA_DEMO));
            auto& score = ui.score();
            using Ref = va::notation::Ref;
            const auto notesNow = [&] { return store.project().score; };
            const auto first = notesNow()->tracks[0].notes[0].id, fourth = notesNow()->tracks[0].notes[3].id;
            const auto clickAt = [&](const Ref& ref, int mods) {
                const auto at = score.positionOf(ref);
                auto* sheet = score.getComponentAt(score.getLocalPoint(nullptr, at));
                if (sheet == nullptr) return false;
                const auto local = sheet->getLocalPoint(nullptr, at);
                drag(*sheet, local, local, mods);
                return true;
            };
            clickAt({Ref::Kind::Note, first, 0}, juce::ModifierKeys::leftButtonModifier);
            check(score.selection() == std::set<va::NoteId>{first}, "clicking a note in the score selects it");
            check(roll.selection() == score.selection(), "the piano roll shows the same selection");
            score.applyDynamic(va::DynamicLevel::Pp);
            score.applyArticulation(va::Articulation::Staccato);
            check(notesNow()->dynamics.size() == 1 && notesNow()->tracks[0].notes[0].articulations == 1, "dynamics and articulation are written into the score");
            clickAt({Ref::Kind::Note, fourth, 0}, juce::ModifierKeys::leftButtonModifier | juce::ModifierKeys::shiftModifier);
            score.applySlur(); score.applyHairpin(true); score.applyTempoChange(0.72);
            check(notesNow()->slurs.size() == 1 && notesNow()->hairpins.size() == 1 && notesNow()->tempo.points().size() >= 3, "slur, hairpin and ritardando follow the selection");
            clickAt({Ref::Kind::Dynamic, 0, notesNow()->dynamics[0].tick}, juce::ModifierKeys::leftButtonModifier);
            score.keyPressed(juce::KeyPress(juce::KeyPress::deleteKey));
            check(notesNow()->dynamics.empty(), "a sign can be clicked and deleted");
            store.undo();
            // A fuller example for the screenshot.
            const auto pick = [&](std::initializer_list<int> which) { std::set<va::NoteId> s; for (const int i : which) s.insert(notesNow()->tracks[0].notes[static_cast<std::size_t>(i)].id); score.setSelection(s); };
            pick({6}); score.applyDynamic(va::DynamicLevel::F);
            pick({7, 8, 9}); score.applyArticulation(va::Articulation::Accent);
            pick({12, 13, 14}); score.applyArticulation(va::Articulation::Tenuto);
            pick({15}); score.applyArticulation(va::Articulation::Fermata);
            pick({16}); score.applyTempo(116); score.applyDynamic(va::DynamicLevel::Mp);
            pick({28, 29, 30, 31}); score.applyHairpin(false); score.applyTempoChange(0.7);
            pick({20, 21});
            wait(80);
            screenshot(score, shots, "score.png");
        }
        screenshot(ui, shots, "main.png");
        // A piano that was used before and is not connected now.
        ui.session().midi().destinationFor({"demo", "Digital Piano"});
        ui.session().midi().hub().setPort(1, "Digital Piano", nullptr);
        va::ui::DevicePanel devices(ui.session());
        screenshot(devices, shots, "devices.png");
        screenshot(ui.keyboard(), shots, "keyboard.png");
        screenshot(roll, shots, "roll.png");
    }
    std::printf("%s\n", failures == 0 ? "All interface checks passed" : "Interface checks FAILED");
    return failures == 0 ? 0 : 1;
}
