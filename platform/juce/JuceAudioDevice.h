#pragma once
/// \file JuceAudioDevice.h  Connects the JUCE audio device to the core engine. MIDI is in JuceMidiBackend.
/// This is the only place where the audio callback and JUCE meet.
#include "core/app/Session.h"
#include <juce_audio_devices/juce_audio_devices.h>

namespace va::platform {

class JuceAudioDevice final : private juce::AudioIODeviceCallback, private juce::AsyncUpdater {
public:
    explicit JuceAudioDevice(Session& session) : session_(session) {}
    ~JuceAudioDevice() override;
    /// Opens the saved or default output device. Returns an empty string or an error message.
    juce::String open(const juce::XmlElement* savedState);
    /// Runs `change` while the audio callback is guaranteed not to run, then resumes.
    void whileStopped(const std::function<void()>& change);
    [[nodiscard]] juce::AudioDeviceManager& manager() noexcept { return manager_; }
    [[nodiscard]] bool running() const { auto* d = manager_.getCurrentAudioDevice(); return d != nullptr && d->isPlaying(); }
private:
    void audioDeviceIOCallbackWithContext(const float* const*, int, float* const* out, int numOut, int numFrames,
                                          const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart(juce::AudioIODevice* device) override;
    void audioDeviceStopped() override {}
    void handleAsyncUpdate() override { session_.refreshPlan(); }
    Session& session_;
    juce::AudioDeviceManager manager_;
};

} // namespace va::platform
