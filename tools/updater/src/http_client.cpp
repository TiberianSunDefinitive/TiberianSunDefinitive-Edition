#include "http_client.h"
#include "path_safety.h"

#include <windows.h>
#include <winhttp.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <vector>

namespace tsde::updater::net {

namespace {

bool StartsWithIgnoreCase(std::string_view s, std::string_view prefix) {
    if (s.size() < prefix.size()) return false;
    for (size_t i = 0; i < prefix.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(s[i])) !=
            std::tolower(static_cast<unsigned char>(prefix[i]))) {
            return false;
        }
    }
    return true;
}

bool IsLoopbackHost(std::wstring_view host) {
    std::wstring low(host);
    for (auto& ch : low) ch = static_cast<wchar_t>(towlower(ch));
    return low == L"localhost" || low == L"127.0.0.1" || low == L"::1" || low == L"[::1]";
}

struct ParsedUrl {
    bool is_https = false;
    std::wstring host;
    INTERNET_PORT port = 0;
    std::wstring path_and_query;
};

bool ParseHttpUrl(std::string_view url, ParsedUrl& out, std::string& out_err) {
    std::wstring wurl = detail::Utf8ToWide(url);
    URL_COMPONENTS uc{};
    uc.dwStructSize = sizeof(uc);
    uc.dwHostNameLength = static_cast<DWORD>(-1);
    uc.dwUrlPathLength = static_cast<DWORD>(-1);
    uc.dwExtraInfoLength = static_cast<DWORD>(-1);

    if (!WinHttpCrackUrl(wurl.c_str(), static_cast<DWORD>(wurl.size()), 0, &uc)) {
        out_err = "Malformed URL: " + std::string(url);
        return false;
    }
    if (uc.nScheme != INTERNET_SCHEME_HTTP && uc.nScheme != INTERNET_SCHEME_HTTPS) {
        out_err = "Unsupported URL scheme (only http/https allowed): " + std::string(url);
        return false;
    }
    out.is_https = (uc.nScheme == INTERNET_SCHEME_HTTPS);
    out.host.assign(uc.lpszHostName, uc.dwHostNameLength);
    out.port = uc.nPort;
    out.path_and_query.assign(uc.lpszUrlPath, uc.dwUrlPathLength);
    if (uc.dwExtraInfoLength > 0 && uc.lpszExtraInfo != nullptr) {
        out.path_and_query.append(uc.lpszExtraInfo, uc.dwExtraInfoLength);
    }
    if (out.path_and_query.empty()) out.path_and_query = L"/";
    return true;
}

std::string ResolveHttpRedirect(const std::string& current_url, const std::string& location) {
    if (IsHttpUrl(location)) return location;
    ParsedUrl cur{};
    std::string dummy;
    if (!ParseHttpUrl(current_url, cur, dummy)) return location;

    std::string origin = cur.is_https ? "https://" : "http://";
    origin += detail::WideToUtf8(cur.host);
    bool default_port = (cur.is_https && cur.port == 443) || (!cur.is_https && cur.port == 80);
    if (!default_port) {
        origin += ":" + std::to_string(cur.port);
    }

    if (location.rfind("//", 0) == 0) {
        return (cur.is_https ? "https:" : "http:") + location;
    }
    if (!location.empty() && location.front() == '/') {
        return origin + location;
    }
    std::string base = DirOfUrlOrPath(current_url);
    return ResolveRelativeRef(base, location);
}

bool QueryHeaderString(HINTERNET hRequest, DWORD header_id, std::string& out) {
    DWORD len = 0;
    WinHttpQueryHeaders(hRequest, header_id, WINHTTP_HEADER_NAME_BY_INDEX, nullptr, &len, WINHTTP_NO_HEADER_INDEX);
    if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || len == 0) return false;
    std::wstring buf(len / sizeof(wchar_t), L'\0');
    if (!WinHttpQueryHeaders(hRequest, header_id, WINHTTP_HEADER_NAME_BY_INDEX, buf.data(), &len, WINHTTP_NO_HEADER_INDEX)) {
        return false;
    }
    while (!buf.empty() && buf.back() == L'\0') buf.pop_back();
    out = detail::WideToUtf8(buf);
    return true;
}

