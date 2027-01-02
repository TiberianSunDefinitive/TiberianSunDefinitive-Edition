// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landplan.h"

#include "halfcliff.h"
#include "lowbridge.h"
#include "overlay.hh"
#include "ramp.hh"
#include "rmgpaths.h"
#include "rmgroad.h"
#include "rmgroads.h"
#include "tunnelset.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace LandPlan {

namespace {

enum RoadKind {
	KIND_NONE = -1,
	KIND_PAVED = 0,
	KIND_DIRT = 1,
	KIND_WIDE = 2,
	KIND_NARROW = 3,
	KIND_FOOTPATH = 4,
	KIND_WALKPATH = 5,
};

constexpr int DIRT_CURVE_COUNT = 24;
constexpr int DIRT_JUNC_COUNT = 11;
constexpr int DIRT_STRAIGHT_COUNT = 66;
constexpr int DIRT_FLAT_TOTAL = DIRT_CURVE_COUNT + DIRT_JUNC_COUNT + DIRT_STRAIGHT_COUNT;	// 101
constexpr int DIRT_SLOPES_COUNT = 8;
constexpr int DIRT_TOTAL = DIRT_FLAT_TOTAL + DIRT_SLOPES_COUNT;								// 109

struct DirtLinkDef {
	int DX;
	int DY;
	int Facing;
};

struct DirtPieceDef {
	int Count;
	DirtLinkDef Links[4];
};

// Exact link table of the 109 stock dirt road pieces (DirtRoadTiles in mapgen.cpp:18848-18960).
constexpr DirtPieceDef DIRT_DEFS[DIRT_TOTAL] = {
	/*   0 */ {2, {{0, 0, 0}, {2, 0, 1}}},
	/*   1 */ {2, {{0, 0, 0}, {1, 0, 2}}},
	/*   2 */ {2, {{0, 0, 0}, {1, 1, 3}}},
	/*   3 */ {2, {{0, 0, 0}, {1, 0, 5}}},
	/*   4 */ {2, {{0, 0, 0}, {0, 0, 6}}},
	/*   5 */ {2, {{1, 0, 0}, {1, 1, 7}}},
	/*   6 */ {2, {{1, 0, 1}, {1, 1, 2}}},
	/*   7 */ {2, {{1, 0, 1}, {1, 1, 3}}},
	/*   8 */ {2, {{1, 0, 1}, {0, 1, 4}}},
	/*   9 */ {2, {{1, 0, 1}, {0, 0, 6}}},
	/*  10 */ {2, {{2, 0, 1}, {1, 1, 7}}},
	/*  11 */ {2, {{2, 0, 1}, {0, 0, 0}}},
	/*  12 */ {2, {{1, 0, 2}, {1, 2, 3}}},
	/*  13 */ {2, {{1, 0, 2}, {0, 1, 4}}},
	/*  14 */ {2, {{1, 0, 2}, {1, 0, 5}}},
	/*  15 */ {2, {{1, 0, 2}, {1, 1, 7}}},
	/*  16 */ {2, {{2, 1, 3}, {0, 1, 4}}},
	/*  17 */ {2, {{1, 1, 3}, {1, 0, 5}}},
	/*  18 */ {2, {{1, 1, 3}, {0, 0, 6}}},
	/*  19 */ {2, {{1, 1, 4}, {1, 0, 5}}},
	/*  20 */ {2, {{0, 1, 4}, {0, 0, 6}}},
	/*  21 */ {2, {{0, 1, 4}, {1, 1, 7}}},
	/*  22 */ {2, {{1, 1, 5}, {1, 1, 7}}},
	/*  23 */ {2, {{0, 1, 6}, {1, 1, 7}}},
	/*  24 */ {3, {{0, 0, 0}, {1, 0, 2}, {0, 1, 4}}},
	/*  25 */ {3, {{1, 0, 2}, {0, 1, 4}, {0, 0, 6}}},
	/*  26 */ {3, {{0, 0, 0}, {0, 1, 4}, {0, 0, 6}}},
	/*  27 */ {3, {{0, 0, 0}, {1, 0, 2}, {0, 0, 6}}},
	/*  28 */ {4, {{0, 0, 0}, {1, 0, 2}, {0, 1, 4}, {0, 0, 6}}},
	/*  29 */ {3, {{2, 0, 1}, {2, 2, 3}, {1, 1, 5}}},
	/*  30 */ {3, {{1, 1, 7}, {1, 1, 5}, {2, 2, 3}}},
	/*  31 */ {3, {{2, 0, 1}, {1, 1, 7}, {1, 1, 5}}},
	/*  32 */ {3, {{1, 1, 7}, {2, 0, 1}, {2, 2, 3}}},
	/*  33 */ {4, {{1, 1, 7}, {1, 1, 5}, {2, 0, 1}, {2, 2, 3}}},
	/*  34 */ {3, {{3, 0, 1}, {3, 2, 2}, {0, 2, 6}}},
	/*  35 */ {2, {{3, 0, 1}, {1, 2, 5}}},
	/*  36 */ {2, {{3, 0, 1}, {1, 2, 5}}},
	/*  37 */ {2, {{3, 0, 1}, {1, 2, 5}}},
	/*  38 */ {2, {{3, 0, 1}, {1, 2, 5}}},
	/*  39 */ {2, {{2, 0, 1}, {1, 1, 5}}},
	/*  40 */ {2, {{1, 0, 1}, {1, 0, 5}}},
	/*  41 */ {2, {{1, 0, 1}, {1, 0, 5}}},
	/*  42 */ {1, {{1, 2, 5}}},
	/*  43 */ {1, {{1, 1, 5}}},
	/*  44 */ {1, {{1, 1, 5}}},
	/*  45 */ {1, {{3, 0, 1}}},
	/*  46 */ {1, {{2, 0, 1}}},
	/*  47 */ {1, {{2, 0, 1}}},
	/*  48 */ {2, {{4, 0, 1}, {1, 1, 5}}},
	/*  49 */ {2, {{2, 0, 1}, {1, 3, 5}}},
	/*  50 */ {0, {}},
	/*  51 */ {2, {{0, 0, 6}, {3, 0, 2}}},
	/*  52 */ {2, {{0, 0, 6}, {3, 0, 2}}},
	/*  53 */ {2, {{0, 0, 6}, {3, 0, 2}}},
	/*  54 */ {2, {{0, 0, 6}, {3, 0, 2}}},
	/*  55 */ {2, {{0, 0, 6}, {2, 0, 2}}},
	/*  56 */ {2, {{0, 0, 6}, {1, 0, 2}}},
	/*  57 */ {2, {{0, 0, 6}, {0, 0, 2}}},
	/*  58 */ {2, {{0, 0, 6}, {0, 0, 2}}},
	/*  59 */ {1, {{0, 0, 6}}},
	/*  60 */ {1, {{0, 0, 6}}},
	/*  61 */ {1, {{0, 1, 6}}},
	/*  62 */ {1, {{2, 0, 2}}},
	/*  63 */ {1, {{1, 0, 2}}},
	/*  64 */ {1, {{1, 0, 2}}},
	/*  65 */ {2, {{0, 0, 6}, {3, 1, 2}}},
	/*  66 */ {2, {{0, 1, 6}, {3, 0, 2}}},
	/*  67 */ {0, {}},
	/*  68 */ {2, {{1, 1, 7}, {3, 3, 3}}},
	/*  69 */ {2, {{1, 1, 7}, {3, 3, 3}}},
	/*  70 */ {2, {{1, 1, 7}, {3, 3, 3}}},
	/*  71 */ {2, {{1, 1, 7}, {3, 3, 3}}},
	/*  72 */ {2, {{1, 1, 7}, {2, 2, 3}}},
	/*  73 */ {2, {{1, 1, 7}, {1, 1, 3}}},
	/*  74 */ {2, {{1, 1, 7}, {1, 1, 3}}},
	/*  75 */ {1, {{1, 1, 7}}},
	/*  76 */ {1, {{1, 1, 7}}},
	/*  77 */ {1, {{1, 1, 7}}},
	/*  78 */ {1, {{3, 3, 3}}},
	/*  79 */ {1, {{1, 2, 3}}},
	/*  80 */ {1, {{2, 2, 3}}},
	/*  81 */ {2, {{1, 1, 7}, {4, 2, 3}}},
	/*  82 */ {2, {{1, 1, 7}, {2, 4, 3}}},
	/*  83 */ {0, {}},
	/*  84 */ {2, {{0, 0, 0}, {0, 3, 4}}},
	/*  85 */ {2, {{0, 0, 0}, {0, 3, 4}}},
	/*  86 */ {2, {{0, 0, 0}, {0, 3, 4}}},
	/*  87 */ {2, {{0, 0, 0}, {0, 3, 4}}},
	/*  88 */ {2, {{0, 0, 0}, {0, 2, 4}}},
	/*  89 */ {2, {{0, 0, 0}, {0, 1, 4}}},
	/*  90 */ {2, {{0, 0, 0}, {0, 0, 4}}},
	/*  91 */ {2, {{0, 0, 0}, {0, 0, 4}}},
	/*  92 */ {1, {{0, 3, 4}}},
	/*  93 */ {1, {{0, 2, 4}}},
	/*  94 */ {1, {{0, 2, 4}}},
	/*  95 */ {1, {{0, 0, 0}}},
	/*  96 */ {1, {{0, 0, 0}}},
	/*  97 */ {1, {{0, 0, 0}}},
	/*  98 */ {2, {{1, 0, 0}, {0, 3, 4}}},
	/*  99 */ {2, {{0, 0, 0}, {1, 3, 4}}},
	/* 100 */ {0, {}},
	/* 101 */ {2, {{0, 0, 6}, {0, 0, 2}}},
	/* 102 */ {2, {{0, 0, 6}, {0, 0, 2}}},
	/* 103 */ {2, {{0, 0, 0}, {0, 0, 4}}},
	/* 104 */ {2, {{0, 0, 0}, {0, 0, 4}}},
	/* 105 */ {2, {{0, 0, 6}, {0, 0, 2}}},
	/* 106 */ {2, {{0, 0, 6}, {0, 0, 2}}},
	/* 107 */ {2, {{0, 0, 0}, {0, 0, 4}}},
	/* 108 */ {2, {{0, 0, 0}, {0, 0, 4}}},
};

constexpr std::uint64_t Cell_Key(int x, int y) noexcept
{
	return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(y)) << 32) | static_cast<std::uint32_t>(x);
}

constexpr unsigned Side_Bit(int side) noexcept {return 1u << side;}
constexpr int Opposite_Side(int side) noexcept {return side ^ 2;}
constexpr bool Side_Along_X(int side) noexcept {return (side & 1) != 0;}

constexpr Place Step_Side(Place p, int side, int dist = 1) noexcept
{
	constexpr int DX[4] = {0, 1, 0, -1};
	constexpr int DY[4] = {-1, 0, 1, 0};
	return {p.X + DX[side] * dist, p.Y + DY[side] * dist};
}

constexpr int High_Side_Of_Ramp(int ramp) noexcept
{
	return (ramp >= RAMP_WEST && ramp <= RAMP_SOUTH) ? (ramp & 3) : -1;
}

constexpr int Level_At_Side(int height, int ramp, int side) noexcept
{
	return height + (High_Side_Of_Ramp(ramp) == side ? 1 : 0);
}

constexpr int Facing_Of_Side(int side) noexcept {return side * 2;}

constexpr int Side_Of_Facing(int facing) noexcept
{
	return (facing >= 0 && facing < 8 && (facing & 1) == 0) ? (facing / 2) : -1;
}

constexpr bool In_Set(TileSet const * set, int tile) noexcept
{
	return set != nullptr && set->First >= 0 && set->Count > 0 && tile >= set->First && tile < set->First + set->Count;
}

// Finds a paved road slope set by shape when [General] omits PavedRoadSlopes (as SNOW.INI does).
TileSet const * Find_Paved_Slopes_By_Shape(Book const & book)
{
	for (TileSet const & set : book.Sets) {
		if (!set.Placeable || set.Count < 4 || set.First < 0) continue;
		bool ok = true;
		for (int i = 0; i < 4 && ok; ++i) {
			TileShape const & sh = book.Shape(set.First + i);
			bool const along_x = (i == 0 || i == 2);
			int const want_w = along_x ? 1 : 3;
			int const want_h = along_x ? 3 : 1;
			if (sh.Width != want_w || sh.Height != want_h || static_cast<int>(sh.Subs.size()) != 3) {
				ok = false;
				break;
			}
			for (SubShape const & sub : sh.Subs) {
				if (!sub.Present || sub.Kind != Ground::ROAD || sub.Ramp != i + 1) {
					ok = false;
					break;
				}
			}
		}
		if (ok) return &set;
	}
	return nullptr;
}

struct RoadSets {
	TileSet const * Clear = nullptr;
	TileSet const * RampBase = nullptr;
	TileSet const * Paved = nullptr;
	TileSet const * PavedEnds = nullptr;
	TileSet const * PavedSlopes = nullptr;
	TileSet const * DirtCurve = nullptr;
	TileSet const * DirtJunc = nullptr;
	TileSet const * DirtStraight = nullptr;
	TileSet const * DirtSlopes = nullptr;
	TileSet const * Wide = nullptr;
	TileSet const * Narrow = nullptr;
	TileSet const * Footpath = nullptr;
	TileSet const * Walk[5] = {};

	TileSet const * Rough = nullptr;
	TileSet const * RoughLat = nullptr;
	TileSet const * Green = nullptr;
	TileSet const * GreenLat = nullptr;
	TileSet const * Sand = nullptr;
	TileSet const * SandLat = nullptr;
	TileSet const * Pave = nullptr;
	TileSet const * MiscPave = nullptr;
	TileSet const * PaveLat = nullptr;

	TileSet const * Bridge = nullptr;
	TileSet const * TrainBridge = nullptr;
	TileSet const * NarrowBridge = nullptr;
	TileSet const * Suspension = nullptr;
	TileSet const * SmallBridge = nullptr;
	TileSet const * Tunnels = nullptr;
	TileSet const * DirtTunnels = nullptr;
	TileSet const * DirtTrackTunnels = nullptr;
	TileSet const * LitRoadTunnels = nullptr;
	TileSet const * RockRoadTunnels = nullptr;
	TileSet const * HalfCliff = nullptr;
	TileSet const * HalfCliffRamps = nullptr;

	int ClearTile = 0;

	static RoadSets From(Book const & book)
	{
		RoadSets s;
		s.Clear = book.Set("ClearTile");
		s.ClearTile = (s.Clear != nullptr && s.Clear->First >= 0) ? s.Clear->First : 0;
		s.RampBase = book.Set("RampBase");
		s.Paved = book.Set("PavedRoads");
		s.PavedEnds = book.Set("PavedRoadEnds");
		s.PavedSlopes = book.Set("PavedRoadSlopes");
		if (s.PavedSlopes == nullptr) s.PavedSlopes = Find_Paved_Slopes_By_Shape(book);
		s.DirtCurve = book.Set("DirtRoadCurve");
		s.DirtJunc = book.Set("DirtRoadJunction");
		s.DirtStraight = book.Set("DirtRoadStraight");
		s.DirtSlopes = book.Set("DirtRoadSlopes");
		s.Wide = book.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_WIDE_ROADS].Set);
		s.Narrow = book.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_NARROW_ROADS].Set);
		s.Footpath = book.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_FOOTPATHS].Set);
		for (int i = 0; i < 5; ++i) {
			s.Walk[i] = book.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_PATH_CLEAR + i].Set);
		}

		s.Rough = book.Set("RoughTile");
		s.RoughLat = book.Set("ClearToRoughLat");
		s.Green = book.Set("GreenTile");
		s.GreenLat = book.Set("ClearToGreenLat");
		s.Sand = book.Set("SandTile");
		s.SandLat = book.Set("ClearToSandLat");
		s.Pave = book.Set("PaveTile");
		s.MiscPave = book.Set("MiscPaveTile");
		s.PaveLat = book.Set("ClearToPaveLat");

		s.Bridge = book.Set("BridgeSet");
		s.TrainBridge = book.Set("TrainBridgeSet");
		s.NarrowBridge = book.Set("NarrowBridgeSet");
		if (s.NarrowBridge == nullptr) s.NarrowBridge = book.Set(102);
		s.Suspension = book.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SUSPENSION_BRIDGES].Set);
		s.SmallBridge = book.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SMALL_BRIDGES].Set);
		s.Tunnels = book.Set("Tunnels");
		s.DirtTunnels = book.Set("DirtTunnels");
		s.DirtTrackTunnels = book.Set("DirtTrackTunnels");
		s.LitRoadTunnels = book.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_LIT_ROAD_TUNNELS].Set);
		s.RockRoadTunnels = book.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_ROCK_ROAD_TUNNELS].Set);
		s.HalfCliff = book.Set(HalfCliff::CLIFF_SET);
		s.HalfCliffRamps = book.Set(HalfCliff::RAMP_SET);
		return s;
	}

	bool Has_Paved(Book const & book) const
	{
		return Paved != nullptr && Paved->Placeable && Paved->Count >= 9
			&& book.Shape(Paved->First).Exists() && book.Shape(Paved->First + 1).Exists();
	}

	bool Has_Dirt(Book const & book) const
	{
		return DirtCurve != nullptr && DirtCurve->Placeable && DirtCurve->Count >= DIRT_CURVE_COUNT
			&& DirtJunc != nullptr && DirtJunc->Placeable && DirtJunc->Count >= DIRT_JUNC_COUNT
			&& DirtStraight != nullptr && DirtStraight->Placeable && DirtStraight->Count >= DIRT_STRAIGHT_COUNT
			&& book.Shape(DirtStraight->First + 22).Exists() && book.Shape(DirtStraight->First + 55).Exists();
	}

	bool Has_Wide(Book const & book) const
	{
		return Wide != nullptr && Wide->Placeable && Wide->Count >= RMGRoads::MEETS && book.Shape(Wide->First).Exists();
	}

	bool Has_Narrow(Book const & book) const
	{
		return Narrow != nullptr && Narrow->Placeable && Narrow->Count >= RMGRoads::MEETS && book.Shape(Narrow->First).Exists();
	}

	bool Has_Footpath(Book const & book) const
	{
		return Footpath != nullptr && Footpath->Placeable && Footpath->Count >= RMGRoads::PATH_PIECES && book.Shape(Footpath->First).Exists();
	}

	bool Has_Walkpath(Book const & book) const
	{
		return Walk[0] != nullptr && Walk[0]->Placeable && Walk[0]->Count >= HalfCliff::PATH_PIECES && book.Shape(Walk[0]->First).Exists();
	}

	bool Has_Kind(Book const & book, int kind) const
	{
		switch (kind) {
		case KIND_PAVED: return Has_Paved(book);
		case KIND_DIRT: return Has_Dirt(book);
		case KIND_WIDE: return Has_Wide(book);
		case KIND_NARROW: return Has_Narrow(book);
		case KIND_FOOTPATH: return Has_Footpath(book);
		case KIND_WALKPATH: return Has_Walkpath(book);
		default: return false;
		}
	}
};

int Dirt_Tile_Id(RoadSets const & s, int idx) noexcept
{
	if (idx < 0 || idx >= DIRT_TOTAL) return -1;
	if (idx < DIRT_CURVE_COUNT) return (s.DirtCurve && idx < s.DirtCurve->Count) ? (s.DirtCurve->First + idx) : -1;
	idx -= DIRT_CURVE_COUNT;
	if (idx < DIRT_JUNC_COUNT) return (s.DirtJunc && idx < s.DirtJunc->Count) ? (s.DirtJunc->First + idx) : -1;
	idx -= DIRT_JUNC_COUNT;
	if (idx < DIRT_STRAIGHT_COUNT) return (s.DirtStraight && idx < s.DirtStraight->Count) ? (s.DirtStraight->First + idx) : -1;
	idx -= DIRT_STRAIGHT_COUNT;
	return (s.DirtSlopes && s.DirtSlopes->Placeable && idx < s.DirtSlopes->Count) ? (s.DirtSlopes->First + idx) : -1;
}

int Dirt_Index_Of(RoadSets const & s, int tile) noexcept
{
	if (In_Set(s.DirtCurve, tile)) {
		int const off = tile - s.DirtCurve->First;
		return off < DIRT_CURVE_COUNT ? off : -1;
	}
	if (In_Set(s.DirtJunc, tile)) {
		int const off = tile - s.DirtJunc->First;
		return off < DIRT_JUNC_COUNT ? (DIRT_CURVE_COUNT + off) : -1;
	}
	if (In_Set(s.DirtStraight, tile)) {
		int const off = tile - s.DirtStraight->First;
		return off < DIRT_STRAIGHT_COUNT ? (DIRT_CURVE_COUNT + DIRT_JUNC_COUNT + off) : -1;
	}
	if (In_Set(s.DirtSlopes, tile)) {
		int const off = tile - s.DirtSlopes->First;
		return off < DIRT_SLOPES_COUNT ? (DIRT_FLAT_TOTAL + off) : -1;
	}
	return -1;
}

