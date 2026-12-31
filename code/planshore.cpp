// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landbrush.h"

#include "halfcliff.h"
#include "overlay.hh"
#include "ramp.hh"
#include "rmgclifftile.h"
#include "rmgcoast.h"
#include "rmgramps.h"
#include "rmgways.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace LandBrush {

namespace {

using LandPlan::SubShape;
using LandPlan::TileSet;
using LandPlan::TileShape;

enum ShoreChoiceId : int {
	CHOICE_SHORE = 0,
	CHOICE_DRY_BANK = 1,
	CHOICE_SEA_WALL = 2,
	CHOICE_SEA_PATH = 3,
	CHOICE_ICE_SHORE = 4,
};

constexpr int SIDE_DX[4] = {0, 1, 0, -1};		// NORTH, EAST, SOUTH, WEST
constexpr int SIDE_DY[4] = {-1, 0, 1, 0};

constexpr Side Opposite_Side(Side s) noexcept
{
	return static_cast<Side>((static_cast<int>(s) + 2) & 3);
}

// Exact IceSetLut from code/map.cpp:7536-7570 (index bits: N=128, NW=64, W=32, SW=16, S=8, SE=4, E=2, NE=1).
constexpr signed char ICE_SET_LUT[256] = {
	-1, 33, 2,  2,  34, 37, 2,  2,
	4,  26, 6,  6,  4,  26, 6,  6,
	35, 45, 17, 17, 38, 41, 17, 17,
	4,  26, 6,  6,  4,  26, 6,  6,
	8,  21, 10, 10, 27, 31, 10, 10,
	12, 23, 14, 14, 12, 23, 14, 14,
	8,  21, 10, 10, 27, 31, 10, 10,
	12, 23, 14, 14, 12, 23, 14, 14,
	32, 36, 25, 25, 44, 40, 25, 25,
	19, 30, 20, 20, 19, 30, 20, 20,
	39, 43, 29, 29, 42, 46, 29, 29,
	19, 30, 20, 20, 19, 30, 20, 20,
	8,  21, 10, 10, 27, 31, 10, 10,
	12, 23, 14, 14, 12, 23, 14, 14,
	8,  21, 10, 10, 27, 31, 10, 10,
	12, 23, 14, 14, 12, 23, 14, 14,
	1,  1,  3,  3,  16, 16, 3,  3,
	5,  5,  7,  7,  5,  5,  7,  7,
	24, 24, 18, 18, 28, 28, 18, 18,
	5,  5,  7,  7,  5,  5,  7,  7,
	9,  9,  11, 11, 22, 22, 11, 11,
	13, 13, -2, -2, 13, 13, -2, -2,
	9,  9,  11, 11, 22, 22, 11, 11,
	13, 13, -2, -2, 13, 13, -2, -2,
	1,  1,  3,  3,  16, 16, 3,  3,
	5,  5,  7,  7,  5,  5,  7,  7,
	24, 24, 18, 18, 28, 28, 18, 18,
	5,  5,  7,  7,  5,  5,  7,  7,
	9,  9,  11, 11, 22, 22, 11, 11,
	13, 13, -2, -2, 13, 13, -2, -2,
	9,  9,  11, 11, 22, 22, 11, 11,
	13, 13, -2, -2, 13, 13, -2, -2
};

constexpr int Dir8_To_Ice_Index(std::uint8_t d8) noexcept
{
	int idx = 0;
	if (d8 & DIR_N)  idx |= 128;
	if (d8 & DIR_NW) idx |= 64;
	if (d8 & DIR_W)  idx |= 32;
	if (d8 & DIR_SW) idx |= 16;
	if (d8 & DIR_S)  idx |= 8;
	if (d8 & DIR_SE) idx |= 4;
	if (d8 & DIR_E)  idx |= 2;
	if (d8 & DIR_NE) idx |= 1;
	return idx;
}

std::uint64_t Pack_Place(int x, int y) noexcept
{
	return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) | static_cast<std::uint32_t>(y);
}

bool Equal_NoCase(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		unsigned char ca = static_cast<unsigned char>(a[i]);
		unsigned char cb = static_cast<unsigned char>(b[i]);
		if (ca >= 'A' && ca <= 'Z') ca = static_cast<unsigned char>(ca + ('a' - 'A'));
		if (cb >= 'A' && cb <= 'Z') cb = static_cast<unsigned char>(cb + ('a' - 'A'));
		if (ca != cb) return false;
	}
	return true;
}

struct SplitMix32 {
	std::uint32_t State;

	explicit SplitMix32(std::uint32_t seed) noexcept : State(seed ? seed : 0x9E3779B9u) {}

	std::uint32_t Next() noexcept
	{
		std::uint32_t z = (State += 0x9E3779B9u);
		z = (z ^ (z >> 16)) * 0x85EBCA6Bu;
		z = (z ^ (z >> 13)) * 0xC2B2AE35u;
		return z ^ (z >> 16);
	}

	int operator()(int lo, int hi) noexcept
	{
		if (hi <= lo) return lo;
		return lo + static_cast<int>(Next() % static_cast<std::uint32_t>(hi - lo + 1));
	}
};

// ---- Shore family discovery ----

struct ShoreFamily {
	int ChoiceId = -1;
	int SetNumber = -1;
	int FillSetNumber = -1;		// WaterSet, DryRiverSet, or Ice1Set.
	bool IsIce = false;
	bool IsDry = false;
	std::string Name;
};

bool Has_Shore_Set(Book const & book, int set_number) noexcept
{
	for (ShorePiece const & p : book.Shores) {
		if (p.SetNumber == set_number) return true;
	}
	return false;
}

int First_Shore_Card(Book const & book, int set_number, int preferred_slot) noexcept
{
	int fallback = -1;
	for (ShorePiece const & p : book.Shores) {
		if (p.SetNumber != set_number) continue;
		if (p.Slot == preferred_slot) return p.Tile;
		if (fallback < 0) fallback = p.Tile;
	}
	return fallback;
}

bool Has_Real_Ice_Shore(LandPlan::Book const & base) noexcept
{
	TileSet const * const ice_shore = base.Set("IceShoreSet");
	TileSet const * const ice1 = base.Set("Ice1Set");
	TileSet const * const ice2 = base.Set("Ice2Set");
	if (ice_shore == nullptr || ice1 == nullptr) return false;
	if (ice_shore->Number == ice1->Number) return false;
	if (ice2 != nullptr && ice_shore->Number == ice2->Number) return false;
	return ice_shore->Count >= 47;
}

std::vector<ShoreFamily> Gather_Shore_Families(LandPlan::Book const & base, Book const & book)
{
	std::vector<ShoreFamily> out;
	TileSet const * const shore_set = base.Set("ShorePieces");
	TileSet const * const water_set = base.Set("WaterSet");
	int const water_num = water_set ? water_set->Number : -1;

	if (shore_set != nullptr && Has_Shore_Set(book, shore_set->Number)) {
		out.push_back(ShoreFamily{CHOICE_SHORE, shore_set->Number, water_num, false, false, "Shore"});
	}

	TileSet const * const dry_shore = base.Set("DryShoreSet");
	TileSet const * const dry_river = base.Set("DryRiverSet");
	if (shore_set != nullptr && water_set != nullptr && dry_shore != nullptr && dry_river != nullptr
		&& Has_Shore_Set(book, dry_shore->Number)) {
		RMGCoast::TileSet const s{shore_set->First, shore_set->Count};
		RMGCoast::TileSet const w{water_set->First, water_set->Count};
		RMGCoast::TileSet const b{dry_shore->First, dry_shore->Count};
		RMGCoast::TileSet const d{dry_river->First, dry_river->Count};
		if (RMGCoast::Is_Dry_Pair(s, w, b, d)) {
			out.push_back(ShoreFamily{CHOICE_DRY_BANK, dry_shore->Number, dry_river->Number, false, true, "Dry river bank"});
		}
	}

	int const sw_num = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SEA_WALLS].Set;
	if (Has_Shore_Set(book, sw_num)) {
		out.push_back(ShoreFamily{CHOICE_SEA_WALL, sw_num, water_num, false, false, "Sea wall"});
	}

	int const sp_num = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SEA_PATHS].Set;
	if (Has_Shore_Set(book, sp_num)) {
		out.push_back(ShoreFamily{CHOICE_SEA_PATH, sp_num, water_num, false, false, "Sea path"});
	}

	if (Has_Real_Ice_Shore(base)) {
		TileSet const * const is = base.Set("IceShoreSet");
		TileSet const * const i1 = base.Set("Ice1Set");
		if (is != nullptr && i1 != nullptr && Has_Shore_Set(book, is->Number)) {
			out.push_back(ShoreFamily{CHOICE_ICE_SHORE, is->Number, i1->Number, true, false, "Ice shore"});
		}
	}
	return out;
}

bool Find_Shore_Family(LandPlan::Book const & base, Book const & book, int choice, ShoreFamily & out)
{
	for (ShoreFamily const & fam : Gather_Shore_Families(base, book)) {
		if (fam.ChoiceId == choice) {
			out = fam;
			return true;
		}
	}
	return false;
}

ShorePiece const * Find_Shore_Slot(Book const & book, int set_number, int slot) noexcept
{
	if (set_number < 0 || slot < 0) return nullptr;
	for (ShorePiece const & p : book.Shores) {
		if (p.SetNumber == set_number && p.Slot == slot) return &p;
	}
	return nullptr;
}

// ---- Standing & protection checks (single rule from landbrush.h) ----

bool Is_Tiberium_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_LARGE_TIBERIUM01 && ov <= OVERLAY_LARGE_TIBERIUM12)
		|| (ov >= OVERLAY_TIBERIUM01 && ov <= OVERLAY_TIBERIUM20)
		|| (ov >= OVERLAY_TIBERIUM2_01 && ov <= OVERLAY_TIBERIUM2_20)
		|| (ov >= OVERLAY_TIBERIUM3_01 && ov <= OVERLAY_TIBERIUM3_20);
}