bool ParseContentRangeStart(std::string_view header, uint64_t& out_start, uint64_t& out_end) {
    // Format: "bytes <start>-<end>/<total|*>"
    constexpr std::string_view kPrefix = "bytes ";
    if (header.size() <= kPrefix.size() || !StartsWithIgnoreCase(header, kPrefix)) return false;
    std::string_view rest = header.substr(kPrefix.size());
    size_t dash = rest.find('-');
    size_t slash = rest.find('/');
    if (dash == std::string_view::npos || slash == std::string_view::npos || dash >= slash) return false;
    try {
        out_start = std::stoull(std::string(rest.substr(0, dash)));
        out_end = std::stoull(std::string(rest.substr(dash + 1, slash - dash - 1)));
        return out_end >= out_start;
    } catch (...) {
        return false;
    }
}

Result ReadLocalFileRange(
    const std::filesystem::path& path,
    uint64_t offset,
    uint64_t length,
    bool full_file,
    uint64_t max_bytes,
    const RangeChunkCallback& on_chunk,
    const CancelToken* cancel) {
    HANDLE h = CreateFileW(
        path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "Local file not found or unreadable: " + path.string());
    }

    LARGE_INTEGER fsz{};
    if (!GetFileSizeEx(h, &fsz)) {
        CloseHandle(h);
        return Result::Error(StatusCode::IoError, "GetFileSizeEx failed: " + path.string());
    }
    const uint64_t total_size = static_cast<uint64_t>(fsz.QuadPart);
    if (full_file) {
        offset = 0;
        length = total_size;
        if (length > max_bytes) {
            CloseHandle(h);
            return Result::Error(StatusCode::IoError, "File exceeds maximum allowed size: " + path.string());
        }
    } else {
        if (offset > total_size || length > total_size - offset) {
            CloseHandle(h);
            return Result::Error(StatusCode::IoError, "Requested byte range out of bounds for local file: " + path.string());
        }
    }

    if (offset > 0) {
        LARGE_INTEGER li{};
        li.QuadPart = static_cast<LONGLONG>(offset);
        if (!SetFilePointerEx(h, li, nullptr, FILE_BEGIN)) {
            CloseHandle(h);
            return Result::Error(StatusCode::IoError, "Failed to seek local file: " + path.string());
        }
    }

    std::vector<uint8_t> buf(256 * 1024);
    uint64_t remaining = length;
    while (remaining > 0) {
        if (cancel && cancel->load()) {
            CloseHandle(h);
            return Result::Error(StatusCode::Cancelled, "Cancelled");
        }
        DWORD want = static_cast<DWORD>(std::min<uint64_t>(buf.size(), remaining));
        DWORD got = 0;
        if (!ReadFile(h, buf.data(), want, &got, nullptr)) {
            CloseHandle(h);
            return Result::Error(StatusCode::IoError, "ReadFile failed on: " + path.string());
        }
        if (got == 0) {
            CloseHandle(h);
            return Result::Error(StatusCode::IoError, "Unexpected EOF reading local file: " + path.string());
        }
        Result cr = on_chunk(buf.data(), got);
        if (!cr.ok()) {
            CloseHandle(h);
            return cr;
        }
        remaining -= got;
    }

    CloseHandle(h);
    return Result::Ok();
}

