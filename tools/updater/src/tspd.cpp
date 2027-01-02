#include "tspd.h"
#include "crypto.h"
#include "path_safety.h"

#include <windows.h>

#include "zstd.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>

namespace tsde::updater::tspd {

namespace {

void WriteLe32(uint8_t* p, uint32_t v) {
    p[0] = static_cast<uint8_t>(v & 0xFF);
    p[1] = static_cast<uint8_t>((v >> 8) & 0xFF);
    p[2] = static_cast<uint8_t>((v >> 16) & 0xFF);
    p[3] = static_cast<uint8_t>((v >> 24) & 0xFF);
}

void WriteLe64(uint8_t* p, uint64_t v) {
    for (int i = 0; i < 8; ++i) {
        p[i] = static_cast<uint8_t>((v >> (i * 8)) & 0xFF);
    }
}

uint32_t ReadLe32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8) |
           (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

uint64_t ReadLe64(const uint8_t* p) {
    uint64_t v = 0;
    for (int i = 0; i < 8; ++i) {
        v |= static_cast<uint64_t>(p[i]) << (i * 8);
    }
    return v;
}

bool WriteAll(HANDLE h, const void* data, size_t size) {
    const auto* p = static_cast<const uint8_t*>(data);
    while (size > 0) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(size, 64 * 1024 * 1024));
        DWORD written = 0;
        if (!WriteFile(h, p, chunk, &written, nullptr) || written == 0) {
            return false;
        }
        p += written;
        size -= written;
    }
    return true;
}

bool ReadExact(HANDLE h, void* dst, size_t size) {
    auto* p = static_cast<uint8_t*>(dst);
    while (size > 0) {
        DWORD chunk = static_cast<DWORD>(std::min<size_t>(size, 64 * 1024 * 1024));
        DWORD got = 0;
        if (!ReadFile(h, p, chunk, &got, nullptr) || got == 0) {
            return false;
        }
        p += got;
        size -= got;
    }
    return true;
}

bool SeekTo(HANDLE h, uint64_t pos) {
    LARGE_INTEGER li{};
    li.QuadPart = static_cast<LONGLONG>(pos);
    return SetFilePointerEx(h, li, nullptr, FILE_BEGIN) != 0;
}

std::string JoinUrlOrPath(const std::string& base, const std::string& filename) {
    if (base.empty()) return filename;
    if (base.back() == '/') return base + filename;
    return base + "/" + filename;
}

} // namespace

Result ReadPackHeader(const std::filesystem::path& pack_path, PackHeader& out_header) {
    HANDLE h = CreateFileW(
        pack_path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "Failed to open .tspd pack: " + pack_path.string());
    }
    uint8_t hdr[kTspdHeaderSize]{};
    bool ok = ReadExact(h, hdr, sizeof(hdr));
    CloseHandle(h);
    if (!ok) {
        return Result::Error(StatusCode::CryptoFailed, "Truncated .tspd pack header: " + pack_path.string());
    }
    if (std::memcmp(hdr, kTspdMagic, sizeof(kTspdMagic)) != 0) {
        return Result::Error(StatusCode::CryptoFailed, "Invalid .tspd magic bytes: " + pack_path.string());
    }
    out_header.version = ReadLe32(hdr + 8);
    out_header.pack_index = ReadLe32(hdr + 12);
    out_header.entry_count = ReadLe32(hdr + 16);
    out_header.flags = ReadLe32(hdr + 20);
    out_header.index_offset = ReadLe64(hdr + 24);
    out_header.index_size = ReadLe64(hdr + 32);
    if (out_header.version != kTspdVersion) {
        return Result::Error(StatusCode::CryptoFailed, "Unsupported .tspd pack version");
    }
    if (out_header.flags != 0) {
        return Result::Error(StatusCode::CryptoFailed, "Unknown .tspd header flags");
    }
    if (out_header.index_offset < kTspdHeaderSize || out_header.index_size < 32) {
        return Result::Error(StatusCode::CryptoFailed, "Corrupt .tspd header index bounds");
    }
    return Result::Ok();
}