bool Is_Bridge_Overlay(std::int32_t ov) noexcept
{
	return ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2
		|| ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2
		|| (ov >= OVERLAY_LOWBRIDGE_01 && ov <= OVERLAY_LOWBRIDGE_28)
		|| (ov >= OVERLAY_LOWBRIDGE_FAKE_END1 && ov <= OVERLAY_LOWBRIDGE_FAKE_END4)
		|| (ov >= OVERLAY_NARROW_LOWBRIDGE_01 && ov <= OVERLAY_NARROW_LOWBRIDGE_E4)
		|| (ov >= OVERLAY_SINGLE_LOWBRIDGE_01 && ov <= OVERLAY_SINGLE_LOWBRIDGE_E4)
		|| (ov >= OVERLAY_HIGHBRIDGE_TWO_EW && ov <= OVERLAY_ELEVRAIL_RAMP);
}

bool Is_Rail_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_TRAIN_01 && ov <= OVERLAY_TRAIN_16)
		|| (ov >= OVERLAY_TRAIN_TUNNEL_01 && ov <= OVERLAY_TRAIN_TUNNEL_04);
}

bool Is_Wall_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_SANDBAG_WALL && ov <= OVERLAY_WOOD_WALL)
		|| ov == OVERLAY_FENCE || ov == OVERLAY_NOD_WALL;
}

char const * Overlay_Block_Reason(std::int32_t ov) noexcept
{
	if (ov == MapLand::OVERLAY_NONE || Is_Tiberium_Overlay(ov)) return nullptr;
	if (Is_Bridge_Overlay(ov)) return "A bridge is in the way.";
	if (Is_Rail_Overlay(ov)) return "A railway is in the way.";
	if (Is_Wall_Overlay(ov)) return "A wall is in the way.";
	return "Something is in the way.";
}

bool In_Key_Set(LandPlan::Book const & base, std::string_view key, std::int32_t tile) noexcept
{
	if (tile < 0 || tile == MapLand::TILE_NONE) return false;
	TileSet const * const ts = base.Set(key);
	return ts != nullptr && tile >= ts->First && tile < ts->First + ts->Count;
}

bool In_Set_Num(LandPlan::Book const & base, int set_num, std::int32_t tile) noexcept
{
	if (set_num < 0 || tile < 0 || tile == MapLand::TILE_NONE) return false;
	TileSet const * const ts = base.Set(set_num);
	return ts != nullptr && tile >= ts->First && tile < ts->First + ts->Count;
}

bool Is_Family_Interior_Tile(LandPlan::Book const & base, ShoreFamily const & fam, std::int32_t tile) noexcept
{
	if (tile < 0 || tile == MapLand::TILE_NONE) return false;
	if (fam.IsIce) {
		return In_Key_Set(base, "Ice1Set", tile) || In_Key_Set(base, "Ice2Set", tile) || In_Key_Set(base, "Ice3Set", tile);
	}
	return In_Set_Num(base, fam.FillSetNumber, tile);
}

int Clear_Tile_Id(LandPlan::Book const & base) noexcept
{
	TileSet const * const cs = base.Set("ClearTile");
	return (cs != nullptr && cs->Count > 0) ? cs->First : 0;
}

int Family_Fill_1x1_Tile(LandPlan::Book const & base, ShoreFamily const & fam, int variant) noexcept
{
	TileSet const * const ts = base.Set(fam.FillSetNumber);
	if (ts == nullptr || ts->Count <= 0) return -1;
	if (fam.IsIce) {
		// Slot 0 of Ice1Set (or Ice2Set/Ice3Set) is plain intact ice (map.cpp:7511).
		return ts->First;
	}
	int singles[32];
	int count = 0;
	for (int i = 0; i < ts->Count && count < 32; ++i) {
		TileShape const & sh = base.Shape(ts->First + i);
		if (sh.Exists() && sh.Width == 1 && sh.Height == 1) {
			singles[count++] = ts->First + i;
		}
	}
	if (count > 0) {
		int const idx = ((variant % count) + count) % count;
		return singles[idx];
	}
	return ts->First;
}

SubShape Read_Sub(LandPlan::Book const & base, MapLand::Cell const & c) noexcept
{
	if (c.Tile == MapLand::TILE_NONE || c.Tile < 0) return SubShape{true, 0, Ground::CLEAR, 0};
	TileShape const & sh = base.Shape(c.Tile);
	if (sh.Exists() && c.SubTile < sh.Subs.size() && sh.Subs[c.SubTile].Present) {
		return sh.Subs[c.SubTile];
	}
	return SubShape{true, 0, Ground::CLEAR, 0};
}

char const * Protected_Tile_Reason(LandPlan::Book const & base, Book const & book, std::int32_t tile, std::uint8_t subtile) noexcept
{
	if (tile == MapLand::TILE_NONE || tile < 0) return nullptr;

	if (In_Key_Set(base, "BridgeSet", tile) || In_Key_Set(base, "TrainBridgeSet", tile) || In_Key_Set(base, "NarrowBridgeSet", tile)) {
		return "A bridge is in the way.";
	}
	int const further = HalfCliff::Further_Of_Tile(tile);
	if (further == HalfCliff::FURTHER_SMALL_BRIDGES || further == HalfCliff::FURTHER_SUSPENSION_BRIDGES) {
		return "A bridge is in the way.";
	}
	if (In_Key_Set(base, "Tunnels", tile) || In_Key_Set(base, "TrackTunnels", tile)
		|| In_Key_Set(base, "DirtTunnels", tile) || In_Key_Set(base, "DirtTrackTunnels", tile)
		|| (further >= HalfCliff::FURTHER_LIT_ROAD_TUNNELS && further <= HalfCliff::FURTHER_LIT_RAIL_TUNNELS)
		|| HalfCliff::Is_ElevRail_Tunnel(further)) {
		return "A tunnel is in the way.";
	}
	if (In_Key_Set(base, "SlopeSetPieces", tile) || In_Key_Set(base, "SlopeSetPieces2", tile)
		|| In_Key_Set(base, "CliffRamps", tile) || In_Key_Set(base, "HalfCliffRamps", tile)
		|| HalfCliff::Role_Of_Tile(tile) == HalfCliff::Role::RAMP
		|| further == HalfCliff::FURTHER_CURVED_RAMPS || further == HalfCliff::FURTHER_SLOPE_FLANKS) {
		return "A ramp is in the way.";
	}
	if (In_Key_Set(base, "PavedRoads", tile) || In_Key_Set(base, "PavedRoadEnds", tile)
		|| In_Key_Set(base, "PavedRoadSlopes", tile) || In_Key_Set(base, "Medians", tile)
		|| In_Key_Set(base, "DirtRoadCurve", tile) || In_Key_Set(base, "DirtRoadJunction", tile)
		|| In_Key_Set(base, "DirtRoadStraight", tile) || In_Key_Set(base, "DirtRoadSlopes", tile)
		|| further == HalfCliff::FURTHER_WIDE_ROADS || further == HalfCliff::FURTHER_NARROW_ROADS
		|| further == HalfCliff::FURTHER_FOOTPATHS || HalfCliff::Is_Crosswalk_Set(further)) {
		return "A road is in the way.";
	}
	if (In_Key_Set(base, "MonorailSlopes", tile)) {
		return "A railway is in the way.";
	}
	if (book.Cliff_Of(tile) != nullptr || In_Key_Set(base, "DestroyableCliffs", tile)) {
		return "A cliff is in the way.";
	}
	if (book.Shore_Of(tile) != nullptr) {
		return "A shore is in the way.";
	}

	TileShape const & sh = base.Shape(tile);
	if (sh.Exists() && subtile < sh.Subs.size() && sh.Subs[subtile].Present) {
		Ground const k = sh.Subs[subtile].Kind;
		if (k == Ground::TUNNEL) return "A tunnel is in the way.";
		if (k == Ground::RAIL) return "A railway is in the way.";
		if (k == Ground::ROAD) return "A road is in the way.";
		if (k == Ground::ROCK) return "A cliff is in the way.";
	}
	return nullptr;
}

bool Has_Tube_At(Land const & land, Place p) noexcept
{
	for (MapLand::Tube const & t : land.Tubes()) {
		if (t.Enter == p || t.Exit == p) return true;
	}
	return false;
}

enum class StandKind : std::uint8_t { NONE = 0, BUILDING, TREE, UNIT, OTHER };

struct StandingIndex {
	std::unordered_map<std::uint64_t, StandKind> Map;

	explicit StandingIndex(std::vector<Standing> const & list)
	{
		if (list.empty()) return;
		Map.reserve(list.size() * 4);
		for (Standing const & s : list) {
			StandKind kind = StandKind::OTHER;
			if (Equal_NoCase(s.Section, "Structures")) kind = StandKind::BUILDING;
			else if (Equal_NoCase(s.Section, "Terrain")) kind = StandKind::TREE;
			else if (Equal_NoCase(s.Section, "Units") || Equal_NoCase(s.Section, "Infantry") || Equal_NoCase(s.Section, "Aircraft")) {
				kind = StandKind::UNIT;
			}
			for (Place const & p : s.Cells) {
				auto & slot = Map[Pack_Place(p.X, p.Y)];
				if (slot == StandKind::NONE || static_cast<int>(kind) < static_cast<int>(slot)) {
					slot = kind;
				}
			}
		}
	}

	StandKind At(int x, int y) const noexcept
	{
		if (Map.empty()) return StandKind::NONE;
		auto const it = Map.find(Pack_Place(x, y));
		return it == Map.end() ? StandKind::NONE : it->second;
	}
};

char const * Stand_Reason(StandKind k) noexcept
{
	switch (k) {
	case StandKind::BUILDING: return "A building is in the way.";
	case StandKind::TREE:     return "A tree is in the way.";
	case StandKind::UNIT:     return "A unit is in the way.";
	case StandKind::OTHER:    return "Something is in the way.";
	default:                  return nullptr;
	}
}

