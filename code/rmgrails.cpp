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
#include "elevrail.h"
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
#include "rmgcity.h"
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

bool Is_Tokyo_Theater(void)
{
	return(Scen != NULL && Scen->Theater == THEATER_TOKYO);
}

int Active_Start_Clearance(void)
{
	return(Is_Tokyo_Theater() ? TOKYO_START_CLEARANCE : START_CLEARANCE);
}

bool Is_Tokyo_Sidewalk_Pavement(CellClass const & cell)
{
	return(cell.Is_Tile_Pavement()
		|| cell.Is_Tile_Misc_Pavement()
		|| Is_In_Tiles(cell, IsometricTileTypeClass::ClearToPaveLat, LAT_TILES));
}

bool Has_ElevRail_Overlays(void)
{
	return(OverlayTypes.Count() > OVERLAY_ELEVRAIL_RAMP
		&& OverlayTypes[OVERLAY_ELEVRAIL_HALF] != NULL
		&& OverlayTypes[OVERLAY_ELEVRAIL_MAX] != NULL
		&& OverlayTypes[OVERLAY_ELEVRAIL_RAMP] != NULL);
}

bool Is_ElevRail_Tunnel_Set_Loaded(int further)
{
	if (Scen == NULL || !HalfCliff::Is_ElevRail_Tunnel(further)) {
		return(false);
	}
	if (IsometricTileTypeClass::FurtherSetCounts[further] < TunnelSet::FLOORS) {
		return(false);
	}
	for (int floor = 0; floor < TunnelSet::FLOORS; floor++) {
		int const tile_id = HalfCliff::FURTHER_SETS[further].FirstTile + floor;
		if (tile_id < 0 || tile_id >= IsometricTileTypes.Count()) {
			return(false);
		}
		IsometricTileTypeClass * type = IsometricTileTypes[tile_id];
		if (type == NULL || !type->Load_Tile_Image() || type->Width != 3 || type->Height != 3) {
			return(false);
		}
	}
	return(true);
}

int Edge_Of_Half_Cliff(CellClass const & ground)
{
	constexpr struct { int First; int Side; } STRAIGHTS[RMGRoads::SIDES] = {
		{ 4, RMGRoads::SOUTH }, { 14, RMGRoads::EAST }, { 22, RMGRoads::NORTH }, { 34, RMGRoads::WEST }
	};
	if (IsometricTileTypeClass::HalfCliffSet == ISOTILE_INVALID || IsometricTileTypeClass::HalfCliffSetCount <= 0) {
		return(RMGRoads::NO_SIDE);
	}
	int const piece = (int)ground.ITType - (int)IsometricTileTypeClass::HalfCliffSet;
	if (piece < 0 || piece >= IsometricTileTypeClass::HalfCliffSetCount) {
		return(RMGRoads::NO_SIDE);
	}
	for (auto const & s : STRAIGHTS) {
		if (piece >= s.First && piece < s.First + RMGRoads::SIDES) {
			return(s.Side);
		}
	}
	return(RMGRoads::NO_SIDE);
}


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
	if (Nearest(c, starts) < Active_Start_Clearance()) {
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
	grid.Jumps.push_back(Reverse_Jump(fwd));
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
	return(Nearest(at(TunnelSet::OUTSIDE, 1), starts) >= Active_Start_Clearance() ? low : -1);
}

// Validates a 3x3 level-base MouthClass::ELEVRAIL tunnel mouth (Tokyo Style D TKTUND +4 Set 221 / HKTUND +2 Set 222)
// mirroring plantunnel.cpp:417-540. Returns low base height or -1 if invalid.
int Look_At_ElevRail_Tunnel_Mouth(RMGTunnels::Spot const & spot, int drop, std::vector<Cell> const & starts, int start_clearance)
{
	auto at = [&](int out, int along) {
		RMGRoads::Offset const off = RMGTunnels::Cell_Of(spot.Side, out, along);
		return(Cell(spot.X + off.X, spot.Y + off.Y));
	};
	auto edge_of = [&](CellClass const & ground) {
		return(drop == HalfCliff::LEVELS ? Edge_Of_Half_Cliff(ground) : Edge_Of_Cliff(ground));
	};

	Cell const rim0 = at(0, 0);
	if (!My_In_Radar(rim0)) {
		return(-1);
	}
	int const high = Map[rim0].Height;
	int const low = high - drop;
	if (low < 0) {
		return(-1);
	}
	int const stone = (spot.Side == RMGRoads::EAST || spot.Side == RMGRoads::SOUTH) ? 1 : 0;

	// 1. Straight 3-cell cliff/half-cliff face at out=0 (height=high) and foot out=1 (height=low).
	for (int along = 0; along < 3; along++) {
		Cell const cr = at(0, along);
		Cell const cf = at(1, along);
		if (!My_In_Radar(cr) || !Map.In_Local_Radar(cr) || !My_In_Radar(cf) || !Map.In_Local_Radar(cf)) {
			return(-1);
		}
		if (edge_of(Map[cr]) != spot.Side || Map[cr].Height != high || !Is_Bare_Cell(Map[cr]) || Is_Wet(Map[cr])) {
			return(-1);
		}
		if (Map[cf].Height != low || !Is_Bare_Cell(Map[cf]) || Is_Wet(Map[cf])) {
			return(-1);
		}
		if (stone > 0 && edge_of(Map[cf]) != spot.Side) {
			return(-1);
		}
	}

	// 2. Solid plateau behind the rim (out = -1, along = 0..2).
	for (int along = 0; along < 3; along++) {
		Cell const cb = at(-1, along);
		if (!My_In_Radar(cb) || Map[cb].Height < high || Is_Wet(Map[cb])) {
			return(-1);
		}
	}

	// 3. Low-side 3x3 mouth footprint (out = 1..2) + clear flat approach (out = 3..4, along = 1).
	bool const is_tokyo = Is_Tokyo_Theater();
	for (int along = 0; along < 3; along++) {
		for (int out = stone + 1; out <= 2; out++) {
			Cell const cell = at(out, along);
			if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell)) {
				return(-1);
			}
			CellClass const & ground = Map[cell];
			bool const open_tile = ground.Is_Tile_Clear() || (is_tokyo && Is_Tokyo_Sidewalk_Pavement(ground));
			if (!open_tile || ground.Ramp != RAMP_NONE || ground.Height != low || !Is_Bare_Cell(ground)
				|| Is_Wet(ground) || RMG_Is_In_Town(cell) || Is_Farm_Or_Harbor(cell)
				|| (is_tokyo && (RMG_Is_Tokyo_Park_Cell(cell.X, cell.Y) || RMG_Is_Tokyo_Plaza_Cell(cell.X, cell.Y)))) {
				return(-1);
			}
		}
	}
	for (int out = 3; out <= 4; out++) {
		Cell const cell = at(out, 1);
		if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell)) {
			return(-1);
		}
		CellClass const & ground = Map[cell];
		bool const open_tile = ground.Is_Tile_Clear() || (is_tokyo && Is_Tokyo_Sidewalk_Pavement(ground));
		if (!open_tile || ground.Ramp != RAMP_NONE || ground.Height != low || !Is_Bare_Cell(ground)
			|| Is_Wet(ground) || Is_Land_Closed(ground.Land_Type())
			|| RMG_Is_In_Town(cell) || Is_Farm_Or_Harbor(cell)) {
			return(-1);
		}
	}

	return(Nearest(at(3, 1), starts) >= start_clearance ? low : -1);
}

// Discovers straight, lateral-offset (|across| <= 12, |across| <= len - 4), and L-bend corner
// Style D rail tunnels (TKTUND +4 / HKTUND +2) with solid dry hill coverage along every underground step.
void Discover_ElevRail_Tunnel_Jumps(
	Grid const & grid,
	std::vector<Cell> const & starts,
	int further,
	int drop,
	int required_low,
	int start_clearance,
	std::vector<ObstacleJump> & out_jumps)
{
	if (!Is_ElevRail_Tunnel_Set_Loaded(further)) {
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
		int const side = (drop == HalfCliff::LEVELS) ? Edge_Of_Half_Cliff(*cptr) : Edge_Of_Cliff(*cptr);
		if (side == RMGRoads::NO_SIDE) {
			continue;
		}
		RMGTunnels::Spot const spot{ side, cptr->CellID.X, cptr->CellID.Y };
		int const low = Look_At_ElevRail_Tunnel_Mouth(spot, drop, starts, start_clearance);
		if (low >= 0 && (required_low < 0 || low == required_low)) {
			mouths.push_back({ spot, low });
		}
	}

	for (std::size_t i = 0; i < mouths.size(); ++i) {
		SeenMouth const & first = mouths[i];
		RMGRoads::Offset const in0 = RMGTunnels::Cell_Of(first.At.Side, 1, 1);
		Point const enter0{ first.At.X + in0.X, first.At.Y + in0.Y };
		RMGRoads::Offset const ap0 = RMGTunnels::Cell_Of(first.At.Side, 3, 1);
		Cell const entry(first.At.X + ap0.X, first.At.Y + ap0.Y);
		if (!grid.In_Bounds(entry.X, entry.Y)) {
			continue;
		}
		int const in_h = Opposite(Side_To_Heading(first.At.Side));
		bool const first_is_x = (in_h == 2 || in_h == 6);

		for (std::size_t j = i + 1; j < mouths.size(); ++j) {
			SeenMouth const & last = mouths[j];
			if (last.Low != first.Low) {
				continue;
			}
			RMGRoads::Offset const in1 = RMGTunnels::Cell_Of(last.At.Side, 1, 1);
			Point const enter1{ last.At.X + in1.X, last.At.Y + in1.Y };
			RMGRoads::Offset const ap1 = RMGTunnels::Cell_Of(last.At.Side, 3, 1);
			Cell const exit(last.At.X + ap1.X, last.At.Y + ap1.Y);
			if (!grid.In_Bounds(exit.X, exit.Y)) {
				continue;
			}

			std::vector<int> steps;
			bool is_corner = false;
			int extra_cost = 0;
			if (((first.At.Side & 3) ^ 2) == (last.At.Side & 3)) {
				if (!Build_ElevRail_Offset_Tube_Steps(enter0, first.At.Side, enter1, last.At.Side, steps)) {
					continue;
				}
				int const across = first_is_x ? std::abs(enter1.Y - enter0.Y) : std::abs(enter1.X - enter0.X);
				extra_cost = across * 2;
			} else if ((first.At.Side & 1) != (last.At.Side & 1)) {
				if (!Build_ElevRail_Corner_Tube_Steps(enter0, first.At.Side, enter1, last.At.Side, steps)) {
					continue;
				}
				is_corner = true;
				extra_cost = 10;
			} else {
				continue;
			}

			// Verify dry hill cover >= first.Low + drop along every underground step (3x3 roof in interior).
			bool hill_ok = true;
			Cell cur(enter0.X, enter0.Y);
			int const nsteps = (int)steps.size();
			for (int si = 0; si < nsteps && hill_ok; ++si) {
				cur = Adjacent_Cell(cur, (FacingType)steps[(std::size_t)si]);
				int const step_num = si + 1;
				if (step_num >= nsteps) {
					break;
				}
				if (!My_In_Radar(cur) || Map[cur].Height < first.Low + drop || Is_Wet(Map[cur])) {
					hill_ok = false;
					break;
				}
				if (step_num >= 2 && step_num <= nsteps - 2) {
					for (int dy = -1; dy <= 1 && hill_ok; ++dy) {
						for (int dx = -1; dx <= 1 && hill_ok; ++dx) {
							Cell const over = cur + Cell(dx, dy);
							if (!My_In_Radar(over) || Map[over].Height < first.Low + drop || Is_Wet(Map[over])) {
								hill_ok = false;
							}
						}
					}
				}
			}
			if (!hill_ok || cur.X != enter1.X || cur.Y != enter1.Y) {
				continue;
			}

			int const exit_h = Side_To_Heading(last.At.Side);
			ObstacleJump jump;
			jump.Kind = JumpKind::ELEVRAIL_TUNNEL;
			jump.Entry = Point{ entry.X, entry.Y };
			jump.Exit = Point{ exit.X, exit.Y };
			jump.Heading = in_h;
			jump.ExitHeading = (exit_h != in_h) ? exit_h : -1;
			jump.BankHeight = first.Low;
			jump.Span = nsteps;
			jump.Cost = 10 * (nsteps + 4) + 22 + extra_cost;
			jump.Extra = further;
			jump.Drop = drop;
			jump.Origin = Point{ first.At.X, first.At.Y };
			jump.FarOrigin = Point{ last.At.X, last.At.Y };
			jump.TubeStepsFwd = std::move(steps);
			out_jumps.push_back(std::move(jump));
		}
	}
}

