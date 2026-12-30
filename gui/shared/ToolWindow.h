#pragma once
/// \file ToolWindow.h  An independent window for one part of the application.
#include "gui/shared/Theme.h"

namespace va::ui {

/// Shows a component it does not own. It has no system window until it is first opened, because a system window that
/// is created hidden can still flash up, or stay, on some desktops. Closing hides it; the content and its state stay. Keys the content does not
/// use go to `onKey`, so that playing, stopping and undo work from every window.
class ToolWindow final : public juce::DocumentWindow {
public:
    ToolWindow(const juce::String& name, juce::Component& content, int minimumWidth, int minimumHeight)
        : DocumentWindow(name, colour::window, allButtons, false) {
        setUsingNativeTitleBar(true);
        setContentNonOwned(&content, true);
        setResizable(true, false);
        setResizeLimits(minimumWidth, minimumHeight, 10000, 10000);
    }
    void open() {
        if (!isOnDesktop()) addToDesktop();
        setVisible(true);
        toFront(true);
    }
    std::function<void()> onClose;
    std::function<bool(const juce::KeyPress&)> onKey;
    std::function<bool()> onKeyState;
    void closeButtonPressed() override { setVisible(false); if (onClose) onClose(); }
    bool keyPressed(const juce::KeyPress& k) override { return onKey && onKey(k); }
    bool keyStateChanged(bool) override { return onKeyState && onKeyState(); }
};

} // namespace va::ui
