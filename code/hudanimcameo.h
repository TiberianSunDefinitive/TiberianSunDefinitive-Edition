/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure-C++ parser and tile-UV helper for GPU-compressed (BC7 / BC1) animated HUD cameo
// sprite-sheet DDS files (Cameos\<STEM>_ANIM.DDS). No bgfx or Win32 headers appear here so
// unit tests can exercise every parsing, bounds-check, and UV path directly.
//
// Container layout: standard Microsoft DDS (128-byte DDS_HEADER, plus 20-byte DX10 header
// for BC7/DX10 BC1). Optional 16-byte metadata in DDS_HEADER.dwReserved1[0..3]:
//   [0] = 'TSAC' (0x43415354)
//   [1] = (cols << 16) | rows
//   [2] = (frameCount << 16) | fps
//   [3] = flags (bit 0: ping-pong)
// When 'TSAC' is absent, defaults to 6x6 grid, 36 frames, 24 fps, looping.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

namespace HudAnimCameo {

inline constexpr uint32_t DDS_MAGIC = 0x20534444u;       // "DDS "
inline constexpr uint32_t FOURCC_DXT1 = 0x31545844u;     // "DXT1"
inline constexpr uint32_t FOURCC_DX10 = 0x30315844u;     // "DX10"
inline constexpr uint32_t TSAC_MAGIC = 0x43415354u;      // "TSAC"

inline constexpr uint32_t DXGI_FMT_BC1_UNORM = 71u;
inline constexpr uint32_t DXGI_FMT_BC1_UNORM_SRGB = 72u;
inline constexpr uint32_t DXGI_FMT_BC7_UNORM = 98u;
inline constexpr uint32_t DXGI_FMT_BC7_UNORM_SRGB = 99u;

inline constexpr uint32_t DDS_HEADER_SIZE = 124u;
inline constexpr uint32_t DDS_PF_SIZE = 32u;
inline constexpr uint32_t DDS_PF_FOURCC = 0x00000004u;

inline constexpr int MIN_ATLAS_DIM = 16;
inline constexpr int MAX_ATLAS_DIM = 4096;
inline constexpr int DEFAULT_COLS = 6;
inline constexpr int DEFAULT_ROWS = 6;
inline constexpr int DEFAULT_FRAMES = 36;
inline constexpr int DEFAULT_FPS = 24;
inline constexpr uint32_t FLAG_PINGPONG = 1u;

inline constexpr size_t GPU_VRAM_BUDGET_BYTES = 32u * 1024u * 1024u;

enum class DdsFormat : uint8_t {
	None = 0,
	BC1,
	BC7,
};

struct DdsMeta {
	DdsFormat Format = DdsFormat::None;
	int Width = 0;
	int Height = 0;
	int Cols = DEFAULT_COLS;
	int Rows = DEFAULT_ROWS;
	int FrameCount = DEFAULT_FRAMES;
	int Fps = DEFAULT_FPS;
	uint32_t Flags = 0u;
	size_t PayloadOffset = 0u;
	size_t PayloadSize = 0u;
};

inline uint32_t Read_U32(uint8_t const * p)
{
	return(static_cast<uint32_t>(p[0])
		| (static_cast<uint32_t>(p[1]) << 8)
		| (static_cast<uint32_t>(p[2]) << 16)
		| (static_cast<uint32_t>(p[3]) << 24));
}

inline void Write_U32(uint8_t * p, uint32_t v)
{
	p[0] = static_cast<uint8_t>(v & 0xFFu);
	p[1] = static_cast<uint8_t>((v >> 8) & 0xFFu);
	p[2] = static_cast<uint8_t>((v >> 16) & 0xFFu);
	p[3] = static_cast<uint8_t>((v >> 24) & 0xFFu);
}

inline bool Parse_Dds(uint8_t const * data, size_t size, DdsMeta & out)
{
	out = DdsMeta{};
	if (data == nullptr || size < 128u) {
		return(false);
	}
	if (Read_U32(data) != DDS_MAGIC) {
		return(false);
	}

	uint8_t const * const hdr = data + 4;
	if (Read_U32(hdr + 0) != DDS_HEADER_SIZE) {
		return(false);
	}
	uint32_t const height = Read_U32(hdr + 8);
	uint32_t const width = Read_U32(hdr + 12);
	if (width < static_cast<uint32_t>(MIN_ATLAS_DIM) || width > static_cast<uint32_t>(MAX_ATLAS_DIM)
		|| height < static_cast<uint32_t>(MIN_ATLAS_DIM) || height > static_cast<uint32_t>(MAX_ATLAS_DIM)
		|| (width & 3u) != 0u || (height & 3u) != 0u) {
		return(false);
	}

	// Pixel format sits at hdr + 72 (ddspf: size, flags, fourCC, ...).
	uint8_t const * const pf = hdr + 72;
	if (Read_U32(pf + 0) != DDS_PF_SIZE) {
		return(false);
	}
	uint32_t const pf_flags = Read_U32(pf + 4);
	uint32_t const fourcc = Read_U32(pf + 8);
	if ((pf_flags & DDS_PF_FOURCC) == 0u) {
		return(false);
	}

	DdsFormat fmt = DdsFormat::None;
	size_t payload_offset = 128u;
	if (fourcc == FOURCC_DXT1) {
		fmt = DdsFormat::BC1;
	} else if (fourcc == FOURCC_DX10) {
		if (size < 148u) {
			return(false);
		}
		uint32_t const dxgi_fmt = Read_U32(data + 128);
		uint32_t const dim = Read_U32(data + 132);	// D3D10_RESOURCE_DIMENSION_TEXTURE2D == 3
		if (dim != 3u) {
			return(false);
		}
		if (dxgi_fmt == DXGI_FMT_BC7_UNORM || dxgi_fmt == DXGI_FMT_BC7_UNORM_SRGB) {
			fmt = DdsFormat::BC7;
		} else if (dxgi_fmt == DXGI_FMT_BC1_UNORM || dxgi_fmt == DXGI_FMT_BC1_UNORM_SRGB) {
			fmt = DdsFormat::BC1;
		} else {
			return(false);
		}
		payload_offset = 148u;
	} else {
		return(false);
	}

	size_t const blocks_x = static_cast<size_t>(width) / 4u;
	size_t const blocks_y = static_cast<size_t>(height) / 4u;
	size_t const block_bytes = (fmt == DdsFormat::BC7) ? 16u : 8u;
	size_t const mip0_bytes = blocks_x * blocks_y * block_bytes;
	if (mip0_bytes == 0u || payload_offset > size || mip0_bytes > size - payload_offset) {
		return(false);
	}

	// Optional TSAC sprite-sheet metadata in dwReserved1[0..3] (hdr + 28..43).
	int cols = DEFAULT_COLS;
	int rows = DEFAULT_ROWS;
	int frames = DEFAULT_FRAMES;
	int fps = DEFAULT_FPS;
	uint32_t flags = 0u;
	if (Read_U32(hdr + 28) == TSAC_MAGIC) {
		uint32_t const grid = Read_U32(hdr + 32);
		uint32_t const timing = Read_U32(hdr + 36);
		flags = Read_U32(hdr + 40);
		cols = static_cast<int>((grid >> 16) & 0xFFFFu);
		rows = static_cast<int>(grid & 0xFFFFu);
		frames = static_cast<int>((timing >> 16) & 0xFFFFu);
		fps = static_cast<int>(timing & 0xFFFFu);
	}
	if (cols < 1 || cols > 32 || rows < 1 || rows > 32
		|| frames < 1 || frames > cols * rows
		|| fps < 1 || fps > 60) {
		return(false);
	}
	if ((width % static_cast<uint32_t>(cols)) != 0u || (height % static_cast<uint32_t>(rows)) != 0u) {
		return(false);
	}
	if ((width / static_cast<uint32_t>(cols)) < 16u || (height / static_cast<uint32_t>(rows)) < 16u) {
		return(false);
	}

	out.Format = fmt;
	out.Width = static_cast<int>(width);
	out.Height = static_cast<int>(height);
	out.Cols = cols;
	out.Rows = rows;
	out.FrameCount = frames;
	out.Fps = fps;
	out.Flags = flags;
	out.PayloadOffset = payload_offset;
	out.PayloadSize = mip0_bytes;
	return(true);
}

inline int Frame_Index(uint64_t time_ms, int frame_count, int fps, bool ping_pong)
{
	if (frame_count <= 1 || fps <= 0) {
		return(0);
	}
	uint64_t const tick = (time_ms * static_cast<uint64_t>(fps)) / 1000ull;
	if (!ping_pong) {
		return(static_cast<int>(tick % static_cast<uint64_t>(frame_count)));
	}
	int const span = (frame_count - 1) * 2;
	int const pos = static_cast<int>(tick % static_cast<uint64_t>(span));
	return(pos < frame_count ? pos : (span - pos));
}

// Computes texture coordinates for one sprite-sheet tile, inset by half a texel so linear
// filtering never bleeds across neighboring frames in the atlas.
inline void Frame_Uv(int frame_index, int cols, int rows, int atlas_w, int atlas_h,
	float & u0, float & v0, float & u1, float & v1)
{
	int const c = std::max(1, cols);
	int const r = std::max(1, rows);
	int const idx = std::clamp(frame_index, 0, c * r - 1);
	int const col = idx % c;
	int const row = idx / c;
	float const inv_c = 1.0f / static_cast<float>(c);
	float const inv_r = 1.0f / static_cast<float>(r);
	float const pad_u = (atlas_w > 0) ? (0.5f / static_cast<float>(atlas_w)) : 0.0f;
	float const pad_v = (atlas_h > 0) ? (0.5f / static_cast<float>(atlas_h)) : 0.0f;
	u0 = col * inv_c + pad_u;
	u1 = (col + 1) * inv_c - pad_u;
	v0 = row * inv_r + pad_v;
	v1 = (row + 1) * inv_r - pad_v;
}

inline std::string Sheet_Filename_Rel(std::string const & stem)
{
	return(std::string("Cameos\\") + stem + "_ANIM.DDS");
}

}	// namespace HudAnimCameo
