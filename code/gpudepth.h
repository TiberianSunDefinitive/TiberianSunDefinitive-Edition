/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace GpuDepth {

inline constexpr unsigned ATLAS_SIZE = 8192;
inline constexpr unsigned HEADER_BYTES = 16;
inline constexpr unsigned ENTRY_BYTES = 56;

struct Header {
	uint32_t Count = 0, IndexOffset = 0;
};

struct Entry {
	std::string Name;
	uint32_t Offset = 0, Packed = 0, Raw = 0;
	uint16_t CanvasW = 0, CanvasH = 0, Frames = 0;
	uint8_t Category = 0, Codec = 0;
	uint32_t Flags = 0;
};

struct Frame {
	uint16_t X = 0, Y = 0, W = 0, H = 0;
	float NearZ = 0, FarZ = 0;
	uint32_t Offset = 0;
};

// A v1 compression block spans every frame of one asset.
struct Block {
	std::vector<uint8_t> RGBA;
	std::vector<Frame> Frames;
};

bool Parse_Header(std::span<uint8_t const> bytes, uint64_t file_size, Header & out);
bool Parse_Index(Header const & header, std::span<uint8_t const> index, std::vector<Entry> & out);
bool Decode_Block(Entry const & entry, std::span<uint8_t const> packed, Block & out);
bool Decode_Frame(Block const & block, int index, Frame & frame, std::vector<uint8_t> & rows);

struct Shelf {
	bool Place(unsigned w, unsigned h, uint16_t & x, uint16_t & y);

private:
	// Separate open rows keep tall landmarks from consuming the space above infantry.
	static constexpr unsigned STEP = 16;
	struct Row { unsigned X = ATLAS_SIZE, Y = 0; };
	std::array<Row, ATLAS_SIZE / STEP> Rows{};
	unsigned Bottom = 0;
};

} // namespace GpuDepth

struct GpuDepthFrameInfo {
	uint16_t AtlasX = 0, AtlasY = 0;
	uint16_t CanvasW = 0, CanvasH = 0;
	uint16_t X = 0, Y = 0, W = 0, H = 0;
	float NearZ = 0, FarZ = 0;
};

namespace bgfx { struct TextureHandle; }

bool GpuDepth_Init();
void GpuDepth_Shutdown();
// Call between scenes. Invalidates all frame locations and reloads the directory index.
void GpuDepth_Reset();
// Point-sample inside the crop only. Zero means uncovered, otherwise subtract 128 for the row offset.
bool GpuDepth_Resolve_Frame(char const * asset_name, int frame_index, GpuDepthFrameInfo & out_info);
bgfx::TextureHandle GpuDepth_Atlas_Texture();
