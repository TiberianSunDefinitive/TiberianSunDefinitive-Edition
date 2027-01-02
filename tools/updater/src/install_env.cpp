#include "install_env.h"
#include "manifest.h"
#include "path_safety.h"

#include <windows.h>
#include <tlhelp32.h>

#include <algorithm>
#include <unordered_set>

namespace tsde::updater::env {

namespace {

std::wstring StripRegRootPrefix(const std::string& reg_root_override) {
    std::wstring w = detail::Utf8ToWide(reg_root_override);
    while (!w.empty() && (w.front() == L'\\' || w.front() == L'/')) w.erase(w.begin());
    for (auto& c : w) {
        if (c == L'/') c = L'\\';
    }
    auto strip_ci = [&](std::wstring_view prefix) {
        if (w.size() >= prefix.size()) {
            bool match = true;
            for (size_t i = 0; i < prefix.size(); ++i) {
                if (towlower(w[i]) != towlower(prefix[i])) {
                    match = false;
                    break;
                }
            }
            if (match) w.erase(0, prefix.size());
        }
    };
    strip_ci(L"HKCU\\");
    strip_ci(L"HKEY_CURRENT_USER\\");
    while (!w.empty() && w.back() == L'\\') w.pop_back();
    return w;
}

bool ReadRegStringValue(HKEY hKey, const wchar_t* name, std::wstring& out) {
    DWORD type = 0;
    DWORD cb = 0;
    if (RegQueryValueExW(hKey, name, nullptr, &type, nullptr, &cb) != ERROR_SUCCESS) return false;
    if (type != REG_SZ && type != REG_EXPAND_SZ) return false;
    std::wstring buf(cb / sizeof(wchar_t) + 1, L'\0');
    if (RegQueryValueExW(hKey, name, nullptr, &type, reinterpret_cast<LPBYTE>(buf.data()), &cb) != ERROR_SUCCESS) {
        return false;
    }
    size_t len = wcsnlen(buf.c_str(), buf.size());
    buf.resize(len);
    out = std::move(buf);
    return true;
}

bool ProbeInnoKey(
    HKEY root_hkey,
    const std::wstring& subkey,
    REGSAM extra_sam,
    const std::wstring& norm_target,
    const std::string& hive_label,
    InnoRegMatch& out_match) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(root_hkey, subkey.c_str(), 0, KEY_READ | extra_sam, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    std::wstring loc;
    bool has_loc = ReadRegStringValue(hKey, L"InstallLocation", loc);
    if (!has_loc) {
        has_loc = ReadRegStringValue(hKey, L"Inno Setup: App Path", loc);
    }
    std::wstring disp_ver;
    ReadRegStringValue(hKey, L"DisplayVersion", disp_ver);
    RegCloseKey(hKey);

    if (!has_loc || loc.empty()) return false;
    std::wstring norm_loc = NormalizeWinDirPath(std::filesystem::path(loc));
    if (norm_loc != norm_target) return false;

    out_match.found = true;
    out_match.hive = hive_label;
    out_match.resolved_subkey = detail::WideToUtf8(subkey);
    out_match.display_version = detail::WideToUtf8(disp_ver);
    out_match.install_location = detail::WideToUtf8(loc);
    return true;
}

} // namespace

std::wstring NormalizeWinDirPath(const std::filesystem::path& p) {
    if (p.empty()) return {};
    std::wstring raw = p.wstring();
    std::vector<wchar_t> full_buf(32768);
    DWORD flen = GetFullPathNameW(raw.c_str(), static_cast<DWORD>(full_buf.size()), full_buf.data(), nullptr);
    std::wstring norm = (flen > 0 && flen < full_buf.size()) ? std::wstring(full_buf.data(), flen) : raw;

    std::vector<wchar_t> long_buf(32768);
    DWORD llen = GetLongPathNameW(norm.c_str(), long_buf.data(), static_cast<DWORD>(long_buf.size()));
    if (llen > 0 && llen < long_buf.size()) {
        norm.assign(long_buf.data(), llen);
    }

    // Strip \\?\ prefix if present.
    if (norm.rfind(L"\\\\?\\", 0) == 0) {
        norm.erase(0, 4);
    }
    for (auto& c : norm) {
        if (c == L'/') c = L'\\';
        else c = static_cast<wchar_t>(towlower(c));
    }
    while (norm.size() > 3 && norm.back() == L'\\') {
        norm.pop_back();
    }
    return norm;
}

InnoRegMatch DetectInnoRegistration(
    const std::filesystem::path& target_dir,
    const std::string& reg_root_override) {
    InnoRegMatch match{};
    const std::wstring norm_target = NormalizeWinDirPath(target_dir);
    if (norm_target.empty()) return match;

    if (!reg_root_override.empty()) {
        const std::wstring base = StripRegRootPrefix(reg_root_override);
        if (base.empty()) return match;
        // 1. Check isolated HKCU sub-branch
        if (ProbeInnoKey(HKEY_CURRENT_USER, base + L"\\HKCU\\" + kInnoAppIdSubkey, 0, norm_target, "HKCU", match)) {
            return match;
        }
        // 2. Check isolated HKLM sub-branch
        if (ProbeInnoKey(HKEY_CURRENT_USER, base + L"\\HKLM\\" + kInnoAppIdSubkey, 0, norm_target, "HKLM", match)) {
            return match;
        }
        // 3. Fallback: direct Uninstall subkey under reg_root_override
        if (ProbeInnoKey(HKEY_CURRENT_USER, base + L"\\" + kInnoAppIdSubkey, 0, norm_target, "HKCU", match)) {
            return match;
        }
        return match;
    }

    // Real system Inno Setup Uninstall keys: check HKCU first, then 64-bit HKLM.
    if (ProbeInnoKey(HKEY_CURRENT_USER, kInnoAppIdSubkey, KEY_WOW64_64KEY, norm_target, "HKCU", match)) {
        return match;
    }
    if (ProbeInnoKey(HKEY_LOCAL_MACHINE, kInnoAppIdSubkey, KEY_WOW64_64KEY, norm_target, "HKLM", match)) {
        return match;
    }
    return match;
}

Result SetInnoDisplayVersion(
    const std::string& hive,
    const std::string& resolved_subkey,
    const std::string& new_version,
    const std::string& reg_root_override) {
    if (resolved_subkey.empty()) {
        return Result::Error(StatusCode::InvalidArgs, "Empty Inno registry subkey");
    }
    HKEY root_hkey = HKEY_CURRENT_USER;
    REGSAM extra_sam = KEY_WOW64_64KEY;
    if (reg_root_override.empty()) {
        root_hkey = (hive == "HKLM") ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
    } else {
        // Never touch real HKLM when reg_root_override is active!
        root_hkey = HKEY_CURRENT_USER;
        extra_sam = 0;
    }

    std::wstring wsub = detail::Utf8ToWide(resolved_subkey);
    HKEY hKey = nullptr;
    LSTATUS st = RegOpenKeyExW(root_hkey, wsub.c_str(), 0, KEY_SET_VALUE | extra_sam, &hKey);
    if (st != ERROR_SUCCESS) {
        StatusCode code = (st == ERROR_ACCESS_DENIED) ? StatusCode::ElevationRequired : StatusCode::IoError;
        return Result::Error(code, "Failed to open Inno registry key for write (err=" + std::to_string(st) + ")");
    }

    std::wstring wver = detail::Utf8ToWide(new_version);
    st = RegSetValueExW(
        hKey,
        L"DisplayVersion",
        0,
        REG_SZ,
        reinterpret_cast<const BYTE*>(wver.c_str()),
        static_cast<DWORD>((wver.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);

    if (st != ERROR_SUCCESS) {
        return Result::Error(StatusCode::IoError, "RegSetValueExW(DisplayVersion) failed (err=" + std::to_string(st) + ")");
    }
    return Result::Ok();
}

Result GetInnoDisplayVersion(
    const std::string& hive,
    const std::string& resolved_subkey,
    const std::string& reg_root_override,
    std::string& out_version) {
    HKEY root_hkey = HKEY_CURRENT_USER;
    REGSAM extra_sam = KEY_WOW64_64KEY;
    if (reg_root_override.empty()) {
        root_hkey = (hive == "HKLM") ? HKEY_LOCAL_MACHINE : HKEY_CURRENT_USER;
    } else {
        root_hkey = HKEY_CURRENT_USER;
        extra_sam = 0;
    }
    std::wstring wsub = detail::Utf8ToWide(resolved_subkey);
    HKEY hKey = nullptr;
    LSTATUS st = RegOpenKeyExW(root_hkey, wsub.c_str(), 0, KEY_READ | extra_sam, &hKey);
    if (st != ERROR_SUCCESS) {
        return Result::Error(StatusCode::IoError, "Failed to open Inno registry key for read");
    }
    std::wstring wver;
    bool ok = ReadRegStringValue(hKey, L"DisplayVersion", wver);
    RegCloseKey(hKey);
    if (!ok) {
        return Result::Error(StatusCode::IoError, "DisplayVersion not found in Inno registry key");
    }
    out_version = detail::WideToUtf8(wver);
    return Result::Ok();
}

Result CheckFreeDiskSpace(const std::filesystem::path& target_dir, uint64_t required_bytes) {
    ULARGE_INTEGER avail{};
    if (!GetDiskFreeSpaceExW(target_dir.c_str(), &avail, nullptr, nullptr)) {
        return Result::Error(StatusCode::IoError, "GetDiskFreeSpaceExW failed for: " + target_dir.string());
    }
    if (avail.QuadPart < required_bytes) {
        return Result::Error(
            StatusCode::InsufficientSpace,
            "Insufficient free disk space on target volume (need " +
                std::to_string(required_bytes / (1024 * 1024)) + " MiB, available " +
                std::to_string(avail.QuadPart / (1024 * 1024)) + " MiB)");
    }
    return Result::Ok();
}

Result UpdateInstallFilesList(
    const std::filesystem::path& target_dir,
    const std::vector<std::string>& added_rel_paths,
    const std::vector<std::string>& deleted_rel_paths) {
    const std::filesystem::path list_path = target_dir / L"install-files.txt";
    std::error_code ec;
    if (!std::filesystem::exists(list_path, ec)) {
        return Result::Ok();
    }

    std::string raw;
    Result rr = manifest::ReadFileAll(list_path, raw);
    if (!rr.ok()) return rr;

    std::unordered_set<std::string> del_keys;
    for (const auto& d : deleted_rel_paths) {
        del_keys.insert(detail::NormalizeRelPathKey(d));
    }

    std::vector<std::string> lines;
    std::unordered_set<std::string> seen;
    size_t pos = 0;
    if (raw.size() >= 3 &&
        static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB &&
        static_cast<unsigned char>(raw[2]) == 0xBF) {
        pos = 3;
    }
    while (pos < raw.size()) {
        size_t eol = raw.find('\n', pos);
        std::string line = (eol == std::string::npos) ? raw.substr(pos) : raw.substr(pos, eol - pos);
        pos = (eol == std::string::npos) ? raw.size() : eol + 1;
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) {
            line.pop_back();
        }
        if (line.empty()) continue;
        std::string key = detail::NormalizeRelPathKey(line);
        if (del_keys.find(key) != del_keys.end()) continue;
        if (seen.insert(key).second) {
            std::replace(line.begin(), line.end(), '\\', '/');
            lines.push_back(std::move(line));
        }
    }

    for (const auto& add : added_rel_paths) {
        if (IsProtectedUserDataPath(add)) continue;
        std::string norm = add;
        std::replace(norm.begin(), norm.end(), '\\', '/');
        std::string key = detail::NormalizeRelPathKey(norm);
        if (seen.insert(key).second) {
            lines.push_back(std::move(norm));
        }
    }

    std::string out;
    out.reserve(raw.size() + 4096);
    for (const auto& l : lines) {
        out += l;
        out += "\r\n";
    }
    return manifest::WriteFileAtomic(list_path, out);
}

Result WaitForPidToExit(uint32_t pid, uint32_t timeout_ms) {
    if (pid == 0 || pid == GetCurrentProcessId()) return Result::Ok();
    HANDLE hProc = OpenProcess(SYNCHRONIZE, FALSE, pid);
    if (!hProc) {
        // Process already exited (or invalid handle).
        DWORD err = GetLastError();
        if (err == ERROR_INVALID_PARAMETER) return Result::Ok();
        // Wait briefly and poll snapshot if SYNCHRONIZE denied.
        DWORD waited = 0;
        while (waited < timeout_ms) {
            HANDLE hProbe = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
            if (!hProbe) return Result::Ok();
            DWORD exit_code = 0;
            bool running = GetExitCodeProcess(hProbe, &exit_code) && exit_code == STILL_ACTIVE;
            CloseHandle(hProbe);
            if (!running) return Result::Ok();
            Sleep(100);
            waited += 100;
        }
        return Result::Error(StatusCode::ProcessRunning,
                             "Timed out waiting for parent process PID " + std::to_string(pid) + " to exit");
    }
    DWORD wr = WaitForSingleObject(hProc, timeout_ms);
    CloseHandle(hProc);
    if (wr == WAIT_OBJECT_0) {
        // Brief settle delay for Windows handle teardown.
        Sleep(150);
        return Result::Ok();
    }
    return Result::Error(StatusCode::ProcessRunning,
                         "Timed out waiting for process PID " + std::to_string(pid) + " to exit");
}

Result MoveFileWithRetry(const std::filesystem::path& src, const std::filesystem::path& dst, bool replace_existing) {
    std::error_code ec;
    if (dst.has_parent_path()) {
        std::filesystem::create_directories(dst.parent_path(), ec);
    }
    DWORD flags = MOVEFILE_WRITE_THROUGH;
    if (replace_existing) flags |= MOVEFILE_REPLACE_EXISTING;

    DWORD last_err = 0;
    for (int attempt = 0; attempt < 12; ++attempt) {
        if (MoveFileExW(src.c_str(), dst.c_str(), flags)) {
            return Result::Ok();
        }
        last_err = GetLastError();
        // Clear read-only attribute on destination if blocking overwrite.
        if (last_err == ERROR_ACCESS_DENIED && replace_existing) {
            DWORD attrs = GetFileAttributesW(dst.c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY)) {
                SetFileAttributesW(dst.c_str(), attrs & ~FILE_ATTRIBUTE_READONLY);
            }
        }
        if (last_err != ERROR_SHARING_VIOLATION && last_err != ERROR_ACCESS_DENIED && last_err != ERROR_LOCK_VIOLATION) {
            break;
        }
        Sleep(static_cast<DWORD>(std::min(400, 50 * (attempt + 1))));
    }
    return Result::Error(
        StatusCode::IoError,
        "Failed to move '" + src.string() + "' -> '" + dst.string() + "' (err=" + std::to_string(last_err) + ")");
}

Result CopyFileWithRetry(const std::filesystem::path& src, const std::filesystem::path& dst) {
    std::error_code ec;
    if (dst.has_parent_path()) {
        std::filesystem::create_directories(dst.parent_path(), ec);
    }
    DWORD last_err = 0;
    for (int attempt = 0; attempt < 12; ++attempt) {
        if (CopyFileW(src.c_str(), dst.c_str(), FALSE)) {
            return Result::Ok();
        }
        last_err = GetLastError();
        if (last_err == ERROR_ACCESS_DENIED) {
            DWORD attrs = GetFileAttributesW(dst.c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY)) {
                SetFileAttributesW(dst.c_str(), attrs & ~FILE_ATTRIBUTE_READONLY);
            }
        }
        if (last_err != ERROR_SHARING_VIOLATION && last_err != ERROR_ACCESS_DENIED && last_err != ERROR_LOCK_VIOLATION) {
            break;
        }
        Sleep(static_cast<DWORD>(std::min(400, 50 * (attempt + 1))));
    }
    return Result::Error(
        StatusCode::IoError,
        "Failed to copy '" + src.string() + "' -> '" + dst.string() + "' (err=" + std::to_string(last_err) + ")");
}

