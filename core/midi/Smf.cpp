#include "core/midi/Smf.h"
#include <algorithm>

namespace va::midi {
namespace {

/// Bounds-checked cursor. Every read reports failure instead of running past the end.
class Reader {
public:
    explicit Reader(std::span<const std::uint8_t> bytes) : bytes_(bytes) {}
    [[nodiscard]] std::size_t remaining() const { return bytes_.size() - pos_; }
    bool u8(std::uint8_t& out) {
        if (remaining() < 1) return false;
        out = bytes_[pos_++];
        return true;
    }
    bool peek(std::uint8_t& out) const {
        if (remaining() < 1) return false;
        out = bytes_[pos_];
        return true;
    }
    bool big(int count, std::uint32_t& out) {
        if (remaining() < static_cast<std::size_t>(count)) return false;
        out = 0;
        for (int i = 0; i < count; ++i) out = (out << 8) | bytes_[pos_++];
        return true;
    }
    bool varLen(std::uint32_t& out) {
        out = 0;
        for (int i = 0; i < 4; ++i) {
            std::uint8_t b = 0;
            if (!u8(b)) return false;
            out = (out << 7) | (b & 0x7Fu);
            if ((b & 0x80u) == 0) return true;
        }
        return false;
    }
    bool take(std::size_t count, std::span<const std::uint8_t>& out) {
        if (remaining() < count) return false;
        out = bytes_.subspan(pos_, count);
        pos_ += count;
        return true;
    }
private:
    std::span<const std::uint8_t> bytes_;
    std::size_t pos_ = 0;
};

int dataLength(std::uint8_t status) {
    const int kind = status & 0xF0;
    return (kind == 0xC0 || kind == 0xD0) ? 1 : 2;
}

/// Returns false when the track is damaged; events read so far are kept.
bool parseTrack(std::span<const std::uint8_t> bytes, SmfTrack& track) {
    Reader in(bytes);
    std::uint64_t tick = 0;
    std::uint8_t running = 0;
    while (in.remaining() > 0) {
        std::uint32_t delta = 0;
        if (!in.varLen(delta)) return false;
        tick += delta;
        std::uint8_t status = 0;
        if (!in.peek(status)) return false;
        if (status & 0x80u) in.u8(status);
        else if (running != 0) status = running;
        else return false;

        SmfEvent event;
        event.tick = tick;
        event.status = status;
        std::span<const std::uint8_t> payload;
        if (status == 0xFF) {
            std::uint32_t length = 0;
            if (!in.u8(event.metaType) || !in.varLen(length) || !in.take(length, payload)) return false;
            running = 0;
        } else if (status == 0xF0 || status == 0xF7) {
            std::uint32_t length = 0;
            if (!in.varLen(length) || !in.take(length, payload)) return false;
            running = 0;
        } else if (status < 0xF0) {
            running = status;
            if (!in.take(static_cast<std::size_t>(dataLength(status)), payload)) return false;
            if (std::any_of(payload.begin(), payload.end(), [](std::uint8_t b) { return b > 0x7F; })) return false;
        } else {
            return false; // System common and real-time bytes are not valid in a file.
        }
        event.data.assign(payload.begin(), payload.end());
        const bool endOfTrack = status == 0xFF && event.metaType == 0x2F;
        track.events.push_back(std::move(event));
        if (endOfTrack) return true;
    }
    return false; // No End of Track event.
}

void putBig(std::vector<std::uint8_t>& out, std::uint32_t value, int count) {
    for (int i = count - 1; i >= 0; --i) out.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
}

void putVarLen(std::vector<std::uint8_t>& out, std::uint32_t value) {
    std::uint8_t buffer[4];
    int n = 0;
    do { buffer[n++] = value & 0x7Fu; value >>= 7; } while (value != 0 && n < 4);
    while (n-- > 0) out.push_back(static_cast<std::uint8_t>(buffer[n] | (n > 0 ? 0x80u : 0u)));
}

} // namespace

Result<SmfFile> parseSmf(std::span<const std::uint8_t> bytes) {
    Reader in(bytes);
    std::uint32_t magic = 0, length = 0, format = 0, trackCount = 0, division = 0;
    std::span<const std::uint8_t> header;
    if (!in.big(4, magic) || magic != 0x4D546864u) return Error{"Not a Standard MIDI File"};
    if (!in.big(4, length) || length < 6 || !in.take(length, header)) return Error{"MIDI header is damaged"};
    Reader h(header);
    if (!h.big(2, format) || !h.big(2, trackCount) || !h.big(2, division)) return Error{"MIDI header is damaged"};
    if (format > 1) return Error{"MIDI format " + std::to_string(format) + " files are not supported"};

    SmfFile file;
    file.format = static_cast<int>(format);
    if (division & 0x8000u) {
        const int framesCode = 256 - static_cast<int>(division >> 8);
        const int perFrame = static_cast<int>(division & 0xFFu);
        const double fps = framesCode == 29 ? 30000.0 / 1001.0 : framesCode;
        if (perFrame == 0 || (framesCode != 24 && framesCode != 25 && framesCode != 29 && framesCode != 30))
            return Error{"MIDI file has an invalid SMPTE time division"};
        file.ticksPerQuarter = 0;
        file.smpteTicksPerSecond = fps * perFrame;
    } else {
        if (division == 0) return Error{"MIDI file has a zero time division"};
        file.ticksPerQuarter = static_cast<int>(division);
    }

    while (in.remaining() >= 8) {
        std::uint32_t id = 0;
        in.big(4, id);
        in.big(4, length);
        const bool truncated = length > in.remaining();
        std::span<const std::uint8_t> chunk;
        in.take(truncated ? in.remaining() : length, chunk);
        if (id != 0x4D54726Bu) continue; // Unknown chunks must be skipped.
        SmfTrack track;
        if (!parseTrack(chunk, track) || truncated)
            file.warnings.push_back("Track " + std::to_string(file.tracks.size() + 1) + " is damaged or incomplete");
        file.tracks.push_back(std::move(track));
    }
    if (file.tracks.empty()) return Error{"MIDI file contains no tracks"};
    if (file.tracks.size() != trackCount) file.warnings.push_back("Track count does not match the file header");
    return file;
}

std::vector<std::uint8_t> writeSmf(const SmfFile& file) {
    std::vector<std::uint8_t> out;
    putBig(out, 0x4D546864u, 4);
    putBig(out, 6, 4);
    putBig(out, static_cast<std::uint32_t>(file.format), 2);
    putBig(out, static_cast<std::uint32_t>(file.tracks.size()), 2);
    putBig(out, static_cast<std::uint32_t>(file.ticksPerQuarter), 2);
    for (const auto& track : file.tracks) {
        std::vector<std::uint8_t> body;
        std::uint64_t last = 0;
        for (const auto& e : track.events) {
            if (e.status == 0xFF && e.metaType == 0x2F) continue;
            auto delta = e.tick - last;
            // A gap longer than a variable-length number allows is bridged with empty text events.
            while (delta > 0x0FFFFFFFu) {
                putVarLen(body, 0x0FFFFFFFu);
                body.insert(body.end(), {0xFF, 0x01, 0x00});
                delta -= 0x0FFFFFFFu;
            }
            putVarLen(body, static_cast<std::uint32_t>(delta));
            last = e.tick;
            body.push_back(e.status);
            if (e.status == 0xFF) body.push_back(e.metaType);
            if (e.status >= 0xF0) putVarLen(body, static_cast<std::uint32_t>(e.data.size()));
            body.insert(body.end(), e.data.begin(), e.data.end());
        }
        body.insert(body.end(), {0x00, 0xFF, 0x2F, 0x00});
        putBig(out, 0x4D54726Bu, 4);
        putBig(out, static_cast<std::uint32_t>(body.size()), 4);
        out.insert(out.end(), body.begin(), body.end());
    }
    return out;
}

} // namespace va::midi
