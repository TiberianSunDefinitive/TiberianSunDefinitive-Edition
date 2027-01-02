// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

#pragma once

#include "theatertraits.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace HdTerrain {

// s_cellHeight for a field of `side` cells (gpufield.h): 4 x 5 of it, the share masks to the right of the cells' heights.
constexpr int Cell_Height_Atlas_W(int side) { return side * 4; }
constexpr int Cell_Height_Atlas_H(int side) { return side * 5; }
constexpr int Lat_Mask_Atlas_X(int side) { return side; }
inline constexpr int LAT_MASK_ATLAS_Y = 0;
inline constexpr int LAT_MASK_W = 768;
inline constexpr int LAT_MASK_H = 384;

inline constexpr int SCALE = 4;

constexpr int World_Supersample(float zoom)
{
	return zoom > 3.001f ? 4 : zoom > 2.001f ? 3 : zoom > 1.001f ? 2 : 1;
}

// The sheet packs contain only 1x, 2x and 4x streams.
constexpr int Sheet_Density(int world_ss) { return world_ss >= 3 ? 4 : std::max(world_ss, 1); }

inline constexpr int PAGE_1X = 512;
inline constexpr int PAGE_4X = PAGE_1X * SCALE;
inline constexpr int GRID_COLS = 8;
inline constexpr int GRID_ROWS = 4;
inline constexpr int MAX_LAYERS = GRID_COLS * GRID_ROWS;
inline constexpr int MAX_PAGES = 2 * MAX_LAYERS;		// Of pictures, on a map with sheets (Plan_Tile_Layers).
// Doubling the RG8 origin leaves room below each non-sheet tile for its shore or snow mask.
constexpr int Tile_Atlas_Y(int hd_y) { return 2 * hd_y; }
inline constexpr int STOCK_Y_OFFSET = Tile_Atlas_Y(GRID_ROWS * PAGE_1X);
inline constexpr int PAD_1X = 2;
inline constexpr int PAD_4X = PAD_1X * SCALE;
inline constexpr int MIP_COUNT = 3;

inline constexpr uint8_t HDP_MAGIC[4] = { 'T', 'H', 'D', 'P' };
inline constexpr uint16_t HDP_VERSION = 1;
inline constexpr uint16_t HDP_VERSION_OVER = 2;		// The pictures lie over the ground of the sheets below.
inline constexpr uint16_t HDP_VERSION_PACKED = 3;	// The same, each of a record's three pictures a zlib stream of its own.
inline constexpr uint16_t HDP_VERSION_ZSTD = 4;		// Zstd streams; RGBA colour tiles (IsExtra <= 1) may store PNG-Sub-filtered mip 0 only (MipCount == 1).
inline constexpr uint16_t HDP_VERSION_ZSTD_1X = 5;	// Zstd streams; RGBA colour tiles may store MipCount == 2 ([comp_4x_pngsub][comp_1x_raw]) for fast 1x pan-in.

inline constexpr bool Is_Zstd_Hdp(uint16_t version)
{
	return version == HDP_VERSION_ZSTD || version == HDP_VERSION_ZSTD_1X;
}
inline constexpr size_t HDP_HEADER_BYTES = 16;
inline constexpr size_t HDP_ENTRY_BYTES = 48;
inline constexpr uint32_t HDP_ENTRIES_MAX = 262144;	// An index of 12 MB, which is read whole.
inline constexpr int HDP_PACKS_MAX = 16;				// Numbered terrain packs: terrain.hdp, terrain_2.hdp .. terrain_16.hdp.
inline constexpr uint16_t THING_MAX_1X = 1024;		// Largest 1x sprite dimension for glow_things*.hdp (drawn via sprite atlas, not tile atlas).

// The largest files taken: a theatre's pack (bounded by 32-bit unsigned DataOffset on 64-bit, signed 32-bit on 32-bit), and the loose picture of one tile.
inline constexpr uint64_t HDP_BYTES_MAX = (sizeof(size_t) >= 8) ? uint64_t(0xFFFFFFFFu) : uint64_t(0x7FFFFFFFu);
inline constexpr uint64_t LOOSE_BYTES_MAX = 64u * 1024u * 1024u;
inline constexpr int LOOSE_SLOT_MAX = 1024;

// UV inside s_cellHeight for Lat_Mask(slot, px_x, px_y).
inline void Lat_Mask_Uv(int side, int slot, int px_x, int px_y, float & out_u, float & out_v)
{
	int const sx = (slot % 16) * 48;
	int const sy = (slot / 16) * 24;
	out_u = (float(Lat_Mask_Atlas_X(side) + sx + px_x) + 0.5f) / float(Cell_Height_Atlas_W(side));
	out_v = (float(LAT_MASK_ATLAS_Y + sy + px_y) + 0.5f) / float(Cell_Height_Atlas_H(side));
}

/*
 * Best-fit multi-shelf packer constrained to square pages, a layer of 2048 x 2048 texels each, with PAD_1X border around every tile. A page
 * is 512 wide (1x) at 4x; one that holds its tiles at a lower density is wider. The pages lie in rows across the tile atlas.
 */
class PagePacker
{
public:
	static constexpr int MAX_SHELVES_PER_PAGE = 20;		// Of a page 512 wide; a wider one has as many times more.

	PagePacker(void) { Reset(); }

	void Reset(int max_layers = MAX_LAYERS, int side = PAGE_1X, int first_layer = 0)
	{
		Side = std::clamp(side, PAGE_1X, PAGE_4X);
		Columns = GRID_COLS * PAGE_1X / Side;
		ShelvesMax = MAX_SHELVES_PER_PAGE * (Side / PAGE_1X);
		MaxLayers = std::clamp(max_layers, 0, MAX_PAGES);
		FirstLayer = std::clamp(first_layer, 0, MaxLayers);
		for (int i = 0; i < MAX_PAGES; ++i) {
			Pages[i] = PageState{};
		}
	}

	int First_Layer(void) const { return FirstLayer; }
	int Max_Layers(void) const { return MaxLayers; }

	void Reset_Layer(int layer)
	{
		if (layer >= 0 && layer < MAX_PAGES) {
			Pages[layer] = PageState{};
		}
	}

	// Would Alloc find a place for a tile of this size?
	bool Has_Room(int w_1x, int h_1x) const
	{
		int const pw = w_1x + 2 * PAD_1X;
		int const ph = h_1x + 2 * PAD_1X;
		for (int layer = FirstLayer; layer < MaxLayers; ++layer) {
			PageState const & p = Pages[layer];
			if (pw <= Side && p.UsedY + ph <= Side && p.ShelfCount < ShelvesMax) {
				return true;
			}
			for (int s = 0; s < p.ShelfCount; ++s) {
				if (p.Shelves[s].CurX + pw <= Side && ph <= p.Shelves[s].H) {
					return true;
				}
			}
		}
		return false;
	}

	bool Alloc(int w_1x, int h_1x, int & out_x_1x, int & out_y_1x, int & out_layer)
	{
		int const pw = w_1x + 2 * PAD_1X;
		int const ph = h_1x + 2 * PAD_1X;
		if (w_1x <= 0 || h_1x <= 0 || pw > Side || ph > Side) {
			return false;
		}
		for (int layer = FirstLayer; layer < MaxLayers; ++layer) {
			PageState & p = Pages[layer];
			int best_s = -1;
			int best_waste = Side + 1;
			for (int s = 0; s < p.ShelfCount; ++s) {
				Shelf const & sh = p.Shelves[s];
				if (sh.CurX + pw <= Side && ph <= sh.H) {
					int const waste = sh.H - ph;
					if (waste < best_waste) {
						best_waste = waste;
						best_s = s;
					}
				}
			}
			// Only reuse a much taller shelf if waste is modest (<= 24px 1x) or no room remains to open a dedicated shelf on this page.
			if (best_s >= 0 && (best_waste <= 24 || p.UsedY + ph > Side || p.ShelfCount >= ShelvesMax)) {
				Shelf & sh = p.Shelves[best_s];
				int const qx = layer % Columns;
				int const qy = layer / Columns;
				out_x_1x = qx * Side + sh.CurX + PAD_1X;
				out_y_1x = qy * Side + sh.Y + PAD_1X;
				out_layer = layer;
				sh.CurX += pw;
				return true;
			}
			if (p.UsedY + ph <= Side && p.ShelfCount < ShelvesMax) {
				Shelf & sh = p.Shelves[p.ShelfCount++];
				sh.Y = p.UsedY;
				sh.H = ph;
				sh.CurX = pw;
				p.UsedY += ph;
				int const qx = layer % Columns;
				int const qy = layer / Columns;
				out_x_1x = qx * Side + PAD_1X;
				out_y_1x = qy * Side + sh.Y + PAD_1X;
				out_layer = layer;
				return true;
			}
			if (best_s >= 0) {
				Shelf & sh = p.Shelves[best_s];
				int const qx = layer % Columns;
				int const qy = layer / Columns;
				out_x_1x = qx * Side + sh.CurX + PAD_1X;
				out_y_1x = qy * Side + sh.Y + PAD_1X;
				out_layer = layer;
				sh.CurX += pw;
				return true;
			}
		}
		return false;
	}

private:
	struct Shelf
	{
		int Y = 0;
		int H = 0;
		int CurX = 0;
	};
	struct PageState
	{
		int UsedY = 0;
		int ShelfCount = 0;
		Shelf Shelves[MAX_SHELVES_PER_PAGE * SCALE] = {};
	};
	int Side = PAGE_1X;
	int Columns = GRID_COLS;
	int ShelvesMax = MAX_SHELVES_PER_PAGE;
	int FirstLayer = 0;
	int MaxLayers = MAX_LAYERS;
	PageState Pages[MAX_PAGES];
};

/*
 * O(1) per-tile LRU fixed-slot physical pool for uniform 48x24 base-diamond tiles.
 * Eliminates monotonic shelf fragmentation, 20% blank-layer reserve waste, and whole-page wipes:
 * every slot has identical 1x bounds (TileW x TileRows + 2*PAD_1X border) and maps directly to
 * (layer, x_1x, y_1x) in s_hdTileAtlas / s_tileAtlas coordinates for the pool's page side.
 */
class FixedSlotPool
{
public:
	static constexpr uint64_t EMPTY_KEY = ~uint64_t(0);

	struct SlotInfo
	{
		uint64_t Key = EMPTY_KEY;
		int Layer = 0;
		int X = 0;
		int Y = 0;
		uint32_t LastFrame = 0;
		bool Occupied = false;
	};

	void Reset(int first_layer, int layer_count, int side, int tile_w = 48, int tile_rows = 48)
	{
		Side = std::clamp(side, PAGE_1X, PAGE_4X);
		TileW = std::max(tile_w, 1);
		TileRows = std::max(tile_rows, 1);
		FirstLayer = std::max(first_layer, 0);
		LayerCount = std::clamp(layer_count, 0, MAX_PAGES - std::min(FirstLayer, MAX_PAGES));
		int const cell_w = TileW + 2 * PAD_1X;
		int const cell_h = TileRows + 2 * PAD_1X;
		SlotsX = Side / cell_w;
		SlotsY = Side / cell_h;
		SlotsPerLayer = SlotsX * SlotsY;
		int const cols = std::max(1, GRID_COLS * PAGE_1X / Side);
		int const total = LayerCount * SlotsPerLayer;

		Nodes.clear();
		Nodes.resize(size_t(total));
		KeyToSlot.clear();
		KeyToSlot.reserve(size_t(total) * 2u);
		LruHead = -1;
		LruTail = -1;
		FreeHead = (total > 0) ? 0 : -1;
		OccupiedCount = 0;

		for (int i = 0; i < total; ++i) {
			int const local_layer = i / SlotsPerLayer;
			int const in_layer = i % SlotsPerLayer;
			int const sx = in_layer % SlotsX;
			int const sy = in_layer / SlotsX;
			int const abs_layer = FirstLayer + local_layer;
			int const qx = abs_layer % cols;
			int const qy = abs_layer / cols;
			Node & n = Nodes[size_t(i)];
			n.Info.Key = EMPTY_KEY;
			n.Info.Layer = abs_layer;
			n.Info.X = qx * Side + sx * cell_w + PAD_1X;
			n.Info.Y = qy * Side + sy * cell_h + PAD_1X;
			n.Info.LastFrame = 0;
			n.Info.Occupied = false;
			n.Prev = -1;
			n.Next = (i + 1 < total) ? (i + 1) : -1;
		}
	}

