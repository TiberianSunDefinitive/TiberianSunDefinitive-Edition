/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Two-phase static continuous railway corridor pass for the random map generator
// (Pacific Northwest and Winter [Taiga/Tundra], Medium+ maps, Definitive Mended non-WDT).
//
// Phase A (RMG_Plan_Rail_Corridor): runs before country roads and lonely houses, plans a
// continuous border-to-border mainline or closed symmetric loop without placing track overlays
// yet, and exposes soft avoidance queries (RMG_Is_Planned_Rail, RMG_Can_Road_Cross_Rail).
//
// Phase B (RMG_Lay_Rails): runs after country roads and road tunnels and before hills, creeks,
// roadside props, and slopes. Re-validates every cell against the live map (re-planning once
// if needed, or aborting cleanly leaving zero partial track) and stamps MonorailSlopes,
// NarrowHigh rail truss bridges, TrainBridgeSet water bridges, PNW Sets 117/118 rail tunnels,
// and TRACKS01..12 overlays.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "isotype.h"
#include "narrowhigh.h"
#include "overlay.h"
#include "overtype.h"
#include "random.h"
#include "rmgplace.h"
#include "rmgrails.h"
#include "rmgroadlay.h"
#include "rmgroads.h"
#include "rmgsize.h"
#include "rmgsymmetry.h"
#include "rmgtravel.h"
#include "rmgtunnels.h"
#include "scenario.h"
#include "session.h"
#include "smudge.hh"
#include "terrain.h"
#include "terrtype.h"
#include "tube.h"
#include "tunnelset.h"
#include "wallsight.h"

#include "overlay.hh"
#include "ramp.hh"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <deque>
#include <vector>


