#pragma once
#include "core/audio/Instrument.h"
#include "core/score/Score.h"
#include <filesystem>
#include <string>
#include <vector>

/// Counts operator new/delete calls made by the current thread during its lifetime.
class AllocationProbe {
public:
    AllocationProbe();
    ~AllocationProbe();
    [[nodiscard]] int count() const;
};

/// Records every MIDI message with its absolute frame.
class RecordingInstrument final : public va::Instrument {
public:
    struct Event { std::int64_t frame; int status, data1, data2; bool operator==(const Event&) const = default; };
    std::vector<Event> events;
    std::int64_t clock = 0;
    [[nodiscard]] std::string name() const override { return "recorder"; }
    void prepare(double, int) override { events.reserve(100000); }
    void process(const va::AudioBlock& b, std::span<const va::BlockEvent> es) noexcept override {
        for (const auto& e : es) events.push_back({clock + e.frame, e.status, e.data1, e.data2});
        clock += b.numFrames;
    }
    [[nodiscard]] std::vector<Event> notes() const {
        std::vector<Event> out;
        for (const auto& e : events) if ((e.status & 0xF0) == 0x90 || (e.status & 0xF0) == 0x80) out.push_back(e);
        return out;
    }
};

struct TempDir {
    std::filesystem::path path;
    TempDir() {
        static int counter = 0;
        path = std::filesystem::temp_directory_path() / ("va_test_" + std::to_string(reinterpret_cast<std::uintptr_t>(this)) + "_" + std::to_string(counter++));
        std::filesystem::create_directories(path);
    }
    ~TempDir() { std::error_code ec; std::filesystem::remove_all(path, ec); }
};

/// A scale of quarter notes on one track.
inline va::Score scaleScore(int count, va::Tick step = va::kPpq) {
    va::Score s;
    va::Track t;
    t.id = s.nextTrackId++;
    t.name = "Piano";
    for (int i = 0; i < count; ++i)
        t.notes.push_back({s.nextNoteId++, i * step, step, static_cast<std::uint8_t>(48 + i % 36), 80, 64, 0});
    s.tracks.push_back(t);
    return s;
}