	int Capacity(void) const { return int(Nodes.size()); }
	int Occupied_Count(void) const { return OccupiedCount; }
	int Free_Count(void) const { return int(Nodes.size()) - OccupiedCount; }
	int First_Layer(void) const { return FirstLayer; }
	int Layer_Count(void) const { return LayerCount; }
	int Slots_Per_Layer(void) const { return SlotsPerLayer; }
	int Tile_Width(void) const { return TileW; }
	int Tile_Rows(void) const { return TileRows; }
	int Page_Side(void) const { return Side; }

	bool Fits(int w_1x, int rows_1x) const
	{
		return !Nodes.empty() && w_1x > 0 && rows_1x > 0 && w_1x <= TileW && rows_1x <= TileRows;
	}

	int Find(uint64_t key) const
	{
		auto const it = KeyToSlot.find(key);
		return (it != KeyToSlot.end()) ? it->second : -1;
	}

	void Touch(int slot, uint32_t frame)
	{
		if (slot < 0 || size_t(slot) >= Nodes.size() || !Nodes[size_t(slot)].Info.Occupied) {
			return;
		}
		Nodes[size_t(slot)].Info.LastFrame = frame;
		if (slot == LruHead) {
			return;
		}
		Unlink_Lru(slot);
		Push_Lru_Head(slot);
	}

	// O(1) alloc or single-tile LRU eviction. Never evicts a slot touched in `current_frame`.
	bool Alloc_Or_Evict(uint64_t key, uint32_t current_frame, int & out_slot, uint64_t & out_evicted_key)
	{
		out_slot = -1;
		out_evicted_key = EMPTY_KEY;
		if (Nodes.empty() || key == EMPTY_KEY) {
			return false;
		}
		auto const existing = KeyToSlot.find(key);
		if (existing != KeyToSlot.end()) {
			out_slot = existing->second;
			Touch(out_slot, current_frame);
			return true;
		}
		if (FreeHead >= 0) {
			int const slot = FreeHead;
			Node & n = Nodes[size_t(slot)];
			FreeHead = n.Next;
			n.Prev = -1;
			n.Next = -1;
			n.Info.Key = key;
			n.Info.LastFrame = current_frame;
			n.Info.Occupied = true;
			++OccupiedCount;
			Push_Lru_Head(slot);
			KeyToSlot.emplace(key, slot);
			out_slot = slot;
			return true;
		}
		if (LruTail < 0 || Nodes[size_t(LruTail)].Info.LastFrame == current_frame) {
			return false;
		}
		int const victim = LruTail;
		Node & vn = Nodes[size_t(victim)];
		out_evicted_key = vn.Info.Key;
		KeyToSlot.erase(vn.Info.Key);
		Unlink_Lru(victim);
		vn.Info.Key = key;
		vn.Info.LastFrame = current_frame;
		vn.Info.Occupied = true;
		Push_Lru_Head(victim);
		KeyToSlot.emplace(key, victim);
		out_slot = victim;
		return true;
	}

	void Free_Slot(int slot)
	{
		if (slot < 0 || size_t(slot) >= Nodes.size() || !Nodes[size_t(slot)].Info.Occupied) {
			return;
		}
		Node & n = Nodes[size_t(slot)];
		KeyToSlot.erase(n.Info.Key);
		Unlink_Lru(slot);
		n.Info.Key = EMPTY_KEY;
		n.Info.LastFrame = 0;
		n.Info.Occupied = false;
		--OccupiedCount;
		n.Prev = -1;
		n.Next = FreeHead;
		FreeHead = slot;
	}

	SlotInfo const & Slot(int slot) const { return Nodes[size_t(slot)].Info; }

private:
	struct Node
	{
		SlotInfo Info;
		int Prev = -1;
		int Next = -1;
	};

	void Unlink_Lru(int slot)
	{
		Node & n = Nodes[size_t(slot)];
		if (n.Prev >= 0) {
			Nodes[size_t(n.Prev)].Next = n.Next;
		} else if (LruHead == slot) {
			LruHead = n.Next;
		}
		if (n.Next >= 0) {
			Nodes[size_t(n.Next)].Prev = n.Prev;
		} else if (LruTail == slot) {
			LruTail = n.Prev;
		}
		n.Prev = -1;
		n.Next = -1;
	}

	void Push_Lru_Head(int slot)
	{
		Node & n = Nodes[size_t(slot)];
		n.Prev = -1;
		n.Next = LruHead;
		if (LruHead >= 0) {
			Nodes[size_t(LruHead)].Prev = slot;
		} else {
			LruTail = slot;
		}
		LruHead = slot;
	}

	int Side = PAGE_1X;
	int TileW = 48;
	int TileRows = 48;
	int FirstLayer = 0;
	int LayerCount = 0;
	int SlotsX = 0;
	int SlotsY = 0;
	int SlotsPerLayer = 0;
	int LruHead = -1;
	int LruTail = -1;
	int FreeHead = -1;
	int OccupiedCount = 0;
	std::vector<Node> Nodes;
	std::unordered_map<uint64_t, int> KeyToSlot;
};

// Maps a 1x _TileAtlas base + local sub-texel coordinate to (u, v, layer) in s_hdTileAtlas.
inline bool Map_1x_To_Array_Uv(float base_x, float base_y, float sub_x, float sub_y, int allocated_layers, float & out_u, float & out_v, int & out_layer)
{
	if (base_x < 0.0f || base_y < 0.0f || base_x >= float(GRID_COLS * PAGE_1X) || base_y >= float(STOCK_Y_OFFSET)) {
		return false;
	}
	base_y *= 0.5f;	// Undo Tile_Atlas_Y, as in Hd_Sample_Rgba.
	int const qx = int(std::floor(base_x / float(PAGE_1X)));
	int const qy = int(std::floor(base_y / float(PAGE_1X)));
	int const layer = qx + qy * GRID_COLS;
	if (layer < 0 || layer >= allocated_layers) {
		return false;
	}
	out_u = (base_x - float(qx * PAGE_1X) + sub_x) / float(PAGE_1X);
	out_v = (base_y - float(qy * PAGE_1X) + sub_y) / float(PAGE_1X);
	out_layer = layer;
	return true;
}

inline void Unfilter_Png_Sub_Rgba8(uint8_t * buf, int w_px, int h_px)
{
	if (buf == nullptr || w_px <= 1 || h_px <= 0) {
		return;
	}
	size_t const stride = size_t(w_px) * 4u;
	for (int y = 0; y < h_px; ++y) {
		uint8_t * const row = buf + size_t(y) * stride;
		for (size_t x = 4u; x < stride; ++x) {
			row[x] = uint8_t(row[x] + row[x - 4u]);
		}
	}
}

inline void Box_Downsample_2x_Rgba8(uint8_t const * src, int src_w, int src_h, uint8_t * dst)
{
	if (src == nullptr || dst == nullptr || src_w <= 0 || src_h <= 0) {
		return;
	}
	int const dw = std::max(1, src_w / 2);
	int const dh = std::max(1, src_h / 2);
	for (int y = 0; y < dh; ++y) {
		int const y0 = std::min(y * 2, src_h - 1);
		int const y1 = std::min(y * 2 + 1, src_h - 1);
		for (int x = 0; x < dw; ++x) {
			int const x0 = std::min(x * 2, src_w - 1);
			int const x1 = std::min(x * 2 + 1, src_w - 1);
			uint8_t const * const p00 = src + (size_t(y0) * size_t(src_w) + size_t(x0)) * 4u;
			uint8_t const * const p10 = src + (size_t(y0) * size_t(src_w) + size_t(x1)) * 4u;
			uint8_t const * const p01 = src + (size_t(y1) * size_t(src_w) + size_t(x0)) * 4u;
			uint8_t const * const p11 = src + (size_t(y1) * size_t(src_w) + size_t(x1)) * 4u;
			uint32_t const a00 = p00[3];
			uint32_t const a10 = p10[3];
			uint32_t const a01 = p01[3];
			uint32_t const a11 = p11[3];
			uint32_t const a_sum = a00 + a10 + a01 + a11;
			uint8_t * const d = dst + (size_t(y) * size_t(dw) + size_t(x)) * 4u;
			d[3] = uint8_t((a_sum + 2u) >> 2);
			if (a_sum == 0u) {
				d[0] = d[1] = d[2] = 0u;
			} else {
				uint32_t const half = a_sum >> 1;
				for (int c = 0; c < 3; ++c) {
					uint32_t const num = uint32_t(p00[c]) * a00 + uint32_t(p10[c]) * a10
						+ uint32_t(p01[c]) * a01 + uint32_t(p11[c]) * a11 + half;
					d[c] = uint8_t(num / a_sum);
				}
			}
		}
	}
}

inline void Box_Downsample_2x(uint8_t const * src_rgba, int src_w, int src_h, std::vector<uint8_t> & dst_rgba)
{
	int const dw = std::max(1, src_w / 2);
	int const dh = std::max(1, src_h / 2);
	dst_rgba.resize(size_t(dw) * size_t(dh) * 4u);
	for (int y = 0; y < dh; ++y) {
		int const y0 = std::min(y * 2, src_h - 1);
		int const y1 = std::min(y * 2 + 1, src_h - 1);
		for (int x = 0; x < dw; ++x) {
			int const x0 = std::min(x * 2, src_w - 1);
			int const x1 = std::min(x * 2 + 1, src_w - 1);
			uint8_t const * p00 = src_rgba + (size_t(y0) * size_t(src_w) + size_t(x0)) * 4u;
			uint8_t const * p10 = src_rgba + (size_t(y0) * size_t(src_w) + size_t(x1)) * 4u;
			uint8_t const * p01 = src_rgba + (size_t(y1) * size_t(src_w) + size_t(x0)) * 4u;
			uint8_t const * p11 = src_rgba + (size_t(y1) * size_t(src_w) + size_t(x1)) * 4u;
			uint8_t * d = dst_rgba.data() + (size_t(y) * size_t(dw) + size_t(x)) * 4u;
			for (int c = 0; c < 4; ++c) {
				d[c] = uint8_t((uint32_t(p00[c]) + uint32_t(p10[c]) + uint32_t(p01[c]) + uint32_t(p11[c]) + 2u) >> 2);
			}
		}
	}
}

typedef int (*HdpUnpackFn)(char * to, int size, char const * from, int from_size);