namespace {

using namespace RMGPlace;
using namespace RMGRails;

constexpr unsigned char MASK_STRAIGHT_EW = 1u << 0;
constexpr unsigned char MASK_STRAIGHT_NS = 1u << 1;
constexpr unsigned char MASK_RESERVED    = 1u << 2;
constexpr unsigned char MASK_BESIDE      = 1u << 3;		// Its right of way, which roads may cross and nothing may be built on.
constexpr int RIGHT_OF_WAY = 2;

// Straight single-cell plain cliff pieces by the side they fall toward (matching rmgtunnels.cpp).
constexpr int CLIFF_SINGLES[RMGRoads::SIDES] = { 25, 17, 7, 37 };

// Planned state kept between Phase A and Phase B; cleared on Cleanup, retry, and after Phase B.
PlanResult PlannedPlan;
std::vector<unsigned char> PlannedMask;
bool PlannedActive = false;
std::vector<Cell> HeldGround;		// Kept off by RMG_Hold_Rail_Ground.

Random2Class Stream;

int Roll(int lo, int hi)
{
	return(Stream(lo, hi));
}

template <typename T>
void Shuffle_Vec(std::vector<T> & vec)
{
	for (int i = (int)vec.size() - 1; i > 0; i--) {
		int const j = Roll(0, i);
		std::swap(vec[(std::size_t)i], vec[(std::size_t)j]);
	}
}

bool Is_Rail_Tunnel_Set_Loaded(int further);


bool Is_Rail_Eligible(void)
{
	if (!Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		return(false);
	}
	if (Scen == NULL || (Scen->Theater != THEATER_PACIFICNW && Scen->Theater != THEATER_SNOW && Scen->Theater != THEATER_TOKYO && Scen->Theater != THEATER_BADLANDS)) {
		return(false);
	}
	if (Scen->Theater == THEATER_BADLANDS && !Is_Rail_Tunnel_Set_Loaded(HalfCliff::FURTHER_STONE_RAIL_TUNNELS)) {
		return false;
	}
	int const w_step = RMGSize::Clamp_Step(RandomMapGen.SeedData.Width, MAPSIZE_OFFERED);
	int const h_step = RMGSize::Clamp_Step(RandomMapGen.SeedData.Height, MAPSIZE_OFFERED);
	if (!Is_Large_Enough(w_step, h_step, RandomMapGen.LocalWidth, RandomMapGen.LocalHeight)) {
		return(false);
	}
	if (OverlayTypes.Count() <= OVERLAY_TRAIN_12) {
		return(false);
	}
	return(true);
}

int Edge_Of_Cliff(CellClass const & ground)
{
	constexpr struct { int First; int Side; } STRAIGHTS[RMGRoads::SIDES] = {
		{ 4, RMGRoads::SOUTH }, { 14, RMGRoads::EAST }, { 22, RMGRoads::NORTH }, { 34, RMGRoads::WEST }
	};
	if (IsometricTileTypeClass::CliffSet == ISOTILE_INVALID) {
		return(RMGRoads::NO_SIDE);
	}
	int const piece = (int)ground.ITType - (int)IsometricTileTypeClass::CliffSet;
	for (auto const & s : STRAIGHTS) {
		if (piece >= s.First && piece < s.First + RMGRoads::SIDES) {
			return(s.Side);
		}
	}
	return(RMGRoads::NO_SIDE);
}

bool Is_Bare_Cell(CellClass const & ground)
{
	return(ground.Overlay == OVERLAY_NONE && ground.Smudge == SMUDGE_NONE && ground.Cell_Occupier() == NULL
		&& !ground.IsUnderBridge && !ground.IsBridgeDeck && !ground.WasUnderBridge);
}

bool Is_Farm_Or_Harbor(Cell const & cell)
{
	if (!My_In_Radar(cell)) {
		return(false);
	}
	if (RMG_Is_On_Farm(cell) || RMG_Is_On_Airport(cell)) {
		return(true);
	}
	int const fset = IsometricTileTypeClass::Further_Set(Map[cell].ITType);
	return(fset == HalfCliff::FURTHER_QUAYS || fset == HalfCliff::FURTHER_WHARVES
		|| fset == HalfCliff::FURTHER_FLOATS || fset == HalfCliff::FURTHER_BREAKWATERS
		|| HalfCliff::Is_Farm_Ground(fset) || HalfCliff::Is_Airport_Ground(fset));
}

// The lakes and rivers of the winter maps are ice tiles, which Is_Tile_With_Water does not count. To a railway they are water.
bool Is_Wet(CellClass const & cell)
{
	return(cell.Is_Tile_With_Water() || cell.Land_Type() == LAND_WATER || cell.Land_Type() == LAND_ICE
		|| Is_In_Tiles(cell, IsometricTileTypeClass::Ice1Set, ICE1_COUNT)
		|| Is_In_Tiles(cell, IsometricTileTypeClass::Ice2Set, ICE2_COUNT)
		|| Is_In_Tiles(cell, IsometricTileTypeClass::Ice3Set, ICE3_COUNT)
		|| Is_In_Tiles(cell, IsometricTileTypeClass::IceShoreSet, ICE_SHORE_COUNT));
}

bool Rail_Tiles_Present(int first, int count)
{
	if (first < 0 || first + count > IsometricTileTypes.Count()) return false;
	for (int i = first; i < first + count; ++i) {
		if (!IsometricTileTypes[i] || !IsometricTileTypes[i]->Load_Tile_Image()) return false;
	}
	return true;
}


bool Has_Monorail_Slopes(void)
{
	return(IsometricTileTypeClass::MonorailSlopes != ISOTILE_INVALID
		&& (int)IsometricTileTypeClass::MonorailSlopes + 4 <= IsometricTileTypes.Count()
		&& (Scen->Theater != THEATER_BADLANDS || Rail_Tiles_Present(IsometricTileTypeClass::MonorailSlopes, 4)));
}

bool Has_Narrow_Rail_Truss(void)
{
	return(IsometricTileTypeClass::NarrowBridgeSet != ISOTILE_INVALID
		&& (int)IsometricTileTypeClass::NarrowBridgeSet + NarrowHigh::SET_COUNT <= IsometricTileTypes.Count()
		&& OverlayTypes.Count() > OVERLAY_HIGHBRIDGE_TRUSS_NS
		&& (Scen->Theater != THEATER_BADLANDS || Rail_Tiles_Present(IsometricTileTypeClass::NarrowBridgeSet
			+ NarrowHigh::SET_COUNT - NarrowHigh::RAIL_TILES, NarrowHigh::RAIL_TILES)));
}

bool Has_Train_Bridge_Set(void)
{
	return(Scen->Theater != THEATER_BADLANDS && IsometricTileTypeClass::TrainBridgeSet != ISOTILE_INVALID
		&& (int)IsometricTileTypeClass::TrainBridgeSet + TRAIN_BRIDGE_COUNT <= IsometricTileTypes.Count()
		&& OverlayTypes.Count() > OVERLAY_RAIL_BRIDGE2);
}

bool Is_Rail_Tunnel_Set_Loaded(int further)
{
	if (Scen == NULL || (Scen->Theater != THEATER_PACIFICNW && Scen->Theater != THEATER_TOKYO && Scen->Theater != THEATER_BADLANDS)) {
		return(false);
	}
	if (IsometricTileTypeClass::FurtherSetCounts[further] < TunnelSet::FLOORS) {
		return(false);
	}
	TunnelSet::Shape const shape = TunnelSet::Shape_Of_Further(further);
	for (int side = 0; side < RMGRoads::SIDES; side++) {
		RMGRoads::Size const size = RMGTunnels::Block_Of(shape, side).Is;
		int const tile_id = HalfCliff::FURTHER_SETS[further].FirstTile + RMGTunnels::Floor_Of(side);
		if (tile_id < 0 || tile_id >= IsometricTileTypes.Count()) {
			return(false);
		}
		IsometricTileTypeClass * type = IsometricTileTypes[tile_id];
		if (type == NULL || !type->Load_Tile_Image() || type->Width != size.Width || type->Height != size.Height) {
			return(false);
		}
	}
	return(true);
}

// Verifies that removing this 1-level cardinal ramp (and its symmetric copies) does not sever
// ground connectivity between its low and high sides (i.e. it is NOT the sole ground ramp).
bool Has_Alternate_Ramp_Route(Cell const & ramp_cell, std::vector<RMGTravel::Footing> const & footing)
{
	CellClass const & cell = Map[ramp_cell];
	if (cell.Ramp < RAMP_WEST || cell.Ramp > RAMP_SOUTH) {
		return(false);
	}

	// Direction from low side to high side: RAMP_WEST->E, RAMP_NORTH->S, RAMP_EAST->W, RAMP_SOUTH->N.
	constexpr FacingType CLIMB_FACING[5] = { FACING_NONE, FACING_E, FACING_S, FACING_W, FACING_N };
	FacingType const climb = CLIMB_FACING[cell.Ramp];
	FacingType const descend = (FacingType)(((int)climb + 4) % 8);
	FacingType const side_a = (FacingType)(((int)climb + 2) % 8);
	FacingType const side_b = (FacingType)(((int)climb + 6) % 8);

	// Fast path: if an immediately adjacent cell beside the ramp has the exact same open ramp,
	// ground units can still use the neighboring ramp cell.
	for (FacingType const side : { side_a, side_b }) {
		Cell const adj = Adjacent_Cell(ramp_cell, side);
		if (My_In_Radar(adj) && Map.In_Local_Radar(adj)) {
			CellClass const & other = Map[adj];
			if (other.Ramp == cell.Ramp && other.Height == cell.Height && footing[(std::size_t)Index(adj)].IsOpen) {
				return(true);
			}
		}
	}

	Cell const low_cell = Adjacent_Cell(ramp_cell, descend);
	Cell const high_cell = Adjacent_Cell(ramp_cell, climb);
	if (!My_In_Radar(low_cell) || !My_In_Radar(high_cell)) {
		return(false);
	}
	if (!footing[(std::size_t)Index(low_cell)].IsOpen || !footing[(std::size_t)Index(high_cell)].IsOpen) {
		return(false);
	}

	// Collect all symmetric copies of ramp_cell as forbidden cells.
	int const copies = RMGSymmetry::Copy_Count(Symmetry());
	Cell blocked[4];
	for (int c = 0; c < copies; c++) {
		blocked[c] = Copy_Of(ramp_cell, 1, 1, c);
	}
	auto is_blocked = [&](Cell const & p) {
		for (int c = 0; c < copies; c++) {
			if (p == blocked[c]) return(true);
		}
		return(false);
	};

	// Bounded BFS from low_cell to high_cell avoiding the ramp (and its copies).
	constexpr int BFS_LIMIT = 4096;
	std::vector<unsigned char> visited(footing.size(), 0);
	std::deque<Cell> queue;
	queue.push_back(low_cell);
	visited[(std::size_t)Index(low_cell)] = 1;
	int visited_count = 0;

	while (!queue.empty() && visited_count < BFS_LIMIT) {
		Cell const cur = queue.front();
		queue.pop_front();
		visited_count++;
		if (cur == high_cell) {
			return(true);
		}
		RMGTravel::Footing const & from = footing[(std::size_t)Index(cur)];
		for (int dir = 0; dir < FACING_COUNT; dir++) {
			Cell const next = Adjacent_Cell(cur, (FacingType)dir);
			if (!My_In_Radar(next) || !Map.In_Local_Radar(next) || is_blocked(next)) {
				continue;
			}
			int const nidx = Index(next);
			if (visited[(std::size_t)nidx] != 0) {
				continue;
			}
			if (!RMGTravel::Is_Step(from, footing[(std::size_t)nidx])) {
				continue;
			}
			visited[(std::size_t)nidx] = 1;
			queue.push_back(next);
		}
	}
	return(false);
}

bool Is_Non_Tiberium_Tree_Only(CellClass const & cell)
{
	for (ObjectClass const * obj = cell.Cell_Occupier(); obj != NULL; obj = obj->Next) {
		if (obj->RTTI != RTTI_TERRAIN) {
			return(false);
		}
		TerrainClass const * t = (TerrainClass const *)obj;
		if (t->Class == NULL || t->Class->IsTiberiumSpawn || RMG_Is_Roadside(t->Class)) {
			return(false);
		}
		Cell const * occ = t->Class->Occupy_List();
		if (occ != NULL && occ[0] != REFRESH_EOL && (occ[0] != Cell(0, 0) || occ[1] != REFRESH_EOL)) {
			return(false);
		}
	}
	return(true);
}

bool Is_Straight_Crossing_Road(Cell const & cell, bool & out_ew, bool & out_ns)
{
	out_ew = false;
	out_ns = false;
	CellClass const & c = Map[cell];
	if (c.Ramp != RAMP_NONE || c.Overlay != OVERLAY_NONE || c.IsUnderBridge || c.IsBridgeDeck || c.WasUnderBridge) {
		return(false);
	}
	if (c.Land_Type() != LAND_ROAD || (RMG_Is_In_Town(cell) && !RMG_Is_Planned_Rail(cell)) || Is_Farm_Or_Harbor(cell)) {
		return(false);
	}
	if (c.Is_Tile_Pavement() || c.Is_Tile_Misc_Pavement() || c.Is_Tile_Paved_Road_End() || c.Is_Tile_Paved_Road_Slope()) {
		return(false);
	}
	int const fset = IsometricTileTypeClass::Further_Set(c.ITType);
	if (fset == HalfCliff::FURTHER_SEA_WALLS || fset == HalfCliff::FURTHER_SEA_PATHS || fset == HalfCliff::FURTHER_SMALL_BRIDGES) {
		return(false);
	}
	RMGRoads::Road road;
	if (RMGRoads::Find_Road(cell, road)) {
		if (road.IsSlope) {
			return(false);
		}
		unsigned const ew_mask = RMGRoads::Bit(RMGRoads::EAST) | RMGRoads::Bit(RMGRoads::WEST);
		unsigned const ns_mask = RMGRoads::Bit(RMGRoads::NORTH) | RMGRoads::Bit(RMGRoads::SOUTH);
		if (road.Open == ew_mask) {
			out_ew = true;
			return(true);
		}
		if (road.Open == ns_mask) {
			out_ns = true;
			return(true);
		}
		return(false);
	}
	auto is_road_at = [&](int dx, int dy) {
		Cell const p(cell.X + dx, cell.Y + dy);
		return(My_In_Radar(p) && Map[p].Land_Type() == LAND_ROAD && !Map[p].Is_Tile_Pavement() && Map[p].Height == c.Height);
	};
	bool const has_e = is_road_at(1, 0);
	bool const has_w = is_road_at(-1, 0);
	bool const has_n = is_road_at(0, -1);
	bool const has_s = is_road_at(0, 1);

	// Pure straight EW road (no N/S branches) or pure straight NS road (no E/W branches).
	if (has_e && has_w && !has_n && !has_s) {
		out_ew = true;
		return(true);
	}
	if (has_n && has_s && !has_e && !has_w) {
		out_ns = true;
		return(true);
	}
	return(false);
}

bool Is_Open_For_Rail_Bridge(Cell const & c, int height, bool allow_water, std::vector<Cell> const & starts, bool span = false)
{
	if (!My_In_Radar(c) || !Map.In_Local_Radar(c)) {
		return(false);
	}
	if (Nearest(c, starts) < START_CLEARANCE) {
		return(false);
	}
	CellClass const & cell = Map[c];
	if (cell.Height != height || cell.Ramp != RAMP_NONE || cell.Overlay != OVERLAY_NONE
		|| cell.Cell_Occupier() != NULL || cell.Is_Tile_High_Bridge() || cell.IsUnderBridge
		|| cell.IsBridgeDeck || cell.WasUnderBridge || RMG_Is_In_Town(c) || Is_Farm_Or_Harbor(c)) {
		return(false);
	}
	if (span && Scen->Theater == THEATER_BADLANDS && cell.Is_Tile_Dry_River()) return cell.Land_Type() != LAND_ROCK;
	if (!allow_water && (cell.Is_Tile_With_Water() || !cell.Is_Tile_Clear())) {
		return(false);
	}
	if (allow_water && !Is_Wet(cell) && !cell.Is_Tile_Clear()) {
		return(false);
	}
	return(true);
}

Cell Find_Truss_Hut_Cell(Cell const & at, bool is_ew, int gap, int bank, std::vector<Cell> const & starts)
{
	auto spot = [&](int along, int row) { return(is_ew ? at + Cell(along, row) : at + Cell(row, along)); };
	int const last = gap + 1;
	for (int far_end = 0; far_end < 2; far_end++) {
		int const anchor = far_end ? last : 0;
		int const back = far_end ? 1 : -1;
		for (int out = 1; out <= 2; out++) {
			for (int step = 1; step <= 3; step++) {
				for (int side = 0; side < 2; side++) {
					Cell const c = spot(anchor + step * back, side == 0 ? 2 + out : -out);
					if (Is_Open_For_Rail_Bridge(c, bank, false, starts) && MapRegionClass::CellData::Is_Not_Inviolate(c)) {
						return(c);
					}
				}
			}
		}
	}
	return(CELL_NONE);
}

Cell Find_Train_Bridge_Hut_Cell(Cell const & origin, bool is_ew, int gap, int bank, std::vector<Cell> const & starts)
{
	// origin is west (EW) or north (NS) anchor on the track centerline (row 2 of the 5-row bridge).
	// Can_Repair_Bridge scans [-2..2] around the hut for TrainBridgeSet tiles (which cover rows -2..+2).
	auto spot = [&](int along, int off) { return(is_ew ? origin + Cell(along, off) : origin + Cell(off, along)); };
	int const last = gap + 1;
	for (int far_end = 0; far_end < 2; far_end++) {
		int const anchor = far_end ? last : 0;
		int const back = far_end ? 1 : -1;
		for (int side = -1; side <= 1; side += 2) {
			for (int step = 0; step <= 2; step++) {
				Cell const c = spot(anchor + step * back, side * 3);
				if (Is_Open_For_Rail_Bridge(c, bank, false, starts) && MapRegionClass::CellData::Is_Not_Inviolate(c)) {
					return(c);
				}
			}
		}
	}
	return(CELL_NONE);
}

void Register_Jump_Pair(Grid & grid, ObstacleJump const & fwd)
{
	grid.Jumps.push_back(fwd);
	ObstacleJump rev = fwd;
	std::swap(rev.Entry, rev.Exit);
	rev.Heading = Opposite(fwd.Heading);
	if (rev.Kind == JumpKind::RAIL_TUNNEL) {
		std::swap(rev.Origin, rev.FarOrigin);
	}
	grid.Jumps.push_back(rev);
}

void Find_Truss_Bridge_Jumps(Grid & grid, std::vector<Cell> const & starts)
{
	if (!Has_Narrow_Rail_Truss()) {
		return;
	}
	int const side = grid.Width;
	for (int y = 4; y < side - 4; y++) {
		for (int x = 4; x < side - 4; x++) {
			Cell const at(x, y);
			if (!My_In_Radar(at) || !Map.In_Local_Radar(at)) {
				continue;
			}
			for (int axis = 0; axis < 2; axis++) {
				bool const is_ew = (axis == 0);
				auto spot = [&](int along, int row) { return(is_ew ? at + Cell(along, row) : at + Cell(row, along)); };
				Cell const deck0 = spot(0, 1);
				if (!My_In_Radar(deck0) || Map[deck0].Height < 4) {
					continue;
				}
				int const bank = Map[deck0].Height;
				Cell const drop = spot(1, 1);
				if (!My_In_Radar(drop) || Map[drop].Height != bank - 4 || Map[drop].Is_Tile_With_Water()) {
					continue;
				}
				int gap = 1;
				while (gap <= TRUSS_BRIDGE_MAX && My_In_Radar(spot(gap + 1, 1))
					&& Map[spot(gap + 1, 1)].Height == bank - 4 && !Map[spot(gap + 1, 1)].Is_Tile_With_Water()) {
					gap++;
				}
				if (gap < TRUSS_BRIDGE_MIN || gap > TRUSS_BRIDGE_MAX) {
					continue;
				}
				int const last = gap + 1;
				// Validate full 3-row footprint (-1..last+1) and 2-cell bank approaches (-3..-2, last+2..last+3).
				bool ok = true;
				for (int row = 0; row < 3 && ok; row++) {
					for (int along = -1; along <= last + 1 && ok; along++) {
						bool const solid = (along <= 0 || along >= last);
						ok = Is_Open_For_Rail_Bridge(spot(along, row), solid ? bank : bank - 4, false, starts, !solid);
					}
				}
				for (int step = 2; step <= 3 && ok; step++) {
					ok = Is_Open_For_Rail_Bridge(spot(-step, 1), bank, false, starts)
						&& Is_Open_For_Rail_Bridge(spot(last + step, 1), bank, false, starts);
				}
				if (!ok) {
					continue;
				}

				// Place piers every <= TRUSS_SPAN_MAX cells on dry open floor.
				std::array<int, 8> piers = {};
				int pier_count = 0;
				int from = 0;
				while (last - from - 1 > TRUSS_SPAN_MAX && ok) {
					int const left = last - from;
					int const spans = (left + TRUSS_SPAN_MAX) / (TRUSS_SPAN_MAX + 1);
					int const want = from + left / spans;
					int found = -1;
					for (int off = 0; off <= 2 && found < 0; off++) {
						for (int dir = -1; dir <= 1; dir += 2) {
							int const p = want + off * dir;
							if (p - from < 3 || p - from - 1 > TRUSS_SPAN_MAX || last - p < 3) {
								continue;
							}
							bool pier_ok = true;
							for (int row = 0; row < 3 && pier_ok; row++) {
								pier_ok = Is_Open_For_Rail_Bridge(spot(p, row), bank - 4, false, starts)
									&& Is_Open_For_Rail_Bridge(spot(p + 1, row), bank - 4, false, starts);
							}
							if (pier_ok) {
								found = p;
								break;
							}
						}
					}
					if (found < 0 || pier_count >= 8) {
						ok = false;
						break;
					}
					piers[(std::size_t)pier_count++] = found;
					from = found;
				}
				if (!ok || Find_Truss_Hut_Cell(at, is_ew, gap, bank, starts) == CELL_NONE) {
					continue;
				}

				ObstacleJump jump;
				jump.Kind = JumpKind::TRUSS_BRIDGE;
				jump.Entry = Point{ spot(-2, 1).X, spot(-2, 1).Y };
				jump.Exit = Point{ spot(last + 2, 1).X, spot(last + 2, 1).Y };
				jump.Heading = is_ew ? 2 : 4;
				jump.BankHeight = bank;
				jump.Span = gap;
				jump.Cost = 10 * (gap + 4) + 35;
				jump.Origin = Point{ at.X, at.Y };
				jump.Piers = piers;
				jump.PierCount = pier_count;
				Register_Jump_Pair(grid, jump);
			}
		}
	}
}

void Find_Water_Bridge_Jumps(Grid & grid, std::vector<Cell> const & starts)
{
	if (!Has_Train_Bridge_Set()) {
		return;
	}
	int const side = grid.Width;
	for (int y = 5; y < side - 5; y++) {
		for (int x = 5; x < side - 5; x++) {
			Cell const origin(x, y);
			if (!My_In_Radar(origin) || !Map.In_Local_Radar(origin) || Map[origin].Height < 4) {
				continue;
			}
			int const bank = Map[origin].Height;
			for (int axis = 0; axis < 2; axis++) {
				bool const is_ew = (axis == 0);
				auto spot = [&](int along, int off) { return(is_ew ? origin + Cell(along, off) : origin + Cell(off, along)); };
				Cell const first_w = spot(1, 0);
				if (!My_In_Radar(first_w) || Map[first_w].Height != bank - 4 || !Is_Wet(Map[first_w])) {
					continue;
				}
				int gap = 1;
				int water_cells = 1;
				while (gap <= WATER_BRIDGE_MAX && My_In_Radar(spot(gap + 1, 0)) && Map[spot(gap + 1, 0)].Height == bank - 4) {
					if (Is_Wet(Map[spot(gap + 1, 0)])) {
						water_cells++;
					}
					gap++;
				}
				if (gap < WATER_BRIDGE_MIN || gap > WATER_BRIDGE_MAX || water_cells < WATER_BRIDGE_MIN) {
					continue;
				}
				int const last = gap + 1;
				bool ok = true;
				// Validate 5-row footprint (-2..+2 across centerline) for bank ends and water span.
				for (int off = -2; off <= 2 && ok; off++) {
					for (int along = -1; along <= last + 1 && ok; along++) {
						bool const solid = (along <= 0 || along >= last);
						ok = Is_Open_For_Rail_Bridge(spot(along, off), solid ? bank : bank - 4, !solid, starts);
					}
				}
				for (int step = 2; step <= 3 && ok; step++) {
					ok = Is_Open_For_Rail_Bridge(spot(-step, 0), bank, false, starts)
						&& Is_Open_For_Rail_Bridge(spot(last + step, 0), bank, false, starts);
				}
				if (!ok || Find_Train_Bridge_Hut_Cell(origin, is_ew, gap, bank, starts) == CELL_NONE) {
					continue;
				}

				ObstacleJump jump;
				jump.Kind = JumpKind::WATER_BRIDGE;
				jump.Entry = Point{ spot(-2, 0).X, spot(-2, 0).Y };
				jump.Exit = Point{ spot(last + 2, 0).X, spot(last + 2, 0).Y };
				jump.Heading = is_ew ? 2 : 4;
				jump.BankHeight = bank;
				jump.Span = gap;
				jump.Cost = 10 * (gap + 4) + 30;
				jump.Origin = Point{ origin.X, origin.Y };
				Register_Jump_Pair(grid, jump);
			}
		}
	}
}

int Look_At_Rail_Tunnel_Mouth(RMGTunnels::Spot const & spot, std::vector<Cell> const & starts)
{
	TunnelSet::Shape const shape{ 1 };
	auto at = [&](int out, int along) {
		RMGRoads::Offset const off = RMGTunnels::Cell_Of(spot.Side, out, along);
		return(Cell(spot.X + off.X, spot.Y + off.Y));
	};
	Cell const rim = at(0, 0);
	if (!My_In_Radar(rim)) {
		return(-1);
	}
	int const low = Map[rim].Height - RMGTunnels::LEVELS;
	if (low < 0) {
		return(-1);
	}
	int const stone = (spot.Side == RMGRoads::EAST || spot.Side == RMGRoads::SOUTH) ? 1 : 0;
	for (int along = 0; along < shape.Wide(); along++) {
		for (int out = 0; out <= stone; out++) {
			Cell const cell = at(out, along);
			if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell) || Edge_Of_Cliff(Map[cell]) != spot.Side
				|| Map[cell].Height != (out == 0 ? low + RMGTunnels::LEVELS : low) || !Is_Bare_Cell(Map[cell])) {
				return(-1);
			}
		}
	}
	bool const is_in = TunnelSet::Shape::Is_Open_To_View(RMGTunnels::Floor_Of(spot.Side));
	for (int out = is_in ? -2 : -1; out < 0; out++) {
		for (int along = is_in ? -1 : 0; along < shape.Wide() + (is_in ? 1 : 0); along++) {
			Cell const cell = at(out, along);
			if (!My_In_Radar(cell) || (is_in ? Map[cell].Height != low + RMGTunnels::LEVELS : Map[cell].Height < low + RMGTunnels::LEVELS)) {
				return(-1);
			}
			if (is_in && out == -1 && shape.Is_Lane(along) && (!Map[cell].Is_Tile_Clear() || Map[cell].Ramp != RAMP_NONE || !Is_Bare_Cell(Map[cell]))) {
				return(-1);
			}
		}
	}
	for (int along = 0; along < shape.Wide(); along++) {
		for (int out = stone + 1; out < TunnelSet::OUTSIDE + RMGTunnels::CLEAR; out++) {
			Cell const cell = at(out, along);
			if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell)) {
				return(-1);
			}
			CellClass const & ground = Map[cell];
			if (!ground.Is_Tile_Clear() || ground.Ramp != RAMP_NONE || ground.Height != low || !Is_Bare_Cell(ground)
				|| RMG_Is_In_Town(cell) || Is_Farm_Or_Harbor(cell)) {
				return(-1);
			}
			if (out >= TunnelSet::OUTSIDE && shape.Is_Lane(along) && Is_Land_Closed(ground.Land_Type())) {
				return(-1);
			}
		}
	}
	return(Nearest(at(TunnelSet::OUTSIDE, 1), starts) >= START_CLEARANCE ? low : -1);
}

