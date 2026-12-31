// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landplan.h"

#include "elevrail.h"
#include "halfcliff.h"
#include "lowbridge.h"
#include "overlay.hh"
#include "rmghut.h"
#include "rmgslopes.h"
#include "suspension_math.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace LandPlan {

namespace {

// Bridge choice IDs (stable within a session; only choices whose theatre sets exist are listed).
enum BridgeChoice {
	CHOICE_HIGH_ROAD = 0,
	CHOICE_HIGH_RAIL,
	CHOICE_TWO_ROAD,
	CHOICE_TRUSS_ROAD,
	CHOICE_TWO_RAIL,
	CHOICE_TRUSS_RAIL,
	CHOICE_SUSPENSION,
	CHOICE_LOW_WIDE,
	CHOICE_LOW_NARROW,
	CHOICE_LOW_SINGLE,
	CHOICE_CREEK_STONE_1,
	CHOICE_CREEK_STONE_2,
	CHOICE_CREEK_WOOD_1,
	CHOICE_CREEK_PATH_STONE,
	CHOICE_CREEK_PATH_WOOD,
	CHOICE_ELEVRAIL_HALF,
	CHOICE_ELEVRAIL_MAX
};

// Constants matching narrowhigh.h (which includes cell.h and is not pure).
constexpr int NARROW_TILES = 12;
constexpr int NARROW_RAIL_FIRST = 2 * NARROW_TILES;
constexpr int NARROW_RAIL_TILES = 6;
constexpr int NARROW_SET_COUNT = NARROW_RAIL_FIRST + 2 * NARROW_RAIL_TILES;
constexpr int NARROW_MAX_SPAN = 30;
constexpr int TRUSS_SHORTEST = 2;
constexpr int TRUSS_LONGEST = 6;
constexpr int NARROW_HUT_REACH = 3;

constexpr int STOCK_BRIDGE_COUNT = 16;
constexpr int STOCK_MAX_SPAN = 28;			// Repair_High_Bridge_Span stops at length == 30 (map.cpp:1515).
constexpr int HIGH_DROP = 4;				// BRIDGE_CELL_HEIGHT.
constexpr int LOW_MAX_SPAN = 40;

constexpr int NARROW_PIECE_WEST = 0;
constexpr int NARROW_PIECE_EAST = 1;
constexpr int NARROW_PIECE_PIER_EW = 2;
constexpr int NARROW_PIECE_NORTH = 3;
constexpr int NARROW_PIECE_SOUTH = 4;
constexpr int NARROW_PIECE_PIER_NS = 5;

// -----------------------------------------------------------------------------
// Book and cell helpers
// -----------------------------------------------------------------------------

int Key_Int(Book const & book, char const * key, int fallback)
{
	auto const it = book.Keys.find(key);
	return it == book.Keys.end() ? fallback : it->second;
}

bool Tile_Range_Exists(Book const & book, int first, int count)
{
	if (first < 0 || count <= 0) return false;
	for (int i = 0; i < count; ++i) {
		if (!book.Shape(first + i).Exists()) return false;
	}
	return true;
}

struct StockOffsets {
	int TopLeft = 0;
	int BottomRight = 2;
	int TopRight = 3;
	int BottomLeft = 5;
	int MiddleEW = 6;
	int MiddleNS = 11;
};

StockOffsets Stock_Offsets(Book const & book)
{
	StockOffsets o;
	o.TopLeft = Key_Int(book, "BridgeTopLeft1", 1) - 1;
	o.BottomRight = Key_Int(book, "BridgeBottomRight1", 3) - 1;
	o.TopRight = Key_Int(book, "BridgeTopRight1", 4) - 1;
	o.BottomLeft = Key_Int(book, "BridgeBottomLeft1", 6) - 1;
	o.MiddleEW = Key_Int(book, "BridgeMiddle1", 7) - 1;
	o.MiddleNS = Key_Int(book, "BridgeMiddle2", 12) - 1;
	return o;
}

TileSet const * Narrow_Set(Book const & book)
{
	if (TileSet const * s = book.Set("NarrowBridgeSet")) return s;
	return book.Set(102);
}

TileSet const * Suspension_Set(Book const & book)
{
	return book.Set(SuspensionMath::TILE_SET);
}

TileSet const * Small_Bridge_Set(Book const & book)
{
	return book.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SMALL_BRIDGES].Set);
}

TileSet const * Creek_Set(Book const & book)
{
	return book.Set(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CREEKS].Set);
}

int Clear_Tile_Id(Book const & book)
{
	if (TileSet const * s = book.Set("ClearTile")) {
		if (s->First >= 0 && book.Shape(s->First).Exists()) return s->First;
	}
	return 0;
}

int Water_Tile_Id(Book const & book)
{
	if (TileSet const * s = book.Set("WaterSet")) {
		if (s->First >= 0 && book.Shape(s->First).Exists()) return s->First;
	}
	return Clear_Tile_Id(book);
}

SubShape Sub_Of(Book const & book, MapLand::Cell const & cell)
{
	if (cell.Tile == MapLand::TILE_NONE) return SubShape{true, 0, Ground::CLEAR, 0};
	TileShape const & ts = book.Shape(cell.Tile);
	if (!ts.Exists()) return SubShape{true, 0, Ground::CLEAR, 0};
	int const x = cell.SubTile % ts.Width;
	int const y = cell.SubTile / ts.Width;
	SubShape const * sub = ts.At(x, y);
	if (!sub || !sub->Present) return SubShape{true, 0, Ground::CLEAR, 0};
	return *sub;
}

bool Is_In_Set(TileSet const * set, int tile)
{
	return set && set->First >= 0 && tile >= set->First && tile < set->First + set->Count;
}

bool Is_Stock_Road_Bridge_Tile(Book const & book, int tile)
{
	return Is_In_Set(book.Set("BridgeSet"), tile);
}

bool Is_Stock_Rail_Bridge_Tile(Book const & book, int tile)
{
	return Is_In_Set(book.Set("TrainBridgeSet"), tile);
}

bool Is_Narrow_Head_Or_Pier(Book const & book, int tile, int & out_piece, int & out_lanes, bool & out_rail, bool & out_hung)
{
	out_piece = -1;
	out_lanes = 0;
	out_rail = false;
	out_hung = false;
	if (TileSet const * susp = Suspension_Set(book); Is_In_Set(susp, tile)) {
		int const off = tile - susp->First;
		if (off >= 0 && off < SuspensionMath::TILE_COUNT && SuspensionMath::TWINS[off] >= 0) {
			out_piece = SuspensionMath::TWINS[off];
			out_lanes = 2;
			out_hung = true;
			return true;
		}
		return false;
	}
	if (TileSet const * ns = Narrow_Set(book); Is_In_Set(ns, tile)) {
		int const off = tile - ns->First;
		if (off < 0 || off >= NARROW_SET_COUNT) return false;
		if (off >= NARROW_RAIL_FIRST) {
			int const rel = off - NARROW_RAIL_FIRST;
			out_lanes = rel < NARROW_RAIL_TILES ? 2 : 1;
			out_piece = rel % NARROW_RAIL_TILES;
			out_rail = true;
			return true;
		}
		int const p = off % NARROW_TILES;
		if (p > NARROW_PIECE_PIER_NS) return false;
		out_lanes = off < NARROW_TILES ? 2 : 1;
		out_piece = p;
		return true;
	}
	return false;
}

int Narrow_Anchor_Subtile(int piece, int lanes)
{
	int const rows = lanes + 2;
	int const deck = lanes;
	switch (piece) {
	case NARROW_PIECE_WEST: return deck * 3 + 1;
	case NARROW_PIECE_EAST:
	case NARROW_PIECE_PIER_EW: return deck * 2;
	case NARROW_PIECE_NORTH: return rows + deck;
	case NARROW_PIECE_SOUTH:
	case NARROW_PIECE_PIER_NS: return deck;
	default: return -1;
	}
}

bool Is_Any_High_Bridge_Tile(Book const & book, int tile)
{
	if (Is_Stock_Road_Bridge_Tile(book, tile) || Is_Stock_Rail_Bridge_Tile(book, tile)) return true;
	if (TileSet const * susp = Suspension_Set(book); Is_In_Set(susp, tile)) return true;
	int p = -1, l = 0;
	bool r = false, h = false;
	return Is_Narrow_Head_Or_Pier(book, tile, p, l, r, h);
}

bool Is_Tunnel_Tile(Book const & book, int tile)
{
	if (tile == MapLand::TILE_NONE) return false;
	for (char const * key : {"Tunnels", "TrackTunnels", "DirtTunnels", "DirtTrackTunnels"}) {
		if (Is_In_Set(book.Set(key), tile)) return true;
	}
	if (TileSet const * ts = book.Set("Tunnels")) {
		if (Is_In_Set(book.Set(ts->Number + 1), tile)) return true;
	}
	int const further = HalfCliff::Further_Of_Tile(tile);
	if (further >= HalfCliff::FURTHER_LIT_ROAD_TUNNELS && further <= HalfCliff::FURTHER_LIT_RAIL_TUNNELS) return true;
	if (HalfCliff::Is_ElevRail_Tunnel(further)) return true;
	return false;
}

bool Is_Straight_Cliff_Tile(Book const & book, int tile, int & out_side)
{
	out_side = -1;
	TileSet const * cs = book.Set("CliffSet");
	if (Is_In_Set(cs, tile)) {
		int const edge = RMGSlopes::Edge_Of(tile - cs->First);
		if (edge != RMGRoads::NO_SIDE) {
			out_side = edge;
			return true;
		}
		return false;
	}
	int const further = HalfCliff::Further_Of_Tile(tile);
	if (further >= 0 && HalfCliff::Is_Full_Slope(further)) {
		int const piece = tile - HalfCliff::FURTHER_SETS[further].FirstTile;
		HalfCliff::PlainPiece const pp = HalfCliff::Plain_Piece(further, piece);
		if (pp.Set == HalfCliff::PlainSet::CLIFF) {
			int const edge = RMGSlopes::Edge_Of(pp.Piece);
			if (edge != RMGRoads::NO_SIDE) {
				out_side = edge;
				return true;
			}
		}
	}
	return false;
}

bool Is_Half_Cliff_Rock(Book const & book, MapLand::Cell const & cell)
{
	if (cell.Tile == MapLand::TILE_NONE) return false;
	SubShape const sub = Sub_Of(book, cell);
	if (sub.Kind != Ground::ROCK) return false;
	HalfCliff::Role const role = HalfCliff::Role_Of_Tile(cell.Tile);
	if (role == HalfCliff::Role::CLIFF || role == HalfCliff::Role::RAMP) return true;
	int const further = HalfCliff::Further_Of_Tile(cell.Tile);
	if (further >= 0) {
		HalfCliff::PlainPiece const pp = HalfCliff::Plain_Piece(further, cell.Tile - HalfCliff::FURTHER_SETS[further].FirstTile);
		if (pp.Set == HalfCliff::PlainSet::HALF_CLIFF || pp.Set == HalfCliff::PlainSet::HALF_RAMP) return true;
	}
	return false;
}

bool Is_Water_Cell(Book const & book, MapLand::Cell const & cell)
{
	if (cell.Overlay != MapLand::OVERLAY_NONE && Overlay_Is_Standing_Low_Bridge(static_cast<OverlayType>(cell.Overlay))) return false;
	SubShape const sub = Sub_Of(book, cell);
	if (sub.Kind == Ground::WATER) return true;
	if (Is_In_Set(book.Set("WaterSet"), cell.Tile)) return true;
	return false;
}

bool Is_Wet_Or_Shore_Cell(Book const & book, MapLand::Cell const & cell)
{
	if (Is_Water_Cell(book, cell)) return true;
	SubShape const sub = Sub_Of(book, cell);
	if (sub.Kind == Ground::BEACH) return true;
	if (Is_In_Set(book.Set("ShorePieces"), cell.Tile)) return true;
	return false;
}

bool Is_Blocking_Overlay(int ov)
{
	return ov != MapLand::OVERLAY_NONE;
}

bool Is_Any_Bridge_Overlay(int ov)
{
	if (ov == MapLand::OVERLAY_NONE) return false;
	OverlayType const ot = static_cast<OverlayType>(ov);
	return Overlay_Is_High_Deck(ot) || Overlay_Is_Any_Low_Bridge(ot) || Low_Bridge_End_Index(ot) != 0;
}

// -----------------------------------------------------------------------------
// Local edit accumulator (never copies Land; keeps each cell once with true Before)
// -----------------------------------------------------------------------------

struct Patch {
	Land const & Base;
	std::vector<MapLand::CellEdit> Edits;

	explicit Patch(Land const & base) : Base(base) {}

	MapLand::Cell Effective(int x, int y) const
	{
		for (MapLand::CellEdit const & e : Edits) {
			if (e.X == x && e.Y == y) return e.After;
		}
		if (MapLand::Cell const * c = Base.Get(x, y)) return *c;
		return MapLand::Cell{};
	}

	MapLand::Cell * Edit_Cell(int x, int y)
	{
		MapLand::Cell const * orig = Base.Get(x, y);
		if (!orig) return nullptr;
		for (MapLand::CellEdit & e : Edits) {
			if (e.X == x && e.Y == y) return &e.After;
		}
		Edits.push_back(MapLand::CellEdit{x, y, *orig, *orig});
		return &Edits.back().After;
	}

	void Stamp_Tile(Book const & book, int tile, Place origin, int base_height, bool clear_overlay = true)
	{
		TileShape const & ts = book.Shape(tile);
		if (!ts.Exists()) return;
		for (int sy = 0; sy < ts.Height; ++sy) {
			for (int sx = 0; sx < ts.Width; ++sx) {
				SubShape const * sub = ts.At(sx, sy);
				if (!sub || !sub->Present) continue;
				int const cx = origin.X + sx;
				int const cy = origin.Y + sy;
				MapLand::Cell * dst = Edit_Cell(cx, cy);
				if (!dst) continue;
				dst->Tile = tile;
				dst->SubTile = static_cast<std::uint8_t>(sy * ts.Width + sx);
				dst->Height = static_cast<std::int8_t>(base_height + sub->Height);
				dst->Present = true;
				if (clear_overlay) {
					dst->Overlay = MapLand::OVERLAY_NONE;
					dst->OverlayData = 0;
				}
			}
		}
	}

	void Set_Overlay(int x, int y, OverlayType ov, std::uint8_t data)
	{
		if (MapLand::Cell * dst = Edit_Cell(x, y)) {
			dst->Overlay = static_cast<std::int32_t>(ov);
			dst->OverlayData = data;
		}
	}

	void Set_Under_Overlay_Data(int x, int y, std::uint8_t data)
	{
		MapLand::Cell const cur = Effective(x, y);
		if (cur.Overlay != MapLand::OVERLAY_NONE) return;
		if (cur.OverlayData == data) return;
		if (MapLand::Cell * dst = Edit_Cell(x, y)) {
			dst->OverlayData = data;
		}
	}

	void Finalize(Plan & plan)
	{
		plan.Cells.Edits.clear();
		plan.Cells.Edits.reserve(Edits.size());
		for (MapLand::CellEdit const & e : Edits) {
			if (e.Before != e.After) plan.Cells.Edits.push_back(e);
		}
	}
};

void Mend_Cut_Cliff_Beside(Patch & patch, Book const & book, bool ew, int side, int rim_u, int t_cell, int adjacent_t)
{
	TileSet const * cs = book.Set("CliffSet");
	if (!cs || cs->First < 0) return;
	Place const rim = ew ? Place{rim_u, t_cell} : Place{t_cell, rim_u};
	MapLand::Cell const * c = patch.Base.Get(rim.X, rim.Y);
	if (!c || !Is_In_Set(cs, c->Tile)) return;
	int const piece = c->Tile - cs->First;
	if (RMGSlopes::Edge_Of(piece) != side) return;
	int const single_off = RMGSlopes::Single_Of(side);
	if (piece == single_off) return;
	int const single_tile = cs->First + single_off;
	if (!book.Shape(single_tile).Exists()) return;

	bool const is_x = RMGRoads::Is_Along_X(side);
	int const width = is_x ? (side == RMGRoads::EAST ? 2 : 1) : 2;
	bool const is_first = (is_x ? c->SubTile / width : c->SubTile % width) == 0;
	bool const is_before = (t_cell < adjacent_t);
	if (is_before != is_first) return;

	if (MapLand::Cell * dst = patch.Edit_Cell(rim.X, rim.Y)) {
		dst->Tile = single_tile;
		dst->SubTile = 0;
		dst->Present = true;
	}
	if (side == RMGRoads::EAST || side == RMGRoads::SOUTH) {
		Place const foot = ew ? Place{rim_u + 1, t_cell} : Place{t_cell, rim_u + 1};
		if (MapLand::Cell * dst = patch.Edit_Cell(foot.X, foot.Y)) {
			dst->Tile = single_tile;
			dst->SubTile = 1;
			dst->Present = true;
		}
	}
}