void Find_ElevRail_Tunnel_Jumps(
	Grid & grid,
	std::vector<Cell> const & starts,
	int further,
	int drop,
	int required_low,
	int start_clearance)
{
	std::vector<ObstacleJump> found;
	Discover_ElevRail_Tunnel_Jumps(grid, starts, further, drop, required_low, start_clearance, found);
	for (ObstacleJump const & jump : found) {
		Register_Jump_Pair(grid, jump);
	}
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

void Build_Planning_Grid(
	Grid & grid,
	std::vector<Point> & out_starts,
	std::vector<EdgePortal> & out_portals,
	int tunnel_further,
	std::vector<Point> const * exclude_cells = nullptr)
{
	int const side = std::min((int)MapCellStride, Map.PlayRect.Width + Map.PlayRect.Height + 2);
	grid.Resize(side, side);
	out_starts.clear();
	out_portals.clear();

	bool const is_tokyo = Is_Tokyo_Theater();
	int const start_clearance = Active_Start_Clearance();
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

	if (exclude_cells != nullptr) {
		for (Point const & ep : *exclude_cells) {
			block_box(Cell(ep.X, ep.Y), SELF_GAP_CHEBYSHEV - 1);
		}
	}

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
			if (is_tokyo && (RMG_Is_Tokyo_Park_Cell(x, y) || RMG_Is_Tokyo_Plaza_Cell(x, y) || RMG_Is_Tokyo_Silo_Pad_Cell(x, y)
				|| IsometricTileTypeClass::Further_Set(cell.ITType) == HalfCliff::FURTHER_QUARANTINE_PAD)) {
				block_box(at, 0);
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

			if (Nearest(at, start_cells) < start_clearance || extra_blocked[(std::size_t)(y * side + x)] != 0) {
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

			// Road check: allow only clean straight flat EW or NS road cells for orthogonal crossing
			// (on Tokyo, urban PaveTile sidewalks are open ground, not vehicular roadways).
			if (Is_Road(at) && !(is_tokyo && Is_Tokyo_Sidewalk_Pavement(cell))) {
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
					if (My_In_Radar(adj) && Map[adj].Land_Type() == LAND_ROAD && !(is_tokyo && Is_Tokyo_Sidewalk_Pavement(Map[adj]))) {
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

	// Discover cardinal obstacle transitions (bridges and rail tunnels).
	Find_Truss_Bridge_Jumps(grid, start_cells);
	Find_Water_Bridge_Jumps(grid, start_cells);
	if (is_tokyo) {
		Find_ElevRail_Tunnel_Jumps(grid, start_cells, HalfCliff::FURTHER_TOKYO_RAIL_TUN_MAX, ElevRail::MAX_LEVELS, -1, start_clearance);
		Find_ElevRail_Tunnel_Jumps(grid, start_cells, HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF, ElevRail::HALF_LEVELS, -1, start_clearance);
		if (!Is_ElevRail_Tunnel_Set_Loaded(HalfCliff::FURTHER_TOKYO_RAIL_TUN_MAX)) {
			Find_Rail_Tunnel_Jumps(grid, start_cells, tunnel_further);
		}
	} else {
		Find_Rail_Tunnel_Jumps(grid, start_cells, tunnel_further);
	}
}

// Constant-world-Z (+4 ERAILM over base, +2 ERAILH over base+2, TRACKS over base+4) viaduct planning grid for Tokyo.
// Spans cleanly over NRD2/NRD1 avenues, flat 0-level canals/rivers, 2-level terrain, and Style D TKTUND/HKTUND ridges.
void Build_Tokyo_Viaduct_Grid(
	Grid & grid,
	std::vector<Point> & out_starts,
	std::vector<EdgePortal> & out_portals,
	int & out_deck_z,
	std::vector<Point> const * exclude_cells = nullptr)
{
	int const side = std::min((int)MapCellStride, Map.PlayRect.Width + Map.PlayRect.Height + 2);
	grid.Resize(side, side);
	out_starts.clear();
	out_portals.clear();

	std::vector<Cell> const start_cells = Start_Cells();
	for (Cell const & s : start_cells) {
		out_starts.push_back(Point{ s.X, s.Y });
	}

	// Choose constant world deck Z = base + 4 using the map's primary urban ground height.
	int const base_h = RandomMapGen.CellHeight;
	int const deck_z = base_h + ElevRail::MAX_LEVELS;
	out_deck_z = deck_z;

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

	if (exclude_cells != nullptr) {
		for (Point const & ep : *exclude_cells) {
			block_box(Cell(ep.X, ep.Y), SELF_GAP_CHEBYSHEV - 1);
		}
	}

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
			if (RMG_Is_Tokyo_Park_Cell(x, y) || RMG_Is_Tokyo_Plaza_Cell(x, y) || RMG_Is_Tokyo_Silo_Pad_Cell(x, y)
				|| IsometricTileTypeClass::Further_Set(cell.ITType) == HalfCliff::FURTHER_QUARANTINE_PAD) {
				block_box(at, 0);
			}
			if (Is_Farm_Or_Harbor(at) || cell.Is_Tile_High_Bridge() || cell.IsUnderBridge || cell.IsBridgeDeck
				|| Overlay_Is_Any_Low_Bridge(cell.Overlay) || IsometricTileTypeClass::Tunnel_At(cell.ITType).Is_Tunnel()) {
				block_box(at, 1);
			}
		}
	}

	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			Cell const at(x, y);
			if (!My_In_Radar(at)) {
				continue;
			}
			CellClass const & cell = Map[at];
			CellInfo & info = grid.At(x, y);
			info.Flags = FLAG_IN_RADAR;
			if (Map.In_Local_Radar(at)) {
				info.Flags |= FLAG_PLAYABLE;
			}
			info.Height = (signed char)deck_z;
			info.Ramp = 0;

			if (Nearest(at, start_cells) < TOKYO_START_CLEARANCE || extra_blocked[(std::size_t)(y * side + x)] != 0) {
				info.Flags |= FLAG_BLOCKED;
				continue;
			}
			if (cell.IsWaypoint || cell.Ramp != RAMP_NONE || cell.Overlay != OVERLAY_NONE
				|| cell.IsUnderBridge || cell.IsBridgeDeck || cell.WasUnderBridge
				|| cell.Land_Type() == LAND_WALL || cell.Land_Type() == LAND_TUNNEL || cell.Land_Type() == LAND_RAILROAD) {
				info.Flags |= FLAG_BLOCKED;
				continue;
			}
			if (cell.Cell_Occupier() != NULL && !Is_Non_Tiberium_Tree_Only(cell)) {
				info.Flags |= FLAG_BLOCKED;
				continue;
			}

			int const lift = deck_z - (int)cell.Height;
			if (lift != 0 && lift != ElevRail::HALF_LEVELS && lift != ElevRail::MAX_LEVELS) {
				info.Flags |= FLAG_BLOCKED;
				continue;
			}

			bool const wet = Is_Wet(cell);
			bool const cliff = cell.Is_Tile_Cliff() || cell.Is_Half_Cliff_Rock() || cell.Is_Tile_Destroyable_Cliff() || cell.Land_Type() == LAND_ROCK;
			bool const road = Is_Road(at) && !Is_Tokyo_Sidewalk_Pavement(cell);

			if (lift == 0) {
				// Ground-level section on a base+4 plateau: dry flat non-cliff ground; allow straight orthogonal road crossings.
				if (wet || cliff || cell.Is_Tile_Creek() || cell.Land_Type() == LAND_BEACH) {
					info.Flags |= FLAG_BLOCKED;
					continue;
				}
				if (road) {
					bool is_ew = false;
					bool is_ns = false;
					if (Is_Straight_Crossing_Road(at, is_ew, is_ns)) {
						info.Flags |= is_ew ? FLAG_ROAD_EW : FLAG_ROAD_NS;
					} else {
						info.Flags |= FLAG_BLOCKED;
						continue;
					}
				}
				info.ViaductLift = 0;
				info.ViaductUnder = VIADUCT_UNDER_GROUND;
			} else {
				info.ViaductLift = static_cast<unsigned char>(lift);
				if (wet) {
					info.ViaductUnder = VIADUCT_UNDER_WATER;
				} else if (road) {
					info.ViaductUnder = VIADUCT_UNDER_ROAD;
				} else if (cliff) {
					info.ViaductUnder = VIADUCT_UNDER_CLIFF;
				} else {
					info.ViaductUnder = VIADUCT_UNDER_GROUND;
				}
			}

			if (cell.Cell_Occupier() != NULL) {
				info.Penalty = (unsigned char)std::min(255, (int)info.Penalty + 3);
			}
		}
	}

	// Discover edge portals extending EDGE_EXTEND cells past In_Local_Radar on open flat ground.
	constexpr int CARD_HEADINGS[4] = { 0, 2, 4, 6 };
	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			CellInfo const & inner = grid.At(x, y);
			if (!inner.Has(FLAG_PLAYABLE) || !inner.Is_Flat_Open() || inner.ViaductUnder != VIADUCT_UNDER_GROUND) {
				continue;
			}
			for (int s = 0; s < 4; s++) {
				int const out_h = CARD_HEADINGS[s];
				int const bx = x + DX[out_h];
				int const by = y + DY[out_h];
				if (!grid.In_Bounds(bx, by) || grid.At(bx, by).Has(FLAG_PLAYABLE)) {
					continue;
				}
				bool edge_ok = true;
				for (int k = 1; k <= EDGE_EXTEND && edge_ok; k++) {
					int const ex = x + DX[out_h] * k;
					int const ey = y + DY[out_h] * k;
					if (!grid.In_Bounds(ex, ey)) {
						edge_ok = false;
						break;
					}
					CellInfo const & einfo = grid.At(ex, ey);
					if (einfo.Has(FLAG_PLAYABLE) || !einfo.Is_Flat_Open()
						|| einfo.ViaductUnder != VIADUCT_UNDER_GROUND || einfo.ViaductLift != inner.ViaductLift) {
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

	// Register Style D TKTUND (+4) and HKTUND (+2) tunnel jumps through ridges rising above deck_z.
	Find_ElevRail_Tunnel_Jumps(grid, start_cells, HalfCliff::FURTHER_TOKYO_RAIL_TUN_MAX, ElevRail::MAX_LEVELS, deck_z, TOKYO_START_CLEARANCE);
	Find_ElevRail_Tunnel_Jumps(grid, start_cells, HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF, ElevRail::HALF_LEVELS, deck_z, TOKYO_START_CLEARANCE);

	// Also allow +4 ERAILM viaducts to descend via 8-cell/4-cell parabolic ERAILR ramps to base_h (or base_h+2)
	// to bore Style D TKTUND (4->8) / HKTUND (4->6, 6->8) hill tunnels and climb back up to deck_z.
	{
		std::vector<ObstacleJump> low_tunnels;
		Discover_ElevRail_Tunnel_Jumps(grid, start_cells, HalfCliff::FURTHER_TOKYO_RAIL_TUN_MAX, ElevRail::MAX_LEVELS, base_h, TOKYO_START_CLEARANCE, low_tunnels);
		Discover_ElevRail_Tunnel_Jumps(grid, start_cells, HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF, ElevRail::HALF_LEVELS, base_h, TOKYO_START_CLEARANCE, low_tunnels);
		Discover_ElevRail_Tunnel_Jumps(grid, start_cells, HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF, ElevRail::HALF_LEVELS, base_h + ElevRail::HALF_LEVELS, TOKYO_START_CLEARANCE, low_tunnels);
		std::stable_sort(low_tunnels.begin(), low_tunnels.end(), [](ObstacleJump const & a, ObstacleJump const & b) {
			return(a.Cost < b.Cost);
		});

		// Track cells claimed as ramp corridors (so a carved 3-cell vestibule never clobbers another tunnel's ramp).
		std::vector<unsigned char> ramp_claim(grid.Cells.size(), 0);
		int added_low = 0;
		int last_cost = -1;
		for (ObstacleJump const & tj : low_tunnels) {
			// Only stop at a cost tier boundary so symmetric tunnel pairs (identical cost) are never split.
			if (added_low >= 48 && tj.Cost != last_cost) break;
			int const low_z = tj.BankHeight;
			int const delta_z = deck_z - low_z;
			int const ramp_len = (delta_z == ElevRail::MAX_LEVELS) ? 8 : ((delta_z == ElevRail::HALF_LEVELS) ? 4 : 0);
			if (ramp_len == 0) continue;

			int const side0 = Heading_To_Side(Opposite(tj.Heading));
			int const side1 = Heading_To_Side(tj.Effective_Exit_Heading());
			auto mouth_ramp_ok = [&](Point const & origin, int side) -> bool {
				for (int out = 3; out <= 6 + ramp_len; ++out) {
					RMGRoads::Offset const off = RMGTunnels::Cell_Of(side, out, 1);
					int const cx = origin.X + off.X;
					int const cy = origin.Y + off.Y;
					if (!grid.In_Bounds(cx, cy)) return(false);
					CellInfo const & ci = grid.At(cx, cy);
					if (!ci.Has(FLAG_PLAYABLE) || !ci.Is_Flat_Open() || ci.Is_Road()
						|| ci.ViaductUnder != VIADUCT_UNDER_GROUND) {
						return(false);
					}
					if (!My_In_Radar(Cell(cx, cy)) || (int)Map[Cell(cx, cy)].Height != low_z) {
						return(false);
					}
					if (out <= 5) {
						if (ramp_claim[(std::size_t)grid.Index(cx, cy)] != 0) return(false);
						if ((int)ci.Height != deck_z && (int)ci.Height != low_z) return(false);
					} else {
						if ((int)ci.Height != deck_z || (int)ci.ViaductLift != delta_z) return(false);
					}
				}
				return(true);
			};

			if (!mouth_ramp_ok(tj.Origin, side0) || !mouth_ramp_ok(tj.FarOrigin, side1)) {
				continue;
			}
			auto carve_vestibule = [&](Point const & origin, int side) {
				for (int out = 3; out <= 5; ++out) {
					RMGRoads::Offset const off = RMGTunnels::Cell_Of(side, out, 1);
					CellInfo & ci = grid.At(origin.X + off.X, origin.Y + off.Y);
					ci.Height = static_cast<signed char>(low_z);
					ci.ViaductLift = 0;
					ci.ViaductUnder = VIADUCT_UNDER_GROUND;
				}
				for (int out = 6; out <= 6 + ramp_len; ++out) {
					RMGRoads::Offset const off = RMGTunnels::Cell_Of(side, out, 1);
					ramp_claim[(std::size_t)grid.Index(origin.X + off.X, origin.Y + off.Y)] = 1;
				}
			};
			carve_vestibule(tj.Origin, side0);
			carve_vestibule(tj.FarOrigin, side1);
			Register_Jump_Pair(grid, tj);
			last_cost = tj.Cost;
			added_low++;
		}
	}

	// Register mid-corridor parabolic ERAILR ramp transitions (8-cell 0<->4 full and 4-cell 2<->4 / 0<->2 half).
	Add_Viaduct_Ramp_Jumps(grid);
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

bool Try_Plan_Asymmetric(Grid const & grid, std::vector<Point> const & starts, std::vector<EdgePortal> const & portals, PlanResult & out_plan, int start_clearance = START_CLEARANCE)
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
		if (Validate_Plan(candidate, grid, starts, 1, start_clearance)) {
			out_plan = std::move(candidate);
			return(true);
		}
	}
	return(false);
}

bool Try_Plan_Rot180(Grid const & grid, std::vector<Point> const & starts, std::vector<EdgePortal> const & portals, PlanResult & out_plan, int start_clearance = START_CLEARANCE)
{
	int const center_sum = Symmetry_Sum();
	std::vector<EdgePortal> const spaced = Pick_Spaced_Portals(portals);
	std::vector<int> const parts = Parts_Of(grid);
	auto same_part = [&](Point const & a, Point const & b) {
		if (!grid.In_Bounds(a.X, a.Y) || !grid.In_Bounds(b.X, b.Y)) return(false);
		int const pa = parts[(std::size_t)grid.Index(a.X, a.Y)];
		return(pa >= 0 && pa == parts[(std::size_t)grid.Index(b.X, b.Y)]);
	};
	bool const is_tokyo = Is_Tokyo_Theater();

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
			if (is_tokyo) {
				targets.push_back({ Point{ center_sum / 2, center_sum / 2 + 1 }, 1 });	// NE into (S/2+1, S/2)
			}
		}

		int tries = 0;
		int const max_center_tries = is_tokyo ? 16 : 12;
		for (EdgePortal const & p : spaced) {
			if (p.Outer.X + p.Outer.Y >= center_sum - 6) {
				continue;
			}
			for (CenterTarget const & tgt : targets) {
				if (tries >= max_center_tries) {
					break;
				}
				if (!grid.In_Bounds(tgt.At.X, tgt.At.Y) || !grid.At(tgt.At.X, tgt.At.Y).Is_Flat_Open()) {
					continue;
				}
				if (is_tokyo && !same_part(p.Outer, tgt.At)) {
					continue;
				}
				tries++;
				if (!is_tokyo && !same_part(p.Outer, tgt.At)) {
					continue;
				}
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
				if (Validate_Plan(candidate, grid, starts, 2, start_clearance)) {
					out_plan = std::move(candidate);
					return(true);
				}
			}
		}

		// Tokyo: when dead-center (S/2, S/2) is covered by a central hill/river, allow a self-symmetric
		// tunnel or bridge jump straddling (S/2, S/2), plus a small deterministic spiral of near-center
		// paired crossings (stitched as a tight symmetric loop or parallel pair if center is blocked).
		if (is_tokyo) {
			int jump_tries = 0;
			for (ObstacleJump const & cj : grid.Jumps) {
				if (jump_tries >= 8) break;
				if (cj.Kind == JumpKind::VIADUCT_RAMP || cj.Heading != cj.Effective_Exit_Heading()) continue;
				if (cj.Entry.X + cj.Entry.Y >= center_sum) continue;
				if (RMGSymmetry::Transform_Cell(cj.Entry, center_sum, RMGSymmetry::Mode::Rot180, 1) != cj.Exit) continue;
				for (EdgePortal const & p : spaced) {
					if (jump_tries >= 8) break;
					if (p.Outer.X + p.Outer.Y >= center_sum - 6 || !same_part(p.Outer, cj.Entry)) continue;
					jump_tries++;
					SearchBounds bounds;
					bounds.RestrictHalfPlane = true;
					bounds.KeepLowerSum = true;
					bounds.CenterSum = center_sum;
					bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
					bounds.AllowStart = p.Outer;
					bounds.AllowGoal = cj.Entry;
					bounds.ExemptRadius = 3;
					bounds.MaxTrussJumps = 1;
					bounds.MaxExpansions = 35000;

					Corridor half;
					if (!Plan_Path(grid, p.Outer, p.InHeading, cj.Entry, cj.Heading, MIN_STRAIGHT_RUN, bounds, half.Nodes, half.UsedJumps, 0)) {
						continue;
					}
					if (half.Nodes.empty()) {
						continue;
					}
					NodeKind const tail_kind = half.Nodes.back().Kind;
					if (tail_kind != NodeKind::FLAT && tail_kind != NodeKind::ELEVRAIL_MAX && tail_kind != NodeKind::ELEVRAIL_HALF) {
						continue;
					}
					half.Nodes.back().Kind = NodeKind::OBSTACLE_ENTRY;
					half.Nodes.back().JumpIndex = (int)half.UsedJumps.size();
					half.UsedJumps.push_back(cj);

					Corridor second = Reverse_Corridor(Mirror_Corridor(half, center_sum, RMGSymmetry::Mode::Rot180, 1));
					int const jump_base = (int)half.UsedJumps.size();
					for (ObstacleJump const & sj : second.UsedJumps) {
						half.UsedJumps.push_back(sj);
					}
					for (TrackNode sn : second.Nodes) {
						if (sn.JumpIndex >= 0) sn.JumpIndex += jump_base;
						half.Nodes.push_back(sn);
					}
					PlanResult candidate;
					candidate.Corridors.push_back(std::move(half));
					if (Validate_Plan(candidate, grid, starts, 2, start_clearance)) {
						out_plan = std::move(candidate);
						return(true);
					}
				}
			}
		}
	}

	// 2. Secondary: ONE 180-degree symmetric closed loop crossing the seam x + y == center_sum.
	if (!is_tokyo) {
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
			if (!same_part(p, q)) {
				continue;
			}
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
			if (Validate_Plan(candidate, grid, starts, 2, start_clearance)) {
				out_plan = std::move(candidate);
				return(true);
			}
		}
	} else {
		// Tokyo: deterministic outward scan from near (S/2, S/2) along seam c += 2, up to 16 tries,
		// headings {3->7, 2->6, 4->0} in upper half-plane + KeepLowerSum fallback {7->3, 6->2, 0->4}.
		std::vector<Point> seam_pts;
		for (int c = center_sum / 2 + 4; c < grid.Width - 6; c += 2) {
			int const y = center_sum - c;
			if (!grid.In_Bounds(c, y)) {
				continue;
			}
			Point const p{ c, y };
			Point const q = RMGSymmetry::Transform_Cell(p, center_sum, RMGSymmetry::Mode::Rot180, 1);
			if (!grid.In_Bounds(q.X, q.Y) || !same_part(p, q)) {
				continue;
			}
			if (grid.At(p.X, p.Y).Has(FLAG_PLAYABLE) && grid.At(p.X, p.Y).Is_Flat_Open() && !grid.At(p.X, p.Y).Is_Road()
				&& grid.At(q.X, q.Y).Has(FLAG_PLAYABLE) && grid.At(q.X, q.Y).Is_Flat_Open() && !grid.At(q.X, q.Y).Is_Road()) {
				seam_pts.push_back(p);
			}
		}
		Shuffle_Vec(seam_pts);
		constexpr int UPPER_HEADS[3][2] = { { 3, 7 }, { 2, 6 }, { 4, 0 } };
		constexpr int LOWER_HEADS[3][2] = { { 7, 3 }, { 6, 2 }, { 0, 4 } };
		int tries = 0;
		for (int pass = 0; pass < 2 && tries < 16; ++pass) {
			bool const keep_lower = (pass == 1);
			auto const & heads = keep_lower ? LOWER_HEADS : UPPER_HEADS;
			for (std::size_t si = 0; si < seam_pts.size() && tries < 16; ++si) {
				Point const p = seam_pts[si];
				Point const q = RMGSymmetry::Transform_Cell(p, center_sum, RMGSymmetry::Mode::Rot180, 1);
				tries++;
				for (int hi = 0; hi < 3; ++hi) {
					SearchBounds bounds;
					bounds.RestrictHalfPlane = true;
					bounds.KeepLowerSum = keep_lower;
					bounds.CenterSum = center_sum;
					bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
					bounds.AllowStart = p;
					bounds.AllowGoal = q;
					bounds.ExemptRadius = 3;
					bounds.MaxTrussJumps = 1;
					bounds.MaxExpansions = 35000;

					Corridor half;
					if (!Plan_Path(grid, p, heads[hi][0], q, heads[hi][1], MIN_STRAIGHT_RUN, bounds, half.Nodes, half.UsedJumps, 0)) {
						continue;
					}
					Corridor mirror = Mirror_Corridor(half, center_sum, RMGSymmetry::Mode::Rot180, 1);
					if (!Join_Corridors(half, mirror, true)) {
						continue;
					}
					PlanResult candidate;
					candidate.Corridors.push_back(std::move(half));
					if (Validate_Plan(candidate, grid, starts, 2, start_clearance)) {
						out_plan = std::move(candidate);
						return(true);
					}
				}
			}
		}
	}

	if (Scen->Theater == THEATER_BADLANDS) return false;

	// 3. Fallback: symmetric pair of edge-to-edge lines (one per half-plane, >= 2-cell gap from seam).
	{
		int const max_pair_tries = is_tokyo ? 24 : 10;
		auto try_half_plane_pairs = [&](bool keep_lower) -> bool {
			std::vector<EdgePortal> side_portals;
			for (EdgePortal const & p : spaced) {
				bool const in_half = keep_lower
					? (p.Outer.X + p.Outer.Y <= center_sum - SELF_GAP_CHEBYSHEV - 2)
					: (p.Outer.X + p.Outer.Y >= center_sum + SELF_GAP_CHEBYSHEV + 2);
				if (in_half) {
					side_portals.push_back(p);
				}
			}
			int tries = 0;
			for (std::size_t i = 0; i < side_portals.size() && tries < max_pair_tries; i++) {
				for (std::size_t j = i + 1; j < side_portals.size() && tries < max_pair_tries; j++) {
					if (side_portals[i].Side == side_portals[j].Side
						|| Chebyshev(side_portals[i].Outer, side_portals[j].Outer) < MIN_CORRIDOR_LEN) {
						continue;
					}
					if (is_tokyo && !same_part(side_portals[i].Outer, side_portals[j].Outer)) {
						continue;
					}
					tries++;
					if (!is_tokyo && !same_part(side_portals[i].Outer, side_portals[j].Outer)) {
						continue;
					}
					SearchBounds bounds;
					bounds.RestrictHalfPlane = true;
					bounds.KeepLowerSum = keep_lower;
					bounds.CenterSum = center_sum;
					bounds.SeamMargin = SELF_GAP_CHEBYSHEV;
					bounds.AllowStart = Point{ -100, -100 };
					bounds.AllowGoal = Point{ -100, -100 };
					bounds.ExemptRadius = 0;
					bounds.MaxTrussJumps = 1;
					bounds.MaxExpansions = 30000;

					Corridor c0;
					if (!Plan_Path(grid, side_portals[i].Outer, side_portals[i].InHeading, side_portals[j].Outer, Opposite(side_portals[j].InHeading), MIN_STRAIGHT_RUN, bounds, c0.Nodes, c0.UsedJumps, 0)) {
						continue;
					}
					Corridor c1 = Mirror_Corridor(c0, center_sum, RMGSymmetry::Mode::Rot180, 1);
					PlanResult candidate;
					candidate.Corridors.push_back(std::move(c0));
					candidate.Corridors.push_back(std::move(c1));
					if (Validate_Plan(candidate, grid, starts, 2, start_clearance)) {
						out_plan = std::move(candidate);
						return(true);
					}
				}
			}
			return(false);
		};
		if (try_half_plane_pairs(true)) {
			return(true);
		}
		if (is_tokyo && try_half_plane_pairs(false)) {
			return(true);
		}
	}
	return(false);
}