// ---- Geometry helpers ----

std::vector<Place> Unique_Places(std::vector<Place> pts)
{
	std::sort(pts.begin(), pts.end(), [](Place a, Place b) {
		return a.Y != b.Y ? a.Y < b.Y : a.X < b.X;
	});
	pts.erase(std::unique(pts.begin(), pts.end()), pts.end());
	return pts;
}

Plan Refuse(char const * why, std::vector<Place> shown)
{
	Plan p;
	p.Why = why;
	p.Shown = Unique_Places(std::move(shown));
	return p;
}

std::vector<Place> Rasterize_Way(std::vector<Place> const & way, bool closed)
{
	std::vector<Place> out;
	if (way.empty()) return out;

	auto add_seg = [&](Place a, Place b) {
		int x = a.X;
		int y = a.Y;
		int const dx = std::abs(b.X - a.X);
		int const dy = std::abs(b.Y - a.Y);
		int const sx = (a.X < b.X) ? 1 : -1;
		int const sy = (a.Y < b.Y) ? 1 : -1;
		int err = dx - dy;
		while (true) {
			if (out.empty() || !(out.back() == Place{x, y})) {
				out.push_back(Place{x, y});
			}
			if (x == b.X && y == b.Y) break;
			int const e2 = err * 2;
			if (e2 > -dy) { err -= dy; x += sx; }
			if (e2 < dx)  { err += dx; y += sy; }
		}
	};

	if (way.size() == 1) {
		out.push_back(way[0]);
		return out;
	}
	for (std::size_t i = 0; i + 1 < way.size(); ++i) {
		add_seg(way[i], way[i + 1]);
	}
	if (closed && !(way.back() == way.front())) {
		add_seg(way.back(), way.front());
	}
	if (closed && out.size() > 1 && out.back() == out.front()) {
		out.pop_back();
	}
	return out;
}

bool Point_In_Polygon(std::vector<Place> const & poly, int x, int y) noexcept
{
	std::size_t n = poly.size();
	if (n >= 2 && poly.back() == poly.front()) --n;
	if (n < 3) return false;

	std::int64_t const px = static_cast<std::int64_t>(x) * 2 + 1;
	std::int64_t const py = static_cast<std::int64_t>(y) * 2 + 1;
	bool inside = false;
	for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
		std::int64_t const xi = static_cast<std::int64_t>(poly[i].X) * 2 + 1;
		std::int64_t const yi = static_cast<std::int64_t>(poly[i].Y) * 2 + 1;
		std::int64_t const xj = static_cast<std::int64_t>(poly[j].X) * 2 + 1;
		std::int64_t const yj = static_cast<std::int64_t>(poly[j].Y) * 2 + 1;
		bool const straddle = (yi > py) != (yj > py);
		if (!straddle) continue;
		std::int64_t const dy = yj - yi;
		std::int64_t const lhs = (px - xi) * dy;
		std::int64_t const rhs = (py - yi) * (xj - xi);
		if ((dy > 0 && lhs < rhs) || (dy < 0 && lhs > rhs)) {
			inside = !inside;
		}
	}
	return inside;
}

// ---- Standing shore piece inspection & open ends ----

struct StandingShore {
	ShorePiece const * Piece = nullptr;
	int OX = 0, OY = 0;
	int Height = 0;
};

bool Inspect_Shore_At(Land const & land, Book const & book, int x, int y, StandingShore & out)
{
	MapLand::Cell const * const c = land.Get(x, y);
	if (c == nullptr || !c->Present || c->Tile == MapLand::TILE_NONE) return false;
	ShorePiece const * const sp = book.Shore_Of(c->Tile);
	if (sp == nullptr || sp->Width <= 0 || sp->Height <= 0) return false;
	int const sx = c->SubTile % sp->Width;
	int const sy = c->SubTile / sp->Width;
	out.Piece = sp;
	out.OX = x - sx;
	out.OY = y - sy;
	out.Height = c->Height;
	return true;
}

bool Compatible_Shore_Set(LandPlan::Book const & base, ShoreFamily const & fam, ShorePiece const & sp) noexcept
{
	if (sp.SetNumber == fam.SetNumber) return true;
	if (fam.IsIce || fam.IsDry) return false;
	// Wet shores, SeaWalls, and SeaPaths share the exact 40-piece coastline family.
	TileSet const * const shore_set = base.Set("ShorePieces");
	int const sw = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SEA_WALLS].Set;
	int const sep = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SEA_PATHS].Set;
	return (shore_set != nullptr && sp.SetNumber == shore_set->Number) || sp.SetNumber == sw || sp.SetNumber == sep;
}

struct ShoreOpenEnd {
	Place At;
	Side Toward = Side::NORTH;
	Side LandSide = Side::NORTH;
	int Height = 0;
	int Slot = -1;
};

std::vector<ShoreOpenEnd> Find_Open_Shore_Ends(Land const & land, LandPlan::Book const & base, Book const & book,
	ShoreFamily const & fam, Place around, int radius)
{
	std::vector<ShoreOpenEnd> out;
	int const x0 = std::max(1, around.X - radius);
	int const x1 = std::min(land.Extent() - 1, around.X + radius);
	int const y0 = std::max(1, around.Y - radius);
	int const y1 = std::min(land.Extent() - 1, around.Y + radius);

	std::unordered_set<std::uint64_t> seen_pieces;
	for (int y = y0; y <= y1; ++y) {
		for (int x = x0; x <= x1; ++x) {
			if (!land.In_Bounds(x, y)) continue;
			StandingShore ss;
			if (!Inspect_Shore_At(land, book, x, y, ss)) continue;
			if (!Compatible_Shore_Set(base, fam, *ss.Piece)) continue;

			std::uint64_t const pkey = Pack_Place(ss.OX, ss.OY) ^ (static_cast<std::uint64_t>(ss.Piece->Tile) * 2654435761ull);
			if (!seen_pieces.insert(pkey).second) continue;

			for (int e = 0; e < ss.Piece->EndCount; ++e) {
				EdgePort const & ep = ss.Piece->Ends[e];
				int const px = ss.OX + ep.DX;
				int const py = ss.OY + ep.DY;
				if (!land.In_Bounds(px, py)) continue;
				if (std::abs(px - around.X) > radius || std::abs(py - around.Y) > radius) continue;

				int const nx = px + SIDE_DX[static_cast<int>(ep.Toward)];
				int const ny = py + SIDE_DY[static_cast<int>(ep.Toward)];
				bool connected = false;
				if (land.In_Bounds(nx, ny)) {
					StandingShore nb;
					if (Inspect_Shore_At(land, book, nx, ny, nb) && nb.Height == ss.Height
						&& Compatible_Shore_Set(base, fam, *nb.Piece)) {
						connected = true;
					} else if (!fam.IsIce && !fam.IsDry) {
						// A wet shore meeting a WaterCliffs joiner/foot is also closed.
						MapLand::Cell const * const nc = land.Get(nx, ny);
						if (nc != nullptr && nc->Present && nc->Height == ss.Height) {
							if (CliffPiece const * cp = book.Cliff_Of(nc->Tile)) {
								if (cp->WaterFoot) connected = true;
							}
						}
					}
				}
				if (!connected) {
					out.push_back(ShoreOpenEnd{Place{px, py}, ep.Toward, ep.HighOrLand, ss.Height, ss.Piece->Slot});
				}
			}
		}
	}
	return out;
}

// ---- Local padded box water/shore solver ----

struct LocalBox {
	int X0 = 0, Y0 = 0;
	int W = 0, H = 0;

	bool In(int x, int y) const noexcept { return x >= X0 && y >= Y0 && x < X0 + W && y < Y0 + H; }
	int Idx(int x, int y) const noexcept { return (y - Y0) * W + (x - X0); }
};

std::uint8_t Compute_Water_Mask(LocalBox const & box, std::vector<std::uint8_t> const & water, int x, int y, bool skip_water) noexcept
{
	if (!box.In(x, y)) return 0;
	if (skip_water && water[static_cast<std::size_t>(box.Idx(x, y))] != 0) return 0;
	auto is_w = [&](int cx, int cy) -> bool {
		return box.In(cx, cy) && water[static_cast<std::size_t>(box.Idx(cx, cy))] != 0;
	};
	std::uint8_t m = 0;
	if (is_w(x, y - 1))     m |= DIR_N;
	if (is_w(x + 1, y - 1)) m |= DIR_NE;
	if (is_w(x + 1, y))     m |= DIR_E;
	if (is_w(x + 1, y + 1)) m |= DIR_SE;
	if (is_w(x, y + 1))     m |= DIR_S;
	if (is_w(x - 1, y + 1)) m |= DIR_SW;
	if (is_w(x - 1, y))     m |= DIR_W;
	if (is_w(x - 1, y - 1)) m |= DIR_NW;
	return m;
}