int Paved_Slope_Tile(Book const & book, RoadSets const & s, int ramp)
{
	if (s.PavedSlopes == nullptr || !s.PavedSlopes->Placeable || ramp < RAMP_WEST || ramp > RAMP_SOUTH) return -1;
	bool const along_x = (ramp == RAMP_WEST || ramp == RAMP_EAST);
	int const want_w = along_x ? 1 : 3;
	int const want_h = along_x ? 3 : 1;
	for (int i = 0; i < s.PavedSlopes->Count; ++i) {
		int const tid = s.PavedSlopes->First + i;
		TileShape const & sh = book.Shape(tid);
		if (sh.Width == want_w && sh.Height == want_h && !sh.Subs.empty() && sh.Subs[0].Present && sh.Subs[0].Ramp == ramp) {
			return tid;
		}
	}
	return -1;
}

int Dirt_Slope_Tile(Book const & book, RoadSets const & s, int ramp)
{
	if (s.DirtSlopes == nullptr || !s.DirtSlopes->Placeable || ramp < RAMP_WEST || ramp > RAMP_SOUTH) return -1;
	bool const along_x = (ramp == RAMP_WEST || ramp == RAMP_EAST);
	int const want_w = along_x ? 1 : 2;
	int const want_h = along_x ? 2 : 1;
	for (int i = 0; i < s.DirtSlopes->Count; ++i) {
		int const tid = s.DirtSlopes->First + i;
		TileShape const & sh = book.Shape(tid);
		if (sh.Width == want_w && sh.Height == want_h && !sh.Subs.empty() && sh.Subs[0].Present && sh.Subs[0].Ramp == ramp) {
			return tid;
		}
	}
	return -1;
}

struct CellInfo {
	bool InBounds = false;
	int Tile = MapLand::TILE_NONE;
	int SubTile = 0;
	int Height = 0;
	int Overlay = MapLand::OVERLAY_NONE;
	int OriginX = 0;
	int OriginY = 0;
	int Width = 1;
	int HeightCells = 1;
	SubShape Sub{};
};

CellInfo Read_Cell(Land const & land, Book const & book, int x, int y)
{
	CellInfo out;
	MapLand::Cell const * c = land.Get(x, y);
	if (c == nullptr) return out;
	out.InBounds = true;
	out.OriginX = x;
	out.OriginY = y;
	out.Sub.Present = true;
	out.Sub.Kind = Ground::CLEAR;
	if (!c->Present) return out;
	out.Tile = c->Tile;
	out.SubTile = c->SubTile;
	out.Height = c->Height;
	out.Overlay = c->Overlay;
	if (c->Tile == MapLand::TILE_NONE) return out;
	TileShape const & sh = book.Shape(c->Tile);
	if (!sh.Exists() || c->SubTile >= sh.Subs.size()) return out;
	out.Width = sh.Width;
	out.HeightCells = sh.Height;
	out.OriginX = x - (c->SubTile % sh.Width);
	out.OriginY = y - (c->SubTile / sh.Width);
	if (sh.Subs[c->SubTile].Present) out.Sub = sh.Subs[c->SubTile];
	return out;
}

bool Is_High_Bridge_Overlay(int ov) noexcept
{
	return ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2
		|| ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2
		|| ov == OVERLAY_HIGHBRIDGE_TWO_EW || ov == OVERLAY_HIGHBRIDGE_TWO_NS
		|| ov == OVERLAY_HIGHBRIDGE_TRUSS_EW || ov == OVERLAY_HIGHBRIDGE_TRUSS_NS;
}

bool Is_ElevRail_Deck_Overlay(int ov) noexcept
{
	return ov == OVERLAY_ELEVRAIL_HALF || ov == OVERLAY_ELEVRAIL_MAX;
}

bool Is_ElevRail_Ramp_Overlay(int ov) noexcept
{
	return ov == OVERLAY_ELEVRAIL_RAMP;
}

bool Is_Any_Bridge_Overlay(int ov) noexcept
{
	if (ov == MapLand::OVERLAY_NONE) return false;
	return Is_High_Bridge_Overlay(ov) || Overlay_Is_Any_Low_Bridge(static_cast<OverlayType>(ov));
}

bool Is_Bridge_Structure_Tile(RoadSets const & s, int tile) noexcept
{
	if (In_Set(s.Bridge, tile) || In_Set(s.TrainBridge, tile) || In_Set(s.Suspension, tile) || In_Set(s.SmallBridge, tile)) {
		return true;
	}
	if (In_Set(s.NarrowBridge, tile)) {
		int const off = tile - s.NarrowBridge->First;
		// Offsets 6..11 and 18..23 are flat road approach tiles, not bridge anchors or piers.
		bool const road_app = (off >= 6 && off < 12) || (off >= 18 && off < 24);
		return !road_app;
	}
	return false;
}

// Returns 0..3 (TunnelSet::OPEN_WEST/NORTH/EAST/SOUTH) if tile is a road tunnel mouth, else -1.
int Road_Tunnel_Mouth_Floor(Book const & book, RoadSets const & s, int tile)
{
	auto check = [&](TileSet const * set) -> int {
		if (!In_Set(set, tile)) return -1;
		int const off = tile - set->First;
		if (off < 0 || off >= TunnelSet::FLOORS) return -1;
		TileShape const & sh = book.Shape(tile);
		if (!sh.Exists()) return -1;
		bool has_tun = false;
		for (SubShape const & sub : sh.Subs) {
			if (!sub.Present) continue;
			if (sub.Kind == Ground::RAIL) return -1;
			if (sub.Kind == Ground::TUNNEL) has_tun = true;
		}
		return has_tun ? off : -1;
	};
	if (int f = check(s.Tunnels); f >= 0) return f;
	if (int f = check(s.DirtTunnels); f >= 0) return f;
	if (int f = check(s.DirtTrackTunnels); f >= 0) return f;
	if (int f = check(s.LitRoadTunnels); f >= 0) return f;
	if (int f = check(s.RockRoadTunnels); f >= 0) return f;
	return -1;
}

constexpr int Side_Of_Tunnel_Floor(int floor) noexcept
{
	// TunnelSet::OPEN_WEST=0 -> WEST(3), OPEN_NORTH=1 -> NORTH(0), OPEN_EAST=2 -> EAST(1), OPEN_SOUTH=3 -> SOUTH(2).
	constexpr int SIDES_MAP[4] = {WEST, NORTH, EAST, SOUTH};
	return (floor >= 0 && floor < 4) ? SIDES_MAP[floor] : -1;
}

bool Is_Any_Tunnel_Tile(Book const & book, RoadSets const & s, int tile)
{
	if (Road_Tunnel_Mouth_Floor(book, s, tile) >= 0) return true;
	TileShape const & sh = book.Shape(tile);
	for (SubShape const & sub : sh.Subs) {
		if (sub.Present && sub.Kind == Ground::TUNNEL) return true;
	}
	return false;
}

// Which rim sides of a paved tile carry ROAD cells (derived from TileShape).
unsigned Paved_Shape_Rim_Mask(TileShape const & sh)
{
	if (!sh.Exists()) return 0;
	unsigned mask = 0;
	auto row_road = [&](int y) {
		int cnt = 0;
		for (int x = 0; x < sh.Width; ++x) {
			SubShape const * sub = sh.At(x, y);
			if (sub && sub->Present && sub->Kind == Ground::ROAD) cnt++;
		}
		return cnt >= 3;
	};
	auto col_road = [&](int x) {
		int cnt = 0;
		for (int y = 0; y < sh.Height; ++y) {
			SubShape const * sub = sh.At(x, y);
			if (sub && sub->Present && sub->Kind == Ground::ROAD) cnt++;
		}
		return cnt >= 3;
	};
	if (row_road(0)) mask |= Side_Bit(NORTH);
	if (col_road(sh.Width - 1)) mask |= Side_Bit(EAST);
	if (row_road(sh.Height - 1)) mask |= Side_Bit(SOUTH);
	if (col_road(0)) mask |= Side_Bit(WEST);
	return mask;
}

struct RoadPiece {
	int Kind = KIND_NONE;
	int Tile = MapLand::TILE_NONE;
	int OriginX = 0;
	int OriginY = 0;
	int Width = 0;
	int Height = 0;
	int Piece = -1;
	int WalkSetIdx = -1;		// 0..4 for WalkPath sets 200..204
	int DirtIdx = -1;			// 0..108 for DirtRoad
	unsigned Open = 0;			// 4-bit cardinal mask N=1,E=2,S=4,W=8
	bool IsSlope = false;
	bool IsEnd = false;
	bool IsBridgeRoad = false;
	int HighSide = -1;
};

RoadPiece Inspect_Road_Basic(Land const & land, Book const & book, RoadSets const & s, int x, int y)
{
	RoadPiece rp;
	CellInfo const ci = Read_Cell(land, book, x, y);
	if (!ci.InBounds || ci.Tile == MapLand::TILE_NONE) return rp;
	rp.Tile = ci.Tile;
	rp.OriginX = ci.OriginX;
	rp.OriginY = ci.OriginY;
	rp.Width = ci.Width;
	rp.Height = ci.HeightCells;

	// Paved Roads (Set 20), Ends (36/38), Slopes (47/44).
	if (In_Set(s.Paved, ci.Tile)) {
		int const off = ci.Tile - s.Paved->First;
		rp.Kind = KIND_PAVED;
		rp.Piece = off;
		if (off == 0) rp.Open = Side_Bit(EAST) | Side_Bit(WEST);
		else if (off == 1) rp.Open = Side_Bit(NORTH) | Side_Bit(SOUTH);
		else if (off == 2 || off == 3 || off == 4) rp.Open = RMGRoads::ALL_SIDES;
		else if (off == 5) rp.Open = Side_Bit(EAST) | Side_Bit(SOUTH) | Side_Bit(WEST);
		else if (off == 6) rp.Open = Side_Bit(NORTH) | Side_Bit(SOUTH) | Side_Bit(WEST);
		else if (off == 7) rp.Open = Side_Bit(NORTH) | Side_Bit(EAST) | Side_Bit(WEST);
		else if (off == 8) rp.Open = Side_Bit(NORTH) | Side_Bit(EAST) | Side_Bit(SOUTH);
		else if (off == 9) {rp.Open = Side_Bit(EAST); rp.IsEnd = true;}
		else if (off == 10) {rp.Open = Side_Bit(WEST); rp.IsEnd = true;}
		else if (off == 11) rp.Open = Side_Bit(EAST) | Side_Bit(WEST);
		else if (off == 12) {rp.Open = Side_Bit(NORTH); rp.IsEnd = true;}
		else if (off == 13) {rp.Open = Side_Bit(SOUTH); rp.IsEnd = true;}
		else if (off == 14) rp.Open = Side_Bit(NORTH) | Side_Bit(SOUTH);
		else if (off >= 15 && off <= 17) rp.Open = Side_Bit(EAST) | Side_Bit(WEST);
		else if (off >= 18 && off <= 20) rp.Open = Side_Bit(NORTH) | Side_Bit(SOUTH);
		else rp.Open = Paved_Shape_Rim_Mask(book.Shape(ci.Tile));
		return rp;
	}
	if (In_Set(s.PavedEnds, ci.Tile)) {
		int const off = ci.Tile - s.PavedEnds->First;
		constexpr unsigned END_OPEN[4] = {Side_Bit(WEST), Side_Bit(SOUTH), Side_Bit(EAST), Side_Bit(NORTH)};
		rp.Kind = KIND_PAVED;
		rp.Piece = 100 + off;
		rp.Open = off < 4 ? END_OPEN[off] : 0;
		rp.IsEnd = true;
		return rp;
	}
	if (In_Set(s.PavedSlopes, ci.Tile)) {
		rp.Kind = KIND_PAVED;
		rp.Piece = 200 + (ci.Tile - s.PavedSlopes->First);
		rp.IsSlope = true;
		rp.HighSide = High_Side_Of_Ramp(ci.Sub.Ramp);
		if (rp.HighSide >= 0) rp.Open = Side_Bit(rp.HighSide) | Side_Bit(Opposite_Side(rp.HighSide));
		return rp;
	}

	// Dirt Roads (Curve/Junction/Straight/Slopes).
	if (int const didx = Dirt_Index_Of(s, ci.Tile); didx >= 0) {
		rp.Kind = KIND_DIRT;
		rp.Piece = didx;
		rp.DirtIdx = didx;
		rp.IsSlope = didx >= DIRT_FLAT_TOTAL;
		rp.HighSide = High_Side_Of_Ramp(ci.Sub.Ramp);
		DirtPieceDef const & def = DIRT_DEFS[didx];
		rp.IsEnd = (def.Count == 1);
		for (int k = 0; k < def.Count; ++k) {
			int const sd = Side_Of_Facing(def.Links[k].Facing);
			if (sd >= 0) rp.Open |= Side_Bit(sd);
		}
		return rp;
	}

	// Wide (103), Narrow (104), Footpath (105).
	auto check_rmg = [&](TileSet const * set, int kind, int max_pieces) -> bool {
		if (!In_Set(set, ci.Tile)) return false;
		int const off = ci.Tile - set->First;
		if (off < 0 || off >= max_pieces) return false;
		rp.Kind = kind;
		rp.Piece = off;
		rp.Open = RMGRoads::Open_Sides(off);
		rp.IsSlope = RMGRoads::Is_Slope(off);
		rp.HighSide = rp.IsSlope ? RMGRoads::Side_Of(off) : -1;
		rp.IsEnd = (off >= 11 && off <= 14);
		return true;
	};
	if (check_rmg(s.Wide, KIND_WIDE, RMGRoads::MEETS)) return rp;
	if (check_rmg(s.Narrow, KIND_NARROW, RMGRoads::MEETS)) return rp;
	if (check_rmg(s.Footpath, KIND_FOOTPATH, RMGRoads::PATH_PIECES)) return rp;

	// NarrowBridge approach roads (Set 102 tiles 6..11 -> Wide, 18..23 -> Narrow).
	if (In_Set(s.NarrowBridge, ci.Tile)) {
		constexpr int AT_BRIDGES[6] = {0, 12, 14, 1, 13, 11};
		int const off = ci.Tile - s.NarrowBridge->First;
		if ((off >= 6 && off < 12) || (off >= 18 && off < 24)) {
			rp.Kind = off < 12 ? KIND_WIDE : KIND_NARROW;
			rp.Piece = AT_BRIDGES[off % 12 - 6];
			rp.Open = RMGRoads::Open_Sides(rp.Piece);
			rp.IsEnd = (rp.Piece >= 11 && rp.Piece <= 14);
			rp.IsBridgeRoad = true;
			return rp;
		}
	}

	// Walk Paths (Sets 200..204).
	for (int wi = 0; wi < 5; ++wi) {
		if (In_Set(s.Walk[wi], ci.Tile)) {
			int const off = ci.Tile - s.Walk[wi]->First;
			if (off >= 0 && off < HalfCliff::PATH_PIECES) {
				rp.Kind = KIND_WALKPATH;
				rp.Piece = off;
				rp.WalkSetIdx = wi;
				rp.Open = RMGPaths::PIECE_DEFS[off].Open;
				rp.IsSlope = (RMGPaths::PIECE_DEFS[off].Kind == 3);
				rp.HighSide = rp.IsSlope ? RMGPaths::PIECE_DEFS[off].Toward : -1;
				rp.IsEnd = (RMGPaths::PIECE_DEFS[off].Kind == 2 || RMGPaths::PIECE_DEFS[off].Kind == 5 || RMGPaths::PIECE_DEFS[off].Kind == 8);
				return rp;
			}
		}
	}

	return rp;
}

// Describes a road-facing port on a bridge head or tunnel mouth (where a road meets it cleanly).
struct StructurePort {
	bool Valid = false;
	int Side = NORTH;			// Side of the structure that opens to the road (e.g. WEST for BR0).
	int Lanes = 1;				// 1, 2, or 3 cells across.
	Place FirstOutside{};		// Top-left cell immediately outside the structure's open port.
	int Height = 0;
};

// Finds the road-facing port of a bridge head or tunnel mouth occupying (x, y).
StructurePort Find_Structure_Port(Land const & land, Book const & book, RoadSets const & s, int x, int y)
{
	StructurePort port;
	CellInfo const ci = Read_Cell(land, book, x, y);
	if (!ci.InBounds) return port;

	// Low bridge overlay.
	if (ci.Overlay != MapLand::OVERLAY_NONE && Overlay_Is_Any_Low_Bridge(static_cast<OverlayType>(ci.Overlay))) {
		OverlayType const ov = static_cast<OverlayType>(ci.Overlay);
		LowBridgeFamily const fam = Low_Bridge_Family(ov);
		bool const ew = Low_Bridge_Is_EW(ov);
		if (!ew && !Low_Bridge_Is_NS(ov)) return port;
		int const lanes = fam == LowBridgeFamily::Single ? 1 : (fam == LowBridgeFamily::Narrow ? 2 : 3);
		// Walk along the span to find the lane-0 coordinate.
		auto probe = [&](int px, int py, unsigned char & data) -> OverlayType {
			MapLand::Cell const * c = land.Get(px, py);
			if (!c || !c->Present) return OVERLAY_NONE;
			data = c->OverlayData;
			return static_cast<OverlayType>(c->Overlay);
		};
		LowBridge::Coord const anc = LowBridge::Anchor_Cell(x, y, fam, ew, probe);
		int const base_lat = ew ? (fam == LowBridgeFamily::Wide ? anc.Y - 1 : anc.Y)
			: (fam == LowBridgeFamily::Wide ? anc.X - 1 : anc.X);
		// Check which end of the low bridge (x,y) sits on.
		int const step_x = ew ? 1 : 0;
		int const step_y = ew ? 0 : 1;
		auto same_span = [&](int px, int py) {
			MapLand::Cell const * c = land.Get(px, py);
			return c && c->Present && LowBridge::Same_Span_Overlay(static_cast<OverlayType>(c->Overlay), fam, ew);
		};
		bool const open_neg = !same_span(x - step_x, y - step_y);
		bool const open_pos = !same_span(x + step_x, y + step_y);
		if (open_neg || open_pos) {
			port.Valid = true;
			port.Lanes = lanes;
			port.Height = ci.Height;
			if (open_neg) {
				port.Side = ew ? WEST : NORTH;
				port.FirstOutside = ew ? Place{x - 1, base_lat} : Place{base_lat, y - 1};
			} else {
				port.Side = ew ? EAST : SOUTH;
				port.FirstOutside = ew ? Place{x + 1, base_lat} : Place{base_lat, y + 1};
			}
		}
		return port;
	}

	if (ci.Tile == MapLand::TILE_NONE) return port;
	TileShape const & sh = book.Shape(ci.Tile);
	if (!sh.Exists()) return port;

	// Stock 3-lane high road bridge heads (BridgeSet 0..5).
	if (In_Set(s.Bridge, ci.Tile)) {
		int const off = ci.Tile - s.Bridge->First;
		if (off == 0 || off == 1) {
			port.Valid = true; port.Side = WEST; port.Lanes = 3;
			port.FirstOutside = {ci.OriginX - 1, ci.OriginY + 1};
			port.Height = Read_Cell(land, book, ci.OriginX, ci.OriginY + 1).Height;
		} else if (off == 2) {
			port.Valid = true; port.Side = EAST; port.Lanes = 3;
			port.FirstOutside = {ci.OriginX + sh.Width, ci.OriginY + 1};
			port.Height = Read_Cell(land, book, ci.OriginX + sh.Width - 1, ci.OriginY + 1).Height;
		} else if (off == 3 || off == 4) {
			port.Valid = true; port.Side = NORTH; port.Lanes = 3;
			port.FirstOutside = {ci.OriginX + 1, ci.OriginY - 1};
			port.Height = Read_Cell(land, book, ci.OriginX + 1, ci.OriginY).Height;
		} else if (off == 5) {
			port.Valid = true; port.Side = SOUTH; port.Lanes = 3;
			port.FirstOutside = {ci.OriginX + 1, ci.OriginY + sh.Height};
			port.Height = Read_Cell(land, book, ci.OriginX + 1, ci.OriginY + sh.Height - 1).Height;
		}
		return port;
	}

	// Narrow Elevated Road Bridges (Set 102: 0..5 two-lane, 12..17 one-lane) and Suspension Bridges (Set 180: 0..5 two-lane).
	auto check_narrow_head = [&](TileSet const * set, bool has_one_lane) -> bool {
		if (!In_Set(set, ci.Tile)) return false;
		int const off = ci.Tile - set->First;
		int lanes = 0, piece = -1;
		if (off >= 0 && off < 6) {lanes = 2; piece = off;}
		else if (has_one_lane && off >= 12 && off < 18) {lanes = 1; piece = off - 12;}
		else return false;
		if (piece == 0) {
			port.Valid = true; port.Side = WEST; port.Lanes = lanes;
			port.FirstOutside = {ci.OriginX - 1, ci.OriginY + 1};
			port.Height = Read_Cell(land, book, ci.OriginX, ci.OriginY + 1).Height;
		} else if (piece == 1) {
			port.Valid = true; port.Side = EAST; port.Lanes = lanes;
			port.FirstOutside = {ci.OriginX + sh.Width, ci.OriginY + 1};
			port.Height = Read_Cell(land, book, ci.OriginX + sh.Width - 1, ci.OriginY + 1).Height;
		} else if (piece == 3) {
			port.Valid = true; port.Side = NORTH; port.Lanes = lanes;
			port.FirstOutside = {ci.OriginX + 1, ci.OriginY - 1};
			port.Height = Read_Cell(land, book, ci.OriginX + 1, ci.OriginY).Height;
		} else if (piece == 4) {
			port.Valid = true; port.Side = SOUTH; port.Lanes = lanes;
			port.FirstOutside = {ci.OriginX + 1, ci.OriginY + sh.Height};
			port.Height = Read_Cell(land, book, ci.OriginX + 1, ci.OriginY + sh.Height - 1).Height;
		}
		return port.Valid;
	};
	if (check_narrow_head(s.NarrowBridge, true)) return port;
	if (check_narrow_head(s.Suspension, false)) return port;

	// Small creek bridges (Set 110: even = EW, odd = NS).
	if (In_Set(s.SmallBridge, ci.Tile)) {
		int const off = ci.Tile - s.SmallBridge->First;
		bool const ew = (off % 2 == 0);
		int const lanes = ew ? sh.Height : sh.Width;
		port.Valid = true;
		port.Lanes = lanes;
		port.Height = ci.Height;
		if (ew) {
			bool const near_w = (x - ci.OriginX) == 0;
			port.Side = near_w ? WEST : EAST;
			port.FirstOutside = {near_w ? ci.OriginX - 1 : ci.OriginX + sh.Width, ci.OriginY};
		} else {
			bool const near_n = (y - ci.OriginY) == 0;
			port.Side = near_n ? NORTH : SOUTH;
			port.FirstOutside = {ci.OriginX, near_n ? ci.OriginY - 1 : ci.OriginY + sh.Height};
		}
		return port;
	}

	// Road tunnel mouths (stock and further sets 115, 116).
	if (int const floor = Road_Tunnel_Mouth_Floor(book, s, ci.Tile); floor >= 0) {
		int const side = Side_Of_Tunnel_Floor(floor);
		int lanes = 0;
		int first_lat = -1;
		int ref_x = ci.OriginX, ref_y = ci.OriginY;
		if (side == WEST || side == EAST) {
			int const col = (side == WEST) ? 0 : (sh.Width - 1);
			for (int dy = 0; dy < sh.Height; ++dy) {
				SubShape const * sub = sh.At(col, dy);
				if (sub && sub->Present && sub->Kind != Ground::ROCK) {
					if (first_lat < 0) {first_lat = ci.OriginY + dy; ref_x = ci.OriginX + col; ref_y = ci.OriginY + dy;}
					lanes++;
				}
			}
			if (lanes > 0) {
				port.Valid = true;
				port.Side = side;
				port.Lanes = lanes;
				port.FirstOutside = {side == WEST ? ci.OriginX - 1 : ci.OriginX + sh.Width, first_lat};
				port.Height = Read_Cell(land, book, ref_x, ref_y).Height;
			}
		} else {
			int const row = (side == NORTH) ? 0 : (sh.Height - 1);
			for (int dx = 0; dx < sh.Width; ++dx) {
				SubShape const * sub = sh.At(dx, row);
				if (sub && sub->Present && sub->Kind != Ground::ROCK) {
					if (first_lat < 0) {first_lat = ci.OriginX + dx; ref_x = ci.OriginX + dx; ref_y = ci.OriginY + row;}
					lanes++;
				}
			}
			if (lanes > 0) {
				port.Valid = true;
				port.Side = side;
				port.Lanes = lanes;
				port.FirstOutside = {first_lat, side == NORTH ? ci.OriginY - 1 : ci.OriginY + sh.Height};
				port.Height = Read_Cell(land, book, ref_x, ref_y).Height;
			}
		}
		return port;
	}

	return port;
}

