#include "gui/shared/KeyboardView.h"
#include "gui/shared/Theme.h"

namespace va::ui {
namespace {
/// Characters in pitch order from C.
constexpr const char* kComputerKeys = "awsedftgyhujkolp";
}

KeyboardView::KeyboardView(Session& s) : session_(s) {
    setTitle("Keyboard");
    for (const int n : {88, 76, 61, 49, 25}) range_.addItem(juce::String(n) + " keys", n);
    range_.setSelectedId(61, juce::dontSendNotification);
    range_.setTitle("Keyboard size");
    range_.onChange = [this] { setRange(range_.getSelectedId()); };
    down_.setTooltip("One octave lower");
    up_.setTooltip("One octave higher");
    down_.onClick = [this] { shiftOctave(-1); };
    up_.onClick = [this] { shiftOctave(1); };
    for (auto* b : {&down_, &up_}) { b->setMouseClickGrabsKeyboardFocus(false); addAndMakeVisible(b); }
    addAndMakeVisible(range_);
}
KeyboardView::~KeyboardView() { releaseComputerKeys(); for (const auto& [finger, pitch] : touches_) play(pitch, 0); }

void KeyboardView::setRange(int keys) {
    count_ = keys;
    low_ = keys == 88 ? 21 : keys == 76 ? 28 : keys == 61 ? 36 : keys == 49 ? 36 : 48;
    repaint();
}
void KeyboardView::shiftOctave(int o) {
    releaseComputerKeys();
    computerBase_ = juce::jlimit(12, 108, computerBase_ + 12 * o);
    if (count_ < 88) low_ = juce::jlimit(count_ == 76 ? 16 : 12, 128 - count_, low_ + 12 * o);
    repaint();
}

void KeyboardView::update(const KeyStates& keys, bool pedal) {
    if (keys == keys_ && pedal == pedal_) return;
    keys_ = keys;
    pedal_ = pedal;
    repaint();
}

juce::Rectangle<float> KeyboardView::boundsOf(int pitch) const {
    int whites = 0, before = 0;
    for (int p = low_; p < low_ + count_; ++p) if (!isBlack(p)) { ++whites; if (p < pitch) ++before; }
    const float w = static_cast<float>(getWidth()) / static_cast<float>(juce::jmax(1, whites)), h = static_cast<float>(getHeight() - kHeader);
    if (!isBlack(pitch)) return {static_cast<float>(before) * w, static_cast<float>(kHeader), w, h};
    return {static_cast<float>(before) * w - w * 0.31f, static_cast<float>(kHeader), w * 0.62f, h * 0.62f};
}

int KeyboardView::keyAt(juce::Point<float> p) const {
    for (const bool black : {true, false})
        for (int k = low_; k < low_ + count_; ++k) if (isBlack(k) == black && boundsOf(k).contains(p)) return k;
    return -1;
}

void KeyboardView::play(int pitch, int velocity) {
    session_.playLive(velocity > 0 ? 0x90 : 0x80, static_cast<std::uint8_t>(pitch), static_cast<std::uint8_t>(velocity > 0 ? velocity : 64));
}

void KeyboardView::point(const juce::MouseEvent& e, bool down) {
    const int finger = e.source.getIndex(), key = down ? keyAt(e.position) : -1;
    const auto held = touches_.find(finger);
    if (held != touches_.end()) {
        if (held->second == key) return;
        play(held->second, 0);
        touches_.erase(held);
    }
    if (key < 0) return;
    const auto b = boundsOf(key);
    touches_[finger] = key;
    play(key, juce::jlimit(20, 120, 30 + juce::roundToInt(90.0f * (e.position.y - b.getY()) / b.getHeight())));
}

bool KeyboardView::isComputerKey(const juce::KeyPress& k) {
    const auto c = juce::CharacterFunctions::toLowerCase(static_cast<juce::juce_wchar>(k.getKeyCode()));
    return !k.getModifiers().isAnyModifierKeyDown() && c < 128 && juce::String(kComputerKeys).containsChar(c);
}

bool KeyboardView::computerKeysChanged() {
    bool used = false;
    for (int i = 0; kComputerKeys[i] != 0; ++i) {
        const int c = kComputerKeys[i], upper = c - 'a' + 'A';
        const bool down = (juce::KeyPress::isKeyCurrentlyDown(c) || juce::KeyPress::isKeyCurrentlyDown(upper)) && !juce::ModifierKeys::currentModifiers.isAnyModifierKeyDown();
        const auto held = computerKeys_.find(c);
        if (down && held == computerKeys_.end()) { const int p = computerBase_ + i; if (p < 128) { computerKeys_[c] = p; play(p, 80); used = true; } }
        else if (!down && held != computerKeys_.end()) { play(held->second, 0); computerKeys_.erase(held); used = true; }
    }
    return used;
}
void KeyboardView::releaseComputerKeys() { for (const auto& [c, pitch] : computerKeys_) play(pitch, 0); computerKeys_.clear(); }

void KeyboardView::resized() {
    auto header = getLocalBounds().removeFromTop(kHeader).withTrimmedBottom(4);
    range_.setBounds(header.removeFromLeft(110)); header.removeFromLeft(6);
    down_.setBounds(header.removeFromLeft(34)); header.removeFromLeft(4);
    up_.setBounds(header.removeFromLeft(34));
}

void KeyboardView::paint(juce::Graphics& g) {
    g.fillAll(colour::window);
    const auto pedal = juce::Rectangle<float>(static_cast<float>(getWidth()) - 76.0f, 3.0f, 76.0f, 21.0f);
    g.setColour(pedal_ ? colour::brass : colour::raised);
    g.fillRoundedRectangle(pedal, 4.0f);
    g.setColour(pedal_ ? juce::Colours::black : colour::inkSoft);
    g.setFont(font(13.0f, pedal_));
    g.drawText("Pedal", pedal, juce::Justification::centred);
    if (getWidth() > 620) {
        g.setFont(font(13.0f));
        g.setColour(colour::inkSoft);
        g.drawText("Computer keys A to P play from C" + juce::String(computerBase_ / 12 - 1), 200, 0, getWidth() - 290, kHeader - 4, juce::Justification::centredLeft);
    }
    for (const bool black : {false, true})
        for (int k = low_; k < low_ + count_; ++k) {
            if (isBlack(k) != black) continue;
            const auto b = boundsOf(k).reduced(black ? 0.0f : 0.6f, 0.0f);
            const auto& state = keys_[static_cast<std::size_t>(k)];
            const auto base = black ? juce::Colour(0xff111214) : juce::Colour(0xffe9ecee);
            g.setGradientFill(juce::ColourGradient::vertical(black ? base.brighter(0.25f) : base.darker(0.10f), b.getY(), black ? base : base.brighter(0.05f), b.getBottom()));
            g.fillRoundedRectangle(b, 2.5f);
            if (state.level > 0.0f) { g.setColour((state.colour == colour::track(0) ? juce::Colour(0xff4d86ad) : state.colour).withAlpha(0.45f + 0.55f * state.level)); g.fillRoundedRectangle(b, 2.5f); }
            if (black) { g.setColour(juce::Colours::black); g.drawRoundedRectangle(b, 2.5f, 1.0f); }
            else if (k % 12 == 0) { g.setColour(juce::Colour(0xff5c656c)); g.setFont(font(12.0f)); g.drawText("C" + juce::String(k / 12 - 1), b.withTop(b.getBottom() - 18.0f), juce::Justification::centred); }
        }
}

} // namespace va::ui
