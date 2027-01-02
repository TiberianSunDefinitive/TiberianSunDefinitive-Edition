#pragma once

#include "updater/updater_core.h"

#include <filesystem>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace tsde::updater::detail {

std::wstring Utf8ToWide(std::string_view s);
std::string WideToUtf8(std::wstring_view w);
std::string ToLowerAscii(std::string_view s);
std::string NormalizeRelPathKey(std::string_view s);
std::string CurrentUtcIso8601();

// Checks whether a filesystem path (or any prefix component from base_dir down to path) is an NTFS reparse point/junction/symlink.
bool IsReparsePointPath(const std::filesystem::path& p);
Result ValidateNoReparsePoints(const std::filesystem::path& target_dir, std::string_view rel_path);
Result ValidateTargetDirNotReparse(const std::filesystem::path& target_dir);

// Joins a validated relative patch path onto target_dir and verifies no escape or reparse point.
Result ResolveSafeTargetPath(
    const std::filesystem::path& target_dir,
    std::string_view rel_path,
    std::filesystem::path& out_full_path);

// Checks for stray loose files shadowing updated project archives or unknown .hdp/.hdg/.matp/.depm shards.
Result CheckShadowingConflicts(
    const std::filesystem::path& target_dir,
    const PatchManifest& manifest,
    const InstallState& state,
    std::vector<std::string>& out_conflicts);

// Licence mirror path helper for Inno Setup installs:
// LICENSE.md / NOTICE.md / THIRD_PARTY_NOTICES.md -> Licences/<name>
// OpenTS_THIRD_PARTY_LICENSES/<name>              -> Licences/thirdparty/<name>
bool GetLicenceMirrorRelPath(std::string_view rel_path, std::string& out_mirror_rel);

// Classifies flags for a relative path when packing manifests.
uint32_t ClassifyEntryFlags(std::string_view rel_path);

} // namespace tsde::updater::detail