// Single-pass decoder for packed HDP v3/v4/v5 streams (out_streams[0]=4x, [1]=2x, [2]=1x).
// Decodes HDP v4 mip0_only (packed_size[1]==0 && packed_size[2]==0) at most ONCE regardless of how many
// densities are requested, and decodes HDP v5 mip0_and_2 (packed_size[1]==0 && packed_size[2]>0) using ONLY
// the tiny raw 1x stream when only 1x is requested (or at most one 4x decode when 2x/4x are also requested).
inline bool Decode_Hdp_Mip_Chain(
	char const * packed,
	uint32_t const packed_size[3],
	uint32_t const raw_size[3],
	uint16_t w4x,
	uint16_t h4x,
	uint8_t * const out_streams[3],
	HdpUnpackFn unpack)
{
	if (packed == nullptr || unpack == nullptr) {
		return false;
	}
	bool const want0 = (out_streams[0] != nullptr);
	bool const want1 = (out_streams[1] != nullptr);
	bool const want2 = (out_streams[2] != nullptr);
	if (!want0 && !want1 && !want2) {
		return true;
	}
	bool const mip0_only = (w4x > 0u && h4x > 0u && packed_size[0] > 0u && packed_size[1] == 0u && packed_size[2] == 0u);
	bool const mip0_and_2 = (w4x > 0u && h4x > 0u && packed_size[0] > 0u && packed_size[1] == 0u && packed_size[2] > 0u);

	if (mip0_and_2 && !want0 && !want1 && want2) {
		// HDP v5 fast 1x pan-in path: inflate tiny raw 1x stream directly with zero 4x decode or unfilter.
		return unpack(reinterpret_cast<char *>(out_streams[2]), int(raw_size[2]), packed + packed_size[0], int(packed_size[2])) == int(raw_size[2]);
	}

	if (mip0_only || mip0_and_2) {
		std::vector<uint8_t> tmp0;
		uint8_t * s0 = out_streams[0];
		if (s0 == nullptr) {
			tmp0.resize(raw_size[0]);
			s0 = tmp0.data();
		}
		if (unpack(reinterpret_cast<char *>(s0), int(raw_size[0]), packed, int(packed_size[0])) != int(raw_size[0])) {
			return false;
		}
		Unfilter_Png_Sub_Rgba8(s0, int(w4x), int(h4x));
		if (want1 || (want2 && mip0_only)) {
			std::vector<uint8_t> tmp1;
			uint8_t * s1 = out_streams[1];
			if (s1 == nullptr) {
				tmp1.resize(raw_size[1]);
				s1 = tmp1.data();
			}
			Box_Downsample_2x_Rgba8(s0, int(w4x), int(h4x), s1);
			if (want2 && mip0_only) {
				Box_Downsample_2x_Rgba8(s1, std::max(1, int(w4x) / 2), std::max(1, int(h4x) / 2), out_streams[2]);
			}
		}
		if (want2 && mip0_and_2) {
			if (unpack(reinterpret_cast<char *>(out_streams[2]), int(raw_size[2]), packed + packed_size[0], int(packed_size[2])) != int(raw_size[2])) {
				return false;
			}
		}
		return true;
	}

	// Standard 3-stream record (HDP v3, IsExtra == 2 ground maps, or bent-flow motion maps).
	uint32_t off = 0u;
	for (int s = 0; s < 3; ++s) {
		if (out_streams[s] != nullptr) {
			if (packed_size[s] == 0u || raw_size[s] == 0u) {
				return false;
			}
			if (unpack(reinterpret_cast<char *>(out_streams[s]), int(raw_size[s]), packed + off, int(packed_size[s])) != int(raw_size[s])) {
				return false;
			}
		}
		off += packed_size[s];
	}
	return true;
}

// Replicates outermost edge texels into a `pad`-texel border on all four sides for bleed-free bilinear/mip sampling.
inline void Pad_Mip_Border(uint8_t const * src_rgba, int w, int h, int pad, std::vector<uint8_t> & out_rgba)
{
	int const ow = w + 2 * pad;
	int const oh = h + 2 * pad;
	out_rgba.resize(size_t(ow) * size_t(oh) * 4u);
	for (int oy = 0; oy < oh; ++oy) {
		int const sy = std::clamp(oy - pad, 0, h - 1);
		for (int ox = 0; ox < ow; ++ox) {
			int const sx = std::clamp(ox - pad, 0, w - 1);
			std::memcpy(
				out_rgba.data() + (size_t(oy) * size_t(ow) + size_t(ox)) * 4u,
				src_rgba + (size_t(sy) * size_t(w) + size_t(sx)) * 4u,
				4u);
		}
	}
}

struct HdpEntryRef
{
	char Filename[24] = {};
	uint16_t Slot = 0;
	uint8_t IsExtra = 0;
	uint8_t MipCount = 0;
	uint16_t W1x = 0;
	uint16_t H1x = 0;
	uint32_t DataOffset = 0;
	uint32_t MipBytes[3] = {};
};

inline uint16_t Read_U16_LE(uint8_t const * p)
{
	return uint16_t(uint16_t(p[0]) | (uint16_t(p[1]) << 8));
}

inline uint32_t Read_U32_LE(uint8_t const * p)
{
	return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}

inline void Upper_Ascii_Copy(char * dst, size_t cap, char const * src, size_t max_src)
{
	if (cap == 0) return;
	size_t i = 0;
	for (; i + 1 < cap && i < max_src && src[i] != '\0'; ++i) {
		dst[i] = char(std::toupper(static_cast<unsigned char>(src[i])));
	}
	dst[i] = '\0';
}

// Takes the name of a loose tile picture apart, "<STEM>_s<NN>_d.png" of a diamond or "<STEM>_s<NN>_e.png" of an extra image, in any
// case; false for every other name, and for one that is not plain ASCII.
template <typename CHAR>
inline bool Parse_Loose_Name(std::basic_string_view<CHAR> name, std::string & out_stem, int & out_slot, bool & out_extra)
{
	std::string up;
	for (CHAR const c : name) {
		if (c < CHAR(0x20) || c > CHAR(0x7E)) {
			return false;
		}
		up.push_back(char(std::toupper(int(c))));
	}
	if (up.size() < 10 || up.compare(up.size() - 4, 4, ".PNG") != 0 || up[up.size() - 6] != '_') {
		return false;
	}
	char const kind = up[up.size() - 5];
	size_t const end = up.size() - 6;
	size_t begin = end;
	while (begin > 0 && up[begin - 1] >= '0' && up[begin - 1] <= '9') {
		--begin;
	}
	if ((kind != 'D' && kind != 'E') || begin == end || end - begin > 4 || begin < 3 || up[begin - 1] != 'S' || up[begin - 2] != '_') {
		return false;
	}
	int slot = 0;
	for (size_t i = begin; i < end; ++i) {
		slot = slot * 10 + (up[i] - '0');
	}
	if (slot > LOOSE_SLOT_MAX) {
		return false;
	}
	out_stem = up.substr(0, begin - 2);
	out_slot = slot;
	out_extra = kind == 'E';
	return true;
}

// The bytes of a pack's header and table, from its header; 0 when it is no pack of that version.
inline size_t Hdp_Index_Bytes(uint8_t const * head, size_t size, uint16_t version)
{
	if (head == nullptr || size < HDP_HEADER_BYTES || std::memcmp(head, HDP_MAGIC, 4) != 0 || Read_U16_LE(head + 4) != version
		|| Read_U16_LE(head + 6) != uint16_t(SCALE) || Read_U32_LE(head + 8) > HDP_ENTRIES_MAX) {
		return 0;
	}
	return HDP_HEADER_BYTES + size_t(Read_U32_LE(head + 8)) * HDP_ENTRY_BYTES;
}

// Filename of numbered terrain pack `pack` (0 -> "terrain.hdp", 1 -> "terrain_2.hdp", ..., 7 -> "terrain_8.hdp").
inline std::string Hdp_Pack_Name(int pack)
{
	return (pack <= 0) ? std::string("terrain.hdp") : ("terrain_" + std::to_string(pack + 1) + ".hdp");
}

// True when `filename` is a shard of `<stem>.hdp` ("<stem>_<tag>.hdp", printable ASCII, case-insensitive), or of a file with another ending (ext, in capitals).
// Excludes "<stem>.hdp" itself, empty tags ("<stem>_.hdp"), and "glow_things*.hdp" when stem is "glow".
template <typename CHAR>
inline bool Is_Pack_Shard_Name(std::basic_string_view<CHAR> filename, std::string_view stem, std::string_view ext = ".HDP")
{
	std::string up;
	up.reserve(filename.size());
	for (CHAR const c : filename) {
		if (c < CHAR(0x20) || c > CHAR(0x7E)) {
			return false;
		}
		up.push_back(char(std::toupper(static_cast<unsigned char>(c))));
	}
	std::string up_stem;
	up_stem.reserve(stem.size());
	for (char const c : stem) {
		if (static_cast<unsigned char>(c) < 0x20u || static_cast<unsigned char>(c) > 0x7Eu) {
			return false;
		}
		up_stem.push_back(char(std::toupper(static_cast<unsigned char>(c))));
	}
	std::string const prefix = up_stem + "_";
	if (up_stem.empty() || up.size() <= prefix.size() + ext.size()) {
		return false;
	}
	if (up.compare(0, prefix.size(), prefix) != 0 || up.compare(up.size() - ext.size(), ext.size(), ext) != 0) {
		return false;
	}
	if (up_stem == "GLOW") {
		std::string_view const tag(up.data() + prefix.size(), up.size() - prefix.size() - ext.size());
		if (tag == "THINGS" || (tag.size() > 7u && tag.compare(0, 7u, "THINGS_") == 0)) {
			return false;
		}
	}
	return true;
}

inline bool Is_Pack_Shard_Name(std::string_view filename, std::string_view stem, std::string_view ext = ".HDP")
{
	return Is_Pack_Shard_Name<char>(filename, stem, ext);
}

struct HdpPackEntry
{
	uint16_t PackIndex = 0;
	HdpEntryRef Entry;
};

// Keeps only the last occurrence of each (Filename, Slot, IsExtra) across ordered shards so later shards override earlier ones.
inline std::vector<HdpPackEntry> Merge_Hdp_Shards(std::vector<HdpPackEntry> const & all_entries)
{
	auto make_key = [](HdpEntryRef const & r) {
		std::string key = r.Filename;
		key.push_back('/');
		key += std::to_string(r.Slot);
		key.push_back('/');
		key += std::to_string(r.IsExtra);
		return key;
	};
	std::unordered_map<std::string, size_t> last_of;
	last_of.reserve(all_entries.size());
	for (size_t i = 0; i < all_entries.size(); ++i) {
		last_of[make_key(all_entries[i].Entry)] = i;
	}
	std::vector<HdpPackEntry> merged;
	merged.reserve(last_of.size());
	for (size_t i = 0; i < all_entries.size(); ++i) {
		if (last_of[make_key(all_entries[i].Entry)] == i) {
			merged.push_back(all_entries[i]);
		}
	}
	return merged;
}

