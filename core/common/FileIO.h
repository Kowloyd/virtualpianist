#pragma once
/// \file FileIO.h  Whole-file reads and crash-safe writes. Never call on the audio thread.
#include "core/common/Result.h"
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace va {

/// The path as UTF-8 text on every platform. path::string() depends on the Windows code page and can throw.
std::string pathText(const std::filesystem::path& path);

/// Reads a whole file. Fails for files larger than `maxBytes`.
Result<std::vector<std::uint8_t>> readFile(const std::filesystem::path& path,
                                           std::uintmax_t maxBytes = 512u * 1024u * 1024u);

/// Writes to a temporary sibling file and renames it over `path`, so an interrupted
/// save leaves the previous file intact.
Status writeFileAtomically(const std::filesystem::path& path, const void* data, std::size_t size);

} // namespace va