void Find_Rail_Tunnel_Jumps(Grid & grid, std::vector<Cell> const & starts, int tunnel_further)
{
	if (tunnel_further < 0) {
		return;
	}
	struct SeenMouth
	{
		RMGTunnels::Spot At;
		int Low;
	};
	std::vector<SeenMouth> mouths;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		int const side = Edge_Of_Cliff(*cptr);
		if (side == RMGRoads::NO_SIDE) {
			continue;
		}
		RMGTunnels::Spot const spot{ side, cptr->CellID.X, cptr->CellID.Y };
		int const low = Look_At_Rail_Tunnel_Mouth(spot, starts);
		if (low >= 0) {
			mouths.push_back({ spot, low });
		}
	}

	TunnelSet::Shape const shape{ 1 };
	for (SeenMouth const & first : mouths) {
		if (first.At.Side != RMGRoads::WEST && first.At.Side != RMGRoads::NORTH) {
			continue;
		}
		bool const is_x = (first.At.Side == RMGRoads::WEST);
		for (SeenMouth const & last : mouths) {
			if (last.Low != first.Low) {
				continue;
			}
			if (is_x ? (last.At.Side != RMGRoads::EAST || last.At.Y != first.At.Y)
				: (last.At.Side != RMGRoads::SOUTH || last.At.X != first.At.X)) {
				continue;
			}
			int const len = is_x ? (last.At.X - first.At.X) : (last.At.Y - first.At.Y);
			if (len < TUNNEL_MIN || len > TUNNEL_MAX) {
				continue;
			}
			// Verify solid hill over the entire tunnel body.
			bool hill_ok = true;
			for (int step = 1; step < len && hill_ok; step++) {
				for (int along = 0; along < shape.Wide() && hill_ok; along++) {
					Cell const over = is_x ? Cell(first.At.X + step - 1, first.At.Y + along)
						: Cell(first.At.X + along, first.At.Y + step - 1);
					hill_ok = My_In_Radar(over) && Map[over].Height >= first.Low + RMGTunnels::LEVELS && !Map[over].Is_Tile_With_Water();
				}
			}
			if (!hill_ok) {
				continue;
			}

			RMGRoads::Offset const ap0 = RMGTunnels::Approach(first.At.Side, 0);
			RMGRoads::Offset const ap1 = RMGTunnels::Approach(last.At.Side, 0);
			Cell const entry(first.At.X + ap0.X, first.At.Y + ap0.Y);
			Cell const exit(last.At.X + ap1.X, last.At.Y + ap1.Y);
			if (!grid.In_Bounds(entry.X, entry.Y) || !grid.In_Bounds(exit.X, exit.Y)) {
				continue;
			}

			ObstacleJump jump;
			jump.Kind = JumpKind::RAIL_TUNNEL;
			jump.Entry = Point{ entry.X, entry.Y };
			jump.Exit = Point{ exit.X, exit.Y };
			jump.Heading = is_x ? 2 : 4;
			jump.BankHeight = first.Low;
			jump.Span = len;
			jump.Cost = 10 * (len + 4) + 25;
			jump.Extra = tunnel_further;
			jump.Origin = Point{ first.At.X, first.At.Y };
			jump.FarOrigin = Point{ last.At.X, last.At.Y };
			Register_Jump_Pair(grid, jump);
		}
	}
}