void Add_Unique_Place(std::vector<Place> & list, Place p)
{
	for (Place const & q : list) {
		if (q == p) return;
	}
	list.push_back(p);
}

Plan Fail_Plan(std::string why, std::vector<Place> shown)
{
	Plan plan;
	plan.Why = std::move(why);
	plan.Shown = std::move(shown);
	return plan;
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

bool Is_Standing_Reason(std::string_view why) noexcept
{
	return why == "A building is in the way." || why == "A tree is in the way."
		|| why == "A unit is in the way." || why == "Something is in the way.";
}

bool Is_Repair_Hut(Standing const & s) noexcept
{
	return Equal_NoCase(s.Section, "Structures")
		&& (Equal_NoCase(s.Type, "CABHUT") || Equal_NoCase(s.Type, "CTBHUT"));
}

void Prefer_Why(std::string & dst, std::string const & cand)
{
	if (cand.empty()) return;
	if (dst.empty() || (Is_Standing_Reason(cand) && !Is_Standing_Reason(dst))) dst = cand;
}

struct StandingIndex {
	std::unordered_map<std::uint64_t, char const *> Map;

	static std::uint64_t Key(int x, int y) noexcept
	{
		return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) | static_cast<std::uint32_t>(y);
	}

	explicit StandingIndex(std::vector<Standing> const & list)
	{
		if (list.empty()) return;
		for (Standing const & s : list) {
			char const * const why = Standing_Reason(s);
			for (Place const & p : s.Cells) {
				Map.emplace(Key(p.X, p.Y), why);
			}
		}
	}

	bool Empty() const noexcept { return Map.empty(); }

	char const * At(int x, int y) const noexcept
	{
		if (Map.empty()) return nullptr;
		auto const it = Map.find(Key(x, y));
		return it == Map.end() ? nullptr : it->second;
	}
};

std::vector<Place> Line_Shown(Land const & land, Place a, Place b, bool ew)
{
	std::vector<Place> shown;
	if (ew) {
		int const x0 = std::min(a.X, b.X), x1 = std::max(a.X, b.X);
		for (int x = x0; x <= x1; ++x) {
			if (land.In_Bounds(x, a.Y)) shown.push_back({x, a.Y});
		}
	} else {
		int const y0 = std::min(a.Y, b.Y), y1 = std::max(a.Y, b.Y);
		for (int y = y0; y <= y1; ++y) {
			if (land.In_Bounds(a.X, y)) shown.push_back({a.X, y});
		}
	}
	if (shown.empty()) shown.push_back(a);
	return shown;
}

// -----------------------------------------------------------------------------
// Buildable ground check (matches CellClass::Is_Clear_To_Build(SPEED_NONE) and CliffBackImpassability=2)
// -----------------------------------------------------------------------------

bool Cell_Is_Under_Existing_High_Bridge(Land const & land, int x, int y)
{
	// Check nearby deck overlays whose Set_Under_Bridge strip covers (x, y).
	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			MapLand::Cell const * c = land.Get(x + dx, y + dy);
			if (!c || c->Overlay == MapLand::OVERLAY_NONE) continue;
			OverlayType const ov = static_cast<OverlayType>(c->Overlay);
			if (ov == OVERLAY_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE1) {
				// EW deck at (x+dx, y+dy) covers y in [deck.Y - 2, deck.Y + 1].
				if (dx == 0 && dy >= -1 && dy <= 2) return true;
			} else if (ov == OVERLAY_BRIDGE2 || ov == OVERLAY_RAIL_BRIDGE2) {
				// NS deck at (x+dx, y+dy) covers x in [deck.X - 2, deck.X + 1].
				if (dy == 0 && dx >= -1 && dx <= 2) return true;
			} else if (Overlay_Is_Narrow_High_Bridge(ov)) {
				int const lanes = High_Bridge_Lanes(ov);
				if (High_Bridge_Facing(ov) == FACING_N) {
					if (dx == 0 && dy >= 0 && dy <= lanes) return true;
				} else {
					if (dy == 0 && dx >= 0 && dx <= lanes) return true;
				}
			} else if (Overlay_Is_Elevated_Rail(ov)) {
				if (dx == 0 && dy == 0) return true;
			}
		}
	}
	return false;
}

bool Is_Behind_Cliff(Patch const & patch, Book const & book, int x, int y, int h)
{
	// Matches cell.cpp:1575-1589 (CliffBackImpassability == 2).
	static constexpr int FULL_DX[6] = {0, -1, 2, 1, -1, 1};
	static constexpr int FULL_DY[6] = {-1, 0, 2, 1, 1, -1};
	for (int i = 0; i < 6; ++i) {
		if (!patch.Base.In_Bounds(x + FULL_DX[i], y + FULL_DY[i])) continue;
		if (patch.Effective(x + FULL_DX[i], y + FULL_DY[i]).Height >= h + 4) return true;
	}
	for (int i = 0; i < HalfCliff::BACK_NEIGHBOURS; ++i) {
		int const nx = x + HalfCliff::BACK_DX[i];
		int const ny = y + HalfCliff::BACK_DY[i];
		if (!patch.Base.In_Bounds(nx, ny)) continue;
		MapLand::Cell const nc = patch.Effective(nx, ny);
		if (nc.Height >= h + HalfCliff::LEVELS && Is_Half_Cliff_Rock(book, nc)) return true;
	}
	return false;
}

bool Can_Place_Hut_At(Patch const & patch, Book const & book, StandingIndex const & standing, int x, int y, int req_height, bool allow_road = false)
{
	if (!patch.Base.In_Bounds(x, y)) return false;
	if (standing.At(x, y) != nullptr) return false;
	MapLand::Cell const c = patch.Effective(x, y);
	if (c.Height != req_height) return false;
	if (c.Overlay != MapLand::OVERLAY_NONE) return false;
	if (Is_Any_High_Bridge_Tile(book, c.Tile) || Is_Tunnel_Tile(book, c.Tile)) return false;
	if (Cell_Is_Under_Existing_High_Bridge(patch.Base, x, y)) return false;
	int const further = HalfCliff::Further_Of_Tile(c.Tile);
	if (further >= 0 && HalfCliff::Is_Closed_To_Building(further)) return false;
	SubShape const sub = Sub_Of(book, c);
	if (sub.Ramp != 0) return false;
	if (sub.Kind != Ground::CLEAR && sub.Kind != Ground::ROUGH && (!allow_road || sub.Kind != Ground::ROAD)) return false;
	if (Is_Behind_Cliff(patch, book, x, y, c.Height)) return false;
	return true;
}

// -----------------------------------------------------------------------------
// High bridge bank / valley / pier helpers
// -----------------------------------------------------------------------------

bool Cell_Valid_For_High_Rim(Land const & land, Book const & book, int x, int y, int bank_h)
{
	MapLand::Cell const * c = land.Get(x, y);
	if (!c) return false;
	if (c->Height != bank_h) return false;
	if (c->Overlay != MapLand::OVERLAY_NONE) return false;
	if (Is_Any_High_Bridge_Tile(book, c->Tile) || Is_Tunnel_Tile(book, c->Tile)) return false;
	if (Cell_Is_Under_Existing_High_Bridge(land, x, y)) return false;
	SubShape const sub = Sub_Of(book, *c);
	if (sub.Ramp != 0 || sub.Kind == Ground::WATER) return false;
	return true;
}

bool Cell_Valid_For_High_Valley(Land const & land, Book const & book, int x, int y, int valley_h, bool need_dry, bool check_overlay)
{
	MapLand::Cell const * c = land.Get(x, y);
	if (!c) return false;
	if (c->Height != valley_h) return false;
	if (Is_Any_High_Bridge_Tile(book, c->Tile) || Is_Tunnel_Tile(book, c->Tile)) return false;
	if (Cell_Is_Under_Existing_High_Bridge(land, x, y)) return false;
	if (check_overlay && c->Overlay != MapLand::OVERLAY_NONE) return false;
	SubShape const sub = Sub_Of(book, *c);
	if (sub.Ramp != 0) return false;
	if (need_dry && (sub.Kind == Ground::WATER || Is_Water_Cell(book, *c))) return false;
	return true;
}

// Counts road/rail approach cells directly behind both rims to prefer lane-aligned placements.
int Approach_Bonus(Land const & land, Book const & book, bool ew, int first_rim, int last_rim, int top_t, int lanes, bool is_rail)
{
	int bonus = 0;
	int const first_lane = 1;
	for (int lane = first_lane; lane < first_lane + lanes; ++lane) {
		int const t = top_t + lane;
		for (int u : {first_rim - 1, last_rim + 1}) {
			int const x = ew ? u : t;
			int const y = ew ? t : u;
			MapLand::Cell const * c = land.Get(x, y);
			if (!c) continue;
			SubShape const sub = Sub_Of(book, *c);
			if (is_rail) {
				if (sub.Kind == Ground::RAIL || (c->Overlay >= OVERLAY_TRAIN_01 && c->Overlay <= OVERLAY_TRAIN_16)) bonus += 2;
			} else {
				if (sub.Kind == Ground::ROAD) bonus += 2;
			}
		}
	}
	return bonus;
}

struct ValleySpan {
	int FirstRim = 0;
	int LastRim = 0;
	int ValleyWidth = 0;
	bool Ok = false;
	std::string Why;
};

// Finds the contiguous valley at (bank_h - HIGH_DROP) between a_u and b_u across rows [top_t .. top_t + rows - 1].
ValleySpan Find_High_Valley(Land const & land, Book const & book, StandingIndex const & standing, bool ew, int a_u, int b_u, int top_t, int rows, int bank_h)
{
	ValleySpan vs;
	if (bank_h < HIGH_DROP) {
		vs.Why = "A high bridge needs banks at least four levels above the valley.";
		return vs;
	}
	int const valley_h = bank_h - HIGH_DROP;
	auto cell_at = [&](int u, int r) -> MapLand::Cell const * {
		return ew ? land.Get(u, top_t + r) : land.Get(top_t + r, u);
	};

	auto all_at = [&](int u, int h) -> bool {
		for (int r = 0; r < rows; ++r) {
			MapLand::Cell const * c = cell_at(u, r);
			if (!c || c->Height != h) return false;
		}
		return true;
	};
	auto any_below = [&](int u) -> bool {
		for (int r = 0; r < rows; ++r) {
			MapLand::Cell const * c = cell_at(u, r);
			if (!c) return false;
			if (c->Height < bank_h) return true;
		}
		return false;
	};

	// Walk inward from a_u until the ground drops off the near bank.
	int v_start = -1;
	for (int u = a_u; u <= b_u; ++u) {
		if (any_below(u)) {
			v_start = u;
			break;
		}
	}
	if (v_start < 0) {
		vs.Why = "There is no valley four levels below the banks here.";
		return vs;
	}
	// Find the near rim at or just before v_start.
	int first_rim = v_start - 1;
	if (first_rim < a_u - 2) {
		vs.Why = "Start the bridge on the high bank.";
		return vs;
	}
	// If the user clicked right on the cliff foot, allow stepping back 1 cell to find the rim.
	if (v_start == a_u && all_at(a_u - 1, bank_h)) {
		first_rim = a_u - 1;
	}
	if (!all_at(first_rim, bank_h)) {
		vs.Why = "The banks are not flat and wide enough for the bridge heads.";
		return vs;
	}

	// Find the far rim where all rows rise back to bank_h.
	int last_rim = -1;
	for (int u = v_start; u <= b_u + 1; ++u) {
		if (all_at(u, bank_h)) {
			last_rim = u;
			break;
		}
	}
	if (last_rim < 0) {
		vs.Why = "The far bank must be level with the near bank.";
		return vs;
	}

	// Check both rims are buildable bank edges and the whole valley sits at bank_h - 4.
	for (int r = 0; r < rows; ++r) {
		int const x0 = ew ? first_rim : top_t + r;
		int const y0 = ew ? top_t + r : first_rim;
		int const x1 = ew ? last_rim : top_t + r;
		int const y1 = ew ? top_t + r : last_rim;
		if (char const * const st = standing.At(x0, y0)) { vs.Why = st; return vs; }
		if (char const * const st = standing.At(x1, y1)) { vs.Why = st; return vs; }
		if (!Cell_Valid_For_High_Rim(land, book, x0, y0, bank_h) || !Cell_Valid_For_High_Rim(land, book, x1, y1, bank_h)) {
			MapLand::Cell const * c0 = land.Get(x0, y0);
			MapLand::Cell const * c1 = land.Get(x1, y1);
			if (!c0 || !c1) vs.Why = "Stay inside the map.";
			else if ((c0->Overlay != MapLand::OVERLAY_NONE || c1->Overlay != MapLand::OVERLAY_NONE)
				|| Is_Any_High_Bridge_Tile(book, c0->Tile) || Is_Any_High_Bridge_Tile(book, c1->Tile))
				vs.Why = "Another bridge or obstacle blocks the bank.";
			else vs.Why = "The banks are not flat and wide enough for the bridge heads.";
			return vs;
		}
	}

	int const v_end = last_rim - 1;
	for (int u = v_start; u <= v_end; ++u) {
		// Near head foot (u == v_start, v_start+1) and far head foot (u == v_end) stamp all `rows`;
		// between heads, only the deck-shadow rows [0 .. rows - 2] lie under the bridge (piers check all rows separately).
		bool const is_head_foot = (u <= v_start + 1) || (u == v_end);
		int const check_rows = is_head_foot ? rows : (rows - 1);
		for (int r = 0; r < check_rows; ++r) {
			MapLand::Cell const * c = cell_at(u, r);
			if (!c) {
				vs.Why = "Stay inside the map.";
				return vs;
			}
			if (c->Height != valley_h) {
				vs.Why = "The valley must lie four levels below the banks.";
				return vs;
			}
			int const cx = ew ? u : top_t + r;
			int const cy = ew ? top_t + r : u;
			if (char const * const st = standing.At(cx, cy)) {
				vs.Why = st;
				return vs;
			}
			if (Is_Any_High_Bridge_Tile(book, c->Tile) || Is_Tunnel_Tile(book, c->Tile) || Cell_Is_Under_Existing_High_Bridge(land, cx, cy)) {
				vs.Why = "Another bridge or obstacle blocks this crossing.";
				return vs;
			}
			if (is_head_foot) {
				if (c->Overlay != MapLand::OVERLAY_NONE) {
					vs.Why = "Clear obstacles below the bridge heads first.";
					return vs;
				}
				if (Sub_Of(book, *c).Ramp != 0) {
					vs.Why = "The ground under the bridge heads must be flat.";
					return vs;
				}
			}
		}
	}

	vs.FirstRim = first_rim;
	vs.LastRim = last_rim;
	vs.ValleyWidth = v_end - v_start + 1;
	vs.Ok = true;
	return vs;
}

// Plans evenly spaced piers (each 2 cells along: pier_pos and pier_pos+1) so every sub-span is in [min_span, max_span].
bool Find_Piers(
	Land const & land, Book const & book, StandingIndex const & standing, bool ew, int anchor_near, int anchor_far, int top_t, int rows,
	int valley_h, int min_span, int max_span, bool allow_water, std::vector<int> & out_piers, std::vector<bool> & out_wet)
{
	out_piers.clear();
	out_wet.clear();
	int const total_gap = anchor_far - anchor_near - 1;
	if (total_gap < min_span) return false;
	if (total_gap <= max_span) return true;

	auto pier_ok = [&](int p, bool & wet) -> bool {
		bool all_dry = true;
		bool all_water = true;
		for (int r = 0; r < rows; ++r) {
			for (int d = 0; d <= 1; ++d) {
				int const cx = ew ? (p + d) : (top_t + r);
				int const cy = ew ? (top_t + r) : (p + d);
				if (standing.At(cx, cy) != nullptr) return false;
				if (!Cell_Valid_For_High_Valley(land, book, cx, cy, valley_h, false, true)) return false;
				MapLand::Cell const * c = land.Get(cx, cy);
				bool const w = Is_Water_Cell(book, *c);
				if (w) all_dry = false;
				else all_water = false;
			}
		}
		if (all_dry) { wet = false; return true; }
		if (allow_water && all_water) { wet = true; return true; }
		return false;
	};

	// Dynamic programming over anchor positions in [anchor_near .. anchor_far] to find minimum-pier balanced layout.
	int const span_n = anchor_far - anchor_near;
	std::vector<int> valid_pier(static_cast<std::size_t>(span_n + 1), 0);
	std::vector<bool> is_wet(static_cast<std::size_t>(span_n + 1), false);
	for (int d = min_span + 1; d <= span_n - min_span - 1; ++d) {
		bool w = false;
		if (pier_ok(anchor_near + d, w)) {
			valid_pier[static_cast<std::size_t>(d)] = 1;
			is_wet[static_cast<std::size_t>(d)] = w;
		}
	}

	int const INF = 1000000;
	std::vector<int> best_cnt(static_cast<std::size_t>(span_n + 1), INF);
	std::vector<int> best_pen(static_cast<std::size_t>(span_n + 1), INF);
	std::vector<int> prev(static_cast<std::size_t>(span_n + 1), -1);
	best_cnt[0] = 0;
	best_pen[0] = 0;

	int const ideal = std::max(min_span, std::min(max_span, (max_span + min_span) / 2));
	for (int cur = 0; cur < span_n; ++cur) {
		if (best_cnt[static_cast<std::size_t>(cur)] >= INF) continue;
		for (int len = min_span; len <= max_span; ++len) {
			int const nxt = cur + len + 1;
			if (nxt > span_n) break;
			if (nxt < span_n && !valid_pier[static_cast<std::size_t>(nxt)]) continue;
			// Note: pier at cur occupies cur and cur+1; next pier at nxt occupies nxt and nxt+1.
			// Because len >= min_span >= 1, nxt >= cur + 2 so piers never overlap.
			int const ncnt = best_cnt[static_cast<std::size_t>(cur)] + (nxt < span_n ? 1 : 0);
			int const diff = len - ideal;
			int const npen = best_pen[static_cast<std::size_t>(cur)] + diff * diff;
			if (ncnt < best_cnt[static_cast<std::size_t>(nxt)]
				|| (ncnt == best_cnt[static_cast<std::size_t>(nxt)] && npen < best_pen[static_cast<std::size_t>(nxt)])) {
				best_cnt[static_cast<std::size_t>(nxt)] = ncnt;
				best_pen[static_cast<std::size_t>(nxt)] = npen;
				prev[static_cast<std::size_t>(nxt)] = cur;
			}
		}
	}

	if (best_cnt[static_cast<std::size_t>(span_n)] >= INF) return false;
	for (int p = prev[static_cast<std::size_t>(span_n)]; p > 0; p = prev[static_cast<std::size_t>(p)]) {
		out_piers.push_back(anchor_near + p);
		out_wet.push_back(is_wet[static_cast<std::size_t>(p)]);
	}
	std::reverse(out_piers.begin(), out_piers.end());
	std::reverse(out_wet.begin(), out_wet.end());
	return true;
}

