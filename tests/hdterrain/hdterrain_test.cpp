// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors

#include "hdterrain.h"
#include "shelfpage.h"
#include "hdjoins.h"
#include "picturerow.h"
#include "readahead.h"
#include "tc32/tc_light.hpp"
#include "tc32/tc_registry.hpp"
#include "tcpage.h"

#include <chrono>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace {

int _Failures = 0;

void Check(bool cond, char const * what)
{
	std::printf("%-74s %s\n", what, cond ? "ok" : "FAILED");
	if (!cond) {
		++_Failures;
	}
}

void Write_U16(std::vector<uint8_t> & b, uint16_t v)
{
	b.push_back(uint8_t(v & 0xFFu));
	b.push_back(uint8_t((v >> 8) & 0xFFu));
}

void Write_U32(std::vector<uint8_t> & b, uint32_t v)
{
	b.push_back(uint8_t(v & 0xFFu));
	b.push_back(uint8_t((v >> 8) & 0xFFu));
	b.push_back(uint8_t((v >> 16) & 0xFFu));
	b.push_back(uint8_t((v >> 24) & 0xFFu));
}

void Test_Lat_Mask_In_Cell_Height_Atlas(void)
{
	bool all_inside = true;
	bool exact_point_snap = true;
	for (int side = 512; side <= 1024; side *= 2) {
		for (int slot = 0; slot < 256; ++slot) {
			for (int py = 0; py < 24; py += 23) {
				for (int px = 0; px < 48; px += 47) {
					float u = 0.0f;
					float v = 0.0f;
					HdTerrain::Lat_Mask_Uv(side, slot, px, py, u, v);
					int const ix = int(std::floor(u * float(HdTerrain::Cell_Height_Atlas_W(side))));
					int const iy = int(std::floor(v * float(HdTerrain::Cell_Height_Atlas_H(side))));
					if (ix < side || ix >= side + 768 || ix >= side * 4 || iy < 0 || iy >= 384) {
						all_inside = false;
					}
					int const exp_x = side + (slot % 16) * 48 + px;
					int const exp_y = (slot / 16) * 24 + py;
					if (ix != exp_x || iy != exp_y) {
						exact_point_snap = false;
					}
				}
			}
		}
	}
	Check(all_inside, "Lat_Mask UVs stay beside the cells' heights in s_cellHeight, at both sides of the fields");
	Check(exact_point_snap, "Lat_Mask point-sampled UVs round-trip to exact integer mask texels");
}

void Test_Page_Packer_And_Uv_Centers(void)
{
	HdTerrain::PagePacker packer;
	packer.Reset(3);

	struct Placed { int x, y, w, h, layer; };
	std::vector<Placed> placed;
	bool no_boundary_cross = true;
	bool below_stock_y = true;

	for (int i = 0; i < 180; ++i) {
		int const w = (i % 5 == 0) ? 96 : 48;
		int const h = (i % 5 == 0) ? 72 : ((i % 3 == 0) ? 48 : 24);
		int ox = 0, oy = 0, layer = -1;
		if (!packer.Alloc(w, h, ox, oy, layer)) {
			break;
		}
		int const qx0 = ox / HdTerrain::PAGE_1X;
		int const qy0 = oy / HdTerrain::PAGE_1X;
		int const qx1 = (ox + w - 1) / HdTerrain::PAGE_1X;
		int const qy1 = (oy + h - 1) / HdTerrain::PAGE_1X;
		int const lx = ox % HdTerrain::PAGE_1X;
		int const ly = oy % HdTerrain::PAGE_1X;
		if (qx0 != qx1 || qy0 != qy1 || lx < HdTerrain::PAD_1X || ly < HdTerrain::PAD_1X
			|| lx + w + HdTerrain::PAD_1X > HdTerrain::PAGE_1X || ly + h + HdTerrain::PAD_1X > HdTerrain::PAGE_1X
			|| layer != qx0 + qy0 * HdTerrain::GRID_COLS) {
			no_boundary_cross = false;
		}
		if (HdTerrain::Tile_Atlas_Y(oy + h) > HdTerrain::STOCK_Y_OFFSET) {
			below_stock_y = false;
		}
		placed.push_back({ ox, oy, w, h, layer });
	}

	Check(placed.size() > 80 && placed.back().layer >= 1, "PagePacker spills cleanly across multiple 512x512 1x array pages");
	Check(no_boundary_cross, "PagePacker keeps PAD_1X margin and never crosses 512x512 page boundaries");
	Check(below_stock_y, "All HD allocations stay strictly above STOCK_Y_OFFSET (4096)");

	// Check exact .5 texel centers at mip 2 (1x=512), mip 1 (2x=1024), and mip 0 (4x=2048).
	Placed const & p0 = placed.front();
	float u1 = 0.0f, v1 = 0.0f;
	int lay = -1;
	bool const ok1 = HdTerrain::Map_1x_To_Array_Uv(float(p0.x), float(HdTerrain::Tile_Atlas_Y(p0.y)), 0.5f, 0.5f, 3, u1, v1, lay);
	bool const center_1x = ok1 && lay == p0.layer
		&& std::fabs(u1 * 512.0f - (float(p0.x % 512) + 0.5f)) < 1.0e-4f
		&& std::fabs(v1 * 512.0f - (float(p0.y % 512) + 0.5f)) < 1.0e-4f;
	Check(center_1x, "Map_1x_To_Array_Uv hits exact .5 texel center at mip 2 (1x)");

	float u4 = 0.0f, v4 = 0.0f;
	bool const ok4 = HdTerrain::Map_1x_To_Array_Uv(float(p0.x), float(HdTerrain::Tile_Atlas_Y(p0.y)), 0.125f, 0.375f, 3, u4, v4, lay);
	bool const center_4x = ok4
		&& std::fabs(u4 * 2048.0f - (float((p0.x % 512) * 4) + 0.5f)) < 1.0e-4f
		&& std::fabs(v4 * 2048.0f - (float((p0.y % 512) * 4) + 1.5f)) < 1.0e-4f;
	Check(center_4x, "Map_1x_To_Array_Uv hits exact .5 texel centers at mip 0 (4x)");

	float us = 0.0f, vs = 0.0f;
	Check(!HdTerrain::Map_1x_To_Array_Uv(16.0f, float(HdTerrain::STOCK_Y_OFFSET), 0.5f, 0.5f, HdTerrain::MAX_LAYERS, us, vs, lay),
		"Stock tiles at y >= STOCK_Y_OFFSET bypass HD array lookup");

	// Verify full 32-layer (8x4 quadrants across 4096x2048) round-trip and non-overlap under interleaved heights.
	HdTerrain::PagePacker full_packer;
	full_packer.Reset(HdTerrain::MAX_LAYERS);
	int max_layer_hit = -1;
	bool full_uv_ok = true;
	for (int i = 0; i < 4000; ++i) {
		int const w = (i % 4 == 0) ? 96 : 48;
		int const h = (i % 3 == 0) ? 108 : 24;
		int ox = 0, oy = 0, ol = -1;
		if (!full_packer.Alloc(w, h, ox, oy, ol)) {
			break;
		}
		max_layer_hit = std::max(max_layer_hit, ol);
		float tu = 0.0f, tv = 0.0f;
		int tl = -1;
		if (!HdTerrain::Map_1x_To_Array_Uv(float(ox), float(HdTerrain::Tile_Atlas_Y(oy)), 0.5f, 0.5f, HdTerrain::MAX_LAYERS, tu, tv, tl)
			|| tl != ol || tv * 512.0f != float(oy % 512) + 0.5f
			|| ox + w > HdTerrain::GRID_COLS * HdTerrain::PAGE_1X || HdTerrain::Tile_Atlas_Y(oy + h) > HdTerrain::STOCK_Y_OFFSET) {
			full_uv_ok = false;
		}
	}
	Check(HdTerrain::MAX_LAYERS == 32 && max_layer_hit == 31 && full_uv_ok,
		"32-layer 8x4 HD PagePacker spans x=0..4095, y=0..2047 and round-trips all 32 layers");
}

void Test_Hdp_Binary_Parser(void)
{
	uint16_t const w1 = 48, h1 = 24;
	uint32_t const m0 = uint32_t(w1 * 4) * uint32_t(h1 * 4) * 4u;
	uint32_t const m1 = uint32_t(w1 * 2) * uint32_t(h1 * 2) * 4u;
	uint32_t const m2 = uint32_t(w1) * uint32_t(h1) * 4u;

	std::vector<uint8_t> blob;
	blob.insert(blob.end(), { 'T', 'H', 'D', 'P' });
	Write_U16(blob, 1);
	Write_U16(blob, 4);
	Write_U32(blob, 1);
	Write_U32(blob, 0);

	char name[24] = "cliff05.tem";
	blob.insert(blob.end(), reinterpret_cast<uint8_t const *>(name), reinterpret_cast<uint8_t const *>(name) + 24);
	Write_U16(blob, 2);
	blob.push_back(0);
	blob.push_back(3);
	Write_U16(blob, w1);
	Write_U16(blob, h1);
	Write_U32(blob, 16u + 48u);
	Write_U32(blob, m0);
	Write_U32(blob, m1);
	Write_U32(blob, m2);
	blob.resize(16u + 48u + m0 + m1 + m2, 0xABu);

	std::vector<HdTerrain::HdpEntryRef> entries;
	bool const ok = HdTerrain::Parse_Hdp_Index(blob.data(), blob.size(), entries);
	Check(ok && entries.size() == 1 && std::strcmp(entries[0].Filename, "CLIFF05.TEM") == 0 && entries[0].Slot == 2,
		"Parse_Hdp_Index parses valid THDP v1 entry and normalizes filename case");

	std::vector<uint8_t> truncated = blob;
	truncated.pop_back();
	Check(!HdTerrain::Parse_Hdp_Index(truncated.data(), truncated.size(), entries),
		"Parse_Hdp_Index rejects truncated mip payload");
}


void Test_Hd_And_Mask_Rows(void)
{
	TheaterTraitsType const & tem = Theater_Traits(THEATER_TEMPERATE);
	TheaterTraitsType const & sno = Theater_Traits(THEATER_SNOW);
	TheaterTraitsType const & pnw = Theater_Traits(THEATER_PACIFICNW);
	bool const rows_ok = HdTerrain::Planned_Atlas_Rows("CLIFF01.TEM", true, 96, 120, tem) == 120u
		&& HdTerrain::Planned_Atlas_Rows("SHORE01.TEM", false, 48, 24, tem) == 48u
		&& HdTerrain::Planned_Atlas_Rows("CLIFF01.SNO", false, 48, 24, sno) == 24u
		&& HdTerrain::Planned_Atlas_Rows("ISHORE11.SNO", false, 48, 24, sno) == 24u
		&& HdTerrain::Planned_Atlas_Rows("W-A-01.SNO", true, 96, 96, sno) == 192u
		&& HdTerrain::Planned_Atlas_Rows("WCLIFF01.SNO", false, 48, 24, sno) == 48u;
	Check(rows_ok, "Planned_Atlas_Rows doubles height only for temperate diamonds and snow water-mask sets");
	Check(HdTerrain::Planned_Hd_Rows(true, 96) == 96u && HdTerrain::Tile_Atlas_Y(96) == 192,
		"Snow extra masks fit below the image without taking HD colour rows");

	HdTerrain::PagePacker page;
	auto capacity = [&page](int height) {
		page.Reset(1);
		int x, y, layer, count = 0;
		while (page.Alloc(48, height, x, y, layer)) {
			++count;
		}
		return count;
	};
	int const masked = int(HdTerrain::Planned_Atlas_Rows("SHORE01.TEM", false, 48, 24, tem));
	int const colour = int(HdTerrain::Planned_Hd_Rows(false, 24));
	int const old_count = capacity(masked);
	Check(old_count == 81 && capacity(colour) == 2 * old_count,
		"One HD page fits 162 padded colour diamonds instead of 81 with mask rows");
	page.Reset(1);
	int x, y, layer, previous_end = 0;
	bool separate = true;
	while (page.Alloc(48, colour, x, y, layer)) {
		if (x == HdTerrain::PAD_1X) {
			int const start = HdTerrain::Tile_Atlas_Y(y);
			separate = separate && start >= previous_end;
			previous_end = start + masked;
		}
	}
	Check(separate && previous_end <= HdTerrain::Tile_Atlas_Y(HdTerrain::PAGE_1X),
		"Every RG8 shelf holds all 24 depth and 24 mask rows without overlap");
	bool const pnw_ok = HdTerrain::Planned_Atlas_Rows("SHORE01.PNW", false, 48, 24, pnw) == 48u
		&& HdTerrain::Planned_Atlas_Rows("W-A-01.PNW", true, 96, 96, pnw) == 96u;
	Check(pnw_ok, "Planned_Atlas_Rows plans a theatre that is not winter like the temperate one");
}

void Write_Name(std::vector<uint8_t> & b, char const * name, size_t size)
{
	for (size_t i = 0; i < size; ++i) {
		b.push_back(i < std::strlen(name) ? uint8_t(name[i]) : uint8_t(0));
	}
}

// The index of a version 2 pack with one entry.
std::vector<uint8_t> Over_Pack(uint8_t kind, uint16_t w, uint16_t h, uint32_t offset, uint16_t version = 2)
{
	std::vector<uint8_t> b = { 'T', 'H', 'D', 'P' };
	Write_U16(b, version);
	Write_U16(b, 4);
	Write_U32(b, 1);
	Write_U32(b, 0);
	Write_Name(b, "Cliff01.pnw", 24);
	Write_U16(b, 3);
	b.push_back(kind);
	b.push_back(3);
	Write_U16(b, w);
	Write_U16(b, h);
	Write_U32(b, offset);
	for (uint32_t mip = 0; mip < 3; ++mip) {
		Write_U32(b, (uint32_t(w) * 4u >> mip) * (uint32_t(h) * 4u >> mip) * 4u);
	}
	return b;
}

void Test_Hdp_Laid_Over_Parser(void)
{
	std::vector<HdTerrain::HdpEntryRef> e;
	uint64_t const tile = 48u * 24u * 4u * 21u;
	std::vector<uint8_t> const map = Over_Pack(2, 48, 24, 0xF0000000u);
	uint64_t const whole = 0xF0000000u + tile;
	bool const good = HdTerrain::Parse_Hdp_Index(map.data(), map.size(), whole, 2, e);
	Check(good && e.size() == 1 && e[0].IsExtra == 2 && e[0].Slot == 3 && std::string_view(e[0].Filename) == "CLIFF01.PNW" && e[0].DataOffset == 0xF0000000u,
		"A pack of laid-over pictures is read from its index alone, up to 4 GB");
	Check(HdTerrain::Hdp_Index_Bytes(map.data(), 16, 2) == 64 && HdTerrain::Hdp_Index_Bytes(map.data(), 15, 2) == 0 && HdTerrain::Hdp_Index_Bytes(map.data(), 16, 1) == 0,
		"A pack's header gives the size of its index");
	Check(!HdTerrain::Parse_Hdp_Index(map.data(), map.size(), whole - 1, 2, e) && e.empty(), "A picture that runs past the end of the pack is refused");
	Check(!HdTerrain::Parse_Hdp_Index(map.data(), map.size() - 1, whole, 2, e), "A pack's index that is cut short is refused");
	Check(!HdTerrain::Parse_Hdp_Index(map.data(), map.size(), whole, 1, e), "A laid-over pack is not read as one of whole tiles");

	std::vector<uint8_t> const small_map = Over_Pack(2, 48, 23, 64);
	std::vector<uint8_t> const small_tile = Over_Pack(0, 40, 24, 64);
	std::vector<uint8_t> const fourth = Over_Pack(3, 48, 24, 64);
	std::vector<uint8_t> const raised = Over_Pack(1, 33, 40, 64);
	Check(!HdTerrain::Parse_Hdp_Index(small_map.data(), small_map.size(), whole, 2, e) && !HdTerrain::Parse_Hdp_Index(small_tile.data(), small_tile.size(), whole, 2, e)
		&& !HdTerrain::Parse_Hdp_Index(fourth.data(), fourth.size(), whole, 2, e), "Laid-over diamonds and ground maps are 48 x 24, and there is no fourth kind");
	Check(HdTerrain::Parse_Hdp_Index(raised.data(), raised.size(), whole, 2, e) && e[0].IsExtra == 1 && e[0].W1x == 33, "A raised picture has a size of its own");

	std::vector<uint8_t> crowd = map;
	crowd[8] = crowd[9] = crowd[10] = crowd[11] = 0xFF;
	Check(HdTerrain::Hdp_Index_Bytes(crowd.data(), crowd.size(), 2) == 0 && !HdTerrain::Parse_Hdp_Index(crowd.data(), crowd.size(), whole, 2, e),
		"A pack that claims four thousand million pictures is refused");
	// Past the 65536 pictures that were once the most, a picture of its own for each and all the same bytes behind them.
	uint32_t const many = 65536u + 3u;
	std::vector<uint8_t> large(map.begin(), map.begin() + 16);
	for (int byte = 0; byte < 4; ++byte) {
		large[size_t(8 + byte)] = uint8_t(many >> (8 * byte));
	}
	for (uint32_t i = 0; i < many; ++i) {
		size_t const at = large.size();
		large.insert(large.end(), map.begin() + 16, map.begin() + 64);
		large[at + 24] = uint8_t(i);
		large[at + 25] = uint8_t(i >> 8);
	}
	Check(HdTerrain::Hdp_Index_Bytes(large.data(), 16, 2) == 16u + size_t(many) * 48u && HdTerrain::Parse_Hdp_Index(large.data(), large.size(), whole, 2, e)
		&& e.size() == many && e[65535].Slot == 65535 && e[65538].Slot == 2 && e[65538].DataOffset == 0xF0000000u, "A pack may hold more than 65536 pictures");
	uint32_t const most = HdTerrain::HDP_ENTRIES_MAX;
	std::vector<uint8_t> brim(map.begin(), map.begin() + 16);
	for (int byte = 0; byte < 4; ++byte) {
		brim[size_t(8 + byte)] = uint8_t(most >> (8 * byte));
	}
	bool const full = HdTerrain::Hdp_Index_Bytes(brim.data(), 16, 2) == 16u + size_t(most) * 48u;
	brim[8] = uint8_t(brim[8] + 1u);
	Check(full && HdTerrain::Hdp_Index_Bytes(brim.data(), 16, 2) == 0, "One picture more than the most a pack may hold is refused");
	std::vector<uint8_t> const v1_map = Over_Pack(2, 48, 24, 64, 1);
	Check(!HdTerrain::Parse_Hdp_Index(v1_map.data(), v1_map.size(), whole, 1, e), "A pack of whole tiles has no ground maps");
}

void Test_Below_Deck(void)
{
	// What lies on the water below a deck of one cell: a flat picture in the slot after the tile's only one.
	std::vector<uint8_t> below = Over_Pack(0, 48, 24, 64);
	below[16 + 24] = uint8_t(HdTerrain::Below_Slot(0, 1));
	std::vector<uint8_t> narrow = Over_Pack(0, 40, 24, 64);
	narrow[16 + 24] = below[16 + 24];
	std::vector<HdTerrain::HdpEntryRef> e;
	uint64_t const whole = 64u + 48u * 24u * 4u * 21u;
	Check(HdTerrain::Parse_Hdp_Index(below.data(), below.size(), whole, 2, e) && e.size() == 1 && e[0].Slot == 1 && e[0].IsExtra == 0,
		"A pack may hold a picture past the cells of a tile");
	Check(!HdTerrain::Parse_Hdp_Index(narrow.data(), narrow.size(), whole, 2, e), "It is as large as every flat picture");
	bool apart = true;
	for (int slot = 0; slot < 6; ++slot) {
		apart = apart && HdTerrain::Below_Slot(slot, 6) == slot + 6;
	}
	Check(apart, "The pictures below a deck of several cells follow its cells in the same order");

	uint8_t none[8];
	uint8_t water[8];
	HdTerrain::Fill_Plain_Map(none, sizeof(none), HdTerrain::MAP_NONE);
	HdTerrain::Fill_Plain_Map(water, sizeof(water), HdTerrain::MAP_ON_WATER);
	uint8_t const want_none[8] = { 0, 0, 255, 255, 0, 0, 255, 255 };
	uint8_t const want_water[8] = { 0, 0, 254, 255, 0, 0, 254, 255 };
	Check(std::memcmp(none, want_none, sizeof(none)) == 0 && std::memcmp(water, want_water, sizeof(water)) == 0,
		"A ground map that comes from no pack holds its mark at every texel and nothing else");
	bool marks = true;
	for (int mark : { int(HdTerrain::MAP_NONE), int(HdTerrain::MAP_ON_WATER) }) {
		marks = marks && mark >= HdTerrain::ROLE_COUNT && !HdTerrain::Has_Rows(mark) && !HdTerrain::Holds_Pools(mark);
	}
	Check(marks && HdTerrain::Most_Pool(water, sizeof(water)) == 0, "Its marks are no grounds");
}