bool Try_Plan_FourWay(Grid const & grid, std::vector<Point> const & starts, std::vector<EdgePortal> const & portals, PlanResult & out_plan, int start_clearance = START_CLEARANCE)
{
	int const center_sum = Symmetry_Sum();
	std::vector<int> const parts = Parts_Of(grid);
	auto same_part = [&](Point const & a, Point const & b) {
		if (!grid.In_Bounds(a.X, a.Y) || !grid.In_Bounds(b.X, b.Y)) return(false);
		int const pa = parts[(std::size_t)grid.Index(a.X, a.Y)];
		return(pa >= 0 && pa == parts[(std::size_t)grid.Index(b.X, b.Y)]);
	};
	bool const is_tokyo = Is_Tokyo_Theater();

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
				if (is_tokyo && !same_part(p, q)) {
					continue;
				}
				tries++;
				if (!is_tokyo && !same_part(p, q)) {
					continue;
				}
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
				if (Validate_Plan(candidate, grid, starts, 4, start_clearance)) {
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
				if (is_tokyo && !same_part(quad[i].Outer, quad[j].Outer)) {
					continue;
				}
				tries++;
				if (!is_tokyo && !same_part(quad[i].Outer, quad[j].Outer)) {
					continue;
				}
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
				if (Validate_Plan(candidate, grid, starts, 4, start_clearance)) {
					out_plan = std::move(candidate);
					return(true);
				}
			}
		}
	}
	return(false);
}

