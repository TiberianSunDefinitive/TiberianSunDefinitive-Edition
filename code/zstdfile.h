/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// Thread-safe Zstandard helpers for compressed engine assets (TSM3, TC32, HDG, DDS).
namespace ZstdFile {

inline constexpr uint32_t FRAME_MAGIC = 0xFD2FB528u;	// Standard Zstandard frame magic (LE).

inline bool Is_Zstd_Frame(uint8_t const * data, size_t size)
{
	if (data == nullptr || size < 4u) {
		return false;
	}
	uint32_t const magic = uint32_t(data[0])
		| (uint32_t(data[1]) << 8)
		| (uint32_t(data[2]) << 16)
		| (uint32_t(data[3]) << 24);
	return magic == FRAME_MAGIC;
}

// 64-bit FNV-1a hash used to verify TSM3 refPrefix payloads match their source file.
inline uint64_t Hash_Fnv1a64(uint8_t const * data, size_t size)
{
	uint64_t h = 14695981039346656037ull;
	for (size_t i = 0; i < size; ++i) {
		h ^= uint64_t(data[i]);
		h *= 1099511628211ull;
	}
	return h;
}

// Decompresses a Zstandard frame into a caller-allocated buffer of exact size dst_size.
bool Decompress_Exact(uint8_t const * src, size_t src_size, uint8_t * dst, size_t dst_size);

// Decompresses a Zstandard frame using raw prefix bytes (ZSTD_DCtx_refPrefix) into dst.
bool Decompress_With_Prefix(uint8_t const * src, size_t src_size, uint8_t * dst, size_t dst_size,
	uint8_t const * prefix, size_t prefix_size);

// Decompresses a single Zstandard frame whose content size is stored in the frame header and <= max_bytes.
bool Decompress_Frame(uint8_t const * src, size_t src_size, std::vector<uint8_t> & out, size_t max_bytes);

// If bytes starts with a Zstandard frame magic, replaces it with its decompressed payload (bounded by max_bytes).
// Returns true when bytes was not Zstandard or decompressed cleanly; false on malformed/oversized Zstandard data.
bool Decompress_If_Zstd(std::vector<uint8_t> & bytes, size_t max_bytes);

// Compresses src into a single Zstandard frame with content size recorded in the header.
bool Compress(uint8_t const * src, size_t src_size, std::vector<uint8_t> & out, int level = 6);

// Compresses src using raw prefix bytes (ZSTD_CCtx_refPrefix + LDM enabled for cross-variant matching).
bool Compress_With_Prefix(uint8_t const * src, size_t src_size, uint8_t const * prefix, size_t prefix_size,
	std::vector<uint8_t> & out, int level = 6);

}	// namespace ZstdFile