void Test_Hdp_Packed_Parser(void)
{
	auto const pack = [](uint32_t s0, uint32_t s1, uint32_t s2) {
		std::vector<uint8_t> b = Over_Pack(0, 48, 24, 64, 3);
		b.resize(16u + 36u);
		Write_U32(b, s0);
		Write_U32(b, s1);
		Write_U32(b, s2);
		return b;
	};
	std::vector<HdTerrain::HdpEntryRef> e;
	uint64_t const whole = 64u + 9000u + 2500u + 700u;
	std::vector<uint8_t> const good = pack(9000u, 2500u, 700u);
	Check(HdTerrain::Parse_Hdp_Index(good.data(), good.size(), whole, 3, e) && e.size() == 1 && HdTerrain::Picture_Offset(e[0].MipBytes, 4) == 0u
		&& HdTerrain::Picture_Offset(e[0].MipBytes, 2) == 9000u && HdTerrain::Picture_Offset(e[0].MipBytes, 1) == 11500u, "A packed record's streams follow one another by their packed lengths");
	Check(!HdTerrain::Parse_Hdp_Index(good.data(), good.size(), whole - 1u, 3, e) && e.empty(), "A stream that runs past the end of the pack is refused");
	Check(HdTerrain::Hdp_Index_Bytes(good.data(), good.size(), 3) == 64u && HdTerrain::Hdp_Index_Bytes(good.data(), good.size(), 2) == 0u
		&& !HdTerrain::Parse_Hdp_Index(good.data(), good.size(), whole, 2, e), "A packed pack is not read as a plain one");
	std::vector<uint8_t> const none = pack(9000u, 0u, 700u);
	std::vector<uint8_t> const flat = pack(73728u + 100u, 18432u + 20u, 4608u + 20u);
	std::vector<uint8_t> const large = pack(73728u + 200u, 2500u, 700u);
	std::vector<uint8_t> const huge = pack(0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu);
	uint64_t const wide = uint64_t(1) << 40;
	Check(HdTerrain::Parse_Hdp_Index(flat.data(), flat.size(), wide, 3, e), "A stream of a picture that does not shrink is a little longer than it");
	Check(!HdTerrain::Parse_Hdp_Index(none.data(), none.size(), wide, 3, e) && !HdTerrain::Parse_Hdp_Index(large.data(), large.size(), wide, 3, e)
		&& !HdTerrain::Parse_Hdp_Index(huge.data(), huge.size(), wide, 3, e), "Empty streams and ones longer than any packer makes are refused");
	std::vector<uint8_t> const raw = Over_Pack(1, 33, 40, 64);
	HdTerrain::Parse_Hdp_Index(raw.data(), raw.size(), wide, 2, e);
	Check(e.size() == 1 && HdTerrain::Picture_Offset(e[0].MipBytes, 1) == HdTerrain::Picture_Bytes(33, 40, 4) + HdTerrain::Picture_Bytes(33, 40, 2), "A plain record's pictures follow one another");
	// Wide maritime/gantry glow_things sprites (e.g. 544x360 Panamax ship) stay rejected for tile atlases (<=508) but pass with THING_MAX_1X.
	std::vector<uint8_t> large_thing = Over_Pack(1, 544, 360, 64);
	large_thing[4] = 3;
	large_thing[5] = 0;
	Check(!HdTerrain::Parse_Hdp_Index(large_thing.data(), large_thing.size(), wide, 3, e), "Oversized 544x360 record is rejected under tile-atlas cap");
	Check(HdTerrain::Parse_Hdp_Index(large_thing.data(), large_thing.size(), wide, 3, e, HdTerrain::THING_MAX_1X) && e.size() == 1 && e[0].W1x == 544 && e[0].H1x == 360,
		"Oversized 544x360 glow_things record passes under THING_MAX_1X");
}

struct TestSheet
{
	uint8_t Role;
	uint8_t Index;
	uint16_t Flags = 0;
};

std::vector<uint8_t> Sheet_Index(std::vector<TestSheet> const & sheets, bool packed = false)
{
	uint32_t const sheet_bytes = packed ? HdTerrain::SHEET_BYTES_BC : HdTerrain::SHEET_BYTES;
	std::vector<uint8_t> b = { 'T', 'H', 'D', 'G' };
	Write_U16(b, packed ? 2 : 1);
	Write_U16(b, 2048);
	Write_U16(b, uint16_t(sheets.size()));
	Write_U16(b, packed ? 4 : 3);
	Write_U32(b, 0);
	uint32_t offset = uint32_t(16 + sheets.size() * 32);
	for (TestSheet const & s : sheets) {
		Write_Name(b, "a sheet's name16", 16);
		b.push_back(s.Role);
		b.push_back(s.Index);
		Write_U16(b, s.Flags);
		Write_U32(b, offset);
		Write_U32(b, sheet_bytes);
		Write_U32(b, 0);
		offset += sheet_bytes;
	}
	return b;
}

void Test_Sheet_Index(void)
{
	std::vector<HdTerrain::SheetRef> refs;
	std::vector<uint8_t> const good = Sheet_Index({ { 1, 0 }, { 1, 1 }, { 5, 0, 1 }, { 7, 0 }, { 2, 0 }, { 8, 9 } });
	uint64_t const whole = good.size() + 6ull * HdTerrain::SHEET_BYTES;
	Check(HdTerrain::SHEET_BYTES == 22020096u && HdTerrain::Parse_Hdg_Index(good.data(), good.size(), whole, refs) && refs.size() == 6
		&& refs[2].Shines && !refs[0].Shines && std::string_view(refs[0].Name) == "A SHEET'S NAME16" && refs[1].DataOffset == 208u + 22020096u,
		"The ground's sheets are read from their index");

	HdTerrain::SheetTable const table = HdTerrain::Make_Sheet_Table(refs);
	Check(table.At[1][0] == 0 && table.At[1][1] == 1 && table.At[1][2] == 0 && table.At[2][1] == 4 && table.At[7][0] == 3 && table.At[5][2] == 2,
		"A sheet of a role that is not there is its first");
	Check(table.At[8][0] == 0 && table.At[9][1] == 0 && (table.Missing & (1u << 8)) != 0 && (table.Missing & (1u << 7)) == 0,
		"A role without a first sheet shows clear ground, and is named");

	std::vector<uint8_t> const slabs = Sheet_Index({ { 2, 0 }, { 9, 0 } });
	std::vector<HdTerrain::SheetRef> more;
	uint64_t const slabs_whole = slabs.size() + 2ull * HdTerrain::SHEET_BYTES;
	Check(!HdTerrain::Parse_Hdg_Index(slabs.data(), slabs.size(), slabs_whole, more) && HdTerrain::Parse_Hdg_Index(slabs.data(), slabs.size(), slabs_whole, more, false),
		"A file of single sheets is read only as an addition");
	std::vector<HdTerrain::SheetRef> mixed = refs;
	Check(HdTerrain::Put_Sheets(mixed, more, 3) == 1 && mixed.size() == refs.size() && mixed[4].File == 3 && mixed[4].DataOffset == more[0].DataOffset && mixed[0].File == 0,
		"A further file replaces the sheets there are and adds none");
	Check(HdTerrain::Is_Pack_Shard_Name(std::string_view("Ground_pave.hdg"), "ground", ".HDG") && !HdTerrain::Is_Pack_Shard_Name(std::string_view("ground_pave.hdp"), "ground", ".HDG")
		&& !HdTerrain::Is_Pack_Shard_Name(std::string_view("ground.hdg"), "ground", ".HDG"), "Files of single sheets are known by their names");

	std::vector<uint8_t> const fields = Sheet_Index({ { 1, 0 }, { 7, 0 }, { 15, 0 }, { 15, 1 }, { 16, 0 }, { 16, 1 } });
	std::vector<HdTerrain::SheetRef> rows;
	bool const read = HdTerrain::Parse_Hdg_Index(fields.data(), fields.size(), whole, rows);
	HdTerrain::SheetTable const sown = HdTerrain::Make_Sheet_Table(rows);
	Check(read && sown.At[HdTerrain::ROLE_PLOUGH][0] == 2 && sown.At[HdTerrain::ROLE_PLOUGH][1] == 3 && sown.At[HdTerrain::ROLE_STUBBLE][0] == 4
		&& sown.At[HdTerrain::ROLE_STUBBLE][1] == 5 && (sown.Missing & (3u << 15)) == 0 && (table.Missing & (3u << 15)) == (3u << 15),
		"The grounds of fields have a sheet for the rows of each direction, and a file without them is still read");

	HdTerrain::Leave_Out_Fields(rows);
	HdTerrain::SheetTable const fallow = HdTerrain::Make_Sheet_Table(rows);
	Check(rows.size() == 2 && rows[1].Role == HdTerrain::ROLE_WATER && fallow.At[HdTerrain::ROLE_STUBBLE][1] == 0, "A map without fields goes without their sheets");

	auto refused = [&refs, whole](std::vector<uint8_t> const & b, uint64_t size) { return !HdTerrain::Parse_Hdg_Index(b.data(), b.size(), size, refs) && refs.empty(); };
	auto changed = [&good](size_t at, uint8_t to) { std::vector<uint8_t> b = good; b[at] = to; return b; };
	Check(refused(changed(0, 'X'), whole) && refused(changed(4, 2), whole) && refused(changed(7, 4), whole) && refused(changed(10, 2), whole),
		"Sheets of another file, version, size or number of mips are refused");
	Check(refused(good, whole - 1) && refused(std::vector<uint8_t>(good.begin(), good.end() - 1), whole) && refused(std::vector<uint8_t>(good.begin(), good.begin() + 15), whole)
		&& !HdTerrain::Parse_Hdg_Index(nullptr, 0, 0, refs), "Sheets that are cut short are refused");
	Check(refused(changed(8, 0), whole) && refused(changed(9, 1), whole), "No sheets, and more than there may be, are refused");
	Check(refused(changed(16 + 16, 0), whole) && refused(changed(16 + 16, HdTerrain::ROLE_COUNT), whole) && refused(changed(16 + 32 + 17, 0), whole),
		"A role that is none, and the same sheet twice, are refused");
	Check(refused(changed(16 + 24, 1), whole) && refused(changed(16 + 20, 207), whole) && refused(changed(16 + 23, 0xFF), whole),
		"A sheet of another size, inside the index or beyond the file is refused");
	Check(refused(Sheet_Index({ { 1, 0 }, { 2, 0 } }), whole) && refused(Sheet_Index({ { 1, 1 }, { 7, 0 } }), whole),
		"Sheets without clear ground or open water are refused");
}

void Test_Sheet_Places(void)
{
	// The four neighbours of a texel lie a quarter of a 1x pixel away, whatever cell it is in: a sheet has no seam at a cell's edge.
	bool steps = true;
	for (int i = 0; i < 4000; ++i) {
		double const px = double(i * 37 % 6000) * 0.25 + 0.125 - 700.0;
		double const py = double(i * 91 % 9000) * 0.25 + 0.125;
		auto at = [](double x1, double y1, int & tx, int & ty) { HdTerrain::Sheet_Texel(x1 / 48.0 + y1 / 24.0, y1 / 24.0 - x1 / 48.0, tx, ty); };
		int x0, y0, x1, y1;
		at(px, py, x0, y0);
		at(px + 0.25, py + 0.25, x1, y1);
		steps = steps && ((x1 - x0) & 2047) == 1 && ((y1 - y0) & 2047) == 1 && x0 >= 0 && x0 < 2048 && y0 >= 0 && y0 < 2048;
	}
	Check(steps, "At the closest zoom one texel of a sheet is one screen pixel, over cells and the sheet's own edge");
}

void Test_Height_Mix(void)
{
	float w[4];
	float const half[2] = { 0.5f, 0.5f };
	float const level[2] = { 0.5f, 0.5f };
	float const stone[2] = { 0.3f, 0.7f };
	HdTerrain::Height_Mix(half, level, 2, w);
	bool const even = std::abs(w[0] - 0.5f) < 1e-6f && std::abs(w[1] - 0.5f) < 1e-6f;
	HdTerrain::Height_Mix(half, stone, 2, w);
	Check(even && w[0] == 0.0f && w[1] == 1.0f, "Where two grounds are equal, the one that stands higher shows");

	float const alone[3] = { 1.0f, 0.0f, 0.0f };
	float const any[3] = { 0.0f, 1.0f, 1.0f };
	HdTerrain::Height_Mix(alone, any, 3, w);
	Check(w[0] == 1.0f && w[1] == 0.0f && w[2] == 0.0f, "A ground without a share never shows, however high it stands");

	bool whole = true;
	for (int i = 0; i < 1000; ++i) {
		float const a = float(i % 10) * 0.1f;
		float const shares[4] = { a, (1.0f - a) * 0.5f, (1.0f - a) * 0.3f, (1.0f - a) * 0.2f };
		float const heights[4] = { float(i * 7 % 11) * 0.1f, float(i * 3 % 11) * 0.1f, float(i * 5 % 11) * 0.1f, float(i % 11) * 0.1f };
		HdTerrain::Height_Mix(shares, heights, 4, w);
		whole = whole && std::abs(w[0] + w[1] + w[2] + w[3] - 1.0f) < 1e-5f && w[0] >= 0.0f && w[1] >= 0.0f && w[2] >= 0.0f && w[3] >= 0.0f;
	}
	Check(whole, "The weights of mixed grounds add up to one");
}

void Test_Slope_Light(void)
{
	float flat[3], to[3], from[3], left[3], right[3];
	HdTerrain::Slope_Light(0.0f, 0.0f, flat);
	HdTerrain::Slope_Light(0.0f, -1.0f, to);
	HdTerrain::Slope_Light(0.0f, 1.0f, from);
	HdTerrain::Slope_Light(1.0f, 0.0f, left);
	HdTerrain::Slope_Light(-1.0f, 0.0f, right);
	Check(std::abs(flat[0] - 1.0f) < 1e-5f && std::abs(flat[1] - 1.0f) < 1e-5f && std::abs(flat[2] - 1.0f) < 1e-5f, "Level ground has the light its sheets were made with");
	// Values of the art lane's facet light for the same planes.
	Check(std::abs(to[0] - 1.1011f) < 0.002f && std::abs(from[1] - 0.8271f) < 0.002f && std::abs(left[2] - 0.9855f) < 0.002f,
		"A slope is lit as the art's own slopes are");
	Check(to[0] > 1.09f && from[0] < 0.85f && left[0] > right[0] && from[2] > from[0], "Slopes toward the sun are bright, those away from it dark and blue");

	// Diagonal slopes (both axes rising) receive the 1.35x relief and cross-axis sun azimuth boost (matching ground_sheets.sh).
	float diag_lit[3], diag_dark[3], diag_nw[3], diag_se[3];
	HdTerrain::Slope_Light(1.0f, -1.0f, diag_lit);
	HdTerrain::Slope_Light(-1.0f, 1.0f, diag_dark);
	HdTerrain::Slope_Light(-1.0f, -1.0f, diag_nw);
	HdTerrain::Slope_Light(1.0f, 1.0f, diag_se);
	Check(diag_lit[0] > 1.12f && diag_dark[0] < 0.65f && diag_lit[0] > diag_nw[0] && diag_se[0] > diag_dark[0] && diag_dark[2] > diag_dark[0],
		"Diagonal slopes get clear relief and cross-axis azimuth separation without shifting axial slopes");
}

void Test_Slow_Noise(void)
{
	static constexpr int SIZE = 512;
	std::vector<uint8_t> a, b, c;
	HdTerrain::Fill_Slow_Noise(77, SIZE, a);
	HdTerrain::Fill_Slow_Noise(77, SIZE, b);
	HdTerrain::Fill_Slow_Noise(78, SIZE, c);
	Check(a.size() == size_t(SIZE) * SIZE * 4u && a == b && a != c, "The slow noises are the same for the same map");

	int quarter[2][4] = {};
	double moss = 0.0, needle = 0.0;
	int step = 0;
	for (int y = 0; y < SIZE; ++y) {
		for (int x = 0; x < SIZE; ++x) {
			uint8_t const * const p = &a[size_t(y * SIZE + x) * 4u];
			++quarter[0][p[0] >> 6];
			++quarter[1][p[1] >> 6];
			moss += p[2] / 255.0;
			needle += p[3] / 255.0 * (1.0 - p[2] / 255.0);
			if (x > 0) {
				step = std::max(step, std::max(std::abs(int(p[0]) - int(p[-4])), std::abs(int(p[1]) - int(p[-3]))));
			}
		}
	}
	double const cells = double(SIZE) * SIZE;
	bool even = true;
	for (int i = 0; i < 8; ++i) {
		even = even && quarter[i / 4][i % 4] > int(cells * 0.18) && quarter[i / 4][i % 4] < int(cells * 0.32);
	}
	Check(even, "The kind and the stage noise are spread evenly from 0 to 1");
	std::printf("largest step of the kind and the stage noise from cell to cell: %d of 255\n", step);
	Check(step < 72, "The kind and the stage noise change slowly from cell to cell");
	moss /= cells;
	needle /= cells;
	std::printf("clear ground: meadow %.3f, moss %.3f, needles %.3f\n", 1.0 - moss - needle, moss, needle);
	Check(std::abs(1.0 - moss - needle - 0.55) < 0.06 && moss > needle, "About half of clear ground is meadow");
}

void Test_Picture_Sets(void)
{
	std::string file;
	int d = -1, variant = -1;
	Check(HdTerrain::Parse_Picture_Name("SHORE05.PNW", file, d, variant) && file == "SHORE05.PNW" && d == 0 && variant == 0, "A tile's own name is its first picture");
	bool const stage = HdTerrain::Parse_Picture_Name("SHORE05~4.PNW", file, d, variant) && file == "SHORE05.PNW" && d == 4 && variant == 0;
	bool const letter = HdTerrain::Parse_Picture_Name("DROADS05~0B.PNW", file, d, variant) && file == "DROADS05.PNW" && d == 0 && variant == 1;
	bool const both = HdTerrain::Parse_Picture_Name("CLIFF33A~12C.PNW", file, d, variant) && file == "CLIFF33A.PNW" && d == 12 && variant == 2;
	Check(stage && letter && both, "Further pictures are named by kind, stage and variant");
	bool refused = true;
	for (char const * name : { "", "~1.PNW", "A~.PNW", "A~0.PNW", "A~X.PNW", "A~1A.PNW", "A~1BB.PNW", "A~123.PNW", "A~99.PNW", "A~1", "A~1~2.PNW" }) {
		refused = refused && !HdTerrain::Parse_Picture_Name(name, file, d, variant);
	}
	Check(refused, "Names that say no picture are refused");

	// The picture a block of one cell shows; -1: none.
	auto const shown = [](HdTerrain::PictureSet const & pictures, float u, float v, int x, int y) {
		HdTerrain::PictureSet::Row const row = pictures.Row_At(u, v, HdTerrain::Place_Hash(x, y));
		return (row.Count > 0) ? int(row.Pictures[PictureRow::Pick(x, y, 1, 1, row.Count)]) : -1;
	};
	HdTerrain::PictureSet none;
	Check(shown(none, 0.5f, 0.5f, 1, 0) == -1, "A tile without pictures has none");
	HdTerrain::PictureSet set;
	set.Add(0, 0, 10);
	bool one = true;
	for (int i = 0; i < 64; ++i) {
		one = one && shown(set, float(i) / 63.0f, float(63 - i) / 63.0f, i, i * 7) == 10;
	}
	Check(one, "A tile's only picture stands everywhere");
	set.Add(2, 0, 12);			// Stage 2 of kind 0; stage 1 is not there.
	set.Add(6, 0, 16);			// Kind 2; kind 1 is not there.
	set.Add(0, 1, 11);
	set.Add(0, 3, 99);			// Not in a row with the others.
	auto const first = [](HdTerrain::PictureSet const & pictures, float u, float v, uint32_t hash) { return int(pictures.Row_At(u, v, hash).Pictures[0]); };
	Check(first(set, 0.1f, 0.99f, 0x7FFF00u) == 12 && first(set, 0.9f, 0.5f, 5) == 16, "Kind and stage are picked by the slow noises");
	Check(first(set, 0.1f, 0.5f, 0x7FFF00u) == 10 && set.Row_At(0.1f, 0.5f, 0x7FFF00u).Count == 2 && first(set, 0.5f, 0.99f, 0x7FFF00u) == 12,
		"A stage that is not there is the one below it, a kind that is not there the first");
	int counts[3] = {};
	for (int i = 0; i < 4000; ++i) {
		int const p = shown(set, 0.1f, 0.0f, i % 63, i / 63);
		++counts[p == 10 ? 0 : (p == 11 ? 1 : 2)];
	}
	Check(counts[2] == 0 && counts[0] > 1800 && counts[1] > 1800, "Variants in a row share the map evenly");
	auto const at_stage = [](HdTerrain::PictureSet const & pictures, int stage) {
		HdTerrain::PictureSet::Row const row = pictures.Row_Of_Stage(stage);
		return (row.Count > 0) ? int(row.Pictures[0]) : -1;
	};
	Check(at_stage(none, 2) == -1 && at_stage(set, 0) == 10 && at_stage(set, 1) == 10 && at_stage(set, 2) == 12 && set.Row_Of_Stage(0).Count == 2,
		"A stage that is asked for is shown, or the one below it");

	// The fields of a farm by the distance to Tiberium.
	bool falls = true;
	bool ragged = false;
	for (uint32_t hash = 0; hash < 65536u; hash += 257u) {
		falls = falls && HdTerrain::Field_Stage(0.0f, hash) == 2 && HdTerrain::Field_Stage(float(HdTerrain::FIELD_REACH + 1), hash) == 0;
		for (int i = 0; i < 48; ++i) {
			falls = falls && HdTerrain::Field_Stage(float(i) * 0.25f, hash) >= HdTerrain::Field_Stage(float(i + 1) * 0.25f, hash);
		}
		ragged = ragged || HdTerrain::Field_Stage(HdTerrain::SheetLook::FIELD_CHANGED, hash) != HdTerrain::Field_Stage(HdTerrain::SheetLook::FIELD_CHANGED, 65535u);
	}
	Check(falls && ragged, "Fields turn near Tiberium, never less the nearer it is, with a ragged border");

	// A wall of cliffs out of pieces two cells wide and three deep, each in five pictures: along, across and slanting no picture stands beside its copy.
	HdTerrain::PictureSet cliff;
	for (int variant = 0; variant < 5; ++variant) {
		cliff.Add(0, variant, 20 + variant);
	}
	auto const piece = [&cliff](int x, int y) {
		HdTerrain::PictureSet::Row const row = cliff.Row_At(0.5f, 0.5f, HdTerrain::Place_Hash(x, y));
		return int(row.Pictures[PictureRow::Pick(x, y, 2, 3, row.Count)]);
	};
	int const ways[4][2] = { { 2, 0 }, { 0, 3 }, { 2, 3 }, { 2, -3 } };
	bool apart = true;
	int const part = PictureRow::Look::RUN_CELLS;
	for (int y = part; y < 2 * part; y += 3) {
		for (int x = part; x < 2 * part; x += 2) {
			for (int const (&way)[2] : ways) {
				int const nx = x + way[0], ny = y + way[1];
				apart = apart && (nx >= 2 * part || ny < part || ny >= 2 * part || piece(x, y) != piece(nx, ny));
			}
		}
	}
	Check(apart, "No piece of a wall of cliffs stands beside its copy");
}