bool Plan_Corridor_For_Current_Map(Grid const & grid, std::vector<Point> const & starts, std::vector<EdgePortal> const & portals, PlanResult & out_plan, int start_clearance = START_CLEARANCE)
{
	RMGSymmetry::Mode const sym = Symmetry();
	if (sym == RMGSymmetry::Mode::FourWay) {
		return(Try_Plan_FourWay(grid, starts, portals, out_plan, start_clearance));
	}
	if (sym == RMGSymmetry::Mode::Rot180) {
		return(Try_Plan_Rot180(grid, starts, portals, out_plan, start_clearance));
	}
	return(Try_Plan_Asymmetric(grid, starts, portals, out_plan, start_clearance));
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
			bool const straight_ok = (node.Kind == NodeKind::FLAT || node.Kind == NodeKind::ELEVRAIL_MAX || node.Kind == NodeKind::ELEVRAIL_HALF)
				&& node.EnterHeading == node.ExitHeading;
			if (straight_ok) {
				if (node.EnterHeading == 2 || node.EnterHeading == 6) {
					bits = MASK_STRAIGHT_EW;
				} else if (node.EnterHeading == 0 || node.EnterHeading == 4) {
					bits = MASK_STRAIGHT_NS;
				}
			}
			PlannedMask[(std::size_t)Index(c)] |= bits;
		}

		// Reserve a 2-cell straight rail buffer around every curve (TRACKS05..12) and slope/ramp/obstacle transition
		// so road crossings only occur on straight rail runs >= 2 cells from any curve, and prevent roads from
		// running adjacent-parallel or bending within 1 cell of a rail curve.
		for (int i = 0; i < n; i++) {
			TrackNode const & node = cor.Nodes[(std::size_t)i];
			bool const is_curve = (node.EnterHeading != node.ExitHeading);
			bool const is_transition = (node.Kind == NodeKind::MONORAIL_SLOPE
				|| node.Kind == NodeKind::ELEVRAIL_RAMP
				|| node.Kind == NodeKind::OBSTACLE_ENTRY || node.Kind == NodeKind::OBSTACLE_EXIT);
			if (is_curve || is_transition) {
				for (int k = -MIN_STRAIGHT_RUN; k <= MIN_STRAIGHT_RUN; k++) {
					int const idx = cor.IsClosedLoop ? (i + k + n) % n : i + k;
					if (idx >= 0 && idx < n) {
						mark_box(cor.Nodes[(std::size_t)idx].At, 0, MASK_RESERVED);
					}
				}
			}
			// On a viaduct corridor, keep a 1-cell non-crossing buffer where ground plateau (FLAT) meets elevated deck.
			if (cor.IsElevatedViaduct && node.Kind == NodeKind::FLAT) {
				for (int k : { -1, 1 }) {
					int const idx = cor.IsClosedLoop ? (i + k + n) % n : i + k;
					if (idx >= 0 && idx < n) {
						NodeKind const nk = cor.Nodes[(std::size_t)idx].Kind;
						if (nk == NodeKind::ELEVRAIL_MAX || nk == NodeKind::ELEVRAIL_HALF) {
							mark_box(node.At, 0, MASK_RESERVED);
							break;
						}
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
			} else if (jump.Kind == JumpKind::RAIL_TUNNEL || jump.Kind == JumpKind::ELEVRAIL_TUNNEL) {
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
			if (t->Class != NULL && !t->Class->IsTiberiumSpawn && !t->Class->IsRailPillar) {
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

void Mend_ElevRail_Tunnel_Cliff(RMGTunnels::Spot const & mouth, int drop, int along)
{
	if (drop != HalfCliff::LEVELS) {
		Mend_Rail_Tunnel_Cliff(mouth, along);
		return;
	}
	RMGRoads::Offset const off = RMGTunnels::Cell_Of(mouth.Side, 0, along);
	Cell const rim(mouth.X + off.X, mouth.Y + off.Y);
	if (!My_In_Radar(rim) || Edge_Of_Half_Cliff(Map[rim]) != mouth.Side) {
		return;
	}
	int const single = (int)IsometricTileTypeClass::HalfCliffSet + CLIFF_SINGLES[mouth.Side];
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

// Stamps a 3x3 level-base MouthClass::ELEVRAIL rail tunnel (Tokyo Style D TKTUND +4 Set 221 / HKTUND +2 Set 222)
// mirroring plantunnel.cpp:585-595 and populates symmetric opposing TubeClass paths (straight, offset, or L-bend).
void Stamp_ElevRail_Tunnel_Jump(ObstacleJump const & jump)
{
	int const side0 = Heading_To_Side(Opposite(jump.Heading));
	int const side1 = Heading_To_Side(jump.Effective_Exit_Heading());
	RMGTunnels::Spot const mouths[2] = {
		{ side0, jump.Origin.X, jump.Origin.Y },
		{ side1, jump.FarOrigin.X, jump.FarOrigin.Y }
	};

	int const first_tile = HalfCliff::FURTHER_SETS[jump.Extra].FirstTile;
	Cell enter_cells[2];
	for (int end = 0; end < 2; end++) {
		RMGTunnels::Spot const & mouth = mouths[end];
		int const floor = RMGTunnels::Floor_Of(mouth.Side);
		int const ox = (mouth.Side == RMGRoads::WEST) ? (mouth.X - 2) : mouth.X;
		int const oy = (mouth.Side == RMGRoads::NORTH) ? (mouth.Y - 2) : mouth.Y;

		for (int sy = 0; sy < 3; sy++) {
			for (int sx = 0; sx < 3; sx++) {
				Cell const cell(ox + sx, oy + sy);
				if (!My_In_Radar(cell)) continue;
				Clear_Cell_Trees_And_Smudge(cell);
				Map[cell].Overlay = OVERLAY_NONE;
				Map[cell].OverlayData = 0;
				Map[cell].Height = (char)jump.BankHeight;
				Set_Tile(cell, first_tile + floor, sy * 3 + sx);
			}
		}

		RMGRoads::Offset const ap = RMGTunnels::Cell_Of(mouth.Side, 3, 1);
		Cell const ap_cell(mouth.X + ap.X, mouth.Y + ap.Y);
		if (My_In_Radar(ap_cell)) {
			Map[ap_cell].Recalc_Attributes();
		}
		Mend_ElevRail_Tunnel_Cliff(mouth, jump.Drop, -1);
		Mend_ElevRail_Tunnel_Cliff(mouth, jump.Drop, 3);

		for (int out = -2; out <= 5; out++) {
			for (int along = -2; along <= 4; along++) {
				RMGRoads::Offset const off = RMGTunnels::Cell_Of(mouth.Side, out, along);
				Cell const cell(mouth.X + off.X, mouth.Y + off.Y);
				if (My_In_Radar(cell)) {
					MapRegionClass::Get_Cell_Data(cell).HillFlat = true;
					RMG_Clear_Beach(cell);
					if (out >= 0 && out <= 2 && along >= 0 && along < 3) {
						MapRegionClass::CellData::Set_Inviolate(cell);
					}
				}
			}
		}

		RMGRoads::Offset const in_off = RMGTunnels::Cell_Of(mouth.Side, 1, 1);
		enter_cells[end] = Cell(mouth.X + in_off.X, mouth.Y + in_off.Y);
	}

	std::vector<int> fwd_steps = jump.TubeStepsFwd;
	if (fwd_steps.empty()) {
		// Backwards-compatible fallback for straight jumps built without TubeStepsFwd.
		Point const e0{ enter_cells[0].X, enter_cells[0].Y };
		Point const e1{ enter_cells[1].X, enter_cells[1].Y };
		if (!Build_ElevRail_Offset_Tube_Steps(e0, side0, e1, side1, fwd_steps)) {
			Build_ElevRail_Corner_Tube_Steps(e0, side0, e1, side1, fwd_steps);
		}
	}
	if (fwd_steps.empty() || fwd_steps.size() >= 99u) {
		DebugString("[RAILS] ERROR: invalid ElevRail tunnel step count %d\n", (int)fwd_steps.size());
		return;
	}

	std::vector<int> rev_steps(fwd_steps.rbegin(), fwd_steps.rend());
	for (int & s : rev_steps) {
		s = Opposite(s);
	}
	for (int end = 0; end < 2; end++) {
		Cell const in = enter_cells[end];
		int const tube = Map[in].Tube;
		if (tube < 0 || tube >= Tubes.Count() || (Cell)Tubes[tube]->Enter != in) {
			DebugString("[RAILS] ERROR: no ElevRail tube created at %d,%d\n", in.X, in.Y);
			continue;
		}
		std::vector<int> const & dirs = (end == 0) ? fwd_steps : rev_steps;
		for (int facing : dirs) {
			Tubes[tube]->Add_Direction((FacingType)facing);
		}
	}
}

bool Revalidate_Plan_Jumps(PlanResult const & plan, std::vector<Cell> const & starts)
{
	int const start_clearance = Active_Start_Clearance();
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
			} else if (jump.Kind == JumpKind::ELEVRAIL_TUNNEL) {
				RMGTunnels::Spot const m0{ Heading_To_Side(Opposite(jump.Heading)), jump.Origin.X, jump.Origin.Y };
				RMGTunnels::Spot const m1{ Heading_To_Side(jump.Effective_Exit_Heading()), jump.FarOrigin.X, jump.FarOrigin.Y };
				if (Look_At_ElevRail_Tunnel_Mouth(m0, jump.Drop, starts, start_clearance) != jump.BankHeight
					|| Look_At_ElevRail_Tunnel_Mouth(m1, jump.Drop, starts, start_clearance) != jump.BankHeight) {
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

// Applies parabolic ERAILR ramps symmetrically to a Tokyo elevated viaduct PlanResult when open border approaches exist.
void Try_Apply_Symmetric_Viaduct_Ramps(PlanResult & plan, Grid const & viaduct_grid, std::vector<Point> const & starts, int max_truss)
{
	if (plan.Corridors.empty()) {
		return;
	}
	RMGSymmetry::Mode const sym = Symmetry();
	int const center_sum = Symmetry_Sum();
	if (sym == RMGSymmetry::Mode::None) {
		for (Corridor & cor : plan.Corridors) {
			Corridor trial = cor;
			if (Apply_Viaduct_End_Ramps(trial, viaduct_grid, true, true)) {
				PlanResult check;
				check.Corridors.push_back(trial);
				if (Validate_Plan(check, viaduct_grid, starts, max_truss, TOKYO_START_CLEARANCE)) {
					cor = std::move(trial);
				}
			}
		}
		return;
	}
	if (plan.Corridors.size() == 1 && !plan.Corridors[0].IsClosedLoop && sym == RMGSymmetry::Mode::Rot180) {
		// Rot180 centerline: apply ramps only if BOTH ends accept the symmetric ramp pair.
		Corridor trial = plan.Corridors[0];
		bool const ok_front = Apply_Viaduct_End_Ramps(trial, viaduct_grid, true, false);
		bool const ok_back = ok_front && Apply_Viaduct_End_Ramps(trial, viaduct_grid, false, true);
		if (ok_front && ok_back) {
			PlanResult check;
			check.Corridors.push_back(trial);
			if (Validate_Plan(check, viaduct_grid, starts, max_truss, TOKYO_START_CLEARANCE)) {
				plan.Corridors[0] = std::move(trial);
			}
		}
		return;
	}
	int const copies = RMGSymmetry::Copy_Count(sym);
	if ((int)plan.Corridors.size() == copies && !plan.Corridors[0].IsClosedLoop) {
		Corridor c0 = plan.Corridors[0];
		if (Apply_Viaduct_End_Ramps(c0, viaduct_grid, true, true)) {
			PlanResult check;
			check.Corridors.push_back(c0);
			for (int copy = 1; copy < copies; copy++) {
				check.Corridors.push_back(Mirror_Corridor(c0, center_sum, sym, copy));
			}
			if (Validate_Plan(check, viaduct_grid, starts, max_truss, TOKYO_START_CLEARANCE)) {
				plan = std::move(check);
			}
		}
	}
}

void Collect_Plan_Points(PlanResult const & plan, std::vector<Point> & out_pts)
{
	for (Corridor const & cor : plan.Corridors) {
		for (TrackNode const & nd : cor.Nodes) {
			out_pts.push_back(nd.At);
		}
		for (ObstacleJump const & jump : cor.UsedJumps) {
			out_pts.push_back(jump.Origin);
			if (jump.Kind == JumpKind::RAIL_TUNNEL || jump.Kind == JumpKind::ELEVRAIL_TUNNEL) {
				out_pts.push_back(jump.FarOrigin);
			}
		}
	}
}

// Plans 1 corridor on Medium Tokyo maps (rolling +4 ERAILM elevated viaduct vs ground JR with fallback)
// or attempts 1 +4 ERAILM elevated viaduct + 1 non-crossing ground JR corridor on Large/Giant Tokyo maps (D1).
bool Plan_Tokyo_Corridors(int tunnel_further, PlanResult & out_plan, Grid & out_ground_grid, Grid & out_viaduct_grid)
{
	out_plan.Clear();
	int const w_step = RMGSize::Clamp_Step(RandomMapGen.SeedData.Width, MAPSIZE_OFFERED);
	int const h_step = RMGSize::Clamp_Step(RandomMapGen.SeedData.Height, MAPSIZE_OFFERED);
	bool const is_large_plus = (w_step >= MAPSIZE_LARGE || h_step >= MAPSIZE_LARGE);
	bool const has_erail = Has_ElevRail_Overlays();
	int const max_truss = RMGSymmetry::Copy_Count(Symmetry());

	std::vector<Point> v_starts;
	std::vector<EdgePortal> v_portals;
	int deck_z = RandomMapGen.CellHeight + ElevRail::MAX_LEVELS;
	if (has_erail) {
		Build_Tokyo_Viaduct_Grid(out_viaduct_grid, v_starts, v_portals, deck_z);
	}

	auto plan_elevated = [&](std::vector<Point> const * exclude, PlanResult & res) -> bool {
		if (!has_erail) return(false);
		Grid & g = out_viaduct_grid;
		if (exclude != nullptr && !exclude->empty()) {
			Build_Tokyo_Viaduct_Grid(g, v_starts, v_portals, deck_z, exclude);
		}
		if (!Plan_Corridor_For_Current_Map(g, v_starts, v_portals, res, TOKYO_START_CLEARANCE)) {
			return(false);
		}
		for (Corridor & cor : res.Corridors) {
			cor.IsElevatedViaduct = true;
			cor.DeckZ = deck_z;
		}
		Try_Apply_Symmetric_Viaduct_Ramps(res, g, v_starts, max_truss);
		return(true);
	};

	auto plan_ground_jr = [&](std::vector<Point> const * exclude, PlanResult & res) -> bool {
		std::vector<Point> g_starts;
		std::vector<EdgePortal> g_portals;
		Build_Planning_Grid(out_ground_grid, g_starts, g_portals, tunnel_further, exclude);
		if (!Plan_Corridor_For_Current_Map(out_ground_grid, g_starts, g_portals, res, TOKYO_START_CLEARANCE)) {
			return(false);
		}
		for (Corridor & cor : res.Corridors) {
			cor.IsElevatedViaduct = false;
			cor.DeckZ = 0;
		}
		return(true);
	};

	if (!is_large_plus) {
		// Medium Tokyo map: 1 corridor (+4 ERAILM elevated viaduct OR ground JR twin-rail, with automatic fallback).
		bool const prefer_elev = has_erail && (Roll(0, 99) < 55);
		PlanResult first_plan;
		if (prefer_elev) {
			if (plan_elevated(nullptr, first_plan)) {
				out_plan = std::move(first_plan);
			} else if (plan_ground_jr(nullptr, first_plan)) {
				out_plan = std::move(first_plan);
			}
		} else {
			if (plan_ground_jr(nullptr, first_plan)) {
				out_plan = std::move(first_plan);
			} else if (plan_elevated(nullptr, first_plan)) {
				out_plan = std::move(first_plan);
			}
		}
		return(out_plan.Is_Valid());
	}

	// Large/Giant Tokyo map: attempt 1 +4 ERAILM elevated viaduct + 1 non-crossing ground JR corridor.
	PlanResult elev_plan;
	std::vector<Point> occupied;
	if (plan_elevated(nullptr, elev_plan)) {
		Collect_Plan_Points(elev_plan, occupied);
		for (Corridor & cor : elev_plan.Corridors) {
			out_plan.Corridors.push_back(std::move(cor));
		}
	}

	PlanResult jr_plan;
	if (plan_ground_jr(occupied.empty() ? nullptr : &occupied, jr_plan)) {
		PlanResult combined = out_plan;
		for (Corridor const & cor : jr_plan.Corridors) {
			combined.Corridors.push_back(cor);
		}
		if (Validate_Cross_Corridor_Spacing(combined)) {
			out_plan = std::move(combined);
		}
	}

	return(out_plan.Is_Valid());
}

bool Is_Tokyo_Rail_Lot_Ground_Clear(Cell const & at, int expected_height, std::vector<Cell> const & start_cells)
{
	if (!My_In_Radar(at) || !Map.In_Local_Radar(at)) {
		return(false);
	}
	if (Nearest(at, start_cells) < TOKYO_START_CLEARANCE) {
		return(false);
	}
	if (RMG_Is_Tokyo_Crossing_Corner(at.X, at.Y) || RMG_Is_Tokyo_Park_Cell(at.X, at.Y)
		|| RMG_Is_Tokyo_Plaza_Cell(at.X, at.Y) || RMG_Is_Tokyo_Silo_Pad_Cell(at.X, at.Y)) {
		return(false);
	}
	CellClass const & cell = Map[at];
	if (cell.Height != expected_height || cell.Ramp != RAMP_NONE || cell.Overlay != OVERLAY_NONE
		|| cell.IsUnderBridge || cell.IsBridgeDeck || cell.WasUnderBridge || cell.IsWaypoint
		|| Is_Wet(cell) || cell.Is_Tile_Cliff() || cell.Is_Half_Cliff_Rock() || cell.Is_Tile_Creek()
		|| cell.Land_Type() == LAND_ROCK || cell.Land_Type() == LAND_WALL || cell.Land_Type() == LAND_TUNNEL
		|| cell.Land_Type() == LAND_RAILROAD || cell.Land_Type() == LAND_BEACH
		|| cell.Tiberium_Type_Here() != TIBERIUM_NONE
		|| (Is_Road(at) && !Is_Tokyo_Sidewalk_Pavement(cell))
		|| IsometricTileTypeClass::Further_Set(cell.ITType) == HalfCliff::FURTHER_QUARANTINE_PAD
		|| cell.Cell_Building() != NULL) {
		return(false);
	}
	for (ObjectClass const * obj = cell.Cell_Occupier(); obj != NULL; obj = obj->Next) {
		if (obj->RTTI != RTTI_TERRAIN) {
			return(false);
		}
		TerrainClass const * t = (TerrainClass const *)obj;
		if (t->Class == NULL || t->Class->IsTiberiumSpawn || t->Class->IsRailPillar || RMG_Is_Roadside(t->Class)) {
			return(false);
		}
	}
	return(true);
}

// Consumes RMG_Tokyo_Reserved_Rail_Lots() atomically ONLY AFTER RMG_Lay_Rails succeeds,
// strictly enforcing Same-Side Paired Mirroring and <= MAX_TOKYO_RAIL_BUILDING_TSMS (5) unique rail building .TSM families.
void Stamp_Tokyo_Track_Anchored_Infrastructure(
	PlanResult const & final_plan,
	std::vector<Cell> const & start_cells,
	int & out_buildings,
	int & out_platform_swaps,
	int & out_kosenkyos,
	int & out_unique_tsms)
{
	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (neutral == NULL) {
		return;
	}

	// Verify live stamped track + clear flat ground for every reserved lot from RMG_Generate_Tokyo_City.
	auto validate_lot = [&](RMG_Tokyo_Rail_Lot const & rl, RailLotSpec & out_spec) -> bool {
		if (rl.TrackLen < 3 || rl.W < 2 || rl.H < 2) return(false);
		Cell const tc0(rl.TrackX, rl.TrackY);
		if (!My_In_Radar(tc0) || !Map.In_Local_Radar(tc0)) return(false);
		int const track_h = Map[tc0].Height;
		bool all_elev = true;
		bool all_jr = true;
		unsigned char const want_elev_data = rl.IsEastWest ? 3u : 2u;
		OverlayType const want_jr_ov = rl.IsEastWest ? OVERLAY_TRAIN_04 : OVERLAY_TRAIN_03;

		for (int s = 0; s < rl.TrackLen; ++s) {
			Cell const tc = rl.IsEastWest ? Cell(rl.TrackX + s, rl.TrackY) : Cell(rl.TrackX, rl.TrackY + s);
			if (!My_In_Radar(tc) || !Map.In_Local_Radar(tc) || Map[tc].Height != track_h) {
				return(false);
			}
			CellClass const & c = Map[tc];
			bool const is_e = (c.Overlay == OVERLAY_ELEVRAIL_MAX && c.OverlayData == want_elev_data);
			bool const is_j = (c.Overlay == want_jr_ov && !c.Is_Overlay_Elevated_Rail() && !c.Is_Overlay_Rail_Bridge()
				&& !(Is_Road(tc) && !Is_Tokyo_Sidewalk_Pavement(c)));
			if (!is_e) all_elev = false;
			if (!is_j) all_jr = false;
		}
		if (!all_elev && !all_jr) {
			return(false);
		}

		// Verify entire lot + apron cells are flat at track_h and unobstructed.
		int const ex0 = rl.IsEastWest ? rl.TrackX : (rl.TrackX + 1);
		int const ey0 = rl.IsEastWest ? (rl.TrackY + 1) : rl.TrackY;
		int const ew = rl.IsEastWest ? rl.W : (rl.Apron + rl.W);
		int const eh = rl.IsEastWest ? (rl.Apron + rl.H) : rl.H;
		for (int dy = 0; dy < eh; ++dy) {
			for (int dx = 0; dx < ew; ++dx) {
				if (!Is_Tokyo_Rail_Lot_Ground_Clear(Cell(ex0 + dx, ey0 + dy), track_h, start_cells)) {
					return(false);
				}
			}
		}

		out_spec.X = rl.X;
		out_spec.Y = rl.Y;
		out_spec.W = rl.W;
		out_spec.H = rl.H;
		out_spec.TrackX = rl.TrackX;
		out_spec.TrackY = rl.TrackY;
		out_spec.TrackLen = rl.TrackLen;
		out_spec.Apron = rl.Apron;
		out_spec.IsEastWest = rl.IsEastWest;
		out_spec.IsYard = rl.IsYard;
		out_spec.IsElevated = all_elev;
		out_spec.Group = rl.Group;
		return(true);
	};

	std::vector<RMG_Tokyo_Rail_Lot> const & reserved = RMG_Tokyo_Reserved_Rail_Lots();
	std::vector<int> group_ids;
	for (RMG_Tokyo_Rail_Lot const & rl : reserved) {
		if (rl.Group > 0 && std::find(group_ids.begin(), group_ids.end(), rl.Group) == group_ids.end()) {
			group_ids.push_back(rl.Group);
		}
	}

	std::vector<RailLotSpec> valid_lots;
	bool has_elev_station_lot = false;
	bool has_jr_station_lot = false;
	for (int gid : group_ids) {
		std::vector<RailLotSpec> grp_ok;
		bool all_ok = true;
		for (RMG_Tokyo_Rail_Lot const & rl : reserved) {
			if (rl.Group != gid) continue;
			RailLotSpec spec;
			if (!validate_lot(rl, spec)) {
				all_ok = false;
				break;
			}
			grp_ok.push_back(spec);
		}
		if (all_ok && !grp_ok.empty()) {
			for (RailLotSpec const & s : grp_ok) {
				if (!s.IsYard) {
					if (s.IsElevated) has_elev_station_lot = true;
					else has_jr_station_lot = true;
				}
				valid_lots.push_back(s);
			}
		}
	}
	for (RMG_Tokyo_Rail_Lot const & rl : reserved) {
		if (rl.Group > 0) continue;
		RailLotSpec spec;
		if (validate_lot(rl, spec)) {
			if (!spec.IsYard) {
				if (spec.IsElevated) has_elev_station_lot = true;
				else has_jr_station_lot = true;
			}
			valid_lots.push_back(spec);
		}
	}

	// If a stamped Tokyo corridor class got zero reserved station lots (e.g. dual-corridor Large map or Phase B replan),
	// scan for one clean symmetric Same-Side Paired trackside station orbit along that corridor.
	auto try_find_fallback_station = [&](bool want_elev) {
		int const len = want_elev ? 4 : 3;
		int const depth = 2;
		int const copies = RMGSymmetry::Copy_Count(Symmetry());
		int const center_sum = Symmetry_Sum();
		int const next_gid = 900 + (want_elev ? 1 : 2);

		for (Corridor const & cor : final_plan.Corridors) {
			if (cor.IsElevatedViaduct != want_elev) continue;
			int const n = (int)cor.Nodes.size();
			for (int i = 4; i + len + 4 <= n; ++i) {
				TrackNode const & n0 = cor.Nodes[(std::size_t)i];
				if (n0.EnterHeading != n0.ExitHeading || (n0.Piece != 3 && n0.Piece != 4)) continue;
				bool const is_ew = (n0.Piece == 4);
				// Require monotonic increasing TrackX (EW) or TrackY (NS) segment of `len` straight nodes.
				int sx = n0.At.X;
				int sy = n0.At.Y;
				bool straight = true;
				for (int k = 1; k < len && straight; ++k) {
					TrackNode const & nk = cor.Nodes[(std::size_t)(i + k)];
					if (nk.EnterHeading != n0.EnterHeading || nk.ExitHeading != n0.ExitHeading || nk.Piece != n0.Piece) {
						straight = false;
					}
					sx = std::min(sx, nk.At.X);
					sy = std::min(sy, nk.At.Y);
				}
				if (!straight) continue;

				std::vector<RailLotSpec> orbit_lots;
				bool orbit_ok = true;
				for (int c = 0; c < copies && orbit_ok; ++c) {
					int const sw = is_ew ? len : 1;
					int const sh = is_ew ? 1 : len;
					Point const tp = RMGSymmetry::Transform_Footprint(Point{ sx, sy }, sw, sh, center_sum, Symmetry(), c);
					bool const c_ew = (c < 2) ? is_ew : !is_ew;
					RMG_Tokyo_Rail_Lot rl;
					rl.TrackX = tp.X;
					rl.TrackY = tp.Y;
					rl.TrackLen = len;
					rl.Apron = 0;
					rl.IsEastWest = c_ew;
					rl.IsYard = false;
					rl.X = c_ew ? tp.X : (tp.X + 1);
					rl.Y = c_ew ? (tp.Y + 1) : tp.Y;
					rl.W = c_ew ? len : depth;
					rl.H = c_ew ? depth : len;
					rl.Group = next_gid;

					bool dup = false;
					for (RailLotSpec const & prev : orbit_lots) {
						if (prev.X == rl.X && prev.Y == rl.Y) {
							dup = true;
							break;
						}
					}
					if (dup) continue;

					// Keep well clear of existing validated lots.
					for (RailLotSpec const & ex : valid_lots) {
						int const gx = std::max(0, std::max(ex.X - (rl.X + rl.W), rl.X - (ex.X + ex.W)));
						int const gy = std::max(0, std::max(ex.Y - (rl.Y + rl.H), rl.Y - (ex.Y + ex.H)));
						if (std::max(gx, gy) < 6) {
							orbit_ok = false;
							break;
						}
					}
					if (!orbit_ok) break;

					RailLotSpec spec;
					if (!validate_lot(rl, spec) || spec.IsElevated != want_elev) {
						orbit_ok = false;
						break;
					}
					orbit_lots.push_back(spec);
				}
				if (orbit_ok && !orbit_lots.empty()) {
					for (RailLotSpec const & s : orbit_lots) {
						valid_lots.push_back(s);
					}
					return;
				}
			}
		}
	};

	bool has_elev_corridor = false;
	bool has_jr_corridor = false;
	for (Corridor const & cor : final_plan.Corridors) {
		if (cor.IsElevatedViaduct) has_elev_corridor = true;
		else has_jr_corridor = true;
	}
	if (has_elev_corridor && !has_elev_station_lot) {
		try_find_fallback_station(true);
	}
	if (has_jr_corridor && !has_jr_station_lot) {
		try_find_fallback_station(false);
	}

	bool const prefer_terminal = (Roll(0, 99) < 35);
	bool const prefer_jr_freight = (Roll(0, 99) < 45);
	TokyoInfraPlan const infra = Plan_Tokyo_Rail_Infrastructure(valid_lots, prefer_terminal, prefer_jr_freight, MAX_TOKYO_RAIL_BUILDING_TSMS);

	std::vector<char const *> actual_tsms;
	auto try_stamp_building = [&](char const * type_name, char const * family_tsm, Cell const & at, int bw, int bh) -> bool {
		if (type_name == nullptr || family_tsm == nullptr) return(false);
		StructType const st = BuildingTypeClass::From_Name(type_name);
		if (st == STRUCT_NONE || st >= BuildingTypes.Count() || BuildingTypes[st] == NULL) {
			return(false);
		}
		std::vector<char const *> probe = actual_tsms;
		if (!Try_Register_TSM_Family(probe, family_tsm, MAX_TOKYO_RAIL_BUILDING_TSMS)) {
			return(false);
		}
		for (int dy = 0; dy < bh; ++dy) {
			for (int dx = 0; dx < bw; ++dx) {
				Clear_Cell_Trees_And_Smudge(Cell(at.X + dx, at.Y + dy));
			}
		}
		BuildingClass * b = new BuildingClass(BuildingTypes[st], neutral);
		if (!b->Unlimbo(at)) {
			delete b;
			return(false);
		}
		actual_tsms = std::move(probe);
		for (int dy = 0; dy < bh; ++dy) {
			for (int dx = 0; dx < bw; ++dx) {
				Protect_Rail_Cell(Cell(at.X + dx, at.Y + dy), 0);
			}
		}
		out_buildings++;
		return(true);
	};

	std::vector<Point> stamped_elev_station_tracks;
	std::vector<Point> stamped_jr_station_tracks;
	for (RailBuildingStamp const & bs : infra.Buildings) {
		if (try_stamp_building(bs.TypeName, bs.FamilyTSM, Cell(bs.At.X, bs.At.Y), bs.W, bs.H)) {
			if (bs.IsElevated && (Same_TSM_Family(bs.FamilyTSM, "TKSTNH") || Same_TSM_Family(bs.FamilyTSM, "TKTERM"))) {
				for (int s = 0; s < bs.TrackLen; ++s) {
					stamped_elev_station_tracks.push_back(bs.IsEastWest
						? Point{ bs.TrackStart.X + s, bs.TrackStart.Y }
						: Point{ bs.TrackStart.X, bs.TrackStart.Y + s });
				}
			} else if (!bs.IsElevated && Same_TSM_Family(bs.FamilyTSM, "JPSTNG")) {
				stamped_jr_station_tracks.push_back(bs.TrackStart);
			}
		}
	}

	// Swap adjacent elevated viaduct deck cells beside stamped TKSTNH/TKTERM stations to platform frames (39 EW / 41 NS).
	for (PlatformDeckSwap const & sw : infra.PlatformSwaps) {
		bool matched = false;
		for (Point const & stp : stamped_elev_station_tracks) {
			if (stp == sw.At) {
				matched = true;
				break;
			}
		}
		if (!matched) continue;
		Cell const at(sw.At.X, sw.At.Y);
		if (My_In_Radar(at) && (Map[at].Overlay == OVERLAY_ELEVRAIL_MAX || Map[at].Overlay == OVERLAY_ELEVRAIL_HALF)) {
			Map[at].OverlayData = sw.Frame;
			Map[at].Set_Elevated_Rail(true);
			WallSight::Sync_Cell(at);
			out_platform_swaps++;
		}
	}

	// Stamp Kosenkyo pedestrian overpass (JPRP10/10B on track + JPRP11/11B opposite JPSTNG).
	for (KosenkyoStamp const & ks : infra.Kosenkyos) {
		Cell const sp_c(ks.SpanAt.X, ks.SpanAt.Y);
		Cell const tw_c(ks.TowerAt.X, ks.TowerAt.Y);
		if (!My_In_Radar(sp_c) || !Map.In_Local_Radar(sp_c) || !My_In_Radar(tw_c) || !Map.In_Local_Radar(tw_c)) continue;
		// Only stamp if the adjacent JPSTNG actually unlimboed.
		bool has_station = false;
		for (Point const & jp : stamped_jr_station_tracks) {
			if (Chebyshev(jp, ks.SpanAt) <= 2) {
				has_station = true;
				break;
			}
		}
		if (!has_station) continue;
		TerrainType const sp_tid = TerrainTypeClass::From_Name(ks.SpanType);
		TerrainType const tw_tid = TerrainTypeClass::From_Name(ks.TowerType);
		if (sp_tid == TERRAIN_NONE || tw_tid == TERRAIN_NONE || TerrainTypes[sp_tid] == NULL || TerrainTypes[tw_tid] == NULL) continue;
		if (Map[sp_c].Land_Type() != LAND_RAILROAD || Map[sp_c].Is_Overlay_Elevated_Rail() || Map[sp_c].Cell_Terrain(false) != NULL) continue;
		if (!Is_Tokyo_Rail_Lot_Ground_Clear(tw_c, Map[sp_c].Height, start_cells)) continue;
		Clear_Cell_Trees_And_Smudge(tw_c);
		new TerrainClass(TerrainTypes[sp_tid], sp_c);
		new TerrainClass(TerrainTypes[tw_tid], tw_c);
		Protect_Rail_Cell(tw_c, 0);
		out_kosenkyos++;
	}

	// Optional wayside JR structures (JPGATE South of crossing; JPSIGT or JPTRAC North of EW track) within <= 5 .TSM cap.
	if (has_jr_corridor && (int)actual_tsms.size() < MAX_TOKYO_RAIL_BUILDING_TSMS) {
		bool placed_gate = false;
		for (Corridor const & cor : final_plan.Corridors) {
			if (cor.IsElevatedViaduct || placed_gate) continue;
			for (TrackNode const & nd : cor.Nodes) {
				if (placed_gate) break;
				if (nd.Kind != NodeKind::ROAD_CROSSING || nd.Piece != 4) continue;
				// Place 1x1 JPGATE South (+Y) of EW crossing, 2 cells along track clear of CrossingCorners and road.
				for (int dx : { -2, 2 }) {
					Cell const at(nd.At.X + dx, nd.At.Y + 1);
					if (Is_Tokyo_Rail_Lot_Ground_Clear(at, Map[Cell(nd.At.X, nd.At.Y)].Height, start_cells)) {
						if (try_stamp_building("JPGATE", "JPGATE", at, 1, 1)) {
							placed_gate = true;
							break;
						}
					}
				}
			}
		}
	}
	if (has_jr_corridor && (int)actual_tsms.size() < MAX_TOKYO_RAIL_BUILDING_TSMS) {
		bool const want_sigt = (Roll(0, 1) == 0);
		char const * const wayside_name = want_sigt ? "JPSIGT" : "JPTRAC";
		int const ww = want_sigt ? 2 : 3;
		int const wh = 2;
		bool placed_north = false;
		for (Corridor const & cor : final_plan.Corridors) {
			if (cor.IsElevatedViaduct || placed_north) continue;
			int const n = (int)cor.Nodes.size();
			for (int i = 5; i + ww + 5 <= n && !placed_north; ++i) {
				TrackNode const & nd = cor.Nodes[(std::size_t)i];
				if (nd.Kind != NodeKind::FLAT || nd.EnterHeading != nd.ExitHeading || nd.Piece != 4) continue;
				int const th = Map[Cell(nd.At.X, nd.At.Y)].Height;
				Cell const at(nd.At.X, nd.At.Y - wh);
				bool ok = true;
				for (int dy = 0; dy < wh && ok; ++dy) {
					for (int dx = 0; dx < ww && ok; ++dx) {
						ok = Is_Tokyo_Rail_Lot_Ground_Clear(Cell(at.X + dx, at.Y + dy), th, start_cells);
					}
				}
				if (ok && try_stamp_building(wayside_name, wayside_name, at, ww, wh)) {
					placed_north = true;
				}
			}
		}
	}

	out_unique_tsms = (int)actual_tsms.size();
}

int Stamp_Tokyo_Viaduct_Piers(PlanResult const & final_plan, Grid const & viaduct_grid)
{
	std::vector<Point> skip;
	for (Corridor const & cor : final_plan.Corridors) {
		if (!cor.IsElevatedViaduct) continue;
		for (TrackNode const & nd : cor.Nodes) {
			Cell const at(nd.At.X, nd.At.Y);
			if (!My_In_Radar(at) || !Map.In_Local_Radar(at)) {
				skip.push_back(nd.At);
				continue;
			}
			CellClass const & cell = Map[at];
			if (cell.Cell_Building() != NULL || cell.Cell_Terrain(false) != NULL) {
				skip.push_back(nd.At);
			}
		}
	}

	std::vector<ViaductPierPlacement> const piers = Plan_Tokyo_Viaduct_Piers(final_plan, viaduct_grid, skip);
	int stamped = 0;
	for (ViaductPierPlacement const & p : piers) {
		if (p.TypeName == nullptr) continue;
		TerrainType const tid = TerrainTypeClass::From_Name(p.TypeName);
		if (tid == TERRAIN_NONE || TerrainTypes[tid] == NULL) continue;
		Cell const at(p.At.X, p.At.Y);
		if (!My_In_Radar(at) || !Map.In_Local_Radar(at)) continue;
		CellClass const & cell = Map[at];
		if (cell.Cell_Building() != NULL || cell.Cell_Terrain(false) != NULL) continue;
		if (!p.OverRoad && !p.OverWater && (Is_Road(at) && !Is_Tokyo_Sidewalk_Pavement(cell))) continue;
		new TerrainClass(TerrainTypes[tid], at);
		stamped++;
	}
	return(stamped);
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

	bool const is_tokyo = Is_Tokyo_Theater();
	Stream = Random2Class(terrain_seed ^ SEED_SALT);
	if (is_tokyo) {
		if (!Should_Generate_Tokyo(Roll(0, 99))) {
			return;
		}
		int const tunnel_further = Pick_Tunnel_Set();
		Grid ground_grid;
		Grid viaduct_grid;
		PlanResult plan;
		if (!Plan_Tokyo_Corridors(tunnel_further, plan, ground_grid, viaduct_grid)) {
			DebugString("[RAILS] Phase A (Tokyo): no continuous corridor found, skipping\n");
			return;
		}
		PlannedPlan = std::move(plan);
		Populate_Planned_Mask(PlannedPlan);
		PlannedActive = true;
		DebugString("[RAILS] Phase A (Tokyo): planned %d corridor(s), primary=%d nodes (elev=%d)\n",
			(int)PlannedPlan.Corridors.size(), (int)PlannedPlan.Corridors[0].Nodes.size(),
			PlannedPlan.Corridors[0].IsElevatedViaduct ? 1 : 0);
		return;
	}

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

	bool const is_tokyo = Is_Tokyo_Theater();

	// Deterministic gate check if Phase A skipped on probability roll.
	Stream = Random2Class(terrain_seed ^ SEED_SALT);
	if (is_tokyo) {
		if (!Should_Generate_Tokyo(Roll(0, 99))) {
			RMG_Clear_Planned_Rails();
			return;
		}
	} else if (Scen->Theater != THEATER_BADLANDS && !Should_Generate(Roll(0, 99))) {
		RMG_Clear_Planned_Rails();
		return;
	}

	int const tunnel_further = Pick_Tunnel_Set();
	Grid live_grid;
	Grid live_viaduct_grid;
	std::vector<Point> starts;
	std::vector<EdgePortal> portals;
	Build_Planning_Grid(live_grid, starts, portals, tunnel_further);

	int viaduct_deck_z = RandomMapGen.CellHeight + ElevRail::MAX_LEVELS;
	if (is_tokyo && Has_ElevRail_Overlays()) {
		std::vector<Point> v_starts;
		std::vector<EdgePortal> v_portals;
		Build_Tokyo_Viaduct_Grid(live_viaduct_grid, v_starts, v_portals, viaduct_deck_z);
	}

	std::vector<Cell> const start_cells = Start_Cells();
	int const max_truss = RMGSymmetry::Copy_Count(Symmetry());

	PlanResult final_plan;
	if (is_tokyo) {
		auto log_tokyo_corridor_failure = [&](PlanResult const & planned) {
			for (std::size_t ci = 0; ci < planned.Corridors.size(); ++ci) {
				Corridor const & cor = planned.Corridors[ci];
				PlanResult single;
				single.Corridors.push_back(cor);
				Grid const & g = cor.IsElevatedViaduct ? live_viaduct_grid : live_grid;
				bool const plan_ok = g.Width > 0 && Validate_Plan(single, g, starts, max_truss, TOKYO_START_CLEARANCE);
				bool const jumps_ok = Revalidate_Plan_Jumps(single, start_cells);
				if (plan_ok && jumps_ok) continue;
				Point closed;
				if (g.Width > 0 && Find_Closed(single, g, closed) && My_In_Radar(Cell(closed.X, closed.Y))) {
					Cell const cc(closed.X, closed.Y);
					CellClass const & cell = Map[cc];
					int const fset = IsometricTileTypeClass::Further_Set(cell.ITType);
					DebugString("[RAILS] Phase B (Tokyo): corridor[%d] elev=%d nodes=%d invalid (plan_ok=%d jumps_ok=%d) closed at %d,%d: tile=%d fset=%d ov=%d land=%d ramp=%d bldg=%d park=%d plaza=%d silo=%d qpad=%d\n",
						(int)ci, cor.IsElevatedViaduct ? 1 : 0, (int)cor.Nodes.size(), plan_ok ? 1 : 0, jumps_ok ? 1 : 0,
						closed.X, closed.Y, (int)cell.ITType, fset, (int)cell.Overlay, (int)cell.Land_Type(), (int)cell.Ramp,
						cell.Cell_Building() != NULL ? 1 : 0,
						RMG_Is_Tokyo_Park_Cell(closed.X, closed.Y) ? 1 : 0,
						RMG_Is_Tokyo_Plaza_Cell(closed.X, closed.Y) ? 1 : 0,
						RMG_Is_Tokyo_Silo_Pad_Cell(closed.X, closed.Y) ? 1 : 0,
						fset == HalfCliff::FURTHER_QUARANTINE_PAD ? 1 : 0);
				} else {
					DebugString("[RAILS] Phase B (Tokyo): corridor[%d] elev=%d nodes=%d invalid (plan_ok=%d jumps_ok=%d, no single closed cell)\n",
						(int)ci, cor.IsElevatedViaduct ? 1 : 0, (int)cor.Nodes.size(), plan_ok ? 1 : 0, jumps_ok ? 1 : 0);
				}
			}
		};

		if (PlannedActive) {
			PlanResult planned_elev;
			PlanResult planned_jr;
			for (Corridor const & cor : PlannedPlan.Corridors) {
				if (cor.IsElevatedViaduct) planned_elev.Corridors.push_back(cor);
				else planned_jr.Corridors.push_back(cor);
			}
			bool const elev_jumps_ok = planned_elev.Corridors.empty() || Revalidate_Plan_Jumps(planned_elev, start_cells);
			bool const jr_jumps_ok = planned_jr.Corridors.empty() || Revalidate_Plan_Jumps(planned_jr, start_cells);
			TokyoSalvageResult const salvage = Salvage_Tokyo_Plan(
				PlannedPlan, live_grid, live_viaduct_grid, starts, max_truss, elev_jumps_ok, jr_jumps_ok);

			bool const full_intact = (!salvage.HadElevated || salvage.KeptElevated)
				&& (!salvage.HadGroundJR || salvage.KeptGroundJR)
				&& salvage.Kept.Is_Valid();
			if (!full_intact) {
				log_tokyo_corridor_failure(PlannedPlan);
			}

			if (full_intact) {
				final_plan = salvage.Kept;
			} else if (salvage.Kept.Is_Valid()) {
				// Keep intact corridor(s) and re-plan ONLY the invalidated class excluding salvaged cells.
				final_plan = salvage.Kept;
				std::vector<Point> salvaged_pts;
				Collect_Plan_Points(final_plan, salvaged_pts);
				Stream = Random2Class(terrain_seed ^ (SEED_SALT ^ 0x1F2E3D4Cu));
				if (salvage.HadElevated && !salvage.KeptElevated && Has_ElevRail_Overlays()) {
					Grid re_viaduct;
					std::vector<Point> v_starts;
					std::vector<EdgePortal> v_portals;
					int re_deck_z = viaduct_deck_z;
					Build_Tokyo_Viaduct_Grid(re_viaduct, v_starts, v_portals, re_deck_z, &salvaged_pts);
					PlanResult re_elev;
					if (Plan_Corridor_For_Current_Map(re_viaduct, v_starts, v_portals, re_elev, TOKYO_START_CLEARANCE)) {
						for (Corridor & cor : re_elev.Corridors) {
							cor.IsElevatedViaduct = true;
							cor.DeckZ = re_deck_z;
						}
						Try_Apply_Symmetric_Viaduct_Ramps(re_elev, re_viaduct, v_starts, max_truss);
						PlanResult combined = final_plan;
						for (Corridor const & cor : re_elev.Corridors) combined.Corridors.push_back(cor);
						if (Validate_Plan(re_elev, re_viaduct, starts, max_truss, TOKYO_START_CLEARANCE)
							&& Validate_Cross_Corridor_Spacing(combined)
							&& Revalidate_Plan_Jumps(re_elev, start_cells)) {
							final_plan = std::move(combined);
							live_viaduct_grid = std::move(re_viaduct);
						}
					}
				} else if (salvage.HadGroundJR && !salvage.KeptGroundJR) {
					Grid re_ground;
					std::vector<Point> g_starts;
					std::vector<EdgePortal> g_portals;
					Build_Planning_Grid(re_ground, g_starts, g_portals, tunnel_further, &salvaged_pts);
					PlanResult re_jr;
					if (Plan_Corridor_For_Current_Map(re_ground, g_starts, g_portals, re_jr, TOKYO_START_CLEARANCE)) {
						for (Corridor & cor : re_jr.Corridors) {
							cor.IsElevatedViaduct = false;
							cor.DeckZ = 0;
						}
						PlanResult combined = final_plan;
						for (Corridor const & cor : re_jr.Corridors) combined.Corridors.push_back(cor);
						if (Validate_Plan(re_jr, re_ground, starts, max_truss, TOKYO_START_CLEARANCE)
							&& Validate_Cross_Corridor_Spacing(combined)
							&& Revalidate_Plan_Jumps(re_jr, start_cells)) {
							final_plan = std::move(combined);
							live_grid = std::move(re_ground);
						}
					}
				}
			}
		}

		if (!final_plan.Is_Valid()) {
			// Re-plan cleanly once against the post-road/post-city Tokyo terrain; abort with zero partial track if blocked.
			Stream = Random2Class(terrain_seed ^ (SEED_SALT ^ 0x1F2E3D4Cu));
			PlanResult replanned;
			Grid re_ground;
			Grid re_viaduct;
			if (Plan_Tokyo_Corridors(tunnel_further, replanned, re_ground, re_viaduct)) {
				PlanResult re_elev;
				PlanResult re_jr;
				for (Corridor const & cor : replanned.Corridors) {
					if (cor.IsElevatedViaduct) re_elev.Corridors.push_back(cor);
					else re_jr.Corridors.push_back(cor);
				}
				TokyoSalvageResult const re_salvage = Salvage_Tokyo_Plan(
					replanned,
					re_ground.Width > 0 ? re_ground : live_grid,
					re_viaduct.Width > 0 ? re_viaduct : live_viaduct_grid,
					starts,
					max_truss,
					re_elev.Corridors.empty() || Revalidate_Plan_Jumps(re_elev, start_cells),
					re_jr.Corridors.empty() || Revalidate_Plan_Jumps(re_jr, start_cells));
				if (re_salvage.Kept.Is_Valid()) {
					final_plan = std::move(re_salvage.Kept);
					if (re_ground.Width > 0) {
						live_grid = std::move(re_ground);
					}
					if (re_viaduct.Width > 0) {
						live_viaduct_grid = std::move(re_viaduct);
					}
				}
			}
		}
	} else {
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
	}

	RMG_Clear_Planned_Rails();
	if (!final_plan.Is_Valid()) {
		DebugString("[RAILS] Phase B: aborted cleanly (zero partial track)\n");
		return;
	}

	int stamped_tracks = 0;
	int stamped_viaduct = 0;
	int stamped_erail_ramps = 0;
	int stamped_slopes = 0;
	int stamped_truss = 0;
	int stamped_water = 0;
	int stamped_tunnels = 0;
	int stamped_elev_tunnels = 0;
	int stamped_crossings = 0;

	// 1. Stamp deduplicated obstacle transitions first (bridges, PNW rail tunnels, Style D TKTUND/HKTUND tunnels).
	std::vector<ObstacleJump> const unique_jumps = Deduplicate_Plan_Jumps(final_plan);
	for (ObstacleJump const & jump : unique_jumps) {
		if (jump.Kind == JumpKind::TRUSS_BRIDGE) {
			Stamp_Truss_Bridge_Jump(jump, start_cells);
			stamped_truss++;
		} else if (jump.Kind == JumpKind::WATER_BRIDGE) {
			Stamp_Water_Bridge_Jump(jump, start_cells);
			stamped_water++;
		} else if (jump.Kind == JumpKind::RAIL_TUNNEL) {
			Stamp_Rail_Tunnel_Jump(jump);
			stamped_tunnels++;
		} else if (jump.Kind == JumpKind::ELEVRAIL_TUNNEL) {
			Stamp_ElevRail_Tunnel_Jump(jump);
			stamped_elev_tunnels++;
		}
	}

	// 2. Stamp MonorailSlopes, ERAILM/ERAILH/ERAILR elevated viaducts, and ground TRACKS01..12 overlays.
	for (Corridor const & cor : final_plan.Corridors) {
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
			} else if (node.Kind == NodeKind::ELEVRAIL_MAX || node.Kind == NodeKind::ELEVRAIL_HALF) {
				OverlayType const ov = (node.Kind == NodeKind::ELEVRAIL_MAX) ? OVERLAY_ELEVRAIL_MAX : OVERLAY_ELEVRAIL_HALF;
				CellClass & cell = Map[at];
				cell.Overlay = ov;
				cell.OverlayData = static_cast<unsigned char>(node.Piece - 1);
				cell.Set_Elevated_Rail(true);
				WallSight::Sync_Cell(at);
				cell.Recalc_Attributes();
				Protect_Rail_Cell(at, 1);
				stamped_viaduct++;
			} else if (node.Kind == NodeKind::ELEVRAIL_RAMP) {
				CellClass & cell = Map[at];
				cell.Overlay = OVERLAY_ELEVRAIL_RAMP;
				cell.OverlayData = ElevRail::Pack_Ramp_Data(node.RampDir, node.RampStep);
				cell.Set_Elevated_Rail(true);
				WallSight::Sync_Cell(at);
				cell.Recalc_Attributes();
				Protect_Rail_Cell(at, 1);
				stamped_erail_ramps++;
			} else {
				OverlayType const ov = (OverlayType)((int)OVERLAY_TRAIN_01 + (node.Piece - 1));
				CellClass & cell = Map[at];
				cell.Overlay = ov;
				cell.OverlayData = 0;
				WallSight::Sync_Cell(at);
				cell.Recalc_Attributes();
				Protect_Rail_Cell(at, 1);
				stamped_tracks++;
				if (node.Kind == NodeKind::ROAD_CROSSING
					|| (live_grid.In_Bounds(node.At.X, node.At.Y) && live_grid.At(node.At.X, node.At.Y).Is_Road())) {
					stamped_crossings++;
				}
			}
		}
	}

	int stamped_rail_bldgs = 0;
	int stamped_platform_swaps = 0;
	int stamped_kosenkyos = 0;
	int unique_rail_tsms = 0;
	int stamped_piers = 0;
	int stamped_catenary = 0;
	int stamped_rail_signals = 0;

	if (is_tokyo) {
		// 3. Atomic track-anchored rail stations, yards, Kosenkyo overpasses, and wayside structures (<= 5 .TSM cap).
		Stamp_Tokyo_Track_Anchored_Infrastructure(final_plan, start_cells, stamped_rail_bldgs, stamped_platform_swaps, stamped_kosenkyos, unique_rail_tsms);

		// 4. Structural viaduct piers (portal gantries over roads, cutwater piers in canals, urban & ramp piers).
		if (live_viaduct_grid.Width > 0) {
			stamped_piers = Stamp_Tokyo_Viaduct_Piers(final_plan, live_viaduct_grid);
		}

		// 5. Sparse ground-JR catenary (JPRC01..03, NONE over crossings or elevated monorail) & sidewalk-capable JPRC05/05B signals.
		if (TerrainTypeClass::From_Name("JPRC01") != TERRAIN_NONE) {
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
					if (cell.Land_Type() != LAND_RAILROAD || cell.Is_Overlay_Rail_Bridge()
						|| cell.Is_Overlay_Elevated_Rail() || cell.Cell_Terrain(false) != NULL) {
						continue;
					}
					new TerrainClass(TerrainTypes[tid], at);
					stamped_catenary++;
				} else {
					if (RMG_Is_Tokyo_Crossing_Corner(at.X, at.Y)) {
						continue;
					}
					bool const surface_ok = cell.Is_Tile_Clear() || Is_Tokyo_Sidewalk_Pavement(cell);
					bool const occ_ok = (cell.Cell_Occupier() == NULL) || Is_Non_Tiberium_Tree_Only(cell);
					if (!surface_ok || cell.Ramp != RAMP_NONE || cell.Overlay != OVERLAY_NONE
						|| !occ_ok || cell.Height != Map[tc].Height
						|| cell.IsUnderBridge || cell.IsBridgeDeck
						|| (Is_Road(at) && !Is_Tokyo_Sidewalk_Pavement(cell))) {
						continue;
					}
					if (cell.Cell_Occupier() != NULL) {
						Clear_Cell_Trees_And_Smudge(at);
					}
					new TerrainClass(TerrainTypes[tid], at);
					stamped_rail_signals++;
				}
			}
		}
	}

	DebugString("[RAILS] Phase B: stamped %d corridor(s) (loop=%d), tracks=%d viaduct=%d erail_ramps=%d slopes=%d crossings=%d truss=%d water_bridges=%d tunnels=%d elev_tunnels=%d piers=%d rail_bldgs=%d(tsm=%d) plat=%d kosenkyo=%d catenary=%d signals=%d\n",
		(int)final_plan.Corridors.size(), final_plan.Corridors[0].IsClosedLoop ? 1 : 0,
		stamped_tracks, stamped_viaduct, stamped_erail_ramps, stamped_slopes, stamped_crossings,
		stamped_truss, stamped_water, stamped_tunnels, stamped_elev_tunnels,
		stamped_piers, stamped_rail_bldgs, unique_rail_tsms, stamped_platform_swaps, stamped_kosenkyos,
		stamped_catenary, stamped_rail_signals);
}
