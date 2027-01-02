#include "updater/updater_core.h"

#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <vector>

namespace tsde::updater {

const char* StageToString(Stage stage) noexcept {
    switch (stage) {
        case Stage::Idle: return "idle";
        case Stage::CheckingFeed: return "checking_feed";
        case Stage::FetchingManifest: return "fetching_manifest";
        case Stage::ScanningLocal: return "scanning_local";
        case Stage::Planning: return "planning";
        case Stage::Downloading: return "downloading";
        case Stage::Verifying: return "verifying";
        case Stage::CheckingSafety: return "checking_safety";
        case Stage::BackingUp: return "backing_up";
        case Stage::Committing: return "committing";
        case Stage::Finalizing: return "finalizing";
        case Stage::RollingBack: return "rolling_back";
        case Stage::Completed: return "completed";
        case Stage::Failed: return "failed";
        case Stage::Cancelled: return "cancelled";
    }
    return "unknown";
}

namespace {

struct ParsedReleaseId {
    std::vector<uint64_t> nums;
    std::string letter_suffix; // e.g., "a", "b" in "26.12.21a"
    std::string prerelease;    // e.g., "beta1" in "26.12.22-beta1"
};

ParsedReleaseId ParseReleaseId(std::string_view sv) {
    ParsedReleaseId p;
    // Strip leading 'v' or 'V' if present.
    if (!sv.empty() && (sv.front() == 'v' || sv.front() == 'V')) {
        sv.remove_prefix(1);
    }
    // Split off optional -prerelease (and ignore +build metadata).
    if (size_t plus = sv.find('+'); plus != std::string_view::npos) {
        sv = sv.substr(0, plus);
    }
    if (size_t dash = sv.find('-'); dash != std::string_view::npos) {
        p.prerelease = std::string(sv.substr(dash + 1));
        sv = sv.substr(0, dash);
    }

    size_t pos = 0;
    while (pos < sv.size()) {
        size_t dot = sv.find('.', pos);
        std::string_view seg = (dot == std::string_view::npos) ? sv.substr(pos) : sv.substr(pos, dot - pos);
        uint64_t val = 0;
        size_t i = 0;
        while (i < seg.size() && std::isdigit(static_cast<unsigned char>(seg[i]))) {
            val = val * 10 + static_cast<uint64_t>(seg[i] - '0');
            ++i;
        }
        p.nums.push_back(val);
        if (i < seg.size()) {
            // Trailing alphabetic patch suffix (e.g. "21a" -> num=21, suffix="a").
            for (; i < seg.size(); ++i) {
                p.letter_suffix.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(seg[i]))));
            }
        }
        if (dot == std::string_view::npos) break;
        pos = dot + 1;
    }
    return p;
}

int ComparePrerelease(std::string_view a, std::string_view b) {
    // Empty prerelease sorts HIGHER than any non-empty prerelease (SemVer).
    if (a.empty() && b.empty()) return 0;
    if (a.empty()) return 1;
    if (b.empty()) return -1;

    size_t pa = 0;
    size_t pb = 0;
    while (pa < a.size() || pb < b.size()) {
        if (pa >= a.size()) return -1;
        if (pb >= b.size()) return 1;
        size_t da = a.find('.', pa);
        size_t db = b.find('.', pb);
        std::string_view sa = (da == std::string_view::npos) ? a.substr(pa) : a.substr(pa, da - pa);
        std::string_view sb = (db == std::string_view::npos) ? b.substr(pb) : b.substr(pb, db - pb);

        bool na = !sa.empty() && std::all_of(sa.begin(), sa.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
        bool nb = !sb.empty() && std::all_of(sb.begin(), sb.end(), [](unsigned char c) { return std::isdigit(c) != 0; });
        if (na && nb) {
            uint64_t va = 0, vb = 0;
            for (char c : sa) va = va * 10 + static_cast<uint64_t>(c - '0');
            for (char c : sb) vb = vb * 10 + static_cast<uint64_t>(c - '0');
            if (va != vb) return va < vb ? -1 : 1;
        } else if (na != nb) {
            return na ? -1 : 1;
        } else {
            int cmp = sa.compare(sb);
            if (cmp != 0) return cmp < 0 ? -1 : 1;
        }
        pa = (da == std::string_view::npos) ? a.size() : da + 1;
        pb = (db == std::string_view::npos) ? b.size() : db + 1;
    }
    return 0;
}

} // namespace

int CompareReleaseId(std::string_view a, std::string_view b) noexcept {
    const ParsedReleaseId pa = ParseReleaseId(a);
    const ParsedReleaseId pb = ParseReleaseId(b);

    const size_t n = std::max(pa.nums.size(), pb.nums.size());
    for (size_t i = 0; i < n; ++i) {
        const uint64_t va = i < pa.nums.size() ? pa.nums[i] : 0;
        const uint64_t vb = i < pb.nums.size() ? pb.nums[i] : 0;
        if (va != vb) return va < vb ? -1 : 1;
    }
    if (pa.letter_suffix != pb.letter_suffix) {
        if (pa.letter_suffix.size() != pb.letter_suffix.size()) {
            return pa.letter_suffix.size() < pb.letter_suffix.size() ? -1 : 1;
        }
        return pa.letter_suffix < pb.letter_suffix ? -1 : 1;
    }
    return ComparePrerelease(pa.prerelease, pb.prerelease);
}

namespace detail {

std::wstring Utf8ToWide(std::string_view s) {
    if (s.empty()) return {};
    int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (needed <= 0) return {};
    std::wstring w(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), w.data(), needed);
    return w;
}

std::string WideToUtf8(std::wstring_view w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string s(static_cast<size_t>(needed), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(), needed, nullptr, nullptr);
    return s;
}

std::string ToLowerAscii(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        out.push_back(static_cast<char>(std::tolower(c)));
    }
    return out;
}

std::string NormalizeRelPathKey(std::string_view s) {
    std::string out;
    out.reserve(s.size());
    for (unsigned char c : s) {
        if (c == '\\') out.push_back('/');
        else out.push_back(static_cast<char>(std::tolower(c)));
    }
    while (!out.empty() && out.front() == '/') out.erase(out.begin());
    return out;
}

std::string CurrentUtcIso8601() {
    SYSTEMTIME st{};
    GetSystemTime(&st);
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02uT%02u:%02u:%02uZ",
                  st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
    return std::string(buf);
}

} // namespace detail

} // namespace tsde::updater