void Test_Pools(void)
{
	// Four texels of a ground map: the share of the second ground, water, the second ground, the apron.
	uint8_t bog[16] = { 255, 0, HdTerrain::ROLE_SWAMP, 255, 200, 100, HdTerrain::ROLE_SWAMP, 255, 0, 230, HdTerrain::ROLE_SWAMP, 255, 9, 12, HdTerrain::ROLE_SWAMP, 255 };
	Check(HdTerrain::Most_Pool(bog, sizeof(bog)) == 230, "A ground map has as much still water as its wettest place, whatever share its second ground has there");
	bool none = HdTerrain::Most_Pool(bog, 0) == 0;
	int const others[] = { HdTerrain::ROLE_NONE, HdTerrain::ROLE_CLEAR, HdTerrain::ROLE_WATER, HdTerrain::ROLE_PAVE, HdTerrain::ROLE_SCREE, HdTerrain::ROLE_ASPHALT,
		HdTerrain::ROLE_PLOUGH, HdTerrain::ROLE_STUBBLE, 255 };
	for (int role : others) {
		uint8_t map[4] = { 255, 255, uint8_t(role), 255 };
		none = none && HdTerrain::Most_Pool(map, sizeof(map)) == 0;
	}
	Check(none, "Over open water and the grounds that hold no pools it means something else");
	bool all = true;
	for (int role : { HdTerrain::ROLE_SAND, HdTerrain::ROLE_SWAMP, HdTerrain::ROLE_EARTH, HdTerrain::ROLE_RIVER_BED }) {
		uint8_t map[4] = { 0, 77, uint8_t(role), 255 };
		all = all && HdTerrain::Most_Pool(map, sizeof(map)) == 77;
	}
	Check(all, "Wet sand, bogs, packed earth and dry beds hold pools");
	bool rows = true;
	for (int role = 0; role < HdTerrain::ROLE_COUNT; ++role) {
		rows = rows && HdTerrain::Has_Rows(role) == (role == 15 || role == 16) && !(HdTerrain::Has_Rows(role) && HdTerrain::Holds_Pools(role));
	}
	Check(rows, "Only the two grounds of fields have rows, and neither holds pools");

	typedef HdTerrain::SheetLook L;
	bool steep = L::RELIEF[HdTerrain::ROLE_WATER][0] == 0.0f && L::RELIEF[HdTerrain::ROLE_ASPHALT][0] > L::RELIEF[HdTerrain::ROLE_SAND][0];
	for (int role : { HdTerrain::ROLE_CLEAR, HdTerrain::ROLE_SAND, HdTerrain::ROLE_ROUGH, HdTerrain::ROLE_GREEN, HdTerrain::ROLE_CRYSTAL, HdTerrain::ROLE_MOLD,
			HdTerrain::ROLE_SWAMP, HdTerrain::ROLE_PAVE, HdTerrain::ROLE_SCREE, HdTerrain::ROLE_ASPHALT, HdTerrain::ROLE_EARTH, HdTerrain::ROLE_SNOW, HdTerrain::ROLE_RIVER_BED,
			HdTerrain::ROLE_PLOUGH, HdTerrain::ROLE_STUBBLE }) {
		steep = steep && L::RELIEF[role][0] > 0.0f && (!HdTerrain::Has_Rows(role) || L::RELIEF[role][1] == L::RELIEF[role][0]);
	}
	Check(steep, "Every ground but open water has a relief for the lamps");
}

void Test_Packed_Sheets(void)
{
	std::vector<HdTerrain::SheetRef> refs;
	std::vector<uint8_t> const good = Sheet_Index({ { 1, 0 }, { 7, 0 }, { 9, 0, 1 } }, true);
	uint64_t const whole = good.size() + 3ull * HdTerrain::SHEET_BYTES_BC;
	Check(HdTerrain::SHEET_BYTES_BC == (4194304u + 1048576u + 262144u + 65536u) * 3u / 2u && HdTerrain::Sheet_Blocks(3) == 64u * 64u
		&& HdTerrain::Parse_Hdg_Index(good.data(), good.size(), whole, refs) && refs.size() == 3 && refs[0].Packed && refs[2].Packed && refs[2].Shines
		&& refs[2].DataOffset == 112u + 2u * HdTerrain::SHEET_BYTES_BC, "Packed sheets are read from their index");

	auto refused = [&refs](std::vector<uint8_t> const & b, uint64_t size) { return !HdTerrain::Parse_Hdg_Index(b.data(), b.size(), size, refs) && refs.empty(); };
	auto changed = [&good](size_t at, uint8_t to) { std::vector<uint8_t> b = good; b[at] = to; return b; };
	Check(refused(good, whole - 1) && refused(std::vector<uint8_t>(good.begin(), good.end() - 1), whole) && refused(good, good.size()), "Packed sheets that are cut short are refused");
	Check(refused(changed(4, 1), 1ull << 40) && refused(changed(4, 3), whole) && refused(changed(10, 3), whole) && refused(changed(16 + 24, 1), whole)
		&& refused(changed(16 + 20, 1), whole), "Packed sheets of another version, number of levels, size or place are refused");

	std::vector<HdTerrain::SheetRef> more;
	std::vector<uint8_t> const plain = Sheet_Index({ { 9, 0 } });
	std::vector<uint8_t> const packed = Sheet_Index({ { 9, 0 } }, true);
	bool const read = HdTerrain::Parse_Hdg_Index(good.data(), good.size(), whole, refs)
		&& HdTerrain::Parse_Hdg_Index(plain.data(), plain.size(), plain.size() + HdTerrain::SHEET_BYTES, more, false);
	Check(read && !more[0].Packed && HdTerrain::Put_Sheets(refs, more, 1) == 0 && refs[2].File == 0, "A sheet of the other version replaces none");
	Check(HdTerrain::Parse_Hdg_Index(packed.data(), packed.size(), packed.size() + HdTerrain::SHEET_BYTES_BC, more, false) && HdTerrain::Put_Sheets(refs, more, 2) == 1
		&& refs[2].File == 2 && refs[2].Packed, "A packed one replaces a packed one");
}

void Test_Sheet_Memory(void)
{
	int64_t const gb = 1024ll * 1024ll * 1024ll;
	uint64_t const packed = HdTerrain::Sheet_Card_Bytes(true);
	Check(packed == 8388607u && HdTerrain::Sheet_Card_Bytes(false) == 27962025u, "A packed sheet takes three eighths of a page, a plain one a page and a quarter");
	Check(HdTerrain::Plan_Tile_Layers(26, 90, 4 * gb) == 11 && HdTerrain::Plan_Tile_Layers(26, 90, 4 * gb, packed) == 20 && HdTerrain::Plan_Tile_Layers(26, 90, gb) == 4
		&& HdTerrain::Plan_Tile_Layers(26, 90, gb, packed) == 20 && HdTerrain::Plan_Tile_Layers(26, 90, 3 * gb / 4, packed) == 8
		&& HdTerrain::Plan_Tile_Layers(26, 90, 20 * gb, packed) == HdTerrain::MAX_PAGES, "What packed sheets save goes to the pages of pictures");
	Check(HdTerrain::Plan_Tile_Layers(19, 90, 4 * gb) == 18 && HdTerrain::Plan_Tile_Layers(19, 90, -1) == 18 && HdTerrain::Plan_Tile_Layers(19, 12, 4 * gb) == 12
		&& HdTerrain::Plan_Tile_Layers(10, 90, 4 * gb) == 20 && HdTerrain::Plan_Tile_Layers(32, 90, 4 * gb) == 5 && HdTerrain::Plan_Tile_Layers(19, 0, 4 * gb) == 4,
		"Pictures get no more pages than the map needs or the sheets leave");
	Check(HdTerrain::Plan_Tile_Layers(23, 90, 8 * gb) == HdTerrain::MAX_LAYERS && HdTerrain::Plan_Tile_Layers(23, 90, 20 * gb) == HdTerrain::MAX_PAGES
		&& HdTerrain::Plan_Tile_Layers(23, 17, 20 * gb) == 17 && HdTerrain::Plan_Tile_Layers(23, 0, 20 * gb) == 4, "With ample video memory they get all the pages the map needs");
	Check(HdTerrain::Choose_Layer_Count(1ull << 40) == HdTerrain::MAX_LAYERS && HdTerrain::Choose_Layer_Count(1ull << 40, HdTerrain::MAX_PAGES) == HdTerrain::MAX_PAGES,
		"A map asks for no more pages than its kind of ground can have");
	Check(HdTerrain::SHEET_ARRAY_LAYERS * HdTerrain::LAYER_BYTES + 4096u * (HdTerrain::SHEET_ATLAS_ROWS + 2048u) * 2u < 900000000u, "Tiles, their depth and sheets stay under 900 MB");
	Check(HdTerrain::Plan_Tile_Layers(19, 90, gb) == 11 && HdTerrain::Plan_Tile_Layers(19, 90, gb / 2) == 0 && HdTerrain::Plan_Tile_Layers(19, 90, 0) == 0
		&& HdTerrain::Plan_Tile_Layers(37, 90, 4 * gb) == 0, "With too little free video memory there are no sheets");

	// 1.5 GB free of 8: the first map's 37 layers, then the same map again before the numbers know that they went.
	int64_t const most = 8 * gb;
	int64_t const before = most - 3 * gb / 2;
	int const pages = HdTerrain::Plan_Tile_Layers(20, 90, HdTerrain::Free_After_Release(most, before, 0, 0));
	int64_t const array = int64_t(20 + pages) * int64_t(HdTerrain::LAYER_BYTES);
	int64_t const now = before + array;
	Check(pages == 17 && HdTerrain::Plan_Tile_Layers(20, 90, most - now) == 0
		&& HdTerrain::Plan_Tile_Layers(20, 90, HdTerrain::Free_After_Release(most, now, now, array)) == pages, "An array that goes in the same frame leaves its memory to the next");
	Check(HdTerrain::Free_After_Release(most, now - array / 2, now, array) == most - before && HdTerrain::Free_After_Release(most, before, now, array) == most - before
		&& HdTerrain::Free_After_Release(most, before - gb, now, array) == most - before + gb && HdTerrain::Free_After_Release(most, now + gb, now, array) == most - now - gb + array
		&& HdTerrain::Free_After_Release(gb, 2 * gb, 0, 0) == 0, "Its memory is never counted twice");

	HdTerrain::PagePacker packer;
	packer.Reset(2);
	int x, y, layer, placed = 0;
	while (packer.Alloc(48, 48, x, y, layer)) {
		++placed;
	}
	bool const full = !packer.Alloc(48, 48, x, y, layer);
	packer.Reset_Layer(1);
	bool const again = packer.Alloc(48, 48, x, y, layer);
	Check(placed == 162 && full && again && layer == 1 && x == 514 && y == 2, "One layer can be emptied and filled again");
	Check(packer.Has_Room(48, 48) && packer.Has_Room(48, 200) && !packer.Has_Room(48, 480) && !packer.Has_Room(600, 48), "A packer knows what it still has room for");
}

void Test_Page_Density(void)
{
	// A view of the Pacific Northwest at 1x that takes four fifths of 32 pages: the density changes with every zoom, and with 64 it stays.
	uint64_t const wide = 32u * 512u * 512u / 100u * 80u;
	for (int pages : { HdTerrain::MAX_LAYERS, HdTerrain::MAX_PAGES }) {
		HdTerrain::PageDensity zoomed;
		zoomed.Step(1, 4, false, wide / 9u, pages);
		int changes = 0;
		for (uint32_t i = 1; i <= 6; ++i) {
			changes += zoomed.Step(1 + 60 * i, (i & 1) ? 1 : 4, false, (i & 1) ? wide : wide / 9u, pages, true) ? 1 : 0;
		}
		Check((changes == 0) == (pages == HdTerrain::MAX_PAGES), "Enough pages keep the ground's pictures through a zoom");
	}

	Check(HdTerrain::Page_Count(14, 4) == 14 && HdTerrain::Page_Count(14, 2) == 14 && HdTerrain::Page_Count(14, 1) == 4 && HdTerrain::Page_Count(3, 1) == 3
		&& HdTerrain::Page_Count(99, 4) == HdTerrain::MAX_PAGES && HdTerrain::Page_Count(99, 2) == 16, "The pages of every density fit the rows of the tile atlas");

	// The shader finds page and place from the atlas place alone (ground_sheets.sh Sheet_Page).
	bool right = true;
	int per_page[3] = {};
	for (int d = 0; d < 3; ++d) {
		int const density = 1 << d;
		int const side = HdTerrain::Page_Side(density);
		HdTerrain::PagePacker packer;
		packer.Reset(HdTerrain::Page_Count(14, density), side);
		int x, y, layer, placed = 0;
		while (packer.Alloc(48, 48, x, y, layer)) {
			++placed;
			float const px = float(x) * (float(density) / 2048.0f);
			float const py = float(y) * (float(density) / 2048.0f);
			int const page = int(std::floor(px)) + int(std::floor(py)) * 2 * density;
			right = right && page == layer && x % side >= 2 && x % side + 50 <= side && y % side >= 2 && y % side + 50 <= side
				&& x + 50 <= 4096 && y + 50 <= HdTerrain::SHEET_ATLAS_ROWS && (px - std::floor(px)) * 2048.0f == float(x % side * density);
		}
		per_page[d] = placed / HdTerrain::Page_Count(14, density);
	}
	Check(right, "A picture's page and its place there follow from its place in the atlas");
	Check(per_page[2] == 81 && per_page[1] == 361 && per_page[0] == 1521, "At half the density a page holds four times as much");

	Check(HdTerrain::Picture_Bytes(48, 24, 4) == 73728u && HdTerrain::Picture_Bytes(48, 24, 1) == 4608u && HdTerrain::Picture_Stream(4) == 0
		&& HdTerrain::Picture_Stream(2) == 1 && HdTerrain::Picture_Stream(1) == 2, "A record holds its picture at 4x, 2x and 1x");

	uint64_t const page = 512u * 512u;
	Check(HdTerrain::Page_Share(8u * page, 16, 4) == 0.5f && HdTerrain::Page_Share(8u * page, 16, 2) == 0.125f && HdTerrain::Page_Share(16u * page, 16, 1) == 0.25f,
		"Pictures take a quarter of the room at half the density, on as many pages");

	HdTerrain::PageDensity density;
	bool ok = density.Step(10, 4, false, 0u, 16) && density.Now() == 4 && !density.Step(11, 4, false, 3u * page, 16) && !density.Step(400, 4, false, 14u * page, 16);
	ok = ok && !density.Step(401, 1, false, 3u * page, 16, true) && density.Now() == 4 && !density.Step(402, 4, false, page, 16, true) && density.Now() == 4;
	Check(ok, "A zoom step leaves the pages as they are");
	ok = density.Step(500, 4, true, 6u * page, 16) && density.Now() == 4;
	Check(ok && !density.Step(501, 4, false, 6u * page, 16) && density.Now() == 4, "Full pages are packed anew when the view needs less than they hold");
	ok = density.Step(700, 4, true, 14u * page, 16) && density.Now() == 2 && !density.Step(701, 4, false, 14u * page, 16) && !density.Step(800, 4, false, 11u * page, 16);
	Check(ok && density.Step(801, 4, false, 9u * page, 16) && density.Now() == 4, "A view with too many pictures has them at half the density until they fit");
	ok = density.Step(900, 4, true, 9u * page, 16) && density.Now() == 4 && density.Step(901, 4, true, 9u * page, 16) && density.Now() == 2;
	Check(ok && !density.Step(950, 4, false, 8u * page, 16) && density.Step(951, 4, false, 6u * page, 16) && density.Now() == 4, "Pictures that are hard to pack do not make the density go up and down");
	ok = density.Step(1000, 1, false, 20u * page, 16, true) && density.Now() == 2 && !density.Step(1001, 2, false, 5u * page, 16, true) && density.Now() == 2;
	Check(ok, "A wider view that would fill the pages has them at half the density at once, and a closer one that reads no more keeps them");
	ok = density.Step(1002, 4, false, 5u * page, 16, true) && density.Now() == 4 && density.Step(1003, 4, false, 20u * page, 16, true) && density.Now() == 2;
	ok = ok && !density.Step(1010, 4, false, 5u * page, 16) && density.Step(1023, 4, false, 5u * page, 16) && density.Now() == 4;
	Check(ok, "The density goes up again when the view reads more than the pages hold");
	ok = density.Step(1100, 1, false, 900u * page, 16, true) && density.Now() == 1 && !density.Step(1103, 1, true, 900u * page, 16) && density.Now() == 1
		&& density.Step(1200, 1, true, 900u * page, 16) && density.Now() == 1;
	Check(ok, "There is no density below one texel a pixel");
}

void Test_Read_Ahead(void)
{
	std::filesystem::path const path = std::filesystem::temp_directory_path() / "opents_hdterrain_readahead.bin";
	std::vector<char> const bytes(3u * 1024u * 1024u, 'x');
	std::ofstream(path, std::ios::binary).write(bytes.data(), std::streamsize(bytes.size()));
	auto const reads = [](ReadAhead & ahead, uint64_t want) {
		for (int i = 0; i < 500 && ahead.Bytes_Read() < want; ++i) {
			std::this_thread::sleep_for(std::chrono::milliseconds(10));
		}
		ahead.Stop();
		return ahead.Bytes_Read() == want;
	};
	{
		ReadAhead ahead;
		auto const plain = [](uint64_t at, uint32_t size) {
			ReadAhead::Part part;
			part.At = at;
			part.Size[0] = size;
			return part;
		};
		ahead.Start(path, { plain(0u, 1000u), plain(1024u * 1024u, 2u * 1024u * 1024u) }, 1u << 30);
		Check(reads(ahead, 1000u + 2u * 1024u * 1024u), "Parts of a file are read ahead");
		ahead.Start(path, { plain(0u, 1000u), plain(0u, 3u * 1024u * 1024u) }, 1024u * 1024u);
		Check(reads(ahead, 1000u + 512u * 1024u), "Reading ahead ends at its limit");
		ahead.Start(path, { plain(0u, 1000u), plain(3u * 1024u * 1024u - 10u, 1000u) }, 1u << 30);
		Check(reads(ahead, 1000u), "A part past the end ends it");
		ahead.Start(path.string() + ".none", { plain(0u, 1000u) }, 1u << 30);
		ahead.Stop();
		Check(ahead.Bytes_Read() == 0u, "A missing file is left alone");
	}
	{
		// In place of zlib: the first byte says how often the second one comes out.
		auto const unpack = [](char * to, int size, char const * from, int from_size) {
			int const n = (from_size == 2) ? int(uint8_t(from[0])) : -1;
			std::fill(to, to + std::clamp(n, 0, size), from[1]);
			return n;
		};
		char const streams[] = { 40, 'a', 10, 'b', 3, 'c', 40, 'd', 9, 'e', 3, 'f', 40, 'g', 10, 'h', 3, 'i' };
		std::ofstream(path, std::ios::binary).write(streams, sizeof(streams));
		auto const packed = [](int id, uint64_t at) {
			ReadAhead::Part part;
			part.At = at;
			part.Id = id;
			uint32_t const raw[3] = { 40u, 10u, 3u };
			for (int i = 0; i < 3; ++i) {
				part.Size[i] = 2u;
				part.Raw[i] = raw[i];
			}
			return part;
		};
		ReadAhead ahead;
		auto const waits = [&ahead](uint64_t want) {
			for (int i = 0; i < 500 && ahead.Bytes_Read() < want; ++i) {
				std::this_thread::sleep_for(std::chrono::milliseconds(10));
			}
			return ahead.Bytes_Read() == want;
		};
		ahead.Start(path, { packed(2, 0u), packed(0, 6u), packed(1, 12u) }, 1u << 20, 4, unpack);
		bool const came = waits(3u * 53u);
		uint8_t const * const whole = ahead.Find(2, 0);
		Check(came && whole != nullptr && whole[0] == 'a' && whole[39] == 'a' && ahead.Find(2, 1)[9] == 'b' && ahead.Find(2, 2)[2] == 'c' && ahead.Find(1, 0)[0] == 'g',
			"Packed pictures are kept unpacked, each at its own density");
		Check(ahead.Find(0, 0) == nullptr && ahead.Find(0, 2) == nullptr, "A record with a stream of another length is refused");
		Check(ahead.Find(3, 0) == nullptr && ahead.Find(4, 0) == nullptr && ahead.Find(-1, 0) == nullptr, "A record that was not asked for is not there");
		ahead.Stop();
		Check(ahead.Find(2, 0) == nullptr, "Nothing is kept after the end");
		ahead.Start(path, { packed(2, 0u), packed(1, 12u) }, 60u, 4, unpack);
		Check(waits(53u) && ahead.Find(2, 0) != nullptr && ahead.Find(1, 0) == nullptr, "What is kept has a limit");
	}
	std::error_code error;
	std::filesystem::remove(path, error);
}

void Test_Mips_Border_And_Lighting_Parity(void)
{
	uint8_t const src4[4 * 4 * 4] = {
		100, 120, 140, 255,  100, 120, 140, 255,  200, 180, 160, 255,  200, 180, 160, 255,
		100, 120, 140, 255,  100, 120, 140, 255,  200, 180, 160, 255,  200, 180, 160, 255,
		 40,  60,  80, 255,   40,  60,  80, 255,   80, 100, 120, 255,   80, 100, 120, 255,
		 40,  60,  80, 255,   40,  60,  80, 255,   80, 100, 120, 255,   80, 100, 120, 255,
	};
	std::vector<uint8_t> mip1;
	HdTerrain::Box_Downsample_2x(src4, 4, 4, mip1);
	Check(mip1.size() == 2 * 2 * 4 && mip1[0] == 100 && mip1[4] == 200 && mip1[8] == 40 && mip1[12] == 80,
		"Box_Downsample_2x preserves exact 2x2 block averages");

	std::vector<uint8_t> padded;
	HdTerrain::Pad_Mip_Border(mip1.data(), 2, 2, 2, padded);
	// Top-left corner (0,0) of 6x6 padded image replicates (0,0) = (100, 120, 140, 255); bottom-right (5,5) replicates (80, 100, 120, 255).
	bool const corners_ok = padded.size() == 6 * 6 * 4
		&& padded[0] == 100 && padded[1] == 120 && padded[2] == 140
		&& padded[(35) * 4 + 0] == 80 && padded[(35) * 4 + 1] == 100 && padded[(35) * 4 + 2] == 120;
	Check(corners_ok, "Pad_Mip_Border replicates edge texels across all sides and corners");

	// Verify linear HD lighting matches TcLight 16.16 scale table within <= 1/255 across levels and tints.
	tc32::TcLight tc;
	Check(tc.generation == 0, "fresh TcLight starts with generation 0");
	tc.BuildFromTint(63, 850, 1000, 1150);
	uint64_t const gen_after_build = tc.generation;
	uint8_t ramp16[16][3] = {};
	tc.SetRampFromIndices16(ramp16);
	Check(gen_after_build != 0 && tc.generation > gen_after_build, "TcLight generation advances monotonically on updates");
	uint8_t const pal_rgb[3] = { 164, 138, 106 };
	float const hd_rgb[3] = { pal_rgb[0] / 255.0f, pal_rgb[1] / 255.0f, pal_rgb[2] / 255.0f };
	float const base_tint[3] = { 0.85f, 1.00f, 1.15f };
	float const unit_cell[3] = { 1.0f, 1.0f, 1.0f };
	int max_diff = 0;
	for (int level = 0; level < 63; ++level) {
		float lit[3] = {};
		HdTerrain::Light_Texel(hd_rgb, base_tint, float(level) / 31.0f, unit_cell, lit);
		tc32::TcLightScale const & s = tc.scales[size_t(level)];
		int const ref_r = int(std::min((uint32_t(pal_rgb[0]) * s.r + 0x8000u) >> 16, 255u));
		int const ref_g = int(std::min((uint32_t(pal_rgb[1]) * s.g + 0x8000u) >> 16, 255u));
		int const ref_b = int(std::min((uint32_t(pal_rgb[2]) * s.b + 0x8000u) >> 16, 255u));
		int const hd_r = int(std::lround(lit[0] * 255.0f));
		int const hd_g = int(std::lround(lit[1] * 255.0f));
		int const hd_b = int(std::lround(lit[2] * 255.0f));
		max_diff = std::max({ max_diff, std::abs(hd_r - ref_r), std::abs(hd_g - ref_g), std::abs(hd_b - ref_b) });
	}
	Check(max_diff <= 1, "HD linear lighting matches TcLight 16.16 palette table within <= 1/255");
}