// Validates and parses the index of a 'THDP' pack of file_size bytes from its first index_size bytes. In versions 2..5 IsExtra 2 is a ground map.
// max_dim_1x bounds 1x picture dimensions: terrain tile packs use PAGE_1X - 2 * PAD_1X (508); sprite-sized glow_things packs may pass a larger cap.
inline bool Parse_Hdp_Index(uint8_t const * index, size_t index_size, uint64_t file_size, uint16_t version, std::vector<HdpEntryRef> & out_entries,
	uint16_t max_dim_1x = uint16_t(PAGE_1X - 2 * PAD_1X))
{
	out_entries.clear();
	if (version != HDP_VERSION && version != HDP_VERSION_OVER && version != HDP_VERSION_PACKED
		&& version != HDP_VERSION_ZSTD && version != HDP_VERSION_ZSTD_1X) {
		return false;
	}
	size_t const table_end = Hdp_Index_Bytes(index, index_size, version);
	if (table_end == 0 || table_end > index_size || uint64_t(table_end) > file_size) {
		return false;
	}
	size_t const count = (table_end - HDP_HEADER_BYTES) / HDP_ENTRY_BYTES;
	bool const zstd = Is_Zstd_Hdp(version);
	bool const zstd_1x = version == HDP_VERSION_ZSTD_1X;
	bool const packed = version == HDP_VERSION_PACKED || zstd;
	bool const over = version == HDP_VERSION_OVER || packed;
	out_entries.reserve(count);
	for (size_t i = 0; i < count; ++i) {
		uint8_t const * e = index + HDP_HEADER_BYTES + i * HDP_ENTRY_BYTES;
		HdpEntryRef ref;
		Upper_Ascii_Copy(ref.Filename, sizeof(ref.Filename), reinterpret_cast<char const *>(e), 24u);
		ref.Slot = Read_U16_LE(e + 24);
		ref.IsExtra = e[26];
		ref.MipCount = e[27];
		ref.W1x = Read_U16_LE(e + 28);
		ref.H1x = Read_U16_LE(e + 30);
		ref.DataOffset = Read_U32_LE(e + 32);
		ref.MipBytes[0] = Read_U32_LE(e + 36);
		ref.MipBytes[1] = Read_U32_LE(e + 40);
		ref.MipBytes[2] = Read_U32_LE(e + 44);

		// Bent-flow motion maps occupy IsExtra == 1, Slot >= 256 and store motion kind in blue channel; keep all 3 mips.
		bool const colour_tile = (ref.IsExtra == 0u) || (ref.IsExtra == 1u && ref.Slot < 256u);
		bool const mip0_only = zstd && ref.MipCount == 1u && colour_tile;
		bool const mip0_and_2 = zstd_1x && ref.MipCount == 2u && colour_tile;
		if (ref.Filename[0] == '\0' || ref.IsExtra > (over ? 2u : 1u) || (!mip0_only && !mip0_and_2 && ref.MipCount != 3u)
			|| ref.W1x == 0 || ref.H1x == 0 || ref.W1x > max_dim_1x || ref.H1x > max_dim_1x
			|| (over && ref.IsExtra != 1u && (ref.W1x != 48u || ref.H1x != 24u))) {
			out_entries.clear();
			return false;
		}
		uint64_t total = 0;
		bool sizes_ok = true;
		if (mip0_only) {
			uint64_t const raw0 = uint64_t(ref.W1x) * uint64_t(ref.H1x) * 64u;
			sizes_ok = ref.MipBytes[0] > 0u && ref.MipBytes[0] <= raw0 + raw0 / 1000u + 64u
				&& ref.MipBytes[1] == 0u && ref.MipBytes[2] == 0u;
			total = ref.MipBytes[0];
		} else if (mip0_and_2) {
			uint64_t const raw0 = uint64_t(ref.W1x) * uint64_t(ref.H1x) * 64u;
			uint64_t const raw2 = uint64_t(ref.W1x) * uint64_t(ref.H1x) * 4u;
			sizes_ok = ref.MipBytes[0] > 0u && ref.MipBytes[0] <= raw0 + raw0 / 1000u + 64u
				&& ref.MipBytes[1] == 0u
				&& ref.MipBytes[2] > 0u && ref.MipBytes[2] <= raw2 + raw2 / 1000u + 64u;
			total = uint64_t(ref.MipBytes[0]) + uint64_t(ref.MipBytes[2]);
		} else {
			for (int m = 0; m < 3; ++m) {
				uint64_t const raw = uint64_t(ref.W1x) * uint64_t(ref.H1x) * (64u >> (2 * m));
				// A stream is hardly longer than its picture, even one that does not shrink.
				sizes_ok = sizes_ok && (packed ? (ref.MipBytes[m] > 0 && ref.MipBytes[m] <= raw + raw / 1000u + 64u) : (ref.MipBytes[m] == raw));
				total += ref.MipBytes[m];
			}
		}
		if (!sizes_ok || uint64_t(ref.DataOffset) < uint64_t(table_end) || uint64_t(ref.DataOffset) + total > file_size) {
			out_entries.clear();
			return false;
		}
		out_entries.push_back(ref);
	}
	return true;
}

// Validates and parses a 'THDP' v1 binary pack index from a byte buffer without copying mip payloads.
inline bool Parse_Hdp_Index(uint8_t const * data, size_t size, std::vector<HdpEntryRef> & out_entries)
{
	return Parse_Hdp_Index(data, size, uint64_t(size), HDP_VERSION, out_entries);
}

// Loose records have no dimensions until decoded.
constexpr uint32_t Planned_Hd_Rows(bool is_extra, uint16_t h_1x)
{
	return (h_1x > 0) ? uint32_t(h_1x) : (is_extra ? 72u : 24u);
}

// Maximum RG8 rows written by Ensure_Tile_In_Atlas for a record:
// - A snow theater: only water-mask sets (W-*, WCLIFF*, WCAVE*, WSLOPE*, and MM equivalents) double rows (2 * h_1x).
// - Every other theater: only 48x24 diamonds (!is_extra && w_1x == 48 && h_1x == 24) can double rows for Precompute_Shore_Diamond;
//   extra images never double rows.
inline uint32_t Planned_Atlas_Rows(char const * filename, bool is_extra, uint16_t w_1x, uint16_t h_1x, TheaterTraitsType const & theater)
{
	uint32_t const h = Planned_Hd_Rows(is_extra, h_1x);
	if (theater.IsSnow) {
		if (filename != nullptr) {
			char up[16] = {};
			Upper_Ascii_Copy(up, sizeof(up), filename, 15u);
			if (std::strncmp(up, "W-", 2) == 0
				|| std::strncmp(up, "WCLIFF", 6) == 0
				|| std::strncmp(up, "WCAVE", 5) == 0
				|| std::strncmp(up, "WSLOPE", 6) == 0
				|| std::strncmp(up, "MW", 2) == 0) {
				return h * 2u;
			}
		}
		return h;
	}
	uint32_t const w = (w_1x > 0) ? uint32_t(w_1x) : 48u;
	if (!is_extra && w == 48u && h == 24u) {
		return h * 2u;
	}
	return h;
}

inline int Choose_Layer_Count(uint64_t total_padded_1x_area, int most = MAX_LAYERS)
{
	if (total_padded_1x_area == 0) {
		return 0;
	}
	uint64_t const usable_per_page = uint64_t(PAGE_1X) * uint64_t(PAGE_1X) * 75u / 100u;
	int const needed = int((total_padded_1x_area + usable_per_page - 1u) / usable_per_page);
	return std::clamp(std::max(needed + 1, 2), 2, most);
}

/*
 * Ground of sheets (ground.hdg of a theatre's HD folder): 2048 x 2048 pictures at 4x that repeat over the map, each the lit colour of one
 * ground and its height. The place (x, y) of the map, in cells and with its level taken out, reads every sheet at
 * Sheet_Texel, so a sheet runs on over all tiles; the tiles' pictures (terrain.hdp version 2) lie over it. ground_sheets.sh does the same
 * sums in the shader, with the numbers of SheetLook.
 */
inline constexpr uint8_t HDG_MAGIC[4] = { 'T', 'H', 'D', 'G' };
inline constexpr uint16_t HDG_VERSION = 1;		// RGBA8, the height in the alpha.
inline constexpr uint16_t HDG_VERSION_BC = 2;	// BC7 colour, then BC4 height, each with all its levels (tools/ground_compress makes it from version 1).
inline constexpr size_t HDG_HEADER_BYTES = 16;
inline constexpr size_t HDG_ENTRY_BYTES = 32;
inline constexpr int SHEETS_MAX = 32;
inline constexpr size_t HDG_INDEX_BYTES_MAX = HDG_HEADER_BYTES + size_t(SHEETS_MAX) * HDG_ENTRY_BYTES;
inline constexpr uint32_t SHEET_BYTES = uint32_t((PAGE_4X * PAGE_4X + PAGE_4X / 2 * PAGE_4X / 2 + PAGE_1X * PAGE_1X) * 4);
inline constexpr int SHEET_LEVELS = MIP_COUNT + 1;		// The levels that are read; version 1 has no last one, which is averaged from the one above.

// The 4 x 4 blocks of a level of a sheet, and of all its levels.
inline constexpr uint32_t Sheet_Blocks(int level)
{
	return uint32_t((PAGE_4X >> level) / 4) * uint32_t((PAGE_4X >> level) / 4);
}
inline constexpr uint32_t SHEET_BLOCKS = Sheet_Blocks(0) + Sheet_Blocks(1) + Sheet_Blocks(2) + Sheet_Blocks(3);
static_assert(SHEET_LEVELS == 4);
inline constexpr uint32_t BC7_BLOCK_BYTES = 16;
inline constexpr uint32_t BC4_BLOCK_BYTES = 8;
inline constexpr uint32_t SHEET_BYTES_BC = SHEET_BLOCKS * (BC7_BLOCK_BYTES + BC4_BLOCK_BYTES);
inline constexpr uint16_t HDG_SHINES = 1;		// Entry flag: the greener a texel, the less the dusk and the night darken it.

enum SheetRole
{
	ROLE_NONE,
	ROLE_CLEAR,			// 1 to 6 are the groups of the blended ground (LatBlend::Group).
	ROLE_SAND,
	ROLE_ROUGH,
	ROLE_GREEN,
	ROLE_CRYSTAL,
	ROLE_MOLD,
	ROLE_WATER,
	ROLE_SWAMP,
	ROLE_PAVE,
	ROLE_SCREE,
	ROLE_ASPHALT,
	ROLE_EARTH,
	ROLE_SNOW,
	ROLE_RIVER_BED,
	ROLE_PLOUGH,		// The grounds of fields, whose two sheets are the rows along the map's x and y.
	ROLE_STUBBLE,
	ROLE_PATH,			// Walk paths (sets 200 to 204): sheet 0 trail (dirt with gravel), sheet 1 grit (gravel with dirt).
	ROLE_COUNT
};
static_assert(ROLE_PATH == 17 && ROLE_COUNT == 18);
inline constexpr int ROLE_SHEETS = 3;			// Sheets of one role that are used.

// Of a field's second ground channel G of a ground map is the share of its second sheet.
inline constexpr bool Has_Rows(int role)
{
	return role == ROLE_PLOUGH || role == ROLE_STUBBLE;
}

// Over these second grounds channel G of a ground map is still water in the tile's own picture: wet sand, a bog, a puddle on a dirt road, a pool in a dry bed.
inline constexpr bool Holds_Pools(int role)
{
	return role == ROLE_SAND || role == ROLE_SWAMP || role == ROLE_EARTH || role == ROLE_RIVER_BED;
}

/// The most still water a ground map of that many RGBA8 bytes has at one place: 0 none, about 100 under duckweed, 255 open water.
inline uint8_t Most_Pool(uint8_t const * map, size_t bytes)
{
	uint8_t most = 0;
	for (size_t i = 0; i + 3u < bytes; i += 4u) {
		if (map[i + 1u] > most && Holds_Pools(map[i + 2u])) {
			most = map[i + 1u];
		}
	}
	return most;
}

/*
 * Channel B of a ground map that comes from no pack. Its tile has none and shows the plain ground, or, for the cells below a deck, open water
 * runs through all of the diamond and the picture over it takes no part in the waves: it is laid over them and leaves their mark.
 */
inline constexpr uint8_t MAP_NONE = 255;
inline constexpr uint8_t MAP_ON_WATER = 254;
static_assert(ROLE_COUNT <= MAP_ON_WATER);

inline void Fill_Plain_Map(uint8_t * map, size_t bytes, uint8_t role)
{
	for (size_t i = 0; i < bytes; ++i) {
		map[i] = ((i & 3u) == 2u) ? role : (((i & 3u) == 3u) ? 255 : 0);
	}
}

/// Where a pack holds what lies on the water below a cell of a deck: numbered on after the cells of the tile, in their order.
inline constexpr int Below_Slot(int slot, int cells)
{
	return cells + slot;
}

struct SheetRef
{
	char Name[17] = {};
	uint8_t Role = 0;
	uint8_t Index = 0;
	bool Shines = false;
	bool Packed = false;	// HDG_VERSION_BC.
	uint32_t DataOffset = 0;
	uint8_t File = 0;		// 0 is ground.hdg, the others are the files beside it that replace single sheets (Put_Sheets).
};

/*
 * Validates and parses the index of a 'THDG' file of file_size bytes from its first bytes. Refused without clear ground or open water, whose cells
 * would have nothing to show, unless it only replaces sheets of another file (whole false).
 */