// True when cell (x, y) sits directly outside a West or North tunnel mouth (exempt from cliff-back rock).
bool Is_Tunnel_Approach_Cell(Land const & land, Book const & book, RoadSets const & s, int x, int y, int height)
{
	constexpr int CHECK_SIDE[2] = {EAST, SOUTH};
	for (int sd : CHECK_SIDE) {
		Place const nb = Step_Side({x, y}, sd);
		StructurePort const sp = Find_Structure_Port(land, book, s, nb.X, nb.Y);
		if (!sp.Valid || sp.Side != Opposite_Side(sd) || sp.Height != height) continue;
		if (Side_Along_X(sp.Side)) {
			if (x == sp.FirstOutside.X && y >= sp.FirstOutside.Y && y < sp.FirstOutside.Y + sp.Lanes) return true;
		} else {
			if (y == sp.FirstOutside.Y && x >= sp.FirstOutside.X && x < sp.FirstOutside.X + sp.Lanes) return true;
		}
	}
	return false;
}

// Matches cell.cpp:1572-1588 and halfcliff.h:685-700.
bool Is_Behind_Cliff(Land const & land, Book const & book, RoadSets const & s, int x, int y, int height, int ramp)
{
	if (ramp != 0) return false;
	if (Is_Tunnel_Approach_Cell(land, book, s, x, y, height)) return false;
	constexpr int FULL_DX[6] = {0, -1, 2, 1, -1, 1};
	constexpr int FULL_DY[6] = {-1, 0, 2, 1, 1, -1};
	for (int i = 0; i < 6; ++i) {
		MapLand::Cell const * nb = land.Get(x + FULL_DX[i], y + FULL_DY[i]);
		if (nb && nb->Present && nb->Height >= height + 4) return true;
	}
	if (s.HalfCliff != nullptr || s.HalfCliffRamps != nullptr) {
		HalfCliff::BackNeighbour nbs[HalfCliff::BACK_NEIGHBOURS];
		for (int i = 0; i < HalfCliff::BACK_NEIGHBOURS; ++i) {
			CellInfo const nb = Read_Cell(land, book, x + HalfCliff::BACK_DX[i], y + HalfCliff::BACK_DY[i]);
			nbs[i].Height = nb.InBounds ? nb.Height : height;
			bool const half_tile = nb.InBounds && (In_Set(s.HalfCliff, nb.Tile) || In_Set(s.HalfCliffRamps, nb.Tile));
			nbs[i].HalfRock = half_tile && nb.Sub.Kind == Ground::ROCK && nb.Height >= height + HalfCliff::LEVELS;
		}
		if (HalfCliff::Back_Row_Closed(height, false, nbs)) return true;
	}
	return false;
}

// Checks whether the cell adjacent on `side` is a joinable external port (bridge head, low bridge,
// tunnel mouth, different road kind, or matching ramp) at matching edge elevation.
bool Has_External_Port(Land const & land, Book const & book, RoadSets const & s,
	int x, int y, int height, int ramp, int side, int my_kind, bool & out_is_vehicle_road)
{
	out_is_vehicle_road = false;
	Place const nb = Step_Side({x, y}, side);
	CellInfo const nci = Read_Cell(land, book, nb.X, nb.Y);
	if (!nci.InBounds) return false;
	int const my_lvl = Level_At_Side(height, ramp, side);
	int const nb_lvl = Level_At_Side(nci.Height, nci.Sub.Ramp, Opposite_Side(side));

	// Bridge head, low bridge, small bridge, or road tunnel mouth.
	StructurePort const sp = Find_Structure_Port(land, book, s, nb.X, nb.Y);
	if (sp.Valid) {
		// Low bridge / small bridge open on both ends along their axis.
		bool side_ok = (sp.Side == Opposite_Side(side));
		if (!side_ok && nci.Overlay != MapLand::OVERLAY_NONE && Overlay_Is_Any_Low_Bridge(static_cast<OverlayType>(nci.Overlay))) {
			bool const ew = Low_Bridge_Is_EW(static_cast<OverlayType>(nci.Overlay));
			side_ok = (ew == Side_Along_X(side));
		}
		if (!side_ok && In_Set(s.SmallBridge, nci.Tile)) {
			bool const ew = ((nci.Tile - s.SmallBridge->First) % 2 == 0);
			side_ok = (ew == Side_Along_X(side));
		}
		if (side_ok && sp.Height == my_lvl) {
			if (Side_Along_X(side)) {
				if (y >= sp.FirstOutside.Y && y < sp.FirstOutside.Y + sp.Lanes) return true;
			} else {
				if (x >= sp.FirstOutside.X && x < sp.FirstOutside.X + sp.Lanes) return true;
			}
		}
	}

	// Another road (different kind, or Set 102 bridge approach road).
	RoadPiece const nrp = Inspect_Road_Basic(land, book, s, nb.X, nb.Y);
	if (nrp.Kind != KIND_NONE && (nrp.Kind != my_kind || nrp.IsBridgeRoad)) {
		if (nb_lvl == my_lvl) {
			// Verify the neighbor cell itself is actually road/end (not empty verge of a big dirt tile).
			bool const is_road_cell = nci.Sub.Kind == Ground::ROAD || nrp.Kind == KIND_WALKPATH || nrp.IsEnd;
			if (is_road_cell) {
				out_is_vehicle_road = (nrp.Kind == KIND_PAVED || nrp.Kind == KIND_DIRT || nrp.Kind == KIND_WIDE || nrp.Kind == KIND_NARROW);
				return true;
			}
		}
	}

	// Multi-cell cliff/half/curved ramp whose slope runs along `side` and meets at matching elevation.
	if (nci.Sub.Ramp >= RAMP_WEST && nci.Sub.Ramp <= RAMP_SOUTH && nci.Sub.Kind != Ground::ROCK
		&& (nci.Width > 1 || nci.HeightCells > 1)) {
		int const nh = High_Side_Of_Ramp(nci.Sub.Ramp);
		if (Side_Along_X(nh) == Side_Along_X(side) && nb_lvl == my_lvl) return true;
	}

	return false;
}

// Infers real open sides of a 3x3 paved piece (especially Proad+02 which serves as all four bends and crossings).
unsigned Infer_Paved_Block_Open(Land const & land, Book const & book, RoadSets const & s, int ox, int oy, int tile)
{
	int const off = (s.Paved != nullptr && In_Set(s.Paved, tile)) ? (tile - s.Paved->First) : -1;
	if (off == 5) return Side_Bit(EAST) | Side_Bit(SOUTH) | Side_Bit(WEST);
	if (off == 6) return Side_Bit(NORTH) | Side_Bit(SOUTH) | Side_Bit(WEST);
	if (off == 7) return Side_Bit(NORTH) | Side_Bit(EAST) | Side_Bit(WEST);
	if (off == 8) return Side_Bit(NORTH) | Side_Bit(EAST) | Side_Bit(SOUTH);
	if (off == 3 || off == 4) return RMGRoads::ALL_SIDES;

	// For Proad+02 (plain 3x3 square), inspect its 4 adjacent sides.
	unsigned open = 0;
	int const h = Read_Cell(land, book, ox, oy).Height;
	auto side_has = [&](int side, int sx, int sy, int dx, int dy) {
		int hits = 0;
		for (int k = 0; k < 3; ++k) {
			int const nx = sx + dx * k;
			int const ny = sy + dy * k;
			RoadPiece const rp = Inspect_Road_Basic(land, book, s, nx, ny);
			CellInfo const nci = Read_Cell(land, book, nx, ny);
			if (rp.Kind == KIND_PAVED && Level_At_Side(nci.Height, nci.Sub.Ramp, Opposite_Side(side)) == h
				&& (rp.Open & Side_Bit(Opposite_Side(side))) != 0) {
				hits++;
				continue;
			}
			bool dummy = false;
			if (Has_External_Port(land, book, s, nx - (side == EAST ? 1 : side == WEST ? -1 : 0),
					ny - (side == SOUTH ? 1 : side == NORTH ? -1 : 0), h, 0, side, KIND_PAVED, dummy)) {
				hits++;
			}
		}
		return hits >= 2;
	};
	if (side_has(NORTH, ox, oy - 1, 1, 0)) open |= Side_Bit(NORTH);
	if (side_has(EAST, ox + 3, oy, 0, 1)) open |= Side_Bit(EAST);
	if (side_has(SOUTH, ox, oy + 3, 1, 0)) open |= Side_Bit(SOUTH);
	if (side_has(WEST, ox - 1, oy, 0, 1)) open |= Side_Bit(WEST);
	return open;
}