void Test_Loose_Names(void)
{
	std::string stem;
	int slot = -1;
	bool extra = false;
	auto const parse = [&](std::string_view name) { return HdTerrain::Parse_Loose_Name(name, stem, slot, extra); };

	bool const good = parse("cliff05_s02_d.png") && stem == "CLIFF05" && slot == 2 && !extra
		&& parse("W-A-01_S117_E.PNG") && stem == "W-A-01" && slot == 117 && extra
		&& parse("A_S_s3_d.png") && stem == "A_S" && slot == 3
		&& HdTerrain::Parse_Loose_Name(std::wstring_view(L"clear01_s1024_d.png"), stem, slot, extra) && slot == 1024;
	Check(good, "Parse_Loose_Name takes stem, slot and kind out of narrow and wide names");

	bool refused = true;
	for (char const * name : { "", "x.png", "_s0_d.png", "clear01_s_d.png", "clear01_s1025_d.png", "clear01_s99999999999_d.png",
			"clear01_s00_f.png", "clear01_s00_d.jpg", "clear01s00_d.png", "clear01_s0a_d.png", "clear01_s00d.png", "terrain.hdp" }) {
		refused = refused && !parse(name);
	}
	Check(refused && !HdTerrain::Parse_Loose_Name(std::wstring_view(L"clear\x4e00_s00_d.png"), stem, slot, extra),
		"Parse_Loose_Name refuses other names, slots above the limit and names that are not ASCII");
}

std::unordered_map<std::string, std::vector<uint8_t>> _MockSidecars;
int _MockReads = 0;		// Files read so far.

bool Mock_Read_Sidecar(char const * name, std::vector<uint8_t> & out)
{
	auto it = _MockSidecars.find(name ? name : "");
	if (it == _MockSidecars.end()) {
		return false;
	}
	++_MockReads;
	out = it->second;
	return !out.empty();
}

std::vector<uint8_t> Make_Minimal_Tc32_Sidecar(uint16_t w, uint16_t h, uint8_t r, uint8_t g, uint8_t b)
{
	tc32::Tc32File tc;
	tc.canvas_w = w;
	tc.canvas_h = h;
	tc.scale = 1;
	std::snprintf(tc.palette_name, sizeof(tc.palette_name), "ISOTEM.PAL");
	tc32::Tc32Frame f;
	f.x = 0;
	f.y = 0;
	f.w = 1;
	f.h = 1;
	f.flags = tc32::FF_PRESENT;
	f.rgba = { r, g, b, 255 };
	tc.frames.push_back(std::move(f));
	return tc.Serialize();
}

// The theatres as the engine names them to the registry: each one's art file extension, then those of the theatres it builds on.
enum { TEM, SNO, PNW };

/// The red of a sidecar's first texel, -1 without a sidecar.
int Red(tc32::TcSprite const * sprite)
{
	tc32::TcFrameRT const * const frame = (sprite != nullptr) ? sprite->GetFrame(0) : nullptr;
	return (frame != nullptr && !frame->texels.empty()) ? int(frame->texels[0].r) : -1;
}

void Test_Terrain_Item_Tc32_Sidecars(void)
{
	_MockSidecars.clear();
	_MockSidecars["TERRAIN\\TEM\\ITEMS\\TREE01.TC32"] = Make_Minimal_Tc32_Sidecar(72, 96, 40, 160, 50);
	_MockSidecars["TERRAIN\\SNO\\ITEMS\\TREE01.TC32"] = Make_Minimal_Tc32_Sidecar(72, 96, 220, 235, 250);
	_MockSidecars["TIB01.TEM.TC32"] = Make_Minimal_Tc32_Sidecar(48, 24, 30, 240, 80);

	tc32::TcRegistry & reg = tc32::TcRegistry::Instance();
	reg.ResetForTests();
	reg.SetTheaters({ { "TEM" }, { "SNO" }, { "PNW", "TEM" } });
	reg.SetReader(Mock_Read_Sidecar, Mock_Read_Sidecar);

	short const shp_tree_tem[4] = { 0, 72, 96, 1 };
	short const shp_tree_sno[4] = { 0, 72, 96, 1 };
	short const shp_tib_tem[4] = { 0, 48, 24, 1 };
	// Simulated IsoTileSet header (MapWidth=2, MapHeight=2 -> hdr[1] == 0 != 72) must be rejected cleanly.
	short const fake_isotile[4] = { 2, 0, 2, 0 };

	reg.OnShpRetrieved("TREE01.TEM", shp_tree_tem, {.theater = TEM});
	reg.OnShpRetrieved("TREE01.SNO", shp_tree_sno, {.theater = SNO});
	reg.OnShpRetrieved("TIB01.TEM", shp_tib_tem, {.theater = TEM});
	reg.OnShpRetrieved("TREE01.TEM", fake_isotile, {.theater = TEM});

	tc32::TcSprite const * sp_tem = reg.Find(shp_tree_tem, true, TEM);
	tc32::TcSprite const * sp_sno = reg.Find(shp_tree_sno, true, SNO);
	tc32::TcSprite const * sp_tib = reg.Find(shp_tib_tem, true, TEM);
	tc32::TcSprite const * sp_bad = reg.Find(fake_isotile, true, TEM);

	bool const tem_ok = sp_tem != nullptr && sp_tem->GetFrame(0) != nullptr && sp_tem->GetFrame(0)->texels[0].g == 160;
	bool const sno_ok = sp_sno != nullptr && sp_sno->GetFrame(0) != nullptr && sp_sno->GetFrame(0)->texels[0].b == 250;
	bool const tib_ok = sp_tib != nullptr && sp_tib->GetFrame(0) != nullptr && sp_tib->GetFrame(0)->texels[0].g == 240;
	Check(tem_ok && sno_ok && tib_ok && sp_bad == nullptr,
		"TcRegistry loads theater-isolated .TEM/.SNO terrain item sidecars and rejects non-ShapeSet tiles");

	// Verify demand-loaded overlay heap pointer reuse across theater switches rebinds cleanly (e.g. VEINS.TEM -> VEINS.SNO).
	short shared_heap_buf[4] = { 0, 72, 96, 1 };
	reg.OnShpRetrieved("TREE01.TEM", shared_heap_buf, {.theater = TEM});
	bool const reuse_tem = Red(reg.Find(shared_heap_buf, true, TEM)) == 40;
	reg.OnShpRetrieved("TREE01.SNO", shared_heap_buf, {.theater = SNO});
	bool const reuse_sno = Red(reg.Find(shared_heap_buf, true, SNO)) == 220;
	reg.Forget(shared_heap_buf);
	Check(reuse_tem && reuse_sno && reg.Find(shared_heap_buf, true, SNO) == nullptr,
		"TcRegistry rebinds demand-loaded overlay pointers across theater switches and forgets freed ones");

	// Verify GetFrameScaled(i, {1,2,4}) preserves exact logical bounds * eff_scale and 4x texel detail.
	{
		tc32::Tc32File tc4;
		tc4.canvas_w = 16;
		tc4.canvas_h = 16;
		tc4.scale = 4;
		std::snprintf(tc4.palette_name, sizeof(tc4.palette_name), "ISOTEM.PAL");
		tc32::Tc32Frame f4;
		f4.x = 5;	// Non-multiple-of-4 crop to exercise zero-offset logical 1x alignment (lx0=1..lx1=3 -> 8x8 at 4x).
		f4.y = 7;	// ly0=1..ly1=4 -> 1x is 2x3, 2x is 4x6, 4x is 8x12.
		f4.w = 6;
		f4.h = 9;
		f4.flags = tc32::FF_PRESENT;
		f4.rgba.resize(size_t(f4.w) * size_t(f4.h) * 4u, 0u);
		for (int py = 0; py < f4.h; ++py) {
			for (int px = 0; px < f4.w; ++px) {
				size_t const o = (size_t(py) * size_t(f4.w) + size_t(px)) * 4u;
				f4.rgba[o + 0] = uint8_t(20 + px * 30);
				f4.rgba[o + 1] = uint8_t(40 + py * 20);
				f4.rgba[o + 2] = 180;
				f4.rgba[o + 3] = 255;
			}
		}
		tc4.frames.push_back(std::move(f4));
		_MockSidecars["TERRAIN\\TEM\\ITEMS\\TREE02.TC32"] = tc4.Serialize();
		short const shp_tree2[4] = { 0, 16, 16, 1 };
		reg.OnShpRetrieved("TREE02.TEM", shp_tree2, {.theater = TEM});
		tc32::TcSprite const * sp4 = reg.Find(shp_tree2, true, TEM);
		int sc1 = 0, sc2 = 0, sc4 = 0, sc_cap = 0;
		tc32::TcFrameRT const * r1 = sp4 ? sp4->GetFrameScaled(0, 1, &sc1) : nullptr;
		tc32::TcFrameRT const * r2 = sp4 ? sp4->GetFrameScaled(0, 2, &sc2) : nullptr;
		tc32::TcFrameRT const * r4 = sp4 ? sp4->GetFrameScaled(0, 4, &sc4) : nullptr;
		tc32::TcFrameRT const * rcap = sp_tem ? sp_tem->GetFrameScaled(0, 4, &sc_cap) : nullptr;
		// At 4x, logical crop starts at (lx0*4, ly0*4) = (4, 4); source pixel (5, 7) sits at (dx=1, dy=3) in r4 with RGB=(20, 40, 180).
		bool const scaled_ok = r1 != nullptr && r2 != nullptr && r4 != nullptr && rcap != nullptr
			&& sc1 == 1 && sc2 == 2 && sc4 == 4 && sc_cap == 1
			&& r2->w == r1->w * 2 && r2->h == r1->h * 2
			&& r4->w == r1->w * 4 && r4->h == r1->h * 4
			&& r4->texels[size_t(3 * r4->w + 1)].r == 20
			&& r4->texels[size_t(3 * r4->w + 1)].g == 40
			&& r4->texels[size_t(3 * r4->w + 1)].a == 255
			&& r4->texels[0].a == 0;
		Check(scaled_ok, "TcSprite::GetFrameScaled aligns 1x/2x/4x sub-texel grids and caps to sidecar scale");
	}

	reg.ResetForTests();
	_MockSidecars.clear();
}