Result VerifyPackFile(
    const std::filesystem::path& pack_path,
    int32_t expected_pack_index,
    const std::string& expected_pack_sha256,
    std::vector<TocEntry>* out_entries) {
    PackHeader hdr{};
    Result hr = ReadPackHeader(pack_path, hdr);
    if (!hr.ok()) return hr;

    if (expected_pack_index >= 0 && hdr.pack_index != static_cast<uint32_t>(expected_pack_index)) {
        return Result::Error(StatusCode::CryptoFailed,
                             "Pack index mismatch in " + pack_path.string());
    }

    std::error_code ec;
    uint64_t file_size = std::filesystem::file_size(pack_path, ec);
    if (ec || hdr.index_offset + hdr.index_size != file_size) {
        return Result::Error(StatusCode::CryptoFailed, "Pack file size does not match header TOC bounds");
    }

    if (!expected_pack_sha256.empty()) {
        std::string actual_sha;
        Result sr = ComputeFileSha256(pack_path, actual_sha);
        if (!sr.ok()) return sr;
        if (!crypto::ConstantTimeEqualsHex(actual_sha, expected_pack_sha256)) {
            return Result::Error(StatusCode::CryptoFailed,
                                 "Pack file SHA-256 mismatch for " + pack_path.string());
        }
    }

    if (hdr.index_size > 256ULL * 1024 * 1024) {
        return Result::Error(StatusCode::CryptoFailed, "Pack TOC exceeds 256 MiB sanity limit");
    }

    HANDLE h = CreateFileW(
        pack_path.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "Failed to open .tspd for TOC verification");
    }
    if (!SeekTo(h, hdr.index_offset)) {
        CloseHandle(h);
        return Result::Error(StatusCode::IoError, "Failed to seek to .tspd TOC");
    }
    std::vector<uint8_t> toc(static_cast<size_t>(hdr.index_size));
    if (!ReadExact(h, toc.data(), toc.size())) {
        CloseHandle(h);
        return Result::Error(StatusCode::CryptoFailed, "Failed to read .tspd TOC");
    }
    CloseHandle(h);

    const size_t body_len = toc.size() - 32;
    crypto::Sha256 toc_hash;
    std::array<uint8_t, 32> actual_toc_digest{};
    if (!toc_hash.Init() || !toc_hash.Update(toc.data(), body_len) || !toc_hash.Final(actual_toc_digest)) {
        return Result::Error(StatusCode::CryptoFailed, "TOC SHA-256 computation failed");
    }
    if (!crypto::ConstantTimeEquals(actual_toc_digest.data(), toc.data() + body_len, 32)) {
        return Result::Error(StatusCode::CryptoFailed, ".tspd footer TOC checksum mismatch");
    }

    std::vector<TocEntry> entries;
    entries.reserve(hdr.entry_count);
    size_t pos = 0;
    for (uint32_t i = 0; i < hdr.entry_count; ++i) {
        if (pos + 64 > body_len) {
            return Result::Error(StatusCode::CryptoFailed, "Truncated .tspd TOC record");
        }
        TocEntry e;
        e.offset = ReadLe64(toc.data() + pos);
        e.compressed_size = ReadLe64(toc.data() + pos + 8);
        e.raw_size = ReadLe64(toc.data() + pos + 16);
        e.flags = ReadLe32(toc.data() + pos + 24);
        uint32_t path_len = ReadLe32(toc.data() + pos + 28);
        e.raw_sha256 = crypto::BytesToHex(toc.data() + pos + 32, 32);
        pos += 64;
        if (pos + path_len > body_len) {
            return Result::Error(StatusCode::CryptoFailed, "Truncated .tspd TOC path");
        }
        e.path.assign(reinterpret_cast<const char*>(toc.data() + pos), path_len);
        pos += path_len;
        if (e.offset < kTspdHeaderSize || e.offset + e.compressed_size > hdr.index_offset) {
            return Result::Error(StatusCode::CryptoFailed, ".tspd TOC entry payload out of bounds");
        }
        entries.push_back(std::move(e));
    }
    if (pos != body_len) {
        return Result::Error(StatusCode::CryptoFailed, "Unexpected trailing bytes in .tspd TOC");
    }

    if (out_entries) *out_entries = std::move(entries);
    return Result::Ok();
}