// -----------------------------------------------------------------------------
// Stock High Road / Rail Bridge (3 lanes, BridgeSet / TrainBridgeSet)
// -----------------------------------------------------------------------------

// Verifies the exact engine repair-hut rules in MapClass::Can_Repair_Bridge (map.cpp:12858)
// and MapClass::Repair_Bridge / Repair_Train_Bridge (map.cpp:5814, 4608).
bool Stock_Hut_Works(
	Patch const & patch, TileSet const * bridge_set, bool ew,
	int anchor_near, int anchor_far, int deck_t, Place hut)
{
	if (!bridge_set) return false;
	int const base = bridge_set->First;
	// 1. Can_Repair_Bridge [-2..+2] scan: last matching BridgeSet/TrainBridgeSet/LowBridge cell must be an end piece (0..5).
	bool found_end = false;
	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			int const px = hut.X + dx;
			int const py = hut.Y + dy;
			if (!patch.Base.In_Bounds(px, py)) continue;
			MapLand::Cell const c = patch.Effective(px, py);
			if (c.Tile >= base && c.Tile < base + STOCK_BRIDGE_COUNT) {
				int const off = c.Tile - base;
				found_end = (off >= 0 && off <= 5);
			} else if (Overlay_Is_Any_Low_Bridge(static_cast<OverlayType>(c.Overlay))) {
				found_end = false;
			}
		}
	}
	if (!found_end) return false;

	// 2. Repair_Bridge / Repair_Train_Bridge 8-ray walk (1..3 steps) must hit an IsUnderBridge cell of this bridge.
	auto is_under = [&](int px, int py) -> bool {
		if (ew) {
			return px > anchor_near && px < anchor_far && py >= deck_t - 2 && py <= deck_t + 1;
		}
		return py > anchor_near && py < anchor_far && px >= deck_t - 2 && px <= deck_t + 1;
	};
	static constexpr int DX[8] = {0, 1, 1, 1, 0, -1, -1, -1};
	static constexpr int DY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
	for (int dir = 0; dir < 8; ++dir) {
		for (int step = 1; step <= 3; ++step) {
			int const px = hut.X + DX[dir] * step;
			int const py = hut.Y + DY[dir] * step;
			if (!patch.Base.In_Bounds(px, py)) break;
			if (is_under(px, py)) return true;
		}
	}
	return false;
}

bool Find_Stock_Hut(
	Patch const & patch, Book const & book, StandingIndex const & standing, TileSet const * bridge_set, bool ew,
	int anchor_near, int anchor_far, int top_t, int bank_h, bool far_end, Place & out_hut)
{
	int const deck_t = top_t + 2;
	int const rim = far_end ? (anchor_far + 1) : (anchor_near - 1);
	int const back = far_end ? 1 : -1;
	// Prefer non-road cells right beside the head on either side, then step back along the bank.
	for (int allow_road = 0; allow_road < 2; ++allow_road) {
		for (int out = 1; out <= 2; ++out) {
			for (int step = 0; step <= 2; ++step) {
				for (int side = 0; side < 2; ++side) {
					int const u = rim + step * back;
					int const t = side == 0 ? (top_t + 4 + out) : (top_t - out);
					Place const cand = ew ? Place{u, t} : Place{t, u};
					if (!Can_Place_Hut_At(patch, book, standing, cand.X, cand.Y, bank_h, allow_road != 0)) continue;
					if (Stock_Hut_Works(patch, bridge_set, ew, anchor_near, anchor_far, deck_t, cand)) {
						out_hut = cand;
						return true;
					}
				}
			}
		}
	}
	return false;
}

Plan Plan_Stock_High(Land const & land, Book const & book, StandingIndex const & standing, bool is_rail, Place from, Place to, bool huts)
{
	TileSet const * set = book.Set(is_rail ? "TrainBridgeSet" : "BridgeSet");
	if (!set || set->Count < STOCK_BRIDGE_COUNT || !Tile_Range_Exists(book, set->First, 6)) {
		return Fail_Plan("This theatre does not have that bridge.", {from, to});
	}
	StockOffsets const off = Stock_Offsets(book);

	bool const ew = std::abs(to.X - from.X) >= std::abs(to.Y - from.Y);
	Place a = from, b = to;
	if ((ew ? a.X : a.Y) > (ew ? b.X : b.Y)) std::swap(a, b);
	int const a_u = ew ? a.X : a.Y;
	int const b_u = ew ? b.X : b.Y;
	int const click_t = ew ? from.Y : from.X;
	int const other_t = ew ? to.Y : to.X;
	std::vector<Place> const fallback_shown = Line_Shown(land, from, to, ew);

	MapLand::Cell const * ca = land.Get(a.X, a.Y);
	MapLand::Cell const * cb = land.Get(b.X, b.Y);
	if (!ca || !cb) return Fail_Plan("Stay inside the map.", fallback_shown);
	if (ca->Height != cb->Height) return Fail_Plan("The banks are not level.", fallback_shown);
	int const bank_h = ca->Height;
	int const valley_h = bank_h - HIGH_DROP;

	constexpr int ROWS = 5;
	constexpr int DECK_ROW = 2;
	std::vector<int> cand_tops;
	for (int dt : {0, -1, 1, -2, 2}) cand_tops.push_back(click_t - DECK_ROW + dt);
	if (other_t != click_t && std::abs(other_t - click_t) <= 3) {
		int const ot = other_t - DECK_ROW;
		if (std::find(cand_tops.begin(), cand_tops.end(), ot) == cand_tops.end()) cand_tops.push_back(ot);
	}

	bool found = false;
	int best_score = std::numeric_limits<int>::min();
	int best_top = 0, best_first_rim = 0, best_last_rim = 0;
	std::vector<int> best_piers;
	std::string first_why;

	for (int top_t : cand_tops) {
		ValleySpan const vs = Find_High_Valley(land, book, standing, ew, a_u, b_u, top_t, ROWS, bank_h);
		if (!vs.Ok) {
			Prefer_Why(first_why, vs.Why);
			continue;
		}
		int const anchor_near = vs.FirstRim + 1;
		int const anchor_far = vs.LastRim - 1;
		int const gap = anchor_far - anchor_near - 1;
		if (gap < 1) {
			if (first_why.empty()) first_why = "The gap is too narrow for this bridge.";
			continue;
		}
		// Check deck row cells between heads for blocking overlays/ramps.
		bool deck_ok = true;
		for (int u = anchor_near + 1; u < anchor_far; ++u) {
			int const dx = ew ? u : (top_t + DECK_ROW);
			int const dy = ew ? (top_t + DECK_ROW) : u;
			MapLand::Cell const * dc = land.Get(dx, dy);
			if (!dc || dc->Overlay != MapLand::OVERLAY_NONE || Sub_Of(book, *dc).Ramp != 0) {
				deck_ok = false;
				break;
			}
		}
		if (!deck_ok) {
			if (first_why.empty()) first_why = "Clear obstacles along the crossing first.";
			continue;
		}

		std::vector<int> piers;
		std::vector<bool> wet;
		if (!Find_Piers(land, book, standing, ew, anchor_near, anchor_far, top_t, ROWS, valley_h, 2, STOCK_MAX_SPAN, true, piers, wet)) {
			if (first_why.empty()) first_why = "The gap is too wide without level ground for piers.";
			continue;
		}
		int const dist_pen = std::abs((top_t + DECK_ROW) - click_t) * 20;
		int const bonus = Approach_Bonus(land, book, ew, vs.FirstRim, vs.LastRim, top_t, 3, is_rail);
		int const score = bonus - dist_pen;
		if (!found || score > best_score) {
			found = true;
			best_score = score;
			best_top = top_t;
			best_first_rim = vs.FirstRim;
			best_last_rim = vs.LastRim;
			best_piers = std::move(piers);
		}
	}

	if (!found) {
		return Fail_Plan(first_why.empty() ? "The banks do not fit this bridge." : first_why, fallback_shown);
	}

	int const anchor_near = best_first_rim + 1;
	int const anchor_far = best_last_rim - 1;
	int const deck_t = best_top + DECK_ROW;
	int const base = set->First;

	Patch patch(land);
	if (ew) {
		patch.Stamp_Tile(book, base + off.TopLeft, Place{best_first_rim, best_top}, valley_h);
		patch.Stamp_Tile(book, base + off.BottomRight, Place{anchor_far, best_top}, valley_h);
		for (int p : best_piers) {
			patch.Stamp_Tile(book, base + off.MiddleEW, Place{p, best_top}, valley_h);
		}
	} else {
		patch.Stamp_Tile(book, base + off.TopRight, Place{best_top, best_first_rim}, valley_h);
		patch.Stamp_Tile(book, base + off.BottomLeft, Place{best_top, anchor_far}, valley_h);
		for (int p : best_piers) {
			patch.Stamp_Tile(book, base + off.MiddleNS, Place{best_top, p}, valley_h);
		}
	}
	Mend_Cut_Cliff_Beside(patch, book, ew, ew ? RMGRoads::EAST : RMGRoads::SOUTH, best_first_rim, best_top - 1, best_top);
	Mend_Cut_Cliff_Beside(patch, book, ew, ew ? RMGRoads::EAST : RMGRoads::SOUTH, best_first_rim, best_top + ROWS, best_top + ROWS - 1);
	Mend_Cut_Cliff_Beside(patch, book, ew, ew ? RMGRoads::WEST : RMGRoads::NORTH, best_last_rim, best_top - 1, best_top);
	Mend_Cut_Cliff_Beside(patch, book, ew, ew ? RMGRoads::WEST : RMGRoads::NORTH, best_last_rim, best_top + ROWS, best_top + ROWS - 1);

	OverlayType const deck_ov = is_rail
		? (ew ? OVERLAY_RAIL_BRIDGE1 : OVERLAY_RAIL_BRIDGE2)
		: (ew ? OVERLAY_BRIDGE1 : OVERLAY_BRIDGE2);
	std::uint8_t const deck_data = ew ? OVERLAYDATA_BRIDGE_EW_FULL1 : OVERLAYDATA_BRIDGE_NS_FULL1;

	auto is_pier_anchor = [&](int u) {
		return std::find(best_piers.begin(), best_piers.end(), u) != best_piers.end();
	};
	for (int u = anchor_near + 1; u < anchor_far; ++u) {
		if (is_pier_anchor(u)) continue;
		if (ew) {
			patch.Set_Overlay(u, deck_t, deck_ov, deck_data);
			for (int row_off : {-2, -1, 1}) {
				patch.Set_Under_Overlay_Data(u, deck_t + row_off, deck_data);
			}
		} else {
			patch.Set_Overlay(deck_t, u, deck_ov, deck_data);
			for (int col_off : {-2, -1, 1}) {
				patch.Set_Under_Overlay_Data(deck_t + col_off, u, deck_data);
			}
		}
	}

	Plan plan;
	patch.Finalize(plan);
	for (int u = best_first_rim; u <= best_last_rim; ++u) {
		for (int r = 0; r < ROWS; ++r) {
			Place const p = ew ? Place{u, best_top + r} : Place{best_top + r, u};
			if (land.In_Bounds(p.X, p.Y)) plan.Shown.push_back(p);
		}
	}

	if (!standing.Empty()) {
		for (MapLand::CellEdit const & e : plan.Cells.Edits) {
			if (char const * const st = standing.At(e.X, e.Y)) return Fail_Plan(st, plan.Shown);
		}
	}

	if (huts) {
		Place h0{}, h1{};
		if (Find_Stock_Hut(patch, book, standing, set, ew, anchor_near, anchor_far, best_top, bank_h, false, h0)) {
			plan.NewObjects.push_back(Object{"Structures", "CABHUT", h0});
			Add_Unique_Place(plan.Shown, h0);
		}
		if (Find_Stock_Hut(patch, book, standing, set, ew, anchor_near, anchor_far, best_top, bank_h, true, h1) && !(h1 == h0)) {
			plan.NewObjects.push_back(Object{"Structures", "CABHUT", h1});
			Add_Unique_Place(plan.Shown, h1);
		}
	}
	return plan;
}

// -----------------------------------------------------------------------------
// Narrow High (Set 102: 2-lane concrete / 1-lane truss, road / rail) and Suspension (Set 180)
// -----------------------------------------------------------------------------

// Matches NarrowHigh::First_Span_Near (narrowhigh.cpp:250, REACH = 3).
bool Narrow_Hut_Reaches_End(Patch const & patch, Book const & book, Place hut)
{
	for (int dy = -NARROW_HUT_REACH; dy <= NARROW_HUT_REACH; ++dy) {
		for (int dx = -NARROW_HUT_REACH; dx <= NARROW_HUT_REACH; ++dx) {
			int const px = hut.X + dx;
			int const py = hut.Y + dy;
			if (!patch.Base.In_Bounds(px, py)) continue;
			int piece = -1, lanes = 0;
			bool rail = false, hung = false;
			if (Is_Narrow_Head_Or_Pier(book, patch.Effective(px, py).Tile, piece, lanes, rail, hung)) {
				return true;
			}
		}
	}
	return false;
}

bool Find_Narrow_Hut(
	Patch const & patch, Book const & book, StandingIndex const & standing, bool ew, int anchor_near, int anchor_far,
	int top_t, int lanes, int bank_h, bool has_bank_blocks, bool far_end, Place & out_hut)
{
	int const rows = lanes + 2;
	int const anchor = far_end ? anchor_far : anchor_near;
	int const back = far_end ? 1 : -1;
	for (int allow_road = 0; allow_road < 2; ++allow_road) {
		for (int out = 1; out <= 3; ++out) {
			for (int step = 1; step <= 4; ++step) {
				if (has_bank_blocks && step == 3 && out == 1) continue;
				for (int side = 0; side < 2; ++side) {
					int const u = anchor + step * back;
					int const t = side == 0 ? (top_t + rows - 1 + out) : (top_t - out);
					Place const cand = ew ? Place{u, t} : Place{t, u};
					if (!Can_Place_Hut_At(patch, book, standing, cand.X, cand.Y, bank_h, allow_road != 0)) continue;
					if (Narrow_Hut_Reaches_End(patch, book, cand)) {
						out_hut = cand;
						return true;
					}
				}
			}
		}
	}
	return false;
}

bool Suspension_Blocks_Fit(Land const & land, Book const & book, StandingIndex const & standing, bool ew, int anchor_near, int anchor_far, int top_t, int bank_h, std::string & why)
{
	for (int u : {anchor_near - 3, anchor_far + 3}) {
		for (int r : {0, 3}) {
			int const x = ew ? u : (top_t + r);
			int const y = ew ? (top_t + r) : u;
			if (char const * const st = standing.At(x, y)) { why = st; return false; }
			if (!Cell_Valid_For_High_Rim(land, book, x, y, bank_h)) return false;
		}
	}
	return true;
}

