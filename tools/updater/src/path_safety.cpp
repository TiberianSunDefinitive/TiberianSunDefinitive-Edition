#include "path_safety.h"

#include <windows.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <unordered_set>

namespace tsde::updater {

namespace {

bool IsReservedWindowsName(std::string_view seg) {
    // Strip extension if present (e.g. "NUL.txt" is reserved on Windows).
    if (size_t dot = seg.find('.'); dot != std::string_view::npos) {
        seg = seg.substr(0, dot);
    }
    std::string upper;
    upper.reserve(seg.size());
    for (unsigned char c : seg) upper.push_back(static_cast<char>(std::toupper(c)));

    static constexpr std::array<std::string_view, 22> kReserved = {
        "CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9",
    };
    return std::find(kReserved.begin(), kReserved.end(), upper) != kReserved.end();
}

bool HasPrefixIgnoreCase(std::string_view s, std::string_view prefix) {
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

bool EqualsIgnoreCase(std::string_view a, std::string_view b) {
    return a.size() == b.size() && HasPrefixIgnoreCase(a, b);
}

bool EndsWithIgnoreCase(std::string_view s, std::string_view suffix) {
    if (s.size() < suffix.size()) return false;
    return EqualsIgnoreCase(s.substr(s.size() - suffix.size()), suffix);
}

} // namespace

bool IsValidRelativePatchPath(std::string_view path, std::string* out_reason) {
    auto fail = [&](const char* msg) {
        if (out_reason) *out_reason = msg;
        return false;
    };

    if (path.empty()) return fail("Path is empty");
    if (path.size() > 240) return fail("Path exceeds safe length");
    if (path.front() == '/' || path.front() == '\\') return fail("Absolute/leading slash path rejected");
    if (path.back() == '/' || path.back() == '\\') return fail("Trailing slash path rejected");
    if (path.size() >= 2 && path[1] == ':') return fail("Drive-qualified path rejected");
    if (path.rfind("\\\\", 0) == 0 || path.rfind("//", 0) == 0) return fail("UNC path rejected");

    for (unsigned char c : path) {
        if (c < 0x20 || c == '<' || c == '>' || c == ':' || c == '"' || c == '|' || c == '?' || c == '*') {
            return fail("Path contains illegal Windows/control/ADS character");
        }
        if (c == '\\') {
            return fail("Backslash not allowed in canonical patch path (use '/')");
        }
    }

    size_t pos = 0;
    while (pos < path.size()) {
        size_t slash = path.find('/', pos);
        std::string_view seg = (slash == std::string_view::npos) ? path.substr(pos) : path.substr(pos, slash - pos);
        if (seg.empty()) return fail("Empty path segment ('//')");
        if (seg == "." || seg == "..") return fail("Path traversal segment ('.' or '..') rejected");
        if (seg.back() == ' ' || seg.back() == '.') return fail("Path segment ends with space or dot");
        if (IsReservedWindowsName(seg)) return fail("Windows reserved device name rejected");
        if (slash == std::string_view::npos) break;
        pos = slash + 1;
    }

    return true;
}

bool IsProtectedUserDataPath(std::string_view rel_path) {
    const std::string norm = detail::NormalizeRelPathKey(rel_path);
    if (norm.empty()) return true;

    // Protected directories (never overwritten or deleted by updates)
    static constexpr std::array<std::string_view, 11> kProtectedDirs = {
        "profiles/",
        "saved games/",
        "saved/",
        "maps/custom/",
        "maps/favorites/",
        "discord/profiles/",
        "cache/",
        "rmcache/",
        "debug/",
        "exceptions/",
        ".opents-update/",
    };
    for (auto dir : kProtectedDirs) {
        if (norm.rfind(dir, 0) == 0 || norm == dir.substr(0, dir.size() - 1)) {
            return true;
        }
    }

    // Protected exact files at install root
    static constexpr std::array<std::string_view, 9> kProtectedFiles = {
        "sun.ini",
        "opents.ini",
        "hallfame.dat",
        "discord_auth.ini",
        "install-files.txt",
        "uninstall.ps1",
        "unins000.exe",
        "unins000.dat",
        "unins000.msg",
    };
    for (auto f : kProtectedFiles) {
        if (norm == f) return true;
    }

    // Protected filename prefixes at root (LASTGAME.*, RandMap.*, WDTHist.ini*, unins*.exe/dat)
    if (norm.find('/') == std::string::npos) {
        if (norm.rfind("lastgame.", 0) == 0 ||
            norm.rfind("randmap.", 0) == 0 ||
            norm.rfind("wdthist.ini", 0) == 0 ||
            norm.rfind("unins00", 0) == 0) {
            return true;
        }
    }

    return false;
}

namespace detail {

bool IsReparsePointPath(const std::filesystem::path& p) {
    DWORD attrs = GetFileAttributesW(p.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES) {
        return false; // Does not exist yet
    }
    return (attrs & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
}

Result ValidateTargetDirNotReparse(const std::filesystem::path& target_dir) {
    std::error_code ec;
    if (!std::filesystem::exists(target_dir, ec)) {
        return Result::Error(StatusCode::IoError, "Target directory does not exist: " + target_dir.string());
    }
    if (IsReparsePointPath(target_dir)) {
        return Result::Error(StatusCode::SafetyConflict,
                             "Target directory is an NTFS reparse point/junction/symlink: " + target_dir.string());
    }
    return Result::Ok();
}

Result ValidateNoReparsePoints(const std::filesystem::path& target_dir, std::string_view rel_path) {
    Result base_ok = ValidateTargetDirNotReparse(target_dir);
    if (!base_ok.ok()) return base_ok;

    std::filesystem::path cur = target_dir;
    size_t pos = 0;
    while (pos < rel_path.size()) {
        size_t slash = rel_path.find('/', pos);
        std::string_view seg = (slash == std::string_view::npos) ? rel_path.substr(pos) : rel_path.substr(pos, slash - pos);
        cur /= Utf8ToWide(seg);
        if (IsReparsePointPath(cur)) {
            return Result::Error(StatusCode::SafetyConflict,
                                 "NTFS reparse point/junction detected at target path: " + std::string(rel_path));
        }
        if (slash == std::string_view::npos) break;
        pos = slash + 1;
    }
    return Result::Ok();
}

Result ResolveSafeTargetPath(
    const std::filesystem::path& target_dir,
    std::string_view rel_path,
    std::filesystem::path& out_full_path) {
    std::string reason;
    if (!IsValidRelativePatchPath(rel_path, &reason)) {
        return Result::Error(StatusCode::SafetyConflict,
                             "Unsafe path '" + std::string(rel_path) + "': " + reason);
    }
    Result rep = ValidateNoReparsePoints(target_dir, rel_path);
    if (!rep.ok()) return rep;

    std::filesystem::path joined = target_dir;
    size_t pos = 0;
    while (pos < rel_path.size()) {
        size_t slash = rel_path.find('/', pos);
        std::string_view seg = (slash == std::string_view::npos) ? rel_path.substr(pos) : rel_path.substr(pos, slash - pos);
        joined /= Utf8ToWide(seg);
        if (slash == std::string_view::npos) break;
        pos = slash + 1;
    }
    out_full_path = std::move(joined);
    return Result::Ok();
}

Result CheckShadowingConflicts(
    const std::filesystem::path& target_dir,
    const PatchManifest& manifest,
    const InstallState& state,
    std::vector<std::string>& out_conflicts) {
    out_conflicts.clear();

    // Build known tracked paths (from target manifest + existing install state in delta_only mode).
    std::unordered_set<std::string> manifest_paths;
    manifest_paths.reserve(manifest.files.size() + 16);
    for (const auto& f : manifest.files) {
        manifest_paths.insert(NormalizeRelPathKey(f.path));
    }
    std::unordered_set<std::string> known_paths = manifest_paths;
    if (manifest.manifest_kind == "delta_only") {
        for (const auto& kv : state.managed_hashes) {
            known_paths.insert(NormalizeRelPathKey(kv.first));
        }
    }
    // Deletions that are about to be removed shouldn't be treated as permanent shadows if they're being deleted cleanly,
    // wait: if a stray file isn't in deletions or manifest, it's a shadow.
    std::unordered_set<std::string> deletion_paths;
    for (const auto& d : manifest.deletions) {
        deletion_paths.insert(NormalizeRelPathKey(d.path));
    }

    // 1. Check built-in SUNFIRST.MIX loose-file shadows whenever SUNFIRST.MIX is in the manifest or installed.
    auto check_loose_list = [&](std::string_view archive_name, const std::vector<std::string>& loose_list) {
        const std::string arch_key = NormalizeRelPathKey(archive_name);
        std::error_code arch_ec;
        const bool arch_present = std::filesystem::exists(target_dir / Utf8ToWide(archive_name), arch_ec);
        if (manifest_paths.find(arch_key) == manifest_paths.end() && !arch_present) {
            return;
        }
        for (const auto& loose : loose_list) {
            const std::string lk = NormalizeRelPathKey(loose);
            if (manifest_paths.find(lk) != manifest_paths.end()) continue;
            if (deletion_paths.find(lk) != deletion_paths.end()) continue;
            std::filesystem::path full;
            if (!ResolveSafeTargetPath(target_dir, loose, full).ok()) continue;
            std::error_code ec;
            if (std::filesystem::exists(full, ec) && std::filesystem::is_regular_file(full, ec)) {
                out_conflicts.push_back(loose + " (shadows updated archive " + std::string(archive_name) + ")");
            }
        }
    };

    static const std::vector<std::string> kSunfirstShadows = {
        "art.ini",
        "MAPSEL01.INI",
        "THEME01.INI",
        "WDTChoice.ini",
        "CNCNET.INI",
        "TACITUS.INI",
        "NOD1A.MAP",
        "NOD5A.MAP",
    };
    check_loose_list("SUNFIRST.MIX", kSunfirstShadows);

    // 2. Check manifest-declared shadow_checks[].
    for (const auto& sc : manifest.shadow_checks) {
        check_loose_list(sc.updated_archive, sc.loose_paths);
    }

    // 3. Check for unknown stray .hdp / .hdg / .matp / .depm shards in managed asset directories.
    // These shards override merged packs when left loose.
    // Note: HD/Terrain/BAD/* is full-only (excluded from public/public-overlay manifests), so ignore
    // that subtree when applying public/public-overlay manifests onto a full install.
    const bool is_public_channel =
        (manifest.channel == "public" || manifest.channel == "public-overlay");

    auto scan_shard_dir = [&](const std::string& rel_dir) {
        std::filesystem::path dir = target_dir / Utf8ToWide(rel_dir);
        std::error_code ec;
        if (!std::filesystem::exists(dir, ec) || !std::filesystem::is_directory(dir, ec)) return;
        if (IsReparsePointPath(dir)) return;

        auto opts = std::filesystem::directory_options::skip_permission_denied;
        for (auto it = std::filesystem::recursive_directory_iterator(dir, opts, ec);
             !ec && it != std::filesystem::recursive_directory_iterator();
             it.increment(ec)) {
            if (IsReparsePointPath(it->path())) {
                it.disable_recursion_pending();
                continue;
            }
            std::string rel = WideToUtf8(std::filesystem::relative(it->path(), target_dir, ec).wstring());
            if (ec) continue;
            std::replace(rel.begin(), rel.end(), '\\', '/');
            const std::string key = NormalizeRelPathKey(rel);

            if (is_public_channel && (key == "hd/terrain/bad" || key.rfind("hd/terrain/bad/", 0) == 0)) {
                if (it->is_directory(ec)) {
                    it.disable_recursion_pending();
                }
                continue;
            }
            if (!it->is_regular_file(ec)) continue;

            if (EndsWithIgnoreCase(rel, ".hdp") ||
                EndsWithIgnoreCase(rel, ".hdg") ||
                EndsWithIgnoreCase(rel, ".matp") ||
                EndsWithIgnoreCase(rel, ".depm")) {
                if (known_paths.find(key) == known_paths.end() &&
                    deletion_paths.find(key) == deletion_paths.end()) {
                    out_conflicts.push_back(rel + " (unknown loose shard shadowing merged game packs)");
                }
            }
        }
    };

    scan_shard_dir("HD/Terrain");
    scan_shard_dir("MatMaps");
    scan_shard_dir("DepthMaps");

    // Also check root-level stray .hdp/.hdg/.matp/.depm
    {
        std::error_code ec;
        for (const auto& entry : std::filesystem::directory_iterator(target_dir, ec)) {
            if (ec) break;
            if (IsReparsePointPath(entry.path())) continue;
            if (!entry.is_regular_file(ec)) continue;
            std::string name = WideToUtf8(entry.path().filename().wstring());
            if (EndsWithIgnoreCase(name, ".hdp") ||
                EndsWithIgnoreCase(name, ".hdg") ||
                EndsWithIgnoreCase(name, ".matp") ||
                EndsWithIgnoreCase(name, ".depm")) {
                const std::string key = NormalizeRelPathKey(name);
                if (known_paths.find(key) == known_paths.end() &&
                    deletion_paths.find(key) == deletion_paths.end()) {
                    out_conflicts.push_back(name + " (unknown loose shard shadowing merged game packs)");
                }
            }
        }
    }

    // Deduplicate conflicts preserving order.
    std::vector<std::string> dedup;
    std::unordered_set<std::string> seen;
    for (const auto& c : out_conflicts) {
        if (seen.insert(c).second) dedup.push_back(c);
    }
    out_conflicts = std::move(dedup);

    if (!out_conflicts.empty()) {
        return Result::Error(
            StatusCode::SafetyConflict,
            "Stray shadowing file(s) detected that would override updated archives/packs",
            out_conflicts);
    }
    return Result::Ok();
}

bool GetLicenceMirrorRelPath(std::string_view rel_path, std::string& out_mirror_rel) {
    if (EqualsIgnoreCase(rel_path, "LICENSE.md")) {
        out_mirror_rel = "Licences/LICENSE.md";
        return true;
    }
    if (EqualsIgnoreCase(rel_path, "NOTICE.md")) {
        out_mirror_rel = "Licences/NOTICE.md";
        return true;
    }
    if (EqualsIgnoreCase(rel_path, "THIRD_PARTY_NOTICES.md")) {
        out_mirror_rel = "Licences/THIRD_PARTY_NOTICES.md";
        return true;
    }
    constexpr std::string_view kPrefix = "OpenTS_THIRD_PARTY_LICENSES/";
    if (HasPrefixIgnoreCase(rel_path, kPrefix) && rel_path.size() > kPrefix.size()) {
        out_mirror_rel = "Licences/thirdparty/" + std::string(rel_path.substr(kPrefix.size()));
        return true;
    }
    return false;
}

uint32_t ClassifyEntryFlags(std::string_view rel_path) {
    uint32_t flags = 0;
    if (EndsWithIgnoreCase(rel_path, ".exe") || EndsWithIgnoreCase(rel_path, ".dll")) {
        flags |= kEntryFlagExecutable;
    }
    if (EqualsIgnoreCase(rel_path, "TSDE-Updater.exe")) {
        flags |= kEntryFlagSelfUpdater;
    }
    std::string dummy;
    if (GetLicenceMirrorRelPath(rel_path, dummy)) {
        flags |= kEntryFlagLicence;
    }
    return flags;
}

} // namespace detail

} // namespace tsde::updater