Result DecompressAndVerifyToFile(
    const std::filesystem::path& out_file_path,
    uint64_t compressed_size,
    uint64_t expected_raw_size,
    const std::string& expected_sha256,
    uint32_t entry_flags,
    const CompressedReadFn& read_fn,
    const std::function<void(uint64_t compressed_delta)>& on_progress,
    const CancelToken* cancel) {
    std::error_code ec;
    std::filesystem::create_directories(out_file_path.parent_path(), ec);
    if (ec) {
        return Result::Error(StatusCode::IoError, "Failed to create staging directory: " + out_file_path.parent_path().string());
    }

    HANDLE out_h = CreateFileW(
        out_file_path.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (out_h == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "Failed to create staged output file: " + out_file_path.string());
    }

    auto cleanup_fail = [&](Result r) {
        if (out_h != INVALID_HANDLE_VALUE) {
            CloseHandle(out_h);
            out_h = INVALID_HANDLE_VALUE;
        }
        std::error_code rem_ec;
        std::filesystem::remove(out_file_path, rem_ec);
        return r;
    };

    crypto::Sha256 sha;
    if (!sha.Init()) {
        return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Failed to initialize SHA-256"));
    }

    // Special case: 0-byte file.
    if (expected_raw_size == 0) {
        if (compressed_size != 0) {
            return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Non-zero compressed_size for empty file"));
        }
        std::string actual_sha;
        if (!sha.FinalHex(actual_sha)) {
            return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "SHA-256 finalize failed"));
        }
        if (!crypto::ConstantTimeEqualsHex(actual_sha, expected_sha256)) {
            return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Empty file SHA-256 mismatch"));
        }
        CloseHandle(out_h);
        return Result::Ok();
    }

    const bool is_stored = (entry_flags & kEntryFlagStored) != 0;
    uint64_t total_in = 0;
    uint64_t total_out = 0;

    if (is_stored) {
        if (compressed_size != expected_raw_size) {
            return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Stored entry size mismatch"));
        }
        std::vector<uint8_t> buf(256 * 1024);
        while (total_in < compressed_size) {
            if (cancel && cancel->load()) {
                return cleanup_fail(Result::Error(StatusCode::Cancelled, "Cancelled"));
            }
            const size_t want = static_cast<size_t>(std::min<uint64_t>(buf.size(), compressed_size - total_in));
            size_t got = 0;
            Result rr = read_fn(buf.data(), want, got);
            if (!rr.ok()) return cleanup_fail(rr);
            if (got == 0) {
                return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Unexpected EOF in stored payload"));
            }
            if (!WriteAll(out_h, buf.data(), got)) {
                return cleanup_fail(Result::Error(StatusCode::IoError, "WriteFile failed writing staged file"));
            }
            if (!sha.Update(buf.data(), got)) {
                return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "SHA-256 update failed"));
            }
            total_in += got;
            total_out += got;
            if (on_progress) on_progress(got);
        }
    } else {
        ZSTD_DCtx* dctx = ZSTD_createDCtx();
        if (!dctx) {
            return cleanup_fail(Result::Error(StatusCode::IoError, "ZSTD_createDCtx failed"));
        }
        auto free_dctx = [&]() {
            if (dctx) {
                ZSTD_freeDCtx(dctx);
                dctx = nullptr;
            }
        };

        std::vector<uint8_t> in_buf(std::max<size_t>(ZSTD_DStreamInSize(), 128 * 1024));
        std::vector<uint8_t> out_buf(std::max<size_t>(ZSTD_DStreamOutSize(), 256 * 1024));
        bool frame_finished = false;

        while (total_in < compressed_size) {
            if (cancel && cancel->load()) {
                free_dctx();
                return cleanup_fail(Result::Error(StatusCode::Cancelled, "Cancelled"));
            }
            const size_t want = static_cast<size_t>(std::min<uint64_t>(in_buf.size(), compressed_size - total_in));
            size_t got = 0;
            Result rr = read_fn(in_buf.data(), want, got);
            if (!rr.ok()) {
                free_dctx();
                return cleanup_fail(rr);
            }
            if (got == 0) {
                free_dctx();
                return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Unexpected EOF in compressed Zstd payload"));
            }
            total_in += got;
            if (on_progress) on_progress(got);

            ZSTD_inBuffer input{in_buf.data(), got, 0};
            while (input.pos < input.size) {
                if (frame_finished) {
                    free_dctx();
                    return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Unexpected trailing bytes after Zstd frame"));
                }
                ZSTD_outBuffer output{out_buf.data(), out_buf.size(), 0};
                size_t ret = ZSTD_decompressStream(dctx, &output, &input);
                if (ZSTD_isError(ret)) {
                    std::string zerr = ZSTD_getErrorName(ret);
                    free_dctx();
                    return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Zstd decompression error: " + zerr));
                }
                if (output.pos > 0) {
                    if (total_out + output.pos > expected_raw_size) {
                        free_dctx();
                        return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Decompressed payload exceeded manifest raw_size"));
                    }
                    if (!WriteAll(out_h, out_buf.data(), output.pos)) {
                        free_dctx();
                        return cleanup_fail(Result::Error(StatusCode::IoError, "WriteFile failed writing decompressed staging file"));
                    }
                    if (!sha.Update(out_buf.data(), output.pos)) {
                        free_dctx();
                        return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "SHA-256 update failed"));
                    }
                    total_out += output.pos;
                }
                if (ret == 0) {
                    frame_finished = true;
                }
            }
        }

        free_dctx();
        if (!frame_finished) {
            return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Truncated Zstd frame (incomplete stream)"));
        }
    }

    if (total_out != expected_raw_size) {
        return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "Decompressed byte count does not match manifest raw_size"));
    }

    std::string actual_sha;
    if (!sha.FinalHex(actual_sha)) {
        return cleanup_fail(Result::Error(StatusCode::CryptoFailed, "SHA-256 finalization failed"));
    }
    if (!crypto::ConstantTimeEqualsHex(actual_sha, expected_sha256)) {
        return cleanup_fail(Result::Error(
            StatusCode::CryptoFailed,
            "Decompressed file SHA-256 mismatch (expected " + expected_sha256 + ", got " + actual_sha + ")"));
    }

    FlushFileBuffers(out_h);
    CloseHandle(out_h);
    return Result::Ok();
}

