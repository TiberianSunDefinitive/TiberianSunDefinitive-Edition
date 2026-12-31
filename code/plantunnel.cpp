// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "landplan.h"

#include "elevrail.h"
#include "halfcliff.h"
#include "overlay.hh"
#include "rmgslopes.h"
#include "rmgtunnels.h"
#include "tunnelset.h"

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <unordered_map>
#include <vector>

namespace LandPlan {

namespace {

enum TunnelChoice {
	TCHOICE_STOCK_ROAD = 0,
	TCHOICE_STOCK_RAIL,
	TCHOICE_DIRT_ROAD,
	TCHOICE_DIRT_RAIL,
	TCHOICE_LIT_ROAD,
	TCHOICE_ROCK_ROAD,
	TCHOICE_STONE_RAIL,
	TCHOICE_LIT_RAIL,
	TCHOICE_ERAIL_A_MAX,
	TCHOICE_ERAIL_B_MAX,
	TCHOICE_ERAIL_C_MAX,
	TCHOICE_ERAIL_A_HALF,
	TCHOICE_ERAIL_B_HALF,
	TCHOICE_ERAIL_C_HALF,
	TCHOICE_TOKYO_D_MAX,
	TCHOICE_TOKYO_D_HALF
};

enum class MouthClass { NONE, STOCK, FURTHER, ELEVRAIL };

struct TunnelFamily {
	int ChoiceId = -1;
	char const * Name = "";
	MouthClass Class = MouthClass::NONE;
	TunnelSet::Bed Bed = TunnelSet::Bed::NONE;
	int FurtherIndex = -1;		// HalfCliff::FURTHER_* when Class != STOCK.
	int FirstTile = -1;
	int SideFirstTile = -1;		// Stock Tunnel Side (set Tunnels + 1): 2 tiles (3x1 for EAST, 1x3 for SOUTH).
	int Drop = 4;				// Cliff drop in levels (4 full cliff, 2 half cliff).
	int Lanes = 1;
	int Wide = 3;
};

// -----------------------------------------------------------------------------
// Book and tile inspection helpers
// -----------------------------------------------------------------------------

bool Tile_Range_Exists(Book const & book, int first, int count)
{
	if (first < 0 || count <= 0) return false;
	for (int i = 0; i < count; ++i) {
		if (!book.Shape(first + i).Exists()) return false;
	}
	return true;
}

bool Tile_Has_Ground(Book const & book, int tile, Ground kind)
{
	TileShape const & ts = book.Shape(tile);
	if (!ts.Exists()) return false;
	for (SubShape const & sub : ts.Subs) {
		if (sub.Present && sub.Kind == kind) return true;
	}
	return false;
}

bool Is_In_Set(TileSet const * set, int tile)
{
	return set && set->First >= 0 && tile >= set->First && tile < set->First + set->Count;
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

int Find_Tunnel_Side_First(Book const & book)
{
	TileSet const * tun = book.Set("Tunnels");
	if (tun) {
		TileSet const * side = book.Set(tun->Number + 1);
		if (side && side->Count >= 2 && Tile_Range_Exists(book, side->First, 2)) {
			TileShape const & s0 = book.Shape(side->First);
			TileShape const & s1 = book.Shape(side->First + 1);
			if (s0.Width == 3 && s0.Height == 1 && s1.Width == 1 && s1.Height == 3) {
				return side->First;
			}
		}
	}
	// Fallback: search by shape (2 tiles: 3x1 ROCK with h4,h0,h0 and 1x3 ROCK with h4,h0,h0).
	for (TileSet const & s : book.Sets) {
		if (s.Count != 2 || s.First < 0) continue;
		TileShape const & s0 = book.Shape(s.First);
		TileShape const & s1 = book.Shape(s.First + 1);
		if (s0.Width == 3 && s0.Height == 1 && s1.Width == 1 && s1.Height == 3) {
			SubShape const * a0 = s0.At(0, 0);
			SubShape const * b0 = s1.At(0, 0);
			if (a0 && b0 && a0->Present && b0->Present && a0->Height == 4 && b0->Height == 4
				&& a0->Kind == Ground::ROCK && b0->Kind == Ground::ROCK) {
				return s.First;
			}
		}
	}
	return -1;
}

// Resolves all tunnel families actually present in `book`, fixing the swapped DirtTunnels / DirtTrackTunnels
// keys in TEMPERAT/SNOW/PACIFNW/TOKYO by checking for Ground::RAIL in the tile shapes.
std::vector<TunnelFamily> Available_Families(Book const & book)
{
	std::vector<TunnelFamily> out;
	int const side_first = Find_Tunnel_Side_First(book);

	if (TileSet const * s = book.Set("Tunnels"); s && s->Count >= TunnelSet::FLOORS && Tile_Range_Exists(book, s->First, TunnelSet::FLOORS)) {
		out.push_back({TCHOICE_STOCK_ROAD, "Road tunnel", MouthClass::STOCK, TunnelSet::Bed::ROAD, -1, s->First, side_first, 4, 3, 5});
	}
	if (TileSet const * s = book.Set("TrackTunnels"); s && s->Count >= TunnelSet::FLOORS && Tile_Range_Exists(book, s->First, TunnelSet::FLOORS)) {
		out.push_back({TCHOICE_STOCK_RAIL, "Rail tunnel", MouthClass::STOCK, TunnelSet::Bed::RAIL, -1, s->First, side_first, 4, 3, 5});
	}

	// Stock dirt road & dirt rail tunnels: inspect tile shapes to distinguish rail vs road regardless of INI swap.
	TileSet const * dirt_a = book.Set("DirtTunnels");
	TileSet const * dirt_b = book.Set("DirtTrackTunnels");
	TileSet const * dirt_road = nullptr;
	TileSet const * dirt_rail = nullptr;
	for (TileSet const * cand : {dirt_a, dirt_b}) {
		if (!cand || cand->Count < TunnelSet::FLOORS || !Tile_Range_Exists(book, cand->First, TunnelSet::FLOORS)) continue;
		if (Tile_Has_Ground(book, cand->First, Ground::RAIL)) {
			if (!dirt_rail) dirt_rail = cand;
		} else {
			if (!dirt_road) dirt_road = cand;
		}
	}
	if (dirt_road) {
		out.push_back({TCHOICE_DIRT_ROAD, "Dirt road tunnel", MouthClass::STOCK, TunnelSet::Bed::ROAD, -1, dirt_road->First, side_first, 4, 3, 5});
	}
	if (dirt_rail) {
		out.push_back({TCHOICE_DIRT_RAIL, "Dirt rail tunnel", MouthClass::STOCK, TunnelSet::Bed::RAIL, -1, dirt_rail->First, side_first, 4, 3, 5});
	}

	struct FurtherSpec {
		int ChoiceId;
		char const * Name;
		int Further;
		MouthClass Class;
		int Drop;
	};
	static constexpr FurtherSpec FURTHER_SPECS[] = {
		{TCHOICE_LIT_ROAD, "Concrete road tunnel", HalfCliff::FURTHER_LIT_ROAD_TUNNELS, MouthClass::FURTHER, 4},
		{TCHOICE_ROCK_ROAD, "Rock road tunnel", HalfCliff::FURTHER_ROCK_ROAD_TUNNELS, MouthClass::FURTHER, 4},
		{TCHOICE_STONE_RAIL, "Stone rail tunnel", HalfCliff::FURTHER_STONE_RAIL_TUNNELS, MouthClass::FURTHER, 4},
		{TCHOICE_LIT_RAIL, "Lit rail tunnel", HalfCliff::FURTHER_LIT_RAIL_TUNNELS, MouthClass::FURTHER, 4},
		{TCHOICE_ERAIL_A_MAX, "Arch rail tunnel (high)", HalfCliff::FURTHER_ERAIL_TUNA_MAX, MouthClass::ELEVRAIL, 4},
		{TCHOICE_ERAIL_B_MAX, "Blast rail tunnel (high)", HalfCliff::FURTHER_ERAIL_TUNB_MAX, MouthClass::ELEVRAIL, 4},
		{TCHOICE_ERAIL_C_MAX, "Rock rail tunnel (high)", HalfCliff::FURTHER_ERAIL_TUNC_MAX, MouthClass::ELEVRAIL, 4},
		{TCHOICE_ERAIL_A_HALF, "Arch rail tunnel (low)", HalfCliff::FURTHER_ERAIL_TUNA_HALF, MouthClass::ELEVRAIL, HalfCliff::LEVELS},
		{TCHOICE_ERAIL_B_HALF, "Blast rail tunnel (low)", HalfCliff::FURTHER_ERAIL_TUNB_HALF, MouthClass::ELEVRAIL, HalfCliff::LEVELS},
		{TCHOICE_ERAIL_C_HALF, "Rock rail tunnel (low)", HalfCliff::FURTHER_ERAIL_TUNC_HALF, MouthClass::ELEVRAIL, HalfCliff::LEVELS},
		{TCHOICE_TOKYO_D_MAX, "Shinkansen rail tunnel (high)", HalfCliff::FURTHER_TOKYO_RAIL_TUN_MAX, MouthClass::ELEVRAIL, 4},
		{TCHOICE_TOKYO_D_HALF, "Box rail tunnel (low)", HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF, MouthClass::ELEVRAIL, HalfCliff::LEVELS},
	};
	for (FurtherSpec const & sp : FURTHER_SPECS) {
		HalfCliff::FurtherSet const & fs = HalfCliff::FURTHER_SETS[sp.Further];
		TileSet const * s = book.Set(fs.Set);
		if (!s || s->Count < TunnelSet::FLOORS || !Tile_Range_Exists(book, s->First, TunnelSet::FLOORS)) continue;
		TunnelSet::Bed const bed = TunnelSet::Bed_Of_Further(sp.Further);
		int const lanes = (sp.Class == MouthClass::FURTHER) ? TunnelSet::Shape_Of_Further(sp.Further).Lanes : 1;
		out.push_back({sp.ChoiceId, sp.Name, sp.Class, bed, sp.Further, s->First, -1, sp.Drop, lanes, lanes + 2});
	}
	return out;
}

bool Is_Bridge_Tile_Or_Overlay(Book const & book, MapLand::Cell const & c)
{
	if (c.Overlay != MapLand::OVERLAY_NONE) return true;
	if (Is_In_Set(book.Set("BridgeSet"), c.Tile) || Is_In_Set(book.Set("TrainBridgeSet"), c.Tile)) return true;
	if (TileSet const * ns = book.Set("NarrowBridgeSet") ? book.Set("NarrowBridgeSet") : book.Set(102); Is_In_Set(ns, c.Tile)) return true;
	if (Is_In_Set(book.Set(180), c.Tile)) return true;
	return false;
}

bool Is_Any_Tunnel_Tile(Book const & book, std::vector<TunnelFamily> const & families, int tile)
{
	if (tile == MapLand::TILE_NONE) return false;
	for (TunnelFamily const & f : families) {
		if (tile >= f.FirstTile && tile < f.FirstTile + TunnelSet::FLOORS) return true;
		if (f.SideFirstTile >= 0 && tile >= f.SideFirstTile && tile < f.SideFirstTile + 2) return true;
	}
	return Tile_Has_Ground(book, tile, Ground::TUNNEL);
}

bool Is_Water_Cell(Book const & book, MapLand::Cell const & c)
{
	SubShape const sub = Sub_Of(book, c);
	if (sub.Kind == Ground::WATER) return true;
	return Is_In_Set(book.Set("WaterSet"), c.Tile);
}

// -----------------------------------------------------------------------------
// Local edit accumulator
// -----------------------------------------------------------------------------

struct Patch {
	Land const & Base;
	std::vector<MapLand::CellEdit> Edits;

	explicit Patch(Land const & base) : Base(base) {}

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

	void Stamp_Tile(Book const & book, int tile, Place origin, int base_height, std::vector<Place> & shown)
	{
		TileShape const & ts = book.Shape(tile);
		if (!ts.Exists()) return;
		for (int sy = 0; sy < ts.Height; ++sy) {
			for (int sx = 0; sx < ts.Width; ++sx) {
				SubShape const * sub = ts.At(sx, sy);
				if (!sub || !sub->Present) continue;
				int const cx = origin.X + sx;
				int const cy = origin.Y + sy;
				if (MapLand::Cell * dst = Edit_Cell(cx, cy)) {
					dst->Tile = tile;
					dst->SubTile = static_cast<std::uint8_t>(sy * ts.Width + sx);
					dst->Height = static_cast<std::int8_t>(base_height + sub->Height);
					dst->Overlay = MapLand::OVERLAY_NONE;
					dst->OverlayData = 0;
					dst->Present = true;
					shown.push_back({cx, cy});
				}
			}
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

void Add_Unique_Place(std::vector<Place> & list, Place p)
{
	for (Place const & q : list) if (q == p) return;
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

char const * Standing_On_Tile(Book const & book, StandingIndex const & standing, int tile, Place origin)
{
	if (standing.Empty()) return nullptr;
	TileShape const & ts = book.Shape(tile);
	if (!ts.Exists()) return nullptr;
	for (int sy = 0; sy < ts.Height; ++sy) {
		for (int sx = 0; sx < ts.Width; ++sx) {
			SubShape const * sub = ts.At(sx, sy);
			if (!sub || !sub->Present) continue;
			if (char const * const why = standing.At(origin.X + sx, origin.Y + sy)) return why;
		}
	}
	return nullptr;
}

// -----------------------------------------------------------------------------
// Tunnel_Mouth placement
// -----------------------------------------------------------------------------

// Mends a 2-cell straight cliff tile immediately flanking a placed mouth into a 1-cell cliff piece (rmgtunnels.cpp:415).
void Mend_Adjacent_Cliff(Patch & patch, Book const & book, int drop, int side, Place rim_corner, int along)
{
	TileSet const * cs = (drop == HalfCliff::LEVELS)
		? (book.Set("HalfCliffSet") ? book.Set("HalfCliffSet") : book.Set(HalfCliff::CLIFF_SET))
		: book.Set("CliffSet");
	if (!cs || cs->First < 0) return;

	RMGRoads::Offset const off0 = RMGTunnels::Cell_Of(side, 0, along);
	Place const rim{rim_corner.X + off0.X, rim_corner.Y + off0.Y};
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
	if ((along < 0) != is_first) return;

	if (MapLand::Cell * dst = patch.Edit_Cell(rim.X, rim.Y)) {
		dst->Tile = single_tile;
		dst->SubTile = 0;
		dst->Present = true;
	}
	if (side == RMGRoads::EAST || side == RMGRoads::SOUTH) {
		RMGRoads::Offset const off1 = RMGTunnels::Cell_Of(side, 1, along);
		Place const foot{rim_corner.X + off1.X, rim_corner.Y + off1.Y};
		if (MapLand::Cell * dst = patch.Edit_Cell(foot.X, foot.Y)) {
			dst->Tile = single_tile;
			dst->SubTile = 1;
			dst->Present = true;
		}
	}
}

struct MouthCandidate {
	int Side = RMGRoads::WEST;		// Direction the cliff falls toward (mouth opens to this side).
	Place RimCorner{};
	int Low = 0;
	int Score = 0;
};

// Checks whether a straight cliff face of `fam.Wide` cells starting at `rim_corner` falling toward `side`
// can hold a tunnel mouth of `fam`.
bool Check_Mouth_Spot(
	Land const & land, Book const & book, std::vector<TunnelFamily> const & families,
	StandingIndex const & standing, TunnelFamily const & fam, int side, Place rim_corner, int & out_low, std::string & why)
{
	auto at = [&](int out, int along) -> Place {
		RMGRoads::Offset const off = RMGTunnels::Cell_Of(side, out, along);
		return Place{rim_corner.X + off.X, rim_corner.Y + off.Y};
	};
	int const floor = RMGTunnels::Floor_Of(side);
	int const drop = fam.Drop;

	MapLand::Cell const * c_rim0 = land.Get(rim_corner.X, rim_corner.Y);
	if (!c_rim0) {
		why = "Stay inside the map.";
		return false;
	}
	int const high = c_rim0->Height;
	int const low = high - drop;
	if (low < 0) {
		why = (drop == 4) ? "This tunnel needs a full cliff, four levels high." : "This tunnel needs a half cliff, two levels high.";
		return false;
	}

	// 1. Check the straight cliff face: rim (out=0) at `high`, immediate low side (out=1) at `low`.
	for (int along = 0; along < fam.Wide; ++along) {
		Place const p_rim = at(0, along);
		Place const p_foot = at(1, along);
		MapLand::Cell const * cr = land.Get(p_rim.X, p_rim.Y);
		MapLand::Cell const * cf = land.Get(p_foot.X, p_foot.Y);
		if (!cr || !cf) {
			why = "Stay inside the map.";
			return false;
		}
		if (cr->Height != high || cf->Height != low) {
			why = "The cliff face is not straight or wide enough here.";
			return false;
		}
		if (Is_Bridge_Tile_Or_Overlay(book, *cr) || Is_Bridge_Tile_Or_Overlay(book, *cf)
			|| Is_Any_Tunnel_Tile(book, families, cr->Tile) || Is_Any_Tunnel_Tile(book, families, cf->Tile)) {
			why = "Clear the ground before placing a tunnel mouth.";
			return false;
		}
		if (Is_Water_Cell(book, *cr) || Is_Water_Cell(book, *cf)) {
			why = "A tunnel mouth cannot open into water.";
			return false;
		}
	}

	// 2. Check plateau behind the rim (out = -1, and out = -2 for open-to-view Further mouths).
	bool const is_open_view = TunnelSet::Shape::Is_Open_To_View(floor);
	int const back_min = (fam.Class == MouthClass::FURTHER && is_open_view) ? -2 : -1;
	for (int out = back_min; out < 0; ++out) {
		for (int along = 0; along < fam.Wide; ++along) {
			Place const pb = at(out, along);
			MapLand::Cell const * cb = land.Get(pb.X, pb.Y);
			if (!cb) {
				why = "Stay inside the map.";
				return false;
			}
			bool const need_exact = (fam.Class == MouthClass::FURTHER && is_open_view);
			if (need_exact ? (cb->Height != high) : (cb->Height < high)) {
				why = "The high ground behind the cliff is not wide enough for this tunnel.";
				return false;
			}
			if (fam.Class == MouthClass::FURTHER && is_open_view && out == -1 && along >= 1 && along <= fam.Lanes) {
				if (Is_Bridge_Tile_Or_Overlay(book, *cb) || Is_Any_Tunnel_Tile(book, families, cb->Tile)
					|| Is_Water_Cell(book, *cb) || Sub_Of(book, *cb).Ramp != 0) {
					why = "The ground behind the cliff rim must be flat and clear.";
					return false;
				}
			}
		}
	}

	// 3. Check low-side tile footprint + 1 cell of clear flat approach in front of the lanes.
	int const low_depth = (fam.Class == MouthClass::FURTHER) ? 1 : 2;		// Stock & ElevRail extend 2 cells out (out=1,2); Further uses out=1.
	int const approach_out = low_depth + 1;
	for (int out = 1; out <= approach_out; ++out) {
		for (int along = 0; along < fam.Wide; ++along) {
			bool const in_lane = (along >= 1 && along <= fam.Lanes);
			if (out == approach_out && !in_lane) continue;
			Place const pf = at(out, along);
			MapLand::Cell const * cf = land.Get(pf.X, pf.Y);
			if (!cf) {
				why = "Stay inside the map.";
				return false;
			}
			if (cf->Height != low) {
				why = "The ground in front of the cliff is not level.";
				return false;
			}
			if (Is_Water_Cell(book, *cf)) {
				why = "A tunnel mouth cannot open into water.";
				return false;
			}
			if (out <= low_depth) {
				if (Is_Bridge_Tile_Or_Overlay(book, *cf) || Is_Any_Tunnel_Tile(book, families, cf->Tile)) {
					why = "Clear the ground before placing a tunnel mouth.";
					return false;
				}
				if (Sub_Of(book, *cf).Ramp != 0) {
					why = "The ground in front of the cliff must be flat.";
					return false;
				}
			} else {
				// Approach cell right outside the mouth lane must be flat passable ground.
				SubShape const sub = Sub_Of(book, *cf);
				if (sub.Ramp != 0 || sub.Kind == Ground::ROCK) {
					why = "The ground in front of the tunnel mouth is blocked.";
					return false;
				}
			}
		}
	}

	// 4. Check standing units, buildings and trees on the stamped mouth footprint.
	if (!standing.Empty()) {
		int const tile = fam.FirstTile + floor;
		if (fam.Class == MouthClass::STOCK) {
			Place origin = rim_corner;
			if (side == RMGRoads::WEST) origin = Place{rim_corner.X - 2, rim_corner.Y};
			else if (side == RMGRoads::NORTH) origin = Place{rim_corner.X, rim_corner.Y - 2};
			if (char const * const st = Standing_On_Tile(book, standing, tile, origin)) {
				why = st;
				return false;
			}
			if (fam.SideFirstTile >= 0) {
				if (side == RMGRoads::EAST) {
					if (char const * const st = Standing_On_Tile(book, standing, fam.SideFirstTile + 0, Place{rim_corner.X, rim_corner.Y + 4})) {
						why = st;
						return false;
					}
				} else if (side == RMGRoads::SOUTH) {
					if (char const * const st = Standing_On_Tile(book, standing, fam.SideFirstTile + 1, Place{rim_corner.X + 4, rim_corner.Y})) {
						why = st;
						return false;
					}
				}
			}
		} else if (fam.Class == MouthClass::FURTHER) {
			TunnelSet::Shape const shape{fam.Lanes};
			RMGTunnels::Block const block = RMGTunnels::Block_Of(shape, side);
			Place const origin{rim_corner.X + block.At.X, rim_corner.Y + block.At.Y};
			if (char const * const st = Standing_On_Tile(book, standing, tile, origin)) {
				why = st;
				return false;
			}
		} else {
			Place origin = rim_corner;
			if (side == RMGRoads::WEST) origin = Place{rim_corner.X - 2, rim_corner.Y};
			else if (side == RMGRoads::NORTH) origin = Place{rim_corner.X, rim_corner.Y - 2};
			if (char const * const st = Standing_On_Tile(book, standing, tile, origin)) {
				why = st;
				return false;
			}
		}
	}

	out_low = low;
	return true;
}

void Stamp_Mouth(Patch & patch, Book const & book, TunnelFamily const & fam, int side, Place rim_corner, int low, std::vector<Place> & shown)
{
	int const floor = RMGTunnels::Floor_Of(side);
	int const tile = fam.FirstTile + floor;

	if (fam.Class == MouthClass::STOCK) {
		Place origin = rim_corner;
		if (side == RMGRoads::WEST) origin = Place{rim_corner.X - 2, rim_corner.Y};
		else if (side == RMGRoads::NORTH) origin = Place{rim_corner.X, rim_corner.Y - 2};
		patch.Stamp_Tile(book, tile, origin, low, shown);

		if (fam.SideFirstTile >= 0) {
			if (side == RMGRoads::EAST) {
				patch.Stamp_Tile(book, fam.SideFirstTile + 0, Place{rim_corner.X, rim_corner.Y + 4}, low, shown);
			} else if (side == RMGRoads::SOUTH) {
				patch.Stamp_Tile(book, fam.SideFirstTile + 1, Place{rim_corner.X + 4, rim_corner.Y}, low, shown);
			}
		}
	} else if (fam.Class == MouthClass::FURTHER) {
		TunnelSet::Shape const shape{fam.Lanes};
		RMGTunnels::Block const block = RMGTunnels::Block_Of(shape, side);
		Place const origin{rim_corner.X + block.At.X, rim_corner.Y + block.At.Y};
		patch.Stamp_Tile(book, tile, origin, low, shown);
	} else {
		// ElevRail / Tokyo 3x3 rail tunnel mouths (Sets 215..222): all 9 subtiles at `low`, mouth at subtile 4.
		Place origin = rim_corner;
		if (side == RMGRoads::WEST) origin = Place{rim_corner.X - 2, rim_corner.Y};
		else if (side == RMGRoads::NORTH) origin = Place{rim_corner.X, rim_corner.Y - 2};
		patch.Stamp_Tile(book, tile, origin, low, shown);
	}

	Mend_Adjacent_Cliff(patch, book, fam.Drop, side, rim_corner, -1);
	Mend_Adjacent_Cliff(patch, book, fam.Drop, side, rim_corner, fam.Wide);
}

// -----------------------------------------------------------------------------
// Detecting an existing mouth on the map (for Tunnel and Clear_Tunnel)
// -----------------------------------------------------------------------------

struct ExistingMouth {
	Place Origin{};
	int Tile = -1;
	int Floor = -1;				// TunnelSet::OPEN_WEST..OPEN_SOUTH (0..3).
	int Side = -1;				// RMGRoads::NORTH..WEST (side mouth opens to).
	int EnterDir = -1;			// FacingType (0=N, 2=E, 4=S, 6=W).
	MouthClass Class = MouthClass::NONE;
	TunnelSet::Bed Bed = TunnelSet::Bed::NONE;
	std::vector<Place> Lanes;	// Ordered top-to-bottom (EW) or left-to-right (NS).
};

int Side_From_Floor(int floor)
{
	switch (floor) {
	case TunnelSet::OPEN_WEST: return RMGRoads::WEST;
	case TunnelSet::OPEN_NORTH: return RMGRoads::NORTH;
	case TunnelSet::OPEN_EAST: return RMGRoads::EAST;
	case TunnelSet::OPEN_SOUTH: return RMGRoads::SOUTH;
	default: return -1;
	}
}

bool Mouth_At(Land const & land, Book const & book, std::vector<TunnelFamily> const & families, Place at, ExistingMouth & out)
{
	MapLand::Cell const * c = land.Get(at.X, at.Y);
	if (!c || c->Tile == MapLand::TILE_NONE) return false;
	TileShape const & ts = book.Shape(c->Tile);
	if (!ts.Exists()) return false;

	int floor = -1;
	MouthClass mclass = MouthClass::NONE;
	TunnelSet::Bed bed = TunnelSet::Bed::NONE;
	for (TunnelFamily const & f : families) {
		if (c->Tile >= f.FirstTile && c->Tile < f.FirstTile + TunnelSet::FLOORS) {
			floor = c->Tile - f.FirstTile;
			mclass = f.Class;
			bed = f.Bed;
			break;
		}
	}

	int const ox = at.X - (c->SubTile % ts.Width);
	int const oy = at.Y - (c->SubTile / ts.Width);

	std::vector<Place> lanes;
	for (int sy = 0; sy < ts.Height; ++sy) {
		for (int sx = 0; sx < ts.Width; ++sx) {
			SubShape const * sub = ts.At(sx, sy);
			if (sub && sub->Present && sub->Kind == Ground::TUNNEL) {
				Place const lp{ox + sx, oy + sy};
				if (land.In_Bounds(lp.X, lp.Y)) lanes.push_back(lp);
			}
		}
	}
	if (lanes.empty()) return false;

	// Fallback if a custom test tile wasn't listed under standard keys: infer floor & bed from shape.
	if (floor < 0) {
		bed = Tile_Has_Ground(book, c->Tile, Ground::RAIL) ? TunnelSet::Bed::RAIL : TunnelSet::Bed::ROAD;
		bool const vertical_lanes = (lanes.size() > 1) ? (lanes[0].X == lanes[1].X) : (ts.Width <= ts.Height);
		if (vertical_lanes) {
			floor = (lanes[0].X == ox) ? TunnelSet::OPEN_EAST : TunnelSet::OPEN_WEST;
		} else {
			floor = (lanes[0].Y == oy) ? TunnelSet::OPEN_SOUTH : TunnelSet::OPEN_NORTH;
		}
	}

	// Ensure canonical ordering: increasing Y for EW mouths (OPEN_WEST/EAST), increasing X for NS mouths (OPEN_NORTH/SOUTH).
	bool const ew = (floor == TunnelSet::OPEN_WEST || floor == TunnelSet::OPEN_EAST);
	std::sort(lanes.begin(), lanes.end(), [&](Place a, Place b) {
		return ew ? (a.Y < b.Y) : (a.X < b.X);
	});

	out.Origin = Place{ox, oy};
	out.Tile = c->Tile;
	out.Floor = floor;
	out.Side = Side_From_Floor(floor);
	out.EnterDir = TunnelSet::Way_In(floor);
	out.Class = mclass;
	out.Bed = bed;
	out.Lanes = std::move(lanes);
	return out.EnterDir >= 0;
}

bool Mouth_Contains_Lane(ExistingMouth const & m, Place p)
{
	for (Place const & l : m.Lanes) {
		if (l == p) return true;
	}
	return false;
}

// -----------------------------------------------------------------------------
// Underground path stepping (8 directions, <= 99 steps, ends exactly on Exit)
// -----------------------------------------------------------------------------

int Dir8_From_Delta(int dx, int dy)
{
	if (dx == 0 && dy < 0) return 0;	// N
	if (dx > 0 && dy < 0) return 1;		// NE
	if (dx > 0 && dy == 0) return 2;	// E
	if (dx > 0 && dy > 0) return 3;		// SE
	if (dx == 0 && dy > 0) return 4;	// S
	if (dx < 0 && dy > 0) return 5;		// SW
	if (dx < 0 && dy == 0) return 6;	// W
	if (dx < 0 && dy < 0) return 7;		// NW
	return -1;
}

// Appends shortest 8-direction steps from `from` to `to` (half cardinal, diagonal, half cardinal)
// so tunnels enter straight, bend smoothly in the middle, and exit straight.
bool Append_Segment_Steps(Land const & land, Place from, Place to, std::vector<int> & steps)
{
	int const dx = to.X - from.X;
	int const dy = to.Y - from.Y;
	int const ax = std::abs(dx);
	int const ay = std::abs(dy);
	if (ax == 0 && ay == 0) return true;

	int const diag = std::min(ax, ay);
	int const straight = std::max(ax, ay) - diag;
	int const first_straight = straight / 2;
	int const second_straight = straight - first_straight;

	int const sx = (dx > 0) ? 1 : (dx < 0) ? -1 : 0;
	int const sy = (dy > 0) ? 1 : (dy < 0) ? -1 : 0;
	int const diag_dir = diag > 0 ? Dir8_From_Delta(sx, sy) : -1;
	int const straight_dir = straight > 0 ? (ax >= ay ? Dir8_From_Delta(sx, 0) : Dir8_From_Delta(0, sy)) : -1;

	Place cur = from;
	auto push_n = [&](int dir, int count) -> bool {
		for (int i = 0; i < count; ++i) {
			if (static_cast<int>(steps.size()) >= MapLand::MAX_TUBE_STEPS) return false;
			cur = MapLand::Adjacent(cur, dir);
			if (!land.In_Bounds(cur.X, cur.Y)) return false;
			steps.push_back(dir);
		}
		return true;
	};

	if (!push_n(straight_dir, first_straight)) return false;
	if (!push_n(diag_dir, diag)) return false;
	if (!push_n(straight_dir, second_straight)) return false;
	return cur == to;
}

bool Build_Lane_Steps(Land const & land, Place start, Place end, std::vector<Place> const & bends, std::vector<int> & out_steps)
{
	out_steps.clear();
	Place cur = start;
	for (Place const & b : bends) {
		if (!Append_Segment_Steps(land, cur, b, out_steps)) return false;
		cur = b;
	}
	if (!Append_Segment_Steps(land, cur, end, out_steps)) return false;
	if (out_steps.empty() || static_cast<int>(out_steps.size()) > MapLand::MAX_TUBE_STEPS) return false;

	// Verify steps walk strictly in-bounds and land exactly on `end`.
	Place check = start;
	for (int d : out_steps) {
		if (d < 0 || d > 7) return false;
		check = MapLand::Adjacent(check, d);
		if (!land.In_Bounds(check.X, check.Y)) return false;
	}
	return check == end;
}

// Non-crossing lane pairing between two mouths of equal lane count (matches RMGTunnels::Lane_Round).
int Pair_Lane(ExistingMouth const & a, ExistingMouth const & b, int lane)
{
	int const n = static_cast<int>(a.Lanes.size());
	if (n <= 1) return 0;
	bool const a_ew = RMGRoads::Is_Along_X(a.Side);
	bool const b_ew = RMGRoads::Is_Along_X(b.Side);
	if (a_ew == b_ew) {
		// Opposite parallel mouths pair 0->0, 1->1, 2->2; same-facing U-turn mouths reverse to avoid crossing.
		return (a.Side != b.Side) ? lane : (n - 1 - lane);
	}
	// Perpendicular corner mouths: match RMGTunnels::Lane_Round (rmgtunnels.h:168).
	int const ew_side = a_ew ? a.Side : b.Side;
	int const ns_side = a_ew ? b.Side : a.Side;
	return ((ew_side == RMGRoads::WEST) == (ns_side == RMGRoads::NORTH)) ? lane : (n - 1 - lane);
}

std::vector<Place> Walk_Tube_Cells(MapLand::Tube const & tube)
{
	std::vector<Place> out;
	out.reserve(tube.Steps.size() + 1);
	Place cur = tube.Enter;
	out.push_back(cur);
	for (int d : tube.Steps) {
		if (d < 0 || d > 7) break;
		cur = MapLand::Adjacent(cur, d);
		out.push_back(cur);
	}
	return out;
}

} // namespace

// -----------------------------------------------------------------------------
// Public API
// -----------------------------------------------------------------------------

std::vector<Choice> Tunnel_Choices(Book const & book)
{
	std::vector<Choice> out;
	std::vector<TunnelFamily> const families = Available_Families(book);
	// Tokyo's pictures of the stock mouths that face the viewer are closed walls.
	bool const tokyo = std::any_of(families.begin(), families.end(), [](TunnelFamily const & f) { return f.ChoiceId == TCHOICE_TOKYO_D_MAX; });
	for (TunnelFamily const & f : families) {
		if (tokyo && f.Class == MouthClass::STOCK) {
			continue;
		}
		int const card = book.Shape(f.FirstTile + TunnelSet::OPEN_EAST).Exists()
			? (f.FirstTile + TunnelSet::OPEN_EAST)
			: f.FirstTile;
		out.push_back(Choice{f.ChoiceId, f.Name, card, -1, f.Bed == TunnelSet::Bed::ROAD});
	}
	return out;
}

Plan Tunnel_Mouth(Land const & land, Book const & book, int choice, Place at, std::vector<Standing> const & standing)
{
	if (!land.In_Bounds(at.X, at.Y)) {
		return Fail_Plan("Stay inside the map.", {at});
	}

	StandingIndex const standing_idx(standing);
	std::vector<TunnelFamily> const families = Available_Families(book);
	TunnelFamily const * chosen = nullptr;
	for (TunnelFamily const & f : families) {
		if (f.ChoiceId == choice) {
			chosen = &f;
			break;
		}
	}
	if (!chosen) {
		return Fail_Plan("This theatre does not have that tunnel mouth.", {at});
	}

	int const center_along = chosen->Wide / 2;
	bool found = false;
	MouthCandidate best;
	std::string best_why;
	int best_why_rank = -1;

	auto rank_why = [](std::string const & w) -> int {
		if (w.find("in the way") != std::string::npos) return 6;
		if (w.find("water") != std::string::npos) return 5;
		if (w.find("Clear") != std::string::npos || w.find("blocked") != std::string::npos) return 4;
		if (w.find("level") != std::string::npos || w.find("flat") != std::string::npos || w.find("high ground") != std::string::npos) return 3;
		if (w.find("straight") != std::string::npos) return 2;
		return 1;
	};

	// Search all 4 cliff directions and small shifts near `at` (rim, foot, or approach click).
	static constexpr int SIDES_ORDER[4] = {RMGRoads::SOUTH, RMGRoads::EAST, RMGRoads::WEST, RMGRoads::NORTH};
	for (int side : SIDES_ORDER) {
		for (int d_out = -1; d_out <= 2; ++d_out) {
			for (int d_along = -1; d_along <= 1; ++d_along) {
				// Assume `at` sits at (out = d_out, along = center_along + d_along) relative to rim_corner.
				RMGRoads::Offset const off = RMGTunnels::Cell_Of(side, d_out, center_along + d_along);
				Place const rim_corner{at.X - off.X, at.Y - off.Y};
				int low = 0;
				std::string why;
				if (Check_Mouth_Spot(land, book, families, standing_idx, *chosen, side, rim_corner, low, why)) {
					// Prefer smallest shift from click; prefer front-facing clicks right on rim/foot.
					int const dist = std::abs(d_out) * 10 + std::abs(d_along) * 8;
					int const score = 1000 - dist;
					if (!found || score > best.Score) {
						found = true;
						best = MouthCandidate{side, rim_corner, low, score};
					}
				} else if (!why.empty()) {
					int const r = rank_why(why);
					if (r > best_why_rank) {
						best_why_rank = r;
						best_why = why;
					}
				}
			}
		}
	}

	if (!found) {
		// Check if there is a cliff of the other drop height (2 vs 4) right at `at` for a helpful message.
		int const want_drop = chosen->Drop;
		int const other_drop = (want_drop == 4) ? 2 : 4;
		bool saw_other_drop = false;
		bool saw_any_drop = false;
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				MapLand::Cell const * c0 = land.Get(at.X + dx, at.Y + dy);
				if (!c0) continue;
				for (int dir = 0; dir < 8; dir += 2) {
					Place const nb = MapLand::Adjacent({at.X + dx, at.Y + dy}, dir);
					MapLand::Cell const * c1 = land.Get(nb.X, nb.Y);
					if (!c1) continue;
					int const dh = std::abs(c0->Height - c1->Height);
					if (dh == want_drop) saw_any_drop = true;
					if (dh == other_drop) saw_other_drop = true;
				}
			}
		}
		if (!saw_any_drop && saw_other_drop) {
			return Fail_Plan(want_drop == 4
				? "This tunnel needs a full cliff, four levels high."
				: "This tunnel needs a half cliff, two levels high.", {at});
		}
		if (!saw_any_drop) {
			return Fail_Plan("Click a straight cliff face to place a tunnel mouth.", {at});
		}
		return Fail_Plan(best_why.empty() ? "The cliff face does not fit a tunnel mouth here." : best_why, {at});
	}

	Patch patch(land);
	Plan plan;
	Stamp_Mouth(patch, book, *chosen, best.Side, best.RimCorner, best.Low, plan.Shown);
	patch.Finalize(plan);
	if (!standing_idx.Empty()) {
		for (MapLand::CellEdit const & e : plan.Cells.Edits) {
			if (char const * const st = standing_idx.At(e.X, e.Y)) {
				return Fail_Plan(st, plan.Shown);
			}
		}
	}
	return plan;
}

Plan Tunnel(Land const & land, Book const & book, std::vector<Place> const & way, bool one_way, std::vector<Standing> const & standing)
{
	if (way.size() < 2) {
		return Fail_Plan("Click an entrance mouth and an exit mouth.", way);
	}
	for (Place const & p : way) {
		if (!land.In_Bounds(p.X, p.Y)) {
			return Fail_Plan("Stay inside the map.", way);
		}
	}

	StandingIndex const standing_idx(standing);
	std::vector<TunnelFamily> const families = Available_Families(book);
	ExistingMouth mouth_a, mouth_b;
	if (!Mouth_At(land, book, families, way.front(), mouth_a)) {
		return Fail_Plan("Start the tunnel on a tunnel mouth.", way);
	}
	if (!Mouth_At(land, book, families, way.back(), mouth_b)) {
		return Fail_Plan("End the tunnel on another tunnel mouth.", way);
	}
	if (mouth_a.Origin == mouth_b.Origin && mouth_a.Tile == mouth_b.Tile) {
		return Fail_Plan("Choose two different tunnel mouths.", way);
	}
	if (!standing_idx.Empty()) {
		for (Place const & p : mouth_a.Lanes) {
			if (char const * const st = standing_idx.At(p.X, p.Y)) return Fail_Plan(st, mouth_a.Lanes);
		}
		for (Place const & p : mouth_b.Lanes) {
			if (char const * const st = standing_idx.At(p.X, p.Y)) return Fail_Plan(st, mouth_b.Lanes);
		}
	}
	// Stock 3-lane mouths all pass ground vehicles (and stock missions like nod8a mix DirtTunnel and DirtTrackTunnel);
	// pure narrow road vs rail sets must match bed.
	bool const both_stock = (mouth_a.Class == MouthClass::STOCK && mouth_b.Class == MouthClass::STOCK);
	if (!both_stock && mouth_a.Bed != TunnelSet::Bed::NONE && mouth_b.Bed != TunnelSet::Bed::NONE && mouth_a.Bed != mouth_b.Bed) {
		return Fail_Plan("Connect road mouths to road mouths, and rail mouths to rail mouths.", way);
	}
	if (mouth_a.Lanes.size() != mouth_b.Lanes.size()) {
		return Fail_Plan("Both tunnel mouths must have the same number of lanes.", way);
	}

	int const lane_count = static_cast<int>(mouth_a.Lanes.size());
	int const mid_lane = lane_count / 2;
	std::vector<Place> raw_bends;
	for (std::size_t i = 1; i + 1 < way.size(); ++i) {
		if (!raw_bends.empty() && raw_bends.back() == way[i]) continue;
		raw_bends.push_back(way[i]);
	}

	Plan plan;
	for (int lane = 0; lane < lane_count; ++lane) {
		int const out_lane = Pair_Lane(mouth_a, mouth_b, lane);
		Place const start = mouth_a.Lanes[static_cast<std::size_t>(lane)];
		Place const end = mouth_b.Lanes[static_cast<std::size_t>(out_lane)];

		// Offset intermediate bends parallel to the lane so multi-lane bends stay tidy, falling back to raw bends if tight.
		int const delta = lane - mid_lane;
		std::vector<Place> lane_bends;
		lane_bends.reserve(raw_bends.size());
		for (std::size_t bi = 0; bi < raw_bends.size(); ++bi) {
			Place const prev = (bi == 0) ? start : raw_bends[bi - 1];
			Place const next = (bi + 1 < raw_bends.size()) ? raw_bends[bi + 1] : end;
			bool const mostly_x = std::abs(next.X - prev.X) >= std::abs(next.Y - prev.Y);
			Place shifted = mostly_x ? Place{raw_bends[bi].X, raw_bends[bi].Y + delta} : Place{raw_bends[bi].X + delta, raw_bends[bi].Y};
			if (!land.In_Bounds(shifted.X, shifted.Y)) shifted = raw_bends[bi];
			lane_bends.push_back(shifted);
		}

		std::vector<int> steps;
		if (!Build_Lane_Steps(land, start, end, lane_bends, steps)) {
			if (!Build_Lane_Steps(land, start, end, raw_bends, steps)) {
				return Fail_Plan("This tunnel is too long (at most 99 steps).", way);
			}
		}

		MapLand::Tube fwd;
		fwd.Enter = start;
		fwd.EnterDir = mouth_a.EnterDir;
		fwd.Exit = end;
		fwd.Steps = steps;
		if (!land.Tube_Fits(fwd)) {
			return Fail_Plan("This tunnel path leaves the map.", way);
		}
		plan.NewTubes.push_back(fwd);

		for (Place const & cell : Walk_Tube_Cells(fwd)) {
			Add_Unique_Place(plan.Shown, cell);
		}

		if (!one_way) {
			MapLand::Tube rev;
			rev.Enter = end;
			rev.EnterDir = mouth_b.EnterDir;
			rev.Exit = start;
			rev.Steps.resize(steps.size());
			for (std::size_t i = 0; i < steps.size(); ++i) {
				rev.Steps[i] = (steps[steps.size() - 1 - i] + 4) & 7;
			}
			if (!land.Tube_Fits(rev)) {
				return Fail_Plan("This tunnel path leaves the map.", way);
			}
			plan.NewTubes.push_back(rev);
		}
	}

	// Replace any existing tubes starting at the same entrance cells so no duplicate Enter orphans remain.
	auto const & existing = land.Tubes();
	for (std::size_t i = 0; i < existing.size(); ++i) {
		for (MapLand::Tube const & nt : plan.NewTubes) {
			if (existing[i].Enter == nt.Enter) {
				plan.GoneTubes.push_back(static_cast<int>(i));
				break;
			}
		}
	}
	return plan;
}

Plan Clear_Tunnel(Land const & land, Book const & book, Place at, std::vector<Standing> const & standing)
{
	(void)standing;
	if (!land.In_Bounds(at.X, at.Y)) {
		return Fail_Plan("Stay inside the map.", {at});
	}

	auto const & tubes = land.Tubes();
	if (tubes.empty()) {
		return Fail_Plan("There is no tunnel connection here.", {at});
	}

	std::vector<TunnelFamily> const families = Available_Families(book);
	std::vector<int> seed_indices;

	// 1. Check if `at` is on a tunnel mouth: gather all tubes entering or exiting any lane of this mouth.
	ExistingMouth clicked_mouth;
	if (Mouth_At(land, book, families, at, clicked_mouth)) {
		for (std::size_t i = 0; i < tubes.size(); ++i) {
			if (Mouth_Contains_Lane(clicked_mouth, tubes[i].Enter) || Mouth_Contains_Lane(clicked_mouth, tubes[i].Exit)) {
				seed_indices.push_back(static_cast<int>(i));
			}
		}
	}

	// 2. Otherwise check if `at` lies on the underground path of any tube.
	if (seed_indices.empty()) {
		for (std::size_t i = 0; i < tubes.size(); ++i) {
			for (Place const & p : Walk_Tube_Cells(tubes[i])) {
				if (p == at) {
					seed_indices.push_back(static_cast<int>(i));
					break;
				}
			}
		}
	}

	if (seed_indices.empty()) {
		return Fail_Plan("There is no tunnel connection here.", {at});
	}

	// Expand to all lanes & both directions connecting the same pair(s) of mouths.
	std::vector<ExistingMouth> mouths;
	auto add_mouth_at = [&](Place p) {
		ExistingMouth m;
		if (!Mouth_At(land, book, families, p, m)) return;
		for (ExistingMouth const & ex : mouths) {
			if (ex.Origin == m.Origin && ex.Tile == m.Tile) return;
		}
		mouths.push_back(std::move(m));
	};
	for (int idx : seed_indices) {
		add_mouth_at(tubes[static_cast<std::size_t>(idx)].Enter);
		add_mouth_at(tubes[static_cast<std::size_t>(idx)].Exit);
	}

	auto in_any_mouth = [&](Place p) -> bool {
		for (ExistingMouth const & m : mouths) {
			if (Mouth_Contains_Lane(m, p)) return true;
		}
		return false;
	};

	Plan plan;
	for (std::size_t i = 0; i < tubes.size(); ++i) {
		bool match = (std::find(seed_indices.begin(), seed_indices.end(), static_cast<int>(i)) != seed_indices.end());
		if (!match && !mouths.empty()) {
			match = in_any_mouth(tubes[i].Enter) && in_any_mouth(tubes[i].Exit);
		}
		if (match) {
			plan.GoneTubes.push_back(static_cast<int>(i));
			for (Place const & cell : Walk_Tube_Cells(tubes[i])) {
				Add_Unique_Place(plan.Shown, cell);
			}
		}
	}

	if (plan.GoneTubes.empty()) {
		return Fail_Plan("There is no tunnel connection here.", {at});
	}
	return plan;
}

}
