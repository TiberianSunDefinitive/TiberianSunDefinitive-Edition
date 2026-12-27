// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

/*
 * The check of an HD voxel file (HD\Voxels\*.VXL) before the game takes it. VoxelLibrary and the drawers trust the counts,
 * offsets and run lengths of a file, which is right for the game's own art and not for a file that anyone may put there.
 */
namespace HdVoxel {

inline constexpr size_t FILE_BYTES_MAX = 64u * 1024u * 1024u;

// The parts of the file, in this order (voxel.hh); between the layer headers and the infos lies the body.
inline constexpr size_t HEADER_BYTES = 32;
inline constexpr size_t PALETTE_BYTES = 2 + 256 * 3;
inline constexpr size_t LAYER_BYTES = 28;
inline constexpr size_t INFO_BYTES = 92;

inline constexpr uint32_t COUNT_MAX = 256;			// Of palettes, layers and infos each.
inline constexpr int SPANS_MAX = 1024;				// Of one column, as the GPU copy of a section allows.
inline constexpr float BOUND_MAX = 1024.0f;			// How far a layer's box may reach from its origin.
inline constexpr uint32_t EMPTY_COLUMN = 0xFFFFFFFFu;


inline uint32_t Read_U32(uint8_t const * at)
{
	return uint32_t(at[0]) | (uint32_t(at[1]) << 8) | (uint32_t(at[2]) << 16) | (uint32_t(at[3]) << 24);
}


// Follows a column of voxels upwards as the drawers do: skip, count, count voxels of two bytes, the count again.
inline bool Column_Up(uint8_t const * body, uint64_t size, uint64_t at, uint32_t height, uint32_t & voxels)
{
	uint32_t left = height;
	for (int span = 0; left > 0; ++span) {
		if (span >= SPANS_MAX || at + 2 > size) {
			return false;
		}
		uint32_t const skip = body[at];
		uint32_t const run = body[at + 1];
		if (skip + run > left) {
			return false;
		}
		left -= skip + run;
		voxels += run;
		at += 3 + uint64_t(run) * 2;
		if (at > size) {
			return false;
		}
	}
	return true;
}


// The same column from its last byte downwards.
inline bool Column_Down(uint8_t const * body, uint64_t size, uint64_t at, uint32_t height, uint32_t & voxels)
{
	uint32_t left = height;
	for (int span = 0; left > 0; ++span) {
		if (span >= SPANS_MAX || at >= size) {
			return false;
		}
		uint32_t const run = body[at];
		uint64_t const back = uint64_t(run) * 2 + 2;
		if (back > at) {
			return false;
		}
		uint32_t const skip = body[at - back];
		if (skip + run > left) {
			return false;
		}
		left -= skip + run;
		voxels += run;
		if (left > 0 && at == back) {
			return false;
		}
		at -= back + 1;
	}
	return true;
}


inline bool Info_Is_Sound(uint8_t const * info, uint8_t const * body, uint64_t size)
{
	uint64_t const start = Read_U32(info);
	uint64_t const end = Read_U32(info + 4);
	uint64_t const data = Read_U32(info + 8);
	for (int i = 0; i < 19; i++) {
		float value;
		std::memcpy(&value, info + 12 + i * 4, sizeof(value));		// Scale, transform and the two corners of the box.
		if (!std::isfinite(value) || std::fabs(value) > BOUND_MAX) {
			return false;
		}
	}
	uint32_t const width = info[88];
	uint32_t const depth = info[89];
	uint32_t const height = info[90];
	if (width == 0 || depth == 0 || height == 0 || info[91] > 4) {
		return false;
	}
	uint64_t const columns = uint64_t(width) * depth;
	if (start + columns * 4 > size || end + columns * 4 > size || data > size) {
		return false;
	}
	for (uint64_t c = 0; c < columns; c++) {
		uint32_t const first = Read_U32(body + start + c * 4);
		uint32_t const last = Read_U32(body + end + c * 4);
		if (first == EMPTY_COLUMN && last == EMPTY_COLUMN) {
			continue;
		}
		uint32_t up = 0;
		uint32_t down = 0;
		if (first == EMPTY_COLUMN || last == EMPTY_COLUMN || !Column_Up(body + data, size - data, first, height, up)
			|| !Column_Down(body + data, size - data, last, height, down) || up != down) {
			return false;
		}
	}
	return true;
}


// Whether everything the game follows in a voxel file lies inside it.
inline bool File_Is_Sound(uint8_t const * file, size_t size)
{
	if (file == nullptr || size < HEADER_BYTES || size > FILE_BYTES_MAX) {
		return false;
	}
	uint64_t const palettes = Read_U32(file + 16);
	uint64_t const layers = Read_U32(file + 20);
	uint64_t const infos = Read_U32(file + 24);
	uint64_t const body_size = Read_U32(file + 28);
	if (palettes > COUNT_MAX || layers == 0 || layers > COUNT_MAX || infos == 0 || infos > COUNT_MAX) {
		return false;
	}
	uint64_t const layers_at = HEADER_BYTES + palettes * PALETTE_BYTES;
	uint64_t const body_at = layers_at + layers * LAYER_BYTES;
	uint64_t const infos_at = body_at + body_size;
	if (infos_at + infos * INFO_BYTES > size) {
		return false;
	}
	for (uint64_t i = 0; i < layers; i++) {
		if (Read_U32(file + layers_at + i * LAYER_BYTES + 16) >= infos) {
			return false;
		}
	}
	for (uint64_t i = 0; i < infos; i++) {
		if (!Info_Is_Sound(file + infos_at + i * INFO_BYTES, file + body_at, body_size)) {
			return false;
		}
	}
	return true;
}

} // namespace HdVoxel