bool Find_Suspension_Layout(
	Land const & land, Book const & book, StandingIndex const & standing, bool ew, int anchor_near, int anchor_far, int top_t,
	int bank_h, std::vector<int> & out_piers, std::vector<bool> & out_wet, bool & out_bank_blocks, std::string & why)
{
	out_piers.clear();
	out_wet.clear();
	out_bank_blocks = false;
	int const gap = anchor_far - anchor_near - 1;
	int const valley_h = bank_h - HIGH_DROP;
	if (gap < SuspensionMath::SHORTEST) {
		why = "The gap is too narrow for a suspension bridge.";
		return false;
	}

	auto pier_ok = [&](int p, bool & wet) -> bool {
		bool all_dry = true;
		bool all_water = true;
		for (int r = 0; r < 4; ++r) {
			for (int d = 0; d <= 1; ++d) {
				int const cx = ew ? (p + d) : (top_t + r);
				int const cy = ew ? (top_t + r) : (p + d);
				if (standing.At(cx, cy) != nullptr) return false;
				if (!Cell_Valid_For_High_Valley(land, book, cx, cy, valley_h, false, true)) return false;
				if (Is_Water_Cell(book, *land.Get(cx, cy))) all_dry = false;
				else all_water = false;
			}
		}
		if (all_dry) { wet = false; return true; }
		if (all_water) { wet = true; return true; }
		return false;
	};

	// Prefer 2-pier classic Lions Gate layout for gaps >= 20 (side >= 3, main 12..30, side >= 3).
	if (gap >= 2 * SuspensionMath::SIDE_LEAST + SuspensionMath::SHORTEST + 2) {
		int best_cost = std::numeric_limits<int>::max();
		int best_p0 = -1, best_p1 = -1;
		bool best_w0 = false, best_w1 = false;
		int const max_side = std::min(NARROW_MAX_SPAN, gap - SuspensionMath::SHORTEST - SuspensionMath::SIDE_LEAST - 2);
		for (int a = SuspensionMath::SIDE_LEAST; a <= max_side; ++a) {
			for (int b = SuspensionMath::SIDE_LEAST; b <= max_side; ++b) {
				int const n = gap - a - b - 2;
				if (n < SuspensionMath::SHORTEST || n > SuspensionMath::LONGEST) continue;
				int const p0 = anchor_near + a + 1;
				int const p1 = anchor_near + a + n + 2;
				bool w0 = false, w1 = false;
				if (!pier_ok(p0, w0) || !pier_ok(p1, w1)) continue;
				std::vector<int> const spans = {a, n, b};
				SuspensionMath::CrossingPlan cp;
				if (!SuspensionMath::Build_Crossing(spans, cp)) continue;
				int const cost = 4 * std::abs(a - b) + std::abs(9 * n - 5 * gap);
				if (cost < best_cost) {
					best_cost = cost;
					best_p0 = p0;
					best_p1 = p1;
					best_w0 = w0;
					best_w1 = w1;
				}
			}
		}
		if (best_p0 >= 0) {
			out_piers = {best_p0, best_p1};
			out_wet = {best_w0, best_w1};
			return true;
		}
	}

	// Single hung span (bank towers + outer cable anchorage blocks) for gap in [12, 30].
	if (gap <= SuspensionMath::LONGEST) {
		std::string bwhy;
		if (!Suspension_Blocks_Fit(land, book, standing, ew, anchor_near, anchor_far, top_t, bank_h, bwhy)) {
			why = bwhy.empty() ? "A suspension bridge needs flat bank ground three cells behind each end for its cable anchors." : bwhy;
			return false;
		}
		SuspensionMath::CrossingPlan cp;
		if (SuspensionMath::Build_Crossing({gap}, cp)) {
			out_bank_blocks = true;
			return true;
		}
	}

	why = "The gap does not fit a suspension bridge with level pier ground.";
	return false;
}

Plan Plan_Narrow_Or_Suspension(Land const & land, Book const & book, StandingIndex const & standing, int lanes, bool is_rail, bool is_hung, Place from, Place to, bool huts)
{
	TileSet const * set = is_hung ? Suspension_Set(book) : Narrow_Set(book);
	int const base_off = is_hung ? 0
		: (is_rail ? (NARROW_RAIL_FIRST + (lanes == 1 ? NARROW_RAIL_TILES : 0)) : (lanes == 1 ? NARROW_TILES : 0));
	int const need_tiles = is_hung ? SuspensionMath::TILE_COUNT : 6;
	if (!set || set->Count < base_off + need_tiles || !Tile_Range_Exists(book, set->First + base_off, need_tiles)) {
		return Fail_Plan("This theatre does not have that bridge.", {from, to});
	}

	bool const ew = std::abs(to.X - from.X) >= std::abs(to.Y - from.Y);
	Place a = from, b = to;
	if ((ew ? a.X : a.Y) > (ew ? b.X : b.Y)) std::swap(a, b);
	int const a_u = ew ? a.X : a.Y;
	int const b_u = ew ? b.X : b.Y;
	int const click_t = ew ? from.Y : from.X;
	int const other_t = ew ? to.Y : to.X;
	std::vector<Place> const fallback_shown = Line_Shown(land, from, to, ew);

	MapLand::Cell const * ca = land.Get(a.X, a.Y);
	MapLand::Cell const * cb = land.Get(b.X, b.Y);
	if (!ca || !cb) return Fail_Plan("Stay inside the map.", fallback_shown);
	if (ca->Height != cb->Height) return Fail_Plan("The banks are not level.", fallback_shown);
	int const bank_h = ca->Height;
	int const valley_h = bank_h - HIGH_DROP;

	int const rows = lanes + 2;
	int const deck_row = lanes;
	std::vector<int> cand_tops;
	for (int dt : {0, -1, 1, -2, 2}) cand_tops.push_back(click_t - deck_row + dt);
	if (other_t != click_t && std::abs(other_t - click_t) <= 3) {
		int const ot = other_t - deck_row;
		if (std::find(cand_tops.begin(), cand_tops.end(), ot) == cand_tops.end()) cand_tops.push_back(ot);
	}

	bool found = false;
	int best_score = std::numeric_limits<int>::min();
	int best_top = 0, best_first_rim = 0, best_last_rim = 0;
	std::vector<int> best_piers;
	std::vector<bool> best_wet;
	bool best_blocks = false;
	std::string first_why;

	for (int top_t : cand_tops) {
		ValleySpan const vs = Find_High_Valley(land, book, standing, ew, a_u, b_u, top_t, rows, bank_h);
		if (!vs.Ok) {
			Prefer_Why(first_why, vs.Why);
			continue;
		}
		int const anchor_near = vs.FirstRim + 1;
		int const anchor_far = vs.LastRim - 1;
		int const gap = anchor_far - anchor_near - 1;

		bool deck_ok = true;
		for (int u = anchor_near + 1; u < anchor_far; ++u) {
			int const dx = ew ? u : (top_t + deck_row);
			int const dy = ew ? (top_t + deck_row) : u;
			MapLand::Cell const * dc = land.Get(dx, dy);
			if (!dc || dc->Overlay != MapLand::OVERLAY_NONE || Sub_Of(book, *dc).Ramp != 0) {
				deck_ok = false;
				break;
			}
		}
		if (!deck_ok) {
			if (first_why.empty()) first_why = "Clear obstacles along the crossing first.";
			continue;
		}

		std::vector<int> piers;
		std::vector<bool> wet;
		bool bank_blocks = false;
		if (is_hung) {
			std::string sw;
			if (!Find_Suspension_Layout(land, book, standing, ew, anchor_near, anchor_far, top_t, bank_h, piers, wet, bank_blocks, sw)) {
				Prefer_Why(first_why, sw);
				continue;
			}
		} else if (lanes == 1) {
			if (gap < TRUSS_SHORTEST) {
				if (first_why.empty()) first_why = "The gap is too narrow for a truss bridge.";
				continue;
			}
			if (!Find_Piers(land, book, standing, ew, anchor_near, anchor_far, top_t, rows, valley_h, TRUSS_SHORTEST, TRUSS_LONGEST, false, piers, wet)) {
				if (first_why.empty()) first_why = "A truss bridge needs dry level ground for piers every six cells.";
				continue;
			}
		} else {
			if (gap < 1) {
				if (first_why.empty()) first_why = "The gap is too narrow for this bridge.";
				continue;
			}
			if (!Find_Piers(land, book, standing, ew, anchor_near, anchor_far, top_t, rows, valley_h, 2, NARROW_MAX_SPAN, false, piers, wet)) {
				if (first_why.empty()) first_why = "The gap is too wide without dry level ground for piers.";
				continue;
			}
		}

		int const dist_pen = std::abs((top_t + deck_row) - click_t) * 20;
		int const bonus = Approach_Bonus(land, book, ew, vs.FirstRim, vs.LastRim, top_t, lanes, is_rail);
		int const score = bonus - dist_pen;
		if (!found || score > best_score) {
			found = true;
			best_score = score;
			best_top = top_t;
			best_first_rim = vs.FirstRim;
			best_last_rim = vs.LastRim;
			best_piers = std::move(piers);
			best_wet = std::move(wet);
			best_blocks = bank_blocks;
		}
	}

	if (!found) {
		return Fail_Plan(first_why.empty() ? "The banks do not fit this bridge." : first_why, fallback_shown);
	}

	int const anchor_near = best_first_rim + 1;
	int const anchor_far = best_last_rim - 1;
	int const deck_t = best_top + deck_row;
	int const tile_base = set->First + base_off;

	Patch patch(land);
	if (ew) {
		patch.Stamp_Tile(book, tile_base + NARROW_PIECE_WEST, Place{best_first_rim, best_top}, valley_h);
		patch.Stamp_Tile(book, tile_base + NARROW_PIECE_EAST, Place{anchor_far, best_top}, valley_h);
		for (std::size_t i = 0; i < best_piers.size(); ++i) {
			int const piece = (is_hung && best_wet[i]) ? SuspensionMath::TILE_PIER_WATER_EW : NARROW_PIECE_PIER_EW;
			patch.Stamp_Tile(book, tile_base + piece, Place{best_piers[i], best_top}, valley_h);
		}
		if (is_hung && best_blocks) {
			patch.Stamp_Tile(book, tile_base + SuspensionMath::TILE_BLOCKS_WEST, Place{anchor_near - 3, best_top}, bank_h);
			patch.Stamp_Tile(book, tile_base + SuspensionMath::TILE_BLOCKS_EAST, Place{anchor_far + 3, best_top}, bank_h);
		}
	} else {
		patch.Stamp_Tile(book, tile_base + NARROW_PIECE_NORTH, Place{best_top, best_first_rim}, valley_h);
		patch.Stamp_Tile(book, tile_base + NARROW_PIECE_SOUTH, Place{best_top, anchor_far}, valley_h);
		for (std::size_t i = 0; i < best_piers.size(); ++i) {
			int const piece = (is_hung && best_wet[i]) ? SuspensionMath::TILE_PIER_WATER_NS : NARROW_PIECE_PIER_NS;
			patch.Stamp_Tile(book, tile_base + piece, Place{best_top, best_piers[i]}, valley_h);
		}
		if (is_hung && best_blocks) {
			patch.Stamp_Tile(book, tile_base + SuspensionMath::TILE_BLOCKS_NORTH, Place{best_top, anchor_near - 3}, bank_h);
			patch.Stamp_Tile(book, tile_base + SuspensionMath::TILE_BLOCKS_SOUTH, Place{best_top, anchor_far + 3}, bank_h);
		}
	}
	Mend_Cut_Cliff_Beside(patch, book, ew, ew ? RMGRoads::EAST : RMGRoads::SOUTH, best_first_rim, best_top - 1, best_top);
	Mend_Cut_Cliff_Beside(patch, book, ew, ew ? RMGRoads::EAST : RMGRoads::SOUTH, best_first_rim, best_top + rows, best_top + rows - 1);
	Mend_Cut_Cliff_Beside(patch, book, ew, ew ? RMGRoads::WEST : RMGRoads::NORTH, best_last_rim, best_top - 1, best_top);
	Mend_Cut_Cliff_Beside(patch, book, ew, ew ? RMGRoads::WEST : RMGRoads::NORTH, best_last_rim, best_top + rows, best_top + rows - 1);

	OverlayType const deck_ov = (lanes == 1)
		? (ew ? OVERLAY_HIGHBRIDGE_TRUSS_EW : OVERLAY_HIGHBRIDGE_TRUSS_NS)
		: (ew ? OVERLAY_HIGHBRIDGE_TWO_EW : OVERLAY_HIGHBRIDGE_TWO_NS);
	std::uint8_t const deck_data = ew ? OVERLAYDATA_BRIDGE_EW_FULL1 : OVERLAYDATA_BRIDGE_NS_FULL1;

	auto is_pier_anchor = [&](int u) {
		return std::find(best_piers.begin(), best_piers.end(), u) != best_piers.end();
	};
	for (int u = anchor_near + 1; u < anchor_far; ++u) {
		if (is_pier_anchor(u)) continue;
		if (ew) {
			patch.Set_Overlay(u, deck_t, deck_ov, deck_data);
			for (int k = 1; k <= lanes; ++k) {
				patch.Set_Under_Overlay_Data(u, deck_t - k, deck_data);
			}
		} else {
			patch.Set_Overlay(deck_t, u, deck_ov, deck_data);
			for (int k = 1; k <= lanes; ++k) {
				patch.Set_Under_Overlay_Data(deck_t - k, u, deck_data);
			}
		}
	}

	Plan plan;
	patch.Finalize(plan);
	for (int u = best_first_rim; u <= best_last_rim; ++u) {
		for (int r = 0; r < rows; ++r) {
			Place const p = ew ? Place{u, best_top + r} : Place{best_top + r, u};
			if (land.In_Bounds(p.X, p.Y)) plan.Shown.push_back(p);
		}
	}
	if (is_hung && best_blocks) {
		for (int u : {anchor_near - 3, anchor_far + 3}) {
			for (int r : {0, 3}) {
				Place const p = ew ? Place{u, best_top + r} : Place{best_top + r, u};
				Add_Unique_Place(plan.Shown, p);
			}
		}
	}

	if (!standing.Empty()) {
		for (MapLand::CellEdit const & e : plan.Cells.Edits) {
			if (char const * const st = standing.At(e.X, e.Y)) return Fail_Plan(st, plan.Shown);
		}
	}

	if (huts) {
		Place h0{}, h1{};
		if (Find_Narrow_Hut(patch, book, standing, ew, anchor_near, anchor_far, best_top, lanes, bank_h, is_hung && best_blocks, false, h0)) {
			plan.NewObjects.push_back(Object{"Structures", "CABHUT", h0});
			Add_Unique_Place(plan.Shown, h0);
		}
		if (Find_Narrow_Hut(patch, book, standing, ew, anchor_near, anchor_far, best_top, lanes, bank_h, is_hung && best_blocks, true, h1) && !(h1 == h0)) {
			plan.NewObjects.push_back(Object{"Structures", "CABHUT", h1});
			Add_Unique_Place(plan.Shown, h1);
		}
	}
	return plan;
}

// -----------------------------------------------------------------------------
// Low Wooden Bridges (3-lane LOBRDG, 2-lane NLOBRDG, 1-lane OLOBRDG)
// -----------------------------------------------------------------------------

bool Find_Low_Hut(
	Patch const & patch, Book const & book, StandingIndex const & standing, LowBridge::Box const & box, bool ew, int bank_h, bool far_end, Place & out_hut)
{
	auto in_bounds = [&](int x, int y) { return patch.Base.In_Bounds(x, y); };
	auto get_ov = [&](int x, int y) -> OverlayType {
		return static_cast<OverlayType>(patch.Effective(x, y).Overlay);
	};
	auto get_h = [&](int x, int y) -> int {
		return patch.Effective(x, y).Height;
	};

	int const u0 = ew ? box.X : box.Y;
	int const u1 = ew ? (box.X + box.Width - 1) : (box.Y + box.Height - 1);
	int const t0 = ew ? box.Y : box.X;
	int const lanes = ew ? box.Height : box.Width;
	int const end_u = far_end ? u1 : u0;
	int const back = far_end ? 1 : -1;

	for (int allow_road = 0; allow_road < 2; ++allow_road) {
		for (int out = 1; out <= 2; ++out) {
			for (int step = 0; step <= 2; ++step) {
				for (int side = 0; side < 2; ++side) {
					int const u = end_u + step * back;
					int const t = side == 0 ? (t0 + lanes - 1 + out) : (t0 - out);
					Place const cand = ew ? Place{u, t} : Place{t, u};
					if (!Can_Place_Hut_At(patch, book, standing, cand.X, cand.Y, bank_h, allow_road != 0)) continue;
					if (RMGHut::Linked_To_Destroyable_Low_Bridge(cand.X, cand.Y, bank_h, in_bounds, get_ov, get_h, &box, 0)) {
						out_hut = cand;
						return true;
					}
				}
			}
		}
	}
	return false;
}