struct EdgePortal
{
	Point Outer;		// 3 cells past In_Local_Radar
	int InHeading;		// Cardinal heading into the playable map
	int Side;			// 0=N, 1=E, 2=S, 3=W (which edge it exits)
};

void Build_Planning_Grid(Grid & grid, std::vector<Point> & out_starts, std::vector<EdgePortal> & out_portals, int tunnel_further)
{
	int const side = std::min((int)MapCellStride, Map.PlayRect.Width + Map.PlayRect.Height + 2);
	grid.Resize(side, side);
	out_starts.clear();
	out_portals.clear();

	std::vector<Cell> const start_cells = Start_Cells();
	for (Cell const & s : start_cells) {
		out_starts.push_back(Point{ s.X, s.Y });
	}

	std::vector<RMGTravel::Footing> const footing = RMGTravel::Look_At_Footing();
	bool const has_monorail = Has_Monorail_Slopes();

	// Mark building exclusion rings and Tiberium exclusion rings.
	std::vector<unsigned char> extra_blocked((std::size_t)side * (std::size_t)side, 0);
	auto block_box = [&](Cell const & center, int radius) {
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				int const px = center.X + dx;
				int const py = center.Y + dy;
				if (px >= 0 && py >= 0 && px < side && py < side) {
					extra_blocked[(std::size_t)(py * side + px)] = 1;
				}
			}
		}
	};

	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (b == NULL || b->IsInLimbo || b->Class == NULL) {
			continue;
		}
		for (Cell const * part = b->Class->Occupy_List(true); *part != REFRESH_EOL; part++) {
			block_box(b->Get_Cell() + *part, 2);
		}
	}

	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			Cell const at(x, y);
			if (!My_In_Radar(at)) {
				continue;
			}
			CellClass const & cell = Map[at];
			if (cell.Tiberium_Type_Here() != TIBERIUM_NONE || cell.Overlay == OVERLAY_VEINHOLE || cell.Overlay == OVERLAY_VEINHOLE_DUMMY) {
				block_box(at, 2);
			}
			// A town that came after the railway was planned leaves it its right of way.
			if (RMG_Is_In_Town(at)) {
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						Cell const beside(x + dx, y + dy);
						if (grid.In_Bounds(beside.X, beside.Y) && !RMG_Is_Planned_Rail(beside)) {
							block_box(beside, 0);
						}
					}
				}
			}
			if (Is_Farm_Or_Harbor(at) || cell.Is_Tile_High_Bridge() || cell.IsUnderBridge || cell.IsBridgeDeck
				|| Overlay_Is_Any_Low_Bridge(cell.Overlay) || IsometricTileTypeClass::Tunnel_At(cell.ITType).Is_Tunnel()) {
				block_box(at, 1);
			}
		}
	}

	// Populate per-cell info.
	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			Cell const at(x, y);
			if (!My_In_Radar(at)) {
				continue;
			}
			CellClass const & cell = Map[at];
			CellInfo & info = grid.At(x, y);
			info.Height = (signed char)cell.Height;
			info.Ramp = (unsigned char)cell.Ramp;
			info.Flags = FLAG_IN_RADAR;
			if (Map.In_Local_Radar(at)) {
				info.Flags |= FLAG_PLAYABLE;
			}

			if (Is_Wet(cell)
				|| (Scen->Theater == THEATER_BADLANDS && cell.Is_Tile_Dry_River())) {
				info.Flags |= FLAG_WATER | FLAG_BLOCKED;
				continue;
			}

			if (Nearest(at, start_cells) < START_CLEARANCE || extra_blocked[(std::size_t)(y * side + x)] != 0) {
				info.Flags |= FLAG_BLOCKED;
				continue;
			}

			if (cell.IsWaypoint || cell.Is_Tile_Cliff() || cell.Is_Half_Cliff_Rock() || cell.Is_Tile_Destroyable_Cliff()
				|| cell.Is_Tile_Creek() || cell.Land_Type() == LAND_ROCK || cell.Land_Type() == LAND_BEACH
				|| cell.Land_Type() == LAND_WALL || cell.Land_Type() == LAND_TUNNEL || cell.Land_Type() == LAND_RAILROAD
				|| cell.IsUnderBridge || cell.IsBridgeDeck || cell.WasUnderBridge) {
				info.Flags |= FLAG_BLOCKED;
				continue;
			}

			if (cell.Overlay != OVERLAY_NONE) {
				info.Flags |= FLAG_BLOCKED;
				continue;
			}

			if (cell.Cell_Occupier() != NULL) {
				if (!Is_Non_Tiberium_Tree_Only(cell)) {
					info.Flags |= FLAG_BLOCKED;
					continue;
				}
				info.Penalty = (unsigned char)std::min(255, (int)info.Penalty + 4);
			}

			// Road check: allow only clean straight flat EW or NS road cells for orthogonal crossing.
			if (Is_Road(at)) {
				bool is_ew = false;
				bool is_ns = false;
				if (Is_Straight_Crossing_Road(at, is_ew, is_ns)) {
					info.Flags |= is_ew ? FLAG_ROAD_EW : FLAG_ROAD_NS;
				} else {
					info.Flags |= FLAG_BLOCKED;
					continue;
				}
			}

			// Ramp check: allow cardinal 1-level ramps only when MonorailSlopes exist and alternate route is verified.
			if (cell.Ramp != RAMP_NONE) {
				if (has_monorail && cell.Ramp >= RAMP_WEST && cell.Ramp <= RAMP_SOUTH
					&& !info.Is_Road() && Map.In_Local_Radar(at) && Has_Alternate_Ramp_Route(at, footing)) {
					info.Flags |= FLAG_RAMP_OK;
				} else {
					info.Flags |= FLAG_BLOCKED;
					continue;
				}
			}

			// Mild soft penalty beside existing roads so rail prefers crossing orthogonally rather than hugging roads.
			if (!info.Is_Road()) {
				for (int d = 0; d < HEADING_COUNT; d += 2) {
					Cell const adj(x + DX[d], y + DY[d]);
					if (My_In_Radar(adj) && Map[adj].Land_Type() == LAND_ROAD) {
						info.Penalty = (unsigned char)std::min(255, (int)info.Penalty + 3);
						break;
					}
				}
			}
		}
	}

	// Discover edge portals extending EDGE_EXTEND (3) cells past In_Local_Radar, matching Find_Edge.
	constexpr int CARD_HEADINGS[4] = { 0, 2, 4, 6 };	// N, E, S, W
	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			CellInfo const & inner = grid.At(x, y);
			if (!inner.Has(FLAG_PLAYABLE) || !inner.Is_Flat_Open() || inner.Is_Road()) {
				continue;
			}
			for (int s = 0; s < 4; s++) {
				int const out_h = CARD_HEADINGS[s];
				int const bx = x + DX[out_h];
				int const by = y + DY[out_h];
				if (!grid.In_Bounds(bx, by) || grid.At(bx, by).Has(FLAG_PLAYABLE)) {
					continue;
				}
				// Verify all EDGE_EXTEND cells outside playable area are flat at inner.Height and unblocked.
				bool edge_ok = true;
				for (int k = 1; k <= EDGE_EXTEND && edge_ok; k++) {
					int const ex = x + DX[out_h] * k;
					int const ey = y + DY[out_h] * k;
					if (!grid.In_Bounds(ex, ey)) {
						edge_ok = false;
						break;
					}
					CellInfo const & einfo = grid.At(ex, ey);
					if (einfo.Has(FLAG_PLAYABLE) || !einfo.Is_Flat_Open() || einfo.Is_Road() || einfo.Height != inner.Height) {
						edge_ok = false;
						break;
					}
				}
				if (edge_ok) {
					for (int k = 1; k <= EDGE_EXTEND; k++) {
						grid.At(x + DX[out_h] * k, y + DY[out_h] * k).Flags |= FLAG_EDGE_OK;
					}
					Point const outer{ x + DX[out_h] * EDGE_EXTEND, y + DY[out_h] * EDGE_EXTEND };
					out_portals.push_back({ outer, Opposite(out_h), s });
				}
			}
		}
	}

	// Discover cardinal obstacle transitions (bridges and PNW rail tunnels).
	Find_Truss_Bridge_Jumps(grid, start_cells);
	Find_Water_Bridge_Jumps(grid, start_cells);
	Find_Rail_Tunnel_Jumps(grid, start_cells, tunnel_further);
}

// Subsamples edge portals to well-spaced candidates per side so A* candidate search stays fast.
std::vector<EdgePortal> Pick_Spaced_Portals(std::vector<EdgePortal> const & all_portals, int min_step = 6)
{
	std::vector<EdgePortal> picked;
	for (EdgePortal const & p : all_portals) {
		bool too_close = false;
		for (EdgePortal const & q : picked) {
			if (q.Side == p.Side && Chebyshev(p.Outer, q.Outer) < min_step) {
				too_close = true;
				break;
			}
		}
		if (!too_close) {
			picked.push_back(p);
		}
	}
	Shuffle_Vec(picked);
	if (picked.size() > 32) {
		picked.resize(32);
	}
	return(picked);
}

bool Try_Plan_Asymmetric(Grid const & grid, std::vector<Point> const & starts, std::vector<EdgePortal> const & portals, PlanResult & out_plan)
{
	std::vector<EdgePortal> const spaced = Pick_Spaced_Portals(portals);
	if (spaced.size() < 2) {
		return(false);
	}
	int const min_span = std::max(MIN_CORRIDOR_LEN, std::min(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight) / 2);

	struct PairCand
	{
		EdgePortal A;
		EdgePortal B;
		bool OppositeSides;
	};
	std::vector<PairCand> pairs;
	std::vector<int> const parts = Parts_Of(grid);
	auto part_at = [&](Point const & p) { return(grid.In_Bounds(p.X, p.Y) ? parts[(std::size_t)grid.Index(p.X, p.Y)] : -1); };
	for (std::size_t i = 0; i < spaced.size(); i++) {
		for (std::size_t j = i + 1; j < spaced.size(); j++) {
			if (spaced[i].Side == spaced[j].Side) {
				continue;
			}
			if (Chebyshev(spaced[i].Outer, spaced[j].Outer) < min_span) {
				continue;
			}
			if (part_at(spaced[i].Outer) < 0 || part_at(spaced[i].Outer) != part_at(spaced[j].Outer)) {
				continue;
			}
			bool const opp = ((spaced[i].Side ^ 2) == spaced[j].Side);
			pairs.push_back({ spaced[i], spaced[j], opp });
		}
	}
	std::stable_partition(pairs.begin(), pairs.end(), [](PairCand const & c) { return(c.OppositeSides); });
	int const max_tries = std::min((int)pairs.size(), 18);

	SearchBounds bounds;
	bounds.MaxTrussJumps = 1;
	bounds.MaxExpansions = 40000;

	for (int t = 0; t < max_tries; t++) {
		PairCand const & cand = pairs[(std::size_t)t];
		Corridor cor;
		if (!Plan_Path(grid, cand.A.Outer, cand.A.InHeading, cand.B.Outer, Opposite(cand.B.InHeading), MIN_STRAIGHT_RUN, bounds, cor.Nodes, cor.UsedJumps, 0)) {
			continue;
		}
		PlanResult candidate;
		candidate.Corridors.push_back(std::move(cor));
		if (Validate_Plan(candidate, grid, starts, 1)) {
			out_plan = std::move(candidate);
			return(true);
		}
	}
	return(false);
}