// Exact water-notch flooding and corner-pinch pruning from MapClass::Expand_Water / Prune_Water (map.cpp:9005-9146).
void Expand_And_Prune_Water(LocalBox const & box, std::vector<std::uint8_t> & water, std::vector<std::uint8_t> const & mutable_mask, int margin)
{
	auto can_edit = [&](int x, int y) -> bool {
		if (x < box.X0 + margin || y < box.Y0 + margin || x >= box.X0 + box.W - margin || y >= box.Y0 + box.H - margin) {
			return false;
		}
		return mutable_mask[static_cast<std::size_t>(box.Idx(x, y))] != 0;
	};

	// Expand_Water / Flood_Cell (map.cpp:9066-9146).
	bool changed = true;
	int passes = 0;
	while (changed && passes < 48) {
		changed = false;
		++passes;
		for (int y = box.Y0 + margin; y < box.Y0 + box.H - margin; ++y) {
			for (int x = box.X0 + margin; x < box.X0 + box.W - margin; ++x) {
				if (!can_edit(x, y) || water[static_cast<std::size_t>(box.Idx(x, y))] != 0) continue;
				std::uint8_t const m = Compute_Water_Mask(box, water, x, y, true);
				if (m == 0) continue;

				bool expand = false;
				if (m == (DIR_NE | DIR_E | DIR_S) || m == (DIR_E | DIR_S | DIR_SW)) {
					expand = true;
				}
				if (((m & (DIR_W | DIR_N)) == (DIR_W | DIR_N) && (m & (DIR_NE | DIR_SW)) == 0)
					|| ((m & (DIR_E | DIR_N)) == (DIR_E | DIR_N) && (m & (DIR_SE | DIR_NW)) == 0)
					|| ((m & (DIR_E | DIR_S)) == (DIR_E | DIR_S) && (m & (DIR_NE | DIR_SW)) == 0)
					|| ((m & (DIR_S | DIR_W)) == (DIR_S | DIR_W) && (m & (DIR_SE | DIR_NW)) == 0)) {
					expand = true;
				}
				if ((m & DIR_W) != 0) {
					if ((Compute_Water_Mask(box, water, x + 1, y, true) & DIR_E) != 0
						|| (Compute_Water_Mask(box, water, x + 2, y, true) & DIR_E) != 0) {
						expand = true;
					}
				}
				if ((m & DIR_E) != 0) {
					if ((Compute_Water_Mask(box, water, x - 1, y, true) & DIR_W) != 0
						|| (Compute_Water_Mask(box, water, x - 2, y, true) & DIR_W) != 0) {
						expand = true;
					}
				}
				if ((m & DIR_S) != 0) {
					if ((Compute_Water_Mask(box, water, x, y - 1, true) & DIR_N) != 0
						|| (Compute_Water_Mask(box, water, x, y - 2, true) & DIR_N) != 0) {
						expand = true;
					}
				}
				if ((m & DIR_N) != 0) {
					if ((Compute_Water_Mask(box, water, x, y + 1, true) & DIR_S) != 0
						|| (Compute_Water_Mask(box, water, x, y + 2, true) & DIR_S) != 0) {
						expand = true;
					}
				}
				if ((m & (DIR_N | DIR_S)) == (DIR_N | DIR_S) || (m & (DIR_E | DIR_W)) == (DIR_E | DIR_W)) {
					expand = true;
				}
				if (expand) {
					water[static_cast<std::size_t>(box.Idx(x, y))] = 1;
					changed = true;
				}
			}
		}
	}

	// Prune_Water (map.cpp:9005-9037).
	changed = true;
	passes = 0;
	while (changed && passes < 16) {
		changed = false;
		++passes;
		for (int y = box.Y0 + margin; y < box.Y0 + box.H - margin; ++y) {
			for (int x = box.X0 + margin; x < box.X0 + box.W - margin; ++x) {
				if (!can_edit(x, y) || water[static_cast<std::size_t>(box.Idx(x, y))] == 0) continue;
				std::uint8_t const m = Compute_Water_Mask(box, water, x, y, false);
				if (m == (DIR_N | DIR_NE | DIR_E | DIR_SE | DIR_NW)
					|| m == (DIR_SE | DIR_S | DIR_SW | DIR_W | DIR_NW)
					|| m == (DIR_N | DIR_NE | DIR_SW | DIR_W | DIR_NW)
					|| m == (DIR_NE | DIR_E | DIR_SE | DIR_S | DIR_SW)
					|| m == (DIR_N | DIR_E | DIR_SE | DIR_NW)
					|| m == (DIR_SE | DIR_S | DIR_W | DIR_NW)
					|| m == (DIR_N | DIR_NE | DIR_SW | DIR_W)
					|| m == (DIR_NE | DIR_E | DIR_S | DIR_SW)) {
					water[static_cast<std::size_t>(box.Idx(x, y))] = 0;
					changed = true;
				}
			}
		}
	}
}

struct PlacedShoreCell {
	bool Written = false;
	std::int32_t Tile = MapLand::TILE_NONE;
	std::uint8_t SubTile = 0;
	int Slot = -1;
};

// Picks a Pass-2 inner corner slot (0-based, matching Place_Shore map.cpp:9290-9318), or -1 if not an inner corner.
int Pick_Inner_Corner_Slot(std::uint8_t m, SplitMix32 & rng) noexcept
{
	if ((m & (DIR_N | DIR_W)) == (DIR_N | DIR_W)) {
		if ((m & (DIR_NE | DIR_SW)) == (DIR_NE | DIR_SW)) return 22 + rng(0, 1);	// SHORE23..24
		return (m & DIR_NE) != 0 ? 20 : 29;											// SHORE21 / SHORE30
	}
	if ((m & (DIR_N | DIR_E)) == (DIR_N | DIR_E)) {
		if ((m & (DIR_NW | DIR_SE)) == (DIR_NW | DIR_SE)) return 14 + rng(0, 1);	// SHORE15..16
		return (m & DIR_SE) != 0 ? 13 : 21;											// SHORE14 / SHORE22
	}
	if ((m & (DIR_S | DIR_E)) == (DIR_S | DIR_E)) {
		if ((m & (DIR_NE | DIR_SW)) == (DIR_NE | DIR_SW)) return 6 + rng(0, 1);		// SHORE07..08
		return (m & DIR_NE) != 0 ? 12 : 5;											// SHORE13 / SHORE06
	}
	if ((m & (DIR_W | DIR_S)) == (DIR_W | DIR_S)) {
		if ((m & (DIR_NW | DIR_SE)) == (DIR_NW | DIR_SE)) return 30 + rng(0, 1);	// SHORE31..32
		return (m & DIR_SE) != 0 ? 4 : 28;											// SHORE05 / SHORE29
	}
	return -1;
}

} // namespace

// ===========================================================================
// Public API: Shore_Choices
// ===========================================================================

std::vector<Choice> Shore_Choices(LandPlan::Book const & base, Book const & book)
{
	std::vector<Choice> out;
	for (ShoreFamily const & fam : Gather_Shore_Families(base, book)) {
		int const pref = fam.IsIce ? 1 : 0;
		out.push_back(Choice{fam.ChoiceId, fam.Name, First_Shore_Card(book, fam.SetNumber, pref), -1, true});
	}
	return out;
}

// ===========================================================================
// Public API: Shore_Open_Ends
// ===========================================================================

std::vector<Place> Shore_Open_Ends(Land const & land, LandPlan::Book const & base, Book const & book,
	int choice, Place around, int radius)
{
	ShoreFamily fam;
	if (!Find_Shore_Family(base, book, choice, fam) || radius < 0) return {};
	std::vector<ShoreOpenEnd> const ends = Find_Open_Shore_Ends(land, base, book, fam, around, radius);
	std::vector<Place> pts;
	pts.reserve(ends.size());
	for (ShoreOpenEnd const & e : ends) pts.push_back(e.At);
	return Unique_Places(std::move(pts));
}

// ===========================================================================
// Public API: Clear_Shore
// ===========================================================================

Plan Clear_Shore(Land const & land, LandPlan::Book const & base, Book const & book, Place at,
	std::vector<Standing> const & standing)
{
	if (!land.In_Bounds(at.X, at.Y)) {
		return Refuse("That is outside the map.", {});
	}
	StandingShore ss;
	if (!Inspect_Shore_At(land, book, at.X, at.Y, ss)) {
		return Refuse("There is no shore here.", {at});
	}

	std::vector<Place> cells;
	for (int py = 0; py < ss.Piece->Height; ++py) {
		for (int px = 0; px < ss.Piece->Width; ++px) {
			int const sub = py * ss.Piece->Width + px;
			if (sub < 32 && ((ss.Piece->PresentMask >> sub) & 1u) == 0) continue;
			int const cx = ss.OX + px;
			int const cy = ss.OY + py;
			MapLand::Cell const * const c = land.Get(cx, cy);
			if (c == nullptr || !c->Present) continue;
			if (c->Tile == ss.Piece->Tile && c->SubTile == sub) {
				cells.push_back(Place{cx, cy});
			}
		}
	}
	if (cells.empty()) {
		return Refuse("There is no shore here.", {at});
	}

	StandingIndex const sidx(standing);
	for (Place const & p : cells) {
		if (Has_Tube_At(land, p)) return Refuse("A tunnel is in the way.", cells);
		MapLand::Cell const * const c = land.Get(p.X, p.Y);
		if (c != nullptr) {
			if (char const * const ov = Overlay_Block_Reason(c->Overlay)) {
				return Refuse(ov, cells);
			}
		}
		StandKind const sk = sidx.At(p.X, p.Y);
		if (sk == StandKind::BUILDING || sk == StandKind::TREE || sk == StandKind::OTHER) {
			return Refuse(Stand_Reason(sk), cells);
		}
	}

	int const clear_tile = Clear_Tile_Id(base);
	Plan plan;
	plan.Shown = Unique_Places(cells);
	for (Place const & p : cells) {
		MapLand::Cell const * const before = land.Get(p.X, p.Y);
		if (before == nullptr) continue;
		MapLand::Cell after = *before;
		after.Present = true;
		after.Tile = clear_tile;
		after.SubTile = 0;
		if (!(after == *before)) {
			plan.Cells.Edits.push_back(MapLand::CellEdit{p.X, p.Y, *before, after});
		}
	}
	return plan;
}

// ===========================================================================
// Public API: Shore
// ===========================================================================