Plan Plan_Low_Bridge(Land const & land, Book const & book, StandingIndex const & standing, LowBridgeFamily family, Place from, Place to, bool huts)
{
	int const lanes = Low_Bridge_Family_Width(family);
	bool const ew = std::abs(to.X - from.X) >= std::abs(to.Y - from.Y);
	Place a = from, b = to;
	if ((ew ? a.X : a.Y) > (ew ? b.X : b.Y)) std::swap(a, b);
	int const a_u = ew ? a.X : a.Y;
	int const b_u = ew ? b.X : b.Y;
	int const click_t = ew ? from.Y : from.X;
	int const other_t = ew ? to.Y : to.X;
	std::vector<Place> const fallback_shown = Line_Shown(land, from, to, ew);

	MapLand::Cell const * ca = land.Get(a.X, a.Y);
	MapLand::Cell const * cb = land.Get(b.X, b.Y);
	if (!ca || !cb) return Fail_Plan("Stay inside the map.", fallback_shown);
	if (ca->Height != cb->Height) return Fail_Plan("The banks are not level.", fallback_shown);
	int const bank_h = ca->Height;
	if (b_u - a_u < 2) return Fail_Plan("Click the far bank across the water.", fallback_shown);

	int const center_lane = lanes / 2;
	std::vector<int> cand_t0;
	for (int dt : {0, -1, 1, -2, 2}) cand_t0.push_back(click_t - center_lane + dt);
	if (other_t != click_t && std::abs(other_t - click_t) <= 2) {
		int const ot = other_t - center_lane;
		if (std::find(cand_t0.begin(), cand_t0.end(), ot) == cand_t0.end()) cand_t0.push_back(ot);
	}

	bool found = false;
	int best_score = std::numeric_limits<int>::min();
	int best_u0 = 0, best_u1 = 0, best_t0 = 0;
	std::string first_why;

	for (int t0 : cand_t0) {
		auto cell_at = [&](int u, int r) -> MapLand::Cell const * {
			return ew ? land.Get(u, t0 + r) : land.Get(t0 + r, u);
		};
		auto row_is_dry_bank = [&](int u) -> bool {
			for (int r = 0; r < lanes; ++r) {
				MapLand::Cell const * c = cell_at(u, r);
				if (!c || c->Height != bank_h || c->Overlay != MapLand::OVERLAY_NONE) return false;
				int const cx = ew ? u : (t0 + r);
				int const cy = ew ? (t0 + r) : u;
				if (Is_Any_High_Bridge_Tile(book, c->Tile) || Is_Tunnel_Tile(book, c->Tile) || Cell_Is_Under_Existing_High_Bridge(land, cx, cy)) return false;
				SubShape const sub = Sub_Of(book, *c);
				if (sub.Ramp != 0 || sub.Kind == Ground::WATER || sub.Kind == Ground::ROCK || sub.Kind == Ground::BEACH) return false;
			}
			return true;
		};
		auto row_has_wet = [&](int u) -> bool {
			for (int r = 0; r < lanes; ++r) {
				MapLand::Cell const * c = cell_at(u, r);
				if (c && Is_Wet_Or_Shore_Cell(book, *c)) return true;
			}
			return false;
		};

		// Find the water/shore channel between the clicked banks (or use [a_u..b_u] if user clicked exact abutments).
		int first_water = -1, last_water = -1;
		for (int u = a_u; u <= b_u; ++u) {
			if (row_has_wet(u)) {
				if (first_water < 0) first_water = u;
				last_water = u;
			}
		}
		int u0 = a_u, u1 = b_u;
		if (first_water >= 0) {
			// Snap u0 to the dry bank immediately before the water, and u1 to the dry bank immediately after.
			u0 = first_water - 1;
			while (u0 > a_u && !row_is_dry_bank(u0)) --u0;
			u1 = last_water + 1;
			while (u1 < b_u && !row_is_dry_bank(u1)) ++u1;
		}
		if (u1 - u0 < 2) {
			if (first_why.empty()) first_why = "The gap is too narrow for a low bridge.";
			continue;
		}
		if (u1 - u0 + 1 > LOW_MAX_SPAN) {
			if (first_why.empty()) first_why = "That low bridge span is too long.";
			continue;
		}
		if (!row_is_dry_bank(u0) || !row_is_dry_bank(u1)) {
			if (first_why.empty()) first_why = "Both ends of a low bridge must stand on flat dry banks.";
			continue;
		}

		// Validate every cell in the bridge footprint and lateral 1-cell isolation.
		bool ok = true;
		bool any_water = false;
		for (int u = u0; u <= u1 && ok; ++u) {
			for (int r = 0; r < lanes && ok; ++r) {
				MapLand::Cell const * c = cell_at(u, r);
				if (!c) {
					if (first_why.empty()) first_why = "Stay inside the map.";
					ok = false;
					break;
				}
				if (c->Height != bank_h) {
					if (first_why.empty()) first_why = "A low bridge needs level ground and water between the banks.";
					ok = false;
					break;
				}
				if (c->Overlay != MapLand::OVERLAY_NONE) {
					if (first_why.empty()) first_why = "Clear existing overlays before placing the bridge.";
					ok = false;
					break;
				}
				int const cx = ew ? u : (t0 + r);
				int const cy = ew ? (t0 + r) : u;
				if (char const * const st = standing.At(cx, cy)) {
					Prefer_Why(first_why, st);
					ok = false;
					break;
				}
				if (Is_Any_High_Bridge_Tile(book, c->Tile) || Is_Tunnel_Tile(book, c->Tile) || Cell_Is_Under_Existing_High_Bridge(land, cx, cy)) {
					if (first_why.empty()) first_why = "Another bridge or obstacle blocks this crossing.";
					ok = false;
					break;
				}
				SubShape const sub = Sub_Of(book, *c);
				if (sub.Ramp != 0 || sub.Kind == Ground::ROCK) {
					if (first_why.empty()) first_why = "A low bridge needs flat ground and water without cliffs.";
					ok = false;
					break;
				}
				if (Is_Water_Cell(book, *c)) any_water = true;
			}
			// Lateral 1-cell isolation from parallel low bridges (lowbridge.h:392).
			for (int lat : {-1, lanes}) {
				MapLand::Cell const * side = cell_at(u, lat);
				if (side && Overlay_Is_Any_Low_Bridge(static_cast<OverlayType>(side->Overlay))) {
					if (first_why.empty()) first_why = "A low bridge cannot touch another low bridge beside it.";
					ok = false;
					break;
				}
			}
		}
		if (!ok) continue;
		if (!any_water && first_water < 0) {
			if (first_why.empty()) first_why = "A low bridge must cross water.";
			continue;
		}

		int const score = -std::abs((t0 + center_lane) - click_t) * 10;
		if (!found || score > best_score) {
			found = true;
			best_score = score;
			best_u0 = u0;
			best_u1 = u1;
			best_t0 = t0;
		}
	}

	if (!found) {
		return Fail_Plan(first_why.empty() ? "A low bridge does not fit here." : first_why, fallback_shown);
	}

	Patch patch(land);
	for (int u = best_u0; u <= best_u1; ++u) {
		int pid = 0;
		if (ew) {
			pid = (u == best_u0) ? 21 : (u == best_u1) ? 19 : (1 + (u & 3));
		} else {
			pid = (u == best_u0) ? 23 : (u == best_u1) ? 25 : (10 + (u & 3));
		}
		OverlayType const ov = Low_Bridge_Piece_Overlay(family, pid);
		for (int r = 0; r < lanes; ++r) {
			int const x = ew ? u : (best_t0 + r);
			int const y = ew ? (best_t0 + r) : u;
			patch.Set_Overlay(x, y, ov, static_cast<std::uint8_t>(r));
		}
	}

	Plan plan;
	patch.Finalize(plan);
	for (int u = best_u0; u <= best_u1; ++u) {
		for (int r = 0; r < lanes; ++r) {
			plan.Shown.push_back(ew ? Place{u, best_t0 + r} : Place{best_t0 + r, u});
		}
	}

	if (huts) {
		LowBridge::Box const box = ew
			? LowBridge::Box{best_u0, best_t0, best_u1 - best_u0 + 1, lanes}
			: LowBridge::Box{best_t0, best_u0, lanes, best_u1 - best_u0 + 1};
		Place h0{}, h1{};
		if (Find_Low_Hut(patch, book, standing, box, ew, bank_h, false, h0)) {
			plan.NewObjects.push_back(Object{"Structures", "CABHUT", h0});
			Add_Unique_Place(plan.Shown, h0);
		}
		if (Find_Low_Hut(patch, book, standing, box, ew, bank_h, true, h1) && !(h1 == h0)) {
			plan.NewObjects.push_back(Object{"Structures", "CABHUT", h1});
			Add_Unique_Place(plan.Shown, h1);
		}
	}
	return plan;
}

// -----------------------------------------------------------------------------
// Small Creek Bridge (Set 110, FURTHER_SMALL_BRIDGES)
// -----------------------------------------------------------------------------

Plan Plan_Small_Creek_Bridge(Land const & land, Book const & book, StandingIndex const & standing, int choice, Place from, Place to)
{
	TileSet const * set = Small_Bridge_Set(book);
	int road_kind = HalfCliff::FURTHER_NARROW_ROADS;
	bool is_wooden = false;
	if (choice == CHOICE_CREEK_STONE_2) { road_kind = HalfCliff::FURTHER_WIDE_ROADS; is_wooden = false; }
	else if (choice == CHOICE_CREEK_WOOD_1) { road_kind = HalfCliff::FURTHER_NARROW_ROADS; is_wooden = true; }
	else if (choice == CHOICE_CREEK_PATH_STONE) { road_kind = HalfCliff::FURTHER_FOOTPATHS; is_wooden = false; }
	else if (choice == CHOICE_CREEK_PATH_WOOD) { road_kind = HalfCliff::FURTHER_FOOTPATHS; is_wooden = true; }

	bool const ew = std::abs(to.X - from.X) >= std::abs(to.Y - from.Y);
	int const piece_off = HalfCliff::Small_Bridge(road_kind, ew, is_wooden);
	if (!set || piece_off < 0 || piece_off >= set->Count || !book.Shape(set->First + piece_off).Exists()) {
		return Fail_Plan("This theatre does not have that creek bridge.", {from, to});
	}

	int const tile = set->First + piece_off;
	int const wide = (road_kind == HalfCliff::FURTHER_WIDE_ROADS) ? 2 : 1;
	Place a = from, b = to;
	if ((ew ? a.X : a.Y) > (ew ? b.X : b.Y)) std::swap(a, b);
	int const a_u = ew ? a.X : a.Y;
	int const b_u = ew ? b.X : b.Y;
	int const click_t = ew ? from.Y : from.X;
	std::vector<Place> const fallback_shown = Line_Shown(land, from, to, ew);

	TileSet const * creeks = Creek_Set(book);
	int const want_creek_piece = ew ? 1 : 0;		// NS creek run (1) under EW bridge, EW run (0) under NS bridge.
	int const wrong_creek_piece = ew ? 0 : 1;

	auto is_creek_mid = [&](MapLand::Cell const & c) -> int {
		if (creeks && Is_In_Set(creeks, c.Tile)) {
			int const cp = c.Tile - creeks->First;
			if (cp == want_creek_piece) return 2;
			if (cp == wrong_creek_piece) return -1;
			return -2;
		}
		if (Is_Water_Cell(book, c)) return 1;
		return 0;
	};

	bool found = false;
	int best_score = std::numeric_limits<int>::min();
	Place best_origin{};
	int best_h = 0;
	std::string first_why;

	// Scan along [a_u..b_u] (plus immediate midpoint) and small transverse shifts to snap onto the creek.
	int const mid_u = (a_u + b_u) / 2;
	for (int dt : {0, -1, 1}) {
		int const t0 = click_t + dt;
		for (int cu = a_u; cu <= b_u; ++cu) {
			int const u0 = cu - 1;
			MapLand::Cell const * c_ref = ew ? land.Get(u0, t0) : land.Get(t0, u0);
			if (!c_ref) continue;
			int const h = c_ref->Height;

			bool ok = true;
			int mid_kind = 2;
			for (int du = 0; du < 3 && ok; ++du) {
				for (int r = 0; r < wide && ok; ++r) {
					int const cx = ew ? (u0 + du) : (t0 + r);
					int const cy = ew ? (t0 + r) : (u0 + du);
					MapLand::Cell const * c = land.Get(cx, cy);
					if (!c) { ok = false; break; }
					if (c->Height != h) {
						if (first_why.empty()) first_why = "The banks across the creek are not level.";
						ok = false; break;
					}
					if (char const * const st = standing.At(cx, cy)) {
						Prefer_Why(first_why, st);
						ok = false; break;
					}
					if (c->Overlay != MapLand::OVERLAY_NONE || Is_Any_High_Bridge_Tile(book, c->Tile)
						|| Is_Tunnel_Tile(book, c->Tile) || Cell_Is_Under_Existing_High_Bridge(land, cx, cy)) {
						if (first_why.empty()) first_why = "Clear obstacles on the creek crossing first.";
						ok = false; break;
					}
					SubShape const sub = Sub_Of(book, *c);
					if (sub.Ramp != 0) {
						if (first_why.empty()) first_why = "A small creek bridge needs flat ground.";
						ok = false; break;
					}
					if (du == 1) {
						int const mk = is_creek_mid(*c);
						if (mk == -1) {
							if (first_why.empty()) first_why = "Turn the bridge to cross the creek squarely.";
							ok = false; break;
						}
						if (mk <= 0) {
							ok = false; break;
						}
						mid_kind = std::min(mid_kind, mk);
					} else {
						if (sub.Kind == Ground::WATER || sub.Kind == Ground::ROCK || (creeks && Is_In_Set(creeks, c->Tile))) {
							if (first_why.empty()) first_why = "A small creek bridge only crosses a one-cell creek.";
							ok = false; break;
						}
					}
				}
			}
			if (!ok) continue;
			int const score = mid_kind * 100 - std::abs(dt) * 20 - std::abs(cu - mid_u) * 5;
			if (!found || score > best_score) {
				found = true;
				best_score = score;
				best_origin = ew ? Place{u0, t0} : Place{t0, u0};
				best_h = h;
			}
		}
	}

	if (!found) {
		return Fail_Plan(first_why.empty() ? "Place this bridge across a straight creek." : first_why, fallback_shown);
	}

	Patch patch(land);
	patch.Stamp_Tile(book, tile, best_origin, best_h);
	Plan plan;
	patch.Finalize(plan);
	TileShape const & ts = book.Shape(tile);
	for (int sy = 0; sy < ts.Height; ++sy) {
		for (int sx = 0; sx < ts.Width; ++sx) {
			plan.Shown.push_back({best_origin.X + sx, best_origin.Y + sy});
		}
	}
	return plan;
}

// -----------------------------------------------------------------------------
// Elevated Railway (OVERLAY_ELEVRAIL_HALF +2 / OVERLAY_ELEVRAIL_MAX +4 / OVERLAY_ELEVRAIL_RAMP)
// -----------------------------------------------------------------------------