Result ExecuteHttpGetOnce(
    const std::string& initial_url,
    bool use_range,
    uint64_t range_offset,
    uint64_t range_length,
    uint64_t max_bytes,
    const VerifyOptions& opts,
    const RangeChunkCallback& on_chunk,
    const CancelToken* cancel,
    bool& out_retryable) {
    out_retryable = false;
    std::string current_url = initial_url;
    bool was_https = false;

    HINTERNET hSession = WinHttpOpen(
        L"TSDE-Updater/1.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
        WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS,
        0);
    if (!hSession) {
        out_retryable = true;
        return Result::Error(StatusCode::NetworkError, "WinHttpOpen failed (err=" + std::to_string(GetLastError()) + ")");
    }

    auto close_session = [&]() {
        if (hSession) {
            WinHttpCloseHandle(hSession);
            hSession = nullptr;
        }
    };

    // Prefer TLS 1.2 + TLS 1.3.
    DWORD tls_flags = WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_2 | WINHTTP_FLAG_SECURE_PROTOCOL_TLS1_3;
    WinHttpSetOption(hSession, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls_flags, sizeof(tls_flags));

    const int connect_ms = static_cast<int>(std::clamp<uint32_t>(opts.connect_timeout_ms, 500, 120000));
    const int recv_ms = static_cast<int>(std::clamp<uint32_t>(opts.receive_timeout_ms, 1000, 300000));
    WinHttpSetTimeouts(hSession, connect_ms, connect_ms, recv_ms, recv_ms);

    constexpr int kMaxRedirects = 10;
    for (int hop = 0; hop <= kMaxRedirects; ++hop) {
        if (cancel && cancel->load()) {
            close_session();
            return Result::Error(StatusCode::Cancelled, "Cancelled");
        }

        ParsedUrl pu{};
        std::string parse_err;
        if (!ParseHttpUrl(current_url, pu, parse_err)) {
            close_session();
            return Result::Error(StatusCode::NetworkError, parse_err);
        }

        if (was_https && !pu.is_https) {
            close_session();
            return Result::Error(StatusCode::NetworkError, "Refused insecure HTTPS -> HTTP redirect to " + current_url);
        }
        if (!pu.is_https && !IsLoopbackHost(pu.host) && !opts.allow_insecure_http) {
            close_session();
            return Result::Error(StatusCode::NetworkError,
                                 "Refused non-HTTPS remote URL (use https:// or --allow-insecure-http): " + current_url);
        }
        if (pu.is_https) was_https = true;

        HINTERNET hConnect = WinHttpConnect(hSession, pu.host.c_str(), pu.port, 0);
        if (!hConnect) {
            out_retryable = true;
            DWORD err = GetLastError();
            close_session();
            return Result::Error(StatusCode::NetworkError, "WinHttpConnect failed (err=" + std::to_string(err) + ")");
        }

        DWORD req_flags = pu.is_https ? WINHTTP_FLAG_SECURE : 0;
        HINTERNET hRequest = WinHttpOpenRequest(
            hConnect,
            L"GET",
            pu.path_and_query.c_str(),
            nullptr,
            WINHTTP_NO_REFERER,
            WINHTTP_DEFAULT_ACCEPT_TYPES,
            req_flags);
        if (!hRequest) {
            out_retryable = true;
            DWORD err = GetLastError();
            WinHttpCloseHandle(hConnect);
            close_session();
            return Result::Error(StatusCode::NetworkError, "WinHttpOpenRequest failed (err=" + std::to_string(err) + ")");
        }

        // Disable automatic redirects so we explicitly preserve Range headers and enforce no HTTPS->HTTP downgrade.
        DWORD redir_policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
        WinHttpSetOption(hRequest, WINHTTP_OPTION_REDIRECT_POLICY, &redir_policy, sizeof(redir_policy));

        std::wstring headers;
        if (use_range && range_length > 0) {
            uint64_t end_inclusive = range_offset + range_length - 1;
            headers = L"Range: bytes=" + std::to_wstring(range_offset) + L"-" + std::to_wstring(end_inclusive) + L"\r\n";
        }

        BOOL sent = WinHttpSendRequest(
            hRequest,
            headers.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : headers.c_str(),
            headers.empty() ? 0 : static_cast<DWORD>(headers.size()),
            WINHTTP_NO_REQUEST_DATA,
            0,
            0,
            0);
        if (!sent || !WinHttpReceiveResponse(hRequest, nullptr)) {
            DWORD err = GetLastError();
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            close_session();
            out_retryable = (err == ERROR_WINHTTP_TIMEOUT ||
                             err == ERROR_WINHTTP_CONNECTION_ERROR ||
                             err == ERROR_WINHTTP_CANNOT_CONNECT ||
                             err == ERROR_WINHTTP_NAME_NOT_RESOLVED);
            return Result::Error(StatusCode::NetworkError,
                                 "HTTP request failed for " + current_url + " (winhttp err=" + std::to_string(err) + ")");
        }

        DWORD status_code = 0;
        DWORD status_sz = sizeof(status_code);
        WinHttpQueryHeaders(
            hRequest,
            WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
            WINHTTP_HEADER_NAME_BY_INDEX,
            &status_code,
            &status_sz,
            WINHTTP_NO_HEADER_INDEX);

        if (status_code == 301 || status_code == 302 || status_code == 303 ||
            status_code == 307 || status_code == 308) {
            std::string loc;
            bool has_loc = QueryHeaderString(hRequest, WINHTTP_QUERY_LOCATION, loc);
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            if (!has_loc || loc.empty()) {
                close_session();
                return Result::Error(StatusCode::NetworkError, "HTTP redirect missing Location header");
            }
            if (hop == kMaxRedirects) {
                close_session();
                return Result::Error(StatusCode::NetworkError, "Too many HTTP redirects");
            }
            current_url = ResolveHttpRedirect(current_url, loc);
            continue;
        }

        if (status_code == 429 || (status_code >= 500 && status_code <= 599)) {
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            close_session();
            out_retryable = true;
            return Result::Error(StatusCode::NetworkError,
                                 "Transient HTTP status " + std::to_string(status_code) + " for " + current_url);
        }

        const bool expected_206 = use_range && range_length > 0;
        if (status_code != 200 && !(expected_206 && status_code == 206)) {
            WinHttpCloseHandle(hRequest);
            WinHttpCloseHandle(hConnect);
            close_session();
            return Result::Error(StatusCode::NetworkError,
                                 "HTTP status " + std::to_string(status_code) + " for " + current_url);
        }

        bool slicing_200 = false;
        if (expected_206) {
            if (status_code == 206) {
                std::string cr;
                if (QueryHeaderString(hRequest, WINHTTP_QUERY_CONTENT_RANGE, cr)) {
                    uint64_t rstart = 0, rend = 0;
                    if (!ParseContentRangeStart(cr, rstart, rend) ||
                        rstart != range_offset ||
                        rend != range_offset + range_length - 1) {
                        WinHttpCloseHandle(hRequest);
                        WinHttpCloseHandle(hConnect);
                        close_session();
                        return Result::Error(StatusCode::NetworkError,
                                             "Unexpected HTTP Content-Range '" + cr + "' for " + current_url);
                    }
                }
            } else {
                // Server ignored Range header and sent full 200 OK body; slice requested window cleanly.
                slicing_200 = true;
            }
        }

        std::vector<uint8_t> buf(256 * 1024);
        uint64_t stream_pos = 0;
        uint64_t delivered = 0;

        while (true) {
            if (cancel && cancel->load()) {
                WinHttpCloseHandle(hRequest);
                WinHttpCloseHandle(hConnect);
                close_session();
                return Result::Error(StatusCode::Cancelled, "Cancelled");
            }

            DWORD avail = 0;
            if (!WinHttpQueryDataAvailable(hRequest, &avail)) {
                DWORD err = GetLastError();
                WinHttpCloseHandle(hRequest);
                WinHttpCloseHandle(hConnect);
                close_session();
                out_retryable = (delivered == 0);
                return Result::Error(StatusCode::NetworkError, "WinHttpQueryDataAvailable failed (err=" + std::to_string(err) + ")");
            }
            if (avail == 0) break;

            DWORD to_read = static_cast<DWORD>(std::min<DWORD>(avail, static_cast<DWORD>(buf.size())));
            DWORD got = 0;
            if (!WinHttpReadData(hRequest, buf.data(), to_read, &got)) {
                DWORD err = GetLastError();
                WinHttpCloseHandle(hRequest);
                WinHttpCloseHandle(hConnect);
                close_session();
                out_retryable = (delivered == 0);
                return Result::Error(StatusCode::NetworkError, "WinHttpReadData failed (err=" + std::to_string(err) + ")");
            }
            if (got == 0) break;

            if (slicing_200) {
                const uint64_t chunk_start = stream_pos;
                const uint64_t chunk_end = stream_pos + got;
                stream_pos = chunk_end;

                const uint64_t want_start = range_offset;
                const uint64_t want_end = range_offset + range_length;
                if (chunk_end <= want_start) continue;
                if (chunk_start >= want_end) break;

                const uint64_t ov_start = std::max(chunk_start, want_start);
                const uint64_t ov_end = std::min(chunk_end, want_end);
                const size_t slice_off = static_cast<size_t>(ov_start - chunk_start);
                const size_t slice_len = static_cast<size_t>(ov_end - ov_start);
                Result cr = on_chunk(buf.data() + slice_off, slice_len);
                if (!cr.ok()) {
                    WinHttpCloseHandle(hRequest);
                    WinHttpCloseHandle(hConnect);
                    close_session();
                    return cr;
                }
                delivered += slice_len;
                if (delivered >= range_length) break;
            } else {
                if (expected_206 && delivered + got > range_length) {
                    WinHttpCloseHandle(hRequest);
                    WinHttpCloseHandle(hConnect);
                    close_session();
                    return Result::Error(StatusCode::NetworkError, "HTTP 206 body exceeded requested byte range");
                }
                if (!expected_206 && delivered + got > max_bytes) {
                    WinHttpCloseHandle(hRequest);
                    WinHttpCloseHandle(hConnect);
                    close_session();
                    return Result::Error(StatusCode::NetworkError, "HTTP response exceeded maximum size limit");
                }
                Result cr = on_chunk(buf.data(), got);
                if (!cr.ok()) {
                    WinHttpCloseHandle(hRequest);
                    WinHttpCloseHandle(hConnect);
                    close_session();
                    return cr;
                }
                delivered += got;
            }
        }

        WinHttpCloseHandle(hRequest);
        WinHttpCloseHandle(hConnect);
        close_session();

        if (expected_206 && delivered != range_length) {
            out_retryable = true;
            return Result::Error(StatusCode::NetworkError,
                                 "Truncated HTTP range response (expected " + std::to_string(range_length) +
                                     " bytes, got " + std::to_string(delivered) + ")");
        }
        return Result::Ok();
    }

    close_session();
    return Result::Error(StatusCode::NetworkError, "Exceeded HTTP redirect limit");
}

} // namespace