inline bool Parse_Hdg_Index(uint8_t const * head, size_t head_size, uint64_t file_size, std::vector<SheetRef> & out_sheets, bool whole = true)
{
	out_sheets.clear();
	if (head == nullptr || head_size < HDG_HEADER_BYTES || std::memcmp(head, HDG_MAGIC, 4) != 0) {
		return false;
	}
	bool const packed = Read_U16_LE(head + 4) == HDG_VERSION_BC;
	uint32_t const sheet_bytes = packed ? SHEET_BYTES_BC : SHEET_BYTES;
	if ((!packed && Read_U16_LE(head + 4) != HDG_VERSION) || Read_U16_LE(head + 6) != uint16_t(PAGE_4X)
		|| Read_U16_LE(head + 10) != uint16_t(packed ? SHEET_LEVELS : MIP_COUNT)) {
		return false;
	}
	size_t const count = Read_U16_LE(head + 8);
	size_t const table_end = HDG_HEADER_BYTES + count * HDG_ENTRY_BYTES;
	if (count == 0 || count > size_t(SHEETS_MAX) || table_end > head_size) {
		return false;
	}
	bool seen[ROLE_COUNT][256] = {};
	for (size_t i = 0; i < count; ++i) {
		uint8_t const * e = head + HDG_HEADER_BYTES + i * HDG_ENTRY_BYTES;
		SheetRef ref;
		Upper_Ascii_Copy(ref.Name, sizeof(ref.Name), reinterpret_cast<char const *>(e), 16u);
		ref.Role = e[16];
		ref.Index = e[17];
		ref.Shines = (Read_U16_LE(e + 18) & HDG_SHINES) != 0;
		ref.Packed = packed;
		ref.DataOffset = Read_U32_LE(e + 20);
		if (ref.Role == ROLE_NONE || ref.Role >= ROLE_COUNT || seen[ref.Role][ref.Index] || Read_U32_LE(e + 24) != sheet_bytes
			|| ref.DataOffset < table_end || uint64_t(ref.DataOffset) + sheet_bytes > file_size) {
			out_sheets.clear();
			return false;
		}
		seen[ref.Role][ref.Index] = true;
		out_sheets.push_back(ref);
	}
	if (whole && (!seen[ROLE_CLEAR][0] || !seen[ROLE_WATER][0])) {
		out_sheets.clear();
		return false;
	}
	return true;
}

// Puts the sheets of a further file (ground_<name>.hdg) in the place of those of the same role and number, which are no longer read. A sheet ground.hdg does not have is left out: the video memory is planned for its own; so is one of the other version, for all sheets lie in one texture.
inline int Put_Sheets(std::vector<SheetRef> & sheets, std::vector<SheetRef> const & more, uint8_t file)
{
	int put = 0;
	for (SheetRef const & sheet : more) {
		for (SheetRef & own : sheets) {
			if (own.Role == sheet.Role && own.Index == sheet.Index && own.Packed == sheet.Packed) {
				own = sheet;
				own.File = file;
				++put;
			}
		}
	}
	return put;
}

// Leaves out the sheets of fields, for a map without any: each layer they take is one fewer for the tiles' pictures.
inline void Leave_Out_Fields(std::vector<SheetRef> & sheets)
{
	sheets.erase(std::remove_if(sheets.begin(), sheets.end(), [](SheetRef const & sheet) { return Has_Rows(sheet.Role); }), sheets.end());
}

// Leaves out the sheets of walk paths, for a map without any: frees 2 layers for tile pictures.
inline void Leave_Out_Paths(std::vector<SheetRef> & sheets)
{
	sheets.erase(std::remove_if(sheets.begin(), sheets.end(), [](SheetRef const & sheet) { return sheet.Role == ROLE_PATH; }), sheets.end());
}

// The sheets by role: At holds a place in the list the table was made from, and Missing has a bit for each role without a sheet, which shows clear ground's first.
struct SheetTable
{
	uint8_t At[ROLE_COUNT][ROLE_SHEETS] = {};
	uint32_t Missing = 0;
};

inline SheetTable Make_Sheet_Table(std::vector<SheetRef> const & sheets)
{
	int at[ROLE_COUNT][ROLE_SHEETS];
	std::fill(&at[0][0], &at[0][0] + ROLE_COUNT * ROLE_SHEETS, -1);
	for (size_t i = 0; i < sheets.size(); ++i) {
		if (sheets[i].Role < ROLE_COUNT && sheets[i].Index < ROLE_SHEETS) {
			at[sheets[i].Role][sheets[i].Index] = int(i);
		}
	}
	SheetTable table;
	for (int role = 0; role < ROLE_COUNT; ++role) {
		int const first = (at[role][0] >= 0) ? at[role][0] : std::max(at[ROLE_CLEAR][0], 0);
		if (at[role][0] < 0) {
			table.Missing |= 1u << role;
		}
		for (int i = 0; i < ROLE_SHEETS; ++i) {
			table.At[role][i] = uint8_t((at[role][0] >= 0 && at[role][i] >= 0) ? at[role][i] : first);
		}
	}
	return table;
}

// The texel of every sheet at the place (x, y) of the map, in cells and with the place's level taken out.
inline void Sheet_Texel(double x, double y, int & out_x, int & out_y)
{
	out_x = int(std::llround(std::floor((x - y) * 24.0 * SCALE))) & (PAGE_4X - 1);
	out_y = int(std::llround(std::floor((x + y) * 12.0 * SCALE))) & (PAGE_4X - 1);
}

/*
 * Tuning of the ground. A border between grounds is made by height: each one's share is raised where its sheet stands high, by RISE at a
 * half share, and grounds within BAND of the highest are mixed. The sun and the sky are those the sheets were lit with.
 */
struct SheetLook
{
	static constexpr float RISE = 0.9f;
	static constexpr float BAND = 0.05f;
	static constexpr float WATER_HEIGHT = 0.45f;		// Open water's height at its bank.
	static constexpr float BED_R = 0.50f, BED_G = 0.60f, BED_B = 0.54f;	// The gravel seen through shallow water ...
	static constexpr float BED_SHARE = 0.8f;			// ... its share at the water line ...
	static constexpr float BED_FROM = 0.35f;			// ... and the nearness to the bank where it begins.
	static constexpr float LEVEL_RISE = 0.40825f;		// One level in cell sides.
	static constexpr float SUN_X = -0.0815f, SUN_Y = 0.7387f, SUN_UP = 0.6691f;	// Toward the sun, map axes.
	static constexpr float SUN_R = 1.464f, SUN_G = 1.391f, SUN_B = 1.259f;
	static constexpr float SKY_R = 0.384f, SKY_G = 0.459f, SKY_B = 0.533f;
	static constexpr float SLOPE_REACH = 0.34f;			// A slope's light is that of its rise over this many cells to either side, so it has no crease at a cell's edge.
	static constexpr float KIND_LO = 0.42f, KIND_HI = 0.58f;		// Second sheet of role 2 by the kind noise.
	static constexpr float STAGE_LO = 0.45f, STAGE_HI = 0.70f;	// Second sheet of roles 8 and 14 by the stage noise.
	static constexpr float PATH_WAVE = 5.5f;			// Wave (cells) and smoothstep band for mixing ROLE_PATH trail/grit (ground_sheets.sh).
	static constexpr float PATH_LO = 0.36f, PATH_HI = 0.64f;
	static constexpr float KIND_WAVE = 10.0f;			// Lattice of the slow noises, cells: patches of about 16, 14 and 4 to 9 cells.
	static constexpr float STAGE_WAVE = 11.5f;
	static constexpr float MOSS_WAVE = 4.4f;
	static constexpr float NEEDLE_WAVE = 3.7f;
	static constexpr float MOSS_LO = 0.137f, MOSS_HI = 1.025f;		// Where moss and needles take over from the meadow, in standard deviations.
	static constexpr float NEEDLE_LO = 0.273f, NEEDLE_HI = 1.161f;
	static constexpr float STAGE_JITTER = 0.12f;		// A tile's own shift of the stage noise, either way.
	static constexpr float FIELD_CHANGED = 5.0f;		// Cells from Tiberium within which what grows on a farm's field is changed ...
	static constexpr float FIELD_TOUCHED = 9.0f;		// ... and touched,
	static constexpr float FIELD_UNEVEN = 1.0f;			// more or less.
	/*
	 * How steep a sheet is to the lamps: the tilt of its ground where its height changes by all of its range in one pixel at 1x. The heights are
	 * stretched to mix the grounds, so each sheet has a number of its own: concrete and asphalt lie nearly level and get the largest, sand, whose
	 * height is a noise its picture does not show, nearly none.
	 */
	static constexpr float RELIEF[ROLE_COUNT][ROLE_SHEETS] = {
		{},
		{ 8.0f, 5.0f, 12.0f },
		{ 18.0f, 2.0f, 0.0f },
		{ 7.0f, 0.0f, 0.0f },
		{ 6.5f, 0.0f, 0.0f },
		{ 9.0f, 0.0f, 0.0f },
		{ 10.0f, 0.0f, 0.0f },
		{},
		{ 7.0f, 7.0f, 0.0f },
		{ 51.0f, 0.0f, 0.0f },
		{ 9.0f, 0.0f, 0.0f },
		{ 75.0f, 0.0f, 0.0f },
		{ 24.0f, 0.0f, 0.0f },
		{ 12.0f, 0.0f, 0.0f },
		{ 18.0f, 16.0f, 0.0f },
		{ 24.0f, 24.0f, 0.0f },
		{ 24.0f, 24.0f, 0.0f },
		{ 24.0f, 24.0f, 0.0f }
	};
	static constexpr float RELIEF_MOST = 1.2f;			// The steepest tilt (a rise over its run).
	static constexpr float RELIEF_FAR = 0.0f;			// What is left of it at zoom 1, where a stone is a pixel, ...
	static constexpr float RELIEF_MIDDLE = 0.8f;		// ... and at zoom 2.
};

// The weights of `count` grounds from their shares and heights (0 .. 1); a ground without a share stays out.
inline void Height_Mix(float const * shares, float const * heights, int count, float * out_weights)
{
	float top = -9.0f;
	for (int i = 0; i < count; ++i) {
		float const s = shares[i];
		out_weights[i] = (s > 0.0f) ? s + (heights[i] - 0.5f) * 4.0f * s * (1.0f - s) * SheetLook::RISE : -9.0f;
		top = std::max(top, out_weights[i]);
	}
	float sum = 0.0f;
	for (int i = 0; i < count; ++i) {
		out_weights[i] = std::clamp((out_weights[i] - top) / SheetLook::BAND + 1.0f, 0.0f, 1.0f);
		sum += out_weights[i];
	}
	for (int i = 0; i < count; ++i) {
		out_weights[i] /= sum;
	}
}

// The light on ground that rises rise_x and rise_y levels a cell, over that on level ground, as a factor of the encoded colour.
inline void Slope_Light(float rise_x, float rise_y, float out_rgb[3])
{
	typedef SheetLook L;
	float const ax = std::abs(rise_x);
	float const ay = std::abs(rise_y);
	float const max_r = std::max(ax, ay);
	float const diag = (max_r > 1.0e-4f) ? std::clamp(std::min(ax, ay) / max_r, 0.0f, 1.0f) : 0.0f;
	float const rise_scale = L::LEVEL_RISE * (1.0f + 0.35f * diag);
	float const nx = -rise_x * rise_scale;
	float const ny = -rise_y * rise_scale;
	float const up = 1.0f / std::sqrt(nx * nx + ny * ny + 1.0f);
	float const sx_raw = L::SUN_X - 0.28f * diag;
	float const slen = std::sqrt(sx_raw * sx_raw + L::SUN_Y * L::SUN_Y + L::SUN_UP * L::SUN_UP);
	float const sx = sx_raw / slen;
	float const sy = L::SUN_Y / slen;
	float const sz = L::SUN_UP / slen;
	float const lit = std::max((nx * sx + ny * sy + sz) * up, 0.0f);
	float const sun[3] = { L::SUN_R, L::SUN_G, L::SUN_B };
	float const sky[3] = { L::SKY_R, L::SKY_G, L::SKY_B };
	for (int c = 0; c < 3; ++c) {
		out_rgb[c] = std::pow(std::max((sun[c] * lit + sky[c] * (0.5f + 0.5f * up)) / (sun[c] * sz + sky[c]), 1.0e-4f), 1.0f / 2.2f);
	}
}

