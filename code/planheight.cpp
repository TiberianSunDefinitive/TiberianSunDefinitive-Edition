// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landbrush.h"

#include "halfcliff.h"
#include "isotype.hh"
#include "overlay.hh"
#include "pavelevel.h"
#include "ramp.hh"
#include "rampcorners.h"
#include "rmgramps.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace LandBrush {

namespace {

using LandPlan::Book;
using LandPlan::SubShape;
using LandPlan::TileSet;
using LandPlan::TileShape;

constexpr int SIDE_DX[4] = {0, 1, 0, -1};		// N, E, S, W
constexpr int SIDE_DY[4] = {-1, 0, 1, 0};

// Corner offsets matching RampCorners (rampcorners.h:13-15) and PaveLevel (pavelevel.h:24-26).
constexpr int CORNER_DX[4] = {0, 1, 1, 0};
constexpr int CORNER_DY[4] = {0, 0, 1, 1};

// CliffBackImpassability offsets matching cell.cpp:1575-1580 and pavelevel.h:270-271.
constexpr int FULL_BACK_DX[6] = {0, -1, 2, 1, -1, 1};
constexpr int FULL_BACK_DY[6] = {-1, 0, 2, 1, 1, -1};
constexpr int HALF_CLIFF_SKIP = 2;

constexpr int LATGEN_CASES = 16;
constexpr int BOX_PAD = MAX_HEIGHT + 2;

enum StandingBits : std::uint8_t {
	STAND_NONE = 0,
	STAND_BUILDING = 1u << 0,
	STAND_TREE = 1u << 1,
	STAND_UNIT = 1u << 2,
	STAND_OTHER = 1u << 3,
};

// Ordered by user-facing specificity (lower enum value wins when two pinned cells share a vertex).
enum PinReason : std::uint8_t {
	PIN_NONE = 0,
	PIN_CLIFF,
	PIN_BRIDGE,
	PIN_TUNNEL,
	PIN_BUILDING,
	PIN_TREE,
	PIN_WALL,
	PIN_RAIL,
	PIN_ROAD,
	PIN_SHORE,
	PIN_WATER,
	PIN_OVERLAY,
	PIN_OTHER_STAND,
	PIN_NON_MORPH,
	PIN_EDGE,
};

char const * Pin_Message(PinReason r) noexcept
{
	switch (r) {
	case PIN_CLIFF:       return "A cliff is in the way.";
	case PIN_BRIDGE:      return "A bridge is in the way.";
	case PIN_TUNNEL:      return "A tunnel is in the way.";
	case PIN_BUILDING:    return "A building is in the way.";
	case PIN_TREE:        return "A tree is in the way.";
	case PIN_WALL:        return "A wall is in the way.";
	case PIN_RAIL:        return "A railway is in the way.";
	case PIN_ROAD:        return "A road is in the way.";
	case PIN_SHORE:       return "A shore is in the way.";
	case PIN_WATER:       return "Water is in the way.";
	case PIN_OVERLAY:     return "Something is in the way.";
	case PIN_OTHER_STAND: return "Something is in the way.";
	case PIN_NON_MORPH:   return "This ground cannot be raised or lowered.";
	case PIN_EDGE:        return "Too close to the map edge.";
	default:              return "Ground cannot be reshaped here.";
	}
}

unsigned char Lower_Ascii(char ch) noexcept
{
	unsigned char const u = static_cast<unsigned char>(ch);
	return (u >= 'A' && u <= 'Z') ? static_cast<unsigned char>(u + ('a' - 'A')) : u;
}

bool Equals_NoCase(std::string_view a, std::string_view b) noexcept
{
	if (a.size() != b.size()) return false;
	for (std::size_t i = 0; i < a.size(); ++i) {
		if (Lower_Ascii(a[i]) != Lower_Ascii(b[i])) return false;
	}
	return true;
}

bool Starts_With_NoCase(std::string_view s, std::string_view prefix) noexcept
{
	if (prefix.size() > s.size()) return false;
	return Equals_NoCase(s.substr(0, prefix.size()), prefix);
}

bool In_Set(TileSet const * set, int tile) noexcept
{
	return set != nullptr && set->First >= 0 && set->Count > 0 && tile >= set->First && tile < set->First + set->Count;
}

TileSet const * Set_Of_Tile(Book const & base, int tile) noexcept
{
	if (tile < 0 || tile == MapLand::TILE_NONE) return nullptr;
	for (TileSet const & ts : base.Sets) {
		if (ts.First >= 0 && ts.Count > 0 && tile >= ts.First && tile < ts.First + ts.Count) {
			return &ts;
		}
	}
	return nullptr;
}

int Further_Set_Of(Book const & base, int tile) noexcept
{
	int const f = HalfCliff::Further_Of_Tile(tile);
	if (f < 0) return -1;
	TileSet const * const ts = base.Set(HalfCliff::FURTHER_SETS[f].Set);
	if (ts == nullptr || tile < ts->First || tile >= ts->First + ts->Count) return -1;
	return f;
}

SubShape Sub_Of(Book const & base, int tile, std::uint8_t subtile)
{
	if (tile == MapLand::TILE_NONE || tile < 0) return SubShape{true, 0, Ground::CLEAR, 0};
	TileShape const & sh = base.Shape(tile);
	if (!sh.Exists() || subtile >= sh.Subs.size() || !sh.Subs[subtile].Present) {
		return SubShape{true, 0, Ground::CLEAR, 0};
	}
	return sh.Subs[subtile];
}

int Clear_Tile_Id(Book const & base)
{
	TileSet const * const cs = base.Set("ClearTile");
	return (cs != nullptr && cs->First >= 0) ? cs->First : 0;
}

bool Is_Tiberium_Overlay(std::int32_t ov) noexcept
{
	return (ov >= OVERLAY_LARGE_TIBERIUM01 && ov <= OVERLAY_LARGE_TIBERIUM12)
		|| (ov >= OVERLAY_TIBERIUM01 && ov <= OVERLAY_TIBERIUM20)
		|| (ov >= OVERLAY_TIBERIUM2_01 && ov <= OVERLAY_TIBERIUM2_20)
		|| (ov >= OVERLAY_TIBERIUM3_01 && ov <= OVERLAY_TIBERIUM3_20);
}

bool Is_Bridge_Overlay(std::int32_t ov) noexcept
{
	if (ov == MapLand::OVERLAY_NONE) return false;
	OverlayType const t = static_cast<OverlayType>(ov);
	return Overlay_Is_High_Deck(t) || Overlay_Is_Any_Low_Bridge(t) || Low_Bridge_End_Index(t) != 0;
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

bool Is_Under_High_Bridge_Strip(Land const & land, int x, int y) noexcept
{
	auto check_ew = [&](int dy, int min_lanes) -> bool {
		MapLand::Cell const * const c = land.Get(x, y + dy);
		if (c == nullptr || c->Overlay == MapLand::OVERLAY_NONE) return false;
		OverlayType const ov = static_cast<OverlayType>(c->Overlay);
		if (ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2 || ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2) {
			return c->OverlayData < OVERLAYDATA_BRIDGE_NS_FULL1 && 3 >= min_lanes;
		}
		if (ov == OVERLAY_HIGHBRIDGE_TWO_EW) return 2 >= min_lanes;
		if (ov == OVERLAY_HIGHBRIDGE_TRUSS_EW) return 1 >= min_lanes;
		return false;
	};
	auto check_ns = [&](int dx, int min_lanes) -> bool {
		MapLand::Cell const * const c = land.Get(x + dx, y);
		if (c == nullptr || c->Overlay == MapLand::OVERLAY_NONE) return false;
		OverlayType const ov = static_cast<OverlayType>(c->Overlay);
		if (ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2 || ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2) {
			return c->OverlayData >= OVERLAYDATA_BRIDGE_NS_FULL1 && 3 >= min_lanes;
		}
		if (ov == OVERLAY_HIGHBRIDGE_TWO_NS) return 2 >= min_lanes;
		if (ov == OVERLAY_HIGHBRIDGE_TRUSS_NS) return 1 >= min_lanes;
		return false;
	};
	// Matches Set_Under_Bridge + smartdeform.cpp:199-205 (+1 south of EW strip, +1 east of NS strip).
	if (check_ew(1, 1) || check_ew(2, 2) || check_ew(-1, 1) || check_ew(-2, 3)) return true;
	if (check_ns(1, 1) || check_ns(2, 2) || check_ns(-1, 1) || check_ns(-2, 3)) return true;
	return false;
}

bool Has_Tube_At(Land const & land, int x, int y) noexcept
{
	Place const p{x, y};
	for (MapLand::Tube const & t : land.Tubes()) {
		if (t.Enter == p || t.Exit == p) return true;
	}
	return false;
}

struct TheatreSets {
	TileSet const * Clear = nullptr;
	TileSet const * Rough = nullptr;
	TileSet const * ClearToRough = nullptr;
	TileSet const * Sand = nullptr;
	TileSet const * ClearToSand = nullptr;
	TileSet const * Green = nullptr;
	TileSet const * ClearToGreen = nullptr;
	TileSet const * Pave = nullptr;
	TileSet const * MiscPave = nullptr;
	TileSet const * ClearToPave = nullptr;
	TileSet const * Medians = nullptr;
	TileSet const * PavedRoads = nullptr;
	TileSet const * PavedRoadEnds = nullptr;
	TileSet const * PavedRoadSlopes = nullptr;
	TileSet const * DirtRoadCurve = nullptr;
	TileSet const * DirtRoadJunction = nullptr;
	TileSet const * DirtRoadStraight = nullptr;
	TileSet const * DirtRoadSlopes = nullptr;
	TileSet const * RampBase = nullptr;
	TileSet const * RampSmooth = nullptr;
	TileSet const * Water = nullptr;
	TileSet const * DryRiver = nullptr;
	TileSet const * Swamp = nullptr;
	TileSet const * WaterToSwamp = nullptr;
	TileSet const * Crystal = nullptr;
	TileSet const * ClearToCrystal = nullptr;
	TileSet const * CrystalCliff = nullptr;
	TileSet const * BlueMold = nullptr;
	TileSet const * ClearToBlueMold = nullptr;
	TileSet const * BeachPiece = nullptr;
	TileSet const * Cliff = nullptr;
	TileSet const * HalfCliff = nullptr;
	TileSet const * HalfCliffRamps = nullptr;
	TileSet const * WaterCliffs = nullptr;
	TileSet const * WaterCaves = nullptr;
	TileSet const * DestroyableCliffs = nullptr;
	TileSet const * SlopeSetPieces = nullptr;
	TileSet const * CliffRamps = nullptr;
	TileSet const * WaterfallN = nullptr;
	TileSet const * WaterfallE = nullptr;
	TileSet const * WaterfallS = nullptr;
	TileSet const * WaterfallW = nullptr;
	TileSet const * Shore = nullptr;
	TileSet const * DryShore = nullptr;
	TileSet const * Bridge = nullptr;
	TileSet const * TrainBridge = nullptr;
	TileSet const * NarrowBridge = nullptr;
	TileSet const * MonorailSlopes = nullptr;
	TileSet const * Tunnels = nullptr;
	TileSet const * TrackTunnels = nullptr;
	TileSet const * DirtTunnels = nullptr;
	TileSet const * DirtTrackTunnels = nullptr;

	static TheatreSets From(Book const & base)
	{
		TheatreSets s;
		s.Clear = base.Set("ClearTile");
		s.Rough = base.Set("RoughTile");
		s.ClearToRough = base.Set("ClearToRoughLat");
		s.Sand = base.Set("SandTile");
		s.ClearToSand = base.Set("ClearToSandLat");
		s.Green = base.Set("GreenTile");
		s.ClearToGreen = base.Set("ClearToGreenLat");
		s.Pave = base.Set("PaveTile");
		s.MiscPave = base.Set("MiscPaveTile");
		s.ClearToPave = base.Set("ClearToPaveLat");
		s.Medians = base.Set("Medians");
		s.PavedRoads = base.Set("PavedRoads");
		s.PavedRoadEnds = base.Set("PavedRoadEnds");
		s.PavedRoadSlopes = base.Set("PavedRoadSlopes");
		s.DirtRoadCurve = base.Set("DirtRoadCurve");
		s.DirtRoadJunction = base.Set("DirtRoadJunction");
		s.DirtRoadStraight = base.Set("DirtRoadStraight");
		s.DirtRoadSlopes = base.Set("DirtRoadSlopes");
		s.RampBase = base.Set("RampBase");
		s.RampSmooth = base.Set("RampSmooth");
		s.Water = base.Set("WaterSet");
		s.DryRiver = base.Set("DryRiverSet");
		s.Swamp = base.Set("SwampTile");
		s.WaterToSwamp = base.Set("WaterToSwampLat");
		s.Crystal = base.Set("CrystalTile");
		s.ClearToCrystal = base.Set("ClearToCrystalLat");
		s.CrystalCliff = base.Set("CrystalCliff");
		s.BlueMold = base.Set("BlueMoldTile");
		s.ClearToBlueMold = base.Set("ClearToBlueMoldLat");
		s.BeachPiece = base.Set("BeachPieceSet");
		s.Cliff = base.Set("CliffSet");
		s.HalfCliff = base.Set("HalfCliffSet") ? base.Set("HalfCliffSet") : base.Set(HalfCliff::CLIFF_SET);
		s.HalfCliffRamps = base.Set("HalfCliffRamps") ? base.Set("HalfCliffRamps") : base.Set(HalfCliff::RAMP_SET);
		s.WaterCliffs = base.Set("WaterCliffs");
		s.WaterCaves = base.Set("WaterCaves");
		s.DestroyableCliffs = base.Set("DestroyableCliffs");
		s.SlopeSetPieces = base.Set("SlopeSetPieces");
		s.CliffRamps = base.Set("CliffRamps");
		s.WaterfallN = base.Set("WaterfallNorth");
		s.WaterfallE = base.Set("WaterfallEast");
		s.WaterfallS = base.Set("WaterfallSouth");
		s.WaterfallW = base.Set("WaterfallWest");
		s.Shore = base.Set("ShorePieces");
		s.DryShore = base.Set("DryShoreSet");
		s.Bridge = base.Set("BridgeSet");
		s.TrainBridge = base.Set("TrainBridgeSet");
		s.NarrowBridge = base.Set("NarrowBridgeSet") ? base.Set("NarrowBridgeSet") : base.Set(102);
		s.MonorailSlopes = base.Set("MonorailSlopes");
		s.Tunnels = base.Set("Tunnels");
		s.TrackTunnels = base.Set("TrackTunnels");
		s.DirtTunnels = base.Set("DirtTunnels");
		s.DirtTrackTunnels = base.Set("DirtTrackTunnels");
		return s;
	}
};

bool Is_Bridge_Tile(Book const & base, TheatreSets const & ts, int tile) noexcept
{
	if (In_Set(ts.Bridge, tile) || In_Set(ts.TrainBridge, tile) || In_Set(ts.NarrowBridge, tile)) return true;
	int const f = Further_Set_Of(base, tile);
	return f == HalfCliff::FURTHER_SMALL_BRIDGES || f == HalfCliff::FURTHER_SUSPENSION_BRIDGES;
}

bool Is_Tunnel_Tile(Book const & base, TheatreSets const & ts, int tile, SubShape const & sub) noexcept
{
	if (sub.Kind == Ground::TUNNEL) return true;
	if (In_Set(ts.Tunnels, tile) || In_Set(ts.TrackTunnels, tile)
		|| In_Set(ts.DirtTunnels, tile) || In_Set(ts.DirtTrackTunnels, tile)) return true;
	int const f = Further_Set_Of(base, tile);
	if (f == HalfCliff::FURTHER_LIT_ROAD_TUNNELS || f == HalfCliff::FURTHER_ROCK_ROAD_TUNNELS
		|| f == HalfCliff::FURTHER_STONE_RAIL_TUNNELS || f == HalfCliff::FURTHER_LIT_RAIL_TUNNELS
		|| HalfCliff::Is_ElevRail_Tunnel(f)) return true;
	if (TileSet const * const set = Set_Of_Tile(base, tile)) {
		if (Equals_NoCase(set->Name, "Tunnel Side")) return true;
	}
	return false;
}

bool Is_Road_Tile(Book const & base, TheatreSets const & ts, int tile) noexcept
{
	if (In_Set(ts.PavedRoads, tile) || In_Set(ts.PavedRoadEnds, tile)
		|| In_Set(ts.PavedRoadSlopes, tile) || In_Set(ts.Medians, tile)
		|| In_Set(ts.DirtRoadCurve, tile) || In_Set(ts.DirtRoadJunction, tile)
		|| In_Set(ts.DirtRoadStraight, tile) || In_Set(ts.DirtRoadSlopes, tile)) {
		return true;
	}
	int const f = Further_Set_Of(base, tile);
	if (f == HalfCliff::FURTHER_WIDE_ROADS || f == HalfCliff::FURTHER_NARROW_ROADS
		|| f == HalfCliff::FURTHER_FOOTPATHS || HalfCliff::Is_Walk_Path(f)
		|| HalfCliff::Is_Crosswalk_Set(f)) {
		return true;
	}
	if (ts.PavedRoadSlopes == nullptr) {
		if (TileSet const * const set = Set_Of_Tile(base, tile)) {
			if (Equals_NoCase(set->Name, "Paved Road Slopes")) return true;
		}
	}
	return false;
}

bool Is_Cliff_Tile(Book const & base, LandBrush::Book const & book, TheatreSets const & ts, int tile) noexcept
{
	if (tile == MapLand::TILE_NONE || tile < 0) return false;
	if (In_Set(ts.Cliff, tile) || In_Set(ts.HalfCliff, tile) || In_Set(ts.HalfCliffRamps, tile)
		|| In_Set(ts.WaterCliffs, tile) || In_Set(ts.WaterCaves, tile)
		|| In_Set(ts.DestroyableCliffs, tile) || In_Set(ts.SlopeSetPieces, tile)
		|| In_Set(ts.CliffRamps, tile) || In_Set(ts.CrystalCliff, tile)
		|| In_Set(ts.WaterfallN, tile) || In_Set(ts.WaterfallE, tile)
		|| In_Set(ts.WaterfallS, tile) || In_Set(ts.WaterfallW, tile)) {
		return true;
	}
	int const f = Further_Set_Of(base, tile);
	if (f >= 0) {
		if (f == HalfCliff::FURTHER_RETAINING_WALLS || HalfCliff::Is_Slope_Rock(f)
			|| f == HalfCliff::FURTHER_CURVED_RAMPS || f == HalfCliff::FURTHER_BREAKABLE_SLOPES
			|| f == HalfCliff::FURTHER_SLOPE_FLANKS) {
			return true;
		}
		if (f == HalfCliff::FURTHER_CREEKS) {
			int const piece = tile - HalfCliff::FURTHER_SETS[f].FirstTile;
			if (HalfCliff::Plain_Piece(f, piece).Set == HalfCliff::PlainSet::CLIFF) return true;
		}
	}
	if (book.Cliff_Of(tile) != nullptr) return true;
	return false;
}

bool Is_Shore_Tile(Book const & base, LandBrush::Book const & book, TheatreSets const & ts, int tile) noexcept
{
	if (tile == MapLand::TILE_NONE || tile < 0) return false;
	if (In_Set(ts.Shore, tile) || In_Set(ts.DryShore, tile)) return true;
	int const f = Further_Set_Of(base, tile);
	if (f == HalfCliff::FURTHER_SEA_WALLS || f == HalfCliff::FURTHER_SEA_PATHS
		|| f == HalfCliff::FURTHER_QUAYS || f == HalfCliff::FURTHER_CREEKS) {
		return true;
	}
	if (book.Shore_Of(tile) != nullptr) return true;
	return false;
}

bool Is_Half_Cliff_Rock(Book const & base, TheatreSets const & ts, int tile, std::uint8_t subtile, SubShape const & sub) noexcept
{
	if (sub.Kind != Ground::ROCK || tile == MapLand::TILE_NONE || tile < 0) return false;
	if (In_Set(ts.HalfCliff, tile) || In_Set(ts.HalfCliffRamps, tile)) return true;
	int const f = Further_Set_Of(base, tile);
	if (f < 0) return false;
	int const piece = tile - HalfCliff::FURTHER_SETS[f].FirstTile;
	if (f == HalfCliff::FURTHER_RETAINING_WALLS || HalfCliff::Is_Half_Slope(f)) return true;
	if (f == HalfCliff::FURTHER_CURVED_RAMPS) return RMGRamps::Is_Half_Bank_Cell(piece, subtile);
	if (f == HalfCliff::FURTHER_BREAKABLE_SLOPES) {
		return piece >= 0 && piece < HalfCliff::BREAKABLE_USED_COUNT && !HalfCliff::Is_Breakable_Full(piece);
	}
	if (f == HalfCliff::FURTHER_SLOPE_FLANKS) {
		return piece >= 0 && piece < HalfCliff::BREAKABLE_USED_COUNT && !HalfCliff::Is_Flank_Full(piece);
	}
	if (HalfCliff::Slide_Face_Levels(f, piece, subtile) == HalfCliff::LEVELS) return true;
	return false;
}

bool Is_Morphable_Tile(Book const & base, LandBrush::Book const & book, int tile) noexcept
{
	if (tile == MapLand::TILE_NONE || tile < 0) return true;
	TileShape const & sh = base.Shape(tile);
	if (sh.Exists() && (sh.Width > 1 || sh.Height > 1)) return false;
	TileSet const * const set = Set_Of_Tile(base, tile);
	if (set == nullptr) return false;
	SetMeta const * const meta = book.Meta(set->Number);
	if (meta != nullptr) return meta->Morphable;
	// Fallback when Book::Sets was not populated: allow ClearTile and RampBase/RampSmooth only.
	if (In_Set(base.Set("ClearTile"), tile) || In_Set(base.Set("RampBase"), tile)
		|| In_Set(base.Set("RampSmooth"), tile)) return true;
	return false;
}

std::uint8_t Classify_Standing(std::string_view section) noexcept
{
	if (Equals_NoCase(section, "Structures")) return STAND_BUILDING;
	if (Equals_NoCase(section, "Terrain")) return STAND_TREE;
	if (Equals_NoCase(section, "Units") || Equals_NoCase(section, "Infantry") || Equals_NoCase(section, "Aircraft")) {
		return STAND_UNIT;
	}
	return STAND_OTHER;
}

struct LocalStanding {
	int X0 = 0, Y0 = 0, W = 0, H = 0;
	std::vector<std::uint8_t> Bits;

	void Build(std::vector<Standing> const & list, int x0, int y0, int x1, int y1)
	{
		X0 = x0;
		Y0 = y0;
		W = std::max(0, x1 - x0 + 1);
		H = std::max(0, y1 - y0 + 1);
		Bits.clear();
		if (list.empty() || W <= 0 || H <= 0) return;
		Bits.assign(static_cast<std::size_t>(W * H), STAND_NONE);
		for (Standing const & s : list) {
			std::uint8_t const b = Classify_Standing(s.Section);
			for (Place const & p : s.Cells) {
				if (p.X >= x0 && p.X <= x1 && p.Y >= y0 && p.Y <= y1) {
					Bits[static_cast<std::size_t>((p.Y - Y0) * W + (p.X - X0))] |= b;
				}
			}
		}
	}

	std::uint8_t At(int x, int y) const noexcept
	{
		if (Bits.empty() || x < X0 || y < Y0 || x >= X0 + W || y >= Y0 + H) return STAND_NONE;
		return Bits[static_cast<std::size_t>((y - Y0) * W + (x - X0))];
	}
};

PinReason Classify_Pin(Land const & land, Book const & base, LandBrush::Book const & book,
	TheatreSets const & ts, LocalStanding const & stand, int x, int y) noexcept
{
	if (!land.In_Bounds(x, y)) return PIN_EDGE;
	MapLand::Cell const * const c = land.Get(x, y);
	if (c == nullptr) return PIN_EDGE;

	if (Is_Bridge_Overlay(c->Overlay) || Is_Under_High_Bridge_Strip(land, x, y) || Is_Bridge_Tile(base, ts, c->Tile)) {
		return PIN_BRIDGE;
	}
	SubShape const sub = Sub_Of(base, c->Tile, c->SubTile);
	if (Has_Tube_At(land, x, y) || Is_Tunnel_Tile(base, ts, c->Tile, sub)) return PIN_TUNNEL;
	if (Is_Wall_Overlay(c->Overlay)) return PIN_WALL;
	if (Is_Rail_Overlay(c->Overlay) || In_Set(ts.MonorailSlopes, c->Tile) || sub.Kind == Ground::RAIL) return PIN_RAIL;
	if (c->Overlay != MapLand::OVERLAY_NONE && !Is_Tiberium_Overlay(c->Overlay)) return PIN_OVERLAY;

	std::uint8_t const sb = stand.At(x, y);
	if ((sb & STAND_BUILDING) != 0) return PIN_BUILDING;
	if ((sb & STAND_TREE) != 0) return PIN_TREE;
	if ((sb & STAND_OTHER) != 0) return PIN_OTHER_STAND;

	if (Is_Cliff_Tile(base, book, ts, c->Tile)) return PIN_CLIFF;
	if (Is_Shore_Tile(base, book, ts, c->Tile)) return PIN_SHORE;
	if (Is_Road_Tile(base, ts, c->Tile)) return PIN_ROAD;
	if (In_Set(ts.Water, c->Tile) || In_Set(ts.DryRiver, c->Tile) || In_Set(ts.Swamp, c->Tile)
		|| In_Set(ts.WaterToSwamp, c->Tile) || sub.Kind == Ground::WATER) {
		return PIN_WATER;
	}
	if (!Is_Morphable_Tile(base, book, c->Tile)) return PIN_NON_MORPH;
	if (sub.Ramp >= RAMP_STEEP_NW && sub.Ramp <= RAMP_STEEP_SW) return PIN_NON_MORPH;
	return PIN_NONE;
}

// Finds the stock LatFamily whose PlainSet underlies a Generated LATGEN family.
LatFamily const * Stock_Plain_Of_Generated(LandBrush::Book const & book, LatFamily const & gen) noexcept
{
	if (!gen.Generated) return &gen;
	if (gen.SlopeSet >= 0) {
		for (LatFamily const & s : book.LatFamilies) {
			if (!s.Generated && s.SlopeSet == gen.SlopeSet) return &s;
		}
	}
	for (LatFamily const & s : book.LatFamilies) {
		if (s.Generated || s.Name.empty()) continue;
		if (Starts_With_NoCase(gen.Name, s.Name) && gen.Name.size() > s.Name.size()) {
			char const sep = gen.Name[s.Name.size()];
			if (sep == '/' || sep == ' ' || sep == '-') return &s;
		}
	}
	return nullptr;
}

bool LatGen_Same_Ground(Book const & base, LandBrush::Book const & book, LatFamily const & fam, int nb) noexcept
{
	if (fam.LatFirst >= 0 && nb >= fam.LatFirst && nb < fam.LatFirst + LATGEN_CASES) return true;
	if (fam.SlopeSet >= 0 && In_Set(base.Set(fam.SlopeSet), nb)) return true;
	LatFamily const * const stock = Stock_Plain_Of_Generated(book, fam);
	if (stock != nullptr) {
		if (nb == stock->PlainTile) return true;
		if (stock->LatFirst >= 0 && nb >= stock->LatFirst && nb < stock->LatFirst + LATGEN_CASES) return true;
		if (stock->SlopeSet >= 0 && In_Set(base.Set(stock->SlopeSet), nb)) return true;
	}
	return false;
}

bool LatGen_Joins(Book const & base, LandBrush::Book const & book, int tile, int plain_tile) noexcept
{
	if (plain_tile < 0 || tile < 0 || tile == MapLand::TILE_NONE) return false;
	for (LatFamily const & f : book.LatFamilies) {
		if (!f.Generated) {
			if (f.PlainTile == plain_tile && f.SlopeSet >= 0 && In_Set(base.Set(f.SlopeSet), tile)) {
				return true;
			}
		} else if (f.LatFirst >= 0 && tile >= f.LatFirst && tile < f.LatFirst + LATGEN_CASES) {
			if (TileSet const * const bs = base.Set(f.BaseSet)) {
				if (bs->First == plain_tile) return true;
			}
			LatFamily const * const stock = Stock_Plain_Of_Generated(book, f);
			if (stock != nullptr && stock->PlainTile == plain_tile) return true;
		}
	}
	return false;
}

// Identifies the morphable LatFamily of a cell (including its SlopeSet) so Height preserves ground type.
LatFamily const * Morphable_Family_Of_Tile(Book const & base, LandBrush::Book const & book, int tile) noexcept
{
	if (tile == MapLand::TILE_NONE || tile < 0) return nullptr;
	// Check exact flat/LAT membership first (so Generated Sand/Green matches itself before stock Sand via SlopeSet).
	for (LatFamily const & fam : book.LatFamilies) {
		if (!fam.Morphable) continue;
		if (tile == fam.PlainTile) return &fam;
		if (fam.LatFirst >= 0 && tile >= fam.LatFirst && tile < fam.LatFirst + LATGEN_CASES) return &fam;
	}
	// Then check SlopeSet membership (preferring stock family over Generated family).
	for (LatFamily const & fam : book.LatFamilies) {
		if (fam.Generated || fam.SlopeSet < 0) continue;
		if (In_Set(base.Set(fam.SlopeSet), tile)) return &fam;
	}
	for (LatFamily const & fam : book.LatFamilies) {
		if (!fam.Generated || fam.SlopeSet < 0) continue;
		if (In_Set(base.Set(fam.SlopeSet), tile)) return &fam;
	}
	return nullptr;
}

// Exact replica of CellClass::Fixup_LAT (cell.cpp:1004-1356).
template<typename GetCell>
bool Compute_Fixup_LAT(Book const & base, LandBrush::Book const & book, TheatreSets const & ts,
	GetCell const & get_cell, int x, int y, std::int32_t & out_tile)
{
	MapLand::Cell const cur_cell = get_cell(x, y);
	if (!cur_cell.Present && cur_cell.Tile == MapLand::TILE_NONE) return false;
	std::int32_t const old = cur_cell.Tile;
	if (old == MapLand::TILE_NONE || old < 0) return false;
	if (HalfCliff::Is_Walk_Path(Further_Set_Of(base, old))) return false;

	std::int32_t cur = old;
	auto nb_cell = [&](int i) -> MapLand::Cell { return get_cell(x + SIDE_DX[i], y + SIDE_DY[i]); };

	if (ts.Rough != nullptr && ts.ClearToRough != nullptr && ts.ClearToRough->Count >= 16) {
		int const rt = ts.Rough->First;
		int const r1 = ts.ClearToRough->First;
		int const r2 = r1 + 15;
		if (cur == rt || (cur >= r1 && cur <= r2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				if (nb != rt && (nb < r1 || nb > r2)
					&& HalfCliff::Path_Ground(Further_Set_Of(base, nb)) != HalfCliff::PathGround::ROUGH
					&& !LatGen_Joins(base, book, nb, rt)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (r1 + off) : rt;
		}
	}

	if (ts.Sand != nullptr && ts.ClearToSand != nullptr && ts.ClearToSand->Count >= 16) {
		int const st = ts.Sand->First;
		int const s1 = ts.ClearToSand->First;
		int const s2 = s1 + 15;
		int const b1 = (ts.BeachPiece != nullptr && ts.BeachPiece->Count > 0) ? ts.BeachPiece->First : -1;
		int const b2 = (b1 >= 0) ? (b1 + ts.BeachPiece->Count - 1) : -1;
		if (cur == st || (cur >= s1 && cur <= s2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				int const nf = Further_Set_Of(base, nb);
				if (nb != st && (nb < s1 || nb > s2)
					&& (b1 < 0 || nb < b1 || nb > b2)
					&& nf != HalfCliff::FURTHER_BEACH
					&& HalfCliff::Path_Ground(nf) != HalfCliff::PathGround::SAND
					&& !LatGen_Joins(base, book, nb, st)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (s1 + off) : st;
		}
	}

	if (ts.Green != nullptr && ts.ClearToGreen != nullptr && ts.ClearToGreen->Count >= 16) {
		int const gt = ts.Green->First;
		int const g1 = ts.ClearToGreen->First;
		int const g2 = g1 + 15;
		if (cur == gt || (cur >= g1 && cur <= g2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				if (nb != gt && (nb < g1 || nb > g2)
					&& HalfCliff::Path_Ground(Further_Set_Of(base, nb)) != HalfCliff::PathGround::GREEN
					&& !LatGen_Joins(base, book, nb, gt)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (g1 + off) : gt;
		}
	}

	if (ts.Pave != nullptr && ts.ClearToPave != nullptr && ts.ClearToPave->Count >= 16) {
		int const pt = ts.Pave->First;
		int const p1 = ts.ClearToPave->First;
		int const p2 = p1 + 15;
		int const mp1 = (ts.MiscPave != nullptr && ts.MiscPave->Count > 0) ? ts.MiscPave->First : -1;
		int const mp2 = (mp1 >= 0) ? (mp1 + MISC_PAVE_TILE_COUNT - 1) : -1;
		int const pr1 = (ts.PavedRoads != nullptr && ts.PavedRoads->Count > 0) ? ts.PavedRoads->First : -1;
		int const pr2 = (pr1 >= 0) ? (pr1 + 7) : -1;
		int const md1 = (ts.Medians != nullptr && ts.Medians->Count > 0) ? ts.Medians->First : -1;
		int const md2 = (md1 >= 0) ? (md1 + 13) : -1;
		if (cur == pt || (cur >= p1 && cur <= p2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				if (nb != pt && (nb < p1 || nb > p2)
					&& (mp1 < 0 || nb < mp1 || nb > mp2)
					&& (md1 < 0 || nb < md1 || nb > md2)
					&& (pr1 < 0 || nb < pr1 || nb > pr2)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (p1 + off) : pt;
		}
	}

	if (ts.Crystal != nullptr && ts.ClearToCrystal != nullptr && ts.ClearToCrystal->Count >= 16) {
		int const ct = ts.Crystal->First;
		int const c1 = ts.ClearToCrystal->First;
		int const c2 = c1 + 15;
		int const cc1 = (ts.CrystalCliff != nullptr && ts.CrystalCliff->Count > 0) ? ts.CrystalCliff->First : -1;
		if (cur == ct || (cur >= c1 && cur <= c2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				MapLand::Cell const nbc = nb_cell(i);
				int const nb = nbc.Tile;
				int const sub = nbc.SubTile;
				bool const cc_match = cc1 >= 0 && (
					(nb == cc1 && sub < 2) ||
					(nb == cc1 + 1 && sub >= 2) ||
					(nb == cc1 + 4 && (sub & 1) == 0) ||
					(nb == cc1 + 5 && (sub & 1) != 0));
				if (nb != ct && (nb < c1 || nb > c2)
					&& !cc_match
					&& !LatGen_Joins(base, book, nb, ct)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (c1 + off) : ct;
		}
	}

	if (ts.Swamp != nullptr && ts.WaterToSwamp != nullptr && ts.WaterToSwamp->Count >= 16) {
		int const sw1 = ts.Swamp->First;
		int const sw2 = sw1 + std::max(ts.Swamp->Count, SWAMP_COUNT) - 1;
		int const ws1 = ts.WaterToSwamp->First;
		int const ws2 = ws1 + 15;
		if (cur == sw1 || (cur >= ws1 && cur <= ws2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				if ((nb < sw1 || nb > sw2) && (nb < ws1 || nb > ws2)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (ws1 + off) : sw1;
		}
	}

	if (ts.BlueMold != nullptr && ts.ClearToBlueMold != nullptr && ts.ClearToBlueMold->Count >= 16) {
		int const mt = ts.BlueMold->First;
		int const m1 = ts.ClearToBlueMold->First;
		int const m2 = m1 + 15;
		if (cur == mt || (cur >= m1 && cur <= m2)) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				int const nb = nb_cell(i).Tile;
				if (nb != mt && (nb < m1 || nb > m2)
					&& !LatGen_Joins(base, book, nb, mt)) {
					off |= 1 << i;
				}
			}
			cur = off != 0 ? (m1 + off) : mt;
		}
	}

	for (LatFamily const & fam : book.LatFamilies) {
		if (!fam.Generated || fam.LatFirst < 0) continue;
		if (cur >= fam.LatFirst && cur < fam.LatFirst + LATGEN_CASES) {
			int off = 0;
			for (int i = 0; i < 4; ++i) {
				if (!LatGen_Same_Ground(base, book, fam, nb_cell(i).Tile)) {
					off |= 1 << i;
				}
			}
			cur = fam.LatFirst + off;
		}
	}

	if (ts.RampBase != nullptr && ts.RampBase->Count >= 4
		&& ts.RampSmooth != nullptr && ts.RampSmooth->Count >= RAMP_SMOOTH_COUNT) {
		int const r1 = ts.RampBase->First;
		int const r2 = r1 + 3;
		int const rs1 = ts.RampSmooth->First;
		int const rs2 = rs1 + RAMP_SMOOTH_COUNT - 1;
		if ((cur >= r1 && cur <= r2) || (cur >= rs1 && cur <= rs2)) {
			int const ramp = Sub_Of(base, cur, cur_cell.SubTile).Ramp;
			auto nb_ramp = [&](int dir) -> int {
				MapLand::Cell const c = nb_cell(dir);
				return Sub_Of(base, c.Tile, c.SubTile).Ramp;
			};
			int off = 0;
			if (ramp == RAMP_WEST) {
				if (nb_ramp(3) == RAMP_NONE) off |= 1;
				if (nb_ramp(1) == RAMP_NONE) off |= 2;
				if (off != 0) cur = rs1 + off - 1;
			} else if (ramp == RAMP_NORTH) {
				if (nb_ramp(0) == RAMP_NONE) off |= 1;
				if (nb_ramp(2) == RAMP_NONE) off |= 2;
				if (off != 0) cur = rs1 + off + 2;
			} else if (ramp == RAMP_EAST) {
				if (nb_ramp(1) == RAMP_NONE) off |= 1;
				if (nb_ramp(3) == RAMP_NONE) off |= 2;
				if (off != 0) cur = rs1 + off + 5;
			} else if (ramp == RAMP_SOUTH) {
				if (nb_ramp(2) == RAMP_NONE) off |= 1;
				if (nb_ramp(0) == RAMP_NONE) off |= 2;
				if (off != 0) cur = rs1 + off + 8;
			}
			if (off == 0 && ramp >= RAMP_WEST && ramp <= RAMP_SOUTH) {
				cur = r1 + ramp - 1;
			}
		}
	}

	out_tile = cur;
	return cur != old;
}

void Push_Unique(std::vector<Place> & list, Place p)
{
	if (std::find(list.begin(), list.end(), p) == list.end()) list.push_back(p);
}

Plan Fail_Plan(std::string why, std::vector<Place> shown)
{
	Plan p;
	p.Why = std::move(why);
	p.Shown = std::move(shown);
	return p;
}

} // namespace

std::vector<Choice> Height_Choices()
{
	return {
		Choice{static_cast<int>(HeightOp::RAISE),   "Raise",   -1, -1, true},
		Choice{static_cast<int>(HeightOp::LOWER),   "Lower",   -1, -1, true},
		Choice{static_cast<int>(HeightOp::FLATTEN), "Flatten", -1, -1, true},
	};
}

std::vector<Place> Brush_Cells(Land const & land, Place at, int brush_size)
{
	std::vector<Place> out;
	if (!land.In_Bounds(at.X, at.Y)) return out;
	int const size = std::max(1, brush_size);
	int const lo = -((size - 1) / 2);
	int const hi = lo + size - 1;
	out.reserve(static_cast<std::size_t>(size * size));
	for (int dy = lo; dy <= hi; ++dy) {
		for (int dx = lo; dx <= hi; ++dx) {
			int const cx = at.X + dx;
			int const cy = at.Y + dy;
			if (land.In_Bounds(cx, cy)) out.push_back({cx, cy});
		}
	}
	return out;
}

Plan Height(Land const & land, LandPlan::Book const & base, LandBrush::Book const & book, HeightOp op,
	std::vector<Place> const & cells, int target_height, std::vector<Standing> const & standing)
{
	if (cells.empty()) {
		return Fail_Plan("Stay inside the map.", {});
	}

	// Deduplicate target cells and verify bounds.
	std::vector<Place> targets;
	std::vector<Place> oob;
	targets.reserve(cells.size());
	for (Place const & p : cells) {
		if (!land.In_Bounds(p.X, p.Y)) {
			Push_Unique(oob, p);
			continue;
		}
		Push_Unique(targets, p);
	}
	if (!oob.empty()) {
		return Fail_Plan("Stay inside the map.", std::move(oob));
	}
	if (op == HeightOp::FLATTEN && (target_height < 0 || target_height > MAX_HEIGHT)) {
		return Fail_Plan("Height must stay between 0 and 12.", std::move(targets));
	}

	TheatreSets const ts = TheatreSets::From(base);
	if (ts.RampBase == nullptr || ts.RampBase->Count < 18) {
		return Fail_Plan("This theatre has no ground slopes.", std::move(targets));
	}

	// Tight local padded box around targets (zero whole-map allocation).
	int min_x = targets[0].X, max_x = targets[0].X;
	int min_y = targets[0].Y, max_y = targets[0].Y;
	for (Place const & p : targets) {
		min_x = std::min(min_x, p.X);
		max_x = std::max(max_x, p.X);
		min_y = std::min(min_y, p.Y);
		max_y = std::max(max_y, p.Y);
	}

	int const cx0 = min_x - BOX_PAD;
	int const cy0 = min_y - BOX_PAD;
	int const cx1 = max_x + BOX_PAD;
	int const cy1 = max_y + BOX_PAD;
	int const cw = cx1 - cx0 + 1;
	int const ch = cy1 - cy0 + 1;
	int const vw = cw + 1;
	int const vh = ch + 1;
	std::size_t const cell_n = static_cast<std::size_t>(cw) * static_cast<std::size_t>(ch);
	std::size_t const vert_n = static_cast<std::size_t>(vw) * static_cast<std::size_t>(vh);

	auto c_inside = [&](int x, int y) noexcept -> bool {
		return x >= cx0 && y >= cy0 && x <= cx1 && y <= cy1;
	};
	auto c_idx = [&](int x, int y) noexcept -> std::size_t {
		return static_cast<std::size_t>(y - cy0) * static_cast<std::size_t>(cw) + static_cast<std::size_t>(x - cx0);
	};
	auto v_idx = [&](int px, int py) noexcept -> std::size_t {
		return static_cast<std::size_t>(py - cy0) * static_cast<std::size_t>(vw) + static_cast<std::size_t>(px - cx0);
	};

	LocalStanding stand;
	stand.Build(standing, cx0 - 2, cy0 - 2, cx1 + 2, cy1 + 2);

	struct CellInfo {
		PinReason Pin = PIN_NONE;
		std::int8_t OrigHeight = 0;
		std::uint8_t OrigRamp = 0;
		std::int8_t Corners[4] = {0, 0, 0, 0};
		bool HalfRock = false;
	};
	std::vector<CellInfo> cinfo(cell_n);

	for (int y = cy0; y <= cy1; ++y) {
		for (int x = cx0; x <= cx1; ++x) {
			CellInfo & ci = cinfo[c_idx(x, y)];
			ci.Pin = Classify_Pin(land, base, book, ts, stand, x, y);
			MapLand::Cell const * const c = land.Get(x, y);
			if (c != nullptr) {
				SubShape const sub = Sub_Of(base, c->Tile, c->SubTile);
				int const r = (sub.Ramp >= 0 && sub.Ramp < RampCorners::COUNT) ? sub.Ramp : 0;
				ci.OrigHeight = c->Height;
				ci.OrigRamp = static_cast<std::uint8_t>(r);
				for (int k = 0; k < 4; ++k) {
					ci.Corners[k] = static_cast<std::int8_t>(c->Height + RampCorners::Levels[r][k]);
				}
				ci.HalfRock = Is_Half_Cliff_Rock(base, ts, c->Tile, c->SubTile, sub);
			}
		}
	}

	// Refuse immediately if any target cell itself is pinned.
	PinReason worst_target_pin = PIN_NONE;
	std::vector<Place> blocked_targets;
	for (Place const & p : targets) {
		PinReason const pr = cinfo[c_idx(p.X, p.Y)].Pin;
		if (pr != PIN_NONE) {
			if (worst_target_pin == PIN_NONE || pr < worst_target_pin) worst_target_pin = pr;
			blocked_targets.push_back(p);
		}
	}
	if (!blocked_targets.empty()) {
		return Fail_Plan(Pin_Message(worst_target_pin), std::move(blocked_targets));
	}

	// Check height ceiling/floor on targets before solving.
	if (op == HeightOp::RAISE) {
		bool can_rise = false;
		for (Place const & p : targets) {
			CellInfo const & ci = cinfo[c_idx(p.X, p.Y)];
			for (int k = 0; k < 4; ++k) {
				if (ci.Corners[k] < MAX_HEIGHT) can_rise = true;
			}
		}
		if (!can_rise) {
			return Fail_Plan("Ground is already at maximum height.", std::move(targets));
		}
	} else if (op == HeightOp::LOWER) {
		bool can_drop = false;
		for (Place const & p : targets) {
			CellInfo const & ci = cinfo[c_idx(p.X, p.Y)];
			for (int k = 0; k < 4; ++k) {
				if (ci.Corners[k] > 0) can_drop = true;
			}
		}
		if (!can_drop) {
			return Fail_Plan("Ground is already at minimum height.", std::move(targets));
		}
	}

	// Classify vertices: FREE iff all 4 touching cells are movable and agree on the corner height.
	std::vector<std::uint8_t> v_fixed(vert_n, 0);
	std::vector<int> v_orig(vert_n, 0);
	std::vector<PinReason> v_pin(vert_n, PIN_NONE);
	std::vector<Place> v_pin_cell(vert_n, Place{0, 0});

	for (int py = cy0; py <= cy1 + 1; ++py) {
		for (int px = cx0; px <= cx1 + 1; ++px) {
			std::size_t const vi = v_idx(px, py);
			if (px == cx0 || px == cx1 + 1 || py == cy0 || py == cy1 + 1) {
				v_fixed[vi] = 1;
				v_pin[vi] = PIN_EDGE;
				v_pin_cell[vi] = {std::clamp(px, cx0, cx1), std::clamp(py, cy0, cy1)};
				continue;
			}

			// The 4 cells sharing vertex (px, py), paired with which corner index of each cell touches (px, py).
			int const touch_x[4] = {px, px - 1, px - 1, px};
			int const touch_y[4] = {py, py, py - 1, py - 1};
			PinReason best_pin = PIN_NONE;
			Place best_cell{px, py};
			int first_h = 0;
			bool have_h = false;
			bool seam_mismatch = false;
			Place high_cell{px, py};
			int highest_h = -999;

			for (int k = 0; k < 4; ++k) {
				CellInfo const & ci = cinfo[c_idx(touch_x[k], touch_y[k])];
				if (ci.Pin != PIN_NONE) {
					if (best_pin == PIN_NONE || ci.Pin < best_pin) {
						best_pin = ci.Pin;
						best_cell = {touch_x[k], touch_y[k]};
					}
				} else {
					int const ch_k = ci.Corners[k];
					if (!have_h) {
						first_h = ch_k;
						have_h = true;
					} else if (ch_k != first_h) {
						seam_mismatch = true;
					}
					if (ch_k > highest_h) {
						highest_h = ch_k;
						high_cell = {touch_x[k], touch_y[k]};
					}
				}
			}

			if (best_pin != PIN_NONE) {
				v_fixed[vi] = 1;
				v_pin[vi] = best_pin;
				v_pin_cell[vi] = best_cell;
			} else if (seam_mismatch) {
				v_fixed[vi] = 1;
				v_pin[vi] = PIN_CLIFF;
				v_pin_cell[vi] = high_cell;
			} else {
				v_fixed[vi] = 0;
				v_orig[vi] = first_h;
			}
		}
	}

	// Lower/upper bounds [L, U] for every FREE vertex, carrying the pinned cause for clear diagnostics.
	std::vector<int> L(vert_n, 0);
	std::vector<int> U(vert_n, MAX_HEIGHT);
	std::vector<PinReason> l_cause(vert_n, PIN_NONE);
	std::vector<Place> l_cell(vert_n, Place{0, 0});
	std::vector<PinReason> u_cause(vert_n, PIN_NONE);
	std::vector<Place> u_cell(vert_n, Place{0, 0});

	// Constrain FREE corners of movable cells that also touch a FIXED corner (using that cell's own corner height!).
	for (int y = cy0; y <= cy1; ++y) {
		for (int x = cx0; x <= cx1; ++x) {
			CellInfo const & ci = cinfo[c_idx(x, y)];
			if (ci.Pin != PIN_NONE) continue;

			int f_min = 999, f_max = -999;
			PinReason f_pin = PIN_NONE;
			Place f_cell{x, y};
			std::size_t cvs[4];
			for (int k = 0; k < 4; ++k) {
				cvs[k] = v_idx(x + CORNER_DX[k], y + CORNER_DY[k]);
				if (v_fixed[cvs[k]]) {
					int const fv = ci.Corners[k];
					f_min = std::min(f_min, fv);
					f_max = std::max(f_max, fv);
					if (f_pin == PIN_NONE || v_pin[cvs[k]] < f_pin) {
						f_pin = v_pin[cvs[k]];
						f_cell = v_pin_cell[cvs[k]];
					}
				}
			}
			if (f_min > f_max) continue;

			int const span = f_max - f_min;
			for (int k = 0; k < 4; ++k) {
				if (v_fixed[cvs[k]]) continue;
				int const req_lo = (span == 0) ? (f_min - 1) : (span == 1 ? f_min : v_orig[cvs[k]]);
				int const req_hi = (span == 0) ? (f_max + 1) : (span == 1 ? f_max : v_orig[cvs[k]]);
				if (req_lo > L[cvs[k]]) {
					L[cvs[k]] = req_lo;
					l_cause[cvs[k]] = f_pin;
					l_cell[cvs[k]] = f_cell;
				}
				if (req_hi < U[cvs[k]]) {
					U[cvs[k]] = req_hi;
					u_cause[cvs[k]] = f_pin;
					u_cell[cvs[k]] = f_cell;
				}
			}
		}
	}

	// Enforce target constraints on all target cells (checking fixed corners immediately).
	PinReason fixed_block_pin = PIN_NONE;
	std::vector<Place> fixed_block_cells;
	for (Place const & p : targets) {
		CellInfo const & ci = cinfo[c_idx(p.X, p.Y)];
		int c_min = ci.Corners[0], c_max = ci.Corners[0];
		for (int k = 1; k < 4; ++k) {
			c_min = std::min(c_min, static_cast<int>(ci.Corners[k]));
			c_max = std::max(c_max, static_cast<int>(ci.Corners[k]));
		}
		for (int k = 0; k < 4; ++k) {
			std::size_t const vi = v_idx(p.X + CORNER_DX[k], p.Y + CORNER_DY[k]);
			if (op == HeightOp::RAISE) {
				int const want = std::min(MAX_HEIGHT, c_min + 1);
				if (v_fixed[vi]) {
					if (ci.Corners[k] < want) {
						if (fixed_block_pin == PIN_NONE || v_pin[vi] < fixed_block_pin) fixed_block_pin = v_pin[vi];
						Push_Unique(fixed_block_cells, land.In_Bounds(v_pin_cell[vi].X, v_pin_cell[vi].Y) ? v_pin_cell[vi] : p);
					}
				} else if (want > L[vi]) {
					L[vi] = want;
					l_cause[vi] = PIN_NONE;
					l_cell[vi] = p;
				}
			} else if (op == HeightOp::LOWER) {
				int const want = std::max(0, c_max - 1);
				if (v_fixed[vi]) {
					if (ci.Corners[k] > want) {
						if (fixed_block_pin == PIN_NONE || v_pin[vi] < fixed_block_pin) fixed_block_pin = v_pin[vi];
						Push_Unique(fixed_block_cells, land.In_Bounds(v_pin_cell[vi].X, v_pin_cell[vi].Y) ? v_pin_cell[vi] : p);
					}
				} else if (want < U[vi]) {
					U[vi] = want;
					u_cause[vi] = PIN_NONE;
					u_cell[vi] = p;
				}
			} else {
				int const want = target_height;
				if (v_fixed[vi]) {
					if (ci.Corners[k] != want) {
						if (fixed_block_pin == PIN_NONE || v_pin[vi] < fixed_block_pin) fixed_block_pin = v_pin[vi];
						Push_Unique(fixed_block_cells, land.In_Bounds(v_pin_cell[vi].X, v_pin_cell[vi].Y) ? v_pin_cell[vi] : p);
					}
				} else {
					if (want > L[vi]) {
						L[vi] = want;
						l_cause[vi] = PIN_NONE;
						l_cell[vi] = p;
					}
					if (want < U[vi]) {
						U[vi] = want;
						u_cause[vi] = PIN_NONE;
						u_cell[vi] = p;
					}
				}
			}
		}
	}
	if (!fixed_block_cells.empty()) {
		return Fail_Plan(Pin_Message(fixed_block_pin), std::move(fixed_block_cells));
	}

	// Exact O(V) 1-Lipschitz bound propagation across every movable cell's K4 corner edges.
	auto cell_movable = [&](int x, int y) noexcept -> bool {
		return c_inside(x, y) && cinfo[c_idx(x, y)].Pin == PIN_NONE;
	};
	auto share_movable_cell = [&](int px, int py, int dx, int dy) noexcept -> bool {
		if (dx == 1 && dy == 0)  return cell_movable(px, py) || cell_movable(px, py - 1);
		if (dx == -1 && dy == 0) return cell_movable(px - 1, py) || cell_movable(px - 1, py - 1);
		if (dx == 0 && dy == 1)  return cell_movable(px, py) || cell_movable(px - 1, py);
		if (dx == 0 && dy == -1) return cell_movable(px, py - 1) || cell_movable(px - 1, py - 1);
		if (dx == 1 && dy == 1)  return cell_movable(px, py);
		if (dx == -1 && dy == 1) return cell_movable(px - 1, py);
		if (dx == 1 && dy == -1) return cell_movable(px, py - 1);
		if (dx == -1 && dy == -1) return cell_movable(px - 1, py - 1);
		return false;
	};

	static constexpr int STEP_X[8] = {-1, 0, 1, -1, 1, -1, 0, 1};
	static constexpr int STEP_Y[8] = {-1, -1, -1, 0, 0, 1, 1, 1};

	// Propagate lower bounds L downward from MAX_HEIGHT to 1.
	{
		std::array<std::vector<int>, MAX_HEIGHT + 1> buckets;
		for (std::size_t i = 0; i < vert_n; ++i) {
			if (!v_fixed[i] && L[i] > 0 && L[i] <= MAX_HEIGHT) {
				buckets[static_cast<std::size_t>(L[i])].push_back(static_cast<int>(i));
			}
		}
		for (int val = MAX_HEIGHT; val >= 1; --val) {
			std::vector<int> const & b = buckets[static_cast<std::size_t>(val)];
			for (int const u : b) {
				if (L[static_cast<std::size_t>(u)] != val) continue;
				int const ux = cx0 + (u % vw);
				int const uy = cy0 + (u / vw);
				for (int k = 0; k < 8; ++k) {
					int const wx = ux + STEP_X[k];
					int const wy = uy + STEP_Y[k];
					if (wx < cx0 || wx > cx1 + 1 || wy < cy0 || wy > cy1 + 1) continue;
					std::size_t const wi = v_idx(wx, wy);
					if (v_fixed[wi]) continue;
					if (!share_movable_cell(ux, uy, STEP_X[k], STEP_Y[k])) continue;
					if (val - 1 > L[wi]) {
						L[wi] = val - 1;
						l_cause[wi] = l_cause[static_cast<std::size_t>(u)];
						l_cell[wi] = l_cell[static_cast<std::size_t>(u)];
						buckets[static_cast<std::size_t>(val - 1)].push_back(static_cast<int>(wi));
					}
				}
			}
		}
	}

	// Propagate upper bounds U upward from 0 to MAX_HEIGHT - 1.
	{
		std::array<std::vector<int>, MAX_HEIGHT + 1> buckets;
		for (std::size_t i = 0; i < vert_n; ++i) {
			if (!v_fixed[i] && U[i] >= 0 && U[i] < MAX_HEIGHT) {
				buckets[static_cast<std::size_t>(U[i])].push_back(static_cast<int>(i));
			}
		}
		for (int val = 0; val < MAX_HEIGHT; ++val) {
			std::vector<int> const & b = buckets[static_cast<std::size_t>(val)];
			for (int const u : b) {
				if (U[static_cast<std::size_t>(u)] != val) continue;
				int const ux = cx0 + (u % vw);
				int const uy = cy0 + (u / vw);
				for (int k = 0; k < 8; ++k) {
					int const wx = ux + STEP_X[k];
					int const wy = uy + STEP_Y[k];
					if (wx < cx0 || wx > cx1 + 1 || wy < cy0 || wy > cy1 + 1) continue;
					std::size_t const wi = v_idx(wx, wy);
					if (v_fixed[wi]) continue;
					if (!share_movable_cell(ux, uy, STEP_X[k], STEP_Y[k])) continue;
					if (val + 1 < U[wi]) {
						U[wi] = val + 1;
						u_cause[wi] = u_cause[static_cast<std::size_t>(u)];
						u_cell[wi] = u_cell[static_cast<std::size_t>(u)];
						buckets[static_cast<std::size_t>(val + 1)].push_back(static_cast<int>(wi));
					}
				}
			}
		}
	}

	// Check feasibility: L[v] <= U[v] everywhere.
	PinReason clash_pin = PIN_NONE;
	std::vector<Place> clash_cells;
	for (std::size_t i = 0; i < vert_n; ++i) {
		if (v_fixed[i] || L[i] <= U[i]) continue;
		PinReason pr = PIN_NONE;
		Place pc{cx0 + static_cast<int>(i % static_cast<std::size_t>(vw)),
			cy0 + static_cast<int>(i / static_cast<std::size_t>(vw))};
		if (u_cause[i] != PIN_NONE && (l_cause[i] == PIN_NONE || u_cause[i] <= l_cause[i])) {
			pr = u_cause[i];
			pc = u_cell[i];
		} else if (l_cause[i] != PIN_NONE) {
			pr = l_cause[i];
			pc = l_cell[i];
		} else {
			pr = PIN_NON_MORPH;
		}
		if (clash_pin == PIN_NONE || pr < clash_pin) clash_pin = pr;
		if (land.In_Bounds(pc.X, pc.Y)) {
			Push_Unique(clash_cells, pc);
		} else {
			Push_Unique(clash_cells, targets.front());
		}
	}
	if (!clash_cells.empty()) {
		return Fail_Plan(Pin_Message(clash_pin), std::move(clash_cells));
	}

	// Unique minimum-disturbance heights: clamp(orig, L, U).
	std::vector<int> v_new(vert_n, 0);
	std::vector<std::uint8_t> v_changed(vert_n, 0);
	bool any_vertex_changed = false;
	for (std::size_t i = 0; i < vert_n; ++i) {
		if (v_fixed[i]) continue;
		v_new[i] = std::clamp(v_orig[i], L[i], U[i]);
		if (v_new[i] != v_orig[i]) {
			v_changed[i] = 1;
			any_vertex_changed = true;
		}
	}
	if (!any_vertex_changed) {
		Plan noop;
		noop.Shown = std::move(targets);
		return noop;
	}

	// Compute solved height and smooth ramp for every affected movable cell.
	std::vector<std::uint8_t> c_changed(cell_n, 0);
	std::vector<int> c_new_h(cell_n, 0);
	std::vector<int> c_new_hi(cell_n, 0);
	std::vector<int> c_new_ramp(cell_n, 0);
	std::vector<Place> changed_cells;

	for (int y = cy0; y <= cy1; ++y) {
		for (int x = cx0; x <= cx1; ++x) {
			std::size_t const ci_idx = c_idx(x, y);
			CellInfo const & ci = cinfo[ci_idx];
			if (ci.Pin != PIN_NONE) continue;

			int cc[4];
			bool moved = false;
			for (int k = 0; k < 4; ++k) {
				std::size_t const vi = v_idx(x + CORNER_DX[k], y + CORNER_DY[k]);
				if (v_fixed[vi]) {
					cc[k] = ci.Corners[k];
				} else {
					cc[k] = v_new[vi];
					if (v_changed[vi]) moved = true;
				}
			}
			if (!moved) continue;

			int const low = std::min(std::min(cc[0], cc[1]), std::min(cc[2], cc[3]));
			int const high = std::max(std::max(cc[0], cc[1]), std::max(cc[2], cc[3]));
			int const ramp = PaveLevel::Ramp_For(cc[0], cc[1], cc[2], cc[3]);
			if (ramp < 0 || low < 0 || low > MAX_HEIGHT) {
				return Fail_Plan("Ground cannot be reshaped smoothly here.", {Place{x, y}});
			}
			c_changed[ci_idx] = 1;
			c_new_h[ci_idx] = low;
			c_new_hi[ci_idx] = high;
			c_new_ramp[ci_idx] = ramp;
			changed_cells.push_back({x, y});
		}
	}

	// Check CliffBackImpassability (6 full / 5 half offsets, matching pavelevel.h:351-378 & cell.cpp:1574-1589).
	std::vector<Place> cliff_back_bad;
	auto height_after = [&](int x, int y) noexcept -> int {
		if (c_inside(x, y) && c_changed[c_idx(x, y)]) return c_new_h[c_idx(x, y)];
		MapLand::Cell const * const c = land.Get(x, y);
		return c != nullptr ? static_cast<int>(c->Height) : 0;
	};
	auto half_rock_at = [&](int x, int y) noexcept -> bool {
		if (c_inside(x, y)) return cinfo[c_idx(x, y)].HalfRock;
		MapLand::Cell const * const c = land.Get(x, y);
		if (c == nullptr) return false;
		return Is_Half_Cliff_Rock(base, ts, c->Tile, c->SubTile, Sub_Of(base, c->Tile, c->SubTile));
	};

	for (Place const & p : changed_cells) {
		std::size_t const ci_idx = c_idx(p.X, p.Y);
		int const low = c_new_h[ci_idx];
		int const high = c_new_hi[ci_idx];
		int const old_h = cinfo[ci_idx].OrigHeight;
		bool bad = false;

		for (int k = 0; k < 6 && !bad; ++k) {
			int const nx = p.X + FULL_BACK_DX[k];
			int const ny = p.Y + FULL_BACK_DY[k];
			if (!land.In_Bounds(nx, ny)) continue;
			int const there = height_after(nx, ny);
			if (there >= low + PaveLevel::CLIFF_RISE) {
				bad = true;
			} else if (high == low && k != HALF_CLIFF_SKIP && half_rock_at(nx, ny)
				&& there >= low + PaveLevel::HALF_CLIFF_RISE) {
				bad = true;
			}
		}

		// A raised cell must not become a hidden cliff over an untouched lower cell.
		if (!bad && low > old_h) {
			for (int k = 0; k < 6 && !bad; ++k) {
				int const ux = p.X - FULL_BACK_DX[k];
				int const uy = p.Y - FULL_BACK_DY[k];
				if (!land.In_Bounds(ux, uy)) continue;
				if (c_inside(ux, uy) && c_changed[c_idx(ux, uy)]) continue;
				int const there = height_after(ux, uy);
				if (low >= there + PaveLevel::CLIFF_RISE && old_h < there + PaveLevel::CLIFF_RISE) {
					bad = true;
				}
			}
		}

		if (bad) cliff_back_bad.push_back(p);
	}
	if (!cliff_back_bad.empty()) {
		return Fail_Plan("Too close behind a cliff.", std::move(cliff_back_bad));
	}

	// Build local edited grid for tile assignment and Fixup_LAT on +-1 without copying Land.
	int const bx0 = cx0 - 1;
	int const by0 = cy0 - 1;
	int const bw = cw + 2;
	int const bh = ch + 2;
	std::vector<MapLand::Cell> grid(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh));
	std::vector<std::uint8_t> dirty(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh), 0);

	auto b_inside = [&](int x, int y) noexcept -> bool {
		return x >= bx0 && y >= by0 && x < bx0 + bw && y < by0 + bh;
	};
	auto b_idx = [&](int x, int y) noexcept -> std::size_t {
		return static_cast<std::size_t>(y - by0) * static_cast<std::size_t>(bw) + static_cast<std::size_t>(x - bx0);
	};

	for (int y = by0; y < by0 + bh; ++y) {
		for (int x = bx0; x < bx0 + bw; ++x) {
			if (MapLand::Cell const * const c = land.Get(x, y)) {
				grid[b_idx(x, y)] = *c;
			}
		}
	}

	int const clear_tile = Clear_Tile_Id(base);

	for (Place const & p : changed_cells) {
		std::size_t const ci_idx = c_idx(p.X, p.Y);
		int const low = c_new_h[ci_idx];
		int const ramp = c_new_ramp[ci_idx];

		std::size_t const bi = b_idx(p.X, p.Y);
		MapLand::Cell next = grid[bi];
		int const old_tile = next.Tile;
		LatFamily const * const fam = Morphable_Family_Of_Tile(base, book, old_tile);

		if (ramp == RAMP_NONE) {
			if (fam != nullptr && fam->PlainTile >= 0) {
				next.Tile = fam->PlainTile;
				next.SubTile = 0;
			} else if (In_Set(ts.RampBase, old_tile) || In_Set(ts.RampSmooth, old_tile)) {
				next.Tile = clear_tile;
				next.SubTile = 0;
			}
		} else {
			int chosen = -1;
			if (fam != nullptr && fam->SlopeSet >= 0) {
				TileSet const * const ss = base.Set(fam->SlopeSet);
				if (ss != nullptr && ramp - 1 < ss->Count && base.Shape(ss->First + ramp - 1).Exists()) {
					chosen = ss->First + ramp - 1;
				}
			}
			if (chosen < 0) {
				chosen = ts.RampBase->First + ramp - 1;
			}
			next.Tile = chosen;
			next.SubTile = 0;
		}

		next.Height = static_cast<std::int8_t>(low);
		next.Present = true;

		// Enforce Tiberium rule (cell.cpp:1502): clear on water, rock, or Ramp > RAMP_SOUTH.
		SubShape const new_sub = Sub_Of(base, next.Tile, next.SubTile);
		if (Is_Tiberium_Overlay(next.Overlay)
			&& (new_sub.Kind == Ground::WATER || new_sub.Kind == Ground::ROCK || new_sub.Ramp > RAMP_SOUTH)) {
			next.Overlay = MapLand::OVERLAY_NONE;
			next.OverlayData = 0;
		}

		grid[bi] = next;
		dirty[bi] = 1;
	}

	// Run Fixup_LAT on every changed cell and its +-1 ring.
	std::vector<std::uint8_t> lat_seen(static_cast<std::size_t>(bw) * static_cast<std::size_t>(bh), 0);
	std::vector<Place> lat_list;
	lat_list.reserve(changed_cells.size() * 2 + 16);
	for (Place const & p : changed_cells) {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				int const lx = p.X + dx;
				int const ly = p.Y + dy;
				if (!land.In_Bounds(lx, ly) || !b_inside(lx, ly)) continue;
				std::size_t const bi = b_idx(lx, ly);
				if (!lat_seen[bi]) {
					lat_seen[bi] = 1;
					lat_list.push_back({lx, ly});
				}
			}
		}
	}

	auto get_after = [&](int x, int y) -> MapLand::Cell {
		if (b_inside(x, y)) return grid[b_idx(x, y)];
		MapLand::Cell const * const c = land.Get(x, y);
		return c != nullptr ? *c : MapLand::Cell{};
	};

	for (Place const & p : lat_list) {
		std::int32_t fixed = 0;
		if (Compute_Fixup_LAT(base, book, ts, get_after, p.X, p.Y, fixed)) {
			std::size_t const bi = b_idx(p.X, p.Y);
			grid[bi].Tile = fixed;
			grid[bi].SubTile = 0;
			grid[bi].Present = true;
			dirty[bi] = 1;
		}
	}

	// Emit CellEdits and Shown footprint.
	Plan plan;
	for (int y = by0; y < by0 + bh; ++y) {
		for (int x = bx0; x < bx0 + bw; ++x) {
			std::size_t const bi = b_idx(x, y);
			if (!dirty[bi]) continue;
			MapLand::Cell const * const before = land.Get(x, y);
			if (before == nullptr) continue;
			if (!(grid[bi] == *before)) {
				plan.Cells.Edits.push_back(MapLand::CellEdit{x, y, *before, grid[bi]});
			}
		}
	}

	plan.Shown = targets;
	for (Place const & p : changed_cells) {
		Push_Unique(plan.Shown, p);
	}
	return plan;
}

}
