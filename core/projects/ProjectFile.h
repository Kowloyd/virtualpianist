#pragma once
/// \file ProjectFile.h  The .vaproj format: versioned JSON. See docs/architecture/PROJECT_FORMAT.md.
#include "core/common/Result.h"
#include "core/projects/Project.h"
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace va {

/// Upgrades a serialised document from version N to N + 1, where N is its position in the list + 1.
using ProjectMigration = std::function<Result<std::string>(const std::string& json)>;

inline constexpr int kProjectFormatVersion = 2;

/// The upgrades from every earlier format to the current one.
const std::vector<ProjectMigration>& builtInMigrations();

std::string serialiseProject(const Project& project);

/// Validates every field. Files from newer versions are refused rather than partly read.
/// `currentVersion` and `migrations` are parameters so the upgrade chain can be tested by itself.
Result<Project> parseProject(const std::string& json, int currentVersion = kProjectFormatVersion,
                             const std::vector<ProjectMigration>& migrations = builtInMigrations());

Status saveProject(const Project& project, const std::filesystem::path& path);
Result<Project> loadProject(const std::filesystem::path& path);

} // namespace va
