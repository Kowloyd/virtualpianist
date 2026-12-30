#include "apps/desktop/MainComponent.h"

namespace {

class MainWindow final : public juce::DocumentWindow {
public:
    explicit MainWindow(const juce::File& settings) : DocumentWindow("Virtual Accompanist", va::ui::colour::window, allButtons) {
        setUsingNativeTitleBar(true);
        auto content = std::make_unique<va::ui::MainComponent>(va::ui::MainComponent::Options{true, settings});
        content->onTitleChanged = [this](const juce::String& t) { setName(t + " - Virtual Accompanist"); };
        setContentOwned(content.release(), true);
        setResizable(true, true);
        setResizeLimits(620, 640, 10000, 10000);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }
    [[nodiscard]] va::ui::MainComponent& content() { return *static_cast<va::ui::MainComponent*>(getContentComponent()); }
    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class Application final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "Virtual Accompanist"; }
    const juce::String getApplicationVersion() override { return VA_VERSION; }
    /// One instance only: two would overwrite each other's recovery file.
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String& commandLine) override {
        const auto settings = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory).getChildFile("Virtual Accompanist");
        window_ = std::make_unique<MainWindow>(settings);
        window_->content().grabKeyboardFocus();
        if (window_->content().session().hasRecovery()) window_->content().offerRecovery();
        else openFrom(commandLine);
    }
    void anotherInstanceStarted(const juce::String& commandLine) override {
        window_->toFront(true);
        window_->content().confirmDiscard([this, commandLine] { openFrom(commandLine); });
    }
    void systemRequestedQuit() override {
        window_->content().confirmDiscard([this] { window_->content().session().discardRecovery(); quit(); });
    }
    void shutdown() override { window_.reset(); }
private:
    void openFrom(const juce::String& commandLine) {
        const auto path = commandLine.trim().unquoted();
        if (path.isNotEmpty()) window_->content().openFile(juce::File::getCurrentWorkingDirectory().getChildFile(path));
    }
    std::unique_ptr<MainWindow> window_;
};

} // namespace

START_JUCE_APPLICATION(Application)
