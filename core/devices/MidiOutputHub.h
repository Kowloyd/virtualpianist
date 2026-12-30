#pragma once
/// \file MidiOutputHub.h  Sends MIDI to external devices at the right moment.
///
/// The audio thread schedules through a lock-free queue. A dedicated thread delivers each message when it
/// is due. Live and test messages go straight out. Every note started is tracked, so it can always be ended.
#include "core/audio/ExternalMidiSink.h"
#include "core/devices/MidiMonitor.h"
#include "core/devices/MidiPorts.h"
#include "core/events/SpscQueue.h"
#include <array>
#include <atomic>
#include <bitset>
#include <deque>
#include <mutex>
#include <thread>

namespace va {

class MidiOutputHub final : public ExternalMidiSink {
public:
    explicit MidiOutputHub(MidiMonitor& monitor);
    ~MidiOutputHub() override;
    MidiOutputHub(const MidiOutputHub&) = delete;
    MidiOutputHub& operator=(const MidiOutputHub&) = delete;

    void schedule(const TimedMidi& message) noexcept override;

    /// Attaches an open port to a destination (1 to kMaxDestinations - 1), or detaches it with null.
    /// Notes still sounding on the previous port are released first.
    void setPort(int destination, const std::string& name, std::unique_ptr<MidiOutPort> port);
    [[nodiscard]] bool connected(int destination) const;
    /// Moves everything the playback sends. Positive is later. Compensates differences between instruments.
    void setOffsetMs(int destination, double ms);

    /// Sends immediately, bypassing the schedule. Any thread except the audio thread.
    bool sendNow(int destination, std::span<const std::uint8_t> message);
    /// Plays a short C major arpeggio.
    void playTest(int destination);
    /// Ends every note on every device and drops what is still scheduled. Sends explicit note-offs as well as
    /// the standard controllers, because some instruments ignore those.
    void panic();

    /// True once for a message this hub sent to a device of that name a moment ago. Used to ignore
    /// instruments that send back what they receive.
    bool consumeEcho(const std::string& deviceName, std::span<const std::uint8_t> message);
    /// Time of the last message sent, for activity lights. 0 when none.
    [[nodiscard]] std::int64_t lastActivityNs(int destination) const noexcept { return slot(destination).activityNs.load(std::memory_order_relaxed); }

    static std::int64_t nowNs() noexcept;
    static constexpr std::int64_t kEchoWindowNs = 60'000'000;
private:
    struct Sent { std::int64_t timeNs; std::array<std::uint8_t, 3> bytes; std::size_t size; };
    struct Slot {
        mutable std::mutex mutex; ///< Guards everything below except the atomics.
        std::string name;
        std::unique_ptr<MidiOutPort> port;
        std::bitset<16 * 128> planHeld, liveHeld;
        std::deque<TimedMidi> pending;
        std::deque<Sent> recent;
        std::atomic<std::int64_t> offsetNs{0}, activityNs{0};
    };
    [[nodiscard]] Slot& slot(int d) noexcept { return slots_[static_cast<std::size_t>(d)]; }
    [[nodiscard]] const Slot& slot(int d) const noexcept { return slots_[static_cast<std::size_t>(d)]; }
    static bool valid(int d) noexcept { return d > 0 && d < kMaxDestinations; }
    bool write(Slot& s, std::span<const std::uint8_t> message, std::bitset<16 * 128>& held);
    void release(Slot& s, std::bitset<16 * 128>& held);
    void run();
    MidiMonitor& monitor_;
    std::array<Slot, kMaxDestinations> slots_;
    SpscQueue<TimedMidi, 16384> queue_;
    std::atomic<bool> overflow_{false}, running_{true};
    std::thread thread_;
};

} // namespace va
