#pragma once
/// \file Instrument.h  The interface every sound source implements: the integrated piano, hosted
/// plug-ins and platform instruments. The performance engine only ever sees this interface.
#include <cstdint>
#include <span>
#include <string>

namespace va {

/// Non-owning view of planar float audio.
struct AudioBlock {
    float* const* channels = nullptr;
    int numChannels = 0;
    int offset = 0; ///< First frame to write.
    int numFrames = 0;
    [[nodiscard]] float* channel(int c) const noexcept { return channels[c] + offset; }
};

/// A short MIDI message at a frame inside the block.
struct BlockEvent {
    int frame = 0;
    std::uint8_t status = 0, data1 = 0, data2 = 0;
};

class Instrument {
public:
    virtual ~Instrument() = default;
    [[nodiscard]] virtual std::string name() const = 0;
    /// Called before processing starts and whenever the format changes. May allocate.
    virtual void prepare(double sampleRate, int maxBlockSize) = 0;
    /// Audio thread. Adds output to the block. Events are in frame order. A block may have zero
    /// frames, in which case the events still take effect. Must not allocate, lock or block.
    virtual void process(const AudioBlock& block, std::span<const BlockEvent> events) noexcept = 0;
    /// Processing delay to be compensated by the host.
    [[nodiscard]] virtual int latencySamples() const noexcept { return 0; }
};

} // namespace va