bool Try_Plan_Rot180(Grid const & grid, std::vector<Point> const & starts, std::vector<EdgePortal> const & portals, PlanResult & out_plan)
{
	int const center_sum = Symmetry_Sum();
	std::vector<EdgePortal> const spaced = Pick_Spaced_Portals(portals);

	// 1. Primary: ONE 180-degree symmetric border-to-border centerline passing through map center.
	{
		bool const even_sum = ((center_sum & 1) == 0);
		struct CenterTarget { Point At; int Heading; };
		std::vector<CenterTarget> targets;
		if (even_sum) {
			Point const m{ center_sum / 2, center_sum / 2 };
			targets.push_back({ m, 3 });	// SE
			targets.push_back({ m, 2 });	// E
			targets.push_back({ m, 4 });	// S
		} else {
			targets.push_back({ Point{ center_sum / 2, center_sum / 2 }, 3 });			// SE into (S/2+1, S/2+1)
			targets.push_back({ Point{ center_sum / 2 + 1, center_sum / 2 }, 5 });		// SW into (S/2, S/2+1)
		}

		int tries = 0;
		for (EdgePortal const & p : spaced) {
			if (p.Outer.X + p.Outer.Y >= center_sum - 6) {
				continue;
			}
			for (CenterTarget const & tgt : targets) {
				if (tries >= 12) {
					break;
				}
				if (!grid.In_Bounds(tgt.At.X, tgt.At.Y) || !grid.At(tgt.At.X, tgt.At.Y).Is_Flat_Open()) {
					continue;
				}
				tries++;
				SearchBounds bounds;
				bounds.RestrictHalfPlane = true;
				bounds.KeepLowerSum = true;
				bounds.CenterSum = center_sum;
				bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
				bounds.AllowStart = p.Outer;
				bounds.AllowGoal = tgt.At;
				bounds.ExemptRadius = 3;
				bounds.MaxTrussJumps = 1;
				bounds.MaxExpansions = 35000;

				Corridor half;
				if (!Plan_Path(grid, p.Outer, p.InHeading, tgt.At, tgt.Heading, MIN_STRAIGHT_RUN, bounds, half.Nodes, half.UsedJumps, 0)) {
					continue;
				}
				Corridor second = Reverse_Corridor(Mirror_Corridor(half, center_sum, RMGSymmetry::Mode::Rot180, 1));
				if (!Join_Corridors(half, second, false)) {
					continue;
				}
				PlanResult candidate;
				candidate.Corridors.push_back(std::move(half));
				if (Validate_Plan(candidate, grid, starts, 2)) {
					out_plan = std::move(candidate);
					return(true);
				}
			}
		}
	}

	// 2. Secondary: ONE 180-degree symmetric closed loop crossing the seam x + y == center_sum.
	{
		std::vector<Point> seam_pts;
		for (int c = center_sum / 2 + 10; c < grid.Width - 6; c += 5) {
			int const y = center_sum - c;
			if (!grid.In_Bounds(c, y)) {
				continue;
			}
			Point const p{ c, y };
			Point const q = RMGSymmetry::Transform_Cell(p, center_sum, RMGSymmetry::Mode::Rot180, 1);
			if (!grid.In_Bounds(q.X, q.Y)) {
				continue;
			}
			if (grid.At(p.X, p.Y).Has(FLAG_PLAYABLE) && grid.At(p.X, p.Y).Is_Flat_Open() && !grid.At(p.X, p.Y).Is_Road()
				&& grid.At(q.X, q.Y).Has(FLAG_PLAYABLE) && grid.At(q.X, q.Y).Is_Flat_Open() && !grid.At(q.X, q.Y).Is_Road()) {
				seam_pts.push_back(p);
			}
		}
		Shuffle_Vec(seam_pts);
		int const tries = std::min((int)seam_pts.size(), 8);
		for (int t = 0; t < tries; t++) {
			Point const p = seam_pts[(std::size_t)t];
			Point const q = RMGSymmetry::Transform_Cell(p, center_sum, RMGSymmetry::Mode::Rot180, 1);
			SearchBounds bounds;
			bounds.RestrictHalfPlane = true;
			bounds.KeepLowerSum = false;		// x + y >= center_sum + margin
			bounds.CenterSum = center_sum;
			bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
			bounds.AllowStart = p;
			bounds.AllowGoal = q;
			bounds.ExemptRadius = 3;
			bounds.MaxTrussJumps = 1;
			bounds.MaxExpansions = 35000;

			Corridor half;
			if (!Plan_Path(grid, p, 3 /*SE*/, q, 7 /*NW*/, MIN_STRAIGHT_RUN, bounds, half.Nodes, half.UsedJumps, 0)) {
				continue;
			}
			Corridor mirror = Mirror_Corridor(half, center_sum, RMGSymmetry::Mode::Rot180, 1);
			if (!Join_Corridors(half, mirror, true)) {
				continue;
			}
			PlanResult candidate;
			candidate.Corridors.push_back(std::move(half));
			if (Validate_Plan(candidate, grid, starts, 2)) {
				out_plan = std::move(candidate);
				return(true);
			}
		}
	}

	if (Scen->Theater == THEATER_BADLANDS) return false;

	// 3. Fallback: symmetric pair of edge-to-edge lines (one per half-plane, >= 2-cell gap from seam).
	{
		std::vector<EdgePortal> lower;
		for (EdgePortal const & p : spaced) {
			if (p.Outer.X + p.Outer.Y <= center_sum - SELF_GAP_CHEBYSHEV - 2) {
				lower.push_back(p);
			}
		}
		int tries = 0;
		for (std::size_t i = 0; i < lower.size() && tries < 10; i++) {
			for (std::size_t j = i + 1; j < lower.size() && tries < 10; j++) {
				if (lower[i].Side == lower[j].Side || Chebyshev(lower[i].Outer, lower[j].Outer) < MIN_CORRIDOR_LEN) {
					continue;
				}
				tries++;
				SearchBounds bounds;
				bounds.RestrictHalfPlane = true;
				bounds.KeepLowerSum = true;
				bounds.CenterSum = center_sum;
				bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
				bounds.AllowStart = Point{ -100, -100 };
				bounds.AllowGoal = Point{ -100, -100 };
				bounds.ExemptRadius = 0;
				bounds.MaxTrussJumps = 1;
				bounds.MaxExpansions = 30000;

				Corridor c0;
				if (!Plan_Path(grid, lower[i].Outer, lower[i].InHeading, lower[j].Outer, Opposite(lower[j].InHeading), MIN_STRAIGHT_RUN, bounds, c0.Nodes, c0.UsedJumps, 0)) {
					continue;
				}
				Corridor c1 = Mirror_Corridor(c0, center_sum, RMGSymmetry::Mode::Rot180, 1);
				PlanResult candidate;
				candidate.Corridors.push_back(std::move(c0));
				candidate.Corridors.push_back(std::move(c1));
				if (Validate_Plan(candidate, grid, starts, 2)) {
					out_plan = std::move(candidate);
					return(true);
				}
			}
		}
	}
	return(false);
}

bool Try_Plan_FourWay(Grid const & grid, std::vector<Point> const & starts, std::vector<EdgePortal> const & portals, PlanResult & out_plan)
{
	int const center_sum = Symmetry_Sum();

	// 1. Primary: ONE 4-way symmetric closed loop stitched from a single quarter-arc
	//    P = (a, a) [heading NE(1)] -> Q = (b, S - b) [heading SE(3)] inside x > y && x + y < S.
	{
		std::vector<Point> axis_a;
		std::vector<Point> axis_b;
		for (int a = 8; 2 * a <= center_sum - 14; a += 5) {
			if (grid.In_Bounds(a, a) && grid.At(a, a).Has(FLAG_PLAYABLE) && grid.At(a, a).Is_Flat_Open() && !grid.At(a, a).Is_Road()) {
				axis_a.push_back(Point{ a, a });
			}
		}
		for (int b = center_sum / 2 + 7; b < grid.Width - 8; b += 5) {
			int const y = center_sum - b;
			if (grid.In_Bounds(b, y) && grid.At(b, y).Has(FLAG_PLAYABLE) && grid.At(b, y).Is_Flat_Open() && !grid.At(b, y).Is_Road()) {
				axis_b.push_back(Point{ b, y });
			}
		}
		Shuffle_Vec(axis_a);
		Shuffle_Vec(axis_b);

		int tries = 0;
		for (Point const & p : axis_a) {
			for (Point const & q : axis_b) {
				if (tries >= 10) {
					break;
				}
				if (Chebyshev(p, q) < 8) {
					continue;
				}
				tries++;
				SearchBounds bounds;
				bounds.RestrictQuadrant = true;
				bounds.CenterSum = center_sum;
				bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
				bounds.AllowStart = p;
				bounds.AllowGoal = q;
				bounds.ExemptRadius = 3;
				bounds.MaxTrussJumps = 1;
				bounds.MaxExpansions = 30000;

				Corridor arc0;
				if (!Plan_Path(grid, p, 1 /*NE*/, q, 3 /*SE*/, MIN_STRAIGHT_RUN, bounds, arc0.Nodes, arc0.UsedJumps, 0)) {
					continue;
				}
				Corridor arc3 = Reverse_Corridor(Mirror_Corridor(arc0, center_sum, RMGSymmetry::Mode::FourWay, 3));
				Corridor arc1 = Mirror_Corridor(arc0, center_sum, RMGSymmetry::Mode::FourWay, 1);
				Corridor arc2 = Reverse_Corridor(Mirror_Corridor(arc0, center_sum, RMGSymmetry::Mode::FourWay, 2));

				Corridor loop = arc0;
				if (!Join_Corridors(loop, arc3, false) || !Join_Corridors(loop, arc1, false) || !Join_Corridors(loop, arc2, true)) {
					continue;
				}
				PlanResult candidate;
				candidate.Corridors.push_back(std::move(loop));
				if (Validate_Plan(candidate, grid, starts, 4)) {
					out_plan = std::move(candidate);
					return(true);
				}
			}
		}
	}

	if (Scen->Theater == THEATER_BADLANDS) return false;

	// 2. Fallback: 4-way symmetric set of edge-to-edge lines (one per quadrant, >= 2-cell gap from seams).
	{
		std::vector<EdgePortal> const spaced = Pick_Spaced_Portals(portals);
		std::vector<EdgePortal> quad;
		for (EdgePortal const & p : spaced) {
			if (p.Outer.X - p.Outer.Y >= SELF_GAP_CHEBYSHEV + 2 && p.Outer.X + p.Outer.Y <= center_sum - SELF_GAP_CHEBYSHEV - 2) {
				quad.push_back(p);
			}
		}
		int tries = 0;
		for (std::size_t i = 0; i < quad.size() && tries < 8; i++) {
			for (std::size_t j = i + 1; j < quad.size() && tries < 8; j++) {
				if (quad[i].Side == quad[j].Side || Chebyshev(quad[i].Outer, quad[j].Outer) < MIN_CORRIDOR_LEN) {
					continue;
				}
				tries++;
				SearchBounds bounds;
				bounds.RestrictQuadrant = true;
				bounds.CenterSum = center_sum;
				bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
				bounds.AllowStart = Point{ -100, -100 };
				bounds.AllowGoal = Point{ -100, -100 };
				bounds.ExemptRadius = 0;
				bounds.MaxTrussJumps = 1;
				bounds.MaxExpansions = 25000;

				Corridor c0;
				if (!Plan_Path(grid, quad[i].Outer, quad[i].InHeading, quad[j].Outer, Opposite(quad[j].InHeading), MIN_STRAIGHT_RUN, bounds, c0.Nodes, c0.UsedJumps, 0)) {
					continue;
				}
				PlanResult candidate;
				candidate.Corridors.push_back(c0);
				for (int copy = 1; copy < 4; copy++) {
					candidate.Corridors.push_back(Mirror_Corridor(c0, center_sum, RMGSymmetry::Mode::FourWay, copy));
				}
				if (Validate_Plan(candidate, grid, starts, 4)) {
					out_plan = std::move(candidate);
					return(true);
				}
			}
		}
	}
	return(false);
}

