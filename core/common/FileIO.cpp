#include "core/common/FileIO.h"
#include <fstream>
#include <system_error>
#if defined(__unix__) || defined(__APPLE__)
#include <fcntl.h>
#include <unistd.h>
#endif

namespace va {
namespace fs = std::filesystem;

std::string pathText(const fs::path& path) {
    const auto text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

Result<std::vector<std::uint8_t>> readFile(const fs::path& path, std::uintmax_t maxBytes) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) return Error{"Not a readable file: " + pathText(path)};
    const auto size = fs::file_size(path, ec);
    if (ec) return Error{"Cannot read file size: " + pathText(path)};
    if (size > maxBytes) return Error{"File is too large: " + pathText(path)};
    std::ifstream in(path, std::ios::binary);
    if (!in) return Error{"Cannot open file: " + pathText(path)};
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (size > 0 && !in.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(size)))
        return Error{"Cannot read file: " + pathText(path)};
    return bytes;
}

Status writeFileAtomically(const fs::path& path, const void* data, std::size_t size) {
    fs::path temp = path;
    temp += ".tmp";
    std::error_code ec;
    {
        std::ofstream out(temp, std::ios::binary | std::ios::trunc);
        if (!out) return Error{"Cannot write to: " + pathText(path)};
        out.write(static_cast<const char*>(data), static_cast<std::streamsize>(size));
        out.flush();
        if (!out) {
            out.close();
            fs::remove(temp, ec);
            return Error{"Writing failed (disk full?): " + pathText(path)};
        }
    }
#if defined(__unix__) || defined(__APPLE__)
    // Make sure the content is on disk before the rename makes it visible.
    if (const int fd = ::open(temp.c_str(), O_RDONLY); fd >= 0) {
        ::fsync(fd);
        ::close(fd);
    }
#endif
    fs::rename(temp, path, ec);
    if (ec) {
        const auto message = ec.message();
        fs::remove(temp, ec);
        return Error{"Cannot replace " + pathText(path) + ": " + message};
    }
    return okStatus();
}

} // namespace va