bool Is_Pavement_Tile(RoadSets const & s, int tile) noexcept
{
	return In_Set(s.Pave, tile) || In_Set(s.MiscPave, tile) || In_Set(s.PaveLat, tile);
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

char const * Standing_Reason(Standing const & s) noexcept
{
	if (Equal_NoCase(s.Section, "Structures")) return "A building is in the way.";
	if (Equal_NoCase(s.Section, "Terrain")) return "A tree is in the way.";
	if (Equal_NoCase(s.Section, "Units") || Equal_NoCase(s.Section, "Infantry") || Equal_NoCase(s.Section, "Aircraft")) {
		return "A unit is in the way.";
	}
	return "Something is in the way.";
}

struct StandingIndex {
	std::unordered_map<std::uint64_t, char const *> Map;

	explicit StandingIndex(std::vector<Standing> const & list)
	{
		if (list.empty()) return;
		for (Standing const & s : list) {
			char const * const why = Standing_Reason(s);
			for (Place const & p : s.Cells) {
				Map.emplace(Cell_Key(p.X, p.Y), why);
			}
		}
	}

	bool Empty() const noexcept {return Map.empty();}

	char const * At(int x, int y) const noexcept
	{
		if (Map.empty()) return nullptr;
		auto const it = Map.find(Cell_Key(x, y));
		return it == Map.end() ? nullptr : it->second;
	}
};

// Plain-English reason why a cell cannot receive a new road of `kind` (empty string means buildable).
// If `allow_same_road` is true, existing flat/matching-slope road of `kind` is allowed.
std::string Cell_Block_Reason(Land const & land, Book const & book, RoadSets const & s,
	StandingIndex const & standing, int x, int y, int kind, bool allow_same_road, bool need_slope_support)
{
	CellInfo const ci = Read_Cell(land, book, x, y);
	if (!ci.InBounds) return "That lies outside the map.";
	if (char const * const st_why = standing.At(x, y)) return st_why;

	if (ci.Overlay != MapLand::OVERLAY_NONE && !Is_ElevRail_Deck_Overlay(ci.Overlay)) {
		if (Is_Any_Bridge_Overlay(ci.Overlay)) return "A bridge is in the way.";
		if (Is_ElevRail_Ramp_Overlay(ci.Overlay)) return "A railway is in the way.";
		return "Something on the ground is in the way.";
	}

	if (Is_Bridge_Structure_Tile(s, ci.Tile)) return "A bridge is in the way.";
	if (Is_Any_Tunnel_Tile(book, s, ci.Tile)) return "A tunnel mouth is in the way.";

	RoadPiece const rp = Inspect_Road_Basic(land, book, s, x, y);
	if (rp.Kind != KIND_NONE) {
		if (rp.Kind == kind && !rp.IsBridgeRoad && allow_same_road) {
			if (ci.Sub.Ramp > RAMP_SOUTH) return "No road piece fits that slope.";
			return {};
		}
		return "Another road is in the way.";
	}

	if (ci.Sub.Kind == Ground::WATER) return "Water blocks the road.";
	if (ci.Sub.Kind == Ground::ROCK) return "A cliff blocks the road.";
	if (ci.Sub.Kind == Ground::RAIL) return "A railway is in the way.";
	if (ci.Sub.Kind == Ground::TUNNEL) return "A tunnel mouth is in the way.";

	if (ci.Sub.Ramp > RAMP_SOUTH) return "No road piece fits that slope.";
	if (ci.Sub.Ramp >= RAMP_WEST && ci.Sub.Ramp <= RAMP_SOUTH) {
		if (ci.Width > 1 || ci.HeightCells > 1) return "No road piece fits that slope.";
		if (need_slope_support) {
			if (kind == KIND_PAVED && Paved_Slope_Tile(book, s, ci.Sub.Ramp) < 0) return "No road piece fits that slope.";
			if (kind == KIND_DIRT && Dirt_Slope_Tile(book, s, ci.Sub.Ramp) < 0) return "No road piece fits that slope.";
		}
	}

	// Multi-cell non-road tiles (cliffs, shores, rocks, slopes, etc.) cannot be partially overwritten.
	if ((ci.Width > 1 || ci.HeightCells > 1) && !Is_Pavement_Tile(s, ci.Tile)) {
		TileShape const & sh = book.Shape(ci.Tile);
		bool has_water = false, has_rock = false, has_ramp = false;
		for (SubShape const & sub : sh.Subs) {
			if (!sub.Present) continue;
			if (sub.Kind == Ground::WATER) has_water = true;
			if (sub.Kind == Ground::ROCK) has_rock = true;
			if (sub.Ramp != 0) has_ramp = true;
		}
		if (has_water) return "Water blocks the road.";
		if (has_rock) return "A cliff blocks the road.";
		if (has_ramp) return "No road piece fits that slope.";
		return "Something on the ground is in the way.";
	}

	if (Is_Behind_Cliff(land, book, s, x, y, ci.Height, ci.Sub.Ramp)) return "A cliff blocks the road.";
	return {};
}

// Local cell patch buffer: never copies the whole map; deduplicates edits and guarantees multi-cell integrity.
struct PatchBuffer {
	std::unordered_map<std::uint64_t, MapLand::Cell> Cells;
	std::vector<Place> Order;

	void Set_Raw(Land const & land, int x, int y, int tile, int sub, int height)
	{
		MapLand::Cell const * cur = land.Get(x, y);
		if (cur == nullptr) return;
		std::uint64_t const k = Cell_Key(x, y);
		auto it = Cells.find(k);
		if (it == Cells.end()) {
			Order.push_back({x, y});
			it = Cells.emplace(k, *cur).first;
		}
		it->second.Tile = tile;
		it->second.SubTile = static_cast<std::uint8_t>(sub);
		it->second.Height = static_cast<std::int8_t>(height);
		it->second.Present = true;
	}

	void Stamp_Tile(Land const & land, Book const & book, int tile, int ox, int oy, int base_height)
	{
		TileShape const & sh = book.Shape(tile);
		if (!sh.Exists()) {
			Set_Raw(land, ox, oy, tile, 0, base_height);
			return;
		}
		for (int dy = 0; dy < sh.Height; ++dy) {
			for (int dx = 0; dx < sh.Width; ++dx) {
				SubShape const * sub = sh.At(dx, dy);
				if (sub == nullptr || !sub->Present) continue;
				Set_Raw(land, ox + dx, oy + dy, tile, dy * sh.Width + dx, base_height + sub->Height);
			}
		}
	}

	// Replaces a single cell with plain ground (preserving a cardinal earth ramp if the cell was sloped).
	void Clear_Cell(Land const & land, Book const & book, RoadSets const & s, int x, int y)
	{
		CellInfo const ci = Read_Cell(land, book, x, y);
		if (!ci.InBounds) return;
		int plain = s.ClearTile;
		if (ci.Sub.Ramp >= RAMP_WEST && ci.Sub.Ramp < RAMP_COUNT && s.RampBase != nullptr
			&& ci.Sub.Ramp - 1 < s.RampBase->Count) {
			plain = s.RampBase->First + (ci.Sub.Ramp - 1);
		}
		Set_Raw(land, x, y, plain, 0, ci.Height);
	}

	// Clears all present cells belonging to an existing piece at (ox, oy) with tile `tile`.
	void Clear_Piece(Land const & land, Book const & book, RoadSets const & s, int ox, int oy, int tile)
	{
		TileShape const & sh = book.Shape(tile);
		if (!sh.Exists()) {
			Clear_Cell(land, book, s, ox, oy);
			return;
		}
		for (int dy = 0; dy < sh.Height; ++dy) {
			for (int dx = 0; dx < sh.Width; ++dx) {
				SubShape const * sub = sh.At(dx, dy);
				if (sub == nullptr || !sub->Present) continue;
				MapLand::Cell const * cur = land.Get(ox + dx, oy + dy);
				if (cur && cur->Present && cur->Tile == tile && cur->SubTile == dy * sh.Width + dx) {
					Clear_Cell(land, book, s, ox + dx, oy + dy);
				}
			}
		}
	}

	// Replaces any remaining uncovered sibling cells of a 2x2 pavement tile with 1x1 pavement.
	void Fix_Partial_Pavement(Land const & land, Book const & book, RoadSets const & s)
	{
		if (s.Pave == nullptr || s.Pave->First < 0) return;
		std::vector<Place> snapshot = Order;
		std::unordered_set<std::uint64_t> checked;
		for (Place const & p : snapshot) {
			CellInfo const ci = Read_Cell(land, book, p.X, p.Y);
			if (!ci.InBounds || (ci.Width <= 1 && ci.HeightCells <= 1) || !Is_Pavement_Tile(s, ci.Tile)) continue;
			if (!checked.insert(Cell_Key(ci.OriginX, ci.OriginY)).second) continue;
			TileShape const & sh = book.Shape(ci.Tile);
			for (int dy = 0; dy < sh.Height; ++dy) {
				for (int dx = 0; dx < sh.Width; ++dx) {
					int const sx = ci.OriginX + dx;
					int const sy = ci.OriginY + dy;
					if (Cells.find(Cell_Key(sx, sy)) != Cells.end()) continue;
					MapLand::Cell const * cur = land.Get(sx, sy);
					if (cur && cur->Present && cur->Tile == ci.Tile) {
						Set_Raw(land, sx, sy, s.Pave->First, 0, cur->Height);
					}
				}
			}
		}
	}

	void Commit(Land const & land, Plan & plan, std::vector<Place> const & extra_shown = {}) const
	{
		std::unordered_set<std::uint64_t> shown_seen;
		for (Place const & p : extra_shown) {
			if (shown_seen.insert(Cell_Key(p.X, p.Y)).second) plan.Shown.push_back(p);
		}
		for (Place const & p : Order) {
			MapLand::Cell const * before = land.Get(p.X, p.Y);
			if (before == nullptr) continue;
			MapLand::Cell const & after = Cells.at(Cell_Key(p.X, p.Y));
			if (shown_seen.insert(Cell_Key(p.X, p.Y)).second) plan.Shown.push_back(p);
			if (*before != after) {
				plan.Cells.Edits.push_back(MapLand::CellEdit{p.X, p.Y, *before, after});
			}
		}
	}
};

void Add_Unique_Shown(std::vector<Place> & shown, Place p)
{
	for (Place const & q : shown) {
		if (q == p) return;
	}
	shown.push_back(p);
}

Plan Fail_Plan(std::string why, std::vector<Place> shown)
{
	Plan plan;
	plan.Why = std::move(why);
	std::unordered_set<std::uint64_t> seen;
	for (Place const & p : shown) {
		if (seen.insert(Cell_Key(p.X, p.Y)).second) plan.Shown.push_back(p);
	}
	return plan;
}

int Pick_Walk_Set(Land const & land, Book const & book, RoadSets const & s, int x, int y)
{
	CellInfo const ci = Read_Cell(land, book, x, y);
	for (int i = 0; i < 5; ++i) {
		if (In_Set(s.Walk[i], ci.Tile)) return i;
	}
	if ((In_Set(s.Green, ci.Tile) || In_Set(s.GreenLat, ci.Tile))
		&& s.Walk[2] != nullptr && s.Walk[2]->Count >= HalfCliff::PATH_PIECES) {
		return 2;
	}
	if ((In_Set(s.Sand, ci.Tile) || In_Set(s.SandLat, ci.Tile))
		&& s.Walk[3] != nullptr && s.Walk[3]->Count >= HalfCliff::PATH_PIECES) {
		return 3;
	}
	if ((In_Set(s.Rough, ci.Tile) || In_Set(s.RoughLat, ci.Tile) || ci.Sub.Kind == Ground::ROUGH)
		&& s.Walk[1] != nullptr && s.Walk[1]->Count >= HalfCliff::PATH_PIECES) {
		return 1;
	}
	return 0;
}

// =============================================================================
// Width-1 roads: Narrow (Set 104), Footpath (Set 105), Walk Path (Sets 200..204)
// =============================================================================

void Append_Straight_W1(std::vector<Place> & out, Place a, Place b)
{
	if (out.empty()) out.push_back(a);
	int const dx = (b.X > a.X) ? 1 : (b.X < a.X ? -1 : 0);
	int const dy = (b.Y > a.Y) ? 1 : (b.Y < a.Y ? -1 : 0);
	Place cur = a;
	while (cur != b) {
		cur.X += dx;
		cur.Y += dy;
		out.push_back(cur);
	}
}

bool Validate_W1_Segment(Land const & land, Book const & book, RoadSets const & s,
	StandingIndex const & standing, int kind, std::vector<Place> const & seg)
{
	for (std::size_t i = 0; i < seg.size(); ++i) {
		if (!Cell_Block_Reason(land, book, s, standing, seg[i].X, seg[i].Y, kind, true, true).empty()) return false;
		if (i > 0) {
			Place const a = seg[i - 1];
			Place const b = seg[i];
			int const side = (b.X > a.X) ? EAST : (b.X < a.X ? WEST : (b.Y > a.Y ? SOUTH : NORTH));
			CellInfo const ca = Read_Cell(land, book, a.X, a.Y);
			CellInfo const cb = Read_Cell(land, book, b.X, b.Y);
			if (Level_At_Side(ca.Height, ca.Sub.Ramp, side) != Level_At_Side(cb.Height, cb.Sub.Ramp, Opposite_Side(side))) {
				return false;
			}
			if (ca.Sub.Ramp != 0 && Side_Along_X(High_Side_Of_Ramp(ca.Sub.Ramp)) != Side_Along_X(side)) return false;
			if (cb.Sub.Ramp != 0 && Side_Along_X(High_Side_Of_Ramp(cb.Sub.Ramp)) != Side_Along_X(side)) return false;
		}
	}
	return true;
}

// Snaps an endpoint clicked inside a bridge head or tunnel mouth to its outside road port.
Place Snap_Endpoint_If_Structure(Land const & land, Book const & book, RoadSets const & s,
	Place pt, Place other)
{
	StructurePort const sp = Find_Structure_Port(land, book, s, pt.X, pt.Y);
	if (!sp.Valid) return pt;
	Place best = sp.FirstOutside;
	int best_d = 1000000;
	for (int k = 0; k < sp.Lanes; ++k) {
		Place const cand = Side_Along_X(sp.Side)
			? Place{sp.FirstOutside.X, sp.FirstOutside.Y + k}
			: Place{sp.FirstOutside.X + k, sp.FirstOutside.Y};
		int const d = std::abs(cand.X - other.X) + std::abs(cand.Y - other.Y);
		if (d < best_d) {best_d = d; best = cand;}
	}
	return best;
}

Plan Plan_Road_W1(Land const & land, Book const & book, RoadSets const & s,
	StandingIndex const & standing, int kind, std::vector<Place> const & raw_way)
{
	std::vector<Place> way = raw_way;
	if (way.size() >= 2) {
		way.front() = Snap_Endpoint_If_Structure(land, book, s, way.front(), way[1]);
		way.back() = Snap_Endpoint_If_Structure(land, book, s, way.back(), way[way.size() - 2]);
	}

	// Expand clicked vertices into a 4-connected cell path, choosing clean L-bends for diagonal pairs.
	std::vector<Place> path;
	int prev_axis = -1;		// 0 = Y, 1 = X
	for (std::size_t i = 0; i < way.size(); ++i) {
		if (i == 0) {
			path.push_back(way[0]);
			continue;
		}
		Place const a = way[i - 1];
		Place const b = way[i];
		if (a == b) continue;
		if (a.X == b.X || a.Y == b.Y) {
			Append_Straight_W1(path, a, b);
			prev_axis = (a.Y == b.Y) ? 1 : 0;
			continue;
		}
		bool const pref_h = (prev_axis == 1) ? true : (prev_axis == 0 ? false : std::abs(b.X - a.X) >= std::abs(b.Y - a.Y));
		Place const mid1 = pref_h ? Place{b.X, a.Y} : Place{a.X, b.Y};
		Place const mid2 = pref_h ? Place{a.X, b.Y} : Place{b.X, a.Y};
		std::vector<Place> cand1;
		Append_Straight_W1(cand1, a, mid1);
		Append_Straight_W1(cand1, mid1, b);
		std::vector<Place> cand2;
		Append_Straight_W1(cand2, a, mid2);
		Append_Straight_W1(cand2, mid2, b);
		std::vector<Place> const & chosen = (!Validate_W1_Segment(land, book, s, standing, kind, cand1)
			&& Validate_W1_Segment(land, book, s, standing, kind, cand2)) ? cand2 : cand1;
		for (std::size_t k = 1; k < chosen.size(); ++k) path.push_back(chosen[k]);
		prev_axis = (chosen.back().Y == chosen[chosen.size() - 2].Y) ? 1 : 0;
	}

	// Build unique cell set and open-side masks along the drawn path.
	std::vector<Place> unique_cells;
	std::unordered_map<std::uint64_t, unsigned> open_map;
	std::unordered_map<std::uint64_t, int> meet_side;
	for (Place const & p : path) {
		std::uint64_t const k = Cell_Key(p.X, p.Y);
		if (open_map.emplace(k, 0u).second) {
			unique_cells.push_back(p);
			meet_side[k] = -1;
		}
	}

	// Validate every cell and every step along the path.
	std::string first_why;
	std::vector<Place> bad_cells;
	for (Place const & p : unique_cells) {
		std::string const why = Cell_Block_Reason(land, book, s, standing, p.X, p.Y, kind, true, true);
		if (!why.empty()) {
			if (first_why.empty()) first_why = why;
			Add_Unique_Shown(bad_cells, p);
		}
	}
	for (std::size_t i = 1; i < path.size(); ++i) {
		Place const a = path[i - 1];
		Place const b = path[i];
		if (a == b) continue;
		int const side = (b.X > a.X) ? EAST : (b.X < a.X ? WEST : (b.Y > a.Y ? SOUTH : NORTH));
		open_map[Cell_Key(a.X, a.Y)] |= Side_Bit(side);
		open_map[Cell_Key(b.X, b.Y)] |= Side_Bit(Opposite_Side(side));
		CellInfo const ca = Read_Cell(land, book, a.X, a.Y);
		CellInfo const cb = Read_Cell(land, book, b.X, b.Y);
		if (ca.InBounds && cb.InBounds) {
			if (Level_At_Side(ca.Height, ca.Sub.Ramp, side) != Level_At_Side(cb.Height, cb.Sub.Ramp, Opposite_Side(side))) {
				int const dh = std::abs(ca.Height - cb.Height);
				if (first_why.empty()) first_why = dh >= 2 ? "A cliff blocks the road." : "The ground is not level.";
				Add_Unique_Shown(bad_cells, a);
				Add_Unique_Shown(bad_cells, b);
			}
		}
	}
	for (Place const & p : unique_cells) {
		CellInfo const ci = Read_Cell(land, book, p.X, p.Y);
		if (!ci.InBounds || ci.Sub.Ramp == 0) continue;
		int const hs = High_Side_Of_Ramp(ci.Sub.Ramp);
		unsigned const axis_mask = Side_Bit(hs) | Side_Bit(Opposite_Side(hs));
		unsigned const om = open_map[Cell_Key(p.X, p.Y)];
		if ((om & ~axis_mask) != 0) {
			if (first_why.empty()) first_why = "No road piece fits that slope.";
			Add_Unique_Shown(bad_cells, p);
		}
	}
	if (!first_why.empty()) return Fail_Plan(first_why, bad_cells);

	// Merge existing same-kind open sides on cells the path passes directly over.
	for (Place const & p : unique_cells) {
		RoadPiece const rp = Inspect_Road_Basic(land, book, s, p.X, p.Y);
		if (rp.Kind == kind && !rp.IsBridgeRoad && !rp.IsSlope) {
			open_map[Cell_Key(p.X, p.Y)] |= rp.Open;
		}
	}

	// Join existing neighbors at the start and end of the path (and all sides if single point).
	std::unordered_map<std::uint64_t, unsigned> nb_upgrades;
	std::vector<Place> nb_order;
	auto join_at = [&](Place const & end_pt, int travel_dir) {
		std::uint64_t const ek = Cell_Key(end_pt.X, end_pt.Y);
		CellInfo const eci = Read_Cell(land, book, end_pt.X, end_pt.Y);
		// Prefer joining straight behind the endpoint first, then perpendicular sides.
		int order[4] = {NORTH, EAST, SOUTH, WEST};
		if (travel_dir >= 0) {
			order[0] = Opposite_Side(travel_dir);
			order[1] = (travel_dir + 1) & 3;
			order[2] = (travel_dir + 3) & 3;
			order[3] = travel_dir;
		}
		for (int side : order) {
			if ((open_map[ek] & Side_Bit(side)) != 0) continue;
			if (eci.Sub.Ramp != 0 && Side_Along_X(High_Side_Of_Ramp(eci.Sub.Ramp)) != Side_Along_X(side)) continue;
			Place const nb = Step_Side(end_pt, side);
			std::uint64_t const nbk = Cell_Key(nb.X, nb.Y);
			if (open_map.find(nbk) != open_map.end()) continue;
			CellInfo const nci = Read_Cell(land, book, nb.X, nb.Y);
			if (!nci.InBounds) continue;
			int const elvl = Level_At_Side(eci.Height, eci.Sub.Ramp, side);
			int const nlvl = Level_At_Side(nci.Height, nci.Sub.Ramp, Opposite_Side(side));
			if (elvl != nlvl) continue;

			RoadPiece const nrp = Inspect_Road_Basic(land, book, s, nb.X, nb.Y);
			if (nrp.Kind == kind && !nrp.IsBridgeRoad) {
				if (nrp.IsSlope) {
					if (Side_Along_X(nrp.HighSide) == Side_Along_X(side)) {
						open_map[ek] |= Side_Bit(side);
						if (travel_dir >= 0) break;
					}
				} else {
					open_map[ek] |= Side_Bit(side);
					auto it = nb_upgrades.find(nbk);
					if (it == nb_upgrades.end()) {
						nb_order.push_back(nb);
						nb_upgrades[nbk] = nrp.Open | Side_Bit(Opposite_Side(side));
					} else {
						it->second |= Side_Bit(Opposite_Side(side));
					}
					if (travel_dir >= 0) break;
				}
				continue;
			}

			bool is_veh_road = false;
			if (Has_External_Port(land, book, s, end_pt.X, end_pt.Y, eci.Height, eci.Sub.Ramp, side, kind, is_veh_road)) {
				open_map[ek] |= Side_Bit(side);
				if (is_veh_road && eci.Sub.Ramp == 0 && (kind == KIND_FOOTPATH || kind == KIND_WALKPATH)) {
					meet_side[ek] = side;
				}
				if (travel_dir >= 0) break;
			}
		}
	};

	if (path.size() == 1) {
		join_at(path[0], -1);
	} else {
		int const d0 = (path[1].X > path[0].X) ? EAST : (path[1].X < path[0].X ? WEST : (path[1].Y > path[0].Y ? SOUTH : NORTH));
		int const dn = (path[path.size() - 2].X > path.back().X) ? EAST
			: (path[path.size() - 2].X < path.back().X ? WEST : (path[path.size() - 2].Y > path.back().Y ? SOUTH : NORTH));
		join_at(path.front(), d0);
		join_at(path.back(), dn);
	}

	// Emit pieces into PatchBuffer.
	PatchBuffer buf;
	auto piece_tile = [&](Place const & p, unsigned open, int ms) -> int {
		CellInfo const ci = Read_Cell(land, book, p.X, p.Y);
		int piece = 0;
		if (ci.Sub.Ramp >= RAMP_WEST && ci.Sub.Ramp <= RAMP_SOUTH) {
			piece = RMGRoads::SLOPES + High_Side_Of_Ramp(ci.Sub.Ramp);
		} else if (open == 0) {
			piece = 0;
		} else if (ms >= 0 && (kind == KIND_FOOTPATH || kind == KIND_WALKPATH)
			&& open == (Side_Bit(ms) | Side_Bit(Opposite_Side(ms)))) {
			piece = RMGRoads::MEETS + ms;
		} else {
			piece = RMGRoads::Piece_For(open);
		}
		if (kind == KIND_NARROW) return s.Narrow->First + piece;
		if (kind == KIND_FOOTPATH) return s.Footpath->First + piece;
		int const wi = Pick_Walk_Set(land, book, s, p.X, p.Y);
		return s.Walk[wi]->First + piece;
	};

	for (Place const & p : unique_cells) {
		std::uint64_t const k = Cell_Key(p.X, p.Y);
		CellInfo const ci = Read_Cell(land, book, p.X, p.Y);
		buf.Set_Raw(land, p.X, p.Y, piece_tile(p, open_map[k], meet_side[k]), 0, ci.Height);
	}
	for (Place const & nb : nb_order) {
		std::uint64_t const k = Cell_Key(nb.X, nb.Y);
		CellInfo const ci = Read_Cell(land, book, nb.X, nb.Y);
		buf.Set_Raw(land, nb.X, nb.Y, piece_tile(nb, nb_upgrades[k], -1), 0, ci.Height);
	}
	buf.Fix_Partial_Pavement(land, book, s);

	Plan plan;
	buf.Commit(land, plan, unique_cells);
	return plan;
}

// =============================================================================
// Multi-cell cardinal corridor roads: Paved (W=3), Wide (W=2), Cardinal Dirt (W=2)
// =============================================================================

int Corridor_Width(int kind) noexcept
{
	return kind == KIND_PAVED ? 3 : 2;
}

int Paved_Block_Tile(Book const & book, RoadSets const & s, unsigned open)
{
	if (open == (Side_Bit(EAST) | Side_Bit(SOUTH) | Side_Bit(WEST))) return s.Paved->First + 5;
	if (open == (Side_Bit(NORTH) | Side_Bit(SOUTH) | Side_Bit(WEST))) return s.Paved->First + 6;
	if (open == (Side_Bit(NORTH) | Side_Bit(EAST) | Side_Bit(WEST))) return s.Paved->First + 7;
	if (open == (Side_Bit(NORTH) | Side_Bit(EAST) | Side_Bit(SOUTH))) return s.Paved->First + 8;
	if (open == RMGRoads::ALL_SIDES && s.Paved->Count > 3 && book.Shape(s.Paved->First + 3).Exists()) {
		return s.Paved->First + 3;
	}
	return s.Paved->First + 2;
}

int Paved_End_Tile(Book const & book, RoadSets const & s, int open_side)
{
	if (s.PavedEnds == nullptr || !s.PavedEnds->Placeable || s.PavedEnds->Count < 4) return -1;
	constexpr int OFF[4] = {3, 2, 1, 0};	// open N -> +3, E -> +2, S -> +1, W -> +0
	int const tid = s.PavedEnds->First + OFF[open_side];
	return book.Shape(tid).Exists() ? tid : -1;
}

int Dirt_Block_Tile(RoadSets const & s, unsigned open)
{
	switch (open) {
	case Side_Bit(NORTH) | Side_Bit(EAST): return Dirt_Tile_Id(s, 1);
	case Side_Bit(EAST) | Side_Bit(SOUTH): return Dirt_Tile_Id(s, 13);
	case Side_Bit(SOUTH) | Side_Bit(WEST): return Dirt_Tile_Id(s, 20);
	case Side_Bit(NORTH) | Side_Bit(WEST): return Dirt_Tile_Id(s, 4);
	case Side_Bit(NORTH) | Side_Bit(EAST) | Side_Bit(SOUTH): return Dirt_Tile_Id(s, 24);
	case Side_Bit(EAST) | Side_Bit(SOUTH) | Side_Bit(WEST): return Dirt_Tile_Id(s, 25);
	case Side_Bit(NORTH) | Side_Bit(SOUTH) | Side_Bit(WEST): return Dirt_Tile_Id(s, 26);
	case Side_Bit(NORTH) | Side_Bit(EAST) | Side_Bit(WEST): return Dirt_Tile_Id(s, 27);
	case RMGRoads::ALL_SIDES: return Dirt_Tile_Id(s, 28);
	case Side_Bit(NORTH): return Dirt_Tile_Id(s, 97);
	case Side_Bit(EAST): return Dirt_Tile_Id(s, 63);
	case Side_Bit(WEST): return Dirt_Tile_Id(s, 60);
	default: return -1;
	}
}

// Checks whether a slice at (x, y) of size (along_x ? 1xW : Wx1) is flat or uniform cardinal slope,
// and reports any blocked cells.
bool Check_Corridor_Slice(Land const & land, Book const & book, RoadSets const & s,
	StandingIndex const & standing, int kind,
	int x, int y, bool along_x, int & out_height, int & out_ramp,
	std::string & out_why, std::vector<Place> & out_bad)
{
	int const w = Corridor_Width(kind);
	int const sx = along_x ? 1 : w;
	int const sy = along_x ? w : 1;
	bool ok = true;
	int ref_h = 0, ref_r = 0;
	for (int dy = 0; dy < sy; ++dy) {
		for (int dx = 0; dx < sx; ++dx) {
			int const cx = x + dx;
			int const cy = y + dy;
			std::string const why = Cell_Block_Reason(land, book, s, standing, cx, cy, kind, true, true);
			if (!why.empty()) {
				if (out_why.empty()) out_why = why;
				Add_Unique_Shown(out_bad, {cx, cy});
				ok = false;
				continue;
			}
			CellInfo const ci = Read_Cell(land, book, cx, cy);
			if (dx == 0 && dy == 0) {
				ref_h = ci.Height;
				ref_r = ci.Sub.Ramp;
			} else if (ci.Height != ref_h || ci.Sub.Ramp != ref_r) {
				if (out_why.empty()) out_why = (ci.Sub.Ramp != ref_r) ? "No road piece fits that slope." : "The ground is not level.";
				Add_Unique_Shown(out_bad, {cx, cy});
				ok = false;
			}
		}
	}
	if (ok && ref_r != 0) {
		int const hs = High_Side_Of_Ramp(ref_r);
		if (hs < 0 || Side_Along_X(hs) != along_x) {
			if (out_why.empty()) out_why = "No road piece fits that slope.";
			for (int dy = 0; dy < sy; ++dy)
				for (int dx = 0; dx < sx; ++dx) Add_Unique_Shown(out_bad, {x + dx, y + dy});
			ok = false;
		}
	}
	out_height = ref_h;
	out_ramp = ref_r;
	return ok;
}

bool Check_Corridor_Block(Land const & land, Book const & book, RoadSets const & s,
	StandingIndex const & standing, int kind,
	int ox, int oy, int & out_height, std::string & out_why, std::vector<Place> & out_bad)
{
	int const w = Corridor_Width(kind);
	bool ok = true;
	int ref_h = 0;
	for (int dy = 0; dy < w; ++dy) {
		for (int dx = 0; dx < w; ++dx) {
			int const cx = ox + dx;
			int const cy = oy + dy;
			std::string const why = Cell_Block_Reason(land, book, s, standing, cx, cy, kind, true, false);
			if (!why.empty()) {
				if (out_why.empty()) out_why = why;
				Add_Unique_Shown(out_bad, {cx, cy});
				ok = false;
				continue;
			}
			CellInfo const ci = Read_Cell(land, book, cx, cy);
			if (ci.Sub.Ramp != 0) {
				if (out_why.empty()) out_why = "No road piece fits that slope.";
				Add_Unique_Shown(out_bad, {cx, cy});
				ok = false;
				continue;
			}
			if (dx == 0 && dy == 0) ref_h = ci.Height;
			else if (ci.Height != ref_h) {
				if (out_why.empty()) out_why = "The ground is not level.";
				Add_Unique_Shown(out_bad, {cx, cy});
				ok = false;
			}
		}
	}
	out_height = ref_h;
	return ok;
}

// Checks if an entire W-wide slice at (x, y) already holds an aligned same-kind straight piece
// (perpendicular to `along_x`, or collinear), or a WxW block.
struct CorridorAnchor {
	bool Found = false;
	int TransCoord = 0;			// y0 for EW, x0 for NS
};

// Snaps transverse coordinate (y0 for EW, x0 for NS) to any aligned same-kind road, bridge head,
// tunnel mouth, or W-wide ramp near `probe_pts`.
int Snap_Corridor_Transverse(Land const & land, Book const & book, RoadSets const & s, int kind,
	bool along_x, int click_trans, std::vector<Place> const & probe_pts)
{
	int const w = Corridor_Width(kind);
	int const def_t = (w == 3) ? (click_trans - 1) : click_trans;
	int best_t = def_t;
	int best_score = 0;

	for (int dt = -(w - 1); dt <= 0; ++dt) {
		int const cand = click_trans + dt;
		int score = 0;
		for (Place const & pt : probe_pts) {
			// Check the probe cell itself and 1 cell ahead/behind along the corridor axis.
			for (int da : {0, -1, 1}) {
				int const px = along_x ? (pt.X + da) : cand;
				int const py = along_x ? cand : (pt.Y + da);
				RoadPiece const rp = Inspect_Road_Basic(land, book, s, px, py);
				if (rp.Kind == kind) {
					int const rp_t = along_x ? rp.OriginY : rp.OriginX;
					if (rp_t == cand) score += (da == 0 ? 10 : 8);
				}
				// Check bridge head / tunnel mouth ports.
				int const mid_x = along_x ? (pt.X + da) : (cand + w / 2);
				int const mid_y = along_x ? (cand + w / 2) : (pt.Y + da);
				StructurePort const sp = Find_Structure_Port(land, book, s, mid_x, mid_y);
				if (sp.Valid && Side_Along_X(sp.Side) == along_x && sp.Lanes == w) {
					int const sp_t = along_x ? sp.FirstOutside.Y : sp.FirstOutside.X;
					if (sp_t == cand) score += 12;
				}
				// Check W-wide cardinal ramp alignment.
				if (da == 0) {
					int r0 = Read_Cell(land, book, px, py).Sub.Ramp;
					if (r0 >= RAMP_WEST && r0 <= RAMP_SOUTH && Side_Along_X(High_Side_Of_Ramp(r0)) == along_x) {
						bool all_r = true;
						for (int k = 1; k < w && all_r; ++k) {
							CellInfo const ck = Read_Cell(land, book, along_x ? px : px + k, along_x ? py + k : py);
							if (ck.Sub.Ramp != r0) all_r = false;
						}
						if (all_r) score += 4;
					}
				}
			}
		}
		if (score > best_score || (score == best_score && score > 0 && std::abs(cand - def_t) < std::abs(best_t - def_t))) {
			best_score = score;
			best_t = cand;
		}
	}
	return best_t;
}

// Checks if all cells across the W-wide face immediately outside slice (x, y) on `side`
// connect to a bridge head, low bridge, tunnel mouth, ramp, or another road.
bool Slice_Meets_External_Port(Land const & land, Book const & book, RoadSets const & s, int kind,
	int x, int y, int height, int ramp, int side)
{
	int const w = Corridor_Width(kind);
	bool const along_x = Side_Along_X(side);
	int matches = 0;
	for (int k = 0; k < w; ++k) {
		int const cx = along_x ? x : (x + k);
		int const cy = along_x ? (y + k) : y;
		bool dummy = false;
		if (Has_External_Port(land, book, s, cx, cy, height, ramp, side, kind, dummy)) matches++;
	}
	return matches >= (w == 3 ? 2 : 1);
}

// Packs a contiguous flat straight run of cardinal Dirt Road (length >= 1) using longest fitting pieces (4,3,2,1).
void Pack_Dirt_Straight(Land const & land, Book const & book, RoadSets const & s, PatchBuffer & buf,
	int start_x, int start_y, bool along_x, int len, int height)
{
	constexpr int EW_IDS[4] = {51, 55, 56, 57};		// lengths 4, 3, 2, 1
	constexpr int NS_IDS[4] = {84, 88, 89, 90};
	constexpr int LENS[4] = {4, 3, 2, 1};
	int pos = 0;
	while (pos < len) {
		int const rem = len - pos;
		for (int i = 0; i < 4; ++i) {
			if (LENS[i] > rem) continue;
			int const tid = Dirt_Tile_Id(s, along_x ? EW_IDS[i] : NS_IDS[i]);
			if (tid < 0) continue;
			buf.Stamp_Tile(land, book, tid, along_x ? (start_x + pos) : start_x, along_x ? start_y : (start_y + pos), height);
			pos += LENS[i];
			break;
		}
	}
}

// Safely preserves the uncovered wings of an existing multi-cell Dirt straight or Paved tapered end
// before we overwrite a sub-interval of it.
void Clean_Overlapped_Same_Road(Land const & land, Book const & book, RoadSets const & s, int kind,
	PatchBuffer & buf, std::unordered_set<std::uint64_t> const & covered)
{
	std::unordered_set<std::uint64_t> handled;
	for (std::uint64_t const key : covered) {
		int const cx = static_cast<int>(static_cast<std::int32_t>(key & 0xFFFFFFFFu));
		int const cy = static_cast<int>(static_cast<std::int32_t>(key >> 32));
		RoadPiece const rp = Inspect_Road_Basic(land, book, s, cx, cy);
		if (rp.Kind != kind || rp.IsBridgeRoad) continue;
		if (rp.Width <= 1 && rp.Height <= 1) continue;
		std::uint64_t const ok = Cell_Key(rp.OriginX, rp.OriginY);
		if (!handled.insert(ok).second) continue;

		// Check if every present cell of this existing piece is already covered.
		TileShape const & sh = book.Shape(rp.Tile);
		bool all_covered = true;
		for (int dy = 0; dy < sh.Height && all_covered; ++dy) {
			for (int dx = 0; dx < sh.Width && all_covered; ++dx) {
				SubShape const * sub = sh.At(dx, dy);
				if (sub && sub->Present && covered.find(Cell_Key(rp.OriginX + dx, rp.OriginY + dy)) == covered.end()) {
					all_covered = false;
				}
			}
		}
		if (all_covered) continue;

		// Cardinal Dirt straight (4x2/3x2/2x2 or 2x4/2x3/2x2): re-pack any uncovered full slices!
		if (kind == KIND_DIRT && ((rp.DirtIdx >= 51 && rp.DirtIdx <= 58) || (rp.DirtIdx >= 84 && rp.DirtIdx <= 91))) {
			bool const ew = (rp.DirtIdx <= 58);
			int const len = ew ? sh.Width : sh.Height;
			int const h = Read_Cell(land, book, rp.OriginX, rp.OriginY).Height;
			buf.Clear_Piece(land, book, s, rp.OriginX, rp.OriginY, rp.Tile);
			int run_start = -1;
			for (int i = 0; i <= len; ++i) {
				bool slice_free = (i < len);
				if (slice_free) {
					for (int k = 0; k < 2; ++k) {
						int const sx = ew ? (rp.OriginX + i) : (rp.OriginX + k);
						int const sy = ew ? (rp.OriginY + k) : (rp.OriginY + i);
						if (covered.find(Cell_Key(sx, sy)) != covered.end()) {slice_free = false; break;}
					}
				}
				if (slice_free) {
					if (run_start < 0) run_start = i;
				} else if (run_start >= 0) {
					Pack_Dirt_Straight(land, book, s, buf,
						ew ? (rp.OriginX + run_start) : rp.OriginX,
						ew ? rp.OriginY : (rp.OriginY + run_start), ew, i - run_start, h);
					run_start = -1;
				}
			}
			continue;
		}

		// Any other replaced multi-cell piece of the same kind (e.g. 4x3 tapered paved end): clear uncovered cells.
		buf.Clear_Piece(land, book, s, rp.OriginX, rp.OriginY, rp.Tile);
	}
}

struct CorridorSeg {
	bool AlongX = true;
	int Trans = 0;			// y0 for EW, x0 for NS
	int Start = 0;			// Inclusive along-axis start coordinate (corridor origin)
	int End = 0;			// Inclusive along-axis end coordinate (corridor origin)
	int Dir = EAST;			// Travel direction along this segment
};

struct CorridorBlock {
	int X = 0, Y = 0;
	unsigned Open = 0;
	int Height = 0;
	bool IsEnd = false;
};

struct CorridorSlice {
	int X = 0, Y = 0;
	bool AlongX = true;
	int Height = 0;
	int Ramp = 0;
	int EndOpenSide = -1;	// >= 0 for PavedRoadEnds cap on this slice
};

// Runs the corridor planner on a strictly orthogonal sequence of clicks `ortho_way`.
Plan Build_Corridor_Plan(Land const & land, Book const & book, RoadSets const & s,
	StandingIndex const & standing, int kind, std::vector<Place> const & ortho_way)
{
	int const w = Corridor_Width(kind);

	// Single point: lay one straight slice (or slope, or oriented toward an adjacent road/bridge/tunnel).
	if (ortho_way.size() == 1) {
		Place const p = ortho_way[0];
		CellInfo const ci = Read_Cell(land, book, p.X, p.Y);
		bool along_x = true;
		if (ci.Sub.Ramp >= RAMP_WEST && ci.Sub.Ramp <= RAMP_SOUTH) {
			along_x = Side_Along_X(High_Side_Of_Ramp(ci.Sub.Ramp));
		} else {
			// Check if an adjacent NS road/bridge/tunnel prefers vertical.
			for (int side : {NORTH, SOUTH}) {
				Place const nb = Step_Side(p, side);
				RoadPiece const rp = Inspect_Road_Basic(land, book, s, nb.X, nb.Y);
				StructurePort const sp = Find_Structure_Port(land, book, s, nb.X, nb.Y);
				if ((rp.Kind == kind && (rp.Open & Side_Bit(Opposite_Side(side))) != 0)
					|| (sp.Valid && sp.Side == Opposite_Side(side))) {
					along_x = false;
					break;
				}
			}
		}
		int const trans = Snap_Corridor_Transverse(land, book, s, kind, along_x, along_x ? p.Y : p.X, {p});
		int const sx = along_x ? p.X : trans;
		int const sy = along_x ? trans : p.Y;
		int h = 0, r = 0;
		std::string why;
		std::vector<Place> bad;
		if (!Check_Corridor_Slice(land, book, s, standing, kind, sx, sy, along_x, h, r, why, bad)) {
			return Fail_Plan(why, bad);
		}
		PatchBuffer buf;
		int tid = -1;
		if (r != 0) {
			if (kind == KIND_PAVED) tid = Paved_Slope_Tile(book, s, r);
			else if (kind == KIND_DIRT) tid = Dirt_Slope_Tile(book, s, r);
			else tid = s.Wide->First + RMGRoads::SLOPES + High_Side_Of_Ramp(r);
		} else {
			if (kind == KIND_PAVED) tid = s.Paved->First + (along_x ? 0 : 1);
			else if (kind == KIND_DIRT) tid = Dirt_Tile_Id(s, along_x ? 57 : 90);
			else tid = s.Wide->First + (along_x ? 0 : 1);
		}
		if (tid < 0) return Fail_Plan("No road piece fits that slope.", bad);
		std::unordered_set<std::uint64_t> cov;
		for (int k = 0; k < w; ++k) cov.insert(Cell_Key(along_x ? sx : sx + k, along_x ? sy + k : sy));
		Clean_Overlapped_Same_Road(land, book, s, kind, buf, cov);
		buf.Stamp_Tile(land, book, tid, sx, sy, h);
		buf.Fix_Partial_Pavement(land, book, s);
		Plan plan;
		std::vector<Place> shown;
		for (int k = 0; k < w; ++k) shown.push_back({along_x ? sx : sx + k, along_x ? sy + k : sy});
		buf.Commit(land, plan, shown);
		return plan;
	}

	// Build merged orthogonal segments (folding collinear continuations and 180-degree reversals).
	std::vector<CorridorSeg> segs;
	for (std::size_t i = 1; i < ortho_way.size(); ++i) {
		Place const a = ortho_way[i - 1];
		Place const b = ortho_way[i];
		if (a == b) continue;
		bool const along_x = (a.Y == b.Y);
		int const dir = along_x ? (b.X > a.X ? EAST : WEST) : (b.Y > a.Y ? SOUTH : NORTH);
		int const trans = Snap_Corridor_Transverse(land, book, s, kind, along_x, along_x ? a.Y : a.X, {a, b});
		int const a_pos = along_x ? a.X : a.Y;
		int const b_pos = along_x ? b.X : b.Y;
		if (!segs.empty() && segs.back().AlongX == along_x && segs.back().Trans == trans) {
			if (segs.back().Dir == dir) {
				segs.back().End = b_pos;
			} else {
				// 180-degree backtrack along the same line: keep the combined span if it extends past Start, else trim.
				int const lo = std::min({segs.back().Start, segs.back().End, b_pos});
				int const hi = std::max({segs.back().Start, segs.back().End, b_pos});
				bool const fwd = (segs.back().Dir == EAST || segs.back().Dir == SOUTH);
				segs.back().Start = fwd ? lo : hi;
				segs.back().End = fwd ? hi : lo;
			}
		} else {
			segs.push_back({along_x, trans, a_pos, b_pos, dir});
		}
	}
	if (segs.empty()) return Fail_Plan("Pick a place for the road.", {});

	// Align consecutive perpendicular segments at their exact WxW corner block (x0, y0).
	// For segment i meeting segment i+1:
	//   If seg[i] is EW at y=seg[i].Trans and seg[i+1] is NS at x=seg[i+1].Trans, corner is (seg[i+1].Trans, seg[i].Trans).
	//   If seg[i] is NS at x=seg[i].Trans and seg[i+1] is EW at y=seg[i+1].Trans, corner is (seg[i].Trans, seg[i+1].Trans).
	std::vector<CorridorBlock> blocks;
	std::unordered_map<std::uint64_t, std::size_t> block_idx;
	auto add_block = [&](int bx, int by, unsigned open, bool is_end) -> std::size_t {
		std::uint64_t const k = Cell_Key(bx, by);
		auto it = block_idx.find(k);
		if (it != block_idx.end()) {
			blocks[it->second].Open |= open;
			if (!is_end) blocks[it->second].IsEnd = false;
			return it->second;
		}
		std::size_t const idx = blocks.size();
		blocks.push_back({bx, by, open, 0, is_end});
		block_idx[k] = idx;
		return idx;
	};

	// Track along-axis [lo, hi] range of straight slices for each segment (excluding corner blocks).
	struct SegRange {
		int Lo = 0;			// smallest along-axis coord of straight slices
		int Hi = -1;		// largest along-axis coord of straight slices
		bool StartJoined = false;
		bool EndJoined = false;
		bool StartHasBlock = false;
		bool EndHasBlock = false;
		int StartBlockPos = 0;
		int EndBlockPos = 0;
	};
	std::vector<SegRange> ranges(segs.size());

	for (std::size_t i = 0; i < segs.size(); ++i) {
		CorridorSeg const & seg = segs[i];
		int const step = (seg.Dir == EAST || seg.Dir == SOUTH) ? 1 : -1;
		int start_pos = seg.Start;
		int end_pos = seg.End;

		if (i > 0) {
			CorridorSeg const & prev = segs[i - 1];
			if (prev.AlongX != seg.AlongX) {
				int const bx = seg.AlongX ? prev.Trans : seg.Trans;
				int const by = seg.AlongX ? seg.Trans : prev.Trans;
				add_block(bx, by, Side_Bit(Opposite_Side(prev.Dir)) | Side_Bit(seg.Dir), false);
				ranges[i].StartHasBlock = true;
				ranges[i].StartBlockPos = seg.AlongX ? bx : by;
				start_pos = (seg.AlongX ? bx : by) + (step > 0 ? w : -1);
			}
		}
		if (i + 1 < segs.size()) {
			CorridorSeg const & next = segs[i + 1];
			if (next.AlongX != seg.AlongX) {
				int const bx = seg.AlongX ? next.Trans : seg.Trans;
				int const by = seg.AlongX ? seg.Trans : next.Trans;
				ranges[i].EndHasBlock = true;
				ranges[i].EndBlockPos = seg.AlongX ? bx : by;
				end_pos = (seg.AlongX ? bx : by) + (step > 0 ? -1 : w);
			}
		}

		// Verify the two corner blocks of this segment do not overlap or reverse past each other.
		if (ranges[i].StartHasBlock && ranges[i].EndHasBlock) {
			int const dist = std::abs(ranges[i].EndBlockPos - ranges[i].StartBlockPos);
			if (dist < w) {
				int const bx = seg.AlongX ? ranges[i].EndBlockPos : seg.Trans;
				int const by = seg.AlongX ? seg.Trans : ranges[i].EndBlockPos;
				std::vector<Place> bad;
				for (int dy = 0; dy < w; ++dy)
					for (int dx = 0; dx < w; ++dx) bad.push_back({bx + dx, by + dy});
				return Fail_Plan("Not enough room for a bend here.", bad);
			}
		}

		if ((step > 0 && start_pos <= end_pos) || (step < 0 && start_pos >= end_pos)) {
			ranges[i].Lo = std::min(start_pos, end_pos);
			ranges[i].Hi = std::max(start_pos, end_pos);
		} else {
			ranges[i].Lo = 1;
			ranges[i].Hi = 0;		// empty straight span (two bends sitting right against each other)
		}
	}

	// Check existing same-kind road / external port joins at the very start and very end of the polyline.
	auto probe_end_join = [&](std::size_t si, bool is_start) {
		CorridorSeg const & seg = segs[si];
		SegRange & rg = ranges[si];
		if ((is_start && rg.StartHasBlock) || (!is_start && rg.EndHasBlock)) return;
		if (rg.Lo > rg.Hi) return;
		int const out_side = is_start ? Opposite_Side(seg.Dir) : seg.Dir;
		int const edge_pos = (out_side == WEST || out_side == NORTH) ? rg.Lo : rg.Hi;
		int const ex = seg.AlongX ? edge_pos : seg.Trans;
		int const ey = seg.AlongX ? seg.Trans : edge_pos;

		// 1. Check if the end slice itself lands ON an existing same-kind perpendicular straight or WxW block!
		RoadPiece const on_rp = Inspect_Road_Basic(land, book, s, ex, ey);
		if (on_rp.Kind == kind && !on_rp.IsBridgeRoad && !on_rp.IsSlope) {
			bool const aligned_t = seg.AlongX ? (on_rp.OriginY == seg.Trans) : (on_rp.OriginX == seg.Trans);
			// Existing perpendicular straight (NS for EW segment, or EW for NS segment).
			bool const is_perp_straight = (seg.AlongX && (on_rp.Open == (Side_Bit(NORTH) | Side_Bit(SOUTH))))
				|| (!seg.AlongX && (on_rp.Open == (Side_Bit(EAST) | Side_Bit(WEST))));
			if (is_perp_straight && !on_rp.IsEnd) {
				int const bx = seg.AlongX ? on_rp.OriginX : seg.Trans;
				int const by = seg.AlongX ? seg.Trans : on_rp.OriginY;
				unsigned const exist_open = seg.AlongX ? (Side_Bit(NORTH) | Side_Bit(SOUTH)) : (Side_Bit(EAST) | Side_Bit(WEST));
				add_block(bx, by, exist_open | Side_Bit(Opposite_Side(out_side)), false);
				if (is_start) {rg.StartHasBlock = true; rg.StartBlockPos = seg.AlongX ? bx : by; rg.StartJoined = true;}
				else {rg.EndHasBlock = true; rg.EndBlockPos = seg.AlongX ? bx : by; rg.EndJoined = true;}
				if (out_side == WEST || out_side == NORTH) rg.Lo = (seg.AlongX ? bx : by) + w;
				else rg.Hi = (seg.AlongX ? bx : by) - 1;
				return;
			}
			// Existing WxW bend / tee / crossing / end at exact transverse alignment.
			if (aligned_t && on_rp.Width == w && on_rp.Height == w) {
				unsigned exist_open = (kind == KIND_PAVED) ? Infer_Paved_Block_Open(land, book, s, on_rp.OriginX, on_rp.OriginY, on_rp.Tile) : on_rp.Open;
				unsigned const new_open = exist_open | Side_Bit(Opposite_Side(out_side));
				// If an existing collinear end opens straight through (E|W or N|S), replace it with straight slices instead of a block.
				bool const becomes_straight = (seg.AlongX && new_open == (Side_Bit(EAST) | Side_Bit(WEST)))
					|| (!seg.AlongX && new_open == (Side_Bit(NORTH) | Side_Bit(SOUTH)));
				if (becomes_straight) {
					if (out_side == WEST || out_side == NORTH) rg.Lo = std::min(rg.Lo, seg.AlongX ? on_rp.OriginX : on_rp.OriginY);
					else rg.Hi = std::max(rg.Hi, (seg.AlongX ? on_rp.OriginX : on_rp.OriginY) + w - 1);
					if (is_start) rg.StartJoined = true; else rg.EndJoined = true;
					return;
				}
				add_block(on_rp.OriginX, on_rp.OriginY, new_open, false);
				if (is_start) {rg.StartHasBlock = true; rg.StartBlockPos = seg.AlongX ? on_rp.OriginX : on_rp.OriginY; rg.StartJoined = true;}
				else {rg.EndHasBlock = true; rg.EndBlockPos = seg.AlongX ? on_rp.OriginX : on_rp.OriginY; rg.EndJoined = true;}
				if (out_side == WEST || out_side == NORTH) rg.Lo = (seg.AlongX ? on_rp.OriginX : on_rp.OriginY) + w;
				else rg.Hi = (seg.AlongX ? on_rp.OriginX : on_rp.OriginY) - 1;
				return;
			}
			// Existing collinear end cap (PavedRoadEnds 1x3/3x1, Proad+9/10/12/13, Dirt D094 2x3): extend through it!
			if (aligned_t && on_rp.IsEnd && (on_rp.Open & Side_Bit(out_side)) != 0) {
				int const rp_lo = seg.AlongX ? on_rp.OriginX : on_rp.OriginY;
				int const rp_hi = rp_lo + (seg.AlongX ? on_rp.Width : on_rp.Height) - 1;
				if (out_side == WEST || out_side == NORTH) rg.Lo = std::min(rg.Lo, rp_lo);
				else rg.Hi = std::max(rg.Hi, rp_hi);
				if (is_start) rg.StartJoined = true; else rg.EndJoined = true;
				return;
			}
		}

		// 2. Check immediately outside the end slice in `out_side`!
		int const out_pos = edge_pos + ((out_side == EAST || out_side == SOUTH) ? 1 : -1);
		int const ox = seg.AlongX ? out_pos : seg.Trans;
		int const oy = seg.AlongX ? seg.Trans : out_pos;
		CellInfo const eci = Read_Cell(land, book, ex, ey);
		CellInfo const oci = Read_Cell(land, book, ox, oy);
		if (!eci.InBounds || !oci.InBounds) return;
		if (Level_At_Side(eci.Height, eci.Sub.Ramp, out_side) != Level_At_Side(oci.Height, oci.Sub.Ramp, Opposite_Side(out_side))) {
			return;
		}

		RoadPiece const out_rp = Inspect_Road_Basic(land, book, s, ox, oy);
		if (out_rp.Kind == kind && !out_rp.IsBridgeRoad) {
			bool const aligned_t = seg.AlongX ? (out_rp.OriginY == seg.Trans) : (out_rp.OriginX == seg.Trans);
			if (out_rp.IsSlope) {
				if (aligned_t && Side_Along_X(out_rp.HighSide) == seg.AlongX) {
					if (is_start) rg.StartJoined = true; else rg.EndJoined = true;
				}
				return;
			}
			// Adjacent perpendicular straight -> upgrade that straight into a T-junction block!
			bool const is_perp_straight = (seg.AlongX && out_rp.Open == (Side_Bit(NORTH) | Side_Bit(SOUTH)))
				|| (!seg.AlongX && out_rp.Open == (Side_Bit(EAST) | Side_Bit(WEST)));
			if (is_perp_straight && !out_rp.IsEnd) {
				int const bx = seg.AlongX ? out_rp.OriginX : seg.Trans;
				int const by = seg.AlongX ? seg.Trans : out_rp.OriginY;
				unsigned const exist_open = seg.AlongX ? (Side_Bit(NORTH) | Side_Bit(SOUTH)) : (Side_Bit(EAST) | Side_Bit(WEST));
				add_block(bx, by, exist_open | Side_Bit(Opposite_Side(out_side)), false);
				if (is_start) rg.StartJoined = true; else rg.EndJoined = true;
				return;
			}
			// Adjacent aligned WxW block (end, bend, tee, crossing) -> upgrade or extend through end!
			if (aligned_t && out_rp.Width == w && out_rp.Height == w) {
				unsigned const exist_open = (kind == KIND_PAVED) ? Infer_Paved_Block_Open(land, book, s, out_rp.OriginX, out_rp.OriginY, out_rp.Tile) : out_rp.Open;
				unsigned const new_open = exist_open | Side_Bit(Opposite_Side(out_side));
				bool const becomes_straight = (seg.AlongX && new_open == (Side_Bit(EAST) | Side_Bit(WEST)))
					|| (!seg.AlongX && new_open == (Side_Bit(NORTH) | Side_Bit(SOUTH)));
				if (becomes_straight) {
					if (out_side == WEST || out_side == NORTH) rg.Lo = out_rp.OriginX * (seg.AlongX ? 1 : 0) + out_rp.OriginY * (seg.AlongX ? 0 : 1);
					else rg.Hi = (seg.AlongX ? out_rp.OriginX : out_rp.OriginY) + w - 1;
				} else {
					add_block(out_rp.OriginX, out_rp.OriginY, new_open, false);
				}
				if (is_start) rg.StartJoined = true; else rg.EndJoined = true;
				return;
			}
			// Adjacent collinear end cap (PavedRoadEnds, Proad+9/10/12/13, Dirt D094 2x3) -> absorb into straight!
			if (aligned_t && out_rp.IsEnd && (out_rp.Open & Side_Bit(out_side)) != 0) {
				if (out_side == WEST || out_side == NORTH) rg.Lo = seg.AlongX ? out_rp.OriginX : out_rp.OriginY;
				else rg.Hi = (seg.AlongX ? out_rp.OriginX : out_rp.OriginY) + (seg.AlongX ? out_rp.Width : out_rp.Height) - 1;
				if (is_start) rg.StartJoined = true; else rg.EndJoined = true;
				return;
			}
			// Adjacent collinear straight already open toward us -> join cleanly!
			if (aligned_t && (out_rp.Open & Side_Bit(Opposite_Side(out_side))) != 0) {
				if (is_start) rg.StartJoined = true; else rg.EndJoined = true;
				return;
			}
		}

		// 3. External port (bridge head, low bridge, tunnel mouth, ramp, or another road kind).
		if (Slice_Meets_External_Port(land, book, s, kind, ex, ey, eci.Height, eci.Sub.Ramp, out_side)) {
			if (is_start) rg.StartJoined = true; else rg.EndJoined = true;
		}
	};

	probe_end_join(0, true);
	probe_end_join(segs.size() - 1, false);

	// Detect self-intersections and closed loops between non-adjacent perpendicular segments of this polyline!
	for (std::size_t i = 0; i < segs.size(); ++i) {
		for (std::size_t j = i + 2; j < segs.size(); ++j) {
			if (segs[i].AlongX == segs[j].AlongX) continue;
			std::size_t const ei = segs[i].AlongX ? i : j;
			std::size_t const ni = segs[i].AlongX ? j : i;
			int const bx = segs[ni].Trans;
			int const by = segs[ei].Trans;
			int const e_lo = std::min(segs[ei].Start, segs[ei].End);
			int const e_hi = std::max(segs[ei].Start, segs[ei].End);
			int const n_lo = std::min(segs[ni].Start, segs[ni].End);
			int const n_hi = std::max(segs[ni].Start, segs[ni].End);
			if (bx + w - 1 < e_lo || bx > e_hi || by + w - 1 < n_lo || by > n_hi) continue;
			unsigned open = 0;
			if (e_lo < bx) open |= Side_Bit(WEST);
			if (e_hi > bx + w - 1) open |= Side_Bit(EAST);
			if (n_lo < by) open |= Side_Bit(NORTH);
			if (n_hi > by + w - 1) open |= Side_Bit(SOUTH);
			if (open != 0) {
				add_block(bx, by, open, false);
				if (ei == 0 && ((segs[0].Dir == EAST && bx <= ranges[0].Lo) || (segs[0].Dir == WEST && bx + w - 1 >= ranges[0].Hi))) {
					ranges[0].StartHasBlock = true;
					ranges[0].StartJoined = true;
				}
				if (ei + 1 == segs.size() && ((segs[ei].Dir == EAST && bx + w - 1 >= ranges[ei].Hi) || (segs[ei].Dir == WEST && bx <= ranges[ei].Lo))) {
					ranges[ei].EndHasBlock = true;
					ranges[ei].EndJoined = true;
				}
				if (ni == 0 && ((segs[0].Dir == SOUTH && by <= ranges[0].Lo) || (segs[0].Dir == NORTH && by + w - 1 >= ranges[0].Hi))) {
					ranges[0].StartHasBlock = true;
					ranges[0].StartJoined = true;
				}
				if (ni + 1 == segs.size() && ((segs[ni].Dir == SOUTH && by + w - 1 >= ranges[ni].Hi) || (segs[ni].Dir == NORTH && by <= ranges[ni].Lo))) {
					ranges[ni].EndHasBlock = true;
					ranges[ni].EndJoined = true;
				}
			}
		}
	}

	// Detect mid-segment crossings with existing perpendicular same-kind straight roads or WxW blocks!
	for (std::size_t i = 0; i < segs.size(); ++i) {
		CorridorSeg const & seg = segs[i];
		SegRange const & rg = ranges[i];
		for (int pos = rg.Lo; pos <= rg.Hi; ++pos) {
			int const sx = seg.AlongX ? pos : seg.Trans;
			int const sy = seg.AlongX ? seg.Trans : pos;
			RoadPiece const rp = Inspect_Road_Basic(land, book, s, sx, sy);
			if (rp.Kind != kind || rp.IsBridgeRoad || rp.IsSlope) continue;
			bool const is_perp = (seg.AlongX && rp.Open == (Side_Bit(NORTH) | Side_Bit(SOUTH)))
				|| (!seg.AlongX && rp.Open == (Side_Bit(EAST) | Side_Bit(WEST)));
			if (is_perp && !rp.IsEnd) {
				int const bx = seg.AlongX ? rp.OriginX : seg.Trans;
				int const by = seg.AlongX ? seg.Trans : rp.OriginY;
				unsigned const seg_open = seg.AlongX ? (Side_Bit(EAST) | Side_Bit(WEST)) : (Side_Bit(NORTH) | Side_Bit(SOUTH));
				unsigned const perp_open = seg.AlongX ? (Side_Bit(NORTH) | Side_Bit(SOUTH)) : (Side_Bit(EAST) | Side_Bit(WEST));
				add_block(bx, by, seg_open | perp_open, false);
				pos = (seg.AlongX ? bx : by) + w - 1;
				continue;
			}
			bool const aligned_t = seg.AlongX ? (rp.OriginY == seg.Trans) : (rp.OriginX == seg.Trans);
			if (aligned_t && rp.Width == w && rp.Height == w && !rp.IsEnd) {
				unsigned const exist_open = (kind == KIND_PAVED) ? Infer_Paved_Block_Open(land, book, s, rp.OriginX, rp.OriginY, rp.Tile) : rp.Open;
				unsigned const seg_open = seg.AlongX ? (Side_Bit(EAST) | Side_Bit(WEST)) : (Side_Bit(NORTH) | Side_Bit(SOUTH));
				add_block(rp.OriginX, rp.OriginY, exist_open | seg_open, false);
				pos = (seg.AlongX ? rp.OriginX : rp.OriginY) + w - 1;
			}
		}
	}

	// Build a lookup of all cells occupied by WxW blocks so straight slices skip them cleanly.
	std::unordered_map<std::uint64_t, std::size_t> cell_to_block;
	auto rebuild_block_cells = [&]() {
		cell_to_block.clear();
		for (std::size_t bi = 0; bi < blocks.size(); ++bi) {
			for (int dy = 0; dy < w; ++dy)
				for (int dx = 0; dx < w; ++dx)
					cell_to_block[Cell_Key(blocks[bi].X + dx, blocks[bi].Y + dy)] = bi;
		}
	};
	rebuild_block_cells();

	// Place free end caps (for Wide W=2 and Cardinal Dirt W=2, 2x2 end blocks; for Dirt North end, 2x3 D094;
	// for Paved W=3, 1x3/3x1 PavedRoadEnds slices).
	struct DirtNorthCap {
		bool Present = false;
		int X = 0, Y = 0;
		int Height = 0;
	};
	std::vector<DirtNorthCap> dirt_n_caps;
	std::unordered_set<std::uint64_t> dirt_ncap_cells;

	auto add_free_end = [&](std::size_t si, bool is_start) {
		CorridorSeg const & seg = segs[si];
		SegRange & rg = ranges[si];
		if (is_start ? (rg.StartHasBlock || rg.StartJoined) : (rg.EndHasBlock || rg.EndJoined)) return;
		if (rg.Lo > rg.Hi) return;
		int const out_side = is_start ? Opposite_Side(seg.Dir) : seg.Dir;
		int const open_back = Opposite_Side(out_side);
		int const len = rg.Hi - rg.Lo + 1;

		if (kind == KIND_WIDE || kind == KIND_DIRT) {
			// Check if free end slice is sloped (never cap a slope with a flat end block).
			int const end_pos = (out_side == WEST || out_side == NORTH) ? rg.Lo : rg.Hi;
			CellInfo const eci = Read_Cell(land, book, seg.AlongX ? end_pos : seg.Trans, seg.AlongX ? seg.Trans : end_pos);
			if (eci.Sub.Ramp != 0) return;

			if (kind == KIND_DIRT && open_back == SOUTH) {
				// North end cap D094 is 2x3 (open South). Needs 3 flat clear rows at top of segment.
				int const req_other = (!is_start && !rg.StartHasBlock && !rg.StartJoined) ? 2 : (is_start && !rg.EndHasBlock && !rg.EndJoined ? 2 : 0);
				if (len >= 3 + req_other) {
					bool fits = true;
					int ref_h = eci.Height;
					TileShape const & nsh = book.Shape(Dirt_Tile_Id(s, 94));
					for (int dy = 0; dy < 3 && fits; ++dy) {
						for (int dx = 0; dx < 2 && fits; ++dx) {
							SubShape const * sub = nsh.At(dx, dy);
							if (!sub || !sub->Present) continue;
							int const cx = seg.Trans + dx;
							int const cy = rg.Lo + dy;
							if (cell_to_block.find(Cell_Key(cx, cy)) != cell_to_block.end()) {fits = false; break;}
							if (!Cell_Block_Reason(land, book, s, standing, cx, cy, kind, true, false).empty()) {fits = false; break;}
							CellInfo const ci = Read_Cell(land, book, cx, cy);
							if (ci.Sub.Ramp != 0 || ci.Height != ref_h) {fits = false; break;}
						}
					}
					if (fits && Dirt_Tile_Id(s, 94) >= 0) {
						dirt_n_caps.push_back({true, seg.Trans, rg.Lo, ref_h});
						for (int dy = 0; dy < 3; ++dy)
							for (int dx = 0; dx < 2; ++dx) {
								SubShape const * sub = nsh.At(dx, dy);
								if (sub && sub->Present) dirt_ncap_cells.insert(Cell_Key(seg.Trans + dx, rg.Lo + dy));
							}
						rg.Lo += 3;
					}
				}
				return;
			}

			// 2x2 end block (Wide: 11..14, Dirt: D060/D063/D097).
			int const other_need = (is_start && !rg.EndHasBlock && !rg.EndJoined)
				? (kind == KIND_DIRT && seg.Dir == NORTH ? 3 : 2)
				: (!is_start && !rg.StartHasBlock && !rg.StartJoined ? 2 : 0);
			if (len >= 2 + other_need) {
				int const bpos = (out_side == WEST || out_side == NORTH) ? rg.Lo : (rg.Hi - 1);
				int const bx = seg.AlongX ? bpos : seg.Trans;
				int const by = seg.AlongX ? seg.Trans : bpos;
				bool overlaps = false;
				for (int dy = 0; dy < 2 && !overlaps; ++dy)
					for (int dx = 0; dx < 2 && !overlaps; ++dx)
						if (cell_to_block.find(Cell_Key(bx + dx, by + dy)) != cell_to_block.end()
							|| dirt_ncap_cells.find(Cell_Key(bx + dx, by + dy)) != dirt_ncap_cells.end()) overlaps = true;
				bool all_flat = true;
				int ref_h = eci.Height;
				for (int dy = 0; dy < 2 && all_flat; ++dy)
					for (int dx = 0; dx < 2 && all_flat; ++dx) {
						CellInfo const ci = Read_Cell(land, book, bx + dx, by + dy);
						if (!ci.InBounds || ci.Sub.Ramp != 0 || ci.Height != ref_h) all_flat = false;
					}
				if (!overlaps && all_flat) {
					add_block(bx, by, Side_Bit(open_back), true);
					rebuild_block_cells();
					if (out_side == WEST || out_side == NORTH) rg.Lo += 2;
					else rg.Hi -= 2;
				}
			}
		}
	};

	add_free_end(0, true);
	add_free_end(segs.size() - 1, false);

	// Validate all blocks and straight slices + height/ramp continuity across every step!
	std::string first_why;
	std::vector<Place> bad_cells;
	for (CorridorBlock & b : blocks) {
		Check_Corridor_Block(land, book, s, standing, kind, b.X, b.Y, b.Height, first_why, bad_cells);
	}

	std::vector<CorridorSlice> slices;
	std::unordered_set<std::uint64_t> slice_seen;
	for (std::size_t i = 0; i < segs.size(); ++i) {
		CorridorSeg const & seg = segs[i];
		SegRange const & rg = ranges[i];
		bool const has_free_lo = (i == 0 && !rg.StartHasBlock && !rg.StartJoined && (seg.Dir == EAST || seg.Dir == SOUTH))
			|| (i + 1 == segs.size() && !rg.EndHasBlock && !rg.EndJoined && (seg.Dir == WEST || seg.Dir == NORTH));
		bool const has_free_hi = (i + 1 == segs.size() && !rg.EndHasBlock && !rg.EndJoined && (seg.Dir == EAST || seg.Dir == SOUTH))
			|| (i == 0 && !rg.StartHasBlock && !rg.StartJoined && (seg.Dir == WEST || seg.Dir == NORTH));

		int prev_h = 0, prev_r = 0;
		bool has_prev = false;
		int const step_pos_side = seg.AlongX ? EAST : SOUTH;

		auto check_step = [&](int h1, int r1, int h2, int r2, int p2x, int p2y) {
			if (Level_At_Side(h1, r1, step_pos_side) != Level_At_Side(h2, r2, Opposite_Side(step_pos_side))) {
				int const dh = std::abs(h1 - h2);
				if (first_why.empty()) first_why = dh >= 2 ? "A cliff blocks the road." : "The ground is not level.";
				for (int k = 0; k < w; ++k) {
					Add_Unique_Shown(bad_cells, {seg.AlongX ? p2x : p2x + k, seg.AlongX ? p2y + k : p2y});
				}
			}
		};

		for (int pos = rg.Lo; pos <= rg.Hi; ++pos) {
			int const sx = seg.AlongX ? pos : seg.Trans;
			int const sy = seg.AlongX ? seg.Trans : pos;
			auto bit = cell_to_block.find(Cell_Key(sx, sy));
			if (bit != cell_to_block.end()) {
				CorridorBlock const & blk = blocks[bit->second];
				if (has_prev) check_step(prev_h, prev_r, blk.Height, 0, sx, sy);
				prev_h = blk.Height;
				prev_r = 0;
				has_prev = true;
				pos = (seg.AlongX ? blk.X : blk.Y) + w - 1;
				continue;
			}
			int sh = 0, sr = 0;
			bool const ok = Check_Corridor_Slice(land, book, s, standing, kind, sx, sy, seg.AlongX, sh, sr, first_why, bad_cells);
			if (ok && has_prev) check_step(prev_h, prev_r, sh, sr, sx, sy);

			int end_open = -1;
			if (kind == KIND_PAVED && sr == 0 && (rg.Hi - rg.Lo + 1 >= 2 || blocks.size() > 0)) {
				if (pos == rg.Lo && has_free_lo) end_open = seg.AlongX ? EAST : SOUTH;
				else if (pos == rg.Hi && has_free_hi) end_open = seg.AlongX ? WEST : NORTH;
			}
			if (slice_seen.insert(Cell_Key(sx, sy)).second) {
				slices.push_back({sx, sy, seg.AlongX, sh, sr, end_open});
			}
			prev_h = sh;
			prev_r = sr;
			has_prev = ok;
		}
	}

	// Verify height continuity between blocks / Dirt North caps and adjacent slices or blocks.
	auto check_block_link = [&](int bx, int by, int bh, int bh_cells, int side_toward_seg) {
		int const adj_x = (side_toward_seg == EAST) ? (bx + w) : (side_toward_seg == WEST ? bx - 1 : bx);
		int const adj_y = (side_toward_seg == SOUTH) ? (by + bh_cells) : (side_toward_seg == NORTH ? by - 1 : by);
		for (CorridorSlice const & sl : slices) {
			if (sl.X == adj_x && sl.Y == adj_y && sl.AlongX == Side_Along_X(side_toward_seg)) {
				if (Level_At_Side(bh, 0, side_toward_seg) != Level_At_Side(sl.Height, sl.Ramp, Opposite_Side(side_toward_seg))) {
					int const dh = std::abs(bh - sl.Height);
					if (first_why.empty()) first_why = dh >= 2 ? "A cliff blocks the road." : "The ground is not level.";
					for (int k = 0; k < w; ++k) {
						Add_Unique_Shown(bad_cells, {sl.AlongX ? sl.X : sl.X + k, sl.AlongX ? sl.Y + k : sl.Y});
					}
				}
				break;
			}
		}
		auto adj_b = cell_to_block.find(Cell_Key(adj_x, adj_y));
		if (adj_b != cell_to_block.end()) {
			CorridorBlock const & ob = blocks[adj_b->second];
			if ((ob.X != bx || ob.Y != by) && bh != ob.Height) {
				int const dh = std::abs(bh - ob.Height);
				if (first_why.empty()) first_why = dh >= 2 ? "A cliff blocks the road." : "The ground is not level.";
				for (int dy = 0; dy < w; ++dy)
					for (int dx = 0; dx < w; ++dx) Add_Unique_Shown(bad_cells, {ob.X + dx, ob.Y + dy});
			}
		}
	};
	for (CorridorBlock const & blk : blocks) {
		for (int sd = 0; sd < 4; ++sd) {
			if ((blk.Open & Side_Bit(sd)) != 0) check_block_link(blk.X, blk.Y, blk.Height, w, sd);
		}
	}
	for (DirtNorthCap const & nc : dirt_n_caps) {
		check_block_link(nc.X, nc.Y, nc.Height, 3, SOUTH);
	}

	if (!first_why.empty()) return Fail_Plan(first_why, bad_cells);

	// Collect all covered cells to cleanly preserve/clear any overlapped multi-cell same-kind pieces.
	std::unordered_set<std::uint64_t> covered;
	std::vector<Place> shown;
	for (CorridorBlock const & b : blocks) {
		for (int dy = 0; dy < w; ++dy)
			for (int dx = 0; dx < w; ++dx) {
				covered.insert(Cell_Key(b.X + dx, b.Y + dy));
				shown.push_back({b.X + dx, b.Y + dy});
			}
	}
	for (DirtNorthCap const & nc : dirt_n_caps) {
		TileShape const & nsh = book.Shape(Dirt_Tile_Id(s, 94));
		for (int dy = 0; dy < nsh.Height; ++dy)
			for (int dx = 0; dx < nsh.Width; ++dx) {
				SubShape const * sub = nsh.At(dx, dy);
				if (sub && sub->Present) {
					covered.insert(Cell_Key(nc.X + dx, nc.Y + dy));
					shown.push_back({nc.X + dx, nc.Y + dy});
				}
			}
	}
	for (CorridorSlice const & sl : slices) {
		for (int k = 0; k < w; ++k) {
			int const cx = sl.AlongX ? sl.X : (sl.X + k);
			int const cy = sl.AlongX ? (sl.Y + k) : sl.Y;
			covered.insert(Cell_Key(cx, cy));
			shown.push_back({cx, cy});
		}
	}

	PatchBuffer buf;
	Clean_Overlapped_Same_Road(land, book, s, kind, buf, covered);

	// Stamp WxW blocks.
	for (CorridorBlock const & b : blocks) {
		int tid = -1;
		if (kind == KIND_PAVED) tid = Paved_Block_Tile(book, s, b.Open);
		else if (kind == KIND_WIDE) tid = s.Wide->First + RMGRoads::Piece_For(b.Open);
		else tid = Dirt_Block_Tile(s, b.Open);
		if (tid >= 0) buf.Stamp_Tile(land, book, tid, b.X, b.Y, b.Height);
	}

	// Stamp Dirt North caps.
	for (DirtNorthCap const & nc : dirt_n_caps) {
		int const tid = Dirt_Tile_Id(s, 94);
		if (tid >= 0) buf.Stamp_Tile(land, book, tid, nc.X, nc.Y, nc.Height);
	}

	// Stamp straight slices (packing consecutive flat slices for Dirt Road).
	if (kind == KIND_DIRT) {
		// Group contiguous flat slices along the same axis & height; stamp slopes individually.
		std::size_t idx = 0;
		while (idx < slices.size()) {
			CorridorSlice const & sl = slices[idx];
			if (sl.Ramp != 0) {
				int const tid = Dirt_Slope_Tile(book, s, sl.Ramp);
				if (tid >= 0) buf.Stamp_Tile(land, book, tid, sl.X, sl.Y, sl.Height);
				idx++;
				continue;
			}
			std::size_t end = idx + 1;
			while (end < slices.size() && slices[end].Ramp == 0 && slices[end].AlongX == sl.AlongX
				&& slices[end].Height == sl.Height) {
				int const exp_x = sl.AlongX ? (sl.X + static_cast<int>(end - idx)) : sl.X;
				int const exp_y = sl.AlongX ? sl.Y : (sl.Y + static_cast<int>(end - idx));
				if (slices[end].X != exp_x || slices[end].Y != exp_y) break;
				end++;
			}
			Pack_Dirt_Straight(land, book, s, buf, sl.X, sl.Y, sl.AlongX, static_cast<int>(end - idx), sl.Height);
			idx = end;
		}
	} else {
		for (CorridorSlice const & sl : slices) {
			int tid = -1;
			if (sl.Ramp != 0) {
				tid = (kind == KIND_PAVED)
					? Paved_Slope_Tile(book, s, sl.Ramp)
					: (s.Wide->First + RMGRoads::SLOPES + High_Side_Of_Ramp(sl.Ramp));
			} else if (kind == KIND_PAVED && sl.EndOpenSide >= 0) {
				tid = Paved_End_Tile(book, s, sl.EndOpenSide);
				if (tid < 0) tid = s.Paved->First + (sl.AlongX ? 0 : 1);
			} else {
				tid = (kind == KIND_PAVED ? s.Paved->First : s.Wide->First) + (sl.AlongX ? 0 : 1);
			}
			if (tid >= 0) buf.Stamp_Tile(land, book, tid, sl.X, sl.Y, sl.Height);
		}
	}

	buf.Fix_Partial_Pavement(land, book, s);
	Plan plan;
	buf.Commit(land, plan, shown);
	return plan;
}

Plan Plan_Corridor_Road(Land const & land, Book const & book, RoadSets const & s,
	StandingIndex const & standing, int kind, std::vector<Place> const & raw_way)
{
	std::vector<Place> way = raw_way;
	if (way.size() >= 2) {
		way.front() = Snap_Endpoint_If_Structure(land, book, s, way.front(), way[1]);
		way.back() = Snap_Endpoint_If_Structure(land, book, s, way.back(), way[way.size() - 2]);
	}

	// If every consecutive pair is cardinal, plan directly!
	bool all_cardinal = true;
	for (std::size_t i = 1; i < way.size(); ++i) {
		if (way[i].X != way[i - 1].X && way[i].Y != way[i - 1].Y) {
			all_cardinal = false;
			break;
		}
	}
	if (all_cardinal) return Build_Corridor_Plan(land, book, s, standing, kind, way);

	// Expand non-cardinal clicks with L-bends (trying H-then-V and V-then-H, preferring clean route).
	auto expand_l = [&](bool first_h) {
		std::vector<Place> out;
		out.push_back(way[0]);
		int prev_axis = first_h ? 1 : 0;
		for (std::size_t i = 1; i < way.size(); ++i) {
			Place const a = way[i - 1];
			Place const b = way[i];
			if (a == b) continue;
			if (a.X == b.X || a.Y == b.Y) {
				out.push_back(b);
				prev_axis = (a.Y == b.Y) ? 1 : 0;
			} else {
				bool const go_h = (i == 1) ? first_h : (prev_axis == 1);
				Place const mid = go_h ? Place{b.X, a.Y} : Place{a.X, b.Y};
				out.push_back(mid);
				out.push_back(b);
				prev_axis = go_h ? 0 : 1;
			}
		}
		return out;
	};

	bool const pref_h = std::abs(way[1].X - way[0].X) >= std::abs(way[1].Y - way[0].Y);
	Plan p1 = Build_Corridor_Plan(land, book, s, standing, kind, expand_l(pref_h));
	if (p1.Can()) return p1;
	Plan p2 = Build_Corridor_Plan(land, book, s, standing, kind, expand_l(!pref_h));
	if (p2.Can()) return p2;
	return p1;
}

// =============================================================================
// Diagonal Dirt Roads (pure 45-degree NE-SW / NW-SE runs and curves)
// =============================================================================

// Plans a pure 45-degree diagonal dirt road segment from `a` to `b` (|dx| == |dy| > 0).
Plan Plan_Diagonal_Dirt_Segment(Land const & land, Book const & book, RoadSets const & s,
	StandingIndex const & standing, Place a, Place b)
{
	int const steps = std::abs(b.X - a.X);
	int const sx = (b.X > a.X) ? 1 : -1;
	int const sy = (b.Y > a.Y) ? 1 : -1;
	bool const ne_sw = (sx != sy);		// (+1,-1)=NE or (-1,+1)=SW; else (+1,+1)=SE or (-1,-1)=NW

	// Normalize link chain from SW -> NE (if ne_sw) or NW -> SE (if !ne_sw).
	Place const p0 = (sx > 0) ? a : b;	// smaller X end (SW for ne_sw, NW for nw_se)
	int const step_y = ne_sw ? -1 : 1;

	struct PlacedDirt {
		int Idx;
		int OX, OY;
	};
	std::vector<PlacedDirt> pieces;

	// Choose end caps when segment is long enough (steps >= 2), unless an existing dirt piece joins at that end.
	auto link_cell = [&](int i) -> Place {return {p0.X + i, p0.Y + step_y * i};};
	int const start_out_facing = ne_sw ? 5 : 7;		// SW or NW
	int const end_out_facing = ne_sw ? 1 : 3;		// NE or SE

	auto has_dirt_at_link = [&](Place lc, int facing) -> bool {
		Place const nb = MapLand::Adjacent(lc, facing);
		RoadPiece const rp = Inspect_Road_Basic(land, book, s, nb.X, nb.Y);
		return rp.Kind == KIND_DIRT;
	};
	bool const start_joined = has_dirt_at_link(link_cell(0), start_out_facing);
	bool const end_joined = has_dirt_at_link(link_cell(steps), end_out_facing);

	int lo = 0;
	int hi = steps;
	if (!start_joined && hi - lo >= 2) {
		int const cap = ne_sw ? 47 : 80;
		DirtLinkDef const & dl = DIRT_DEFS[cap].Links[0];
		Place const lc = link_cell(lo);
		pieces.push_back({cap, lc.X - dl.DX, lc.Y - dl.DY});
		lo++;
	}
	if (!end_joined && hi - lo >= 1) {
		int const cap = ne_sw ? 44 : 77;
		DirtLinkDef const & dl = DIRT_DEFS[cap].Links[0];
		Place const lc = link_cell(hi);
		pieces.push_back({cap, lc.X - dl.DX, lc.Y - dl.DY});
		hi--;
	}

	// Pack straight diagonal segments of length 3, 2, 1 across link cells [lo .. hi].
	constexpr int NESW_STR[3] = {35, 39, 40};
	constexpr int NWSE_STR[3] = {68, 72, 73};
	constexpr int DLEN[3] = {3, 2, 1};
	int pos = lo;
	while (pos <= hi) {
		int const rem = hi - pos + 1;
		for (int i = 0; i < 3; ++i) {
			if (DLEN[i] > rem) continue;
			int const didx = ne_sw ? NESW_STR[i] : NWSE_STR[i];
			// Link index 1 is SW for NESW; link index 0 is NW for NWSE.
			DirtLinkDef const & dl = DIRT_DEFS[didx].Links[ne_sw ? 1 : 0];
			Place const lc = link_cell(pos);
			pieces.push_back({didx, lc.X - dl.DX, lc.Y - dl.DY});
			pos += DLEN[i];
			break;
		}
	}

	// Validate every present cell of every planned piece (flat, uniform height, buildable).
	std::string first_why;
	std::vector<Place> bad_cells;
	std::unordered_set<std::uint64_t> covered;
	std::vector<Place> shown;
	bool have_h = false;
	int ref_h = 0;

	for (PlacedDirt const & pd : pieces) {
		int const tid = Dirt_Tile_Id(s, pd.Idx);
		TileShape const & sh = book.Shape(tid);
		for (int dy = 0; dy < sh.Height; ++dy) {
			for (int dx = 0; dx < sh.Width; ++dx) {
				SubShape const * sub = sh.At(dx, dy);
				if (!sub || !sub->Present) continue;
				int const cx = pd.OX + dx;
				int const cy = pd.OY + dy;
				std::string const why = Cell_Block_Reason(land, book, s, standing, cx, cy, KIND_DIRT, true, false);
				if (!why.empty()) {
					if (first_why.empty()) first_why = why;
					Add_Unique_Shown(bad_cells, {cx, cy});
					continue;
				}
				CellInfo const ci = Read_Cell(land, book, cx, cy);
				if (ci.Sub.Ramp != 0) {
					if (first_why.empty()) first_why = "No road piece fits that slope.";
					Add_Unique_Shown(bad_cells, {cx, cy});
					continue;
				}
				if (!have_h) {ref_h = ci.Height; have_h = true;}
				else if (ci.Height != ref_h) {
					if (first_why.empty()) first_why = "The ground is not level.";
					Add_Unique_Shown(bad_cells, {cx, cy});
					continue;
				}
				covered.insert(Cell_Key(cx, cy));
				shown.push_back({cx, cy});
			}
		}
	}
	if (!first_why.empty()) return Fail_Plan(first_why, bad_cells);

	PatchBuffer buf;
	Clean_Overlapped_Same_Road(land, book, s, KIND_DIRT, buf, covered);
	for (PlacedDirt const & pd : pieces) {
		buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, pd.Idx), pd.OX, pd.OY, ref_h);
	}
	buf.Fix_Partial_Pavement(land, book, s);
	Plan plan;
	buf.Commit(land, plan, shown);
	return plan;
}