bool Plan_Corridor_For_Current_Map(Grid const & grid, std::vector<Point> const & starts, std::vector<EdgePortal> const & portals, PlanResult & out_plan)
{
	RMGSymmetry::Mode const sym = Symmetry();
	if (sym == RMGSymmetry::Mode::FourWay) {
		return(Try_Plan_FourWay(grid, starts, portals, out_plan));
	}
	if (sym == RMGSymmetry::Mode::Rot180) {
		return(Try_Plan_Rot180(grid, starts, portals, out_plan));
	}
	return(Try_Plan_Asymmetric(grid, starts, portals, out_plan));
}

void Populate_Planned_Mask(PlanResult const & plan)
{
	PlannedMask.assign((std::size_t)MapCellStride * (std::size_t)MapCellStride, 0);
	auto mark_box = [&](Point const & p, int radius, unsigned char bits) {
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				Cell const c(p.X + dx, p.Y + dy);
				if (My_In_Radar(c)) {
					PlannedMask[(std::size_t)Index(c)] |= bits;
				}
			}
		}
	};

	for (Corridor const & cor : plan.Corridors) {
		int const n = (int)cor.Nodes.size();
		for (TrackNode const & node : cor.Nodes) {
			Cell const c(node.At.X, node.At.Y);
			if (!My_In_Radar(c)) {
				continue;
			}
			unsigned char bits = MASK_RESERVED;
			if (node.Kind == NodeKind::FLAT && node.EnterHeading == node.ExitHeading) {
				if (node.EnterHeading == 2 || node.EnterHeading == 6) {
					bits = MASK_STRAIGHT_EW;
				} else if (node.EnterHeading == 0 || node.EnterHeading == 4) {
					bits = MASK_STRAIGHT_NS;
				}
			}
			PlannedMask[(std::size_t)Index(c)] |= bits;
		}

		// Reserve a 2-cell straight rail buffer around every curve (TRACKS05..12) and slope/obstacle transition
		// so road crossings only occur on straight rail runs >= 2 cells from any curve, and prevent roads from
		// running adjacent-parallel or bending within 1 cell of a rail curve.
		for (int i = 0; i < n; i++) {
			TrackNode const & node = cor.Nodes[(std::size_t)i];
			bool const is_curve = (node.EnterHeading != node.ExitHeading);
			bool const is_transition = (node.Kind == NodeKind::MONORAIL_SLOPE
				|| node.Kind == NodeKind::OBSTACLE_ENTRY || node.Kind == NodeKind::OBSTACLE_EXIT);
			if (is_curve || is_transition) {
				for (int k = -MIN_STRAIGHT_RUN; k <= MIN_STRAIGHT_RUN; k++) {
					int const idx = cor.IsClosedLoop ? (i + k + n) % n : i + k;
					if (idx >= 0 && idx < n) {
						mark_box(cor.Nodes[(std::size_t)idx].At, 0, MASK_RESERVED);
					}
				}
			}
			if (is_curve) {
				mark_box(node.At, 1, MASK_RESERVED);
			}
		}

		// Reserve bridge footprints and tunnel mouths so Phase A->B passes don't encroach on them.
		for (ObstacleJump const & jump : cor.UsedJumps) {
			bool const is_ew = (jump.Heading == 2 || jump.Heading == 6);
			if (jump.Kind == JumpKind::TRUSS_BRIDGE) {
				for (int along = -2; along <= jump.Span + 3; along++) {
					for (int row = 0; row < 3; row++) {
						Point const p = is_ew ? Point{ jump.Origin.X + along, jump.Origin.Y + row }
							: Point{ jump.Origin.X + row, jump.Origin.Y + along };
						mark_box(p, 0, MASK_RESERVED);
					}
				}
			} else if (jump.Kind == JumpKind::WATER_BRIDGE) {
				for (int along = -2; along <= jump.Span + 3; along++) {
					for (int off = -2; off <= 2; off++) {
						Point const p = is_ew ? Point{ jump.Origin.X + along, jump.Origin.Y + off }
							: Point{ jump.Origin.X + off, jump.Origin.Y + along };
						mark_box(p, 0, MASK_RESERVED);
					}
				}
			} else if (jump.Kind == JumpKind::RAIL_TUNNEL) {
				mark_box(jump.Origin, 3, MASK_RESERVED);
				mark_box(jump.FarOrigin, 3, MASK_RESERVED);
			}
		}
	}

	std::vector<Cell> planned;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (My_In_Radar(cptr->CellID) && PlannedMask[(std::size_t)Index(cptr->CellID)] != 0) {
			planned.push_back(cptr->CellID);
		}
	}
	for (Cell const & cell : planned) {
		mark_box(Point{ cell.X, cell.Y }, RIGHT_OF_WAY, MASK_BESIDE);
	}
}

void Clear_Cell_Trees_And_Smudge(Cell const & cell)
{
	CellClass & c = Map[cell];
	for (ObjectClass * obj = c.Cell_Occupier(); obj != NULL;) {
		ObjectClass * const next = obj->Next;
		if (obj->RTTI == RTTI_TERRAIN) {
			TerrainClass const * t = (TerrainClass const *)obj;
			if (t->Class != NULL && !t->Class->IsTiberiumSpawn) {
				delete obj;
			}
		}
		obj = next;
	}
	c.Smudge = SMUDGE_NONE;
	c.SmudgeData = 0;
}

void Protect_Rail_Cell(Cell const & cell, int flat_radius)
{
	if (!My_In_Radar(cell)) {
		return;
	}
	MapRegionClass::CellData::Set_Inviolate(cell);
	MapRegionClass::Get_Cell_Data(cell).HillFlat = true;
	RMG_Clear_Beach(cell);
	for (int dy = -flat_radius; dy <= flat_radius; dy++) {
		for (int dx = -flat_radius; dx <= flat_radius; dx++) {
			Cell const p(cell.X + dx, cell.Y + dy);
			if (My_In_Radar(p)) {
				MapRegionClass::Get_Cell_Data(p).HillFlat = true;
				RMG_Clear_Beach(p);
			}
		}
	}
}

bool Place_Rail_Repair_Hut(Cell const & at)
{
	if (at == CELL_NONE || !My_In_Radar(at)) {
		return(false);
	}
	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	StructType const caba = BuildingTypeClass::From_Name("CABHUT");
	if (neutral == NULL || caba == STRUCT_NONE) {
		return(false);
	}
	BuildingClass * hut = new BuildingClass(BuildingTypes[caba], neutral);
	if (!hut->Unlimbo(at)) {
		delete hut;
		return(false);
	}
	Protect_Rail_Cell(at, 1);
	return(true);
}

void Mend_Rail_Tunnel_Cliff(RMGTunnels::Spot const & mouth, int along)
{
	RMGRoads::Offset const off = RMGTunnels::Cell_Of(mouth.Side, 0, along);
	Cell const rim(mouth.X + off.X, mouth.Y + off.Y);
	if (!My_In_Radar(rim) || Edge_Of_Cliff(Map[rim]) != mouth.Side) {
		return;
	}
	int const single = (int)IsometricTileTypeClass::CliffSet + CLIFF_SINGLES[mouth.Side];
	bool const is_x = RMGRoads::Is_Along_X(mouth.Side);
	int const width = is_x ? (mouth.Side == RMGRoads::EAST ? 2 : 1) : 2;
	int const sub = Map[rim].SubTile;
	bool const is_first = (is_x ? sub / width : sub % width) == 0;
	if ((int)Map[rim].ITType == single || (along < 0) != is_first) {
		return;
	}
	Set_Tile(rim, single, 0);
	if (mouth.Side == RMGRoads::EAST || mouth.Side == RMGRoads::SOUTH) {
		RMGRoads::Offset const off1 = RMGTunnels::Cell_Of(mouth.Side, 1, along);
		Set_Tile(Cell(mouth.X + off1.X, mouth.Y + off1.Y), single, 1);
	}
}

void Stamp_Truss_Bridge_Jump(ObstacleJump const & jump, std::vector<Cell> const & starts)
{
	bool const is_ew = (jump.Heading == 2 || jump.Heading == 6);
	Cell const at(jump.Origin.X, jump.Origin.Y);
	int const last = jump.Span + 1;
	auto spot = [&](int along, int row) { return(is_ew ? at + Cell(along, row) : at + Cell(row, along)); };

	for (int along = -2; along <= last + 2; along++) {
		for (int row = 0; row < 3; row++) {
			Cell const c = spot(along, row);
			if (My_In_Radar(c)) {
				Clear_Cell_Trees_And_Smudge(c);
				Protect_Rail_Cell(c, 1);
			}
		}
	}

	auto keep = [&](Cell const & c) {
		if (My_In_Radar(c)) {
			RMGBankCells.push_back({ c, Map[c].ITType, Map[c].SubTile, Map[c].Height, Map[c].Ramp });
		}
	};
	if (My_In_Radar(spot(0, -1)) && Map[spot(0, -1)].Height >= jump.BankHeight) {
		keep(spot(0, 0));
		keep(spot(1, 0));
	}
	if (My_In_Radar(spot(last - 1, -1)) && Map[spot(last - 1, -1)].Height >= jump.BankHeight) {
		keep(spot(last, 0));
	}

	NarrowHigh::Stamp_Rail_Bridge(at, is_ew, 1, jump.Span, jump.BankHeight, jump.Piers.data(), jump.PierCount);
	Place_Rail_Repair_Hut(Find_Truss_Hut_Cell(at, is_ew, jump.Span, jump.BankHeight, starts));
}

