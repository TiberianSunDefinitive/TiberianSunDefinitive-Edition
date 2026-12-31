// ============================================================================
// OpenTS truecolor32 - CPU cache budgets for loose .TC32 source buffers and
// expanded 2x/4x frames. Header-only maths, no engine dependencies.
// ============================================================================
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace tc32 {

struct CacheBudget {
    static constexpr uint64_t MIB = 1024ull * 1024ull;
    static constexpr uint64_t GIB = 1024ull * MIB;
    static constexpr uint64_t LOW_RAM_LIMIT = 16ull * GIB;
    static constexpr uint64_t REF_RAM = 32ull * GIB;

    static constexpr size_t SOURCE_BYTES_64 = size_t(64ull * MIB);
    static constexpr size_t SCALED_BYTES_64 = size_t(512ull * MIB);
    static constexpr size_t SOURCE_FILE_64 = size_t(64ull * MIB);
    static constexpr size_t SOURCE_BYTES_32 = size_t(32ull * MIB);
    static constexpr size_t SCALED_BYTES_32 = size_t(128ull * MIB);
    static constexpr size_t SOURCE_FILE_32 = size_t(16ull * MIB);
    static constexpr size_t SOURCE_MIN = size_t(16ull * MIB);
    static constexpr size_t SCALED_MIN = size_t(64ull * MIB);
    // Fixed small RAM budget for 2x stand-in frames of signs waiting for their sheet, evicted quickly once idle.
    static constexpr size_t SIGN_STANDIN_BYTES_64 = size_t(48ull * MIB);
    static constexpr size_t SIGN_STANDIN_BYTES_32 = size_t(16ull * MIB);
    static constexpr size_t SIGN_STANDIN_MIN = size_t(12ull * MIB);
    static constexpr uint64_t SIGN_STANDIN_IDLE_FRAMES = 30u;
    static constexpr uint64_t PROTECT_FRAMES = 120u;
    // Cap per-frame evictions in BeginFrame so a batch of warm-up frames expiring together does not stall one frame.
    static constexpr size_t EVICT_BYTES_PER_FRAME = size_t(16ull * MIB);
    static constexpr size_t EVICT_FRAMES_PER_FRAME = 64u;

    size_t source_bytes = SOURCE_BYTES_64;
    size_t source_file_bytes = SOURCE_FILE_64;
    size_t scaled_bytes = SCALED_BYTES_64;
    size_t sign_standin_bytes = SIGN_STANDIN_BYTES_64;

    // On PCs with > 16 GiB RAM (64-bit), keeps 64 MiB of loose .TC32 files and 512 MiB of expanded 2x/4x frames.
    // On PCs with <= 16 GiB RAM, scales both proportionally to total physical memory against a 32 GiB reference.
    static CacheBudget ForSystemMemory(uint64_t total_phys_bytes, bool is_64bit = (sizeof(void*) > 4)) {
        CacheBudget b;
        if (!is_64bit) {
            b.source_bytes = SOURCE_BYTES_32;
            b.source_file_bytes = SOURCE_FILE_32;
            b.scaled_bytes = SCALED_BYTES_32;
            b.sign_standin_bytes = SIGN_STANDIN_BYTES_32;
            return b;
        }
        b.source_bytes = SOURCE_BYTES_64;
        b.source_file_bytes = SOURCE_FILE_64;
        b.scaled_bytes = SCALED_BYTES_64;
        b.sign_standin_bytes = SIGN_STANDIN_BYTES_64;
        if (total_phys_bytes > 0 && total_phys_bytes <= LOW_RAM_LIMIT) {
            b.source_bytes = std::clamp<size_t>(
                static_cast<size_t>((uint64_t(SOURCE_BYTES_64) * total_phys_bytes) / REF_RAM),
                SOURCE_MIN, SOURCE_BYTES_64);
            b.scaled_bytes = std::clamp<size_t>(
                static_cast<size_t>((uint64_t(SCALED_BYTES_64) * total_phys_bytes) / REF_RAM),
                SCALED_MIN, SCALED_BYTES_64);
            b.sign_standin_bytes = std::clamp<size_t>(
                static_cast<size_t>((uint64_t(SIGN_STANDIN_BYTES_64) * total_phys_bytes) / REF_RAM),
                SIGN_STANDIN_MIN, SIGN_STANDIN_BYTES_64);
            b.source_file_bytes = std::min(b.source_file_bytes, b.source_bytes);
        }
        return b;
    }
};

}  // namespace tc32