bool IsHttpUrl(std::string_view s) {
    return StartsWithIgnoreCase(s, "http://") || StartsWithIgnoreCase(s, "https://");
}

bool IsFileUrl(std::string_view s) {
    return StartsWithIgnoreCase(s, "file://");
}

std::string DirOfUrlOrPath(std::string_view url_or_path) {
    if (IsHttpUrl(url_or_path)) {
        // Strip query/fragment first.
        std::string_view clean = url_or_path;
        if (size_t q = clean.find_first_of("?#"); q != std::string_view::npos) {
            clean = clean.substr(0, q);
        }
        size_t scheme_end = clean.find("://");
        size_t last_slash = clean.rfind('/');
        if (last_slash != std::string_view::npos && last_slash > scheme_end + 2) {
            return std::string(clean.substr(0, last_slash + 1));
        }
        return std::string(clean) + "/";
    }

    std::filesystem::path p = UrlOrPathToLocalPath(url_or_path);
    return detail::WideToUtf8(p.parent_path().wstring());
}

std::string ResolveRelativeRef(std::string_view base_url_or_dir, std::string_view ref) {
    if (IsHttpUrl(ref) || IsFileUrl(ref)) {
        return std::string(ref);
    }
    if (IsHttpUrl(base_url_or_dir)) {
        std::string base(base_url_or_dir);
        if (!base.empty() && base.back() != '/') base.push_back('/');
        while (!ref.empty() && ref.front() == '/') ref.remove_prefix(1);
        return base + std::string(ref);
    }
    std::filesystem::path base = UrlOrPathToLocalPath(base_url_or_dir);
    std::filesystem::path combined = base / detail::Utf8ToWide(ref);
    return detail::WideToUtf8(combined.lexically_normal().wstring());
}

