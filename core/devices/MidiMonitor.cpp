#include "core/devices/MidiMonitor.h"
#include "core/devices/MidiPorts.h"
#include <algorithm>
#include <cstdio>

namespace va {

int findDevice(const DeviceRef& wanted, const std::vector<DeviceRef>& available, const std::vector<bool>& claimed) {
    const auto isFree = [&](std::size_t i) { return i >= claimed.size() || !claimed[i]; };
    for (std::size_t i = 0; i < available.size(); ++i)
        if (isFree(i) && available[i] == wanted) return static_cast<int>(i);
    for (std::size_t i = 0; i < available.size(); ++i)
        if (isFree(i) && available[i].name == wanted.name) return static_cast<int>(i);
    return -1;
}

void MidiMonitor::add(MonitorEntry::Kind kind, const std::string& device, std::span<const std::uint8_t> bytes) {
    if (bytes.empty()) return;
    const std::lock_guard lock(mutex_);
    if (!showTiming_ && (bytes[0] == 0xF8 || bytes[0] == 0xFE)) return;
    MonitorEntry e;
    e.number = next_++;
    e.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start_).count();
    e.kind = kind;
    e.device = device;
    e.length = bytes.size();
    const auto kept = bytes.first(std::min<std::size_t>(bytes.size(), 32));
    e.bytes.assign(kept.begin(), kept.end());
    entries_.push_back(std::move(e));
    if (entries_.size() > kCapacity) entries_.pop_front();
}

std::vector<MonitorEntry> MidiMonitor::since(std::uint64_t after) const {
    const std::lock_guard lock(mutex_);
    std::vector<MonitorEntry> out;
    for (const auto& e : entries_) if (e.number > after) out.push_back(e);
    return out;
}

void MidiMonitor::clear() { const std::lock_guard lock(mutex_); entries_.clear(); }
void MidiMonitor::setShowTiming(bool show) { const std::lock_guard lock(mutex_); showTiming_ = show; }

std::string describeMidi(std::span<const std::uint8_t> b) {
    if (b.empty()) return {};
    char text[96];
    const int s = b[0], ch = (s & 0x0F) + 1, d1 = b.size() > 1 ? b[1] : 0, d2 = b.size() > 2 ? b[2] : 0;
    static constexpr const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const std::string note = std::string(names[d1 % 12]) + std::to_string(d1 / 12 - 1);
    switch (s & 0xF0) {
        case 0x80: std::snprintf(text, sizeof text, "Note off  %s  ch %d", note.c_str(), ch); return text;
        case 0x90: std::snprintf(text, sizeof text, d2 > 0 ? "Note on  %s  velocity %d  ch %d" : "Note off  %s  velocity %d  ch %d", note.c_str(), d2, ch); return text;
        case 0xA0: std::snprintf(text, sizeof text, "Key pressure  %s  %d  ch %d", note.c_str(), d2, ch); return text;
        case 0xB0: {
            const char* name = d1 == 64 ? "Sustain pedal" : d1 == 66 ? "Sostenuto pedal" : d1 == 67 ? "Soft pedal" : d1 == 1 ? "Modulation"
                             : d1 == 7 ? "Volume" : d1 == 11 ? "Expression" : d1 == 120 ? "All sound off" : d1 == 123 ? "All notes off" : nullptr;
            if (name != nullptr) std::snprintf(text, sizeof text, "%s  %d  ch %d", name, d2, ch);
            else std::snprintf(text, sizeof text, "Controller %d  %d  ch %d", d1, d2, ch);
            return text;
        }
        case 0xC0: std::snprintf(text, sizeof text, "Program %d  ch %d", d1 + 1, ch); return text;
        case 0xD0: std::snprintf(text, sizeof text, "Channel pressure  %d  ch %d", d1, ch); return text;
        case 0xE0: std::snprintf(text, sizeof text, "Pitch bend  %d  ch %d", ((d2 << 7) | d1) - 8192, ch); return text;
        default: break;
    }
    switch (s) {
        case 0xF0: std::snprintf(text, sizeof text, "System exclusive  manufacturer %02X", d1); return text;
        case 0xF2: std::snprintf(text, sizeof text, "Song position  %d", (d2 << 7) | d1); return text;
        case 0xF8: return "Clock";
        case 0xFA: return "Start";
        case 0xFB: return "Continue";
        case 0xFC: return "Stop";
        case 0xFE: return "Active sensing";
        default: std::snprintf(text, sizeof text, "System message %02X", s); return text;
    }
}

} // namespace va