// Finds a 2-link DirtRoadCurve piece (0..23) connecting exactly facings f1 and f2.
int Find_Dirt_Curve(int f1, int f2) noexcept
{
	for (int i = 0; i < DIRT_CURVE_COUNT; ++i) {
		DirtPieceDef const & d = DIRT_DEFS[i];
		if (d.Count != 2) continue;
		if ((d.Links[0].Facing == f1 && d.Links[1].Facing == f2)
			|| (d.Links[0].Facing == f2 && d.Links[1].Facing == f1)) {
			return i;
		}
	}
	return -1;
}

int Facing_8_Between(Place a, Place b) noexcept
{
	int const dx = b.X - a.X;
	int const dy = b.Y - a.Y;
	if (dx == 0 && dy < 0) return 0;				// N
	if (dx > 0 && dy < 0 && dx == -dy) return 1;	// NE
	if (dx > 0 && dy == 0) return 2;				// E
	if (dx > 0 && dy > 0 && dx == dy) return 3;		// SE
	if (dx == 0 && dy > 0) return 4;				// S
	if (dx < 0 && dy > 0 && -dx == dy) return 5;	// SW
	if (dx < 0 && dy == 0) return 6;				// W
	if (dx < 0 && dy < 0 && dx == dy) return 7;		// NW
	return -1;
}