// -------------------- PackBuilder --------------------

PackBuilder::PackBuilder(
    const std::filesystem::path& out_dir,
    std::string pack_prefix,
    std::string base_url,
    uint64_t max_pack_bytes,
    int zstd_level,
    int32_t start_pack_index)
    : out_dir_(out_dir),
      pack_prefix_(std::move(pack_prefix)),
      base_url_(std::move(base_url)),
      max_pack_bytes_(max_pack_bytes > kTspdHeaderSize + 1024 ? max_pack_bytes : kDefaultMaxPackBytes),
      zstd_level_(std::clamp(zstd_level, 1, 19)),
      next_pack_index_(start_pack_index) {}

PackBuilder::~PackBuilder() {
    if (cur_handle_ && cur_handle_ != INVALID_HANDLE_VALUE) {
        CloseHandle(static_cast<HANDLE>(cur_handle_));
        cur_handle_ = nullptr;
    }
}

Result PackBuilder::OpenNewPack() {
    std::error_code ec;
    std::filesystem::create_directories(out_dir_, ec);
    if (ec) {
        return Result::Error(StatusCode::IoError, "Failed to create pack output directory: " + out_dir_.string());
    }

    char idx_buf[16];
    std::snprintf(idx_buf, sizeof(idx_buf), "%03d", next_pack_index_);
    cur_pack_index_ = next_pack_index_++;
    cur_pack_filename_ = pack_prefix_ + "-" + idx_buf + ".tspd";
    cur_pack_path_ = out_dir_ / detail::Utf8ToWide(cur_pack_filename_);

    HANDLE h = CreateFileW(
        cur_pack_path_.c_str(),
        GENERIC_READ | GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "Failed to create .tspd pack: " + cur_pack_path_.string());
    }

    uint8_t zero_hdr[kTspdHeaderSize]{};
    if (!WriteAll(h, zero_hdr, sizeof(zero_hdr))) {
        CloseHandle(h);
        return Result::Error(StatusCode::IoError, "Failed to write placeholder .tspd header");
    }

    cur_handle_ = h;
    cur_offset_ = kTspdHeaderSize;
    cur_toc_.clear();
    cur_toc_est_bytes_ = 32; // trailing 32-byte TOC SHA-256
    return Result::Ok();
}