std::filesystem::path UrlOrPathToLocalPath(std::string_view url_or_path) {
    if (IsFileUrl(url_or_path)) {
        std::string_view rest = url_or_path.substr(7); // after "file://"
        if (rest.rfind("localhost/", 0) == 0) {
            rest.remove_prefix(9);
        }
        if (rest.size() >= 3 && rest[0] == '/' && std::isalpha(static_cast<unsigned char>(rest[1])) && rest[2] == ':') {
            rest.remove_prefix(1);
        }
        std::string decoded;
        decoded.reserve(rest.size());
        for (size_t i = 0; i < rest.size(); ++i) {
            if (rest[i] == '%' && i + 2 < rest.size()) {
                auto hex = [](char c) -> int {
                    if (c >= '0' && c <= '9') return c - '0';
                    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                    return -1;
                };
                int hi = hex(rest[i + 1]);
                int lo = hex(rest[i + 2]);
                if (hi >= 0 && lo >= 0) {
                    decoded.push_back(static_cast<char>((hi << 4) | lo));
                    i += 2;
                    continue;
                }
            }
            decoded.push_back(rest[i]);
        }
        return std::filesystem::path(detail::Utf8ToWide(decoded));
    }
    return std::filesystem::path(detail::Utf8ToWide(url_or_path));
}