void Stamp_Water_Bridge_Jump(ObstacleJump const & jump, std::vector<Cell> const & starts)
{
	bool const is_ew = (jump.Heading == 2 || jump.Heading == 6);
	Cell const origin(jump.Origin.X, jump.Origin.Y);
	int const last = jump.Span + 1;
	auto spot = [&](int along, int off) { return(is_ew ? origin + Cell(along, off) : origin + Cell(off, along)); };

	for (int along = -2; along <= last + 2; along++) {
		for (int off = -2; off <= 2; off++) {
			Cell const c = spot(along, off);
			if (My_In_Radar(c)) {
				Clear_Cell_Trees_And_Smudge(c);
				Protect_Rail_Cell(c, 1);
			}
		}
	}

	IsometricTileType const first_tile = IsometricTileTypeClass::TrainBridgeSet;
	if (is_ew) {
		// TOVRPS01 (offset 0, 3x5) at (origin.X - 1, origin.Y - 2), TOVRPS03 (offset 2, 2x5) at (origin.X + last, origin.Y - 2).
		MapGeneratorClass::Place_Tile(IsometricTileType((int)first_tile + 0), Cell(origin.X - 1, origin.Y - 2), -1, jump.BankHeight);
		MapGeneratorClass::Place_Tile(IsometricTileType((int)first_tile + 2), Cell(origin.X + last, origin.Y - 2), -1, jump.BankHeight);
	} else {
		// TOVRPS04 (offset 3, 5x3) at (origin.X - 2, origin.Y - 1), TOVRPS06 (offset 5, 5x2) at (origin.X - 2, origin.Y + last).
		MapGeneratorClass::Place_Tile(IsometricTileType((int)first_tile + 3), Cell(origin.X - 2, origin.Y - 1), -1, jump.BankHeight);
		MapGeneratorClass::Place_Tile(IsometricTileType((int)first_tile + 5), Cell(origin.X - 2, origin.Y + last), -1, jump.BankHeight);
	}

	for (int along = -1; along <= last + 1; along++) {
		for (int off = -2; off <= 2; off++) {
			Cell const c = spot(along, off);
			if (My_In_Radar(c)) {
				Map[c].Recalc_Attributes(-1);
			}
		}
	}

	// Deck overlay sits on row +1 (off = +1) for both EW (OVERLAY_RAIL_BRIDGE1) and NS (OVERLAY_RAIL_BRIDGE2),
	// matching CellClass::Set_Under_Rail_Bridge(FACING_N / FACING_W).
	OverlayType const deck = is_ew ? OVERLAY_RAIL_BRIDGE1 : OVERLAY_RAIL_BRIDGE2;
	for (int along = 1; along < last; along++) {
		Cell const dc = spot(along, 1);
		if (My_In_Radar(dc)) {
			new OverlayClass(OverlayTypes[deck], dc, HOUSE_NONE);
		}
	}

	Place_Rail_Repair_Hut(Find_Train_Bridge_Hut_Cell(origin, is_ew, jump.Span, jump.BankHeight, starts));
}

void Stamp_Rail_Tunnel_Jump(ObstacleJump const & jump)
{
	bool const is_ew = (jump.Heading == 2 || jump.Heading == 6);
	RMGTunnels::Spot mouths[2];
	if (is_ew) {
		bool const west_first = (jump.Origin.X < jump.FarOrigin.X);
		Point const w = west_first ? jump.Origin : jump.FarOrigin;
		Point const e = west_first ? jump.FarOrigin : jump.Origin;
		mouths[0] = { RMGRoads::WEST, w.X, w.Y };
		mouths[1] = { RMGRoads::EAST, e.X, e.Y };
	} else {
		bool const north_first = (jump.Origin.Y < jump.FarOrigin.Y);
		Point const n = north_first ? jump.Origin : jump.FarOrigin;
		Point const s = north_first ? jump.FarOrigin : jump.Origin;
		mouths[0] = { RMGRoads::NORTH, n.X, n.Y };
		mouths[1] = { RMGRoads::SOUTH, s.X, s.Y };
	}

	TunnelSet::Shape const shape{ 1 };
	int const first_tile = HalfCliff::FURTHER_SETS[jump.Extra].FirstTile;
	for (RMGTunnels::Spot const & mouth : mouths) {
		int const floor = RMGTunnels::Floor_Of(mouth.Side);
		RMGTunnels::Block const block = RMGTunnels::Block_Of(shape, mouth.Side);
		for (int i = 0; i < block.Is.Width * block.Is.Height; i++) {
			RMGTunnels::Place const place = RMGTunnels::Place_Of(shape, mouth.Side, i);
			if (!shape.Has_Cell(floor, place.Row, place.Along)) {
				continue;
			}
			RMGRoads::Offset const off = RMGTunnels::Cell_Of(mouth.Side, place.Row, place.Along);
			Cell const cell(mouth.X + off.X, mouth.Y + off.Y);
			Clear_Cell_Trees_And_Smudge(cell);
			Map[cell].Height = (char)(jump.BankHeight + (shape.Is_High(floor, place.Row, place.Along) ? RMGTunnels::LEVELS : 0));
			Set_Tile(cell, first_tile + floor, i);
		}
		RMGRoads::Offset const ap = RMGTunnels::Approach(mouth.Side, 0);
		Map[Cell(mouth.X + ap.X, mouth.Y + ap.Y)].Recalc_Attributes();
		Mend_Rail_Tunnel_Cliff(mouth, -1);
		Mend_Rail_Tunnel_Cliff(mouth, shape.Wide());

		for (int out = -3; out < TunnelSet::OUTSIDE + 5; out++) {
			for (int along = -2; along < shape.Wide() + 2; along++) {
				RMGRoads::Offset const off = RMGTunnels::Cell_Of(mouth.Side, out, along);
				Cell const cell(mouth.X + off.X, mouth.Y + off.Y);
				if (My_In_Radar(cell)) {
					MapRegionClass::Get_Cell_Data(cell).HillFlat = true;
					RMG_Clear_Beach(cell);
					if (out >= 0 && along >= 0 && along < shape.Wide()) {
						MapRegionClass::CellData::Set_Inviolate(cell);
					}
				}
			}
		}
	}

	// Populate both opposing TubeClass directions for the straight 1-lane rail tunnel.
	RMGTunnels::Way way;
	way.Length = jump.Span;
	way.Across = 0;
	way.IsCorner = false;
	for (int end = 0; end < 2; end++) {
		RMGTunnels::Spot const & mouth = mouths[end];
		RMGRoads::Offset const in_off = RMGTunnels::Way_In(mouth.Side, 0);
		Cell const in(mouth.X + in_off.X, mouth.Y + in_off.Y);
		int const tube = Map[in].Tube;
		if (tube < 0 || tube >= Tubes.Count() || (Cell)Tubes[tube]->Enter != in) {
			DebugString("[RAILS] ERROR: no rail tube created at %d,%d\n", in.X, in.Y);
			continue;
		}
		for (int facing : RMGTunnels::Steps_Of(mouths[0].Side, way, end == 1)) {
			Tubes[tube]->Add_Direction((FacingType)facing);
		}
	}
}

bool Revalidate_Plan_Jumps(PlanResult const & plan, std::vector<Cell> const & starts)
{
	for (Corridor const & cor : plan.Corridors) {
		for (ObstacleJump const & jump : cor.UsedJumps) {
			bool const is_ew = (jump.Heading == 2 || jump.Heading == 6);
			if (jump.Kind == JumpKind::TRUSS_BRIDGE) {
				Cell const at(jump.Origin.X, jump.Origin.Y);
				auto spot = [&](int along, int row) { return(is_ew ? at + Cell(along, row) : at + Cell(row, along)); };
				int const last = jump.Span + 1;
				for (int row = 0; row < 3; row++) {
					for (int along = -1; along <= last + 1; along++) {
						bool const solid = (along <= 0 || along >= last);
						if (!Is_Open_For_Rail_Bridge(spot(along, row), solid ? jump.BankHeight : jump.BankHeight - 4, false, starts, !solid)) {
							return(false);
						}
					}
				}
				if (Find_Truss_Hut_Cell(at, is_ew, jump.Span, jump.BankHeight, starts) == CELL_NONE) {
					return(false);
				}
			} else if (jump.Kind == JumpKind::WATER_BRIDGE) {
				Cell const origin(jump.Origin.X, jump.Origin.Y);
				auto spot = [&](int along, int off) { return(is_ew ? origin + Cell(along, off) : origin + Cell(off, along)); };
				int const last = jump.Span + 1;
				for (int off = -2; off <= 2; off++) {
					for (int along = -1; along <= last + 1; along++) {
						bool const solid = (along <= 0 || along >= last);
						if (!Is_Open_For_Rail_Bridge(spot(along, off), solid ? jump.BankHeight : jump.BankHeight - 4, !solid, starts)) {
							return(false);
						}
					}
				}
				if (Find_Train_Bridge_Hut_Cell(origin, is_ew, jump.Span, jump.BankHeight, starts) == CELL_NONE) {
					return(false);
				}
			} else if (jump.Kind == JumpKind::RAIL_TUNNEL) {
				RMGTunnels::Spot m0{ is_ew ? (jump.Origin.X < jump.FarOrigin.X ? RMGRoads::WEST : RMGRoads::EAST)
					: (jump.Origin.Y < jump.FarOrigin.Y ? RMGRoads::NORTH : RMGRoads::SOUTH), jump.Origin.X, jump.Origin.Y };
				RMGTunnels::Spot m1{ RMGRoads::Opposite(m0.Side), jump.FarOrigin.X, jump.FarOrigin.Y };
				if (Look_At_Rail_Tunnel_Mouth(m0, starts) != jump.BankHeight || Look_At_Rail_Tunnel_Mouth(m1, starts) != jump.BankHeight) {
					return(false);
				}
			}
		}
	}
	return(true);
}

int Pick_Tunnel_Set(void)
{
	bool const has_lit = Scen->Theater != THEATER_BADLANDS && Is_Rail_Tunnel_Set_Loaded(HalfCliff::FURTHER_LIT_RAIL_TUNNELS);
	bool const has_stone = Is_Rail_Tunnel_Set_Loaded(HalfCliff::FURTHER_STONE_RAIL_TUNNELS);
	if (has_lit && has_stone) {
		return(Roll(0, 99) < 70 ? HalfCliff::FURTHER_LIT_RAIL_TUNNELS : HalfCliff::FURTHER_STONE_RAIL_TUNNELS);
	}
	if (has_lit) return(HalfCliff::FURTHER_LIT_RAIL_TUNNELS);
	if (has_stone) return(HalfCliff::FURTHER_STONE_RAIL_TUNNELS);
	return(-1);
}

} // namespace