Plan Plan_Elevated_Railway(Land const & land, Book const & book, StandingIndex const & standing, bool is_max, Place from, Place to)
{
	int const lift = is_max ? ElevRail::MAX_LEVELS : ElevRail::HALF_LEVELS;
	bool const ew = std::abs(to.X - from.X) >= std::abs(to.Y - from.Y);
	Place a = from, b = to;
	if ((ew ? a.X : a.Y) > (ew ? b.X : b.Y)) std::swap(a, b);
	int const a_u = ew ? a.X : a.Y;
	int const b_u = ew ? b.X : b.Y;
	int const t = ew ? from.Y : from.X;
	std::vector<Place> const shown = Line_Shown(land, from, to, ew);

	MapLand::Cell const * ca = land.Get(ew ? a_u : t, ew ? t : a_u);
	MapLand::Cell const * cb = land.Get(ew ? b_u : t, ew ? t : b_u);
	if (!ca || !cb) return Fail_Plan("Stay inside the map.", shown);
	if (ca->Height != cb->Height) return Fail_Plan("The banks are not level.", shown);
	int const bank_h = ca->Height;
	int const span_cells = b_u - a_u + 1;
	if (span_cells < 3) return Fail_Plan("Click the far bank to span the elevated railway.", shown);

	// Check whether there is a valley below bank_h between a_u and b_u.
	bool has_valley = false;
	for (int u = a_u + 1; u < b_u; ++u) {
		MapLand::Cell const * c = land.Get(ew ? u : t, ew ? t : u);
		if (!c) return Fail_Plan("Stay inside the map.", shown);
		if (c->Height < bank_h) has_valley = true;
		if (c->Height > bank_h) return Fail_Plan("High ground blocks the elevated railway.", shown);
	}

	std::uint8_t const straight_data = ew ? 3u : 2u;		// ElevRail: 3 = E<->W, 2 = N<->S (elevrail.h:223-224).
	OverlayType const ground_track = ew ? OVERLAY_TRAIN_04 : OVERLAY_TRAIN_03;

	Patch patch(land);

	if (has_valley) {
		// Bank-to-bank level viaduct at elevation bank_h.
		int v_start = -1, v_end = -1;
		for (int u = a_u; u <= b_u; ++u) {
			MapLand::Cell const * c = land.Get(ew ? u : t, ew ? t : u);
			if (c->Height < bank_h) {
				if (v_start < 0) v_start = u;
				v_end = u;
			}
		}
		if (v_start <= a_u || v_end >= b_u) {
			return Fail_Plan("Start and end the elevated railway on level banks.", shown);
		}
		for (int u = v_start - 1; u <= v_end + 1; ++u) {
			int const x = ew ? u : t;
			int const y = ew ? t : u;
			MapLand::Cell const * c = land.Get(x, y);
			if (!c) return Fail_Plan("Stay inside the map.", shown);
			if (char const * const st = standing.At(x, y)) return Fail_Plan(st, shown);
			if (Is_Any_High_Bridge_Tile(book, c->Tile) || Is_Tunnel_Tile(book, c->Tile) || Cell_Is_Under_Existing_High_Bridge(land, x, y)) {
				return Fail_Plan("Another bridge or obstacle blocks this crossing.", shown);
			}
			SubShape const sub = Sub_Of(book, *c);
			if (sub.Ramp != 0) return Fail_Plan("The ground under an elevated railway must be flat.", shown);
			int const drop = bank_h - c->Height;
			if (u == v_start - 1 || u == v_end + 1) {
				if (drop != 0 || sub.Kind == Ground::WATER || sub.Kind == Ground::ROCK) {
					return Fail_Plan("Both ends of the elevated railway must stand on flat dry banks.", shown);
				}
				if (c->Overlay != MapLand::OVERLAY_NONE && c->Overlay != ground_track && !ElevRail::Is_Elevated_Rail(static_cast<OverlayType>(c->Overlay))) {
					return Fail_Plan("Clear obstacles on the banks first.", shown);
				}
				if (c->Overlay == MapLand::OVERLAY_NONE) {
					patch.Set_Overlay(x, y, ground_track, 0);
				}
			} else {
				if (c->Overlay != MapLand::OVERLAY_NONE) {
					return Fail_Plan("Clear existing overlays along the crossing first.", shown);
				}
				if (drop == ElevRail::HALF_LEVELS) {
					patch.Set_Overlay(x, y, OVERLAY_ELEVRAIL_HALF, straight_data);
				} else if (drop == ElevRail::MAX_LEVELS && is_max) {
					patch.Set_Overlay(x, y, OVERLAY_ELEVRAIL_MAX, straight_data);
				} else if (drop == 0 && sub.Kind != Ground::WATER && sub.Kind != Ground::ROCK) {
					patch.Set_Overlay(x, y, ground_track, 0);
				} else {
					return Fail_Plan(is_max
						? "The valley must lie two or four levels below the banks."
						: "A low elevated railway needs a valley two levels below the banks.", shown);
				}
			}
		}

		Plan plan;
		patch.Finalize(plan);
		for (int u = v_start - 1; u <= v_end + 1; ++u) {
			plan.Shown.push_back(ew ? Place{u, t} : Place{t, u});
		}
		return plan;
	}

	// Flat-ground overpass with parabolic transition ramps (4 cells for +2, 8 cells for +4 at each end).
	int const ramp_len = is_max ? 8 : 4;
	if (span_cells < 2 * ramp_len + 1) {
		return Fail_Plan(is_max
			? "A high elevated railway on flat ground needs at least seventeen cells, or span between two banks."
			: "A low elevated railway on flat ground needs at least nine cells, or span between two banks.", shown);
	}
	for (int u = a_u; u <= b_u; ++u) {
		int const x = ew ? u : t;
		int const y = ew ? t : u;
		MapLand::Cell const * c = land.Get(x, y);
		if (!c || c->Height != bank_h) return Fail_Plan("The ground along the railway must be level.", shown);
		if (char const * const st = standing.At(x, y)) return Fail_Plan(st, shown);
		if (c->Overlay != MapLand::OVERLAY_NONE || Is_Any_High_Bridge_Tile(book, c->Tile)
			|| Is_Tunnel_Tile(book, c->Tile) || Cell_Is_Under_Existing_High_Bridge(land, x, y)) {
			return Fail_Plan("Clear obstacles along the railway first.", shown);
		}
		SubShape const sub = Sub_Of(book, *c);
		if (sub.Ramp != 0) return Fail_Plan("The ground under an elevated railway must be flat.", shown);
		bool const on_ramp = (u - a_u < ramp_len) || (b_u - u < ramp_len);
		if (on_ramp && (sub.Kind == Ground::WATER || sub.Kind == Ground::ROCK)) {
			return Fail_Plan("The railway ramps must stand on flat dry ground.", shown);
		}
	}

	int const dir_up = ew ? 0 : 2;		// 0=E(+X), 2=S(+Y) (elevrail.h:97).
	int const dir_down = ew ? 1 : 3;	// 1=W(-X), 3=N(-Y).
	OverlayType const deck_ov = is_max ? OVERLAY_ELEVRAIL_MAX : OVERLAY_ELEVRAIL_HALF;
	for (int u = a_u; u <= b_u; ++u) {
		int const x = ew ? u : t;
		int const y = ew ? t : u;
		int const from_a = u - a_u;
		int const from_b = b_u - u;
		if (from_a < ramp_len) {
			patch.Set_Overlay(x, y, OVERLAY_ELEVRAIL_RAMP, ElevRail::Pack_Ramp_Data(dir_up, from_a));
		} else if (from_b < ramp_len) {
			patch.Set_Overlay(x, y, OVERLAY_ELEVRAIL_RAMP, ElevRail::Pack_Ramp_Data(dir_down, from_b));
		} else {
			patch.Set_Overlay(x, y, deck_ov, straight_data);
		}
	}

	Plan plan;
	patch.Finalize(plan);
	plan.Shown = shown;
	(void)lift;
	return plan;
}

// -----------------------------------------------------------------------------
// Clear_Bridge helpers
// -----------------------------------------------------------------------------

int Sample_Valley_Tile(Land const & land, Book const & book, int x0, int y0, int x1, int y1, int valley_h)
{
	int water_votes = 0, dry_votes = 0;
	for (int y = y0 - 1; y <= y1 + 1; ++y) {
		for (int x = x0 - 1; x <= x1 + 1; ++x) {
			if (x >= x0 && x <= x1 && y >= y0 && y <= y1) continue;
			MapLand::Cell const * c = land.Get(x, y);
			if (!c || c->Height != valley_h) continue;
			if (Is_Any_High_Bridge_Tile(book, c->Tile)) continue;
			if (Is_Water_Cell(book, *c)) ++water_votes;
			else if (Sub_Of(book, *c).Kind == Ground::CLEAR || Sub_Of(book, *c).Kind == Ground::ROUGH) ++dry_votes;
		}
	}
	return water_votes > dry_votes ? Water_Tile_Id(book) : Clear_Tile_Id(book);
}

// Restores one high-bridge bank rim (along = rim) and its valley apron (along = apron) cleanly,
// matching flanking straight cliff tiles when the bank sits on a cliff face.
void Restore_High_Head(
	Patch & patch, Book const & book, bool ew, bool is_near_head,
	int rim_u, int foot_u, int extra_u, int top_t, int rows, int bank_h, int valley_h, int valley_tile)
{
	int const clear_tile = Clear_Tile_Id(book);
	int const want_cliff_side = ew
		? (is_near_head ? RMGRoads::EAST : RMGRoads::WEST)
		: (is_near_head ? RMGRoads::SOUTH : RMGRoads::NORTH);
	bool flanked_by_cliff = false;
	for (int side_t : {top_t - 1, top_t + rows}) {
		int const cx = ew ? rim_u : side_t;
		int const cy = ew ? side_t : rim_u;
		if (MapLand::Cell const * c = patch.Base.Get(cx, cy)) {
			int cs = -1;
			if (c->Height == bank_h && Is_Straight_Cliff_Tile(book, c->Tile, cs) && cs == want_cliff_side) {
				flanked_by_cliff = true;
			}
		}
	}

	TileSet const * cliff_set = book.Set("CliffSet");
	int const cliff_tile = (flanked_by_cliff && cliff_set) ? (cliff_set->First + RMGSlopes::Single_Of(want_cliff_side)) : -1;
	bool const use_cliff = cliff_tile >= 0 && book.Shape(cliff_tile).Exists();

	for (int r = 0; r < rows; ++r) {
		int const t = top_t + r;
		if (use_cliff && (want_cliff_side == RMGRoads::EAST || want_cliff_side == RMGRoads::SOUTH)) {
			// 2-cell front cliff covers rim_u (sub 0, high) and foot_u (sub 1, low).
			Place const org = ew ? Place{rim_u, t} : Place{t, rim_u};
			patch.Stamp_Tile(book, cliff_tile, org, valley_h);
		} else {
			Place const rp = ew ? Place{rim_u, t} : Place{t, rim_u};
			if (MapLand::Cell * dst = patch.Edit_Cell(rp.X, rp.Y)) {
				dst->Tile = use_cliff ? cliff_tile : clear_tile;
				dst->SubTile = 0;
				dst->Height = static_cast<std::int8_t>(bank_h);
				dst->Overlay = MapLand::OVERLAY_NONE;
				dst->OverlayData = 0;
				dst->Present = true;
			}
			Place const fp = ew ? Place{foot_u, t} : Place{t, foot_u};
			if (MapLand::Cell * dst = patch.Edit_Cell(fp.X, fp.Y)) {
				dst->Tile = valley_tile;
				dst->SubTile = 0;
				dst->Height = static_cast<std::int8_t>(valley_h);
				dst->Overlay = MapLand::OVERLAY_NONE;
				dst->OverlayData = 0;
				dst->Present = true;
			}
		}
		if (extra_u >= 0) {
			Place const ep = ew ? Place{extra_u, t} : Place{t, extra_u};
			if (MapLand::Cell * dst = patch.Edit_Cell(ep.X, ep.Y)) {
				dst->Tile = valley_tile;
				dst->SubTile = 0;
				dst->Height = static_cast<std::int8_t>(valley_h);
				dst->Overlay = MapLand::OVERLAY_NONE;
				dst->OverlayData = 0;
				dst->Present = true;
			}
		}
	}
}

void Restore_High_Pier(Patch & patch, Book const & book, bool ew, int pier_u, int top_t, int rows, int valley_h, int valley_tile)
{
	for (int d = 0; d <= 1; ++d) {
		for (int r = 0; r < rows; ++r) {
			int const x = ew ? (pier_u + d) : (top_t + r);
			int const y = ew ? (top_t + r) : (pier_u + d);
			MapLand::Cell const * orig = patch.Base.Get(x, y);
			if (!orig) continue;
			if (!Is_Any_High_Bridge_Tile(book, orig->Tile) && orig->Overlay == MapLand::OVERLAY_NONE && orig->OverlayData == 0) continue;
			if (MapLand::Cell * dst = patch.Edit_Cell(x, y)) {
				if (Is_Any_High_Bridge_Tile(book, orig->Tile)) {
					dst->Tile = valley_tile;
					dst->SubTile = 0;
					dst->Height = static_cast<std::int8_t>(valley_h);
					dst->Present = true;
				}
				dst->Overlay = MapLand::OVERLAY_NONE;
				dst->OverlayData = 0;
			}
		}
	}
}

// Collects repair huts belonging to the cleared bridge into plan.GoneObjects and refuses if any
// other unit, building or tree stands on the bridge's cells.
Plan Finish_Clear_Bridge(
	Land const & land, Plan plan, std::vector<Standing> const & standing,
	std::vector<Place> const & hut_targets, int hut_reach, int hut_height)
{
	if (!plan.Can() || standing.empty()) return plan;

	std::unordered_set<std::uint64_t> bridge_cells;
	bridge_cells.reserve(plan.Shown.size() + plan.Cells.Edits.size() + 1);
	for (Place const & p : plan.Shown) bridge_cells.insert(StandingIndex::Key(p.X, p.Y));
	for (MapLand::CellEdit const & e : plan.Cells.Edits) bridge_cells.insert(StandingIndex::Key(e.X, e.Y));

	std::vector<bool> is_gone(standing.size(), false);
	if (hut_reach > 0 && !hut_targets.empty()) {
		for (std::size_t i = 0; i < standing.size(); ++i) {
			Standing const & s = standing[i];
			if (!Is_Repair_Hut(s) || s.Cells.empty()) continue;
			bool linked = false;
			for (Place const & hp : s.Cells) {
				MapLand::Cell const * hc = land.Get(hp.X, hp.Y);
				if (!hc || hc->Height != hut_height) continue;
				for (Place const & t : hut_targets) {
					if (std::max(std::abs(hp.X - t.X), std::abs(hp.Y - t.Y)) <= hut_reach) {
						linked = true;
						break;
					}
				}
				if (linked) break;
			}
			if (!linked) continue;
			is_gone[i] = true;
			GoneObject const g{s.Section, s.Key};
			if (std::find(plan.GoneObjects.begin(), plan.GoneObjects.end(), g) == plan.GoneObjects.end()) {
				plan.GoneObjects.push_back(g);
			}
		}
	}

	for (std::size_t i = 0; i < standing.size(); ++i) {
		if (is_gone[i]) continue;
		Standing const & s = standing[i];
		for (Place const & p : s.Cells) {
			if (bridge_cells.count(StandingIndex::Key(p.X, p.Y)) != 0) {
				return Fail_Plan(Standing_Reason(s), std::move(plan.Shown));
			}
		}
	}

	for (std::size_t i = 0; i < standing.size(); ++i) {
		if (!is_gone[i]) continue;
		for (Place const & hp : standing[i].Cells) Add_Unique_Place(plan.Shown, hp);
	}
	return plan;
}