// Plans a flat multi-segment 8-direction Dirt Road chain containing at least one 45-degree diagonal segment.
// Returns false in `out_used` if a hairpin/slope requires falling back to the cardinal corridor planner.
bool Try_Plan_8Dir_Dirt(Land const & land, Book const & book, RoadSets const & s,
	StandingIndex const & standing, std::vector<Place> const & pts, Plan & out_plan)
{
	if (pts.size() < 2) return false;
	struct Seg8 {
		int Facing = 0;
		int Steps = 0;
	};
	std::vector<Seg8> segs;
	bool has_diag = false;
	for (std::size_t i = 1; i < pts.size(); ++i) {
		int const f = Facing_8_Between(pts[i - 1], pts[i]);
		if (f < 0) return false;
		if ((f & 1) != 0) has_diag = true;
		int const steps = std::max(std::abs(pts[i].X - pts[i - 1].X), std::abs(pts[i].Y - pts[i - 1].Y));
		if (!segs.empty() && segs.back().Facing == f) segs.back().Steps += steps;
		else segs.push_back({f, steps});
	}
	if (!has_diag) return false;
	if (segs.size() == 1) {
		out_plan = Plan_Diagonal_Dirt_Segment(land, book, s, standing, pts.front(), pts.back());
		return true;
	}

	// Verify every vertex turn exists in DirtRoadCurve (0..23).
	std::vector<int> curves(segs.size() - 1, -1);
	for (std::size_t i = 0; i + 1 < segs.size(); ++i) {
		int const in_f = (segs[i].Facing + 4) & 7;
		int const out_f = segs[i + 1].Facing;
		int const cidx = Find_Dirt_Curve(in_f, out_f);
		if (cidx < 0) return false;
		curves[i] = cidx;
	}

	struct PlacedDirt {
		int Idx;
		int OX, OY;
	};
	std::vector<PlacedDirt> pieces;

	auto add_straight_chain = [&](Place start_link, int facing, int count, Place & out_next_link) {
		// Choose straight piece catalog for `facing` (steps 4,3,2,1 for cardinal; 3,2,1 for diagonal).
		struct StrSpec { int Idx; int Len; };
		StrSpec cands[4] = {};
		int ncand = 0;
		if (facing == 2 || facing == 6) {
			cands[0] = {51, 4}; cands[1] = {55, 3}; cands[2] = {56, 2}; cands[3] = {57, 1}; ncand = 4;
		} else if (facing == 0 || facing == 4) {
			cands[0] = {84, 4}; cands[1] = {88, 3}; cands[2] = {89, 2}; cands[3] = {90, 1}; ncand = 4;
		} else if (facing == 1 || facing == 5) {
			cands[0] = {35, 3}; cands[1] = {39, 2}; cands[2] = {40, 1}; ncand = 3;
		} else {
			cands[0] = {68, 3}; cands[1] = {72, 2}; cands[2] = {73, 1}; ncand = 3;
		}
		int const entry_f = (facing + 4) & 7;
		Place cur = start_link;
		int rem = count;
		while (rem > 0) {
			for (int ci = 0; ci < ncand; ++ci) {
				if (cands[ci].Len > rem) continue;
				DirtPieceDef const & def = DIRT_DEFS[cands[ci].Idx];
				int in_k = (def.Links[0].Facing == entry_f) ? 0 : 1;
				int out_k = 1 - in_k;
				int const ox = cur.X - def.Links[in_k].DX;
				int const oy = cur.Y - def.Links[in_k].DY;
				pieces.push_back({cands[ci].Idx, ox, oy});
				Place const out_cell = {ox + def.Links[out_k].DX, oy + def.Links[out_k].DY};
				cur = MapLand::Adjacent(out_cell, facing);
				rem -= cands[ci].Len;
				break;
			}
		}
		out_next_link = cur;
	};

	auto end_cap_for_facing = [](int open_facing) -> int {
		constexpr int CAPS[8] = {97, 47, 63, 80, 94, 44, 60, 77};
		return CAPS[open_facing & 7];
	};

	Place cur_link = pts[0];
	// Optional start end cap (pointing forward along segs[0].Facing).
	{
		int const f0 = segs[0].Facing;
		int const cap = end_cap_for_facing(f0);
		int const cap_need = (f0 == 4) ? 3 : ((f0 & 1) ? 1 : 2);
		Place const back_nb = MapLand::Adjacent(cur_link, (f0 + 4) & 7);
		bool const start_joined = (Inspect_Road_Basic(land, book, s, back_nb.X, back_nb.Y).Kind == KIND_DIRT);
		if (!start_joined && segs[0].Steps > cap_need) {
			DirtLinkDef const & dl = DIRT_DEFS[cap].Links[0];
			// Place end cap so its link sits at the last cell of the cap span.
			Place const link_pos = (cap_need > 1)
				? Place{cur_link.X + (f0 == 2 ? cap_need - 1 : (f0 == 6 ? -(cap_need - 1) : 0)),
					cur_link.Y + (f0 == 4 ? cap_need - 1 : (f0 == 0 ? -(cap_need - 1) : 0))}
				: cur_link;
			pieces.push_back({cap, link_pos.X - dl.DX, link_pos.Y - dl.DY});
			cur_link = MapLand::Adjacent(link_pos, f0);
			segs[0].Steps -= cap_need;
		}
	}

	for (std::size_t i = 0; i < segs.size(); ++i) {
		int run_steps = segs[i].Steps;
		bool put_end_cap = false;
		int end_cap_idx = -1;
		if (i + 1 == segs.size()) {
			int const fl = segs[i].Facing;
			int const open_back = (fl + 4) & 7;
			int const cap_need = (open_back == 4) ? 3 : ((open_back & 1) ? 1 : 2);
			if (run_steps > cap_need) {
				end_cap_idx = end_cap_for_facing(open_back);
				run_steps -= cap_need;
				put_end_cap = true;
			}
		}
		Place next_link{};
		if (run_steps > 0) add_straight_chain(cur_link, segs[i].Facing, run_steps, next_link);
		else next_link = cur_link;

		if (i + 1 < segs.size()) {
			int const cidx = curves[i];
			DirtPieceDef const & cdef = DIRT_DEFS[cidx];
			int const in_f = (segs[i].Facing + 4) & 7;
			int const in_k = (cdef.Links[0].Facing == in_f) ? 0 : 1;
			int const out_k = 1 - in_k;
			int const ox = next_link.X - cdef.Links[in_k].DX;
			int const oy = next_link.Y - cdef.Links[in_k].DY;
			pieces.push_back({cidx, ox, oy});
			Place const out_cell = {ox + cdef.Links[out_k].DX, oy + cdef.Links[out_k].DY};
			cur_link = MapLand::Adjacent(out_cell, segs[i + 1].Facing);
		} else if (put_end_cap && end_cap_idx >= 0) {
			DirtLinkDef const & dl = DIRT_DEFS[end_cap_idx].Links[0];
			pieces.push_back({end_cap_idx, next_link.X - dl.DX, next_link.Y - dl.DY});
		}
	}

	// Validate all present cells (zero self-overlap, flat, uniform height, buildable).
	std::string first_why;
	std::vector<Place> bad_cells;
	std::unordered_set<std::uint64_t> covered;
	std::vector<Place> shown;
	bool have_h = false;
	int ref_h = 0;

	for (PlacedDirt const & pd : pieces) {
		int const tid = Dirt_Tile_Id(s, pd.Idx);
		if (tid < 0) return false;
		TileShape const & sh = book.Shape(tid);
		for (int dy = 0; dy < sh.Height; ++dy) {
			for (int dx = 0; dx < sh.Width; ++dx) {
				SubShape const * sub = sh.At(dx, dy);
				if (!sub || !sub->Present) continue;
				int const cx = pd.OX + dx;
				int const cy = pd.OY + dy;
				if (!covered.insert(Cell_Key(cx, cy)).second) {
					if (first_why.empty()) first_why = "Not enough room for a bend here.";
					Add_Unique_Shown(bad_cells, {cx, cy});
					continue;
				}
				std::string const why = Cell_Block_Reason(land, book, s, standing, cx, cy, KIND_DIRT, true, false);
				if (!why.empty()) {
					if (first_why.empty()) first_why = why;
					Add_Unique_Shown(bad_cells, {cx, cy});
					continue;
				}
				CellInfo const ci = Read_Cell(land, book, cx, cy);
				if (ci.Sub.Ramp != 0) {
					if (first_why.empty()) first_why = "No road piece fits that slope.";
					Add_Unique_Shown(bad_cells, {cx, cy});
					continue;
				}
				if (!have_h) {ref_h = ci.Height; have_h = true;}
				else if (ci.Height != ref_h) {
					if (first_why.empty()) first_why = "The ground is not level.";
					Add_Unique_Shown(bad_cells, {cx, cy});
					continue;
				}
				shown.push_back({cx, cy});
			}
		}
	}
	if (!first_why.empty()) {
		out_plan = Fail_Plan(first_why, bad_cells);
		return true;
	}

	PatchBuffer buf;
	Clean_Overlapped_Same_Road(land, book, s, KIND_DIRT, buf, covered);
	for (PlacedDirt const & pd : pieces) {
		buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, pd.Idx), pd.OX, pd.OY, ref_h);
	}
	buf.Fix_Partial_Pavement(land, book, s);
	out_plan = Plan{};
	buf.Commit(land, out_plan, shown);
	return true;
}

