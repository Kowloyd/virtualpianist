#include "platform/juce/JuceAudioDevice.h"

namespace va::platform {

JuceAudioDevice::~JuceAudioDevice() {
    manager_.removeAudioCallback(this);
    manager_.closeAudioDevice();
    cancelPendingUpdate();
}

juce::String JuceAudioDevice::open(const juce::XmlElement* savedState) {
    const auto error = manager_.initialise(0, 2, savedState, true);
    manager_.addAudioCallback(this);
    return error;
}

void JuceAudioDevice::whileStopped(const std::function<void()>& change) {
    manager_.removeAudioCallback(this);
    change();
    manager_.addAudioCallback(this); // Prepares the engine again if a device is running.
}

void JuceAudioDevice::audioDeviceAboutToStart(juce::AudioIODevice* device) {
    const double rate = device->getCurrentSampleRate();
    session_.prepareAudio(rate, device->getCurrentBufferSizeSamples(), device->getOutputLatencyInSamples() / juce::jmax(1.0, rate));
    triggerAsyncUpdate(); // The plan depends on the sample rate; rebuild it on the message thread.
}

void JuceAudioDevice::audioDeviceIOCallbackWithContext(const float* const*, int, float* const* out, int numOut, int numFrames,
                                                       const juce::AudioIODeviceCallbackContext&) {
    const juce::ScopedNoDenormals noDenormals;
    float* channels[2] = {nullptr, nullptr};
    int used = 0;
    for (int c = 0; c < numOut; ++c) {
        if (out[c] == nullptr) continue;
        if (used < 2) channels[used++] = out[c];
        else juce::FloatVectorOperations::clear(out[c], numFrames);
    }
    if (used > 0) session_.engine().process({channels, used, 0, numFrames});
}

} // namespace va::platform
