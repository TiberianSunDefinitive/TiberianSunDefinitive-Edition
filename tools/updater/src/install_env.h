#pragma once

#include "updater/updater_core.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace tsde::updater::env {

inline constexpr wchar_t kInnoAppIdSubkey[] =
    L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\{7B1E5C52-3A64-4C0D-9E57-5D2F0A9C1D26}_is1";

struct InnoRegMatch {
    bool found = false;
    std::string hive;            // "HKCU" or "HKLM"
    std::string resolved_subkey; // Full subkey under HKCU (when override) or under hive (when real)
    std::string display_version;
    std::string install_location;
};

// Detects Inno Setup registration matching target_dir's normalized path in both HKCU and 64-bit HKLM
// (or under HKCU\<reg_root_override> when reg_root_override is non-empty).
InnoRegMatch DetectInnoRegistration(
    const std::filesystem::path& target_dir,
    const std::string& reg_root_override);

// Updates Inno Setup DisplayVersion in registry (respecting reg_root_override; never touches real keys when override set).
Result SetInnoDisplayVersion(
    const std::string& hive,
    const std::string& resolved_subkey,
    const std::string& new_version,
    const std::string& reg_root_override);

// Reads Inno Setup DisplayVersion from registry (primarily for verification/tests).
Result GetInnoDisplayVersion(
    const std::string& hive,
    const std::string& resolved_subkey,
    const std::string& reg_root_override,
    std::string& out_version);

// Checks free disk space on the volume containing target_dir.
Result CheckFreeDiskSpace(const std::filesystem::path& target_dir, uint64_t required_bytes);

// Transactionally updates install-files.txt (for install.ps1 installs).
Result UpdateInstallFilesList(
    const std::filesystem::path& target_dir,
    const std::vector<std::string>& added_rel_paths,
    const std::vector<std::string>& deleted_rel_paths);

// Waits for a given PID to exit (used for Game.exe -> TSDE-Updater.exe handoff).
Result WaitForPidToExit(uint32_t pid, uint32_t timeout_ms);

// Bounded retry move/delete helpers resilient to Windows Defender ERROR_SHARING_VIOLATION.
Result MoveFileWithRetry(const std::filesystem::path& src, const std::filesystem::path& dst, bool replace_existing);
Result CopyFileWithRetry(const std::filesystem::path& src, const std::filesystem::path& dst);
Result DeleteFileWithRetry(const std::filesystem::path& p);

// Windows CreateProcess command-line argument quoting helper.
std::wstring QuoteWindowsArg(std::wstring_view arg);

// Normalizes a Windows directory path for case-insensitive comparison (resolved full/long path, no trailing backslash).
std::wstring NormalizeWinDirPath(const std::filesystem::path& p);

} // namespace tsde::updater::env