inline uint32_t Mix_Hash(uint32_t h)
{
	h ^= h >> 16;
	h *= 0x7FEB352Du;
	h ^= h >> 15;
	h *= 0x846CA68Bu;
	return h ^ (h >> 16);
}

// A number of its own for each cell of the map.
inline uint32_t Place_Hash(int x, int y)
{
	return Mix_Hash(uint32_t(x) * 0x9E3779B1u + Mix_Hash(uint32_t(y) + 0x3C6EF372u));
}

// How far from Tiberium the stage of a field can still differ from the first.
inline constexpr int FIELD_REACH = int(SheetLook::FIELD_TOUCHED + SheetLook::FIELD_UNEVEN);

/// The stage of a farm's field so many cells from the nearest Tiberium; hash: Place_Hash of its cell.
inline int Field_Stage(float cells, uint32_t hash)
{
	float const d = cells + (float(hash & 0xFFFFu) * (2.0f / 65535.0f) - 1.0f) * SheetLook::FIELD_UNEVEN;
	return (d < SheetLook::FIELD_CHANGED) ? 2 : ((d < SheetLook::FIELD_TOUCHED) ? 1 : 0);
}

/*
 * The slow noises of the ground, one RGBA8 texel a cell, fixed to the map: r the kind noise u and g the stage noise v, both spread evenly
 * over 0 .. 1; b the share of clear ground that is moss, a the share of the rest that is needle floor. The shader reads them between
 * cells for the sheets, the game at one cell for the tiles' pictures, so a tile always stands on the ground it was made for.
 */
inline void Fill_Slow_Noise(uint32_t seed, int size, std::vector<uint8_t> & out_rgba)
{
	static constexpr int LATTICE = 128;
	float const waves[4] = { SheetLook::KIND_WAVE, SheetLook::STAGE_WAVE, SheetLook::MOSS_WAVE, SheetLook::NEEDLE_WAVE };
	out_rgba.assign(size_t(size) * size_t(size) * 4u, 0u);
	std::vector<float> sum(size_t(size) * size_t(size));
	std::vector<float> lattice(size_t(LATTICE) * size_t(LATTICE));
	for (int c = 0; c < 4; ++c) {
		std::fill(sum.begin(), sum.end(), 0.0f);
		for (int octave = 0; octave < 2; ++octave) {
			uint32_t const key = Mix_Hash(seed + uint32_t(c * 2 + octave) * 0x51ED270Bu);
			for (int i = 0; i < LATTICE * LATTICE; ++i) {
				int bytes = 0;
				for (uint32_t k = 0; k < 3; ++k) {
					uint32_t const h = Mix_Hash(key + uint32_t(i) * 3u + k);
					bytes += int(h & 255u) + int(h >> 8 & 255u) + int(h >> 16 & 255u) + int(h >> 24);
				}
				lattice[size_t(i)] = float(bytes - 1530) * (1.0f / 256.0f);
			}
			// Each octave lies on an axis of its own, so no patch follows the map's.
			float const angle = (octave == 0 ? 0.55f : 1.95f) + 0.7f * float(c);
			float const step = float(octave + 1) / waves[c];
			float const ux = std::cos(angle) * step;
			float const uy = std::sin(angle) * step;
			float const gain = (octave == 0) ? 0.75f : 0.4f;
			for (int y = 0; y < size; ++y) {
				for (int x = 0; x < size; ++x) {
					float const px = float(x) * ux - float(y) * uy + 4096.0f;
					float const py = float(x) * uy + float(y) * ux + 4096.0f;
					int const ix = int(px);
					int const iy = int(py);
					float const f[2] = { px - float(ix), py - float(iy) };
					float w[2][4];
					for (int k = 0; k < 2; ++k) {
						float const t = f[k];
						float const r = 1.0f - t;
						w[k][0] = r * r * r / 6.0f;
						w[k][1] = (3.0f * t * t * t - 6.0f * t * t + 4.0f) / 6.0f;
						w[k][2] = (3.0f * r * r * r - 6.0f * r * r + 4.0f) / 6.0f;
						w[k][3] = t * t * t / 6.0f;
					}
					float v = 0.0f;
					for (int j = 0; j < 4; ++j) {
						float const * const row = &lattice[size_t((iy + j) & (LATTICE - 1)) * size_t(LATTICE)];
						v += w[1][j] * (w[0][0] * row[ix & (LATTICE - 1)] + w[0][1] * row[(ix + 1) & (LATTICE - 1)]
							+ w[0][2] * row[(ix + 2) & (LATTICE - 1)] + w[0][3] * row[(ix + 3) & (LATTICE - 1)]);
					}
					sum[size_t(y) * size_t(size) + size_t(x)] += v * gain;
				}
			}
		}
		// The spline leaves 151 / 315 of the lattice's spread, so n is a normal number.
		float const scale = 1.0f / (0.479365f * 0.85f);
		float const lo = (c == 2) ? SheetLook::MOSS_LO : SheetLook::NEEDLE_LO;
		float const hi = (c == 2) ? SheetLook::MOSS_HI : SheetLook::NEEDLE_HI;
		for (size_t i = 0; i < sum.size(); ++i) {
			float const n = sum[i] * scale;
			float v = 0.5f * std::erfc(-n * 0.70710678f);
			if (c >= 2) {
				float const t = std::clamp((n - lo) / (hi - lo), 0.0f, 1.0f);
				v = t * t * (3.0f - 2.0f * t);
			}
			out_rgba[i * 4u + size_t(c)] = uint8_t(v * 255.0f + 0.5f);
		}
	}
}

/*
 * The further pictures of a tile (terrain.hdp version 2). "<STEM>~<d>[letter].<EXT>" is another picture of the tile file "<STEM>.<EXT>":
 * d is 3 times its kind plus its stage, a letter from B on another variant of the same; the file's own name is d 0 without a letter.
 */
inline constexpr int PICTURE_STAGES = 3;
inline constexpr int PICTURE_KINDS = 16;
inline constexpr int PICTURE_VARIANTS = 26;

// Takes the name of a picture apart; false when what stands after the '~' is not of that form.
inline bool Parse_Picture_Name(char const * name, std::string & out_file, int & out_d, int & out_variant)
{
	out_file.assign(name != nullptr ? name : "");
	out_d = 0;
	out_variant = 0;
	size_t const mark = out_file.find('~');
	if (mark == std::string::npos) {
		return !out_file.empty();
	}
	size_t at = mark + 1;
	int d = 0;
	size_t const digits = at;
	while (at < out_file.size() && out_file[at] >= '0' && out_file[at] <= '9' && at - digits < 2) {
		d = d * 10 + (out_file[at++] - '0');
	}
	bool const numbered = at > digits;
	int variant = 0;
	if (at < out_file.size() && out_file[at] >= 'B' && out_file[at] <= 'Z') {
		variant = out_file[at++] - 'A';
	}
	if (mark == 0 || !numbered || at >= out_file.size() || out_file[at] != '.' || d >= PICTURE_KINDS * PICTURE_STAGES || (d == 0 && variant == 0)) {
		return false;
	}
	out_file.erase(mark, at - mark);
	out_d = d;
	out_variant = variant;
	return true;
}

// The pictures of one tile file, and which row of them the tile may show whose block stands at a place of the map.
class PictureSet
{
public:
	PictureSet(void) { std::fill(&At[0][0], &At[0][0] + PICTURE_KINDS * PICTURE_STAGES * PICTURE_VARIANTS, uint8_t(NONE)); }

	// `picture` is the caller's number of it, 0 to 254.
	void Add(int d, int variant, int picture)
	{
		At[d][variant] = uint8_t(picture);
		Highest = std::max(Highest, d);
	}

	// Pictures of one kind and stage, by the caller's numbers. Which of them stands at a place says picturerow.h.
	struct Row
	{
		uint8_t const * Pictures = nullptr;
		int Count = 0;			// 0: the file has no picture.
	};

	// u and v: the kind and the stage noise at the block's place, 0 .. 1; hash: Place_Hash of it.
	Row Row_At(float u, float v, uint32_t hash) const
	{
		float const own = (float(hash >> 8 & 0xFFFFu) * (1.0f / 65535.0f) - 0.5f) * 2.0f * SheetLook::STAGE_JITTER;
		float const vv = std::clamp(v + own, 0.0f, 1.0f);
		int const kinds = Highest / PICTURE_STAGES + 1;
		int kind = std::clamp(int(u * float(kinds)), 0, kinds - 1);
		for (;;) {
			int most = PICTURE_STAGES - 1;
			while (most > 0 && At[kind * PICTURE_STAGES + most][0] == NONE) {
				--most;
			}
			int stage = std::min(int(vv * float(most + 1)), most);
			while (stage >= 0 && At[kind * PICTURE_STAGES + stage][0] == NONE) {
				--stage;
			}
			if (stage >= 0) {
				return Whole_Row(kind, stage);
			}
			if (kind == 0) {
				return Row();
			}
			kind = 0;
		}
	}

	// True when this tile carries ~1 or ~2 Tiberium-stage variants in its first kind.
	bool Has_Stages(void) const
	{
		return At[1][0] != NONE || At[2][0] != NONE;
	}

	// The same for a tile that follows the game: its first kind at this stage, or at the one before it that it has.
	Row Row_Of_Stage(int stage) const
	{
		for (stage = std::min(stage, PICTURE_STAGES - 1); stage >= 0; --stage) {
			if (At[stage][0] != NONE) {
				return Whole_Row(0, stage);
			}
		}
		return Row();
	}

private:
	Row Whole_Row(int kind, int stage) const
	{
		Row row = { At[kind * PICTURE_STAGES + stage], 1 };
		while (row.Count < PICTURE_VARIANTS && row.Pictures[row.Count] != NONE) {
			++row.Count;
		}
		return row;
	}

	static constexpr uint8_t NONE = 255;
	uint8_t At[PICTURE_KINDS * PICTURE_STAGES][PICTURE_VARIANTS];
	int Highest = 0;
};

/*
 * Video memory of a theatre with sheets. A layer of the tile array holds a page of pictures, two arrays beside it hold the colours and the heights
 * of the sheets (Sheet_Card_Bytes); the driver keeps the whole chain of mips. A page holds its pictures at 4 texels a 1x pixel and, as its next
 * levels, at 2 and 1, so every zoom step finds what it reads in the same place. At 4K a view of a map full of cliffs takes 6 pages at 2x and 16 at 1x, one of the Pacific Northwest up to 31; with too few pages the
 * pictures are held at half the density (PageDensity), and a zoom past that border reads them all again. Pages and sheets take at most
 * SHEET_ARRAY_LAYERS layers' worth (878 MB with the tile atlas); there are up to MAX_LAYERS pages where MEMORY_AMPLE is free and MAX_PAGES where
 * MEMORY_LAVISH is. MEMORY_SPARED of what is free is left to everything else.
 */
inline constexpr uint64_t LAYER_BYTES = 22369620u;
inline constexpr uint64_t PINNED_1X_RGBA_LAYER_BYTES = uint64_t(PAGE_4X) * uint64_t(PAGE_4X) * 4u;	// 16 MiB unmipped 2048x2048 RGBA8.
inline constexpr int PINNED_1X_MAX_LAYERS = 3;
inline constexpr int SHEET_ARRAY_LAYERS = 37;
inline constexpr int SHEET_PAGES_MIN = 4;
inline constexpr int SHEET_PAGES_MAX = 20;
inline constexpr int SHEET_ATLAS_ROWS = 4096;		// The rows of the tile atlas the pages lie in.
inline constexpr uint64_t MEMORY_SPARED = 384u * 1024u * 1024u;
inline constexpr uint64_t MEMORY_AMPLE = 6ull * 1024u * 1024u * 1024u;
inline constexpr uint64_t MEMORY_LAVISH = 10ull * 1024u * 1024u * 1024u;