Result DeleteFileWithRetry(const std::filesystem::path& p) {
    DWORD last_err = 0;
    for (int attempt = 0; attempt < 12; ++attempt) {
        if (DeleteFileW(p.c_str())) {
            return Result::Ok();
        }
        last_err = GetLastError();
        if (last_err == ERROR_FILE_NOT_FOUND || last_err == ERROR_PATH_NOT_FOUND) {
            return Result::Ok();
        }
        if (last_err == ERROR_ACCESS_DENIED) {
            DWORD attrs = GetFileAttributesW(p.c_str());
            if (attrs != INVALID_FILE_ATTRIBUTES && (attrs & FILE_ATTRIBUTE_READONLY)) {
                SetFileAttributesW(p.c_str(), attrs & ~FILE_ATTRIBUTE_READONLY);
            }
        }
        if (last_err != ERROR_SHARING_VIOLATION && last_err != ERROR_ACCESS_DENIED && last_err != ERROR_LOCK_VIOLATION) {
            break;
        }
        Sleep(static_cast<DWORD>(std::min(400, 50 * (attempt + 1))));
    }
    return Result::Error(
        StatusCode::IoError,
        "Failed to delete '" + p.string() + "' (err=" + std::to_string(last_err) + ")");
}

std::wstring QuoteWindowsArg(std::wstring_view arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring_view::npos) {
        return std::wstring(arg);
    }
    std::wstring out;
    out.push_back(L'"');
    for (auto it = arg.begin();; ++it) {
        size_t backslashes = 0;
        while (it != arg.end() && *it == L'\\') {
            ++it;
            ++backslashes;
        }
        if (it == arg.end()) {
            out.append(backslashes * 2, L'\\');
            break;
        }
        if (*it == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
        } else {
            out.append(backslashes, L'\\');
            out.push_back(*it);
        }
    }
    out.push_back(L'"');
    return out;
}

} // namespace tsde::updater::env

