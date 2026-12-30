#pragma once
/// \file MidiMonitor.h  A log of recent MIDI traffic. Never used by the audio thread.
#include <chrono>
#include <cstdint>
#include <deque>
#include <mutex>
#include <span>
#include <string>
#include <vector>

namespace va {

struct MonitorEntry {
    enum class Kind { Input, Output, Echo };
    std::uint64_t number = 0;
    double seconds = 0.0; ///< Since the application started.
    Kind kind = Kind::Input;
    std::string device;
    std::vector<std::uint8_t> bytes; ///< Shortened to 32 bytes for long system exclusive messages.
    std::size_t length = 0;
};

class MidiMonitor {
public:
    static constexpr std::size_t kCapacity = 500;
    void add(MonitorEntry::Kind kind, const std::string& device, std::span<const std::uint8_t> bytes);
    /// Entries newer than `after`, oldest first.
    [[nodiscard]] std::vector<MonitorEntry> since(std::uint64_t after) const;
    void clear();
    /// Clock and active sensing would flood the log, so they are left out unless asked for.
    void setShowTiming(bool show);
private:
    mutable std::mutex mutex_;
    std::deque<MonitorEntry> entries_;
    std::uint64_t next_ = 1;
    bool showTiming_ = false;
    std::chrono::steady_clock::time_point start_ = std::chrono::steady_clock::now();
};

/// A readable description, such as "Note on  C4  velocity 80  ch 1".
std::string describeMidi(std::span<const std::uint8_t> bytes);

} // namespace va