// Total VRAM bytes of the pinned 1x base-diamond atlas (unmipped 2048x2048xL RGBA8 + matching RG8 tile atlas).
inline uint64_t Pinned_1x_Card_Bytes(int layers)
{
	if (layers <= 0) {
		return 0u;
	}
	int const rg8_w = (layers == 1) ? PAGE_4X : (PAGE_4X * 2);
	int const rg8_h = (layers <= 2) ? PAGE_4X : (PAGE_4X * 2);
	return uint64_t(layers) * PINNED_1X_RGBA_LAYER_BYTES + uint64_t(rg8_w) * uint64_t(rg8_h) * 2u;
}

// Plans the number of 2048x2048 unmipped pinned 1x base-diamond layers (1..3, ~24..72 MB total including RG8;
// capped at 1 layer = 24 MB on tight 8 GB cards to respect 4K VRAM guardrails).
inline int Plan_Pinned_1x_Layers(int unique_base_diamonds, int slots_per_layer, int64_t free_bytes, int max_layers = PINNED_1X_MAX_LAYERS)
{
	if (unique_base_diamonds <= 0 || slots_per_layer <= 0 || max_layers <= 0) {
		return 0;
	}
	int const cap = std::min(max_layers, PINNED_1X_MAX_LAYERS);
	int const needed = (unique_base_diamonds + slots_per_layer - 1) / slots_per_layer;
	int tier_cap = cap;
	if (free_bytes >= 0) {
		if (uint64_t(free_bytes) < MEMORY_SPARED + Pinned_1x_Card_Bytes(1)) {
			return 0;
		}
		if (uint64_t(free_bytes) < MEMORY_AMPLE) {
			tier_cap = std::min(cap, 1);
		} else if (uint64_t(free_bytes) < MEMORY_LAVISH) {
			tier_cap = std::min(cap, 2);
		}
	}
	return std::clamp(needed, 1, tier_cap);
}

// Splits `total_pages` of s_hdTileAtlas between the O(1) fixed-slot uniform 48x24 base-diamond pool
// (layers 0..base_layers-1) and backward-compatible shelf pages (layers base_layers..total_pages-1)
// used only for legacy IsExtra==1 raised tiles, motion/glow diamonds, and low plants.
// Reserves shelf pages for variable-height legacy IsExtra==1 tiles FIRST (at ~62.5% shelf packing
// efficiency + 2 spare pages) so heavy HDP v4 maps like PNW never starve shelf pages into false
// 4x->2x density drops or Sheets_Empty_Pages wipes. On All-3D maps (shelf_area == 0) 100% of pages
// go to the O(1) fixed-slot pool.
inline int Plan_Base_Pool_Layers(int total_pages, uint64_t base_area, uint64_t shelf_area, int page_side = PAGE_1X)
{
	if (total_pages <= 1 || base_area == 0u) {
		return 0;
	}
	if (shelf_area == 0u) {
		return total_pages;
	}
	int const side = std::clamp(page_side, PAGE_1X, PAGE_4X);
	int const cell = 48 + 2 * PAD_1X;
	int const slots_per_page = std::max(1, (side / cell) * (side / cell));
	uint64_t const slot_area = uint64_t(cell) * uint64_t(cell);
	uint64_t const base_slots = (base_area + slot_area - 1u) / slot_area;
	int const base_exact = std::max(1, int((base_slots + uint64_t(slots_per_page) - 1u) / uint64_t(slots_per_page)));

	uint64_t const page_area = uint64_t(side) * uint64_t(side);
	uint64_t const shelf_per_page = std::max<uint64_t>(1u, (page_area * 5u) / 8u);
	int const shelf_need = std::max(1, int((shelf_area + shelf_per_page - 1u) / shelf_per_page));
	int const shelf_reserve = shelf_need + 2;

	if (base_exact + shelf_reserve <= total_pages) {
		return base_exact;
	}
	if (shelf_area > base_area) {
		// Tall legacy IsExtra==1 tiles dominate and need nearly all pages: keep unified shelf pages so
		// 48x48 diamonds pack into leftover bottom strips of tall cliff pages without starving shelves.
		return 0;
	}
	int const min_shelf = std::min(2, total_pages - 1);
	int const max_base = std::min(base_exact, total_pages - min_shelf);
	int const demand = base_exact + shelf_need;
	int const prop = int((int64_t(total_pages) * base_exact + demand / 2) / demand);
	return std::clamp(prop, 1, std::max(1, max_base));
}

// Bijective O(1) velocity-steered cell order over a (cols x rows) look-ahead grid:
// prioritizes the leading edge in camera velocity direction during panning, and expands center-out when stationary.
inline void LookAhead_Cell_Index(uint32_t step, int cols, int rows, float vel_x, float vel_y, int & out_col, int & out_row)
{
	if (cols <= 0 || rows <= 0) {
		out_col = 0;
		out_row = 0;
		return;
	}
	uint32_t const count = uint32_t(cols) * uint32_t(rows);
	uint32_t const s = step % count;
	auto const center_out = [](int k, int n) -> int {
		int const mid = n / 2;
		int const delta = (k + 1) / 2;
		return ((k & 1) != 0) ? (mid - delta) : (mid + delta);
	};
	float const ax = std::fabs(vel_x);
	float const ay = std::fabs(vel_y);
	static constexpr float PAN_THRESHOLD = 80.0f;
	if (ax < PAN_THRESHOLD && ay < PAN_THRESHOLD) {
		int const r_ord = int(s / uint32_t(cols));
		int const c_ord = int(s % uint32_t(cols));
		out_row = center_out(r_ord, rows);
		out_col = center_out(c_ord, cols);
		return;
	}
	if (ax >= ay) {
		int const c_ord = int(s / uint32_t(rows));
		int const r_ord = int(s % uint32_t(rows));
		out_col = (vel_x > 0.0f) ? (cols - 1 - c_ord) : c_ord;
		out_row = (ay >= PAN_THRESHOLD) ? ((vel_y > 0.0f) ? (rows - 1 - r_ord) : r_ord) : center_out(r_ord, rows);
	} else {
		int const r_ord = int(s / uint32_t(cols));
		int const c_ord = int(s % uint32_t(cols));
		out_row = (vel_y > 0.0f) ? (rows - 1 - r_ord) : r_ord;
		out_col = (ax >= PAN_THRESHOLD) ? ((vel_x > 0.0f) ? (cols - 1 - c_ord) : c_ord) : center_out(c_ord, cols);
	}
}

// Dynamic colour table (gputerrain.cpp): 16 slots of 256 x 64 texels per band of rows; starts small and doubles on demand.
inline constexpr int LUT_SLOT_W = 256;
inline constexpr int LUT_ROWS_PER_SLOT = 64;
inline constexpr int LUT_SLOTS_PER_ROW = 16;
inline constexpr int LUT_MAX_SLOTS = 2048;
inline constexpr int LUT_FIRST_BANDS = 1;
inline constexpr int LUT_MAX_BANDS = LUT_MAX_SLOTS / LUT_SLOTS_PER_ROW;

constexpr int Lut_Slots_For_Bands(int bands)
{
	return std::clamp(bands, 0, LUT_MAX_BANDS) * LUT_SLOTS_PER_ROW;
}

constexpr int Lut_Rows_For_Bands(int bands)
{
	return std::clamp(bands, 0, LUT_MAX_BANDS) * LUT_ROWS_PER_SLOT;
}

constexpr int Lut_Bands_For_Slots(int slots)
{
	int bands = LUT_FIRST_BANDS;
	while (bands < LUT_MAX_BANDS && bands * LUT_SLOTS_PER_ROW < slots) {
		bands *= 2;
	}
	return std::min(bands, LUT_MAX_BANDS);
}

constexpr int Lut_Next_Bands(int bands)
{
	return std::min(std::max(bands, LUT_FIRST_BANDS) * 2, LUT_MAX_BANDS);
}

constexpr int64_t Lut_Texture_Bytes(int bands, bool true_colour)
{
	return int64_t(LUT_SLOT_W * LUT_SLOTS_PER_ROW) * int64_t(Lut_Rows_For_Bands(bands)) * (true_colour ? 4 : 2);
}

// Pages sized for the heaviest widest-zoom view on the map (never more than the whole map would fill).
// Keeps the peak view at or under PageDensity::FIT_AGAIN (0.60 = 0.75 packer fill * 0.80 active pages under Sheets_Keep_Room) plus 2 pages of look-ahead headroom.
inline int Choose_View_Layer_Count(uint64_t peak_view_area, int whole_map_layers, int most = MAX_PAGES)
{
	int const cap = std::min(std::clamp(whole_map_layers, SHEET_PAGES_MIN, most), most);
	if (peak_view_area == 0u) {
		return std::min(SHEET_PAGES_MIN, cap);
	}
	uint64_t const usable = uint64_t(PAGE_1X) * uint64_t(PAGE_1X) * 60u / 100u;
	int const needed = int((peak_view_area + usable - 1u) / usable) + 2;
	return std::clamp(needed, SHEET_PAGES_MIN, cap);
}

/*
 * Single-pass widest-view area scanner over screen-projected (u = x - y, v = x + y) cell coordinates.
 * Buckets items into coarse B x B blocks, deduplicates per block, and slides a conservative (ceil(win/B) + 1)-block window
 * across the map in serpentine order to upper-bound the unique tile area any continuous camera placement can see at once.
 */
class ViewWindowScanner
{
public:
	void Reset(int u_min, int u_max, int v_min, int v_max, int win_u, int win_v, int block_size = 0)
	{
		Entries.clear();
		ItemArea.clear();
		FixedArea = 0;
		UMin = u_min;
		VMin = v_min;
		int const span_u = std::max(u_max - u_min, 0);
		int const span_v = std::max(v_max - v_min, 0);
		int const max_span = std::max(span_u, span_v);
		if (block_size > 0) {
			Block = block_size;
		} else if (max_span <= 640) {
			Block = 4;
		} else if (max_span <= 960) {
			Block = 8;
		} else {
			Block = 12;
		}
		Cols = span_u / Block + 1;
		Rows = span_v / Block + 1;
		WinCols = std::clamp((std::max(win_u, 1) + Block - 1) / Block + 1, 1, Cols);
		WinRows = std::clamp((std::max(win_v, 1) + Block - 1) / Block + 1, 1, Rows);
	}

	void Set_Fixed_Area(uint64_t area) { FixedArea = area; }

	void Reserve(size_t entries, size_t items = 0)
	{
		Entries.reserve(entries);
		if (items > ItemArea.size()) {
			ItemArea.reserve(items);
		}
	}

	void Add(int u, int v, uint32_t item_id, uint32_t area)
	{
		if (area == 0u || Cols <= 0 || Rows <= 0) {
			return;
		}
		if (item_id >= ItemArea.size()) {
			ItemArea.resize(size_t(item_id) + 1u, 0u);
		}
		if (area > ItemArea[item_id]) {
			ItemArea[item_id] = area;
		}
		int const bu = std::clamp((u - UMin) / Block, 0, Cols - 1);
		int const bv = std::clamp((v - VMin) / Block, 0, Rows - 1);
		Entries.push_back(Entry{ uint32_t(bv * Cols + bu), item_id });
	}

