#pragma once
/// \file JuceMidiBackend.h  System MIDI ports through JUCE: USB, DIN interfaces and paired Bluetooth devices.
#include "core/devices/MidiPorts.h"

namespace va::platform {

std::unique_ptr<MidiBackend> createJuceMidiBackend();

} // namespace va::platform