Result PackBuilder::FinalizeCurrentPack() {
    if (!cur_handle_ || cur_handle_ == INVALID_HANDLE_VALUE) {
        return Result::Ok();
    }
    HANDLE h = static_cast<HANDLE>(cur_handle_);

    // Build footer TOC.
    std::vector<uint8_t> toc;
    toc.reserve(static_cast<size_t>(cur_toc_est_bytes_));
    for (const auto& e : cur_toc_) {
        uint8_t rec[64]{};
        WriteLe64(rec + 0, e.offset);
        WriteLe64(rec + 8, e.compressed_size);
        WriteLe64(rec + 16, e.raw_size);
        WriteLe32(rec + 24, e.flags);
        WriteLe32(rec + 28, static_cast<uint32_t>(e.path.size()));
        uint8_t sha_bytes[32]{};
        crypto::HexToBytes(e.raw_sha256, sha_bytes, 32);
        std::memcpy(rec + 32, sha_bytes, 32);
        toc.insert(toc.end(), rec, rec + sizeof(rec));
        toc.insert(toc.end(), e.path.begin(), e.path.end());
    }

    crypto::Sha256 toc_sha;
    std::array<uint8_t, 32> toc_digest{};
    if (!toc_sha.Init() || !toc_sha.Update(toc.data(), toc.size()) || !toc_sha.Final(toc_digest)) {
        CloseHandle(h);
        cur_handle_ = nullptr;
        return Result::Error(StatusCode::CryptoFailed, "Failed to hash .tspd TOC");
    }
    toc.insert(toc.end(), toc_digest.begin(), toc_digest.end());

    const uint64_t index_offset = cur_offset_;
    const uint64_t index_size = toc.size();
    if (!SeekTo(h, index_offset) || !WriteAll(h, toc.data(), toc.size())) {
        CloseHandle(h);
        cur_handle_ = nullptr;
        return Result::Error(StatusCode::IoError, "Failed to write .tspd footer TOC");
    }

    // Patch 64-byte header at offset 0.
    uint8_t hdr[kTspdHeaderSize]{};
    std::memcpy(hdr, kTspdMagic, sizeof(kTspdMagic));
    WriteLe32(hdr + 8, kTspdVersion);
    WriteLe32(hdr + 12, static_cast<uint32_t>(cur_pack_index_));
    WriteLe32(hdr + 16, static_cast<uint32_t>(cur_toc_.size()));
    WriteLe32(hdr + 20, 0);
    WriteLe64(hdr + 24, index_offset);
    WriteLe64(hdr + 32, index_size);

    if (!SeekTo(h, 0) || !WriteAll(h, hdr, sizeof(hdr))) {
        CloseHandle(h);
        cur_handle_ = nullptr;
        return Result::Error(StatusCode::IoError, "Failed to patch .tspd header");
    }

    FlushFileBuffers(h);
    CloseHandle(h);
    cur_handle_ = nullptr;

    PackRef ref;
    ref.pack_index = cur_pack_index_;
    ref.filename = cur_pack_filename_;
    ref.url = JoinUrlOrPath(base_url_, cur_pack_filename_);
    ref.size = index_offset + index_size;
    Result sr = ComputeFileSha256(cur_pack_path_, ref.sha256);
    if (!sr.ok()) return sr;
    finished_packs_.push_back(std::move(ref));
    return Result::Ok();
}