// =============================================================================
// Clear_Road: remove one road piece and fix neighbours' ends
// =============================================================================

void Clear_Road_W1_Neighbor(Land const & land, Book const & book, RoadSets const & s, PatchBuffer & buf,
	RoadPiece const & removed, int side)
{
	Place const nb = Step_Side({removed.OriginX, removed.OriginY}, side);
	RoadPiece const q = Inspect_Road_Basic(land, book, s, nb.X, nb.Y);
	if (q.Kind != removed.Kind || q.IsBridgeRoad || q.IsSlope) return;
	if ((q.Open & Side_Bit(Opposite_Side(side))) == 0) return;
	unsigned const next_open = q.Open & ~Side_Bit(Opposite_Side(side));
	if (next_open == 0) return;
	int const piece = RMGRoads::Piece_For(next_open);
	if (piece < 0) return;
	int const base = (q.Kind == KIND_NARROW) ? s.Narrow->First
		: (q.Kind == KIND_FOOTPATH ? s.Footpath->First : s.Walk[q.WalkSetIdx]->First);
	buf.Set_Raw(land, nb.X, nb.Y, base + piece, 0, Read_Cell(land, book, nb.X, nb.Y).Height);
}

void Clear_Road_Wide_Neighbor(Land const & land, Book const & book, RoadSets const & s, PatchBuffer & buf,
	RoadPiece const & removed, int side)
{
	int const sx = (side == EAST) ? (removed.OriginX + removed.Width)
		: (side == WEST ? (removed.OriginX - 1) : removed.OriginX);
	int const sy = (side == SOUTH) ? (removed.OriginY + removed.Height)
		: (side == NORTH ? (removed.OriginY - 1) : removed.OriginY);
	RoadPiece const q = Inspect_Road_Basic(land, book, s, sx, sy);
	if (q.Kind != KIND_WIDE || q.IsBridgeRoad || q.IsSlope) return;
	if ((q.Open & Side_Bit(Opposite_Side(side))) == 0) return;
	bool const aligned = Side_Along_X(side) ? (q.OriginY == removed.OriginY) : (q.OriginX == removed.OriginX);
	if (!aligned) return;
	unsigned const next_open = q.Open & ~Side_Bit(Opposite_Side(side));
	if (next_open == 0) return;
	int const qh = Read_Cell(land, book, q.OriginX, q.OriginY).Height;

	if (q.Width == 2 && q.Height == 2) {
		int const piece = RMGRoads::Piece_For(next_open);
		if (piece < 0) return;
		RMGRoads::Size const sz = RMGRoads::Piece_Size(piece, 2);
		for (int by = 0; by < 2; by += sz.Height) {
			for (int bx = 0; bx < 2; bx += sz.Width) {
				buf.Stamp_Tile(land, book, s.Wide->First + piece, q.OriginX + bx, q.OriginY + by, qh);
			}
		}
		return;
	}

	// Straight 1x2 or 2x1 becoming a 2x2 end cap: merge with the next straight slice behind q if present.
	if (q.Piece == 0 || q.Piece == 1) {
		Place const behind = Step_Side({q.OriginX, q.OriginY}, side);
		RoadPiece const r = Inspect_Road_Basic(land, book, s, behind.X, behind.Y);
		if (r.Kind == KIND_WIDE && r.Piece == q.Piece && !r.IsBridgeRoad
			&& Read_Cell(land, book, r.OriginX, r.OriginY).Height == qh) {
			int const cap_x = std::min(q.OriginX, r.OriginX);
			int const cap_y = std::min(q.OriginY, r.OriginY);
			int const cap = RMGRoads::Piece_For(Side_Bit(side));
			buf.Stamp_Tile(land, book, s.Wide->First + cap, cap_x, cap_y, qh);
		}
	}
}

