#pragma once

#include "updater/updater_core.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace tsde::updater::tspd {

inline constexpr char kTspdMagic[8] = {'T', 'S', 'P', 'D', '0', '0', '0', '1'};
inline constexpr uint32_t kTspdVersion = 1;
inline constexpr uint64_t kTspdHeaderSize = 64;

struct PackHeader {
    uint32_t version = kTspdVersion;
    uint32_t pack_index = 0;
    uint32_t entry_count = 0;
    uint32_t flags = 0;
    uint64_t index_offset = kTspdHeaderSize;
    uint64_t index_size = 0;
};

struct TocEntry {
    uint64_t offset = 0;
    uint64_t compressed_size = 0;
    uint64_t raw_size = 0;
    uint32_t flags = 0;
    std::string raw_sha256;
    std::string path;
};

// Reads and validates a local .tspd file's 64-byte header.
Result ReadPackHeader(const std::filesystem::path& pack_path, PackHeader& out_header);

// Verifies a local .tspd file's header, footer TOC checksum, and (optionally) full-file SHA-256.
Result VerifyPackFile(
    const std::filesystem::path& pack_path,
    int32_t expected_pack_index,
    const std::string& expected_pack_sha256,
    std::vector<TocEntry>* out_entries = nullptr);

// Streaming decompression & verification of one file payload (either Zstd frame or stored raw)
// from an arbitrary compressed-byte provider into out_file_path.
// Strict checks:
//  - exact compressed_size consumed (and Zstd reaches frame end with zero trailing bytes)
//  - exact raw_size produced
//  - exact SHA-256 matches expected_sha256
using CompressedReadFn = std::function<Result(uint8_t* dst, size_t max_bytes, size_t& out_read)>;

Result DecompressAndVerifyToFile(
    const std::filesystem::path& out_file_path,
    uint64_t compressed_size,
    uint64_t expected_raw_size,
    const std::string& expected_sha256,
    uint32_t entry_flags,
    const CompressedReadFn& read_fn,
    const std::function<void(uint64_t compressed_delta)>& on_progress = nullptr,
    const CancelToken* cancel = nullptr);

// Multi-pack .tspd builder that splits packs strictly <= max_pack_bytes (default 1.8 GiB).
class PackBuilder {
public:
    PackBuilder(
        const std::filesystem::path& out_dir,
        std::string pack_prefix,
        std::string base_url,
        uint64_t max_pack_bytes,
        int zstd_level,
        int32_t start_pack_index = 0);
    ~PackBuilder();

    PackBuilder(const PackBuilder&) = delete;
    PackBuilder& operator=(const PackBuilder&) = delete;

    // Adds a file from disk into the pack sequence, computing live SHA-256 and compressing with Zstd
    // (automatically falling back to kEntryFlagStored if Zstd doesn't shrink the file).
    Result AddFile(
        const std::filesystem::path& src_file,
        const std::string& rel_path,
        uint32_t base_flags,
        ManifestEntry& out_entry);

    // Finalizes any open pack file and returns all emitted PackRefs.
    Result Finish(std::vector<PackRef>& out_packs);

private:
    Result OpenNewPack();
    Result FinalizeCurrentPack();
    Result WritePayloadToCurrentPack(
        const std::filesystem::path& payload_file,
        uint64_t payload_offset,
        uint64_t payload_size,
        uint64_t& out_pack_offset);

    std::filesystem::path out_dir_;
    std::string pack_prefix_;
    std::string base_url_;
    uint64_t max_pack_bytes_ = kDefaultMaxPackBytes;
    int zstd_level_ = 6;
    int32_t next_pack_index_ = 0;

    void* cur_handle_ = nullptr; // HANDLE
    int32_t cur_pack_index_ = -1;
    std::filesystem::path cur_pack_path_;
    std::string cur_pack_filename_;
    uint64_t cur_offset_ = 0;
    uint64_t cur_toc_est_bytes_ = 32; // trailing 32-byte TOC sha256
    std::vector<TocEntry> cur_toc_;
    std::vector<PackRef> finished_packs_;
};

} // namespace tsde::updater::tspd