Result PackBuilder::WritePayloadToCurrentPack(
    const std::filesystem::path& payload_file,
    uint64_t payload_offset,
    uint64_t payload_size,
    uint64_t& out_pack_offset) {
    HANDLE src = CreateFileW(
        payload_file.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (src == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "Failed to open payload source: " + payload_file.string());
    }
    if (payload_offset > 0 && !SeekTo(src, payload_offset)) {
        CloseHandle(src);
        return Result::Error(StatusCode::IoError, "Failed to seek payload source");
    }

    HANDLE dst = static_cast<HANDLE>(cur_handle_);
    out_pack_offset = cur_offset_;

    std::vector<uint8_t> buf(512 * 1024);
    uint64_t remaining = payload_size;
    while (remaining > 0) {
        DWORD want = static_cast<DWORD>(std::min<uint64_t>(buf.size(), remaining));
        DWORD got = 0;
        if (!ReadFile(src, buf.data(), want, &got, nullptr) || got == 0) {
            CloseHandle(src);
            return Result::Error(StatusCode::IoError, "Unexpected EOF copying payload to .tspd");
        }
        if (!WriteAll(dst, buf.data(), got)) {
            CloseHandle(src);
            return Result::Error(StatusCode::IoError, "WriteFile failed writing payload to .tspd");
        }
        cur_offset_ += got;
        remaining -= got;
    }
    CloseHandle(src);
    return Result::Ok();
}