namespace tsde::updater {

Result CheckRunningProcessesInDirectory(
    const std::filesystem::path& target_dir,
    uint32_t ignore_pid,
    std::vector<std::string>& out_running) {
    out_running.clear();
    std::wstring norm_dir = env::NormalizeWinDirPath(target_dir);
    if (norm_dir.empty()) {
        return Result::Error(StatusCode::IoError, "Invalid target directory");
    }
    if (norm_dir.back() != L'\\') norm_dir.push_back(L'\\');

    const DWORD self_pid = GetCurrentProcessId();
    const std::wstring self_runner = norm_dir + L".opents-update\\tsde-updater.runner.exe";

    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "CreateToolhelp32Snapshot failed");
    }

    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (pe.th32ProcessID == 0 || pe.th32ProcessID == self_pid || pe.th32ProcessID == ignore_pid) {
                continue;
            }
            HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
            if (!hProc) continue;

            std::vector<wchar_t> path_buf(32768);
            DWORD path_len = static_cast<DWORD>(path_buf.size());
            BOOL ok = QueryFullProcessImageNameW(hProc, 0, path_buf.data(), &path_len);
            CloseHandle(hProc);
            if (!ok || path_len == 0) continue;

            std::wstring exe_norm = env::NormalizeWinDirPath(std::filesystem::path(std::wstring(path_buf.data(), path_len)));
            if (exe_norm == self_runner) continue;

            if (exe_norm.size() > norm_dir.size() && exe_norm.compare(0, norm_dir.size(), norm_dir) == 0) {
                std::wstring rel = exe_norm.substr(norm_dir.size());
                out_running.push_back(detail::WideToUtf8(rel) + " (PID " + std::to_string(pe.th32ProcessID) + ")");
            }
        } while (Process32NextW(snap, &pe));
    }

    CloseHandle(snap);

    if (!out_running.empty()) {
        return Result::Error(
            StatusCode::ProcessRunning,
            "Cannot update while executables inside the install folder are still running",
            out_running);
    }
    return Result::Ok();
}