void Clear_Road_Paved_Neighbor(Land const & land, Book const & book, RoadSets const & s, PatchBuffer & buf,
	RoadPiece const & removed, int side)
{
	// Scan along the entire side rim of `removed` (handles offset-row pieces like Proad+15..20 too).
	int const span = Side_Along_X(side) ? removed.Height : removed.Width;
	std::unordered_set<std::uint64_t> done;
	for (int k = 0; k < span; ++k) {
		int const sx = (side == EAST) ? (removed.OriginX + removed.Width)
			: (side == WEST ? (removed.OriginX - 1) : (removed.OriginX + k));
		int const sy = (side == SOUTH) ? (removed.OriginY + removed.Height)
			: (side == NORTH ? (removed.OriginY - 1) : (removed.OriginY + k));
		RoadPiece const q = Inspect_Road_Basic(land, book, s, sx, sy);
		if (q.Kind != KIND_PAVED || q.IsSlope || q.IsEnd) continue;
		if (!done.insert(Cell_Key(q.OriginX, q.OriginY)).second) continue;
		int const qh = Read_Cell(land, book, q.OriginX, q.OriginY).Height;

		// Straight 1x3 or 3x1 -> exact same-size PavedRoadEnds cap!
		if (q.Piece == 0 && Side_Along_X(side)) {
			int const end_tid = Paved_End_Tile(book, s, side);
			if (end_tid >= 0) buf.Stamp_Tile(land, book, end_tid, q.OriginX, q.OriginY, qh);
			continue;
		}
		if (q.Piece == 1 && !Side_Along_X(side)) {
			int const end_tid = Paved_End_Tile(book, s, side);
			if (end_tid >= 0) buf.Stamp_Tile(land, book, end_tid, q.OriginX, q.OriginY, qh);
			continue;
		}

		// 3x3 crossing / T-junction / bend -> downgrade cleanly within its exact 3x3 footprint!
		if (q.Width == 3 && q.Height == 3 && q.Piece >= 2 && q.Piece <= 8) {
			unsigned const cur_open = Infer_Paved_Block_Open(land, book, s, q.OriginX, q.OriginY, q.Tile);
			unsigned const next_open = cur_open & ~Side_Bit(Opposite_Side(side));
			if (next_open == 0) continue;
			if (next_open == (Side_Bit(EAST) | Side_Bit(WEST))) {
				for (int dx = 0; dx < 3; ++dx) buf.Stamp_Tile(land, book, s.Paved->First + 0, q.OriginX + dx, q.OriginY, qh);
			} else if (next_open == (Side_Bit(NORTH) | Side_Bit(SOUTH))) {
				for (int dy = 0; dy < 3; ++dy) buf.Stamp_Tile(land, book, s.Paved->First + 1, q.OriginX, q.OriginY + dy, qh);
			} else if (next_open == Side_Bit(WEST) || next_open == Side_Bit(EAST)) {
				int const cap = Paved_End_Tile(book, s, next_open == Side_Bit(WEST) ? WEST : EAST);
				for (int dx = 0; dx < 3; ++dx) {
					bool const is_cap = (next_open == Side_Bit(WEST) && dx == 2) || (next_open == Side_Bit(EAST) && dx == 0);
					buf.Stamp_Tile(land, book, (is_cap && cap >= 0) ? cap : (s.Paved->First + 0), q.OriginX + dx, q.OriginY, qh);
				}
			} else if (next_open == Side_Bit(NORTH) || next_open == Side_Bit(SOUTH)) {
				int const cap = Paved_End_Tile(book, s, next_open == Side_Bit(NORTH) ? NORTH : SOUTH);
				for (int dy = 0; dy < 3; ++dy) {
					bool const is_cap = (next_open == Side_Bit(NORTH) && dy == 2) || (next_open == Side_Bit(SOUTH) && dy == 0);
					buf.Stamp_Tile(land, book, (is_cap && cap >= 0) ? cap : (s.Paved->First + 1), q.OriginX, q.OriginY + dy, qh);
				}
			} else {
				buf.Stamp_Tile(land, book, Paved_Block_Tile(book, s, next_open), q.OriginX, q.OriginY, qh);
			}
		}
	}
}

void Clear_Road_Dirt_Neighbors(Land const & land, Book const & book, RoadSets const & s, PatchBuffer & buf,
	RoadPiece const & removed)
{
	DirtPieceDef const & rdef = DIRT_DEFS[removed.DirtIdx];
	std::unordered_set<std::uint64_t> done;

	for (int k = 0; k < rdef.Count; ++k) {
		Place const conn = MapLand::Adjacent({removed.OriginX + rdef.Links[k].DX, removed.OriginY + rdef.Links[k].DY}, rdef.Links[k].Facing);
		RoadPiece const q = Inspect_Road_Basic(land, book, s, conn.X, conn.Y);
		if (q.Kind != KIND_DIRT || q.IsSlope || q.DirtIdx < 0) continue;
		if (q.OriginX == removed.OriginX && q.OriginY == removed.OriginY) continue;
		if (!done.insert(Cell_Key(q.OriginX, q.OriginY)).second) continue;

		DirtPieceDef const & qdef = DIRT_DEFS[q.DirtIdx];
		int const qh = Read_Cell(land, book, q.OriginX, q.OriginY).Height;
		RMGRoad::Link kept[RMGRoad::MAX_LINKS];
		int kept_count = 0;
		for (int j = 0; j < qdef.Count; ++j) {
			Place const back = MapLand::Adjacent({q.OriginX + qdef.Links[j].DX, q.OriginY + qdef.Links[j].DY}, qdef.Links[j].Facing);
			RoadPiece const brp = Inspect_Road_Basic(land, book, s, back.X, back.Y);
			if (brp.Kind == KIND_DIRT && brp.OriginX == removed.OriginX && brp.OriginY == removed.OriginY) continue;
			kept[kept_count++] = {q.OriginX + qdef.Links[j].DX, q.OriginY + qdef.Links[j].DY, qdef.Links[j].Facing};
		}
		if (kept_count <= 0 || kept_count >= qdef.Count) continue;

		// Cardinal straight losing one end: replace strictly within its own footprint (zero bleed)!
		if (kept_count == 1 && ((q.DirtIdx >= 51 && q.DirtIdx <= 58) || (q.DirtIdx >= 84 && q.DirtIdx <= 91))) {
			int const keep_f = kept[0].Facing;
			if (keep_f == 6 && q.Width >= 2) {		// open W -> East cap
				if (q.Width == 4) {
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 56), q.OriginX, q.OriginY, qh);
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 60), q.OriginX + 2, q.OriginY, qh);
				} else if (q.Width == 3) {
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 59), q.OriginX, q.OriginY, qh);
				} else {
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 60), q.OriginX, q.OriginY, qh);
				}
				continue;
			}
			if (keep_f == 2 && q.Width >= 2) {		// open E -> West cap
				if (q.Width == 4) {
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 63), q.OriginX, q.OriginY, qh);
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 56), q.OriginX + 2, q.OriginY, qh);
				} else if (q.Width == 3) {
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 62), q.OriginX, q.OriginY, qh);
				} else {
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 63), q.OriginX, q.OriginY, qh);
				}
				continue;
			}
			if (keep_f == 0 && q.Height >= 2) {		// open N -> South cap
				if (q.Height == 4) {
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 89), q.OriginX, q.OriginY, qh);
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 97), q.OriginX, q.OriginY + 2, qh);
				} else if (q.Height == 3) {
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 90), q.OriginX, q.OriginY, qh);
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 97), q.OriginX, q.OriginY + 1, qh);
				} else {
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 97), q.OriginX, q.OriginY, qh);
				}
				continue;
			}
			if (keep_f == 4 && q.Height >= 3) {		// open S -> North cap
				if (q.Height == 4) {
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 92), q.OriginX, q.OriginY, qh);
				} else {
					buf.Clear_Piece(land, book, s, q.OriginX, q.OriginY, q.Tile);
					buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, 94), q.OriginX, q.OriginY, qh);
				}
				continue;
			}
		}

		// General DirtRoadTiles replacement via RMGRoad::Fits, strictly inside q's old footprint.
		TileShape const & qsh = book.Shape(q.Tile);
		std::unordered_set<std::uint64_t> q_cells;
		for (int dy = 0; dy < qsh.Height; ++dy)
			for (int dx = 0; dx < qsh.Width; ++dx)
				if (SubShape const * sub = qsh.At(dx, dy); sub && sub->Present)
					q_cells.insert(Cell_Key(q.OriginX + dx, q.OriginY + dy));

		int best_idx = -1;
		Place best_origin{};
		int best_cover = -1;
		for (int cidx = 0; cidx < DIRT_FLAT_TOTAL; ++cidx) {
			DirtPieceDef const & cand = DIRT_DEFS[cidx];
			if (cand.Count != kept_count) continue;
			int const ctid = Dirt_Tile_Id(s, cidx);
			if (ctid < 0) continue;
			RMGRoad::Link links[RMGRoad::MAX_LINKS];
			for (int j = 0; j < cand.Count; ++j) links[j] = {cand.Links[j].DX, cand.Links[j].DY, cand.Links[j].Facing};
			RMGSymmetry::Point org{};
			if (!RMGRoad::Fits(kept, kept_count, links, cand.Count, org)) continue;

			TileShape const & csh = book.Shape(ctid);
			if (!csh.Exists()) continue;
			bool inside = true;
			int cover = 0;
			for (int dy = 0; dy < csh.Height && inside; ++dy) {
				for (int dx = 0; dx < csh.Width && inside; ++dx) {
					SubShape const * sub = csh.At(dx, dy);
					if (!sub || !sub->Present) continue;
					if (q_cells.find(Cell_Key(org.X + dx, org.Y + dy)) == q_cells.end()) inside = false;
					else cover++;
				}
			}
			if (inside && cover > best_cover) {
				best_cover = cover;
				best_idx = cidx;
				best_origin = {org.X, org.Y};
			}
		}

		if (best_idx >= 0) {
			buf.Clear_Piece(land, book, s, q.OriginX, q.OriginY, q.Tile);
			buf.Stamp_Tile(land, book, Dirt_Tile_Id(s, best_idx), best_origin.X, best_origin.Y, qh);
		}
	}
}

} // namespace

// =============================================================================
// Public LandPlan road interface
// =============================================================================

std::vector<Choice> Road_Choices(Book const & book)
{
	RoadSets const s = RoadSets::From(book);
	std::vector<Choice> out;
	if (s.Has_Paved(book)) out.push_back({KIND_PAVED, "Paved road", s.Paved->First, -1, true});
	if (s.Has_Dirt(book)) out.push_back({KIND_DIRT, "Dirt road", s.DirtStraight->First + 21, -1, true});
	if (s.Has_Wide(book)) out.push_back({KIND_WIDE, "Wide road", s.Wide->First, -1, true});
	if (s.Has_Narrow(book)) out.push_back({KIND_NARROW, "Narrow road", s.Narrow->First, -1, true});
	if (s.Has_Footpath(book)) out.push_back({KIND_FOOTPATH, "Footpath", s.Footpath->First, -1, true});
	if (s.Has_Walkpath(book)) out.push_back({KIND_WALKPATH, "Walk path", s.Walk[0]->First, -1, true});
	return out;
}

Plan Road(Land const & land, Book const & book, int choice, std::vector<Place> const & way,
	std::vector<Standing> const & standing)
{
	RoadSets const s = RoadSets::From(book);
	if (!s.Has_Kind(book, choice)) return Fail_Plan("This theatre has no such road.", {});
	if (way.empty()) return Fail_Plan("Pick a place for the road.", {});

	// Reject out-of-bounds clicks and deduplicate consecutive identical points.
	std::vector<Place> pts;
	std::vector<Place> oob;
	for (Place const & p : way) {
		if (!land.In_Bounds(p.X, p.Y)) {
			Add_Unique_Shown(oob, p);
		} else if (pts.empty() || pts.back() != p) {
			pts.push_back(p);
		}
	}
	if (!oob.empty()) return Fail_Plan("That lies outside the map.", oob);

	StandingIndex const standing_idx(standing);
	auto finish = [&](Plan plan) -> Plan {
		if (plan.Can() && !standing_idx.Empty()) {
			for (MapLand::CellEdit const & e : plan.Cells.Edits) {
				if (char const * const st = standing_idx.At(e.X, e.Y)) {
					return Fail_Plan(st, plan.Shown);
				}
			}
		}
		return plan;
	};

	if (choice == KIND_NARROW || choice == KIND_FOOTPATH || choice == KIND_WALKPATH) {
		return finish(Plan_Road_W1(land, book, s, standing_idx, choice, pts));
	}
	if (choice == KIND_DIRT) {
		Plan diag_plan;
		if (Try_Plan_8Dir_Dirt(land, book, s, standing_idx, pts, diag_plan)) return finish(std::move(diag_plan));
	}
	return finish(Plan_Corridor_Road(land, book, s, standing_idx, choice, pts));
}

Plan Clear_Road(Land const & land, Book const & book, Place at, std::vector<Standing> const & standing)
{
	if (!land.In_Bounds(at.X, at.Y)) return Fail_Plan("That lies outside the map.", {at});
	RoadSets const s = RoadSets::From(book);
	RoadPiece const rp = Inspect_Road_Basic(land, book, s, at.X, at.Y);
	if (rp.Kind == KIND_NONE || rp.IsBridgeRoad) return Fail_Plan("There is no road there.", {at});

	PatchBuffer buf;
	buf.Clear_Piece(land, book, s, rp.OriginX, rp.OriginY, rp.Tile);

	if (rp.Kind == KIND_NARROW || rp.Kind == KIND_FOOTPATH || rp.Kind == KIND_WALKPATH) {
		for (int side = 0; side < 4; ++side) {
			if ((rp.Open & Side_Bit(side)) != 0) Clear_Road_W1_Neighbor(land, book, s, buf, rp, side);
		}
	} else if (rp.Kind == KIND_WIDE) {
		for (int side = 0; side < 4; ++side) {
			if ((rp.Open & Side_Bit(side)) != 0) Clear_Road_Wide_Neighbor(land, book, s, buf, rp, side);
		}
	} else if (rp.Kind == KIND_PAVED) {
		unsigned const open = (rp.Width == 3 && rp.Height == 3)
			? Infer_Paved_Block_Open(land, book, s, rp.OriginX, rp.OriginY, rp.Tile)
			: rp.Open;
		for (int side = 0; side < 4; ++side) {
			if ((open & Side_Bit(side)) != 0) Clear_Road_Paved_Neighbor(land, book, s, buf, rp, side);
		}
	} else if (rp.Kind == KIND_DIRT) {
		Clear_Road_Dirt_Neighbors(land, book, s, buf, rp);
	}

	Plan plan;
	buf.Commit(land, plan);
	StandingIndex const standing_idx(standing);
	if (!standing_idx.Empty()) {
		for (Place const & p : plan.Shown) {
			if (char const * const st = standing_idx.At(p.X, p.Y)) {
				return Fail_Plan(st, plan.Shown);
			}
		}
	}
	return plan;
}

}