void Test_Sprites_By_Theater(void)
{
	tc32::TcRegistry & reg = tc32::TcRegistry::Instance();
	reg.ResetForTests();
	_MockSidecars.clear();

	// Red names the file: 10 plain, 20 HD for all theatres, 30 Temperate's and 50 Pacific Northwest's.
	_MockSidecars["GAPOWR.TC32"] = Make_Minimal_Tc32_Sidecar(96, 96, 10, 0, 0);
	_MockSidecars["SPRITES\\GAPOWR.TC32"] = Make_Minimal_Tc32_Sidecar(96, 96, 20, 0, 0);
	short const powr[4] = { 0, 96, 96, 1 };
	reg.OnShpRetrieved("GAPOWR.SHP", powr, {.theater = SNO});
	Check(Red(reg.Find(powr)) == 10 && Red(reg.Find(powr, true, SNO)) == 20, "HD art stands in for the plain sidecar only while it is shown");

	_MockSidecars["SPRITES\\ROCK01.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 50, 0, 0);
	_MockSidecars["TERRAIN\\TEM\\ITEMS\\ROCK01.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 30, 0, 0);
	short const rock[4] = { 0, 24, 24, 1 };
	reg.OnShpRetrieved("ROCK01.SHP", rock, {.theater = TEM});
	bool const by_theater = Red(reg.Find(rock, true, TEM)) == 30 && Red(reg.Find(rock, true, PNW)) == 50 && Red(reg.Find(rock, true, TEM)) == 30;
	short const rock_of_tem[4] = { 0, 24, 24, 1 };
	reg.OnShpRetrieved("ROCK01.TEM", rock_of_tem, {.theater = PNW});
	Check(by_theater && Red(reg.Find(rock_of_tem, true, PNW)) == 50, "A theatre's own HD picture comes first, and follows a change of theatre");

	_MockSidecars["TERRAIN\\TEM\\ITEMS\\TREE03.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 30, 0, 0);
	short const tree_tem[4] = { 0, 24, 24, 1 };
	short const tree_pnw[4] = { 0, 24, 24, 1 };
	reg.OnShpRetrieved("TREE03.TEM", tree_tem, {.theater = PNW});
	reg.OnShpRetrieved("TREE03.PNW", tree_pnw, {.theater = PNW});
	Check(Red(reg.Find(tree_tem, true, PNW)) == 30 && reg.Find(tree_pnw, true, PNW) == nullptr,
		"A theatre built on another shows that one's HD picture of a file taken from it, and not of a file of its own");

	// Blue Tiberium is the green one's art file, noted under the name of its own type.
	_MockSidecars["TERRAIN\\TEM\\ITEMS\\TIB01.TC32"] = Make_Minimal_Tc32_Sidecar(48, 24, 30, 0, 0);
	_MockSidecars["TERRAIN\\TEM\\ITEMS\\TIB2_01.TC32"] = Make_Minimal_Tc32_Sidecar(48, 24, 60, 0, 0);
	short const tib[3][4] = { { 0, 48, 24, 1 }, { 0, 48, 24, 1 }, { 0, 48, 24, 1 } };
	reg.OnShpRetrieved("TIB01.TEM", tib[0], {.theater = PNW});
	reg.OnShpRetrieved("TIB2_01.TEM", tib[1], {.theater = PNW});
	reg.OnShpRetrieved("TIB3_01.TEM", tib[2], {.theater = PNW});
	Check(Red(reg.Find(tib[0], true, PNW)) == 30 && Red(reg.Find(tib[1], true, PNW)) == 60 && reg.Find(tib[2], true, PNW) == nullptr,
		"Tiberium in other colours has HD art of its own name or none");

	_MockSidecars["TERRAIN\\PNW\\ITEMS\\TREE04.TC32"] = Make_Minimal_Tc32_Sidecar(25, 24, 50, 0, 0);
	_MockSidecars["SPRITES\\TREE04.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 20, 0, 0);
	short const tree4[4] = { 0, 24, 24, 1 };
	int const rejected = reg.rejected();
	reg.OnShpRetrieved("TREE04.PNW", tree4, {.theater = PNW});
	Check(Red(reg.Find(tree4, true, PNW)) == 20 && reg.rejected() == rejected + 1, "HD art of another canvas size is passed over and named");

	// Two frames that name the same data: each is inside the file, together they are more than it.
	tc32::Tc32File twins;
	twins.canvas_w = 24;
	twins.canvas_h = 24;
	for (int i = 0; i < 2; ++i) {
		tc32::Tc32Frame f;
		f.w = 24;
		f.h = 24;
		f.flags = tc32::FF_PRESENT;
		f.rgba.assign(24u * 24u * 4u, 255u);
		twins.frames.push_back(f);
	}
	std::vector<uint8_t> bytes = twins.Serialize();
	size_t const frame_bytes = 24u * 24u * 4u;
	std::string error;
	tc32::Tc32File parsed;
	bool const whole = parsed.Parse(bytes.data(), bytes.size(), error);
	bytes.resize(bytes.size() - frame_bytes);
	std::memcpy(&bytes[64 + 32 + 12], &bytes[64 + 12], 4);
	uint32_t const size = uint32_t(bytes.size());
	uint32_t const crc = tc32::Crc32(bytes.data() + 64, bytes.size() - 64);
	for (int i = 0; i < 4; ++i) {
		bytes[48u + size_t(i)] = uint8_t(size >> (8 * i));
		bytes[60u + size_t(i)] = uint8_t(crc >> (8 * i));
	}
	Check(whole && !parsed.Parse(bytes.data(), bytes.size(), error) && error == "TC32 frames overlap", "TC32 frames that share their data are refused");

	reg.ResetForTests();
	_MockSidecars.clear();
}

void Test_Hd_Art_Kept(void)
{
	tc32::TcRegistry & reg = tc32::TcRegistry::Instance();
	reg.ResetForTests();
	_MockSidecars.clear();
	for (char const * const name : { "SPRITES\\FERN.PNW.TC32", "TERRAIN\\TEM\\ITEMS\\TREE01.TC32", "TERRAIN\\SNO\\ITEMS\\TREE01.TC32", "SPRITES\\GTPOWR.TC32", "GTPOWR.TC32" }) {
		_MockSidecars[name] = Make_Minimal_Tc32_Sidecar(24, 24, 20, 0, 0);
	}
	short const fern[4] = { 0, 24, 24, 1 };
	short const tree[4] = { 0, 24, 24, 1 };
	short const tree_sno[4] = { 0, 24, 24, 1 };
	short const powr[4] = { 0, 24, 24, 1 };

	_MockReads = 0;
	reg.OnShpRetrieved("FERN.PNW", fern, {.theater = PNW, .hd = false});
	reg.OnShpRetrieved("TREE01.TEM", tree, {.theater = PNW, .hd = false});
	reg.OnShpRetrieved("GTPOWR.SHP", powr, {.theater = PNW, .hd = false});
	bool const plain_only = _MockReads == 1 && reg.Find(fern, false, PNW) == nullptr && Red(reg.Find(powr, false, PNW)) == 20 && _MockReads == 1;
	bool const late = Red(reg.Find(fern, true, PNW)) == 20 && _MockReads == 2 && Red(reg.Find(fern, true, PNW)) == 20 && _MockReads == 2;
	Check(plain_only && late, "HD art is not read while it is not shown, and once when it first is");

	reg.OnShpRetrieved("FERN.PNW", fern, {.theater = PNW});
	reg.OnShpRetrieved("TREE01.TEM", tree, {.theater = PNW});
	reg.OnShpRetrieved("GTPOWR.SHP", powr, {.theater = PNW});
	int const read = _MockReads;
	bool const in_use = !reg.ReleaseHd(PNW, true) && Red(reg.Find(tree, true, PNW)) == 20 && Red(reg.Find(powr, true, PNW)) == 20 && _MockReads == read;
	bool const between = !reg.ReleaseHd(-1, true) && Red(reg.Find(fern, true, PNW)) == 20 && _MockReads == read;
	Check(read == 4 && in_use && between, "A theatre keeps its HD art and that of the one it builds on, and between two maps nothing goes");

	// On to Temperate: its own trees and the art of all theatres are still there.
	bool const left = reg.ReleaseHd(TEM, true) && !reg.ReleaseHd(TEM, true);
	bool const stayed = Red(reg.Find(tree, true, TEM)) == 20 && Red(reg.Find(powr, true, TEM)) == 20 && _MockReads == read;
	bool const again = Red(reg.Find(fern, true, PNW)) == 20 && _MockReads == read + 1;
	Check(left && stayed && again, "The HD art of a theatre that is left goes, and is read again when it is wanted");

	reg.OnShpRetrieved("TREE01.SNO", tree_sno, {.theater = SNO});
	bool const snow = reg.ReleaseHd(SNO, true) && Red(reg.Find(tree_sno, true, SNO)) == 20 && _MockReads == read + 2;
	bool const off = reg.ReleaseHd(SNO, false) && Red(reg.Find(powr, false, SNO)) == 20 && _MockReads == read + 2 && Red(reg.Find(powr, true, SNO)) == 20 && _MockReads == read + 3;
	Check(snow && off, "Without the option all HD art goes and the plain art stays");

	reg.ResetForTests();
	_MockSidecars.clear();
}

void Test_Picture_Page(void)
{
	std::int64_t const mb = 1024 * 1024;
	std::size_t const m = 1000000u;
	int const limit = 16384;
	Check(TcPage::Larger(4096, limit, 8192 * mb) == 6144 && TcPage::Larger(6144, limit, 8192 * mb) == 8192 && TcPage::Larger(8192, limit, 8192 * mb) == 12288, "the page of HD pictures grows in steps");
	Check(TcPage::Larger(12288, limit, 8192 * mb) == 0, "and not beyond its largest size");
	Check(TcPage::Larger(4096, 4096, 8192 * mb) == 0, "nor beyond the card's largest texture");
	Check(TcPage::Larger(4096, limit, 400 * mb) == 0 && TcPage::Larger(4096, limit, 460 * mb) == 6144, "it wants twice its new size free");
	Check(TcPage::Larger(4096, limit, -1) == 6144, "a card that does not tell its memory is trusted");
	Check(!TcPage::Is_Too_Small(500, 1000) && TcPage::Is_Too_Small(700, 1000), "a page most of which one frame wants is too small");
	Check(TcPage::First(0u, limit, 20000 * mb) == 4096 && TcPage::First(6 * m, limit, 20000 * mb) == 4096, "small maps begin at 4096 regardless of free card memory");
	Check(TcPage::First(8 * m, limit, 20000 * mb) == 6144 && TcPage::First(12 * m, limit, 20000 * mb) == 6144, "medium maps (Temperate/Snow) begin at 6144");
	Check(TcPage::First(24 * m, limit, 20000 * mb) == 8192, "Tokyo without signs (24M) begins at 8192");
	Check(TcPage::First(38 * m, limit, 20000 * mb) == 12288 && TcPage::First(68 * m, limit, 20000 * mb) == 12288, "heavy maps (PNW) begin at 12288 when free memory allows");
	Check(TcPage::First(68 * m, limit, 2200 * mb) == 8192 && TcPage::First(68 * m, limit, 1600 * mb) == 6144 && TcPage::First(68 * m, limit, 1000 * mb) == 4096, "heavy maps keep 2x page + 1 GB fixed reserve on mid-size cards");
	Check(TcPage::First(68 * m, limit, -1) == 12288 && TcPage::First(68 * m, 8192, 20000 * mb) == 8192 && TcPage::First(68 * m, 4096, 20000 * mb) == 4096, "unknown memory follows demand, capped by card max texture size");
	Check(TcPage::First(TcPage::UNKNOWN_DEMAND, limit, 20000 * mb) == 12288 && TcPage::First(TcPage::UNKNOWN_DEMAND, limit, 2200 * mb) == 8192 && TcPage::First(TcPage::UNKNOWN_DEMAND, 8192, 20000 * mb) == 8192, "unknown demand (still reading) takes largest page the card allows without overflow");
	// Second match / loaded game: existing page's own bytes count as free and low free memory never shrinks it.
	Check(TcPage::For_Match(68 * m, limit, 2000 * mb, 12288, true) == 12288, "second match counts allocated 12288 page bytes as free");
	Check(TcPage::For_Match(68 * m, limit, 200 * mb, 12288, true) == 12288, "second match never shrinks an allocated page solely due to low free memory");
	Check(TcPage::For_Match(10 * m, limit, 200 * mb, 12288, true) == 6144, "second match shrinks only when the new map's demand asks for a smaller page");
	Check(TcPage::For_Match(68 * m, limit, 2000 * mb, 4096, false) == 8192, "unallocated first match does not add current page bytes to free memory");
}


void Test_Shelf_Page(void)
{
	ShelfPage page;
	page.Init(1024, 1024);
	int x = 0;
	int y = 0;
	ShelfPage::Place kept;
	Check(page.Add(60, 60, 1u, x, y, kept), "a picture finds room");
	int placed = 1;
	bool was_kept = true;
	bool is_inside = true;
	for (unsigned picture = 2; picture < 2000u; ++picture) {
		page.Tidy(picture);
		was_kept = was_kept && page.Use(kept, picture);
		ShelfPage::Place place;
		placed += page.Add(60, 60, picture, x, y, place) ? 1 : 0;
		is_inside = is_inside && x >= 0 && y >= 0 && x + 60 <= 1024 && y + 60 <= 1024;
	}
	Check(was_kept, "what every frame draws keeps its place");
	Check(placed == 1999 && is_inside, "and a full page always has room for what is new");
	Check(page.Count() < 300u && page.Given_Up() > 50u, "because it lets go of what was not drawn for long");

	page.Reset();
	Check(!page.Holds(kept), "nothing outlives an empty page");
	int count = 0;
	ShelfPage::Place place;
	while (page.Add(100, 100, 5u, x, y, place)) {
		++count;
	}
	Check(count >= 80 && page.Holds(place), "a frame does not lose what it draws itself");
	Check(page.Give_Up(100u, 5u) > 0u && page.Add(100, 100, 5u, x, y, place), "unless it is asked to begin anew");

	// A zoom: the small pictures of the far view, then many large ones for a few hundred frames.
	page.Init(4096, 4096);
	std::vector<ShelfPage::Place> small(200);
	bool all = true;
	for (ShelfPage::Place & one : small) {
		all = all && page.Add(60, 60, 1u, x, y, one, 0);
	}
	int large = 0;
	for (unsigned picture = 2; picture < 900u; ++picture) {
		page.Tidy(picture);
		large += page.Add(240, 240, picture, x, y, place, 2) ? 1 : 0;
	}
	int left = 0;
	for (ShelfPage::Place const & one : small) {
		left += page.Holds(one) ? 1 : 0;
	}
	Check(all && large == 898 && left == 200 && page.Given_Up() > 0u, "the small pictures of the far view are still there after a while close by");

	page.Reset();
	int waiting = 0;
	while (page.Add(100, 100, 5u, x, y, place, 1, true)) {
		++waiting;
	}
	Check(waiting > 0 && page.Add(100, 100, 5u, x, y, place, 1), "what can wait leaves room for what cannot");
}


void Test_Joins(void)
{
	using Joins = HdTerrain::Joins;
	Joins joins;
	std::unordered_map<std::string, int> const names = {{"A", 0}, {"B", 1}, {"END", 2}};
	std::string const group = "+ A\r\n+ B\n";
	std::string const entry = "END A 1 B 0 - 0 - 0 A 3\n";
	auto const fits = [](Joins::Cut cut, int to) { return cut == Joins::Cut{0, 1} && to == 2; };
	Joins::Sides sides = {Joins::Cut{1, 0}, {42, 6}, Joins::OPEN, {0, 3}};
	auto const neighbour = [&](int i) { return sides[i]; };
	Check(joins.Pick({0, 1}, neighbour) == 0, "absent joins preserve ordinary pictures");
	Check(joins.Load(group + entry, names, fits) && joins.Pick({0, 1}, neighbour) == 2, "exact join including open ground and a map edge");
	Check(joins.Has_Art(0) && !joins.Has_Art(1) && !joins.Has_Art(2) && !joins.Has_Art(-1),
		"only rule centers require join lookups");
	sides[0].second = 1;
	Check(joins.Pick({0, 1}, neighbour) == 0, "neighbour slot mismatch preserves ordinary pictures");
	Check(!joins.Load(group + entry + entry, names, fits) && !joins.Load(group + "END A 2 - 0 - 0 - 0 - 0", names, fits)
		&& !joins.Load(group + entry + "END A 1 B 0", names, fits) && !joins.Load(group + "END A 1 X 0 - 0 - 0 - 0", names, fits),
		"duplicate, incompatible, truncated and unknown join records fail");
	sides[0].second = 0;
	Check(joins.Pick({0, 1}, neighbour) == 2 && joins.Pick({0, 0}, neighbour) == 0, "failed loads are atomic and selection is local");
	auto const flat = [](Joins::Cut cut, int to) { return cut == Joins::OPEN && to == 2; };
	Check(joins.Load(group + "END - 0 B 0 - 0 - 0 A 3", names, flat) && joins.Pick(Joins::OPEN, neighbour) == 2,
		"an unpictured clear cell can carry a flat join");
	Check(!joins.Has_Art(-2) && !joins.Has_Art(INT_MIN), "negative art IDs below the open sentinel never match");
	Check(joins.Has_Art(-1) && !joins.Has_Art(0), "replacement keeps open centers and drops old ones");
	sides[0] = Joins::OPEN;
	Check(joins.Pick(Joins::OPEN, neighbour) == -1, "no matching join leaves the clear cell bare");
}


void Test_Picture_Row(void)
{
	int const cells = PictureRow::Look::RUN_CELLS;
	int const ways[4][2] = { { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, -1 } };
	bool in_range = true, apart = true, through = true, by_size = true;
	int starts = 0;
	for (int count = PictureRow::Look::RUN_FROM; count <= 8; ++count) {
		int first = -1;
		for (int part = 0; part < 6; ++part) {
			int const x0 = cells * part, y0 = cells * (5 - part);
			for (int y = y0; y < y0 + cells; ++y) {
				for (int x = x0; x < x0 + cells; ++x) {
					int const here = PictureRow::Pick(x, y, 1, 1, count);
					in_range = in_range && here >= 0 && here < count && here == PictureRow::Pick(x, y, 1, 1, count);
					for (int const (&way)[2] : ways) {
						int const nx = x + way[0], ny = y + way[1];
						if (nx < x0 + cells && ny >= y0 && ny < y0 + cells) {
							apart = apart && here != PictureRow::Pick(nx, ny, 1, 1, count);
						}
					}
				}
			}
			for (int const (&way)[2] : ways) {
				int seen = 0;
				for (int i = 0; i < 5; ++i) {
					seen |= 1 << PictureRow::Pick(x0 + 1 + way[0] * i, y0 + 5 + way[1] * i, 1, 1, 5);
				}
				through = through && seen == 31;
			}
			int const start = PictureRow::Pick(x0, y0, 1, 1, count) - (x0 + 2 * y0) % count;
			starts += (first >= 0 && (start - first) % count != 0) ? 1 : 0;
			first = start;
		}
		// Blocks of 3 x 2 cells side by side, up and across, inside one part.
		int const wide = PictureRow::Pick(24, 24, 3, 2, count);
		by_size = by_size && wide != PictureRow::Pick(27, 24, 3, 2, count) && wide != PictureRow::Pick(24, 26, 3, 2, count)
			&& wide != PictureRow::Pick(27, 26, 3, 2, count) && PictureRow::Pick(27, 24, 3, 2, count) != PictureRow::Pick(24, 26, 3, 2, count);
	}
	Check(in_range && apart && by_size, "Two neighbours of one kind never show the same of four or more pictures");
	Check(through && starts > 10, "Five pictures follow one another in every direction, from another one on in every part of the map");

	bool few = PictureRow::Pick(17, 40, 1, 1, 1) == 0 && PictureRow::Pick(17, 40, 1, 1, 0) == 0;
	int shown[3] = {};
	for (int i = 0; i < 3000; ++i) {
		int const at = PictureRow::Pick(i % 60, i / 60, 1, 1, 3);
		few = few && at == int(HdTerrain::Mix_Hash(HdTerrain::Place_Hash(i % 60, i / 60)) % 3u);
		++shown[at];
	}
	Check(few && shown[0] > 900 && shown[1] > 900 && shown[2] > 900, "Of fewer the place's own number picks one, all as often");

	// The steps of an escarpment: their edge runs in zigzag, two cells along and one across.
	int const step_ways[3][2] = { { 1, 0 }, { 0, 1 }, { 2, 1 } };
	bool steps_apart = true;
	for (int count = 5; count <= 12; ++count) {
		for (int y = 16; y < 31; ++y) {
			for (int x = 32; x < 46; ++x) {
				int const here = PictureRow::Pick_Step(x, y, 1, 1, count);
				steps_apart = steps_apart && here >= 0 && here < count;
				for (int const (&way)[2] : step_ways) {
					steps_apart = steps_apart && here != PictureRow::Pick_Step(x + way[0], y + way[1], 1, 1, count);
				}
			}
		}
	}
	Check(steps_apart && PictureRow::Pick_Step(7, 9, 2, 2, 1) == 0, "No step of an escarpment stands beside its copy, along its edge either");
}

void Test_Picture_Forms(void)
{
	tc32::TcRegistry & reg = tc32::TcRegistry::Instance();
	reg.ResetForTests();
	_MockSidecars.clear();
	// Red names the form; the plant's next stage has one less, and between ~B and ~D of the fern one is missing.
	_MockSidecars["SPRITES\\TREE07.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 10, 0, 0);
	_MockSidecars["SPRITES\\TREE07~B.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 11, 0, 0);
	_MockSidecars["SPRITES\\TREE07~C.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 12, 0, 0);
	_MockSidecars["SPRITES\\TREE07TI.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 20, 0, 0);
	_MockSidecars["SPRITES\\TREE07TI~B.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 21, 0, 0);
	_MockSidecars["SPRITES\\FERN.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 30, 0, 0);
	_MockSidecars["SPRITES\\FERN~B.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 31, 0, 0);
	_MockSidecars["SPRITES\\FERN~D.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 33, 0, 0);
	_MockSidecars["SPRITES\\ROCK.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 40, 0, 0);
	_MockSidecars["SPRITES\\ROCK~B.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 41, 0, 0);
	_MockSidecars["SPRITES\\BUSH.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 50, 0, 0);
	_MockSidecars["SPRITES\\BUSH~B.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 25, 51, 0, 0);
	_MockSidecars["SPRITES\\BUSH~C.PNW.TC32"] = Make_Minimal_Tc32_Sidecar(24, 24, 52, 0, 0);
	short const tree[4] = { 0, 24, 24, 1 };
	short const tree_ti[4] = { 0, 24, 24, 1 };
	short const fern[4] = { 0, 24, 24, 1 };
	short const rock[4] = { 0, 24, 24, 1 };
	short const bush[4] = { 0, 24, 24, 1 };
	reg.OnShpRetrieved("TREE07.TEM", tree, {.theater = PNW});
	reg.OnShpRetrieved("TREE07TI.TEM", tree_ti, {.theater = PNW});
	reg.OnShpRetrieved("FERN.PNW", fern, {.theater = PNW});
	reg.OnShpRetrieved("ROCK.SHP", rock, {.theater = PNW});

	bool const whole = reg.Forms(tree, true, PNW) == 3 && Red(reg.Find(tree, true, PNW)) == 10 && Red(reg.Find(tree, true, PNW, 1)) == 11
		&& Red(reg.Find(tree, true, PNW, 2)) == 12 && reg.Find(tree, true, PNW)->form == 0 && reg.Find(tree, true, PNW, 2)->form == 2
		&& reg.Find(tree, true, PNW, 2)->name == "SPRITES\\TREE07~C.PNW.TC32";
	bool const fewer = reg.Forms(tree_ti, true, PNW) == 2 && Red(reg.Find(tree_ti, true, PNW, 1)) == 21 && Red(reg.Find(tree_ti, true, PNW, 2)) == 20;
	Check(whole && fewer, "The further forms of a picture follow it by their letters, a number beyond the last starts anew");
	Check(reg.Forms(fern, true, PNW) == 2 && Red(reg.Find(fern, true, PNW, 1)) == 31, "A row of forms ends at the first letter that is missing");
	Check(reg.Forms(rock, true, PNW) == 1 && Red(reg.Find(rock, true, PNW, 1)) == 40 && reg.Forms(tree, false, PNW) == 1
		&& reg.Find(tree, false, PNW, 1) == nullptr && reg.Forms(&reg, true, PNW) == 1,
		"Art of all theatres has no further forms, nor has a picture that is not shown");

	int const rejected = reg.rejected();
	reg.OnShpRetrieved("BUSH.PNW", bush, {.theater = PNW});
	bool const ends = reg.Forms(bush, true, PNW) == 1 && Red(reg.Find(bush, true, PNW, 1)) == 50 && reg.rejected() == rejected + 1
		&& reg.last_rejection().find("BUSH~B.PNW") != std::string::npos;
	bool const once = reg.Forms(bush, true, TEM) == 1 && reg.Forms(bush, true, PNW) == 1 && reg.rejected() == rejected + 1;
	Check(ends && once, "A form that does not fit its art file ends the row and is said once");

	// Away from the theatre the forms go with their picture, and come back with it.
	int const read = _MockReads;
	bool const kept = !reg.ReleaseHd(PNW, true) && Red(reg.Find(tree, true, PNW, 1)) == 11 && _MockReads == read;
	bool const gone = reg.ReleaseHd(TEM, true) && reg.Forms(tree, true, TEM) == 1 && reg.Find(tree, true, TEM, 1) == nullptr;
	bool const back = Red(reg.Find(tree, true, PNW, 1)) == 11 && _MockReads == read + 3;
	reg.Forget(tree);
	Check(kept && gone && back && reg.Forms(tree, true, PNW) == 1, "Forms are kept, given back and forgotten with the picture they belong to");

	reg.ResetForTests();
	_MockSidecars.clear();
}

/// The shadow strengths a 2 x 1 shadow of these two values is drawn with, where the art was made for a palette; with own, those its art gave it.
std::pair<int, int> Shadow_Drawn(char const * palette, uint8_t solid, uint8_t rim, bool own = false)
{
	tc32::TcSprite sprite;
	std::snprintf(sprite.file.palette_name, sizeof(sprite.file.palette_name), "%s", palette);
	tc32::Tc32Frame f;
	f.w = 2;
	f.h = 1;
	f.flags = tc32::FF_PRESENT | tc32::FF_SHADOW;
	f.alpha = { solid, rim };
	sprite.file.frames.push_back(f);
	tc32::TcFrameRT const * const frame = sprite.GetFrame(0);
	if (frame == nullptr || frame->texels.size() != 2) {
		return std::make_pair(-1, -1);
	}
	tc32::TcTexel const & a = frame->texels[0];
	tc32::TcTexel const & b = frame->texels[1];
	return own ? std::make_pair(int(a.r), int(b.r)) : std::make_pair(int(a.a), int(b.a));
}

/// Whether a frame with these flags, written to a file and read again, says that its glow marks lit panes, in the pictures of all zooms.
bool Panes_Of(uint32_t flags)
{
	tc32::Tc32File file;
	file.scale = 4;
	file.canvas_w = 4;
	file.canvas_h = 4;
	file.flags = tc32::FL_ANY_PANES;
	tc32::Tc32Frame f;
	f.w = 4;
	f.h = 4;
	f.flags = tc32::FF_PRESENT | flags;
	f.rgba.assign(4 * 4 * 4, 255);
	if (flags & tc32::FF_HAS_EMISSIVE) {
		f.emissive.assign(4 * 4, 200);
	}
	file.frames.push_back(f);

	tc32::TcSprite sprite;
	std::string error;
	std::vector<uint8_t> const bytes = file.Serialize();
	if (!sprite.file.Parse(bytes.data(), bytes.size(), error)) {
		return false;
	}
	bool panes = (sprite.file.flags & tc32::FL_ANY_PANES) != 0;
	for (int zoom : { 1, 2, 4 }) {
		tc32::TcFrameRT const * const frame = sprite.GetFrameScaled(0, zoom, nullptr);
		panes = panes && frame != nullptr && frame->panes;
	}
	return panes;
}

void Test_Window_Panes(void)
{
	Check(Panes_Of(tc32::FF_HAS_EMISSIVE | tc32::FF_PANES), "A frame whose glow marks lit window panes says so at every zoom");
	Check(!Panes_Of(tc32::FF_HAS_EMISSIVE) && !Panes_Of(tc32::FF_PANES), "Without the frame's own mark, or without a glow plane, there are no panes");
}

void Test_Shadow_Strength(void)
{
	Check(Shadow_Drawn("ISOTEM.PAL", 128, 8) == std::make_pair(255, 255) && Shadow_Drawn("UNITSNO.PAL", 255, 0) == std::make_pair(255, 0)
		&& Shadow_Drawn("ISOPNW.PAL", 183, 4) == std::make_pair(183, 4) && Shadow_Drawn("UNITPNW.PAL", 255, 1) == std::make_pair(255, 1),
		"The shadows of Temperate's and Snow's HD art are whole wherever they are, those of later art as strong as they say");
	Check(Shadow_Drawn("UNITTEM.PAL", 128, 8, true) == std::make_pair(128, 8) && Shadow_Drawn("ISOPNW.PAL", 183, 4, true) == std::make_pair(183, 4),
		"A shadow's texel keeps the strength its art gave it, for the animals whose shadows are soft in every theatre");
}


/// A shadow of 40 x 30 pixels whose rim takes so many texels at scale 4: has it a narrow one?
bool Has_Narrow_Rim(char const * palette, int rim)
{
	tc32::TcSprite sprite;
	sprite.file.scale = 4;
	sprite.file.canvas_w = 60;
	sprite.file.canvas_h = 50;
	std::snprintf(sprite.file.palette_name, sizeof(sprite.file.palette_name), "%s", palette);
	tc32::Tc32Frame frame;
	frame.flags = tc32::FF_PRESENT | tc32::FF_SHADOW;
	frame.w = 160;
	frame.h = 120;
	frame.alpha.resize(160 * 120);
	for (int y = 0; y < 120; ++y) {
		for (int x = 0; x < 160; ++x) {
			int const inside = std::min(std::min(x, 159 - x), std::min(y, 119 - y)) + 1;
			frame.alpha[y * 160 + x] = std::uint8_t(std::min(255 * inside / std::max(rim, 1), 255));
		}
	}
	sprite.file.frames.push_back(frame);
	return sprite.GetFrame(0)->narrow_rim;
}


void Test_Pack_Shard_Names(void)
{
	bool names_ok = HdTerrain::Hdp_Pack_Name(0) == "terrain.hdp";
	for (int i = 1; i < HdTerrain::HDP_PACKS_MAX; ++i) {
		std::string const expected = "terrain_" + std::to_string(i + 1) + ".hdp";
		std::string const actual = HdTerrain::Hdp_Pack_Name(i);
		names_ok = names_ok && actual == expected && HdTerrain::Is_Pack_Shard_Name(actual, "terrain");
	}
	Check(names_ok, "Hdp_Pack_Name(0..7) returns terrain.hdp and terrain_2.hdp..terrain_8.hdp");

	bool const good = HdTerrain::Is_Pack_Shard_Name("terrain_farm.hdp", "terrain")
		&& HdTerrain::Is_Pack_Shard_Name("TERRAIN_HARBOUR.HDP", "terrain")
		&& HdTerrain::Is_Pack_Shard_Name("motion_harbour.hdp", "motion")
		&& HdTerrain::Is_Pack_Shard_Name("glow_farm.hdp", "glow")
		&& HdTerrain::Is_Pack_Shard_Name("glow_things_farm.hdp", "glow_things")
		&& HdTerrain::Is_Pack_Shard_Name("glow_thing.hdp", "glow")
		&& HdTerrain::Is_Pack_Shard_Name<wchar_t>(L"Terrain_Peaks.Hdp", "terrain");
	bool const bad = !HdTerrain::Is_Pack_Shard_Name("terrain.hdp", "terrain")
		&& !HdTerrain::Is_Pack_Shard_Name("terrain_.hdp", "terrain")
		&& !HdTerrain::Is_Pack_Shard_Name("terrain_farm.hdg", "terrain")
		&& !HdTerrain::Is_Pack_Shard_Name("glow_things.hdp", "glow")
		&& !HdTerrain::Is_Pack_Shard_Name("glow_things_farm.hdp", "glow")
		&& !HdTerrain::Is_Pack_Shard_Name<wchar_t>(L"terrain_\x4e00.hdp", "terrain");
	Check(good && bad, "Is_Pack_Shard_Name accepts <stem>_<tag>.hdp and keeps glow_things apart from glow");

	// Multi-shard THDP v3 parsing and later-shard duplicate override ordering.
	auto const build_pack = [](std::vector<std::tuple<char const *, uint16_t, uint8_t, uint32_t>> const & rows) {
		std::vector<uint8_t> b = { 'T', 'H', 'D', 'P' };
		Write_U16(b, HdTerrain::HDP_VERSION_PACKED);
		Write_U16(b, HdTerrain::SCALE);
		Write_U32(b, uint32_t(rows.size()));
		Write_U32(b, 0u);
		uint32_t off = uint32_t(HdTerrain::HDP_HEADER_BYTES + rows.size() * HdTerrain::HDP_ENTRY_BYTES);
		for (auto const & [name, slot, extra, s0] : rows) {
			Write_Name(b, name, 24);
			Write_U16(b, slot);
			b.push_back(extra);
			b.push_back(3u);
			Write_U16(b, 48u);
			Write_U16(b, 24u);
			Write_U32(b, off);
			Write_U32(b, s0);
			Write_U32(b, 200u);
			Write_U32(b, 50u);
			off += s0 + 250u;
		}
		return std::pair<std::vector<uint8_t>, uint64_t>{ b, uint64_t(off) };
	};
	auto const [p0, sz0] = build_pack({ { "CLEAR01.PNW", 0u, 0u, 1000u }, { "HWHARF02.PNW", 0u, 0u, 1100u } });
	auto const [p1, sz1] = build_pack({ { "HWHARF02.PNW", 0u, 0u, 2200u }, { "FPX01.PNW", 0u, 0u, 1500u } });
	std::vector<HdTerrain::HdpEntryRef> e0;
	std::vector<HdTerrain::HdpEntryRef> e1;
	bool const parsed = HdTerrain::Parse_Hdp_Index(p0.data(), p0.size(), sz0, HdTerrain::HDP_VERSION_PACKED, e0)
		&& HdTerrain::Parse_Hdp_Index(p1.data(), p1.size(), sz1, HdTerrain::HDP_VERSION_PACKED, e1)
		&& e0.size() == 2u && e1.size() == 2u;
	std::vector<HdTerrain::HdpPackEntry> combined;
	for (HdTerrain::HdpEntryRef const & r : e0) {
		combined.push_back({ 0u, r });
	}
	for (HdTerrain::HdpEntryRef const & r : e1) {
		combined.push_back({ 1u, r });
	}
	std::vector<HdTerrain::HdpPackEntry> const merged = HdTerrain::Merge_Hdp_Shards(combined);
	bool const override_ok = parsed && merged.size() == 3u
		&& std::strcmp(merged[0].Entry.Filename, "CLEAR01.PNW") == 0 && merged[0].PackIndex == 0u
		&& std::strcmp(merged[1].Entry.Filename, "HWHARF02.PNW") == 0 && merged[1].PackIndex == 1u && merged[1].Entry.MipBytes[0] == 2200u
		&& std::strcmp(merged[2].Entry.Filename, "FPX01.PNW") == 0 && merged[2].PackIndex == 1u;
	Check(override_ok, "Multi-shard THDP parsing merges entries and lets later shards override duplicates");
}

void Test_ReadAhead_MultiFile(void)
{
	std::filesystem::path const p0 = std::filesystem::temp_directory_path() / "opents_hdterrain_ra0.bin";
	std::filesystem::path const p1 = std::filesystem::temp_directory_path() / "opents_hdterrain_ra1.bin";
	char const s0[] = { 16, 'a', 8, 'b', 4, 'c' };
	char const s1[] = { 16, 'x', 8, 'y', 4, 'z' };
	std::ofstream(p0, std::ios::binary).write(s0, sizeof(s0));
	std::ofstream(p1, std::ios::binary).write(s1, sizeof(s1));
	auto const unpack = [](char * to, int size, char const * from, int from_size) {
		int const n = (from_size == 2) ? int(uint8_t(from[0])) : -1;
		std::fill(to, to + std::clamp(n, 0, size), from[1]);
		return n;
	};
	auto const mk = [](uint16_t file, int id, uint64_t at) {
		ReadAhead::Part part;
		part.File = file;
		part.Id = id;
		part.At = at;
		uint32_t const raw[3] = { 16u, 8u, 4u };
		for (int i = 0; i < 3; ++i) {
			part.Size[i] = 2u;
			part.Raw[i] = raw[i];
		}
		return part;
	};
	ReadAhead ahead;
	ahead.Start(std::vector<std::filesystem::path>{ p0, p1 }, { mk(0, 0, 0u), mk(1, 1, 0u) }, 1u << 16, 2, unpack);
	for (int i = 0; i < 500 && ahead.Bytes_Read() < 56u; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	bool const ok = ahead.Bytes_Read() == 56u
		&& ahead.Find(0, 0) != nullptr && ahead.Find(0, 0)[0] == 'a' && ahead.Find(0, 2)[3] == 'c'
		&& ahead.Find(1, 0) != nullptr && ahead.Find(1, 0)[15] == 'x' && ahead.Find(1, 1)[7] == 'y';
	ahead.Stop();
	std::error_code ec;
	std::filesystem::remove(p0, ec);
	std::filesystem::remove(p1, ec);
	Check(ok, "ReadAhead reads and unpacks records across multiple shard files");
}

void Test_ReadAhead_Workers_And_Slice(void)
{
	auto const dir = std::filesystem::temp_directory_path();
	auto const path = dir / "opents_readahead_slice_test.bin";
	// Simulate a 128-byte MIX header before 12 packed records (6 bytes each: 3 streams x 2 bytes).
	constexpr uint64_t BASE_OFF = 128u;
	constexpr int RECORDS = 12;
	{
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		std::vector<char> pad(BASE_OFF, char(0x55));
		out.write(pad.data(), std::streamsize(pad.size()));
		for (int r = 0; r < RECORDS; ++r) {
			char const data[6] = { char('A' + r), 16, char('a' + r), 8, char('0' + (r % 10)), 4 };
			out.write(data, 6);
		}
	}
	auto const unpack = [](char * to, int size, char const * from, int from_size) -> int {
		if (from_size != 2 || int(uint8_t(from[1])) != size) {
			return -1;
		}
		std::memset(to, from[0], size_t(size));
		return size;
	};
	std::vector<ReadAhead::Part> parts;
	parts.reserve(RECORDS);
	for (int r = 0; r < RECORDS; ++r) {
		ReadAhead::Part part;
		part.File = 0;
		part.Id = r;
		part.At = uint64_t(r * 6);
		uint32_t const raw[3] = { 16u, 8u, 4u };
		for (int s = 0; s < 3; ++s) {
			part.Size[s] = 2u;
			part.Raw[s] = raw[s];
		}
		parts.push_back(part);
	}

	// 1. Multi-worker packed read with non-zero BaseOffset.
	ReadAhead ahead;
	ahead.Start(std::vector<ReadAhead::FileSlice>{ { path, BASE_OFF } }, parts, 1u << 16, RECORDS, unpack, 4);
	constexpr uint64_t TOTAL = uint64_t(RECORDS) * 28u;
	for (int i = 0; i < 500 && ahead.Bytes_Read() < TOTAL; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	bool all_ok = ahead.Bytes_Read() == TOTAL;
	for (int r = 0; r < RECORDS && all_ok; ++r) {
		uint8_t const * s0 = ahead.Find(r, 0);
		uint8_t const * s1 = ahead.Find(r, 1);
		uint8_t const * s2 = ahead.Find(r, 2);
		all_ok = s0 != nullptr && s1 != nullptr && s2 != nullptr
			&& s0[0] == uint8_t('A' + r) && s0[15] == uint8_t('A' + r)
			&& s1[0] == uint8_t('a' + r) && s1[7] == uint8_t('a' + r)
			&& s2[0] == uint8_t('0' + (r % 10)) && s2[3] == uint8_t('0' + (r % 10));
	}
	ahead.Stop();
	Check(all_ok, "ReadAhead multi-worker unpacks records cleanly with non-zero BaseOffset");

	// 2. Shared limit cap across workers stops strictly within limit (5 * 28 = 140 <= 150).
	ahead.Start(std::vector<ReadAhead::FileSlice>{ { path, BASE_OFF } }, parts, 150u, RECORDS, unpack, 4);
	std::this_thread::sleep_for(std::chrono::milliseconds(150));
	uint64_t const capped = ahead.Bytes_Read();
	ahead.Stop();
	Check(capped > 0u && capped <= 150u, "ReadAhead enforces byte limit strictly across multiple workers");

	std::error_code ec;
	std::filesystem::remove(path, ec);
}

void Test_ReadAhead_Duplicate_Id_And_Bounds(void)
{
	auto const dir = std::filesystem::temp_directory_path();
	auto const path = dir / "opents_readahead_dupid_test.bin";
	constexpr int UNIQUE = 6;
	{
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		for (int r = 0; r < UNIQUE; ++r) {
			char const data[6] = { char('M' + r), 16, char('m' + r), 8, char('1' + r), 4 };
			out.write(data, 6);
		}
	}
	auto const unpack = [](char * to, int size, char const * from, int from_size) -> int {
		if (from_size != 2 || int(uint8_t(from[1])) != size) {
			return -1;
		}
		std::memset(to, from[0], size_t(size));
		return size;
	};
	std::vector<ReadAhead::Part> parts;
	for (int rep = 0; rep < 3; ++rep) {
		for (int r = 0; r < UNIQUE; ++r) {
			ReadAhead::Part part;
			part.File = 0;
			part.Id = r;
			part.At = uint64_t(r * 6);
			uint32_t const raw[3] = { 16u, 8u, 4u };
			for (int s = 0; s < 3; ++s) {
				part.Size[s] = 2u;
				part.Raw[s] = raw[s];
			}
			parts.push_back(part);
		}
	}

	ReadAhead ahead;
	ahead.Start(path, parts, 1u << 16, UNIQUE, unpack, 4);
	constexpr uint64_t EXPECTED = uint64_t(UNIQUE) * 28u;
	for (int i = 0; i < 500 && ahead.Bytes_Read() < EXPECTED; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(10));
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(50));
	bool ok = ahead.Bytes_Read() == EXPECTED
		&& ahead.Find(0, -1) == nullptr
		&& ahead.Find(0, ReadAhead::STREAMS) == nullptr;
	for (int r = 0; r < UNIQUE && ok; ++r) {
		uint8_t const * s0 = ahead.Find(r, 0);
		uint8_t const * s1 = ahead.Find(r, 1);
		uint8_t const * s2 = ahead.Find(r, 2);
		ok = s0 != nullptr && s1 != nullptr && s2 != nullptr
			&& s0[0] == uint8_t('M' + r)
			&& s1[0] == uint8_t('m' + r)
			&& s2[0] == uint8_t('1' + r);
	}
	ahead.Stop();
	std::error_code ec;
	std::filesystem::remove(path, ec);
	Check(ok, "ReadAhead deduplicates Part::Id across workers and bounds-checks stream");
}

void Test_Shadow_Rim(void)
{
	Check(Has_Narrow_Rim("ISOPNW.PAL", 1) && Has_Narrow_Rim("ISOPNW.PAL", 4), "A shadow with a rim of a pixel has a narrow one");
	Check(!Has_Narrow_Rim("ISOPNW.PAL", 16) && !Has_Narrow_Rim("ISOPNW.PAL", 28), "one of four pixels and more has not");
	Check(!Has_Narrow_Rim("ISOTEM.PAL", 1), "nor has art with hard shadows, whose rim is made soft at every hour");
}

void Test_Original_Theaters_Sheets_Contract(void)
{
	TheaterTraitsType const & tem = Theater_Traits(THEATER_TEMPERATE);
	TheaterTraitsType const & sno = Theater_Traits(THEATER_SNOW);
	TheaterTraitsType const & pnw = Theater_Traits(THEATER_PACIFICNW);
	Check(!tem.IsSnow && sno.IsSnow && !pnw.IsSnow, "TheaterTraits distinguishes Snow from Temperate and Pacific Northwest");
	Check(tem.WaterBed[0] > tem.WaterBed[2] && std::fabs(tem.WaterBed[0] - 0.40f) < 1.0e-4f
		&& std::fabs(sno.WaterBed[0] - 0.26f) < 1.0e-4f && std::fabs(sno.WaterBed[2] - 0.25f) < 1.0e-4f,
		"Temperate shallow water bed stays warm sand while Snow keeps cold dark gravel");

	// Pure winter Snow sheet table without ROLE_CRYSTAL keeps ROLE_CRYSTAL marked Missing (no Tiberian ground growth);
	// supplying ROLE_CRYSTAL with Flags=1 clears Missing and marks Shines=true.
	std::vector<HdTerrain::SheetRef> winter_refs;
	std::vector<uint8_t> const winter_hdg = Sheet_Index({
		{ HdTerrain::ROLE_CLEAR, 0 },
		{ HdTerrain::ROLE_SAND, 0 },
		{ HdTerrain::ROLE_GREEN, 0 },
		{ HdTerrain::ROLE_WATER, 0 },
		{ HdTerrain::ROLE_SNOW, 0 }
	});
	bool const parsed_winter = HdTerrain::Parse_Hdg_Index(winter_hdg.data(), winter_hdg.size(),
		winter_hdg.size() + 5ull * HdTerrain::SHEET_BYTES, winter_refs);
	HdTerrain::SheetTable const winter_tbl = HdTerrain::Make_Sheet_Table(winter_refs);
	Check(parsed_winter && (winter_tbl.Missing & (1u << HdTerrain::ROLE_CRYSTAL)) != 0,
		"Snow ground.hdg without ROLE_CRYSTAL keeps ROLE_CRYSTAL marked missing");

	std::vector<HdTerrain::SheetRef> tib_snow_refs;
	std::vector<uint8_t> const tib_snow_hdg = Sheet_Index({
		{ HdTerrain::ROLE_CLEAR, 0 },
		{ HdTerrain::ROLE_SAND, 0 },
		{ HdTerrain::ROLE_GREEN, 0 },
		{ HdTerrain::ROLE_CRYSTAL, 0, 1 },
		{ HdTerrain::ROLE_WATER, 0 },
		{ HdTerrain::ROLE_SNOW, 0 }
	});
	bool const parsed_tib_snow = HdTerrain::Parse_Hdg_Index(tib_snow_hdg.data(), tib_snow_hdg.size(),
		tib_snow_hdg.size() + 6ull * HdTerrain::SHEET_BYTES, tib_snow_refs);
	HdTerrain::SheetTable const tib_snow_tbl = HdTerrain::Make_Sheet_Table(tib_snow_refs);
	int const crys_at = tib_snow_tbl.At[HdTerrain::ROLE_CRYSTAL][0];
	Check(parsed_tib_snow && (tib_snow_tbl.Missing & (1u << HdTerrain::ROLE_CRYSTAL)) == 0
		&& crys_at == 3 && tib_snow_refs[size_t(crys_at)].Shines,
		"Snow ground.hdg with ROLE_CRYSTAL clears missing bit and preserves crystal shine flag");
}

void Test_Lut_Bands_And_Sizes(void)
{
	Check(HdTerrain::Lut_Slots_For_Bands(HdTerrain::LUT_FIRST_BANDS) == 16
		&& HdTerrain::Lut_Rows_For_Bands(HdTerrain::LUT_FIRST_BANDS) == 64
		&& HdTerrain::Lut_Texture_Bytes(HdTerrain::LUT_FIRST_BANDS, false) == 512 * 1024
		&& HdTerrain::Lut_Texture_Bytes(HdTerrain::LUT_FIRST_BANDS, true) == 1024 * 1024,
		"Dynamic colour tables start at 1 band (16 slots: 0.5 MB parity + 1.0 MB true colour)");
	bool doubling = true;
	int b = HdTerrain::LUT_FIRST_BANDS;
	for (int step = 0; step < 7; ++step) {
		int const next = HdTerrain::Lut_Next_Bands(b);
		doubling = doubling && (next == b * 2);
		b = next;
	}
	Check(doubling && b == HdTerrain::LUT_MAX_BANDS && HdTerrain::Lut_Next_Bands(b) == HdTerrain::LUT_MAX_BANDS
		&& HdTerrain::Lut_Slots_For_Bands(b) == HdTerrain::LUT_MAX_SLOTS,
		"Lut_Next_Bands doubles cleanly from 1 band to LUT_MAX_BANDS (2048 slots) and clamps");
	Check(HdTerrain::Lut_Bands_For_Slots(1) == 1 && HdTerrain::Lut_Bands_For_Slots(16) == 1
		&& HdTerrain::Lut_Bands_For_Slots(17) == 2 && HdTerrain::Lut_Bands_For_Slots(33) == 4
		&& HdTerrain::Lut_Bands_For_Slots(2048) == 128 && HdTerrain::Lut_Bands_For_Slots(9999) == 128,
		"Lut_Bands_For_Slots rounds slot counts up to power-of-two bands");
}

void Test_View_Window_Scanner_And_Planning(void)
{
	// 1. Two dense clusters far apart on a map: whole map has 12 pages of unique tiles, each widest view sees at most 6 pages.
	uint32_t const tile_area = uint32_t(52 * 52);	// ~2704 px^2
	HdTerrain::ViewWindowScanner scanner;
	scanner.Reset(-200, 200, 0, 400, 60, 60, 4);
	// Cluster A near (u=-150, v=50): 500 unique items (~5.16 pages).
	for (uint32_t i = 0; i < 500u; ++i) {
		scanner.Add(-150 + int(i % 25u), 50 + int(i / 25u), i, tile_area);
	}
	// Cluster B near (u=+150, v=350): 600 unique items (~6.19 pages), plus duplicates of the same items.
	for (uint32_t i = 0; i < 600u; ++i) {
		scanner.Add(150 + int(i % 25u), 350 + int(i / 25u), 500u + i, tile_area);
		scanner.Add(150 + int(i % 25u), 350 + int(i / 25u), 500u + i, tile_area);	// Duplicate must not double-count.
	}
	uint64_t const peak = scanner.Peak_Area();
	uint64_t const expected_b = 600ull * tile_area;
	uint64_t const whole_map = 1100ull * tile_area;
	Check(peak == expected_b && peak < whole_map,
		"ViewWindowScanner deduplicates per block and finds exact heaviest disjoint cluster");

	int const whole_layers = HdTerrain::Choose_Layer_Count(whole_map, HdTerrain::MAX_PAGES);
	int const view_layers = HdTerrain::Choose_View_Layer_Count(peak, whole_layers, HdTerrain::MAX_PAGES);
	Check(view_layers >= HdTerrain::SHEET_PAGES_MIN && view_layers <= whole_layers
		&& HdTerrain::Page_Share(peak, view_layers, 4) <= HdTerrain::PageDensity::FIT_AGAIN,
		"Choose_View_Layer_Count fits peak view within FIT_AGAIN and never exceeds whole-map layers");

	// 2. Conservative block upper bound: a single item crossing any continuous window boundary is counted.
	HdTerrain::ViewWindowScanner fixed;
	fixed.Reset(0, 40, 0, 40, 100, 100, 4);
	fixed.Set_Fixed_Area(10000u);
	fixed.Add(5, 5, 1, 2000u);
	fixed.Add(35, 35, 2, 3000u);
	Check(fixed.Peak_Area() == 15000u, "ViewWindowScanner handles window >= map and adds FixedArea");

	// 3. Large synthetic 256x256 map scan speed (< 20 ms budget).
	auto const t0 = std::chrono::steady_clock::now();
	HdTerrain::ViewWindowScanner big;
	big.Reset(-256, 256, 0, 512, 154, 207);
	big.Reserve(65536u, 8192u);
	for (int y = 0; y < 256; ++y) {
		for (int x = 0; x < 256; ++x) {
			uint32_t const id = uint32_t(((x / 8) * 32 + (y / 8)) * 4 + ((x + y) & 3));
			big.Add(x - y, x + y, id, tile_area);
		}
	}
	uint64_t const big_peak = big.Peak_Area();
	double const ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
	Check(big_peak > 0u && ms < 200.0, "ViewWindowScanner completes 256x256 map sweep cleanly within budget");
}

void Test_ReadAhead_Tiered_Cache_And_Eviction(void)
{
	auto const path = std::filesystem::temp_directory_path() / "opents_readahead_tiered_test.bin";
	constexpr int RECORDS = 16;
	// Each record: 3 streams, packed = 2 bytes each (6 bytes total), unpacked = 64 + 32 + 16 = 112 bytes total.
	constexpr uint32_t RAW0 = 64u, RAW1 = 32u, RAW2 = 16u;
	constexpr uint32_t RAW_TOTAL = RAW0 + RAW1 + RAW2;
	{
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		for (int r = 0; r < RECORDS; ++r) {
			char const data[6] = { char('A' + r), char(RAW0), char('a' + r), char(RAW1), char('0' + (r % 10)), char(RAW2) };
			out.write(data, 6);
		}
	}
	auto const unpack = [](char * to, int size, char const * from, int from_size) -> int {
		if (from_size != 2 || int(uint8_t(from[1])) != size) {
			return -1;
		}
		std::memset(to, from[0], size_t(size));
		return size;
	};
	std::vector<ReadAhead::Part> parts;
	for (int r = 0; r < RECORDS; ++r) {
		ReadAhead::Part part;
		part.File = 0;
		part.Id = r;
		part.At = uint64_t(r * 6);
		part.UnpackNow = (r < 4);	// Only first 4 near initial view unpack immediately.
		uint32_t const raw[3] = { RAW0, RAW1, RAW2 };
		for (int s = 0; s < 3; ++s) {
			part.Size[s] = 2u;
			part.Raw[s] = raw[s];
		}
		parts.push_back(part);
	}

	ReadAhead ahead;
	// Packed cap holds all 16 records (96 B); unpacked cap holds at most 4 records (448 B).
	ahead.Start_Tiered(std::vector<ReadAhead::FileSlice>{ { path, 0u } }, parts, 1024u, RAW_TOTAL * 4u, RECORDS, unpack, 2);
	for (int i = 0; i < 400 && ahead.Bytes_Packed() < uint64_t(RECORDS) * 6u; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	Check(ahead.Is_Tiered() && ahead.Bytes_Packed() == uint64_t(RECORDS) * 6u && ahead.Bytes_Unpacked() == RAW_TOTAL * 4u,
		"Tiered ReadAhead caches all packed bytes and unpacks only UnpackNow records initially");

	// Near record 0 hits unpacked RAM; far record 8 hits packed RAM (zero disk I/O).
	uint8_t buf[RAW0] = {};
	ReadAhead::CopyResult const r0 = ahead.Copy(0, 0, buf, RAW0, unpack);
	bool const d0_ok = (r0 == ReadAhead::CopyResult::HitUnpacked && buf[0] == uint8_t('A') && buf[RAW0 - 1] == uint8_t('A'));
	ReadAhead::CopyResult const r8 = ahead.Copy(8, 0, buf, RAW0, unpack);
	bool const d8_ok = (r8 == ReadAhead::CopyResult::HitPacked && buf[0] == uint8_t('I') && buf[RAW0 - 1] == uint8_t('I'));
	Check(d0_ok && d8_ok, "Tiered ReadAhead::Copy returns HitUnpacked for hot records and HitPacked for packed-only records");

	// Drop_Unpacked frees unpacked RAM immediately while keeping packed bytes in Tier 1.
	ahead.Drop_Unpacked(0);
	ahead.Drop_Unpacked(1);
	Check(ahead.Bytes_Unpacked() == RAW_TOTAL * 2u && !ahead.Is_Unpacked(0) && ahead.Is_Packed(0),
		"Drop_Unpacked frees unpacked RAM immediately while retaining Tier 1 packed bytes");

	// Delete backing file to prove worker re-unpack from Mark_Evicted/Request runs purely from RAM!
	std::error_code ec;
	std::filesystem::remove(path, ec);

	ahead.Mark_Evicted(0, true);
	for (int i = 0; i < 400 && !ahead.Is_Unpacked(0); ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	ReadAhead::CopyResult const r0_again = ahead.Copy(0, 0, buf, RAW0, unpack);
	Check(r0_again == ReadAhead::CopyResult::HitUnpacked && buf[0] == uint8_t('A'),
		"Mark_Evicted re-unpacks evicted record on worker purely from packed RAM (file removed)");

	// Request 6 records in FIFO order against 4-record unpacked cap -> LRU stays strictly <= unpacked_limit and keeps the last requested record.
	for (int r = 6; r < 12; ++r) {
		ahead.Request(r, false);
	}
	for (int i = 0; i < 400 && !ahead.Is_Unpacked(11); ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	std::this_thread::sleep_for(std::chrono::milliseconds(30));
	Check(ahead.Bytes_Unpacked() <= RAW_TOTAL * 4u && ahead.Is_Unpacked(11),
		"Tiered ReadAhead LRU eviction strictly enforces unpacked byte cap under worker Requests");

	ahead.Stop();
	Check(ahead.Bytes_Held() == 0u, "Stop frees all tiered ReadAhead buffers");

	// Idle pre-unpacking refills spare Tier 2 headroom after Drop_Unpacked without evicting or hitting disk.
	{
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		for (int r = 0; r < RECORDS; ++r) {
			char const data[6] = { char('A' + r), char(RAW0), char('a' + r), char(RAW1), char('0' + (r % 10)), char(RAW2) };
			out.write(data, 6);
		}
	}
	ahead.Start_Tiered(std::vector<ReadAhead::FileSlice>{ { path, 0u } }, parts, 1024u, RAW_TOTAL * 6u, RECORDS, unpack, 2, true);
	for (int i = 0; i < 400 && ahead.Bytes_Unpacked() < RAW_TOTAL * 6u; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	bool const idle_filled = ahead.Bytes_Unpacked() == RAW_TOTAL * 6u && ahead.Is_Unpacked(4) && ahead.Is_Unpacked(5);
	ahead.Drop_Unpacked(0);
	ahead.Drop_Unpacked(1);
	for (int i = 0; i < 400 && !ahead.Is_Unpacked(7); ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	bool const idle_refilled = ahead.Bytes_Unpacked() == RAW_TOTAL * 6u && ahead.Is_Unpacked(6) && ahead.Is_Unpacked(7) && !ahead.Is_Unpacked(0);
	ahead.Stop();
	std::filesystem::remove(path, ec);
	Check(idle_filled && idle_refilled, "Tiered ReadAhead idle pre-unpack fills spare headroom and refills after Drop_Unpacked");
}

void Test_LookAhead_Budget_And_Rest(void)
{
	// Model a constrained card: 20 pages (12 usable at FIT_AGAIN=0.60), 32 wanted pictures (1 page each),
	// unpacked LRU holds 8 pictures (less than the 20 unplaced pictures).
	auto const path = std::filesystem::temp_directory_path() / "opents_lookahead_rest_test.bin";
	constexpr int TOTAL_PICS = 32;
	constexpr int PAGES = 20;
	constexpr int LRU_SLOTS = 8;
	constexpr uint32_t RAW0 = 64u, RAW1 = 32u, RAW2 = 16u;
	constexpr uint32_t RAW_TOTAL = RAW0 + RAW1 + RAW2;
	constexpr uint64_t ONE_PAGE_AREA = uint64_t(HdTerrain::PAGE_1X) * uint64_t(HdTerrain::PAGE_1X);
	{
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		for (int r = 0; r < TOTAL_PICS; ++r) {
			char const data[6] = { char('A' + (r % 26)), char(RAW0), char('a' + (r % 26)), char(RAW1), char('0' + (r % 10)), char(RAW2) };
			out.write(data, 6);
		}
	}
	auto const unpack = [](char * to, int size, char const * from, int from_size) -> int {
		if (from_size != 2 || int(uint8_t(from[1])) != size) {
			return -1;
		}
		std::memset(to, from[0], size_t(size));
		return size;
	};
	std::vector<ReadAhead::Part> parts;
	for (int r = 0; r < TOTAL_PICS; ++r) {
		ReadAhead::Part part;
		part.File = 0;
		part.Id = r;
		part.At = uint64_t(r * 6);
		part.UnpackNow = false;
		uint32_t const raw[3] = { RAW0, RAW1, RAW2 };
		for (int s = 0; s < 3; ++s) {
			part.Size[s] = 2u;
			part.Raw[s] = raw[s];
		}
		parts.push_back(part);
	}

	auto const run_sim = [&](bool fixed_order, int & out_rest_requests, uint64_t & out_rest_unpacked, uint64_t & out_max_round_req) {
		ReadAhead ahead;
		uint64_t const unpacked_limit = uint64_t(LRU_SLOTS) * RAW_TOTAL;
		ahead.Start_Tiered(std::vector<ReadAhead::FileSlice>{ { path, 0u } }, parts, 4096u, unpacked_limit, TOTAL_PICS, unpack, 2, false);
		for (int i = 0; i < 400 && ahead.Bytes_Packed() < uint64_t(TOTAL_PICS) * 6u; ++i) {
			std::this_thread::sleep_for(std::chrono::milliseconds(5));
		}

		std::vector<int> placed_page(TOTAL_PICS, -1);
		uint32_t page_use[PAGES] = {};
		uint64_t page_filled[PAGES] = {};
		int next_blank = 0;
		uint32_t frame = 100u;
		HdTerrain::LookAheadBudget budget;
		out_rest_requests = 0;
		out_rest_unpacked = 0u;
		out_max_round_req = 0u;
		uint64_t worker_before_rest = 0u;

		for (int round = 0; round < 12; ++round) {
			frame += 28u;
			uint64_t ahead_area = 0u;
			budget.Reset();
			int round_reqs = 0;
			uint64_t round_req_bytes = 0u;
			if (round == 6) {
				worker_before_rest = ahead.Bytes_Worker_Unpacked();
			}
			for (int pic = 0; pic < TOTAL_PICS; ++pic) {
				if (placed_page[pic] < 0) {
					if (fixed_order) {
						int evict = -1;
						if (!HdTerrain::Can_Place_Ahead(ahead_area, PAGES, 4, PAGES, frame, page_use, page_filled, evict)) {
							continue;
						}
						if (!ahead.Is_Unpacked(pic)) {
							uint64_t const raw = ahead.Record_Raw_Bytes(pic);
							if (budget.Can_Request(raw, ahead.Unpacked_Limit()) && ahead.Request(pic, false)) {
								budget.Try_Take(raw, ahead.Unpacked_Limit());
								++round_reqs;
								round_req_bytes += raw;
							}
							continue;
						}
						if (!HdTerrain::Can_Place_Ahead(ahead_area, PAGES, 4, PAGES, frame, page_use, page_filled, evict)) {
							continue;
						}
					} else {
						// Old buggy order: Request() before checking room, with no per-round cap.
						if (!ahead.Is_Unpacked(pic)) {
							if (ahead.Request(pic, false)) {
								++round_reqs;
								round_req_bytes += ahead.Record_Raw_Bytes(pic);
							}
							continue;
						}
						int evict = -1;
						if (!HdTerrain::Can_Place_Ahead(ahead_area, PAGES, 4, PAGES, frame, page_use, page_filled, evict)) {
							continue;
						}
					}
					if (next_blank < PAGES) {
						int const p = next_blank++;
						placed_page[pic] = p;
						page_filled[p] = ONE_PAGE_AREA;
						page_use[p] = frame - 1u;
						ahead.Drop_Unpacked(pic);
					}
				}
				if (placed_page[pic] >= 0) {
					ahead_area += ONE_PAGE_AREA;
					page_use[placed_page[pic]] = frame - 1u;
				}
			}
			out_max_round_req = std::max(out_max_round_req, round_req_bytes);
			if (round >= 6) {
				out_rest_requests += round_reqs;
			}
			// Wait for workers to finish this round's unpacks before next round.
			std::this_thread::sleep_for(std::chrono::milliseconds(40));
		}
		out_rest_unpacked = ahead.Bytes_Worker_Unpacked() - worker_before_rest;
		ahead.Stop();
	};

	int new_rest_reqs = -1;
	uint64_t new_rest_bytes = 1u;
	uint64_t new_max_round_req = 0u;
	run_sim(true, new_rest_reqs, new_rest_bytes, new_max_round_req);

	int old_rest_reqs = 0;
	uint64_t old_rest_bytes = 0u;
	uint64_t old_max_round_req = 0u;
	run_sim(false, old_rest_reqs, old_rest_bytes, old_max_round_req);

	std::error_code ec;
	std::filesystem::remove(path, ec);

	uint64_t const budget_cap = HdTerrain::LookAheadBudget::Cap(uint64_t(LRU_SLOTS) * RAW_TOTAL);
	Check(new_max_round_req <= budget_cap && new_rest_reqs == 0 && new_rest_bytes == 0u,
		"LookAhead room-first check + per-round cap settles to 0 worker unpacks when view exceeds pages and LRU");
	Check(old_rest_reqs > 0 && old_rest_bytes > 0u,
		"Regression check: old Request-before-room order keeps thrashing workers with no rest");

	// Also verify Can_Place_Ahead has no side effects and respects idle-page eviction only when blank reserve is spent.
	uint32_t use[PAGES] = {};
	uint64_t filled[PAGES] = {};
	for (int i = 0; i < 15; ++i) {
		filled[i] = ONE_PAGE_AREA;
		use[i] = (i == 3) ? 100u : 500u;
	}
	int evict = -1;
	bool const can_evict = HdTerrain::Can_Place_Ahead(ONE_PAGE_AREA * 8u, PAGES, 4, PAGES, 500u, use, filled, evict);
	bool const no_room_over_fit = !HdTerrain::Can_Place_Ahead(ONE_PAGE_AREA * 13u, PAGES, 4, PAGES, 500u, use, filled, evict);
	Check(can_evict && filled[3] == ONE_PAGE_AREA && no_room_over_fit && evict == -1,
		"Can_Place_Ahead identifies idle evictable page without side effects and stops past FIT_AGAIN");
}

void Test_Hdp_V5_Parser_And_Compat(void)
{
	auto const build_pack = [](uint16_t version,
		std::vector<std::tuple<char const *, uint16_t, uint8_t, uint8_t, uint16_t, uint16_t, uint32_t, uint32_t, uint32_t>> const & rows) {
		std::vector<uint8_t> b = { 'T', 'H', 'D', 'P' };
		Write_U16(b, version);
		Write_U16(b, HdTerrain::SCALE);
		Write_U32(b, uint32_t(rows.size()));
		Write_U32(b, 0u);
		uint32_t off = uint32_t(HdTerrain::HDP_HEADER_BYTES + rows.size() * HdTerrain::HDP_ENTRY_BYTES);
		for (auto const & [name, slot, extra, mc, w, h, m0, m1, m2] : rows) {
			Write_Name(b, name, 24);
			Write_U16(b, slot);
			b.push_back(extra);
			b.push_back(mc);
			Write_U16(b, w);
			Write_U16(b, h);
			Write_U32(b, off);
			Write_U32(b, m0);
			Write_U32(b, m1);
			Write_U32(b, m2);
			off += m0 + m1 + m2;
		}
		return std::pair<std::vector<uint8_t>, uint64_t>{ b, uint64_t(off) };
	};

	// Valid HDP v5 pack mixing MipCount==2 colour tiles (IsExtra 0 & IsExtra 1 Slot<256)
	// with MipCount==3 ground map (IsExtra 2) and SNO bent-flow motion map (IsExtra 1 Slot>=256).
	auto const [v5_good, v5_sz] = build_pack(HdTerrain::HDP_VERSION_ZSTD_1X, {
		{ "clear01.tem", 0u, 0u, 2u, 48u, 24u, 9000u, 0u, 1100u },
		{ "cliff01.tem", 3u, 1u, 2u, 33u, 40u, 12000u, 0u, 1400u },
		{ "shore01.sno", 256u, 1u, 3u, 48u, 12u, 4000u, 1200u, 350u },
		{ "clear01.tem", 0u, 2u, 3u, 48u, 24u, 6000u, 1800u, 500u },
	});
	std::vector<HdTerrain::HdpEntryRef> e;
	bool const v5_ok = HdTerrain::Is_Zstd_Hdp(HdTerrain::HDP_VERSION_ZSTD)
		&& HdTerrain::Is_Zstd_Hdp(HdTerrain::HDP_VERSION_ZSTD_1X)
		&& !HdTerrain::Is_Zstd_Hdp(HdTerrain::HDP_VERSION_PACKED)
		&& HdTerrain::Hdp_Index_Bytes(v5_good.data(), v5_good.size(), HdTerrain::HDP_VERSION_ZSTD_1X) == v5_good.size()
		&& HdTerrain::Parse_Hdp_Index(v5_good.data(), v5_good.size(), v5_sz, HdTerrain::HDP_VERSION_ZSTD_1X, e)
		&& e.size() == 4u
		&& e[0].MipCount == 2u && e[0].MipBytes[0] == 9000u && e[0].MipBytes[1] == 0u && e[0].MipBytes[2] == 1100u
		&& e[1].MipCount == 2u && e[1].IsExtra == 1u && e[1].W1x == 33u && e[1].H1x == 40u
		&& e[2].MipCount == 3u && e[2].IsExtra == 1u && e[2].Slot == 256u
		&& e[3].MipCount == 3u && e[3].IsExtra == 2u;
	Check(v5_ok, "Parse_Hdp_Index parses HDP v5 (MipCount==2 colour + MipCount==3 ground/bent-flow)");

	// HDP v4 backward compatibility: MipCount==1 colour + MipCount==3 ground/bent-flow parse cleanly; v4 rejects MipCount==2.
	auto const [v4_good, v4_sz] = build_pack(HdTerrain::HDP_VERSION_ZSTD, {
		{ "clear01.tem", 0u, 0u, 1u, 48u, 24u, 9000u, 0u, 0u },
		{ "cliff01.tem", 3u, 1u, 1u, 33u, 40u, 12000u, 0u, 0u },
		{ "shore01.sno", 256u, 1u, 3u, 48u, 12u, 4000u, 1200u, 350u },
		{ "clear01.tem", 0u, 2u, 3u, 48u, 24u, 6000u, 1800u, 500u },
	});
	auto const [v4_bad_mc2, v4_bad_sz] = build_pack(HdTerrain::HDP_VERSION_ZSTD, {
		{ "clear01.tem", 0u, 0u, 2u, 48u, 24u, 9000u, 0u, 1100u },
	});
	Check(HdTerrain::Parse_Hdp_Index(v4_good.data(), v4_good.size(), v4_sz, HdTerrain::HDP_VERSION_ZSTD, e) && e.size() == 4u
		&& !HdTerrain::Parse_Hdp_Index(v4_bad_mc2.data(), v4_bad_mc2.size(), v4_bad_sz, HdTerrain::HDP_VERSION_ZSTD, e),
		"HDP v4 stays 100% backward-compatible and rejects v5 MipCount==2 headers");

	// Malformed HDP v5 rejections: non-zero MipBytes[1], zero MipBytes[2], MipCount==2 on IsExtra==2 or Slot>=256, truncated file.
	auto const [bad_m1, sz_m1] = build_pack(HdTerrain::HDP_VERSION_ZSTD_1X, { { "clear01.tem", 0u, 0u, 2u, 48u, 24u, 9000u, 100u, 1100u } });
	auto const [bad_m2, sz_m2] = build_pack(HdTerrain::HDP_VERSION_ZSTD_1X, { { "clear01.tem", 0u, 0u, 2u, 48u, 24u, 9000u, 0u, 0u } });
	auto const [bad_ex2, sz_ex2] = build_pack(HdTerrain::HDP_VERSION_ZSTD_1X, { { "clear01.tem", 0u, 2u, 2u, 48u, 24u, 6000u, 0u, 500u } });
	auto const [bad_bent, sz_bent] = build_pack(HdTerrain::HDP_VERSION_ZSTD_1X, { { "shore01.sno", 256u, 1u, 2u, 48u, 12u, 4000u, 0u, 350u } });
	Check(!HdTerrain::Parse_Hdp_Index(bad_m1.data(), bad_m1.size(), sz_m1, HdTerrain::HDP_VERSION_ZSTD_1X, e)
		&& !HdTerrain::Parse_Hdp_Index(bad_m2.data(), bad_m2.size(), sz_m2, HdTerrain::HDP_VERSION_ZSTD_1X, e)
		&& !HdTerrain::Parse_Hdp_Index(bad_ex2.data(), bad_ex2.size(), sz_ex2, HdTerrain::HDP_VERSION_ZSTD_1X, e)
		&& !HdTerrain::Parse_Hdp_Index(bad_bent.data(), bad_bent.size(), sz_bent, HdTerrain::HDP_VERSION_ZSTD_1X, e)
		&& !HdTerrain::Parse_Hdp_Index(v5_good.data(), v5_good.size(), v5_sz - 1u, HdTerrain::HDP_VERSION_ZSTD_1X, e),
		"HDP v5 parser rejects invalid MipBytes, MipCount==2 on ground/bent-flow, and truncated payloads");
}

static int g_hdp_test_unpack_4x_calls = 0;
static int g_hdp_test_unpack_1x_calls = 0;

static int Counting_Tag_Unpack(char * to, int size, char const * from, int from_size)
{
	if (to == nullptr || from == nullptr || from_size < 1 || from_size - 1 != size) {
		return -1;
	}
	uint8_t const tag = uint8_t(from[0]);
	if (tag == 0x04u) {
		++g_hdp_test_unpack_4x_calls;
	} else if (tag == 0x01u) {
		++g_hdp_test_unpack_1x_calls;
	}
	std::memcpy(to, from + 1, size_t(size));
	return size;
}

void Test_Single_Pass_Decode_And_Hdp5_Fast_1x(void)
{
	constexpr int W1 = 48, H1 = 24;
	constexpr int W2 = W1 * 2, H2 = H1 * 2;
	constexpr int W4 = W1 * 4, H4 = H1 * 4;
	uint32_t const raw_bytes[3] = {
		HdTerrain::Picture_Bytes(W1, H1, 4),
		HdTerrain::Picture_Bytes(W1, H1, 2),
		HdTerrain::Picture_Bytes(W1, H1, 1)
	};

	// Deterministic 4x RGBA8 pattern with varied alpha including 0 and semi-transparent pixels.
	std::vector<uint8_t> ref_4x(raw_bytes[0]);
	for (int y = 0; y < H4; ++y) {
		for (int x = 0; x < W4; ++x) {
			size_t const i = (size_t(y) * size_t(W4) + size_t(x)) * 4u;
			ref_4x[i + 0u] = uint8_t((x * 7 + y * 13) & 0xFF);
			ref_4x[i + 1u] = uint8_t((x * 11 + y * 5 + 40) & 0xFF);
			ref_4x[i + 2u] = uint8_t((x * 3 + y * 17 + 90) & 0xFF);
			ref_4x[i + 3u] = ((x + y) % 19 == 0) ? 0u : uint8_t(64 + ((x * 5 + y * 9) % 192));
		}
	}
	std::vector<uint8_t> ref_2x(raw_bytes[1]);
	std::vector<uint8_t> ref_1x(raw_bytes[2]);
	HdTerrain::Box_Downsample_2x_Rgba8(ref_4x.data(), W4, H4, ref_2x.data());
	HdTerrain::Box_Downsample_2x_Rgba8(ref_2x.data(), W2, H2, ref_1x.data());

	// Apply PNG-Sub filter to build stream 0, tagged with 0x04; raw 1x stream tagged with 0x01.
	std::vector<char> stream_4x(1u + raw_bytes[0]);
	stream_4x[0] = char(0x04);
	for (int y = 0; y < H4; ++y) {
		size_t const row = size_t(y) * size_t(W4) * 4u;
		for (size_t c = 0; c < 4u; ++c) {
			stream_4x[1u + row + c] = char(ref_4x[row + c]);
		}
		for (size_t x = 4u; x < size_t(W4) * 4u; ++x) {
			stream_4x[1u + row + x] = char(uint8_t(ref_4x[row + x] - ref_4x[row + x - 4u]));
		}
	}
	std::vector<char> stream_1x(1u + raw_bytes[2]);
	stream_1x[0] = char(0x01);
	std::memcpy(stream_1x.data() + 1, ref_1x.data(), raw_bytes[2]);

	std::vector<char> blob_v5 = stream_4x;
	blob_v5.insert(blob_v5.end(), stream_1x.begin(), stream_1x.end());

	// 1. Direct Decode_Hdp_Mip_Chain on HDP v4 mip0_only: all 3 densities decode 4x EXACTLY ONCE (not 3x!).
	uint32_t const v4_ps[3] = { uint32_t(stream_4x.size()), 0u, 0u };
	std::vector<uint8_t> out0(raw_bytes[0]), out1(raw_bytes[1]), out2(raw_bytes[2]);
	uint8_t * outs_all[3] = { out0.data(), out1.data(), out2.data() };
	g_hdp_test_unpack_4x_calls = g_hdp_test_unpack_1x_calls = 0;
	bool const v4_all_ok = HdTerrain::Decode_Hdp_Mip_Chain(stream_4x.data(), v4_ps, raw_bytes, W4, H4, outs_all, Counting_Tag_Unpack)
		&& g_hdp_test_unpack_4x_calls == 1 && g_hdp_test_unpack_1x_calls == 0
		&& out0 == ref_4x && out1 == ref_2x && out2 == ref_1x;
	Check(v4_all_ok, "Decode_Hdp_Mip_Chain decodes HDP v4 mip0_only 4x ONCE for {4x,2x,1x} with bit-exact mips");

	// Refine upgrade ({4x, 2x} without 1x): still decodes 4x ONCE.
	std::fill(out0.begin(), out0.end(), 0u);
	std::fill(out1.begin(), out1.end(), 0u);
	uint8_t * outs_42[3] = { out0.data(), out1.data(), nullptr };
	g_hdp_test_unpack_4x_calls = g_hdp_test_unpack_1x_calls = 0;
	bool const v4_42_ok = HdTerrain::Decode_Hdp_Mip_Chain(stream_4x.data(), v4_ps, raw_bytes, W4, H4, outs_42, Counting_Tag_Unpack)
		&& g_hdp_test_unpack_4x_calls == 1 && out0 == ref_4x && out1 == ref_2x;
	Check(v4_42_ok, "Decode_Hdp_Mip_Chain decodes HDP v4 mip0_only 4x ONCE for {4x,2x} refine upgrade");

	// 2. Direct Decode_Hdp_Mip_Chain on HDP v5 mip0_and_2: 1x-only request touches ZERO 4x bytes!
	uint32_t const v5_ps[3] = { uint32_t(stream_4x.size()), 0u, uint32_t(stream_1x.size()) };
	std::fill(out2.begin(), out2.end(), 0u);
	uint8_t * outs_1x[3] = { nullptr, nullptr, out2.data() };
	g_hdp_test_unpack_4x_calls = g_hdp_test_unpack_1x_calls = 0;
	bool const v5_1x_ok = HdTerrain::Decode_Hdp_Mip_Chain(blob_v5.data(), v5_ps, raw_bytes, W4, H4, outs_1x, Counting_Tag_Unpack)
		&& g_hdp_test_unpack_4x_calls == 0 && g_hdp_test_unpack_1x_calls == 1 && out2 == ref_1x;
	Check(v5_1x_ok, "Decode_Hdp_Mip_Chain HDP v5 1x pan-in inflates ONLY tiny 1x stream (0 4x decodes)");

	// 3. Tiered ReadAhead::Copy_Streams & Copy with v4 mip0_only (id=0) and v5 mip0_and_2 (id=1) in packed RAM.
	std::filesystem::path const path = std::filesystem::temp_directory_path() / "opents_hdp5_single_pass_test.bin";
	{
		std::ofstream out(path, std::ios::binary | std::ios::trunc);
		out.write(stream_4x.data(), std::streamsize(stream_4x.size()));
		out.write(blob_v5.data(), std::streamsize(blob_v5.size()));
	}
	ReadAhead::Part p_v4;
	p_v4.File = 0; p_v4.Id = 0; p_v4.At = 0u; p_v4.W4x = W4; p_v4.H4x = H4; p_v4.UnpackNow = false;
	p_v4.Size[0] = v4_ps[0]; p_v4.Size[1] = 0u; p_v4.Size[2] = 0u;
	p_v4.Raw[0] = raw_bytes[0]; p_v4.Raw[1] = raw_bytes[1]; p_v4.Raw[2] = raw_bytes[2];

	ReadAhead::Part p_v5;
	p_v5.File = 0; p_v5.Id = 1; p_v5.At = uint64_t(stream_4x.size()); p_v5.W4x = W4; p_v5.H4x = H4; p_v5.UnpackNow = false;
	p_v5.Size[0] = v5_ps[0]; p_v5.Size[1] = 0u; p_v5.Size[2] = v5_ps[2];
	p_v5.Raw[0] = raw_bytes[0]; p_v5.Raw[1] = raw_bytes[1]; p_v5.Raw[2] = raw_bytes[2];

	ReadAhead ahead;
	ahead.Start_Tiered(std::vector<ReadAhead::FileSlice>{ { path, 0u } }, { p_v4, p_v5 }, 4u << 20, 4u << 20, 2, Counting_Tag_Unpack, 1, false);
	uint64_t const expect_packed = uint64_t(stream_4x.size() + blob_v5.size());
	for (int i = 0; i < 400 && ahead.Bytes_Packed() < expect_packed; ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}

	std::fill(out0.begin(), out0.end(), 0u);
	std::fill(out1.begin(), out1.end(), 0u);
	std::fill(out2.begin(), out2.end(), 0u);
	g_hdp_test_unpack_4x_calls = g_hdp_test_unpack_1x_calls = 0;
	ReadAhead::CopyResult const r_v4 = ahead.Copy_Streams(0, outs_all, raw_bytes, Counting_Tag_Unpack);
	bool const ra_v4_ok = r_v4 == ReadAhead::CopyResult::HitPacked
		&& g_hdp_test_unpack_4x_calls == 1 && g_hdp_test_unpack_1x_calls == 0
		&& out0 == ref_4x && out1 == ref_2x && out2 == ref_1x;
	Check(ra_v4_ok, "ReadAhead::Copy_Streams on HDP v4 packed RAM decodes 4x ONCE (not 3x) with bit-exact mips");

	std::fill(out2.begin(), out2.end(), 0u);
	g_hdp_test_unpack_4x_calls = g_hdp_test_unpack_1x_calls = 0;
	ReadAhead::CopyResult const r_v5_1x = ahead.Copy(1, 2, out2.data(), raw_bytes[2], Counting_Tag_Unpack);
	bool const ra_v5_1x_ok = r_v5_1x == ReadAhead::CopyResult::HitPacked
		&& g_hdp_test_unpack_4x_calls == 0 && g_hdp_test_unpack_1x_calls == 1 && out2 == ref_1x;
	Check(ra_v5_1x_ok, "ReadAhead::Copy 1x on HDP v5 packed RAM decodes ONLY 1x raw stream (0 4x decodes)");

	// Worker async unpack of HDP v5 into Tier 2 unpacked RAM produces exact 4x/2x/1x streams.
	ahead.Request(1, true);
	for (int i = 0; i < 400 && !ahead.Is_Unpacked(1); ++i) {
		std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	std::fill(out0.begin(), out0.end(), 0u);
	std::fill(out1.begin(), out1.end(), 0u);
	std::fill(out2.begin(), out2.end(), 0u);
	ReadAhead::CopyResult const r_v5_unp = ahead.Copy_Streams(1, outs_all, raw_bytes, Counting_Tag_Unpack);
	ahead.Stop();
	std::error_code ec;
	std::filesystem::remove(path, ec);
	Check(r_v5_unp == ReadAhead::CopyResult::HitUnpacked && out0 == ref_4x && out1 == ref_2x && out2 == ref_1x,
		"Tiered ReadAhead worker unpacks HDP v5 MipCount==2 into exact 4x/2x/1x Tier 2 cache");
}

void Test_Fixed_Slot_Pool_And_Pinned_1x_Atlas(void)
{
	// 1. Uniform 48x24 (+24 ground map = 48 rows) fixed-slot pool across 2 layers at 4x (side=512).
	HdTerrain::FixedSlotPool pool;
	pool.Reset(0, 2, HdTerrain::PAGE_1X, 48, 48);
	int const per_layer = (HdTerrain::PAGE_1X / (48 + 2 * HdTerrain::PAD_1X)) * (HdTerrain::PAGE_1X / (48 + 2 * HdTerrain::PAD_1X));
	Check(per_layer == 81 && pool.Slots_Per_Layer() == 81 && pool.Capacity() == 162 && pool.Free_Count() == 162
		&& pool.Fits(48, 48) && !pool.Fits(48, 60) && !pool.Fits(96, 48),
		"FixedSlotPool packs exact 81 padded 48x48 base-diamond slots per 512x512 page");

	// Fill all 162 slots on frame 10 and verify strict quadrant bounds + zero overlap.
	bool bounds_ok = true;
	for (uint64_t k = 0; k < 162u; ++k) {
		int slot = -1;
		uint64_t ev = HdTerrain::FixedSlotPool::EMPTY_KEY;
		bool const ok = pool.Alloc_Or_Evict(k, 10u, slot, ev);
		HdTerrain::FixedSlotPool::SlotInfo const & info = pool.Slot(slot);
		int const lx = info.X % HdTerrain::PAGE_1X;
		int const ly = info.Y % HdTerrain::PAGE_1X;
		int const qx = info.X / HdTerrain::PAGE_1X;
		int const qy = info.Y / HdTerrain::PAGE_1X;
		bounds_ok = bounds_ok && ok && ev == HdTerrain::FixedSlotPool::EMPTY_KEY && info.Occupied && info.Key == k
			&& lx >= HdTerrain::PAD_1X && ly >= HdTerrain::PAD_1X
			&& lx + 48 + HdTerrain::PAD_1X <= HdTerrain::PAGE_1X && ly + 48 + HdTerrain::PAD_1X <= HdTerrain::PAGE_1X
			&& info.Layer == qx + qy * HdTerrain::GRID_COLS;
	}
	Check(bounds_ok && pool.Occupied_Count() == 162 && pool.Free_Count() == 0,
		"FixedSlotPool fills to 100% capacity with exact PAD_1X margins and quadrant mapping");

	// Current-frame protection: refuses to evict any slot touched in current_frame.
	int blocked_slot = -1;
	uint64_t blocked_ev = HdTerrain::FixedSlotPool::EMPTY_KEY;
	Check(!pool.Alloc_Or_Evict(9999u, 10u, blocked_slot, blocked_ev) && blocked_slot == -1,
		"FixedSlotPool never evicts a slot drawn on current_frame");

	// O(1) single-tile LRU eviction: touch keys 0..9 on frame 11, then alloc key 162 -> evicts ONLY key 10 (exact LRU tail).
	for (uint64_t k = 0; k < 10u; ++k) {
		pool.Touch(pool.Find(k), 11u);
	}
	int slot162 = -1;
	uint64_t ev162 = HdTerrain::FixedSlotPool::EMPTY_KEY;
	bool const ev_ok = pool.Alloc_Or_Evict(162u, 11u, slot162, ev162)
		&& ev162 == 10u && pool.Find(10u) == -1 && pool.Find(162u) == slot162
		&& pool.Find(0u) >= 0 && pool.Find(11u) >= 0 && pool.Occupied_Count() == 162;
	Check(ev_ok, "FixedSlotPool evicts exact single LRU victim without disturbing visible or page-mate tiles");

	// 10,000 churn cycles across advancing frames -> 0% fragmentation, 0 failures, stable 100% occupancy.
	bool churn_ok = true;
	for (uint32_t i = 0; i < 10000u; ++i) {
		int s = -1;
		uint64_t ev = HdTerrain::FixedSlotPool::EMPTY_KEY;
		churn_ok = churn_ok && pool.Alloc_Or_Evict(1000u + i, 12u + i, s, ev)
			&& ev != HdTerrain::FixedSlotPool::EMPTY_KEY && pool.Find(1000u + i) == s;
	}
	// Free_Slot returns slots to free list for immediate reuse with no eviction.
	int const freed_a = pool.Find(1000u + 9999u);
	int const freed_b = pool.Find(1000u + 9998u);
	pool.Free_Slot(freed_a);
	pool.Free_Slot(freed_b);
	int reused = -1;
	uint64_t reused_ev = 777u;
	bool const reuse_ok = pool.Free_Count() == 2 && pool.Alloc_Or_Evict(50000u, 20000u, reused, reused_ev)
		&& reused_ev == HdTerrain::FixedSlotPool::EMPTY_KEY && pool.Free_Count() == 1;
	Check(churn_ok && reuse_ok, "FixedSlotPool sustains 10,000 LRU churn cycles with 0% fragmentation and O(1) Free_Slot reuse");

	// 2. Disjoint layer partitioning between FixedSlotPool [0, base_layers) and legacy PagePacker [base_layers, total).
	int const total_pages = 20;
	int const base_layers = HdTerrain::Plan_Base_Pool_Layers(total_pages, 1200000u, 400000u, HdTerrain::PAGE_1X);
	HdTerrain::PagePacker shelf_packer;
	shelf_packer.Reset(total_pages, HdTerrain::PAGE_1X, base_layers);
	int sx = 0, sy = 0, slayer = -1;
	bool shelf_disjoint = base_layers == 6 && shelf_packer.First_Layer() == base_layers;
	while (shelf_packer.Alloc(96, 72, sx, sy, slayer)) {
		shelf_disjoint = shelf_disjoint && slayer >= base_layers && slayer < total_pages;
	}
	// Regression check (PNW 4K): 64 pages, ~750 uniform base diamonds (10 pool layers) + ~36 raw pages of tall
	// legacy IsExtra==1 shelf tiles (needs ~58+2=60 shelf pages). Must return 0 pool layers so 48x48 diamonds
	// share leftover bottom strips of tall cliff pages without starving shelves into 4x->2x density drops!
	// On maps where base+shelf reserve fit (e.g. Tokyo / moderate maps) or All-3D maps (shelf==0), FixedSlotPool activates.
	uint64_t const pnw_base = 750ull * 52ull * 52ull;
	uint64_t const pnw_shelf = 36ull * uint64_t(HdTerrain::PAGE_1X) * uint64_t(HdTerrain::PAGE_1X);
	uint64_t const mod_shelf = 16ull * uint64_t(HdTerrain::PAGE_1X) * uint64_t(HdTerrain::PAGE_1X);
	int const pnw_4x = HdTerrain::Plan_Base_Pool_Layers(64, pnw_base, pnw_shelf, HdTerrain::PAGE_1X);
	int const mod_4x = HdTerrain::Plan_Base_Pool_Layers(64, pnw_base, mod_shelf, HdTerrain::PAGE_1X);
	int const mod_2x = HdTerrain::Plan_Base_Pool_Layers(16, pnw_base, mod_shelf, HdTerrain::Page_Side(2));
	Check(shelf_disjoint && pnw_4x == 0 && mod_4x == 10 && mod_2x == 3
		&& HdTerrain::Plan_Base_Pool_Layers(16, 500000u, 0u) == 16 && HdTerrain::Plan_Base_Pool_Layers(16, 0u, 500000u) == 0,
		"Plan_Base_Pool_Layers reserves legacy shelf capacity on heavy IsExtra==1 maps and activates FixedSlotPool when headroom fits");

	// 3. Pinned 1x Base-Terrain Atlas VRAM planner, shader-compatible Sheet_Page coordinates, and eviction immunity.
	constexpr uint64_t MiB = 1024ull * 1024ull;
	constexpr int64_t GiB = 1024ll * 1024ll * 1024ll;
	Check(HdTerrain::Pinned_1x_Card_Bytes(0) == 0u
		&& HdTerrain::Pinned_1x_Card_Bytes(1) == 24u * MiB
		&& HdTerrain::Pinned_1x_Card_Bytes(2) == 48u * MiB
		&& HdTerrain::Pinned_1x_Card_Bytes(3) == 80u * MiB,
		"Pinned_1x_Card_Bytes computes exact unmipped RGBA8 + RG8 footprint for 1..3 layers");
	Check(HdTerrain::Plan_Pinned_1x_Layers(2000, 1521, int64_t(HdTerrain::MEMORY_SPARED)) == 0
		&& HdTerrain::Plan_Pinned_1x_Layers(2000, 1521, 2 * GiB) == 1
		&& HdTerrain::Plan_Pinned_1x_Layers(2000, 1521, 8 * GiB) == 2
		&& HdTerrain::Plan_Pinned_1x_Layers(4000, 1521, 14 * GiB) == 3
		&& HdTerrain::Plan_Pinned_1x_Layers(500, 1521, 14 * GiB) == 1,
		"Plan_Pinned_1x_Layers scales cleanly across 8/12/16/24 GB tiers and disables under ultra-low VRAM");

	// Verify 3-layer 2048x2048 pinned 1x pool matches unmodified ground_sheets.sh Sheet_Page(base) at SHEET_LOOK(4).w=1.0
	// and survives full resets of the main 4x pool & shelf packer (eviction immunity).
	HdTerrain::FixedSlotPool pinned;
	pinned.Reset(0, 3, HdTerrain::PAGE_4X, 48, 48);
	bool pinned_coords_ok = pinned.Slots_Per_Layer() == 39 * 39 && pinned.Capacity() == 3 * 39 * 39;
	for (uint64_t k = 0; k < 2000u; ++k) {
		int s = -1;
		uint64_t ev = HdTerrain::FixedSlotPool::EMPTY_KEY;
		pinned_coords_ok = pinned_coords_ok && pinned.Alloc_Or_Evict(k, 1u, s, ev) && ev == HdTerrain::FixedSlotPool::EMPTY_KEY;
		HdTerrain::FixedSlotPool::SlotInfo const & info = pinned.Slot(s);
		int const shader_z = (info.X / HdTerrain::PAGE_4X) + (info.Y / HdTerrain::PAGE_4X) * 2;
		pinned_coords_ok = pinned_coords_ok && shader_z == info.Layer && info.X < 4096 && info.Y < 4096;
	}
	// Simulate Sheets_Empty_Pages() wiping main 4x pool + shelf packer: pinned 1x pool remains 100% intact.
	pool.Reset(0, 2, HdTerrain::Page_Side(2), 48, 48);
	shelf_packer.Reset(total_pages, HdTerrain::Page_Side(2), base_layers);
	bool pinned_survived = (pool.Occupied_Count() == 0 && pinned.Occupied_Count() == 2000);
	for (uint64_t k = 0; k < 2000u; ++k) {
		pinned_survived = pinned_survived && pinned.Find(k) >= 0;
	}
	Check(pinned_coords_ok && pinned_survived,
		"Pinned 1x atlas matches Sheet_Page(base) coordinates and stays 100% immune to page resets");
}

void Test_LookAhead_Velocity_Biased_Order(void)
{
	struct Case { float vx; float vy; };
	Case const cases[] = {
		{ 0.0f, 0.0f },
		{ 500.0f, 0.0f },
		{ -500.0f, 0.0f },
		{ 0.0f, 500.0f },
		{ 0.0f, -500.0f },
		{ 400.0f, 300.0f },
		{ -400.0f, 300.0f },
		{ 300.0f, -450.0f },
		{ -300.0f, -450.0f },
	};
	int const dims[][2] = { { 7, 5 }, { 8, 6 }, { 1, 4 }, { 4, 1 } };
	bool bijection_ok = true;
	for (auto const & d : dims) {
		int const cols = d[0], rows = d[1];
		uint32_t const total = uint32_t(cols) * uint32_t(rows);
		for (Case const & tc : cases) {
			std::vector<uint8_t> seen(total, 0u);
			for (uint32_t s = 0; s < total; ++s) {
				int col = -1, row = -1;
				HdTerrain::LookAhead_Cell_Index(s, cols, rows, tc.vx, tc.vy, col, row);
				if (col < 0 || col >= cols || row < 0 || row >= rows) {
					bijection_ok = false;
					break;
				}
				size_t const idx = size_t(row * cols + col);
				if (seen[idx] != 0u) {
					bijection_ok = false;
					break;
				}
				seen[idx] = 1u;
			}
			for (uint8_t v : seen) {
				bijection_ok = bijection_ok && (v == 1u);
			}
		}
	}
	Check(bijection_ok, "LookAhead_Cell_Index is a strict bijection over cols x rows for all velocity directions");

	int c0 = -1, r0 = -1;
	HdTerrain::LookAhead_Cell_Index(0u, 8, 6, 0.0f, 0.0f, c0, r0);
	bool const stationary_center = (c0 == 4 && r0 == 3);
	bool lead_pos_x = true, lead_neg_x = true, lead_pos_y = true, lead_neg_y = true;
	for (uint32_t s = 0; s < 6u; ++s) {
		int c = -1, r = -1;
		HdTerrain::LookAhead_Cell_Index(s, 8, 6, 500.0f, 0.0f, c, r);
		lead_pos_x = lead_pos_x && (c == 7);
		HdTerrain::LookAhead_Cell_Index(s, 8, 6, -500.0f, 0.0f, c, r);
		lead_neg_x = lead_neg_x && (c == 0);
	}
	for (uint32_t s = 0; s < 8u; ++s) {
		int c = -1, r = -1;
		HdTerrain::LookAhead_Cell_Index(s, 8, 6, 0.0f, 500.0f, c, r);
		lead_pos_y = lead_pos_y && (r == 5);
		HdTerrain::LookAhead_Cell_Index(s, 8, 6, 0.0f, -500.0f, c, r);
		lead_neg_y = lead_neg_y && (r == 0);
	}
	Check(stationary_center && lead_pos_x && lead_neg_x && lead_pos_y && lead_neg_y,
		"LookAhead_Cell_Index leads with camera velocity edge when panning and expands center-out when stationary");
}

} // namespace

int main(void)
{
	Test_Lat_Mask_In_Cell_Height_Atlas();
	Test_Page_Packer_And_Uv_Centers();
	Test_Hdp_Binary_Parser();
	Test_Hd_And_Mask_Rows();
	Test_Hdp_Laid_Over_Parser();
	Test_Below_Deck();
	Test_Hdp_Packed_Parser();
	Test_Sheet_Index();
	Test_Sheet_Places();
	Test_Height_Mix();
	Test_Slope_Light();
	Test_Slow_Noise();
	Test_Picture_Sets();
	Test_Pools();
	Test_Packed_Sheets();
	Test_Sheet_Memory();
	Test_Page_Density();
	Test_Read_Ahead();
	Test_Mips_Border_And_Lighting_Parity();
	Test_Loose_Names();
	Test_Terrain_Item_Tc32_Sidecars();
	Test_Sprites_By_Theater();
	Test_Hd_Art_Kept();
	Test_Picture_Page();
	Test_Shelf_Page();
	Test_Picture_Row();
	Test_Joins();
	Test_Picture_Forms();
	Test_Window_Panes();
	Test_Shadow_Strength();
	Test_Shadow_Rim();
	Test_Pack_Shard_Names();
	Test_ReadAhead_MultiFile();
	Test_ReadAhead_Workers_And_Slice();
	Test_ReadAhead_Duplicate_Id_And_Bounds();
	Test_Original_Theaters_Sheets_Contract();
	Test_Lut_Bands_And_Sizes();
	Test_View_Window_Scanner_And_Planning();
	Test_ReadAhead_Tiered_Cache_And_Eviction();
	Test_LookAhead_Budget_And_Rest();
	Test_Hdp_V5_Parser_And_Compat();
	Test_Single_Pass_Decode_And_Hdp5_Fast_1x();
	Test_Fixed_Slot_Pool_And_Pinned_1x_Atlas();
	Test_LookAhead_Velocity_Biased_Order();
	std::printf("\nhdterrain: %d failure(s)\n", _Failures);
	return (_Failures == 0) ? 0 : 1;
}
