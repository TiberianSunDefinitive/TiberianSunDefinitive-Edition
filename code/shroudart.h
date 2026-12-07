/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rulesmatch.h"

#include <cstddef>
#include <cstdint>

class ShapeSet;

namespace ShroudArt {

namespace Detail {

inline std::uint16_t Read_U16(std::uint8_t const * p)
{
	return(static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8));
}

inline std::int16_t Read_I16(std::uint8_t const * p)
{
	return(static_cast<std::int16_t>(Read_U16(p)));
}

inline std::int32_t Read_I32(std::uint8_t const * p)
{
	std::uint32_t const v = static_cast<std::uint32_t>(p[0])
		| (static_cast<std::uint32_t>(p[1]) << 8)
		| (static_cast<std::uint32_t>(p[2]) << 16)
		| (static_cast<std::uint32_t>(p[3]) << 24);
	return(static_cast<std::int32_t>(v));
}

}	// namespace Detail

/// <summary>
/// Validates a SHROUD.SHP / FOG.SHP uncompressed ShapeSet buffer and computes a deterministic
/// 32-bit digest over its dimensions, frame rectangles, and pixel bytes.
/// </summary>
inline bool Validate_Shape_Data(std::uint8_t const * data, std::size_t size, unsigned int & digest_out)
{
	static constexpr std::size_t HEADER_BYTES = 8;
	static constexpr std::size_t RECORD_BYTES = 24;
	static constexpr std::int16_t MAX_FRAMES = 4096;
	static constexpr std::int16_t FLAG_RLE = 0x02;

	digest_out = 0u;
	if (data == nullptr || size < HEADER_BYTES) {
		return(false);
	}

	std::uint16_t const header_flags = Detail::Read_U16(data + 0);
	std::int16_t const width = Detail::Read_I16(data + 2);
	std::int16_t const height = Detail::Read_I16(data + 4);
	std::int16_t const count = Detail::Read_I16(data + 6);
	if (width <= 0 || height <= 0 || count <= 0 || count > MAX_FRAMES) {
		return(false);
	}

	std::size_t const table_end = HEADER_BYTES + static_cast<std::size_t>(count) * RECORD_BYTES;
	if (size < table_end) {
		return(false);
	}

	unsigned int digest = RulesMatch::Seed;
	digest = RulesMatch::Fold(digest, header_flags);
	digest = RulesMatch::Fold(digest, static_cast<unsigned int>(width));
	digest = RulesMatch::Fold(digest, static_cast<unsigned int>(height));
	digest = RulesMatch::Fold(digest, static_cast<unsigned int>(count));

	for (std::int16_t i = 0; i < count; ++i) {
		std::uint8_t const * rec = data + HEADER_BYTES + static_cast<std::size_t>(i) * RECORD_BYTES;
		std::int16_t const rx = Detail::Read_I16(rec + 0);
		std::int16_t const ry = Detail::Read_I16(rec + 2);
		std::int16_t const rw = Detail::Read_I16(rec + 4);
		std::int16_t const rh = Detail::Read_I16(rec + 6);
		std::int16_t const rflags = Detail::Read_I16(rec + 8);
		std::uint32_t const rcolor = static_cast<std::uint32_t>(rec[12])
			| (static_cast<std::uint32_t>(rec[13]) << 8)
			| (static_cast<std::uint32_t>(rec[14]) << 16);
		std::int32_t const rdata = Detail::Read_I32(rec + 20);

		if (rw < 0 || rh < 0 || (rflags & FLAG_RLE) != 0) {
			return(false);
		}

		digest = RulesMatch::Fold(digest, static_cast<std::uint16_t>(rx));
		digest = RulesMatch::Fold(digest, static_cast<std::uint16_t>(ry));
		digest = RulesMatch::Fold(digest, static_cast<std::uint16_t>(rw));
		digest = RulesMatch::Fold(digest, static_cast<std::uint16_t>(rh));
		digest = RulesMatch::Fold(digest, static_cast<std::uint16_t>(rflags));
		digest = RulesMatch::Fold(digest, rcolor);

		if (rdata == 0) {
			digest = RulesMatch::Fold(digest, 0u);
			continue;
		}
		if (rdata < 0) {
			return(false);
		}

		std::size_t const data_offset = static_cast<std::size_t>(rdata);
		std::size_t const pixel_bytes = static_cast<std::size_t>(rw) * static_cast<std::size_t>(rh);
		if (data_offset < table_end || data_offset > size || pixel_bytes > (size - data_offset)) {
			return(false);
		}

		digest = RulesMatch::Fold(digest, 1u);
		digest = RulesMatch::Fold(digest, static_cast<unsigned int>(pixel_bytes));
		std::uint8_t const * pixels = data + data_offset;
		for (std::size_t p = 0; p < pixel_bytes; ++p) {
			digest ^= pixels[p];
			digest *= 16777619u;
		}
	}

	digest_out = digest;
	return(true);
}

/// <summary>
/// Folds the shroud and fog validity bits and per-file digests into one 32-bit match identity.
/// </summary>
inline unsigned int Combine_Digests(bool shroud_ok, unsigned int shroud_digest, bool fog_ok, unsigned int fog_digest)
{
	unsigned int hash = RulesMatch::Seed;
	hash = RulesMatch::Fold(hash, shroud_ok ? 1u : 0u);
	hash = RulesMatch::Fold(hash, shroud_ok ? shroud_digest : 0u);
	hash = RulesMatch::Fold(hash, fog_ok ? 1u : 0u);
	hash = RulesMatch::Fold(hash, fog_ok ? fog_digest : 0u);
	return(hash);
}

/// Returns the validated SHROUD.SHP shape set (loose file first, then mixfile), or nullptr.
ShapeSet const * Shroud(void);

/// Returns the validated FOG.SHP shape set (loose file first, then mixfile), or nullptr.
ShapeSet const * Fog(void);

/// Returns the deterministic 32-bit digest of both validated shroud and fog art files.
unsigned int Digest(void);

/// Returns a monotonic revision number incremented whenever Reload() alters the loaded art.
unsigned int Revision(void);

/// Reloads SHROUD.SHP and FOG.SHP from loose files first and mixfiles second.
void Reload(void);

}	// namespace ShroudArt