Result FetchBytes(
    const std::string& url_or_path,
    const VerifyOptions& opts,
    std::string& out_bytes,
    const CancelToken* cancel,
    uint64_t max_bytes) {
    out_bytes.clear();
    if (!IsHttpUrl(url_or_path)) {
        return ReadLocalFileRange(
            UrlOrPathToLocalPath(url_or_path),
            0,
            0,
            true,
            max_bytes,
            [&](const uint8_t* data, size_t size) {
                out_bytes.append(reinterpret_cast<const char*>(data), size);
                return Result::Ok();
            },
            cancel);
    }

    const uint32_t attempts = std::max<uint32_t>(1, opts.max_retries);
    Result last_err = Result::Error(StatusCode::NetworkError, "HTTP fetch failed");
    for (uint32_t attempt = 0; attempt < attempts; ++attempt) {
        out_bytes.clear();
        bool retryable = false;
        last_err = ExecuteHttpGetOnce(
            url_or_path,
            false,
            0,
            0,
            max_bytes,
            opts,
            [&](const uint8_t* data, size_t size) {
                out_bytes.append(reinterpret_cast<const char*>(data), size);
                return Result::Ok();
            },
            cancel,
            retryable);
        if (last_err.ok() || last_err.code == StatusCode::Cancelled || !retryable) {
            return last_err;
        }
        if (attempt + 1 < attempts) {
            Sleep(250U * (attempt + 1));
        }
    }
    return last_err;
}

Result FetchByteRange(
    const std::string& url_or_path,
    uint64_t offset,
    uint64_t length,
    const VerifyOptions& opts,
    const RangeChunkCallback& on_chunk,
    const CancelToken* cancel) {
    if (length == 0) return Result::Ok();

    if (!IsHttpUrl(url_or_path)) {
        return ReadLocalFileRange(
            UrlOrPathToLocalPath(url_or_path),
            offset,
            length,
            false,
            length,
            on_chunk,
            cancel);
    }

    const uint32_t attempts = std::max<uint32_t>(1, opts.max_retries);
    Result last_err = Result::Error(StatusCode::NetworkError, "HTTP Range fetch failed");
    for (uint32_t attempt = 0; attempt < attempts; ++attempt) {
        bool retryable = false;
        last_err = ExecuteHttpGetOnce(
            url_or_path,
            true,
            offset,
            length,
            length,
            opts,
            on_chunk,
            cancel,
            retryable);
        if (last_err.ok() || last_err.code == StatusCode::Cancelled || !retryable) {
            return last_err;
        }
        if (attempt + 1 < attempts) {
            Sleep(300U * (attempt + 1));
        }
    }
    return last_err;
}

} // namespace tsde::updater::net