void RMG_Clear_Planned_Rails(void)
{
	PlannedPlan.Clear();
	PlannedMask.clear();
	PlannedActive = false;
	HeldGround.clear();
}


bool RMG_Is_Planned_Rail(Cell const & cell)
{
	if (!PlannedActive || PlannedMask.empty() || !My_In_Radar(cell)) {
		return(false);
	}
	int const idx = Index(cell);
	return(idx >= 0 && (std::size_t)idx < PlannedMask.size() && (PlannedMask[(std::size_t)idx] & ~MASK_BESIDE) != 0);
}


// On a planned railway or on its right of way, where nothing may stand.
bool RMG_Is_By_Planned_Rail(Cell const & cell)
{
	if (!PlannedActive || PlannedMask.empty() || !My_In_Radar(cell)) {
		return(false);
	}
	int const idx = Index(cell);
	return(idx >= 0 && (std::size_t)idx < PlannedMask.size() && PlannedMask[(std::size_t)idx] != 0);
}


/*
 * Keeps towns, tech structures, half cliffs and bridges off a railway planned before them, by the mark all of them respect,
 * and gives the ground free again before the roads are laid, which cross it.
 */
void RMG_Hold_Rail_Ground(bool is_held)
{
	for (Cell const & cell : HeldGround) {
		bool is_by_house = Map[cell].Cell_Building() != NULL;
		for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell const next = Adjacent_Cell(cell, FacingType(dir));
			is_by_house = is_by_house || (My_In_Radar(next) && Map[next].Cell_Building() != NULL);
		}
		if (!is_by_house) {
			MapRegionClass::CellData::Clear_Inviolate(cell);		// The ring round a house stays closed.
		}
	}
	HeldGround.clear();
	if (!is_held || !PlannedActive) {
		return;
	}
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (RMG_Is_By_Planned_Rail(cell) && !MapRegionClass::Get_Cell_Data(cell).Inviolate) {
			MapRegionClass::CellData::Set_Inviolate(cell);
			HeldGround.push_back(cell);
		}
	}
}


bool RMG_Can_Road_Cross_Rail(Cell const & cell, int side)
{
	if (!PlannedActive || PlannedMask.empty() || !My_In_Radar(cell)) {
		return(true);
	}
	int const idx = Index(cell);
	if (idx < 0 || (std::size_t)idx >= PlannedMask.size()) {
		return(true);
	}
	unsigned char const bits = PlannedMask[(std::size_t)idx] & ~MASK_BESIDE;
	if (bits == 0) {
		return(true);
	}
	if ((bits & MASK_RESERVED) != 0) {
		return(false);
	}
	bool const road_along_x = RMGRoads::Is_Along_X(side);
	if ((bits & MASK_STRAIGHT_EW) != 0 && (bits & MASK_STRAIGHT_NS) == 0) {
		return(!road_along_x);		// NS road crosses EW rail
	}
	if ((bits & MASK_STRAIGHT_NS) != 0 && (bits & MASK_STRAIGHT_EW) == 0) {
		return(road_along_x);		// EW road crosses NS rail
	}
	return(false);
}


void RMG_Plan_Rail_Corridor(unsigned terrain_seed)
{
	RMG_Clear_Planned_Rails();
	if (!Is_Rail_Eligible()) {
		return;
	}

	Stream = Random2Class(terrain_seed ^ SEED_SALT);
	if (Scen->Theater != THEATER_BADLANDS && !Should_Generate(Roll(0, 99))) {
		return;
	}

	int const tunnel_further = Pick_Tunnel_Set();
	Grid grid;
	std::vector<Point> starts;
	std::vector<EdgePortal> portals;
	Build_Planning_Grid(grid, starts, portals, tunnel_further);

	PlanResult plan;
	if (!Plan_Corridor_For_Current_Map(grid, starts, portals, plan)) {
		DebugString("[RAILS] Phase A: no continuous corridor found, skipping\n");
		return;
	}

	PlannedPlan = std::move(plan);
	Populate_Planned_Mask(PlannedPlan);
	PlannedActive = true;
	DebugString("[RAILS] Phase A: planned %d corridor(s), %d nodes on primary\n",
		(int)PlannedPlan.Corridors.size(), (int)PlannedPlan.Corridors[0].Nodes.size());
}


void RMG_Lay_Rails(unsigned terrain_seed)
{
	if (!Is_Rail_Eligible()) {
		RMG_Clear_Planned_Rails();
		return;
	}

	// Deterministic gate check if Phase A skipped on probability roll.
	Stream = Random2Class(terrain_seed ^ SEED_SALT);
	if (Scen->Theater != THEATER_BADLANDS && !Should_Generate(Roll(0, 99))) {
		RMG_Clear_Planned_Rails();
		return;
	}

	int const tunnel_further = Pick_Tunnel_Set();
	Grid live_grid;
	std::vector<Point> starts;
	std::vector<EdgePortal> portals;
	Build_Planning_Grid(live_grid, starts, portals, tunnel_further);

	std::vector<Cell> const start_cells = Start_Cells();
	int const max_truss = RMGSymmetry::Copy_Count(Symmetry());

	PlanResult final_plan;
	if (PlannedActive && Validate_Plan(PlannedPlan, live_grid, starts, max_truss) && Revalidate_Plan_Jumps(PlannedPlan, start_cells)) {
		final_plan = PlannedPlan;
	} else {
		Point closed;
		if (PlannedActive && Find_Closed(PlannedPlan, live_grid, closed) && My_In_Radar(Cell(closed.X, closed.Y))) {
			CellClass const & cell = Map[Cell(closed.X, closed.Y)];
			DebugString("[RAILS] Phase B: the planned corridor is closed at %d,%d: tile %d, overlay %d, land %d, slope %d\n", closed.X, closed.Y,
				(int)cell.ITType, (int)cell.Overlay, (int)cell.Land_Type(), (int)cell.Ramp);
		}
		// Re-plan cleanly once against the post-road/post-tunnel terrain; abort with zero partial track if blocked.
		Stream = Random2Class(terrain_seed ^ (SEED_SALT ^ 0x1F2E3D4Cu));
		PlanResult replanned;
		if (Plan_Corridor_For_Current_Map(live_grid, starts, portals, replanned)
			&& Validate_Plan(replanned, live_grid, starts, max_truss)
			&& Revalidate_Plan_Jumps(replanned, start_cells)) {
			final_plan = std::move(replanned);
		}
	}

	RMG_Clear_Planned_Rails();
	if (!final_plan.Is_Valid()) {
		DebugString("[RAILS] Phase B: aborted cleanly (zero partial track)\n");
		return;
	}

	int stamped_tracks = 0;
	int stamped_slopes = 0;
	int stamped_truss = 0;
	int stamped_water = 0;
	int stamped_tunnels = 0;
	int stamped_crossings = 0;

	// Deduplicate shared jumps if any mirrored jump occurs only once.
	for (Corridor const & cor : final_plan.Corridors) {
		// 1. Stamp obstacle transitions first (bridges & PNW rail tunnels).
		for (ObstacleJump const & jump : cor.UsedJumps) {
			if (jump.Kind == JumpKind::TRUSS_BRIDGE) {
				Stamp_Truss_Bridge_Jump(jump, start_cells);
				stamped_truss++;
			} else if (jump.Kind == JumpKind::WATER_BRIDGE) {
				Stamp_Water_Bridge_Jump(jump, start_cells);
				stamped_water++;
			} else if (jump.Kind == JumpKind::RAIL_TUNNEL) {
				Stamp_Rail_Tunnel_Jump(jump);
				stamped_tunnels++;
			}
		}

		// 2. Stamp MonorailSlopes (NO track overlay on top!) and TRACKS01..12 overlays.
		for (TrackNode const & node : cor.Nodes) {
			Cell const at(node.At.X, node.At.Y);
			if (!My_In_Radar(at)) {
				continue;
			}
			Clear_Cell_Trees_And_Smudge(at);
			if (node.Kind == NodeKind::MONORAIL_SLOPE) {
				int const tile_id = (int)IsometricTileTypeClass::MonorailSlopes + node.RampOffset;
				Set_Tile(at, tile_id, 0);
				Protect_Rail_Cell(at, 2);
				stamped_slopes++;
			} else {
				OverlayType const ov = (OverlayType)((int)OVERLAY_TRAIN_01 + (node.Piece - 1));
				CellClass & cell = Map[at];
				cell.Overlay = ov;
				cell.OverlayData = 0;
				WallSight::Sync_Cell(at);
				cell.Recalc_Attributes();
				Protect_Rail_Cell(at, 1);
				stamped_tracks++;
				if (node.Kind == NodeKind::ROAD_CROSSING || live_grid.At(node.At.X, node.At.Y).Is_Road()) {
					stamped_crossings++;
				}
			}
		}
	}

	int stamped_catenary = 0;
	int stamped_rail_signals = 0;
	if (Scen != NULL && Scen->Theater == THEATER_TOKYO && TerrainTypeClass::From_Name("JPRC01") != TERRAIN_NONE) {
		std::vector<RailPropPlacement> const rail_props = Plan_Tokyo_Rail_Electrification(final_plan);
		for (RailPropPlacement const & rp : rail_props) {
			if (rp.TypeName == nullptr) continue;
			TerrainType const tid = TerrainTypeClass::From_Name(rp.TypeName);
			if (tid == TERRAIN_NONE || TerrainTypes[tid] == NULL) continue;
			Cell const at(rp.At.X, rp.At.Y);
			Cell const tc(rp.TrackCell.X, rp.TrackCell.Y);
			if (!My_In_Radar(at) || !Map.In_Local_Radar(at) || !My_In_Radar(tc)) continue;
			CellClass & cell = Map[at];
			if (rp.IsOverheadOnTrack) {
				if (cell.Land_Type() != LAND_RAILROAD || cell.Is_Overlay_Rail_Bridge() || cell.Cell_Terrain(false) != NULL) {
					continue;
				}
				new TerrainClass(TerrainTypes[tid], at);
				stamped_catenary++;
			} else {
				if (!cell.Is_Tile_Clear() || cell.Ramp != RAMP_NONE || cell.Overlay != OVERLAY_NONE
					|| cell.Cell_Occupier() != NULL || cell.Height != Map[tc].Height
					|| cell.IsUnderBridge || cell.IsBridgeDeck) {
					continue;
				}
				new TerrainClass(TerrainTypes[tid], at);
				stamped_rail_signals++;
			}
		}
	}

	DebugString("[RAILS] Phase B: stamped %d corridor(s) (loop=%d), tracks=%d slopes=%d crossings=%d truss=%d water_bridges=%d tunnels=%d catenary=%d signals=%d\n",
		(int)final_plan.Corridors.size(), final_plan.Corridors[0].IsClosedLoop ? 1 : 0,
		stamped_tracks, stamped_slopes, stamped_crossings, stamped_truss, stamped_water, stamped_tunnels,
		stamped_catenary, stamped_rail_signals);
}