Result PackBuilder::AddFile(
    const std::filesystem::path& src_file,
    const std::string& rel_path,
    uint32_t base_flags,
    ManifestEntry& out_entry) {
    std::string reason;
    if (!IsValidRelativePatchPath(rel_path, &reason)) {
        return Result::Error(StatusCode::SafetyConflict, "Invalid patch path '" + rel_path + "': " + reason);
    }

    std::error_code ec;
    uint64_t raw_size = std::filesystem::file_size(src_file, ec);
    if (ec) {
        return Result::Error(StatusCode::IoError, "Failed to stat input file: " + src_file.string());
    }

    out_entry = ManifestEntry{};
    out_entry.path = rel_path;
    out_entry.raw_size = raw_size;
    out_entry.flags = base_flags & ~kEntryFlagStored;

    // Special case: empty 0-byte file.
    if (raw_size == 0) {
        out_entry.sha256 = ComputeBytesSha256(nullptr, 0);
        out_entry.pack_index = -1;
        out_entry.offset = 0;
        out_entry.compressed_size = 0;
        return Result::Ok();
    }

    // Stream input file once: compute live SHA-256 and Zstd-compress to a temporary scratch file.
    std::filesystem::create_directories(out_dir_, ec);
    const std::filesystem::path tmp_zstd = out_dir_ / L".tspd_compress.tmp";

    HANDLE in_h = CreateFileW(
        src_file.c_str(),
        GENERIC_READ,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr,
        OPEN_EXISTING,
        FILE_FLAG_SEQUENTIAL_SCAN,
        nullptr);
    if (in_h == INVALID_HANDLE_VALUE) {
        return Result::Error(StatusCode::IoError, "Failed to open source file: " + src_file.string());
    }

    HANDLE z_h = CreateFileW(
        tmp_zstd.c_str(),
        GENERIC_WRITE,
        0,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_TEMPORARY,
        nullptr);
    if (z_h == INVALID_HANDLE_VALUE) {
        CloseHandle(in_h);
        return Result::Error(StatusCode::IoError, "Failed to create temporary compression file");
    }

    ZSTD_CCtx* cctx = ZSTD_createCCtx();
    if (!cctx) {
        CloseHandle(in_h);
        CloseHandle(z_h);
        return Result::Error(StatusCode::IoError, "ZSTD_createCCtx failed");
    }
    ZSTD_CCtx_setParameter(cctx, ZSTD_c_compressionLevel, zstd_level_);
    ZSTD_CCtx_setParameter(cctx, ZSTD_c_checksumFlag, 1);

    crypto::Sha256 sha;
    if (!sha.Init()) {
        ZSTD_freeCCtx(cctx);
        CloseHandle(in_h);
        CloseHandle(z_h);
        return Result::Error(StatusCode::CryptoFailed, "SHA-256 init failed");
    }

    std::vector<uint8_t> in_buf(std::max<size_t>(ZSTD_CStreamInSize(), 256 * 1024));
    std::vector<uint8_t> out_buf(std::max<size_t>(ZSTD_CStreamOutSize(), 256 * 1024));
    uint64_t zstd_size = 0;
    bool zstd_aborted_larger = false;

    while (true) {
        DWORD got = 0;
        if (!ReadFile(in_h, in_buf.data(), static_cast<DWORD>(in_buf.size()), &got, nullptr)) {
            ZSTD_freeCCtx(cctx);
            CloseHandle(in_h);
            CloseHandle(z_h);
            std::filesystem::remove(tmp_zstd, ec);
            return Result::Error(StatusCode::IoError, "ReadFile failed compressing: " + src_file.string());
        }
        const bool eof = (got == 0);
        if (got > 0 && !sha.Update(in_buf.data(), got)) {
            ZSTD_freeCCtx(cctx);
            CloseHandle(in_h);
            CloseHandle(z_h);
            std::filesystem::remove(tmp_zstd, ec);
            return Result::Error(StatusCode::CryptoFailed, "SHA-256 update failed");
        }

        if (!zstd_aborted_larger) {
            ZSTD_EndDirective mode = eof ? ZSTD_e_end : ZSTD_e_continue;
            ZSTD_inBuffer input{in_buf.data(), got, 0};
            bool finished = false;
            while (!finished) {
                ZSTD_outBuffer output{out_buf.data(), out_buf.size(), 0};
                size_t rem = ZSTD_compressStream2(cctx, &output, &input, mode);
                if (ZSTD_isError(rem)) {
                    std::string err = ZSTD_getErrorName(rem);
                    ZSTD_freeCCtx(cctx);
                    CloseHandle(in_h);
                    CloseHandle(z_h);
                    std::filesystem::remove(tmp_zstd, ec);
                    return Result::Error(StatusCode::IoError, "Zstd compression error: " + err);
                }
                if (output.pos > 0) {
                    zstd_size += output.pos;
                    if (zstd_size >= raw_size) {
                        // Already incompressible; stop compressing and store raw (keep reading to finish SHA-256).
                        zstd_aborted_larger = true;
                        break;
                    }
                    if (!WriteAll(z_h, out_buf.data(), output.pos)) {
                        ZSTD_freeCCtx(cctx);
                        CloseHandle(in_h);
                        CloseHandle(z_h);
                        std::filesystem::remove(tmp_zstd, ec);
                        return Result::Error(StatusCode::IoError, "Failed writing compressed scratch data");
                    }
                }
                finished = eof ? (rem == 0) : (input.pos == input.size);
            }
        }
        if (eof) break;
    }

    ZSTD_freeCCtx(cctx);
    CloseHandle(in_h);
    CloseHandle(z_h);

    if (!sha.FinalHex(out_entry.sha256)) {
        std::filesystem::remove(tmp_zstd, ec);
        return Result::Error(StatusCode::CryptoFailed, "SHA-256 finalize failed");
    }

    const bool use_stored = zstd_aborted_larger || (zstd_size >= raw_size);
    const std::filesystem::path& payload_src = use_stored ? src_file : tmp_zstd;
    const uint64_t payload_size = use_stored ? raw_size : zstd_size;
    if (use_stored) {
        out_entry.flags |= kEntryFlagStored;
    }
    out_entry.compressed_size = payload_size;

    const uint64_t toc_rec_bytes = 64 + rel_path.size();
    const uint64_t max_single_pack_payload =
        (max_pack_bytes_ > kTspdHeaderSize + toc_rec_bytes + 32)
            ? (max_pack_bytes_ - kTspdHeaderSize - toc_rec_bytes - 32)
            : max_pack_bytes_;

    if (payload_size <= max_single_pack_payload) {
        // Fits cleanly in a single pack.
        if (cur_handle_ != nullptr &&
            cur_offset_ + payload_size + cur_toc_est_bytes_ + toc_rec_bytes > max_pack_bytes_ &&
            !cur_toc_.empty()) {
            Result fr = FinalizeCurrentPack();
            if (!fr.ok()) {
                std::filesystem::remove(tmp_zstd, ec);
                return fr;
            }
        }
        if (cur_handle_ == nullptr) {
            Result orr = OpenNewPack();
            if (!orr.ok()) {
                std::filesystem::remove(tmp_zstd, ec);
                return orr;
            }
        }

        uint64_t pack_off = 0;
        Result wr = WritePayloadToCurrentPack(payload_src, 0, payload_size, pack_off);
        std::filesystem::remove(tmp_zstd, ec);
        if (!wr.ok()) return wr;

        out_entry.pack_index = cur_pack_index_;
        out_entry.offset = pack_off;

        TocEntry te;
        te.offset = pack_off;
        te.compressed_size = payload_size;
        te.raw_size = raw_size;
        te.flags = out_entry.flags;
        te.raw_sha256 = out_entry.sha256;
        te.path = rel_path;
        cur_toc_.push_back(std::move(te));
        cur_toc_est_bytes_ += toc_rec_bytes;
        return Result::Ok();
    }

    // Rare fallback: single file's compressed payload exceeds max_pack_bytes_; split into chunks across packs.
    uint64_t src_pos = 0;
    uint32_t chunk_idx = 0;
    while (src_pos < payload_size) {
        if (cur_handle_ != nullptr && !cur_toc_.empty()) {
            Result fr = FinalizeCurrentPack();
            if (!fr.ok()) {
                std::filesystem::remove(tmp_zstd, ec);
                return fr;
            }
        }
        if (cur_handle_ == nullptr) {
            Result orr = OpenNewPack();
            if (!orr.ok()) {
                std::filesystem::remove(tmp_zstd, ec);
                return orr;
            }
        }
        std::string chunk_name = rel_path + "#chunk" + std::to_string(chunk_idx++);
        uint64_t rec_sz = 64 + chunk_name.size();
        uint64_t avail = max_pack_bytes_ - cur_offset_ - cur_toc_est_bytes_ - rec_sz;
        uint64_t take = std::min<uint64_t>(payload_size - src_pos, avail);
        uint64_t pack_off = 0;
        Result wr = WritePayloadToCurrentPack(payload_src, src_pos, take, pack_off);
        if (!wr.ok()) {
            std::filesystem::remove(tmp_zstd, ec);
            return wr;
        }
        out_entry.chunks.push_back({cur_pack_index_, pack_off, take});

        TocEntry te;
        te.offset = pack_off;
        te.compressed_size = take;
        te.raw_size = raw_size;
        te.flags = out_entry.flags;
        te.raw_sha256 = out_entry.sha256;
        te.path = chunk_name;
        cur_toc_.push_back(std::move(te));
        cur_toc_est_bytes_ += rec_sz;

        src_pos += take;
        Result fr = FinalizeCurrentPack();
        if (!fr.ok()) {
            std::filesystem::remove(tmp_zstd, ec);
            return fr;
        }
    }

    std::filesystem::remove(tmp_zstd, ec);
    out_entry.pack_index = out_entry.chunks.front().pack_index;
    out_entry.offset = out_entry.chunks.front().offset;
    return Result::Ok();
}

Result PackBuilder::Finish(std::vector<PackRef>& out_packs) {
    Result fr = FinalizeCurrentPack();
    if (!fr.ok()) return fr;
    out_packs = finished_packs_;
    return Result::Ok();
}

} // namespace tsde::updater::tspd