Plan Shore(Land const & land, LandPlan::Book const & base, Book const & book, int choice,
	std::vector<Place> const & way, ShoreOptions const & opts, std::vector<Standing> const & standing)
{
	if (way.empty()) {
		return Refuse("Click on the map to start a shore.", {});
	}
	ShoreFamily fam;
	if (!Find_Shore_Family(base, book, choice, fam)) {
		return Refuse("This shore type is not available here.", way);
	}

	std::vector<Place> in_bounds_way;
	for (Place const & p : way) {
		if (!land.In_Bounds(p.X, p.Y)) {
			return Refuse("That goes past the edge of the map.", in_bounds_way.empty() ? std::vector<Place>{way[0]} : in_bounds_way);
		}
		in_bounds_way.push_back(p);
	}

	bool const closed = opts.CloseRing || (way.size() >= 3 && way.front() == way.back());
	std::vector<Place> contour = Rasterize_Way(way, closed);
	if (contour.empty()) {
		return Refuse("Click on the map to start a shore.", way);
	}
	for (Place const & p : contour) {
		if (!land.In_Bounds(p.X, p.Y)) {
			return Refuse("That goes past the edge of the map.", contour);
		}
	}

	// Build local padded box (no whole-map copy).
	int min_x = contour[0].X, max_x = contour[0].X;
	int min_y = contour[0].Y, max_y = contour[0].Y;
	for (Place const & p : contour) {
		min_x = std::min(min_x, p.X);
		max_x = std::max(max_x, p.X);
		min_y = std::min(min_y, p.Y);
		max_y = std::max(max_y, p.Y);
	}
	constexpr int PAD = 6;
	LocalBox box;
	box.X0 = std::max(1, min_x - PAD);
	box.Y0 = std::max(1, min_y - PAD);
	int const x1 = std::min(land.Extent() - 1, max_x + PAD);
	int const y1 = std::min(land.Extent() - 1, max_y + PAD);
	box.W = x1 - box.X0 + 1;
	box.H = y1 - box.Y0 + 1;
	if (box.W <= 0 || box.H <= 0) {
		return Refuse("Not enough room for a shore here.", contour);
	}

	int const grid_n = box.W * box.H;
	std::vector<std::uint8_t> on_contour(static_cast<std::size_t>(grid_n), 0);
	for (Place const & p : contour) {
		on_contour[static_cast<std::size_t>(box.Idx(p.X, p.Y))] = 1;
	}

	// Scan existing interior water/ice and standing shores in the local box.
	bool const snow_ice_water = !fam.IsIce && !fam.IsDry && Has_Real_Ice_Shore(base);
	std::vector<std::uint8_t> orig_water(static_cast<std::size_t>(grid_n), 0);
	std::vector<std::uint8_t> shore_water_sub(static_cast<std::size_t>(grid_n), 0);
	std::vector<std::uint8_t> standing_shore(static_cast<std::size_t>(grid_n), 0);
	for (int y = box.Y0; y < box.Y0 + box.H; ++y) {
		for (int x = box.X0; x < box.X0 + box.W; ++x) {
			if (!land.In_Bounds(x, y)) continue;
			MapLand::Cell const * const c = land.Get(x, y);
			if (c == nullptr || !c->Present) continue;
			int const idx = box.Idx(x, y);
			if (Is_Family_Interior_Tile(base, fam, c->Tile)) {
				orig_water[static_cast<std::size_t>(idx)] = 1;
			} else if (snow_ice_water && (In_Key_Set(base, "Ice1Set", c->Tile) || In_Key_Set(base, "Ice2Set", c->Tile) || In_Key_Set(base, "Ice3Set", c->Tile))) {
				orig_water[static_cast<std::size_t>(idx)] = 1;
			}
			if (ShorePiece const * const sp = book.Shore_Of(c->Tile)) {
				standing_shore[static_cast<std::size_t>(idx)] = 1;
				if (!fam.IsIce && !fam.IsDry && c->SubTile < 32 && ((sp->WaterSubMask >> c->SubTile) & 1u) != 0) {
					shore_water_sub[static_cast<std::size_t>(idx)] = 1;
				}
			}
		}
	}

	std::vector<std::uint8_t> water(static_cast<std::size_t>(grid_n), 0);
	std::vector<std::uint8_t> mutable_water(static_cast<std::size_t>(grid_n), 0);
	std::vector<std::uint8_t> interior_mask(static_cast<std::size_t>(grid_n), 0);
	std::vector<std::uint8_t> target_coast(static_cast<std::size_t>(grid_n), 0);
	std::vector<ShoreOpenEnd> joined_ends;

	int water_height = 0;
	bool is_island = false;
	bool has_real_water = false;

	if (closed) {
		int interior_count = 0;
		for (int y = min_y; y <= max_y; ++y) {
			for (int x = min_x; x <= max_x; ++x) {
				if (!land.In_Bounds(x, y)) continue;
				int const idx = box.Idx(x, y);
				if (on_contour[static_cast<std::size_t>(idx)]) continue;
				if (Point_In_Polygon(way, x, y)) {
					interior_mask[static_cast<std::size_t>(idx)] = 1;
					++interior_count;
				}
			}
		}
		if (interior_count == 0) {
			return Refuse("Draw a wider loop for a shore.", contour);
		}

		// Reference level height from contour[0].
		MapLand::Cell const * const c0 = land.Get(contour[0].X, contour[0].Y);
		water_height = (c0 != nullptr && c0->Present) ? static_cast<int>(c0->Height) : 0;

		is_island = opts.FlipSide;
		if (!is_island) {
			// Lake / dry river pool / ice sheet: interior becomes water/dry-bed/ice.
			water = orig_water;
			for (int y = box.Y0 + 2; y < box.Y0 + box.H - 2; ++y) {
				for (int x = box.X0 + 2; x < box.X0 + box.W - 2; ++x) {
					int const idx = box.Idx(x, y);
					if (interior_mask[static_cast<std::size_t>(idx)]) {
						water[static_cast<std::size_t>(idx)] = 1;
						mutable_water[static_cast<std::size_t>(idx)] = 1;
					} else if (on_contour[static_cast<std::size_t>(idx)]) {
						mutable_water[static_cast<std::size_t>(idx)] = 1;
					}
				}
			}
			if (!fam.IsIce) {
				Expand_And_Prune_Water(box, water, mutable_water, 2);
			}
			// Verify at least one water cell survived pruning.
			int survived = 0;
			for (int i = 0; i < grid_n; ++i) {
				if (mutable_water[static_cast<std::size_t>(i)] && water[static_cast<std::size_t>(i)]) ++survived;
			}
			if (survived == 0) {
				return Refuse("Draw a wider loop for a shore.", contour);
			}
			has_real_water = true;
		} else {
			// Island inside water: exterior must actually be water/dry-bed/ice!
			int ext_checked = 0;
			int ext_water = 0;
			for (Place const & p : contour) {
				for (int d = 0; d < 4; ++d) {
					int const nx = p.X + SIDE_DX[d];
					int const ny = p.Y + SIDE_DY[d];
					if (!box.In(nx, ny) || !land.In_Bounds(nx, ny)) continue;
					int const ni = box.Idx(nx, ny);
					if (on_contour[static_cast<std::size_t>(ni)] || interior_mask[static_cast<std::size_t>(ni)]) continue;
					++ext_checked;
					if (orig_water[static_cast<std::size_t>(ni)] != 0) ++ext_water;
				}
			}
			if (ext_checked == 0 || ext_water * 2 < ext_checked) {
				return Refuse("Draw an island inside water.", contour);
			}

			water = orig_water;
			for (int y = min_y; y <= max_y; ++y) {
				for (int x = min_x; x <= max_x; ++x) {
					if (!box.In(x, y)) continue;
					int const idx = box.Idx(x, y);
					if (interior_mask[static_cast<std::size_t>(idx)] || on_contour[static_cast<std::size_t>(idx)]) {
						water[static_cast<std::size_t>(idx)] = 0;
						mutable_water[static_cast<std::size_t>(idx)] = 1;
					}
				}
			}
			if (!fam.IsIce) {
				Expand_And_Prune_Water(box, water, mutable_water, 2);
			}
			// Verify dry island core survived Expand_Water.
			int dry_cells = 0;
			for (int i = 0; i < grid_n; ++i) {
				if ((interior_mask[static_cast<std::size_t>(i)] || on_contour[static_cast<std::size_t>(i)])
					&& water[static_cast<std::size_t>(i)] == 0) {
					++dry_cells;
				}
			}
			if (dry_cells == 0) {
				return Refuse("Draw a wider loop for an island.", contour);
			}
			has_real_water = true;
		}

		// Every land cell touching water inside the box is part of the target coast.
		for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
			for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
				if (Compute_Water_Mask(box, water, x, y, true) != 0) {
					target_coast[static_cast<std::size_t>(box.Idx(x, y))] = 1;
				}
			}
		}
	} else {
		// ---- Open contour ----
		auto probe_end = [&](Place p) {
			std::vector<ShoreOpenEnd> const ends = Find_Open_Shore_Ends(land, base, book, fam, p, 2);
			ShoreOpenEnd const * best = nullptr;
			int best_score = -1;
			for (ShoreOpenEnd const & e : ends) {
				int const nx = e.At.X + SIDE_DX[static_cast<int>(e.Toward)];
				int const ny = e.At.Y + SIDE_DY[static_cast<int>(e.Toward)];
				int const d_at = std::abs(e.At.X - p.X) + std::abs(e.At.Y - p.Y);
				int const d_to = std::abs(nx - p.X) + std::abs(ny - p.Y);
				int score = -1;
				if (e.At == p) score = 100;
				else if (d_to == 0) score = 90;
				else if (d_to == 1 && d_at <= 2) {
					// Stepping Toward lands 1 cell perpendicular to p (e.g. inland Way cell -> coast row).
					int const step_dx = SIDE_DX[static_cast<int>(e.Toward)];
					int const step_dy = SIDE_DY[static_cast<int>(e.Toward)];
					int const dot = (p.X - e.At.X) * step_dx + (p.Y - e.At.Y) * step_dy;
					if (dot > 0) score = 70;
				}
				if (score > best_score) {
					best_score = score;
					best = &e;
				}
			}
			if (best != nullptr) joined_ends.push_back(*best);
		};
		probe_end(contour.front());
		if (contour.size() > 1) probe_end(contour.back());

		// If the user clicked right on a standing open-end cell and continued beyond it, skip overwriting the standing end cell.
		std::vector<Place> active;
		active.reserve(contour.size());
		for (std::size_t i = 0; i < contour.size(); ++i) {
			Place const p = contour[i];
			bool const is_end = (i == 0 || i + 1 == contour.size());
			if (is_end && contour.size() > 1 && standing_shore[static_cast<std::size_t>(box.Idx(p.X, p.Y))] != 0) {
				bool matched = false;
				for (ShoreOpenEnd const & e : joined_ends) {
					if (e.At == p) { matched = true; break; }
				}
				if (matched) continue;
			}
			active.push_back(p);
		}
		if (active.empty()) {
			return Refuse("Extend the shore from the open end.", contour);
		}
		contour = std::move(active);
		std::fill(on_contour.begin(), on_contour.end(), static_cast<std::uint8_t>(0));
		for (Place const & p : contour) {
			on_contour[static_cast<std::size_t>(box.Idx(p.X, p.Y))] = 1;
		}

		// Check if real interior water/ice exists within 2 cells of the contour.
		int water_near = 0;
		for (Place const & p : contour) {
			for (int dy = -2; dy <= 2; ++dy) {
				for (int dx = -2; dx <= 2; ++dx) {
					int const nx = p.X + dx;
					int const ny = p.Y + dy;
					if (box.In(nx, ny) && orig_water[static_cast<std::size_t>(box.Idx(nx, ny))] != 0) {
						++water_near;
						if (water_near == 1) {
							if (MapLand::Cell const * wc = land.Get(nx, ny)) water_height = wc->Height;
						}
					}
				}
			}
		}

		if (water_near > 0) {
			has_real_water = true;
			water = orig_water;
			if (!joined_ends.empty()) water_height = joined_ends[0].Height;

			// For contour cells across a narrow 0-cell channel (no cardinal WaterSet neighbor),
			// infer water side from adjacent standing shore WaterSubMask first, then opposing WaterSides perpendicular to contour.
			int const c_dx = (contour.size() >= 2) ? std::abs(contour.back().X - contour.front().X) : 0;
			int const c_dy = (contour.size() >= 2) ? std::abs(contour.back().Y - contour.front().Y) : 0;
			for (Place const & p : contour) {
				int const pi = box.Idx(p.X, p.Y);
				if (water[static_cast<std::size_t>(pi)] != 0 || standing_shore[static_cast<std::size_t>(pi)] != 0) continue;
				std::uint8_t const m0 = Compute_Water_Mask(box, water, p.X, p.Y, true);
				if ((m0 & (DIR_N | DIR_E | DIR_S | DIR_W)) != 0) continue;
				bool found_w = false;
				// First pass: check actual Ground::WATER subtiles of adjacent standing shores (e.g. S15/1, S41/16..23).
				for (int d = 0; d < 4; ++d) {
					int const nx = p.X + SIDE_DX[d];
					int const ny = p.Y + SIDE_DY[d];
					if (!box.In(nx, ny)) continue;
					int const ni = box.Idx(nx, ny);
					if (shore_water_sub[static_cast<std::size_t>(ni)] != 0) {
						water[static_cast<std::size_t>(ni)] = 1;
						found_w = true;
						break;
					}
				}
				if (found_w) continue;
				// Second pass: opposing bank's WaterSides strictly perpendicular to contour direction.
				for (int d = 0; d < 4; ++d) {
					if (c_dx > c_dy && (d == static_cast<int>(Side::EAST) || d == static_cast<int>(Side::WEST))) continue;
					if (c_dy > c_dx && (d == static_cast<int>(Side::NORTH) || d == static_cast<int>(Side::SOUTH))) continue;
					int const nx = p.X + SIDE_DX[d];
					int const ny = p.Y + SIDE_DY[d];
					if (!box.In(nx, ny)) continue;
					int const ni = box.Idx(nx, ny);
					if (standing_shore[static_cast<std::size_t>(ni)] != 0) {
						MapLand::Cell const * const nc = land.Get(nx, ny);
						ShorePiece const * const nsp = (nc != nullptr) ? book.Shore_Of(nc->Tile) : nullptr;
						Side const opp = Opposite_Side(static_cast<Side>(d));
						if (nsp != nullptr && (nsp->WaterSides & static_cast<std::uint8_t>(1u << static_cast<int>(opp))) != 0) {
							water[static_cast<std::size_t>(ni)] = 1;
							found_w = true;
							break;
						}
					}
				}
				// Third pass: if a contour cell lies along a run of other contour cells that found water on one perpendicular side, propagate it.
				if (!found_w && contour.size() >= 2) {
					for (int d = 0; d < 4; ++d) {
						if (c_dx > c_dy && (d == static_cast<int>(Side::EAST) || d == static_cast<int>(Side::WEST))) continue;
						if (c_dy > c_dx && (d == static_cast<int>(Side::NORTH) || d == static_cast<int>(Side::SOUTH))) continue;
						int const nx = p.X + SIDE_DX[d];
						int const ny = p.Y + SIDE_DY[d];
						if (!box.In(nx, ny)) continue;
						// Check if neighbor along contour already has water on side d.
						for (Place const & q : contour) {
							if (std::abs(q.X - p.X) + std::abs(q.Y - p.Y) == 1) {
								int const qx = q.X + SIDE_DX[d];
								int const qy = q.Y + SIDE_DY[d];
								if (box.In(qx, qy) && water[static_cast<std::size_t>(box.Idx(qx, qy))] != 0) {
									water[static_cast<std::size_t>(box.Idx(nx, ny))] = 1;
									found_w = true;
									break;
								}
							}
						}
						if (found_w) break;
					}
				}
			}

			// Target coast = cleared/unlocked land cells near contour that touch water.
			for (Place const & p : contour) {
				for (int dy = -2; dy <= 2; ++dy) {
					for (int dx = -2; dx <= 2; ++dx) {
						int const nx = p.X + dx;
						int const ny = p.Y + dy;
						if (!box.In(nx, ny) || !land.In_Bounds(nx, ny)) continue;
						int const ni = box.Idx(nx, ny);
						if (water[static_cast<std::size_t>(ni)] != 0 || standing_shore[static_cast<std::size_t>(ni)] != 0) continue;
						MapLand::Cell const * const nc = land.Get(nx, ny);
						if (nc == nullptr || !nc->Present || nc->Height != water_height) continue;
						if (Protected_Tile_Reason(base, book, nc->Tile, nc->SubTile) != nullptr) continue;
						if (Compute_Water_Mask(box, water, nx, ny, true) != 0) {
							target_coast[static_cast<std::size_t>(ni)] = 1;
						}
					}
				}
			}
		} else {
			// Free-standing open shore on dry land (or extending an open end across dry land): build virtual water half-plane.
			MapLand::Cell const * const c0 = land.Get(contour[0].X, contour[0].Y);
			water_height = !joined_ends.empty() ? joined_ends[0].Height
				: ((c0 != nullptr && c0->Present) ? static_cast<int>(c0->Height) : 0);

			bool flip = opts.FlipSide;
			if (!joined_ends.empty()) {
				int tx = 1, ty = 0;
				if (contour.size() >= 2) {
					tx = contour[1].X - contour[0].X;
					ty = contour[1].Y - contour[0].Y;
				} else {
					tx = SIDE_DX[static_cast<int>(joined_ends[0].Toward)];
					ty = SIDE_DY[static_cast<int>(joined_ends[0].Toward)];
				}
				// Default water side is RIGHT of tangent (-ty, tx), so walking East has land NORTH and water SOUTH.
				int const rx = -ty, ry = tx;
				Side const wside = Opposite_Side(joined_ends[0].LandSide);
				int const wx = SIDE_DX[static_cast<int>(wside)];
				int const wy = SIDE_DY[static_cast<int>(wside)];
				if (rx * wx + ry * wy < 0) flip = true;
				else if (rx * wx + ry * wy > 0) flip = false;
			}

			for (std::size_t i = 0; i < contour.size(); ++i) {
				Place const p = contour[i];
				target_coast[static_cast<std::size_t>(box.Idx(p.X, p.Y))] = 1;
				int tx = 1, ty = 0;
				if (contour.size() >= 2) {
					if (i == 0) { tx = contour[1].X - p.X; ty = contour[1].Y - p.Y; }
					else if (i + 1 == contour.size()) { tx = p.X - contour[i - 1].X; ty = p.Y - contour[i - 1].Y; }
					else { tx = contour[i + 1].X - contour[i - 1].X; ty = contour[i + 1].Y - contour[i - 1].Y; }
				} else if (!joined_ends.empty()) {
					tx = SIDE_DX[static_cast<int>(joined_ends[0].Toward)];
					ty = SIDE_DY[static_cast<int>(joined_ends[0].Toward)];
				}
				int wx = flip ? ty : -ty;
				int wy = flip ? -tx : tx;
				if (wx == 0 && wy == 0) { wx = 0; wy = flip ? -1 : 1; }
				int const sx = (wx > 0) ? 1 : (wx < 0 ? -1 : 0);
				int const sy = (wy > 0) ? 1 : (wy < 0 ? -1 : 0);
				auto mark_w = [&](int cx, int cy) {
					if (!box.In(cx, cy)) return;
					int const ci = box.Idx(cx, cy);
					if (!on_contour[static_cast<std::size_t>(ci)]) {
						water[static_cast<std::size_t>(ci)] = 1;
					}
				};
				if (sx != 0 && sy != 0) {
					mark_w(p.X + sx, p.Y);
					mark_w(p.X, p.Y + sy);
					mark_w(p.X + sx, p.Y + sy);
				} else {
					mark_w(p.X + sx, p.Y + sy);
					if (sx == 0) {
						mark_w(p.X - 1, p.Y + sy);
						mark_w(p.X + 1, p.Y + sy);
					} else {
						mark_w(p.X + sx, p.Y - 1);
						mark_w(p.X + sx, p.Y + 1);
					}
				}
			}
		}
	}

	// ---- Place shore pieces cleanly ----
	std::vector<PlacedShoreCell> placed(static_cast<std::size_t>(grid_n));
	char const * block_reason = nullptr;
	SplitMix32 rng(static_cast<std::uint32_t>(opts.Variant * 2654435761u) ^ static_cast<std::uint32_t>(contour[0].X * 73856093u)
		^ static_cast<std::uint32_t>(contour[0].Y * 19349663u));

	if (fam.IsIce) {
		// Snow IceShoreSet: iterate IceSetLut (turning -2 cells into plain Ice1Set on closed rings) until convergence.
		if (closed) {
			bool changed = true;
			int passes = 0;
			while (changed && passes < 32) {
				changed = false;
				++passes;
				for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
					for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
						int const idx = box.Idx(x, y);
						if (water[static_cast<std::size_t>(idx)] != 0) continue;
						std::uint8_t const d8 = Compute_Water_Mask(box, water, x, y, true);
						if (d8 == 0) continue;
						int const lut = static_cast<int>(ICE_SET_LUT[Dir8_To_Ice_Index(d8)]);
						if (lut == -2 && mutable_water[static_cast<std::size_t>(idx)] != 0) {
							water[static_cast<std::size_t>(idx)] = 1;
							changed = true;
						}
					}
				}
			}
			std::fill(target_coast.begin(), target_coast.end(), static_cast<std::uint8_t>(0));
			for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
				for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
					if (Compute_Water_Mask(box, water, x, y, true) != 0) {
						target_coast[static_cast<std::size_t>(box.Idx(x, y))] = 1;
					}
				}
			}
		}

		for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
			for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
				int const idx = box.Idx(x, y);
				if (target_coast[static_cast<std::size_t>(idx)] == 0 || standing_shore[static_cast<std::size_t>(idx)] != 0) continue;
				std::uint8_t const d8 = Compute_Water_Mask(box, water, x, y, true);
				if (d8 == 0) continue;
				int const lut = static_cast<int>(ICE_SET_LUT[Dir8_To_Ice_Index(d8)]);
				if (lut > 0) {
					if (ShorePiece const * sp = Find_Shore_Slot(book, fam.SetNumber, lut)) {
						placed[static_cast<std::size_t>(idx)] = PlacedShoreCell{true, sp->Tile, 0, sp->Slot};
					}
				}
			}
		}
	} else {
		// 40-piece shore families (ShorePieces, DryShoreSet, SeaWalls, SeaPaths).
		// Place Pass 2 inner corners FIRST, then Pass 1 straight runs, then Pass 1 outer corners,
		// so outer corners never swallow a straight coast cell and zero subtiles are ever torn!

		auto can_stamp_shore = [&](ShorePiece const * sp, int ox, int oy, bool record_reason = true) -> bool {
			if (sp == nullptr) return false;
			for (int py = 0; py < sp->Height; ++py) {
				for (int px = 0; px < sp->Width; ++px) {
					int const sub = py * sp->Width + px;
					if (sub < 32 && ((sp->PresentMask >> sub) & 1u) == 0) continue;
					int const cx = ox + px;
					int const cy = oy + py;
					if (!box.In(cx, cy) || !land.In_Bounds(cx, cy)) return false;
					int const ci = box.Idx(cx, cy);
					if (placed[static_cast<std::size_t>(ci)].Written) return false;
					if (standing_shore[static_cast<std::size_t>(ci)] != 0) return false;
					if (water[static_cast<std::size_t>(ci)] != 0) return false;
					MapLand::Cell const * const lc = land.Get(cx, cy);
					if (lc == nullptr || !lc->Present) return false;
					if (Has_Tube_At(land, Place{cx, cy})) {
						if (record_reason && block_reason == nullptr) block_reason = "A tunnel is in the way.";
						return false;
					}
					if (char const * const ov = Overlay_Block_Reason(lc->Overlay)) {
						if (record_reason && block_reason == nullptr) block_reason = ov;
						return false;
					}
					if (char const * const tr = Protected_Tile_Reason(base, book, lc->Tile, lc->SubTile)) {
						if (record_reason && block_reason == nullptr) block_reason = tr;
						return false;
					}
					SubShape const lsub = Read_Sub(base, *lc);
					if (lc->Height != water_height || lsub.Ramp != 0) {
						if (record_reason && block_reason == nullptr) block_reason = "The ground is not level for a shore.";
						return false;
					}
				}
			}
			return true;
		};

		auto stamp_shore = [&](ShorePiece const * sp, int ox, int oy, bool record_reason = true) -> bool {
			if (!can_stamp_shore(sp, ox, oy, record_reason)) return false;
			for (int py = 0; py < sp->Height; ++py) {
				for (int px = 0; px < sp->Width; ++px) {
					int const sub = py * sp->Width + px;
					if (sub < 32 && ((sp->PresentMask >> sub) & 1u) == 0) continue;
					int const cx = ox + px;
					int const cy = oy + py;
					placed[static_cast<std::size_t>(box.Idx(cx, cy))] = PlacedShoreCell{
						true, sp->Tile, static_cast<std::uint8_t>(sub), sp->Slot
					};
				}
			}
			return true;
		};

		auto is_coast_free = [&](int x, int y) -> bool {
			if (!box.In(x, y) || !land.In_Bounds(x, y)) return false;
			int const idx = box.Idx(x, y);
			return target_coast[static_cast<std::size_t>(idx)] != 0 && !placed[static_cast<std::size_t>(idx)].Written
				&& standing_shore[static_cast<std::size_t>(idx)] == 0;
		};

		// Stage A: Pass 2 inner corners (two adjacent cardinal water neighbors).
		for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
			for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
				if (!is_coast_free(x, y)) continue;
				std::uint8_t const m = Compute_Water_Mask(box, water, x, y, true);
				int const slot = Pick_Inner_Corner_Slot(m, rng);
				if (slot < 0) continue;
				ShorePiece const * const sp = Find_Shore_Slot(book, fam.SetNumber, slot);
				if (sp == nullptr) continue;
				if (!stamp_shore(sp, x + sp->AnchorDX, y + sp->AnchorDY)) {
					int alt = -1;
					if ((m & (DIR_N | DIR_W)) == (DIR_N | DIR_W)) alt = 22 + rng(0, 1);
					else if ((m & (DIR_N | DIR_E)) == (DIR_N | DIR_E)) alt = 14 + rng(0, 1);
					else if ((m & (DIR_S | DIR_E)) == (DIR_S | DIR_E)) alt = 6 + rng(0, 1);
					else if ((m & (DIR_W | DIR_S)) == (DIR_W | DIR_S)) alt = 30 + rng(0, 1);
					if (alt >= 0) {
						if (ShorePiece const * const asp = Find_Shore_Slot(book, fam.SetNumber, alt)) {
							stamp_shore(asp, x + asp->AnchorDX, y + asp->AnchorDY);
						}
					}
				}
			}
		}

		// Stage B: Pass 1 straight coastlines with anti-repetition (HistoryPicker) BEFORE outer corners!
		RMGCliffTile::HistoryPicker straight_pick[4];
		for (ShoreOpenEnd const & e : joined_ends) {
			if (e.Slot >= 0 && e.Slot < 32 && (e.Slot % 8) < 4) {
				int const dir_idx = e.Slot / 8;
				int const span = (e.Slot % 8 == 3) ? 1 : 2;
				straight_pick[dir_idx].Seed_Contour(e.Slot, -1, span, span == 2 ? 1 : 0);
			}
		}

		auto pick_straight_and_stamp = [&](int x, int y, int dir_idx, int dx, int dy, std::uint8_t card_bit) {
			int const two_pool[3] = {dir_idx * 8 + 0, dir_idx * 8 + 1, dir_idx * 8 + 2};
			int const one_slot = dir_idx * 8 + 3;

			int run = 1;
			while (box.In(x + dx * run, y + dy * run) && is_coast_free(x + dx * run, y + dy * run)) {
				std::uint8_t const mr = Compute_Water_Mask(box, water, x + dx * run, y + dy * run, true);
				if ((mr & (DIR_N | DIR_E | DIR_S | DIR_W)) != card_bit) break;
				++run;
			}

			int chosen = one_slot;
			if (run >= 2) {
				ShorePiece const * const probe2 = Find_Shore_Slot(book, fam.SetNumber, two_pool[0]);
				if (probe2 != nullptr && can_stamp_shore(probe2, x + probe2->AnchorDX, y + probe2->AnchorDY, false)) {
					if (run == 2) {
						chosen = straight_pick[dir_idx].Pick_Variant(two_pool, 3, rng);
					} else {
						chosen = RMGCliffTile::Pick_Straight(straight_pick[dir_idx], two_pool, one_slot, true, rng);
					}
				}
			}
			ShorePiece const * sp = Find_Shore_Slot(book, fam.SetNumber, chosen);
			if (sp == nullptr || !stamp_shore(sp, x + sp->AnchorDX, y + sp->AnchorDY)) {
				sp = Find_Shore_Slot(book, fam.SetNumber, one_slot);
				if (sp != nullptr) stamp_shore(sp, x + sp->AnchorDX, y + sp->AnchorDY);
			}
		};

		for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
			for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
				if (!is_coast_free(x, y)) continue;
				std::uint8_t const m = Compute_Water_Mask(box, water, x, y, true);
				std::uint8_t const card = static_cast<std::uint8_t>(m & (DIR_N | DIR_E | DIR_S | DIR_W));
				if (card == DIR_S)      pick_straight_and_stamp(x, y, 0, 1, 0, DIR_S);
				else if (card == DIR_E) pick_straight_and_stamp(x, y, 1, 0, 1, DIR_E);
				else if (card == DIR_N) pick_straight_and_stamp(x, y, 2, 1, 0, DIR_N);
				else if (card == DIR_W) pick_straight_and_stamp(x, y, 3, 0, 1, DIR_W);
			}
		}

		// Stage C: Pass 1 outer corners (lone diagonal water neighbor).
		for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
			for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
				if (!is_coast_free(x, y)) continue;
				std::uint8_t const m = Compute_Water_Mask(box, water, x, y, true);
				if ((m & (DIR_N | DIR_E | DIR_S | DIR_W)) != 0) continue;
				int slot = -1;
				if (m & DIR_NE)      slot = 34 + rng(0, 1);		// SHORE35..36
				else if (m & DIR_SE) slot = 32 + rng(0, 1);		// SHORE33..34
				else if (m & DIR_SW) slot = 38 + rng(0, 1);		// SHORE39..40
				else if (m & DIR_NW) slot = 36 + rng(0, 1);		// SHORE37..38
				if (slot < 0) continue;
				if (ShorePiece const * const sp = Find_Shore_Slot(book, fam.SetNumber, slot)) {
					stamp_shore(sp, x + sp->AnchorDX, y + sp->AnchorDY);
				}
			}
		}
	}

	// ---- Collect edits (shores + closed-ring interior fill) ----
	int const clear_tile = Clear_Tile_Id(base);
	std::vector<MapLand::CellEdit> edits;
	std::vector<Place> shown;
	std::unordered_map<std::uint64_t, MapLand::Cell> after_map;

	auto add_edit = [&](int x, int y, MapLand::Cell const & after) {
		MapLand::Cell const * const before = land.Get(x, y);
		if (before == nullptr) return;
		shown.push_back(Place{x, y});
		after_map[Pack_Place(x, y)] = after;
		if (!(after == *before)) {
			edits.push_back(MapLand::CellEdit{x, y, *before, after});
		}
	};

	for (int y = box.Y0; y < box.Y0 + box.H; ++y) {
		for (int x = box.X0; x < box.X0 + box.W; ++x) {
			if (!land.In_Bounds(x, y)) continue;
			int const idx = box.Idx(x, y);
			PlacedShoreCell const & pc = placed[static_cast<std::size_t>(idx)];
			if (pc.Written) {
				MapLand::Cell const * const before = land.Get(x, y);
				if (before == nullptr) continue;
				MapLand::Cell after = *before;
				after.Present = true;
				after.Tile = pc.Tile;
				after.SubTile = pc.SubTile;
				after.Height = static_cast<std::int8_t>(water_height);
				SubShape const sub = Read_Sub(base, after);
				if ((sub.Kind == Ground::WATER || sub.Kind == Ground::ROCK || sub.Ramp > RAMP_SOUTH) && Is_Tiberium_Overlay(after.Overlay)) {
					after.Overlay = MapLand::OVERLAY_NONE;
					after.OverlayData = 0;
				}
				add_edit(x, y, after);
			} else if (closed && opts.FillInside && mutable_water[static_cast<std::size_t>(idx)] != 0) {
				MapLand::Cell const * const before = land.Get(x, y);
				if (before == nullptr) continue;
				MapLand::Cell after = *before;
				after.Present = true;
				after.SubTile = 0;
				after.Height = static_cast<std::int8_t>(water_height);
				if (water[static_cast<std::size_t>(idx)] != 0) {
					int const ft = Family_Fill_1x1_Tile(base, fam, opts.Variant + x * 3 + y * 5);
					if (ft < 0) return Refuse("This shore type is not available here.", contour);
					after.Tile = ft;
					SubShape const sub = Read_Sub(base, after);
					if ((sub.Kind == Ground::WATER || sub.Kind == Ground::ROCK) && Is_Tiberium_Overlay(after.Overlay)) {
						after.Overlay = MapLand::OVERLAY_NONE;
						after.OverlayData = 0;
					}
					add_edit(x, y, after);
				} else if (is_island) {
					after.Tile = clear_tile;
					add_edit(x, y, after);
				}
			}
		}
	}

	if (shown.empty()) {
		return Refuse(block_reason != nullptr ? block_reason : "Could not fit a shore along this line.", contour);
	}

	// ---- Split any partially overwritten 2x2 WaterSet/DryRiverSet tiles around our edits into intact 1x1 tiles ----
	for (MapLand::CellEdit const & ed : edits) {
		if (ed.Before.Tile == MapLand::TILE_NONE || ed.Before.Tile < 0) continue;
		TileShape const & bsh = base.Shape(ed.Before.Tile);
		if (!bsh.Exists() || (bsh.Width == 1 && bsh.Height == 1)) continue;
		int const ox = ed.X - (ed.Before.SubTile % bsh.Width);
		int const oy = ed.Y - (ed.Before.SubTile / bsh.Width);
		for (int py = 0; py < bsh.Height; ++py) {
			for (int px = 0; px < bsh.Width; ++px) {
				int const sub = py * bsh.Width + px;
				if (!bsh.Subs[static_cast<std::size_t>(sub)].Present) continue;
				int const nx = ox + px;
				int const ny = oy + py;
				if (after_map.find(Pack_Place(nx, ny)) != after_map.end()) continue;
				MapLand::Cell const * const nc = land.Get(nx, ny);
				if (nc == nullptr || nc->Tile != ed.Before.Tile || nc->SubTile != sub) continue;
				if (Is_Family_Interior_Tile(base, fam, ed.Before.Tile)) {
					int const ft = Family_Fill_1x1_Tile(base, fam, opts.Variant + nx + ny);
					if (ft >= 0) {
						MapLand::Cell rep = *nc;
						rep.Tile = ft;
						rep.SubTile = 0;
						after_map[Pack_Place(nx, ny)] = rep;
					}
				} else {
					return Refuse("Another tile is in the way.", shown);
				}
			}
		}
	}
	for (auto const & kv : after_map) {
		int const x = static_cast<int>(kv.first >> 32);
		int const y = static_cast<int>(kv.first & 0xFFFFFFFFu);
		bool found = false;
		for (MapLand::CellEdit const & ed : edits) {
			if (ed.X == x && ed.Y == y) { found = true; break; }
		}
		if (!found) {
			MapLand::Cell const * const before = land.Get(x, y);
			if (before != nullptr && !(kv.second == *before)) {
				edits.push_back(MapLand::CellEdit{x, y, *before, kv.second});
			}
		}
	}

	// ---- Standing rule, levelness & soundness verification ----
	StandingIndex const sidx(standing);

	auto read_after = [&](int x, int y) -> MapLand::Cell const * {
		auto const it = after_map.find(Pack_Place(x, y));
		if (it != after_map.end()) return &it->second;
		return land.Get(x, y);
	};

	for (MapLand::CellEdit const & ed : edits) {
		Place const p{ed.X, ed.Y};
		if (Has_Tube_At(land, p)) return Refuse("A tunnel is in the way.", shown);
		if (char const * const ov = Overlay_Block_Reason(ed.Before.Overlay)) {
			return Refuse(ov, shown);
		}
		if (char const * const tr = Protected_Tile_Reason(base, book, ed.Before.Tile, ed.Before.SubTile)) {
			return Refuse(tr, shown);
		}
		SubShape const bsub = Read_Sub(base, ed.Before);
		if (ed.Before.Height != water_height || bsub.Ramp != 0) {
			return Refuse("The ground is not level for a shore.", shown);
		}

		StandKind const sk = sidx.At(ed.X, ed.Y);
		if (sk == StandKind::BUILDING || sk == StandKind::TREE || sk == StandKind::OTHER) {
			return Refuse(Stand_Reason(sk), shown);
		}
		if (sk == StandKind::UNIT) {
			SubShape const asub = Read_Sub(base, ed.After);
			if (asub.Kind == Ground::WATER || asub.Kind == Ground::ROCK || asub.Kind == Ground::TUNNEL) {
				return Refuse("A unit is in the way.", shown);
			}
		}
	}

	// Soundness check: zero raw water-touching-land seams along the planned contour, and zero torn half-tiles!
	if (has_real_water) {
		for (int y = box.Y0 + 1; y < box.Y0 + box.H - 1; ++y) {
			for (int x = box.X0 + 1; x < box.X0 + box.W - 1; ++x) {
				if (!land.In_Bounds(x, y)) continue;
				int const idx = box.Idx(x, y);
				if (target_coast[static_cast<std::size_t>(idx)] == 0) continue;
				MapLand::Cell const * const c = read_after(x, y);
				if (c == nullptr || !c->Present) continue;
				// Every land cell touching real water along our planned contour must now be a shore piece, water/ice, or water-cliff!
				if (Is_Family_Interior_Tile(base, fam, c->Tile)) continue;
				if (book.Shore_Of(c->Tile) != nullptr) continue;
				if (CliffPiece const * cp = book.Cliff_Of(c->Tile)) {
					if (cp->WaterFoot) continue;
				}
				return Refuse(block_reason != nullptr ? block_reason : "Could not fit a clean shore here.", shown);
			}
		}
	}

	// Verify every newly placed shore piece has ALL present subtiles intact.
	for (int y = box.Y0; y < box.Y0 + box.H; ++y) {
		for (int x = box.X0; x < box.X0 + box.W; ++x) {
			PlacedShoreCell const & pc = placed[static_cast<std::size_t>(box.Idx(x, y))];
			if (!pc.Written) continue;
			ShorePiece const * const sp = book.Shore_Of(pc.Tile);
			if (sp == nullptr) continue;
			int const ox = x - (pc.SubTile % sp->Width);
			int const oy = y - (pc.SubTile / sp->Width);
			for (int py = 0; py < sp->Height; ++py) {
				for (int px = 0; px < sp->Width; ++px) {
					int const sub = py * sp->Width + px;
					if (sub < 32 && ((sp->PresentMask >> sub) & 1u) == 0) continue;
					MapLand::Cell const * const sc = read_after(ox + px, oy + py);
					if (sc == nullptr || sc->Tile != pc.Tile || sc->SubTile != sub) {
						return Refuse("Not enough room for a whole shore piece here.", shown);
					}
				}
			}
		}
	}

	Plan plan;
	plan.Cells.Edits = std::move(edits);
	plan.Shown = Unique_Places(std::move(shown));
	return plan;
}

}