Plan Clear_Stock_High_Bridge(Land const & land, Book const & book, std::vector<Standing> const & standing, bool is_rail, bool ew, int deck_u, int deck_t)
{
	TileSet const * set = book.Set(is_rail ? "TrainBridgeSet" : "BridgeSet");
	if (!set) return Fail_Plan("There is no bridge here.", {ew ? Place{deck_u, deck_t} : Place{deck_t, deck_u}});
	int const base = set->First;
	int const top_t = deck_t - 2;
	OverlayType const deck_ov = is_rail
		? (ew ? OVERLAY_RAIL_BRIDGE1 : OVERLAY_RAIL_BRIDGE2)
		: (ew ? OVERLAY_BRIDGE1 : OVERLAY_BRIDGE2);

	auto tile_off = [&](int u) -> int {
		MapLand::Cell const * c = land.Get(ew ? u : deck_t, ew ? deck_t : u);
		if (!c || c->Tile < base || c->Tile >= base + STOCK_BRIDGE_COUNT) return -1;
		return c->Tile - base;
	};
	auto is_near_head = [&](int off) { return ew ? (off == 0 || off == 1) : (off == 3 || off == 4); };
	auto is_far_head = [&](int off) { return ew ? (off == 2) : (off == 5); };
	auto is_pier = [&](int off) { return ew ? (off >= 6 && off <= 10) : (off >= 11 && off <= 15); };
	auto is_deck = [&](int u) {
		MapLand::Cell const * c = land.Get(ew ? u : deck_t, ew ? deck_t : u);
		return c && c->Overlay == static_cast<std::int32_t>(deck_ov);
	};

	// Walk both ways from deck_u (bridging broken gaps up to STOCK_MAX_SPAN + 2) to find heads and piers.
	int near_anchor = -1, far_anchor = -1;
	std::vector<int> piers;

	// Walk toward west/north.
	int gap_run = 0;
	for (int u = deck_u; u >= 0 && gap_run <= STOCK_MAX_SPAN + 2; --u) {
		int const off = tile_off(u);
		if (is_near_head(off)) {
			MapLand::Cell const * c = land.Get(ew ? u : deck_t, ew ? deck_t : u);
			int const w = book.Shape(c->Tile).Width;
			int const origin_u = ew ? (u - c->SubTile % w) : (u - c->SubTile / w);
			near_anchor = origin_u + 1;
			break;
		}
		if (is_pier(off) || is_deck(u)) gap_run = 0;
		else ++gap_run;
	}
	// Walk toward east/south.
	gap_run = 0;
	for (int u = deck_u; u < land.Extent() && gap_run <= STOCK_MAX_SPAN + 2; ++u) {
		int const off = tile_off(u);
		if (is_far_head(off)) {
			MapLand::Cell const * c = land.Get(ew ? u : deck_t, ew ? deck_t : u);
			int const w = book.Shape(c->Tile).Width;
			int const origin_u = ew ? (u - c->SubTile % w) : (u - c->SubTile / w);
			far_anchor = origin_u;
			break;
		}
		if (is_pier(off) || is_deck(u)) gap_run = 0;
		else ++gap_run;
	}

	int u_min = near_anchor >= 0 ? (near_anchor - 1) : deck_u;
	int u_max = far_anchor >= 0 ? (far_anchor + 1) : deck_u;
	if (near_anchor < 0) {
		while (u_min > 0 && is_deck(u_min - 1)) --u_min;
	}
	if (far_anchor < 0) {
		while (u_max + 1 < land.Extent() && is_deck(u_max + 1)) ++u_max;
	}

	// Collect all piers between u_min and u_max.
	for (int u = u_min; u <= u_max; ++u) {
		int const off = tile_off(u);
		if (is_pier(off)) {
			MapLand::Cell const * c = land.Get(ew ? u : deck_t, ew ? deck_t : u);
			int const w = book.Shape(c->Tile).Width;
			int const origin_u = ew ? (u - c->SubTile % w) : (u - c->SubTile / w);
			if (std::find(piers.begin(), piers.end(), origin_u) == piers.end()) piers.push_back(origin_u);
		}
	}

	// Determine bank and valley heights from anchor or deck cells.
	int valley_h = 0, bank_h = HIGH_DROP;
	if (near_anchor >= 0) {
		if (MapLand::Cell const * c = land.Get(ew ? near_anchor : deck_t, ew ? deck_t : near_anchor)) {
			bank_h = c->Height;
			valley_h = std::max(0, bank_h - HIGH_DROP);
		}
	} else if (far_anchor >= 0) {
		if (MapLand::Cell const * c = land.Get(ew ? far_anchor : deck_t, ew ? deck_t : far_anchor)) {
			bank_h = c->Height;
			valley_h = std::max(0, bank_h - HIGH_DROP);
		}
	} else if (MapLand::Cell const * c = land.Get(ew ? deck_u : deck_t, ew ? deck_t : deck_u)) {
		valley_h = c->Height;
		bank_h = valley_h + HIGH_DROP;
	}

	int const x0 = ew ? u_min : top_t;
	int const y0 = ew ? top_t : u_min;
	int const x1 = ew ? u_max : (top_t + 4);
	int const y1 = ew ? (top_t + 4) : u_max;
	int const valley_tile = Sample_Valley_Tile(land, book, x0, y0, x1, y1, valley_h);

	Patch patch(land);
	// Clear decks and under-bridge OverlayData.
	for (int u = u_min; u <= u_max; ++u) {
		int const cx = ew ? u : deck_t;
		int const cy = ew ? deck_t : u;
		if (MapLand::Cell const * c = land.Get(cx, cy); c && c->Overlay == static_cast<std::int32_t>(deck_ov)) {
			patch.Set_Overlay(cx, cy, OVERLAY_NONE, 0);
			for (int row_off : {-2, -1, 1}) {
				int const sx = ew ? u : (deck_t + row_off);
				int const sy = ew ? (deck_t + row_off) : u;
				if (MapLand::Cell const * sc = land.Get(sx, sy); sc && sc->Overlay == MapLand::OVERLAY_NONE && sc->OverlayData != 0) {
					patch.Set_Under_Overlay_Data(sx, sy, 0);
				}
			}
		}
	}
	for (int p : piers) {
		Restore_High_Pier(patch, book, ew, p, top_t, 5, valley_h, valley_tile);
	}
	if (near_anchor >= 0) {
		Restore_High_Head(patch, book, ew, true, near_anchor - 1, near_anchor, near_anchor + 1, top_t, 5, bank_h, valley_h, valley_tile);
	}
	if (far_anchor >= 0) {
		Restore_High_Head(patch, book, ew, false, far_anchor + 1, far_anchor, -1, top_t, 5, bank_h, valley_h, valley_tile);
	}

	Plan plan;
	patch.Finalize(plan);
	for (int u = u_min; u <= u_max; ++u) {
		for (int r = 0; r < 5; ++r) {
			Place const p = ew ? Place{u, top_t + r} : Place{top_t + r, u};
			if (land.In_Bounds(p.X, p.Y)) plan.Shown.push_back(p);
		}
	}
	std::vector<Place> hut_targets;
	if (near_anchor >= 0) {
		for (int u = near_anchor - 1; u <= near_anchor + 1; ++u)
			for (int r = 0; r < 5; ++r) hut_targets.push_back(ew ? Place{u, top_t + r} : Place{top_t + r, u});
	}
	if (far_anchor >= 0) {
		for (int u = far_anchor; u <= far_anchor + 1; ++u)
			for (int r = 0; r < 5; ++r) hut_targets.push_back(ew ? Place{u, top_t + r} : Place{top_t + r, u});
	}
	if (hut_targets.empty()) hut_targets = plan.Shown;
	return Finish_Clear_Bridge(land, std::move(plan), standing, hut_targets, 2, bank_h);
}

Plan Clear_Narrow_High_Bridge(Land const & land, Book const & book, std::vector<Standing> const & standing, bool ew, int lanes, bool is_hung, int deck_u, int deck_t)
{
	int const rows = lanes + 2;
	int const top_t = deck_t - lanes;
	OverlayType const deck_ov = (lanes == 1)
		? (ew ? OVERLAY_HIGHBRIDGE_TRUSS_EW : OVERLAY_HIGHBRIDGE_TRUSS_NS)
		: (ew ? OVERLAY_HIGHBRIDGE_TWO_EW : OVERLAY_HIGHBRIDGE_TWO_NS);

	auto probe_piece = [&](int u, int & out_piece, bool & out_hung) -> bool {
		MapLand::Cell const * c = land.Get(ew ? u : deck_t, ew ? deck_t : u);
		if (!c) return false;
		int l = 0;
		bool r = false;
		if (!Is_Narrow_Head_Or_Pier(book, c->Tile, out_piece, l, r, out_hung)) return false;
		return l == lanes;
	};
	auto is_deck = [&](int u) {
		MapLand::Cell const * c = land.Get(ew ? u : deck_t, ew ? deck_t : u);
		return c && c->Overlay == static_cast<std::int32_t>(deck_ov);
	};

	int near_anchor = -1, far_anchor = -1;
	bool saw_hung = is_hung;
	int gap_run = 0;
	for (int u = deck_u; u >= 0 && gap_run <= NARROW_MAX_SPAN + 2; --u) {
		int p = -1; bool h = false;
		if (probe_piece(u, p, h)) {
			saw_hung = saw_hung || h;
			if ((ew && p == NARROW_PIECE_WEST) || (!ew && p == NARROW_PIECE_NORTH)) {
				MapLand::Cell const * c = land.Get(ew ? u : deck_t, ew ? deck_t : u);
				int const w = book.Shape(c->Tile).Width;
				int const origin_u = ew ? (u - c->SubTile % w) : (u - c->SubTile / w);
				near_anchor = origin_u + 1;
				break;
			}
			gap_run = 0;
		} else if (is_deck(u)) {
			gap_run = 0;
		} else {
			++gap_run;
		}
	}
	gap_run = 0;
	for (int u = deck_u; u < land.Extent() && gap_run <= NARROW_MAX_SPAN + 2; ++u) {
		int p = -1; bool h = false;
		if (probe_piece(u, p, h)) {
			saw_hung = saw_hung || h;
			if ((ew && p == NARROW_PIECE_EAST) || (!ew && p == NARROW_PIECE_SOUTH)) {
				MapLand::Cell const * c = land.Get(ew ? u : deck_t, ew ? deck_t : u);
				int const w = book.Shape(c->Tile).Width;
				int const origin_u = ew ? (u - c->SubTile % w) : (u - c->SubTile / w);
				far_anchor = origin_u;
				break;
			}
			gap_run = 0;
		} else if (is_deck(u)) {
			gap_run = 0;
		} else {
			++gap_run;
		}
	}

	int u_min = near_anchor >= 0 ? (near_anchor - 1) : deck_u;
	int u_max = far_anchor >= 0 ? (far_anchor + 1) : deck_u;
	if (near_anchor < 0) while (u_min > 0 && is_deck(u_min - 1)) --u_min;
	if (far_anchor < 0) while (u_max + 1 < land.Extent() && is_deck(u_max + 1)) ++u_max;

	std::vector<int> piers;
	for (int u = u_min; u <= u_max; ++u) {
		int p = -1; bool h = false;
		if (probe_piece(u, p, h) && ((ew && p == NARROW_PIECE_PIER_EW) || (!ew && p == NARROW_PIECE_PIER_NS))) {
			saw_hung = saw_hung || h;
			MapLand::Cell const * c = land.Get(ew ? u : deck_t, ew ? deck_t : u);
			int const w = book.Shape(c->Tile).Width;
			int const origin_u = ew ? (u - c->SubTile % w) : (u - c->SubTile / w);
			if (std::find(piers.begin(), piers.end(), origin_u) == piers.end()) piers.push_back(origin_u);
		}
	}

	int valley_h = 0, bank_h = HIGH_DROP;
	if (near_anchor >= 0) {
		if (MapLand::Cell const * c = land.Get(ew ? near_anchor : deck_t, ew ? deck_t : near_anchor)) {
			bank_h = c->Height;
			valley_h = std::max(0, bank_h - HIGH_DROP);
		}
	} else if (far_anchor >= 0) {
		if (MapLand::Cell const * c = land.Get(ew ? far_anchor : deck_t, ew ? deck_t : far_anchor)) {
			bank_h = c->Height;
			valley_h = std::max(0, bank_h - HIGH_DROP);
		}
	} else if (MapLand::Cell const * c = land.Get(ew ? deck_u : deck_t, ew ? deck_t : deck_u)) {
		valley_h = c->Height;
		bank_h = valley_h + HIGH_DROP;
	}

	int const x0 = ew ? u_min : top_t;
	int const y0 = ew ? top_t : u_min;
	int const x1 = ew ? u_max : (top_t + rows - 1);
	int const y1 = ew ? (top_t + rows - 1) : u_max;
	int const valley_tile = Sample_Valley_Tile(land, book, x0, y0, x1, y1, valley_h);
	int const clear_tile = Clear_Tile_Id(book);

	Patch patch(land);
	for (int u = u_min; u <= u_max; ++u) {
		int const cx = ew ? u : deck_t;
		int const cy = ew ? deck_t : u;
		if (MapLand::Cell const * c = land.Get(cx, cy); c && c->Overlay == static_cast<std::int32_t>(deck_ov)) {
			patch.Set_Overlay(cx, cy, OVERLAY_NONE, 0);
			for (int k = 1; k <= lanes; ++k) {
				int const sx = ew ? u : (deck_t - k);
				int const sy = ew ? (deck_t - k) : u;
				if (MapLand::Cell const * sc = land.Get(sx, sy); sc && sc->Overlay == MapLand::OVERLAY_NONE && sc->OverlayData != 0) {
					patch.Set_Under_Overlay_Data(sx, sy, 0);
				}
			}
		}
	}
	for (int p : piers) {
		Restore_High_Pier(patch, book, ew, p, top_t, rows, valley_h, valley_tile);
	}
	if (near_anchor >= 0) {
		Restore_High_Head(patch, book, ew, true, near_anchor - 1, near_anchor, near_anchor + 1, top_t, rows, bank_h, valley_h, valley_tile);
	}
	if (far_anchor >= 0) {
		Restore_High_Head(patch, book, ew, false, far_anchor + 1, far_anchor, -1, top_t, rows, bank_h, valley_h, valley_tile);
	}

	// Clear outer cable anchorage blocks on suspension bridges (tiles 5108..5111).
	std::vector<Place> extra_shown;
	if (saw_hung) {
		if (TileSet const * susp = Suspension_Set(book)) {
			auto clear_blocks = [&](int bu) {
				for (int r : {0, 3}) {
					Place const bp = ew ? Place{bu, top_t + r} : Place{top_t + r, bu};
					MapLand::Cell const * c = land.Get(bp.X, bp.Y);
					if (c && c->Tile >= susp->First + SuspensionMath::TILE_BLOCKS_WEST && c->Tile <= susp->First + SuspensionMath::TILE_BLOCKS_SOUTH) {
						if (MapLand::Cell * dst = patch.Edit_Cell(bp.X, bp.Y)) {
							dst->Tile = clear_tile;
							dst->SubTile = 0;
							dst->Height = static_cast<std::int8_t>(bank_h);
							dst->Present = true;
						}
						extra_shown.push_back(bp);
					}
				}
			};
			if (near_anchor >= 0) clear_blocks(near_anchor - 3);
			if (far_anchor >= 0) clear_blocks(far_anchor + 3);
		}
	}

	Plan plan;
	patch.Finalize(plan);
	for (int u = u_min; u <= u_max; ++u) {
		for (int r = 0; r < rows; ++r) {
			Place const p = ew ? Place{u, top_t + r} : Place{top_t + r, u};
			if (land.In_Bounds(p.X, p.Y)) plan.Shown.push_back(p);
		}
	}
	for (Place const & p : extra_shown) Add_Unique_Place(plan.Shown, p);
	std::vector<Place> hut_targets;
	if (near_anchor >= 0) {
		for (int u = near_anchor - 1; u <= near_anchor + 1; ++u)
			for (int r = 0; r < rows; ++r) hut_targets.push_back(ew ? Place{u, top_t + r} : Place{top_t + r, u});
	}
	if (far_anchor >= 0) {
		for (int u = far_anchor; u <= far_anchor + 1; ++u)
			for (int r = 0; r < rows; ++r) hut_targets.push_back(ew ? Place{u, top_t + r} : Place{top_t + r, u});
	}
	for (int p : piers) {
		for (int u = p; u <= p + 1; ++u)
			for (int r = 0; r < rows; ++r) hut_targets.push_back(ew ? Place{u, top_t + r} : Place{top_t + r, u});
	}
	if (hut_targets.empty()) hut_targets = plan.Shown;
	return Finish_Clear_Bridge(land, std::move(plan), standing, hut_targets, NARROW_HUT_REACH, bank_h);
}

Plan Clear_Low_Bridge(Land const & land, std::vector<Standing> const & standing, Place at)
{
	MapLand::Cell const * c0 = land.Get(at.X, at.Y);
	if (!c0) return Fail_Plan("There is no bridge here.", {at});
	OverlayType const ref = static_cast<OverlayType>(c0->Overlay);
	LowBridgeFamily const family = Low_Bridge_Family(ref);
	bool const ew = Low_Bridge_Is_EW(ref);
	if (!ew && !Low_Bridge_Is_NS(ref)) return Fail_Plan("There is no bridge here.", {at});

	auto same = [&](int x, int y) {
		MapLand::Cell const * c = land.Get(x, y);
		return c && LowBridge::Same_Span_Overlay(static_cast<OverlayType>(c->Overlay), family, ew);
	};

	int const sx = ew ? 1 : 0, sy = ew ? 0 : 1;
	int const cx = ew ? 0 : 1, cy = ew ? 1 : 0;
	int const width = Low_Bridge_Family_Width(family);

	// Walk to lane 0, then walk both ends along the span.
	int lx = at.X, ly = at.Y;
	int moved = 0;
	while (moved + 1 < width && same(lx - cx, ly - cy)) {
		lx -= cx;
		ly -= cy;
		++moved;
	}
	int x0 = lx, y0 = ly;
	while (same(x0 - sx, y0 - sy)) { x0 -= sx; y0 -= sy; }
	int x1 = lx, y1 = ly;
	while (same(x1 + sx, y1 + sy)) { x1 += sx; y1 += sy; }

	Patch patch(land);
	Plan plan;
	for (int wx = x0, wy = y0; ; wx += sx, wy += sy) {
		for (int l = 0; l < width; ++l) {
			int const px = wx + l * cx;
			int const py = wy + l * cy;
			if (same(px, py)) {
				patch.Set_Overlay(px, py, OVERLAY_NONE, 0);
				plan.Shown.push_back({px, py});
			}
		}
		if (wx == x1 && wy == y1) break;
	}
	patch.Finalize(plan);
	std::vector<Place> const targets = plan.Shown;
	return Finish_Clear_Bridge(land, std::move(plan), standing, targets, 2, c0->Height);
}

Plan Clear_Small_Creek_Bridge(Land const & land, Book const & book, std::vector<Standing> const & standing, Place at)
{
	MapLand::Cell const * c = land.Get(at.X, at.Y);
	TileSet const * set = Small_Bridge_Set(book);
	if (!c || !set || !Is_In_Set(set, c->Tile)) return Fail_Plan("There is no bridge here.", {at});
	TileShape const & ts = book.Shape(c->Tile);
	if (!ts.Exists()) return Fail_Plan("There is no bridge here.", {at});

	int const piece = c->Tile - set->First;
	bool const ew = (piece % 2) == 0;
	int const ox = at.X - (c->SubTile % ts.Width);
	int const oy = at.Y - (c->SubTile / ts.Width);
	int const h = c->Height;
	int const clear_tile = Clear_Tile_Id(book);
	TileSet const * creeks = Creek_Set(book);
	int const creek_tile = (creeks && creeks->Count >= 2) ? (creeks->First + (ew ? 1 : 0)) : Water_Tile_Id(book);

	Patch patch(land);
	Plan plan;
	for (int sy = 0; sy < ts.Height; ++sy) {
		for (int sx = 0; sx < ts.Width; ++sx) {
			int const sub = sy * ts.Width + sx;
			int const px = ox + sx, py = oy + sy;
			if (MapLand::Cell * dst = patch.Edit_Cell(px, py)) {
				dst->Tile = HalfCliff::Is_Over_Creek(piece, sub) ? creek_tile : clear_tile;
				dst->SubTile = 0;
				dst->Height = static_cast<std::int8_t>(h);
				dst->Present = true;
			}
			plan.Shown.push_back({px, py});
		}
	}
	patch.Finalize(plan);
	return Finish_Clear_Bridge(land, std::move(plan), standing, {}, 0, 0);
}

