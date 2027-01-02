#pragma once

#include "updater/updater_core.h"

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace tsde::updater::net {

[[nodiscard]] bool IsHttpUrl(std::string_view s);
[[nodiscard]] bool IsFileUrl(std::string_view s);
[[nodiscard]] std::string DirOfUrlOrPath(std::string_view url_or_path);
[[nodiscard]] std::string ResolveRelativeRef(std::string_view base_url_or_dir, std::string_view ref);
[[nodiscard]] std::filesystem::path UrlOrPathToLocalPath(std::string_view url_or_path);

// Fetch entire resource (local path, file://, or HTTP/HTTPS with redirects) into memory (capped at max_bytes).
Result FetchBytes(
    const std::string& url_or_path,
    const VerifyOptions& opts,
    std::string& out_bytes,
    const CancelToken* cancel = nullptr,
    uint64_t max_bytes = 64ULL * 1024 * 1024);

// Stream an exact byte range [offset, offset + length) from local file or HTTP/HTTPS (using HTTP Range request).
// Handles 301/302/303/307/308 redirects (GitHub Releases CDN) without HTTPS->HTTP downgrade,
// validates 206 Content-Range (or slices cleanly on 200 OK fallback), and retries transient failures.
using RangeChunkCallback = std::function<Result(const uint8_t* data, size_t size)>;

Result FetchByteRange(
    const std::string& url_or_path,
    uint64_t offset,
    uint64_t length,
    const VerifyOptions& opts,
    const RangeChunkCallback& on_chunk,
    const CancelToken* cancel = nullptr);

} // namespace tsde::updater::net