bool IsCurrentProcessElevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_ELEVATION elev{};
    DWORD cb = 0;
    bool elevated = false;
    if (GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &cb)) {
        elevated = (elev.TokenIsElevated != 0);
    }
    CloseHandle(token);
    return elevated;
}

bool RequiresElevationForTarget(
    const std::filesystem::path& target_dir,
    const InstallState& state,
    const std::string& reg_root_override) {
    // Probe write access in target_dir by creating and deleting a temporary probe file.
    const std::filesystem::path probe =
        target_dir / (L".opents-write-probe-" + std::to_wstring(GetCurrentProcessId()) + L".tmp");
    HANDLE h = CreateFileW(
        probe.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        DWORD err = GetLastError();
        if (err == ERROR_ACCESS_DENIED) return true;
    } else {
        CloseHandle(h);
    }

    // If real HKLM Inno registration matched (no reg_root_override), probe KEY_SET_VALUE on HKLM.
    if (reg_root_override.empty() && state.has_inno_registration && state.inno_reg_hive == "HKLM") {
        std::wstring wsub = detail::Utf8ToWide(state.inno_reg_subkey);
        HKEY hKey = nullptr;
        LSTATUS st = RegOpenKeyExW(HKEY_LOCAL_MACHINE, wsub.c_str(), 0, KEY_SET_VALUE | KEY_WOW64_64KEY, &hKey);
        if (st == ERROR_ACCESS_DENIED) {
            return true;
        }
        if (st == ERROR_SUCCESS) {
            RegCloseKey(hKey);
        }
    }
    return false;
}

} // namespace tsde::updater