Plan Clear_Elevated_Railway(Land const & land, std::vector<Standing> const & standing, Place at)
{
	MapLand::Cell const * c0 = land.Get(at.X, at.Y);
	if (!c0 || !ElevRail::Is_Elevated_Rail(static_cast<OverlayType>(c0->Overlay))) {
		return Fail_Plan("There is no bridge here.", {at});
	}
	// Walk connected elevated railway cells using BFS along allowed track directions (capped to keep clear fast & bounded).
	std::vector<Place> queue = {at};
	std::vector<Place> visited = {at};
	auto seen = [&](Place p) {
		for (Place const & q : visited) if (q == p) return true;
		return false;
	};
	for (std::size_t qi = 0; qi < queue.size() && visited.size() < 256; ++qi) {
		Place const cur = queue[qi];
		MapLand::Cell const * cc = land.Get(cur.X, cur.Y);
		if (!cc) continue;
		std::uint8_t const mask = ElevRail::Track_Allowed_Dirs(static_cast<OverlayType>(cc->Overlay), cc->OverlayData);
		for (int dir = 0; dir < 8; ++dir) {
			if ((mask & (1u << dir)) == 0) continue;
			Place const nxt = MapLand::Adjacent(cur, dir);
			if (seen(nxt)) continue;
			MapLand::Cell const * nc = land.Get(nxt.X, nxt.Y);
			if (!nc || !ElevRail::Is_Elevated_Rail(static_cast<OverlayType>(nc->Overlay))) continue;
			std::uint8_t const nmask = ElevRail::Track_Allowed_Dirs(static_cast<OverlayType>(nc->Overlay), nc->OverlayData);
			if ((nmask & (1u << ((dir + 4) & 7))) == 0) continue;
			visited.push_back(nxt);
			queue.push_back(nxt);
		}
	}

	Patch patch(land);
	for (Place const & p : visited) {
		patch.Set_Overlay(p.X, p.Y, OVERLAY_NONE, 0);
	}
	Plan plan;
	patch.Finalize(plan);
	plan.Shown = std::move(visited);
	return Finish_Clear_Bridge(land, std::move(plan), standing, {}, 0, 0);
}

} // namespace

// -----------------------------------------------------------------------------
// Public API
// -----------------------------------------------------------------------------

std::vector<Choice> Bridge_Choices(Book const & book)
{
	std::vector<Choice> out;
	if (TileSet const * bs = book.Set("BridgeSet"); bs && bs->Count >= STOCK_BRIDGE_COUNT && Tile_Range_Exists(book, bs->First, 6)) {
		out.push_back(Choice{CHOICE_HIGH_ROAD, "High road bridge", bs->First, -1, true});
	}
	if (TileSet const * ts = book.Set("TrainBridgeSet"); ts && ts->Count >= STOCK_BRIDGE_COUNT && Tile_Range_Exists(book, ts->First, 6)) {
		out.push_back(Choice{CHOICE_HIGH_RAIL, "High rail bridge", ts->First, -1, true});
	}
	if (TileSet const * ns = Narrow_Set(book); ns && ns->First >= 0) {
		if (ns->Count >= 6 && Tile_Range_Exists(book, ns->First, 6)) {
			out.push_back(Choice{CHOICE_TWO_ROAD, "Two-lane concrete bridge", ns->First, -1, true});
		}
		if (ns->Count >= NARROW_TILES + 6 && Tile_Range_Exists(book, ns->First + NARROW_TILES, 6)) {
			out.push_back(Choice{CHOICE_TRUSS_ROAD, "One-lane truss bridge", ns->First + NARROW_TILES, -1, true});
		}
		if (ns->Count >= NARROW_RAIL_FIRST + NARROW_RAIL_TILES && Tile_Range_Exists(book, ns->First + NARROW_RAIL_FIRST, NARROW_RAIL_TILES)) {
			out.push_back(Choice{CHOICE_TWO_RAIL, "Two-track rail bridge", ns->First + NARROW_RAIL_FIRST, -1, false});
		}
		if (ns->Count >= NARROW_SET_COUNT && Tile_Range_Exists(book, ns->First + NARROW_RAIL_FIRST + NARROW_RAIL_TILES, NARROW_RAIL_TILES)) {
			out.push_back(Choice{CHOICE_TRUSS_RAIL, "One-track rail bridge", ns->First + NARROW_RAIL_FIRST + NARROW_RAIL_TILES, -1, false});
		}
	}
	if (TileSet const * ss = Suspension_Set(book); ss && ss->Count >= SuspensionMath::TILE_COUNT && Tile_Range_Exists(book, ss->First, SuspensionMath::TILE_COUNT)) {
		out.push_back(Choice{CHOICE_SUSPENSION, "Suspension bridge", ss->First, -1, true});
	}

	out.push_back(Choice{CHOICE_LOW_WIDE, "Low bridge (3 lanes)", -1, static_cast<int>(OVERLAY_LOWBRIDGE_01), true});
	out.push_back(Choice{CHOICE_LOW_NARROW, "Low bridge (2 lanes)", -1, static_cast<int>(OVERLAY_NARROW_LOWBRIDGE_01), true});
	out.push_back(Choice{CHOICE_LOW_SINGLE, "Low bridge (1 lane)", -1, static_cast<int>(OVERLAY_SINGLE_LOWBRIDGE_01), true});

	if (TileSet const * sb = Small_Bridge_Set(book); sb && sb->First >= 0) {
		if (sb->Count >= 2 && Tile_Range_Exists(book, sb->First + 0, 2)) {
			out.push_back(Choice{CHOICE_CREEK_STONE_1, "Stone creek bridge", sb->First + 0, -1, true});
		}
		if (sb->Count >= 4 && Tile_Range_Exists(book, sb->First + 2, 2)) {
			out.push_back(Choice{CHOICE_CREEK_STONE_2, "Wide creek bridge", sb->First + 2, -1, true});
		}
		if (sb->Count >= 8 && Tile_Range_Exists(book, sb->First + 6, 2)) {
			out.push_back(Choice{CHOICE_CREEK_WOOD_1, "Wooden creek bridge", sb->First + 6, -1, true});
		}
		if (sb->Count >= 6 && Tile_Range_Exists(book, sb->First + 4, 2)) {
			out.push_back(Choice{CHOICE_CREEK_PATH_STONE, "Footpath creek bridge", sb->First + 4, -1, true});
		}
		if (sb->Count >= 10 && Tile_Range_Exists(book, sb->First + 8, 2)) {
			out.push_back(Choice{CHOICE_CREEK_PATH_WOOD, "Wooden footpath bridge", sb->First + 8, -1, true});
		}
	}

	out.push_back(Choice{CHOICE_ELEVRAIL_HALF, "Low elevated railway", -1, static_cast<int>(OVERLAY_ELEVRAIL_HALF), false});
	out.push_back(Choice{CHOICE_ELEVRAIL_MAX, "High elevated railway", -1, static_cast<int>(OVERLAY_ELEVRAIL_MAX), false});
	return out;
}

Plan Bridge(Land const & land, Book const & book, int choice, Place from, Place to, bool huts, std::vector<Standing> const & standing)
{
	if (!land.In_Bounds(from.X, from.Y) || !land.In_Bounds(to.X, to.Y)) {
		return Fail_Plan("Stay inside the map.", {from});
	}
	if (from == to) {
		return Fail_Plan("Click the far bank to finish the bridge.", {from});
	}

	StandingIndex const standing_idx(standing);
	switch (choice) {
	case CHOICE_HIGH_ROAD: return Plan_Stock_High(land, book, standing_idx, false, from, to, huts);
	case CHOICE_HIGH_RAIL: return Plan_Stock_High(land, book, standing_idx, true, from, to, huts);
	case CHOICE_TWO_ROAD: return Plan_Narrow_Or_Suspension(land, book, standing_idx, 2, false, false, from, to, huts);
	case CHOICE_TRUSS_ROAD: return Plan_Narrow_Or_Suspension(land, book, standing_idx, 1, false, false, from, to, huts);
	case CHOICE_TWO_RAIL: return Plan_Narrow_Or_Suspension(land, book, standing_idx, 2, true, false, from, to, huts);
	case CHOICE_TRUSS_RAIL: return Plan_Narrow_Or_Suspension(land, book, standing_idx, 1, true, false, from, to, huts);
	case CHOICE_SUSPENSION: return Plan_Narrow_Or_Suspension(land, book, standing_idx, 2, false, true, from, to, huts);
	case CHOICE_LOW_WIDE: return Plan_Low_Bridge(land, book, standing_idx, LowBridgeFamily::Wide, from, to, huts);
	case CHOICE_LOW_NARROW: return Plan_Low_Bridge(land, book, standing_idx, LowBridgeFamily::Narrow, from, to, huts);
	case CHOICE_LOW_SINGLE: return Plan_Low_Bridge(land, book, standing_idx, LowBridgeFamily::Single, from, to, huts);
	case CHOICE_CREEK_STONE_1:
	case CHOICE_CREEK_STONE_2:
	case CHOICE_CREEK_WOOD_1:
	case CHOICE_CREEK_PATH_STONE:
	case CHOICE_CREEK_PATH_WOOD:
		return Plan_Small_Creek_Bridge(land, book, standing_idx, choice, from, to);
	case CHOICE_ELEVRAIL_HALF: return Plan_Elevated_Railway(land, book, standing_idx, false, from, to);
	case CHOICE_ELEVRAIL_MAX: return Plan_Elevated_Railway(land, book, standing_idx, true, from, to);
	default:
		return Fail_Plan("That bridge choice is not available.", {from, to});
	}
}

Plan Clear_Bridge(Land const & land, Book const & book, Place at, std::vector<Standing> const & standing)
{
	MapLand::Cell const * c = land.Get(at.X, at.Y);
	if (!c) return Fail_Plan("Stay inside the map.", {at});

	// 1. Direct overlay hit: low bridge, elevated railway, or high deck.
	if (c->Overlay != MapLand::OVERLAY_NONE) {
		OverlayType const ov = static_cast<OverlayType>(c->Overlay);
		if (Overlay_Is_Any_Low_Bridge(ov)) return Clear_Low_Bridge(land, standing, at);
		if (ElevRail::Is_Elevated_Rail(ov)) return Clear_Elevated_Railway(land, standing, at);
		if (ov == OVERLAY_BRIDGE1 || ov == OVERLAY_BRIDGE2) {
			bool const ew = (ov == OVERLAY_BRIDGE1);
			return Clear_Stock_High_Bridge(land, book, standing, false, ew, ew ? at.X : at.Y, ew ? at.Y : at.X);
		}
		if (ov == OVERLAY_RAIL_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE2) {
			bool const ew = (ov == OVERLAY_RAIL_BRIDGE1);
			return Clear_Stock_High_Bridge(land, book, standing, true, ew, ew ? at.X : at.Y, ew ? at.Y : at.X);
		}
		if (Overlay_Is_Narrow_High_Bridge(ov)) {
			bool const ew = (High_Bridge_Facing(ov) == FACING_N);
			int const lanes = High_Bridge_Lanes(ov);
			return Clear_Narrow_High_Bridge(land, book, standing, ew, lanes, false, ew ? at.X : at.Y, ew ? at.Y : at.X);
		}
	}

	// 2. Direct tile hit: stock high bridge head/pier, narrow/suspension head/pier/blocks, or small creek bridge.
	if (Is_Stock_Road_Bridge_Tile(book, c->Tile) || Is_Stock_Rail_Bridge_Tile(book, c->Tile)) {
		bool const is_rail = Is_Stock_Rail_Bridge_Tile(book, c->Tile);
		TileSet const * set = book.Set(is_rail ? "TrainBridgeSet" : "BridgeSet");
		TileShape const & ts = book.Shape(c->Tile);
		if (set && ts.Exists()) {
			int const off = c->Tile - set->First;
			bool const ew = (off <= 2) || (off >= 6 && off <= 10);
			int const ox = at.X - (c->SubTile % ts.Width);
			int const oy = at.Y - (c->SubTile / ts.Width);
			int const deck_t = ew ? (oy + 2) : (ox + 2);
			int const deck_u = ew ? at.X : at.Y;
			return Clear_Stock_High_Bridge(land, book, standing, is_rail, ew, deck_u, deck_t);
		}
	}

	int piece = -1, lanes = 0;
	bool is_rail = false, is_hung = false;
	if (Is_Narrow_Head_Or_Pier(book, c->Tile, piece, lanes, is_rail, is_hung)) {
		TileShape const & ts = book.Shape(c->Tile);
		if (ts.Exists()) {
			bool const ew = (piece == NARROW_PIECE_WEST || piece == NARROW_PIECE_EAST || piece == NARROW_PIECE_PIER_EW);
			int const ox = at.X - (c->SubTile % ts.Width);
			int const oy = at.Y - (c->SubTile / ts.Width);
			int const deck_t = ew ? (oy + lanes) : (ox + lanes);
			int const deck_u = ew ? at.X : at.Y;
			return Clear_Narrow_High_Bridge(land, book, standing, ew, lanes, is_hung, deck_u, deck_t);
		}
	}

	// Suspension outer anchorage blocks (tiles 5108..5111).
	if (TileSet const * susp = Suspension_Set(book); Is_In_Set(susp, c->Tile)) {
		int const off = c->Tile - susp->First;
		if (off >= SuspensionMath::TILE_BLOCKS_WEST && off <= SuspensionMath::TILE_BLOCKS_SOUTH) {
			bool const ew = (off == SuspensionMath::TILE_BLOCKS_WEST || off == SuspensionMath::TILE_BLOCKS_EAST);
			int const step = (off == SuspensionMath::TILE_BLOCKS_WEST || off == SuspensionMath::TILE_BLOCKS_NORTH) ? 3 : -3;
			TileShape const & ts = book.Shape(c->Tile);
			if (ts.Exists()) {
				int const ox = at.X - (c->SubTile % ts.Width);
				int const oy = at.Y - (c->SubTile / ts.Width);
				int const deck_t = ew ? (oy + 2) : (ox + 2);
				int const deck_u = (ew ? ox : oy) + step;
				return Clear_Narrow_High_Bridge(land, book, standing, ew, 2, true, deck_u, deck_t);
			}
		}
	}

	if (TileSet const * sb = Small_Bridge_Set(book); Is_In_Set(sb, c->Tile)) {
		return Clear_Small_Creek_Bridge(land, book, standing, at);
	}

	// 3. Under-bridge side-lane click: check +-2 across for a high bridge deck covering `at`.
	for (int d = -2; d <= 2; ++d) {
		if (d == 0) continue;
		// Check EW bridge deck at (at.X, at.Y + d).
		if (MapLand::Cell const * ew_c = land.Get(at.X, at.Y + d); ew_c && ew_c->Overlay != MapLand::OVERLAY_NONE) {
			OverlayType const ov = static_cast<OverlayType>(ew_c->Overlay);
			if ((ov == OVERLAY_BRIDGE1 || ov == OVERLAY_RAIL_BRIDGE1) && d >= -1 && d <= 2) {
				return Clear_Stock_High_Bridge(land, book, standing, ov == OVERLAY_RAIL_BRIDGE1, true, at.X, at.Y + d);
			}
			if (Overlay_Is_Narrow_High_Bridge(ov) && High_Bridge_Facing(ov) == FACING_N) {
				int const l = High_Bridge_Lanes(ov);
				if (d >= 0 && d <= l) {
					return Clear_Narrow_High_Bridge(land, book, standing, true, l, false, at.X, at.Y + d);
				}
			}
		}
		// Check NS bridge deck at (at.X + d, at.Y).
		if (MapLand::Cell const * ns_c = land.Get(at.X + d, at.Y); ns_c && ns_c->Overlay != MapLand::OVERLAY_NONE) {
			OverlayType const ov = static_cast<OverlayType>(ns_c->Overlay);
			if ((ov == OVERLAY_BRIDGE2 || ov == OVERLAY_RAIL_BRIDGE2) && d >= -1 && d <= 2) {
				return Clear_Stock_High_Bridge(land, book, standing, ov == OVERLAY_RAIL_BRIDGE2, false, at.Y, at.X + d);
			}
			if (Overlay_Is_Narrow_High_Bridge(ov) && High_Bridge_Facing(ov) == FACING_W) {
				int const l = High_Bridge_Lanes(ov);
				if (d >= 0 && d <= l) {
					return Clear_Narrow_High_Bridge(land, book, standing, false, l, false, at.Y, at.X + d);
				}
			}
		}
	}

	return Fail_Plan("There is no bridge here.", {at});
}

}