	uint64_t Peak_Area(void)
	{
		if (Entries.empty() || Cols <= 0 || Rows <= 0) {
			return FixedArea;
		}
		if (WinCols >= Cols && WinRows >= Rows) {
			std::vector<uint8_t> seen(ItemArea.size(), 0u);
			uint64_t total = 0u;
			for (Entry const & e : Entries) {
				if (seen[e.Item] == 0u) {
					seen[e.Item] = 1u;
					total += ItemArea[e.Item];
				}
			}
			return total + FixedArea;
		}

		std::sort(Entries.begin(), Entries.end(), [](Entry const & a, Entry const & b) {
			return (a.Block != b.Block) ? (a.Block < b.Block) : (a.Item < b.Item);
		});
		Entries.erase(std::unique(Entries.begin(), Entries.end(), [](Entry const & a, Entry const & b) {
			return a.Block == b.Block && a.Item == b.Item;
		}), Entries.end());

		size_t const num_blocks = size_t(Cols) * size_t(Rows);
		std::vector<uint32_t> block_off(num_blocks + 1u, 0u);
		for (Entry const & e : Entries) {
			++block_off[size_t(e.Block) + 1u];
		}
		for (size_t b = 1; b <= num_blocks; ++b) {
			block_off[b] += block_off[b - 1u];
		}

		std::vector<uint32_t> counts(ItemArea.size(), 0u);
		uint64_t cur = 0u;
		auto const add_block = [&](int bx, int by) {
			uint32_t const b = uint32_t(by * Cols + bx);
			uint32_t const end = block_off[b + 1u];
			for (uint32_t i = block_off[b]; i < end; ++i) {
				uint32_t const id = Entries[i].Item;
				if (counts[id]++ == 0u) {
					cur += ItemArea[id];
				}
			}
		};
		auto const sub_block = [&](int bx, int by) {
			uint32_t const b = uint32_t(by * Cols + bx);
			uint32_t const end = block_off[b + 1u];
			for (uint32_t i = block_off[b]; i < end; ++i) {
				uint32_t const id = Entries[i].Item;
				if (--counts[id] == 0u) {
					cur -= ItemArea[id];
				}
			}
		};

		for (int by = 0; by < WinRows; ++by) {
			for (int bx = 0; bx < WinCols; ++bx) {
				add_block(bx, by);
			}
		}
		uint64_t peak = cur;
		int c = 0;
		for (int r = 0; r <= Rows - WinRows; ++r) {
			if (r > 0) {
				for (int bx = c; bx < c + WinCols; ++bx) {
					sub_block(bx, r - 1);
					add_block(bx, r + WinRows - 1);
				}
				peak = std::max(peak, cur);
			}
			if ((r & 1) == 0) {
				while (c + WinCols < Cols) {
					for (int by = r; by < r + WinRows; ++by) {
						sub_block(c, by);
						add_block(c + WinCols, by);
					}
					++c;
					peak = std::max(peak, cur);
				}
			} else {
				while (c > 0) {
					for (int by = r; by < r + WinRows; ++by) {
						sub_block(c + WinCols - 1, by);
						add_block(c - 1, by);
					}
					--c;
					peak = std::max(peak, cur);
				}
			}
		}
		return peak + FixedArea;
	}

private:
	struct Entry
	{
		uint32_t Block = 0;
		uint32_t Item = 0;
	};

	int UMin = 0;
	int VMin = 0;
	int Block = 4;
	int Cols = 0;
	int Rows = 0;
	int WinCols = 0;
	int WinRows = 0;
	uint64_t FixedArea = 0;
	std::vector<uint32_t> ItemArea;
	std::vector<Entry> Entries;
};

// What a sheet takes of the video memory: BC7 and BC4, or RGBA8 and R8.
inline constexpr uint64_t Sheet_Card_Bytes(bool packed)
{
	return packed ? LAYER_BYTES * 3u / 8u : LAYER_BYTES * 5u / 4u;
}

// The pages for pictures beside `sheets` sheets of sheet_bytes each when those of the map would fill `wanted`; 0 when the free memory (negative: not known) is too little for the ground at all.
inline int Plan_Tile_Layers(int sheets, int wanted, int64_t free_bytes, uint64_t sheet_bytes = LAYER_BYTES)
{
	int const taken = int((uint64_t(sheets) * sheet_bytes + LAYER_BYTES - 1u) / LAYER_BYTES);		// Layers the sheets stand for.
	bool const ample = free_bytes >= 0 && uint64_t(free_bytes) >= MEMORY_AMPLE;
	bool const lavish = free_bytes >= 0 && uint64_t(free_bytes) >= MEMORY_LAVISH;
	int most = lavish ? MAX_PAGES : (ample ? MAX_LAYERS : std::min(SHEET_ARRAY_LAYERS - taken, SHEET_PAGES_MAX));
	if (free_bytes >= 0) {
		uint64_t const usable = (uint64_t(free_bytes) > MEMORY_SPARED) ? uint64_t(free_bytes) - MEMORY_SPARED : 0u;
		most = std::min(most, int(usable / LAYER_BYTES) - taken);
	}
	if (most < SHEET_PAGES_MIN) {
		return 0;
	}
	return std::clamp(wanted, SHEET_PAGES_MIN, most);
}

// The free video memory of `most` with `used` in use, when an array of `given_back` bytes went a few frames ago at the most and `used_then` was in
// use then: the renderer frees it only after its frame, so until the numbers have fallen by as much, what is left of it counts as free.
inline int64_t Free_After_Release(int64_t most, int64_t used, int64_t used_then, int64_t given_back)
{
	int64_t const still_held = std::clamp<int64_t>(given_back - (used_then - used), 0, given_back);
	return std::max<int64_t>(most - used + still_held, 0);
}

// How wide a page is (1x) that holds pictures at a density.
inline int Page_Side(int density)
{
	return PAGE_4X / std::clamp(density, 1, SCALE);
}

// How many of `layers` layers find a place in the tile atlas as pages of that density.
inline int Page_Count(int layers, int density)
{
	int const side = Page_Side(density);
	return std::min(std::min(layers, MAX_PAGES), (GRID_COLS * PAGE_1X / side) * (SHEET_ATLAS_ROWS / side));
}

// The share of those pages that pictures of this area (1x pixels, with their borders) take.
inline float Page_Share(uint64_t area, int layers, int density)
{
	float const side = float(Page_Side(density));
	return float(area) / (side * side * float(std::max(Page_Count(layers, density), 1)));
}

// The bytes of a picture of w x h (1x) at a density.
inline uint32_t Picture_Bytes(int w, int h, int density)
{
	return uint32_t(w * density) * uint32_t(h * density) * 4u;
}

// Which of a record's three pictures, 4x, 2x and 1x one after the other, has that density, and where it begins in the record.
inline int Picture_Stream(int density)
{
	return (density >= 4) ? 0 : ((density >= 2) ? 1 : 2);
}

inline uint32_t Picture_Offset(uint32_t const bytes[3], int density)
{
	int const stream = Picture_Stream(density);
	return ((stream > 0) ? bytes[0] : 0u) + ((stream > 1) ? bytes[1] : 0u);
}

/*
 * The density of the pages: the highest, whatever density the view reads, for the lower ones are their next levels. Pages keep what has long left
 * the view beside what is in it, so full pages are packed anew. Where the pictures of a view take more than the pages hold (little video memory),
 * all are held at half the density until they take less. So a view always has all its pictures, if need be less sharp ones.
 */
class PageDensity
{
public:
	static constexpr uint32_t SETTLE = 15;		// Pages full again after fewer frames than this are too few.
	static constexpr uint32_t PAUSE = 20;		// Frames before the density goes up again.
	static constexpr float FIT = 0.75f;			// The share of the pages the packer is sure to fill,
	static constexpr float FIT_AGAIN = 0.6f;	// and what must fit for a higher density.

	int Now(void) const { return Density; }

	/// Once a frame before anything is drawn. `view`: the density the view reads; `full`: the last frame found no room for a picture or left none for the next one; `area`: what its pictures take (Page_Share), or `resized`, for the view is wider or closer now, what those of the new one will. True: the pages are to be emptied, they have the density Now() from here on.
	bool Step(uint32_t frame, int view, bool full, uint64_t area, int layers, bool resized = false)
	{
		uint32_t const age = frame - Since;
		bool const fits = Page_Share(area, layers, Density) <= FIT;
		if (view != View || resized) {
			int const before = (View != 0) ? Density : 0;
			int most = SCALE;
			while (most > 1 && Page_Share(area, layers, most) > FIT) {
				most /= 2;
			}
			View = view;
			if (before == 0 || most < Density || view > Density) {
				Density = most;
				TooMuch = (Density < view) ? area : UINT64_MAX;
			}
			if (Density == before) {
				Since = frame;
				return false;
			}
		} else if (full && Density > 1 && (!fits || age < SETTLE)) {
			Density /= 2;
			TooMuch = area;
		} else if (full) {
			if (age < SETTLE) {
				return false;
			}
		} else if (Density < View && age >= PAUSE && area <= TooMuch / 4u * 3u && Page_Share(area, layers, 2 * Density) <= FIT_AGAIN) {
			Density *= 2;
		} else {
			return false;
		}
		Since = frame;
		return true;
	}

private:
	int View = 0;
	int Density = 1;
	uint32_t Since = 0;
	uint64_t TooMuch = UINT64_MAX;	// The area that did not fit at twice the density.
};

// Side-effect-free look-ahead room check: true when another picture may be placed without exceeding PageDensity::FIT_AGAIN
// or consuming the blank pages reserved for Sheets_Keep_Room. Sets `out_evict_page` to an idle page only when no spare blank page exists.
inline bool Can_Place_Ahead(uint64_t ahead_area, int layers, int density, int pages,
	uint32_t frame, uint32_t const * page_use, uint64_t const * page_filled,
	int & out_evict_page, uint32_t idle_age = 240u, int first_page = 0)
{
	out_evict_page = -1;
	int const start = std::clamp(first_page, 0, pages);
	int const active_pages = pages - start;
	if (active_pages <= 0) {
		return false;
	}
	if (Page_Share(ahead_area, active_pages, density) > PageDensity::FIT_AGAIN) {
		return false;
	}
	int blank = 0;
	int oldest = -1;
	uint32_t age = idle_age;
	for (int i = start; i < pages; ++i) {
		uint32_t const unused = frame - page_use[i];
		if (page_filled[i] == 0u) {
			++blank;
		} else if (unused > age) {
			age = unused;
			oldest = i;
		}
	}
	if (blank > active_pages / 5 + 1) {
		return true;
	}
	out_evict_page = oldest;
	return oldest >= 0;
}

// Bounds look-ahead unpack requests in one sweep so a round never asks workers for more than a share of the unpacked LRU limit.
struct LookAheadBudget
{
	static constexpr uint64_t SHARE_NUM = 3u;
	static constexpr uint64_t SHARE_DEN = 4u;

	uint64_t RequestedBytes = 0u;

	void Reset(void) { RequestedBytes = 0u; }

	static constexpr uint64_t Cap(uint64_t unpacked_limit)
	{
		return unpacked_limit * SHARE_NUM / SHARE_DEN;
	}

	bool Can_Request(uint64_t raw_bytes, uint64_t unpacked_limit) const
	{
		if (unpacked_limit == 0u || raw_bytes == 0u) {
			return false;
		}
		uint64_t const cap = Cap(unpacked_limit);
		return raw_bytes <= cap && RequestedBytes <= cap - raw_bytes;
	}

	bool Try_Take(uint64_t raw_bytes, uint64_t unpacked_limit)
	{
		if (!Can_Request(raw_bytes, unpacked_limit)) {
			return false;
		}
		RequestedBytes += raw_bytes;
		return true;
	}
};

// Shader-equivalent linear HD lighting (neutral HD RGB * base drawer tint * band_f / mid_row * cell_tint).
inline void Light_Texel(float const hd_rgb[3], float const base_tint[3], float band_over_mid, float const cell_tint[3], float out_rgb[3])
{
	for (int c = 0; c < 3; ++c) {
		float const v = hd_rgb[c] * base_tint[c] * band_over_mid * cell_tint[c];
		out_rgb[c] = std::clamp(v, 0.0f, 1.0f);
	}
}

} // namespace HdTerrain
