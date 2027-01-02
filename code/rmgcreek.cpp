/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's creeks: looks where the finished ground has room for one, finds each its way by the rules
// of rmgcreek.h, and lays it down with its copies.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "creekway.h"
#include "dbgprint.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "overlay.hh"
#include "overtype.h"
#include "rmgcreek.h"
#include "rmgplace.h"
#include "rmgroadlay.h"
#include "rmgsymmetry.h"
#include "rmgundergrowth.h"
#include "terrain.h"
#include "terrtype.h"

#include "ramp.hh"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>


namespace {

using namespace RMGCreek;
using RMGCreek::Ground;
using RMGPlace::Copy_Of;
using RMGPlace::Index;
using RMGPlace::Is_In_Tiles;
using RMGPlace::LAT_TILES;

int const START_REACH = 10;		// Cells kept free round a start,
int const BRIDGE_REACH = 3;		// round a bridge,
int const TREE_REACH = 3;		// round a tree that Tiberium comes from,
int const WORKS_REACH = 1;		// and round roads, buildings and fields.
int const WATER_REACH = 6;		// No creek seeps away so near to open water,
int const SHORE_REACH = 4;		// and none likes to run along it.
int const WOOD_REACH = 2;
int const WOOD_TREES = 3;		// So many trees within reach are a thicket.
int const ROCK_REACH = 4;		// Within so many cells the rock over a spring rises
int const ROCK_LEVELS = 3;		// by so much.
int const CREEK_ROOM = 10;		// Cells between a spring and the other creeks,
int const JOIN_REACH = 36;		// and the most when it is to join one.
int const JOIN_CHANCE = 40;		// in a hundred
int const CROSS_REACH = 30;		// The same for one that is to pass under a road:
int const CROSS_CHANCE = 60;	// the cells from its spring to the road, and the chance.
int const SHORTEST_WISH = 24;	// Cells a creek should have at the least, where the ground lets it.
int const TRIES = 80;			// Springs tried for one creek,
int const WAYS = 5;				// until so many have a way to choose from.
int const MISSES = 3;
int const CROSS_LOOKS = 800;	// For one under a road so many springs are looked at,
int const CROSS_TRIES = 30;		// and so many of those near enough to one tried.
int const BRIDGES_APART = 4;		// Cells round a small bridge without another one.
int const GLADE = 16;			// No wood grows so near to a start.

// The land as the creeks find it, by the number of the cell.
Field Land;

// Where a creek can come out: at a spring below a rock, from under the rock itself, or in a thicket.
enum SourceType { FROM_SPRING, FROM_ROCK, FROM_WOOD, SOURCES };
std::vector<Part> Sources[SOURCES];

// Where a creek can pass under a road, and the cells where one does.
std::vector<Cell> Crossings;
std::vector<Cell> Bridges;

// Creeks that pass under a road come before the hills and the woods.
bool IsEarly = false;

// What a creek is to do: anything, come to an older one, or pass under a road.
enum class Wish : unsigned char { NONE, MEETING, BRIDGE };

// The creeks laid down, and where one runs already.
struct Creek
{
	Course Parts;
	SourceType From = FROM_SPRING;
	Goal To = Goal::NONE;
	int Cells = 0;
	int Worth = 0;
};
std::vector<Creek> Creeks;

struct Tally
{
	int Opened = 0;				// cells that were rock before
	int Closed = 0;				// or are now
	int Searches = 0;
	int Kinds[(int)Kind::FALL + 1] = {};
	int SecondRuns = 0;
	int Bridges = 0;
} Tallied;

Random2Class Stream;

int Roll(int lo, int hi)
{
	return(Stream(lo, hi));
}


Ground & Ground_At(Cell const & cell)
{
	return(Land.Cells[Index(cell)]);
}


Cell Beside(Cell const & cell, Side side, int cells = 1)
{
	Offset const step = Step(side);
	return(cell + Cell(step.X * cells, step.Y * cells));
}


IsometricTileType Tile_Of(int piece)
{
	return(IsometricTileType(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CREEKS].FirstTile + piece));
}


// Counts the cells from everywhere to the nearest of a list, up to a most.
std::vector<unsigned char> Distances(std::vector<Cell> front, int most)
{
	std::vector<unsigned char> distances((size_t)MapCellStride * MapCellStride, (unsigned char)(most + 1));
	for (Cell const & cell : front) {
		distances[Index(cell)] = 0;
	}
	for (int distance = 1; distance <= most; distance++) {
		std::vector<Cell> next;
		for (Cell const & cell : front) {
			for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const beside = Adjacent_Cell(cell, (FacingType)dir);
				if (My_In_Radar(beside) && distances[Index(beside)] > distance) {
					distances[Index(beside)] = (unsigned char)distance;
					next.push_back(beside);
				}
			}
		}
		front.swap(next);
	}
	return(distances);
}


bool Is_Sand(CellClass const & ground)
{
	return(ground.ITType == IsometricTileTypeClass::SandTile || Is_In_Tiles(ground, IsometricTileTypeClass::ClearToSandLat, LAT_TILES));
}


bool Is_Lush(CellClass const & ground)
{
	return(ground.ITType == IsometricTileTypeClass::GreenTile || Is_In_Tiles(ground, IsometricTileTypeClass::ClearToGreenLat, LAT_TILES)
		|| ground.ITType == IsometricTileTypeClass::RoughTile || Is_In_Tiles(ground, IsometricTileTypeClass::ClearToRoughLat, LAT_TILES));
}


// Does the cell hold nothing that a creek would have to go round, well inside the map?
bool Is_Empty(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	if (ground.Overlay != OVERLAY_NONE || ground.Smudge != SMUDGE_NONE || ground.Cell_Occupier() != NULL || ground.Cell_Terrain(false) != NULL
		|| ground.IsUnderBridge || ground.IsBridgeDeck || !Map.In_Local_Radar(cell)) {
		return(false);
	}
	for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
		Cell const beside = Adjacent_Cell(cell, (FacingType)dir);
		if (!My_In_Radar(beside) || !Map.In_Local_Radar(beside)) {
			return(false);
		}
	}
	return(true);
}


/*
 * Is this the middle of a plain slope? The cells at its sides belong to the same slope, so that nobody has to cross the
 * creek to come up.
 */
bool Is_Slope(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	if (ground.Ramp < RAMP_WEST || ground.Ramp > RAMP_SOUTH || !ground.Is_Tile_Ramp()) {
		return(false);
	}
	bool const is_along_y = ground.Ramp == RAMP_WEST || ground.Ramp == RAMP_EAST;
	for (Side const side : {is_along_y ? NORTH : EAST, is_along_y ? SOUTH : WEST}) {
		CellClass const & other = Map[Beside(cell, side)];
		if (other.Ramp != ground.Ramp || other.Height != ground.Height || !other.Is_Tile_Ramp()) {
			return(false);
		}
	}
	return(true);
}


Side Down_Of(int ramp)
{
	constexpr Side SIDES_OF[] = {NO_SIDE, WEST, NORTH, EAST, SOUTH};
	return(ramp >= RAMP_NONE && ramp <= RAMP_SOUTH ? SIDES_OF[ramp] : NO_SIDE);
}


bool Is_Creek_Ground(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	LandType const land = ground.Land_Type();
	if ((land != LAND_CLEAR && land != LAND_ROUGH) || RMG_Is_Planned_Rail(cell)) {
		return(false);
	}
	return(ground.Ramp == RAMP_NONE ? ground.Is_Tile_Clear() || Is_Sand(ground) || Is_Lush(ground) : Is_Slope(cell));
}


// Lies the very piece of a shore or a cliff here, whole and bare, whose place a mouth or a fall can take?
bool Is_Original(Cell const & at, int piece)
{
	IsometricTileType const first = Is_Kind(piece, Kind::MOUTH) ? IsometricTileTypeClass::ShorePieces : IsometricTileTypeClass::CliffSet;
	if (first == ISOTILE_INVALID) {
		return(false);
	}
	IsometricTileType const tile = IsometricTileType(first + Original(piece));
	for (int y = 0; y < PIECES[piece].Height; y++) {
		for (int x = 0; x < PIECES[piece].Width; x++) {
			Cell const cell = at + Cell(x, y);
			if (!My_In_Radar(cell) || Map[cell].ITType != tile || Map[cell].SubTile != IsometricTileTypes[tile]->SubTile_Index(x, y) || !Is_Empty(cell)) {
				return(false);
			}
		}
	}
	return(true);
}


/*
 * Marks a mouth or a fall that can lie here. The top of a cliff has a rim of stones behind it, one cell deep: there a run
 * cuts through to the fall. Falls have no sisters, and so a symmetric map has none.
 */
void Look_For_Twins(Cell const & at, std::vector<unsigned char> const & is_taken)
{
	int const copies = RMGSymmetry::Copy_Count(RMGPlace::Symmetry());
	for (int number = 0; number < PIECE_COUNT; number++) {
		Piece const & piece = PIECES[number];
		if (!Is_Twin(piece.Is) || (IsEarly && piece.Is == Kind::FALL) || !Is_Original(at, number) || !Has_Sisters(number, copies)) {
			continue;
		}
		Cell const top = at + Cell(piece.Open[0].X, piece.Open[0].Y);
		Cell const foot = at + Cell(piece.Open[1].X, piece.Open[1].Y);
		if (is_taken[Index(top)] || is_taken[Index(foot)]) {
			continue;
		}
		if (piece.Is == Kind::FALL) {
			Cell const rim = Beside(top, piece.Open[0].At);
			Cell const behind = Beside(rim, piece.Open[0].At);
			if (!My_In_Radar(behind) || !Ground_At(behind).IsFree || Ground_At(behind).Down != NO_SIDE
				|| Map[rim].Height != Map[top].Height || Map[behind].Height != Map[top].Height || is_taken[Index(rim)] || !Is_Empty(rim)) {
				continue;
			}
			if (!Ground_At(rim).IsFree) {
				IsometricTileTypeClass const * type = Map[rim].Is_Tile_Cliff() ? IsometricTileTypes[Map[rim].ITType] : NULL;
				if (type == NULL || type->Width != 1 || type->Height != 1) {
					continue;
				}
				Ground_At(rim).IsFree = true;
				Ground_At(rim).Down = NO_SIDE;
				Ground_At(rim).Ends = Goal::NONE;
				Ground_At(rim).Cut = Opposite(piece.Open[0].At);
			}
		}
		Ground_At(top).Twin = (signed char)number;
	}
}


// Is this a straight and level piece of a road that a small bridge can take the place of?
bool Is_Straight_Road(Cell const & cell, RMGRoads::Road & road)
{
	if (!RMGRoads::Find_Road(cell, road) || road.IsAtBridge) {
		return(false);
	}
	int const piece = (int)Map[cell].ITType - HalfCliff::FURTHER_SETS[(int)road.Is].FirstTile;
	return(piece == 0 || piece == 1);
}


/*
 * Marks where a creek can pass under a road: where three straight pieces lie one behind the other, and the ground on both
 * sides of the middle one is free. There the creek runs straight across.
 */
void Look_For_Crossings(std::vector<Cell> const & roads, std::vector<unsigned char> const & is_shut)
{
	if (IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_SMALL_BRIDGES] < HalfCliff::SMALL_BRIDGE_COUNT) {
		return;
	}
	bool const guard_rail = (RandomMapGen.SeedData.Biome == BIOME_TOKYO);
	for (Cell const & cell : roads) {
		RMGRoads::Road road;
		if (!Is_Straight_Road(cell, road) || road.At != cell || RMGPlace::Nearest(cell, Bridges) <= BRIDGES_APART) {
			continue;
		}
		bool const is_along_x = (road.Open & RMGRoads::Bit(RMGRoads::EAST)) != 0;
		Cell const along = is_along_x ? Cell(1, 0) : Cell(0, 1);
		Side const across = is_along_x ? SOUTH : EAST;
		int const wide = RMGRoads::Cells_Wide(road.Is);
		bool is_open = true;
		for (int lane = -1; lane <= wide && is_open; lane++) {
			Cell const here = Beside(cell, across, lane);
			is_open = My_In_Radar(here) && !is_shut[Index(here)] && Is_Empty(here) && Map[here].Height == Map[cell].Height;
			if (is_open && (lane < 0 || lane == wide)) {
				is_open = Map[here].Ramp == RAMP_NONE && Is_Creek_Ground(here);
				continue;
			}
			if (guard_rail && RMG_Is_Planned_Rail(here)) {
				is_open = false;
				break;
			}
			for (Cell const & part : {here - along, here + along}) {
				RMGRoads::Road other;
				is_open = is_open && (!guard_rail || !RMG_Is_Planned_Rail(part))
					&& Is_Straight_Road(part, other) && other.Is == road.Is && other.Open == road.Open && Is_Empty(part) && Map[part].Height == Map[cell].Height;
			}
		}
		if (is_open) {
			Crossings.push_back(cell);
		}
		for (int lane = -1; lane <= wide && is_open; lane++) {
			Ground & ground = Ground_At(Beside(cell, across, lane));
			ground.IsFree = true;
			ground.IsCrossed = true;
			ground.Down = NO_SIDE;
			ground.Toll = 0;
			ground.Ends = Goal::NONE;
			ground.Cut = across;
		}
	}
}


/*
 * On a symmetric map every creek has its copies. So only ground of the half that decides counts, a cell off its rim, and
 * only what is alike in all copies.
 */
void Fold_Copies(std::vector<Cell> const & cells)
{
	Field const whole = Land;
	int const copies = RMGSymmetry::Copy_Count(RMGPlace::Symmetry());
	for (Cell const & cell : cells) {
		Ground & ground = Ground_At(cell);
		bool is_own = RMGPlace::Is_Own_Half(cell);
		for (int dir = FACING_FIRST; is_own && dir < FACING_COUNT; dir++) {
			is_own = RMGPlace::Is_Own_Half(Adjacent_Cell(cell, (FacingType)dir));
		}
		if (!is_own) {
			ground = Ground();
			continue;
		}
		for (int copy = 1; copy < copies; copy++) {
			Cell const place = Copy_Of(cell, 1, 1, copy);
			Ground const & other = whole.At(place.X, place.Y);
			ground.IsFree = ground.IsFree && other.IsFree && other.IsCrossed == ground.IsCrossed && other.Level == ground.Level
				&& other.Down == (ground.Down == NO_SIDE ? NO_SIDE : Turned(ground.Down, copy));
			ground.Ends = std::min(ground.Ends, other.Ends);
			if (ground.Twin != NO_PIECE && (other.Twin != Sister(ground.Twin, copy) || other.Level != ground.Level)) {
				ground.Twin = NO_PIECE;
			}
		}
	}
}


/*
 * Looks at the finished ground: where a creek may lie, how gladly it goes there, and where it can end. Returns how many
 * cells of the map are dry.
 */
int Look_At_Ground(std::vector<Cell> & cells)
{
	Land.Width = MapCellStride;
	Land.Height = MapCellStride;
	Land.Cells.assign((size_t)MapCellStride * MapCellStride, Ground());

	int dry = 0;
	std::vector<Cell> works;
	std::vector<Cell> roads;		// straight pieces that a creek can pass under
	std::vector<Cell> bridges;
	std::vector<Cell> springs;		// of Tiberium
	std::vector<Cell> waters;
	std::vector<Cell> bogs;
	std::vector<unsigned char> is_tree((size_t)MapCellStride * MapCellStride, 0);
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell)) {
			continue;
		}
		cells.push_back(cell);
		LandType const land = cptr->Land_Type();
		dry += Map.In_Local_Radar(cell) && !RMGPlace::Is_Land_Closed(land) ? 1 : 0;
		if (cptr->IsUnderBridge || cptr->IsBridgeDeck || cptr->Is_Bridge_Here() || cptr->Is_Tile_High_Bridge() || Overlay_Is_Any_Low_Bridge(cptr->Overlay)) {
			bridges.push_back(cell);
		} else if (RMGRoads::Road road; Is_Straight_Road(cell, road)) {
			roads.push_back(cell);
		} else if (land == LAND_ROAD || land == LAND_RAILROAD || RMGPlace::Is_Road(cell) || RMG_Is_On_Farm(cell) || RMG_Is_On_Airport(cell)
			|| HalfCliff::Is_Logging_Ground(IsometricTileTypeClass::Further_Set(cptr->ITType))
			|| (cptr->Overlay != OVERLAY_NONE && (OverlayTypes[cptr->Overlay]->IsTiberium || OverlayTypes[cptr->Overlay]->IsVeins || OverlayTypes[cptr->Overlay]->IsVeinholeMonster))) {
			works.push_back(cell);
		}
		if (cptr->Is_Tile_With_Water()) {
			waters.push_back(cell);
		}
		if (Is_In_Tiles(*cptr, IsometricTileTypeClass::SwampPatchSet, IsometricTileTypeClass::SwampPatchCount)) {
			bogs.push_back(cell);
		}
		TerrainClass const * terrain = cptr->Cell_Terrain(false);
		if (terrain != NULL) {
			is_tree[Index(cell)] = terrain->Class->IsTiberiumSpawn ? 0 : 1;
			if (terrain->Class->IsTiberiumSpawn) {
				springs.push_back(cell);
			}
		}
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const & building = *Buildings[i];
		for (Cell const * part = building.Class->Occupy_List(true); *part != REFRESH_EOL; part++) {
			Cell const cell = building.Get_Cell() + *part;
			if (My_In_Radar(cell)) {
				(building.Class->IsBridgeRepairHut ? bridges : works).push_back(cell);
			}
		}
	}

	std::vector<unsigned char> const to_works = Distances(works, WORKS_REACH);
	std::vector<unsigned char> const to_road = Distances(roads, WORKS_REACH);
	std::vector<unsigned char> const to_bridge = Distances(bridges, BRIDGE_REACH);
	std::vector<unsigned char> const to_spring = Distances(springs, TREE_REACH);
	std::vector<unsigned char> const to_water = Distances(waters, WATER_REACH);
	std::vector<unsigned char> const to_bog = Distances(bogs, 1);
	std::vector<Cell> const starts = RMGPlace::Start_Cells();
	std::uint32_t const salt = (std::uint32_t)Roll(0, 0x7FFFFFFE);
	std::uint32_t const fine_salt = (std::uint32_t)Roll(0, 0x7FFFFFFE);
	int lowest = INT_MAX;
	std::vector<unsigned char> is_taken((size_t)MapCellStride * MapCellStride, 0);
	std::vector<unsigned char> is_shut = is_taken;		// The same without the straight roads.
	for (Cell const & cell : cells) {
		Ground & ground = Ground_At(cell);
		ground.Level = (signed char)Map[cell].Height;
		int const number = Index(cell);
		is_shut[number] = to_works[number] <= WORKS_REACH || to_bridge[number] <= BRIDGE_REACH || to_spring[number] <= TREE_REACH
			|| RMGPlace::Nearest(cell, starts) <= START_REACH;
		is_taken[number] = is_shut[number] || to_road[number] <= WORKS_REACH;
		if (is_taken[number] || !Is_Empty(cell) || !Is_Creek_Ground(cell)) {
			continue;
		}
		ground.IsFree = true;
		ground.Down = Down_Of(Map[cell].Ramp);
		lowest = std::min(lowest, (int)ground.Level);

		// Slow hills of tolls bend the way, and small ones on top of them make it uneven.
		int const toll = (RMGUndergrowth::Slow_Noise(cell.X, cell.Y, salt) + 100) / 5 + (RMGUndergrowth::Slow_Noise(2 * cell.X, 2 * cell.Y, fine_salt) + 100) * 3 / 25;
		ground.Toll = (unsigned char)(toll + (Is_Sand(Map[cell]) ? 12 : 0) + (to_water[number] <= SHORE_REACH ? 40 - 8 * to_water[number] : 0));
	}
	for (Cell const & cell : cells) {
		Ground & ground = Ground_At(cell);
		if (!ground.IsFree || ground.Down != NO_SIDE || to_water[Index(cell)] <= WATER_REACH) {
			continue;
		}
		if (IsEarly) {
			// It can end anywhere: a wood will grow there.
			ground.Ends = RMGPlace::Nearest(cell, starts) > GLADE ? Goal::THICKET : Goal::NONE;
			continue;
		}
		int trees = 0;
		for (int y = -WOOD_REACH; y <= WOOD_REACH; y++) {
			for (int x = -WOOD_REACH; x <= WOOD_REACH; x++) {
				Cell const other = cell + Cell(x, y);
				trees += My_In_Radar(other) ? is_tree[Index(other)] : 0;
			}
		}
		ground.Ends = to_bog[Index(cell)] == 1 ? Goal::BOG : trees >= WOOD_TREES ? Goal::THICKET
			: ground.Level == lowest && Is_Lush(Map[cell]) ? Goal::LOWLAND : Goal::NONE;
	}
	for (Cell const & cell : cells) {
		Look_For_Twins(cell, is_taken);
	}
	Look_For_Crossings(roads, is_shut);
	if (RMGPlace::Symmetry() != RMGSymmetry::Mode::None) {
		Fold_Copies(cells);
	}
	return(dry);
}


// Does a cliff or a mountain rise on this side of a cell?
bool Is_Below_Rock(Cell const & cell, Side side)
{
	Cell const next = Beside(cell, side);
	if (!My_In_Radar(next) || (!Map[next].Is_Tile_Cliff() && !Is_In_Tiles(Map[next], IsometricTileTypeClass::MountainSet, IsometricTileTypeClass::MountainCount))) {
		return(false);
	}
	for (int cells = 1; cells <= ROCK_REACH; cells++) {
		Cell const other = Beside(cell, side, cells);
		if (My_In_Radar(other) && Map[other].Height >= Map[cell].Height + ROCK_LEVELS) {
			return(true);
		}
	}
	return(false);
}


/*
 * Lists where a creek can begin: with a spring or an end that has rock at its back, or with an end in a thicket on higher
 * ground. A map without any of them takes a thicket wherever it stands.
 */
void Find_Sources(std::vector<Cell> const & cells)
{
	for (std::vector<Part> & list : Sources) {
		list.clear();
	}
	int const copies = RMGSymmetry::Copy_Count(RMGPlace::Symmetry());
	int lowest = INT_MAX;
	for (Cell const & cell : cells) {
		lowest = Ground_At(cell).IsFree ? std::min(lowest, (int)Ground_At(cell).Level) : lowest;
	}
	std::vector<Part> low;
	for (Cell const & cell : cells) {
		if (!Ground_At(cell).IsFree) {
			continue;
		}
		for (int number = 0; number < PIECE_COUNT; number++) {
			Piece const & piece = PIECES[number];
			Part const part = {number, cell.X, cell.Y};
			if (piece.Count != 1 || !Has_Sisters(number, copies) || !Is_Room(Land, part)) {
				continue;
			}
			bool is_below = false;
			bool is_blocked = false;
			for (int y = 0; y < piece.Height; y++) {
				for (int x = 0; x < piece.Width; x++) {
					for (int side = 0; side < SIDES; side++) {
						if (Is_Below_Rock(cell + Cell(x, y), (Side)side)) {
							(side == piece.Open[0].At ? is_blocked : is_below) = true;
						}
					}
				}
			}
			if (is_blocked) {
				continue;
			}
			if (is_below) {
				Sources[piece.Is == Kind::SPRING ? FROM_SPRING : FROM_ROCK].push_back(part);
			} else if (piece.Is == Kind::END && Ground_At(cell).Ends == Goal::THICKET) {
				(Ground_At(cell).Level > lowest ? Sources[FROM_WOOD] : low).push_back(part);
			}
		}
	}
	if (std::all_of(std::begin(Sources), std::end(Sources), [](std::vector<Part> const & list) { return(list.empty()); })) {
		Sources[FROM_WOOD] = low;
	}
}


bool Pick_Source(Part & part, SourceType & from)
{
	constexpr int SHARES[SOURCES] = {5, 2, 4};

	int all = 0;
	for (int type = 0; type < SOURCES; type++) {
		all += Sources[type].empty() ? 0 : SHARES[type];
	}
	if (all == 0) {
		return(false);
	}
	int pick = Roll(1, all);
	int type = 0;
	while (Sources[type].empty() || pick > SHARES[type]) {
		pick -= Sources[type].empty() ? 0 : SHARES[type];
		type++;
	}
	from = (SourceType)type;
	part = Sources[type][Roll(0, (int)Sources[type].size() - 1)];
	return(true);
}


int Cells_To_Creek(Part const & part)
{
	int nearest = INT_MAX;
	for (Creek const & creek : Creeks) {
		for (Part const & other : creek.Parts) {
			nearest = std::min(nearest, Cells_Between(part, other));
		}
	}
	return(nearest);
}


int Cells_To_Crossing(Part const & part)
{
	int nearest = INT_MAX;
	for (Cell const & cell : Crossings) {
		if (Ground_At(cell).IsFree) {
			nearest = std::min(nearest, Cells_Between(part, {0, cell.X, cell.Y}));
		}
	}
	return(nearest);
}


/*
 * Looks for the ways of some springs and picks one of them, the better the likelier. Only those count that fulfil the wish.
 */
bool Find_Creek(Wish wish, Creek & found)
{
	int const wanted = Roll(SHORTEST_WISH, MOST_CELLS);
	std::vector<Creek> ways;
	int all = 0;
	int tries = wish == Wish::BRIDGE ? CROSS_TRIES : TRIES;
	for (int looks = wish == Wish::BRIDGE ? CROSS_LOOKS : TRIES; looks > 0 && tries > 0 && (int)ways.size() < WAYS; looks--) {
		Creek creek;
		Part source;
		if (!Pick_Source(source, creek.From)) {
			return(false);
		}
		int const cells = Cells_To_Creek(source);
		if (cells < CREEK_ROOM || (wish == Wish::MEETING && cells > JOIN_REACH) || (wish == Wish::BRIDGE && Cells_To_Crossing(source) > CROSS_REACH) || !Is_Room(Land, source)) {
			continue;
		}
		tries--;
		Search search(Land, source, std::min(wanted + 8, MOST_CELLS), (std::uint32_t)Roll(0, 0x7FFFFFFE));
		Tallied.Searches++;
		std::erase_if(search.Arrivals, [wish](Search::Arrival const & arrival) {
			return((wish == Wish::MEETING && arrival.At != Goal::MEETING) || (wish == Wish::BRIDGE && !arrival.HasBridge));
		});
		int const pick = Choose_Arrival(search.Arrivals, wanted, Roll);
		if (pick >= 0) {
			Search::Arrival const & arrival = search.Arrivals[pick];
			creek.Parts = search.Way_To(arrival);
			creek.To = arrival.At;
			creek.Cells = arrival.Cells;
			creek.Worth = Worth(arrival, wanted);
			all += creek.Worth * creek.Worth;
			ways.push_back(creek);
		}
	}
	if (ways.empty()) {
		return(false);
	}
	int pick = Roll(1, all);
	size_t way = 0;
	while (pick > ways[way].Worth * ways[way].Worth) {
		pick -= ways[way].Worth * ways[way].Worth;
		way++;
	}
	found = ways[way];
	return(true);
}


void Lay_Piece(Cell const & at, int number)
{
	IsometricTileType const tile = Tile_Of(number);
	IsometricTileTypeClass * type = IsometricTileTypes[tile];
	for (int y = 0; y < type->Height; y++) {
		for (int x = 0; x < type->Width; x++) {
			Cell const cell = at + Cell(x, y);
			bool const was_closed = RMGPlace::Is_Land_Closed(Map[cell].Land_Type());
			RMGPlace::Set_Tile(cell, tile, type->SubTile_Index(x, y));
			MapRegionClass::CellData::Set_Inviolate(cell);
			bool const is_closed = RMGPlace::Is_Land_Closed(Map[cell].Land_Type());
			Tallied.Opened += was_closed && !is_closed ? 1 : 0;
			Tallied.Closed += is_closed && !was_closed ? 1 : 0;
		}
	}
}


// Puts a small bridge in the place of the road on this cell. False where there is none, or where the bridge lies already.
bool Lay_Bridge(Cell const & cell, bool is_wooden)
{
	RMGRoads::Road road;
	if (!Is_Straight_Road(cell, road)) {
		return(HalfCliff::Further_Of_Tile((int)Map[cell].ITType) == HalfCliff::FURTHER_SMALL_BRIDGES);
	}
	bool const is_along_x = (road.Open & RMGRoads::Bit(RMGRoads::EAST)) != 0;
	int const wide = RMGRoads::Cells_Wide(road.Is);
	int const width = is_along_x ? 3 : wide;
	int const cells = 3 * wide;
	Cell const at = road.At - (is_along_x ? Cell(1, 0) : Cell(0, 1));
	if (RandomMapGen.SeedData.Biome == BIOME_TOKYO) {
		for (int n = 0; n < cells; n++) {
			if (RMG_Is_Planned_Rail(at + Cell(n % width, n / width))) {
				return(true);
			}
		}
	}
	int const tile = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SMALL_BRIDGES].FirstTile + HalfCliff::Small_Bridge((int)road.Is, is_along_x, is_wooden);
	for (int n = 0; n < cells; n++) {
		RMGPlace::Set_Tile(at + Cell(n % width, n / width), tile, n);
		MapRegionClass::CellData::Set_Inviolate(at + Cell(n % width, n / width));
	}
	Tallied.Bridges++;
	return(true);
}


/*
 * Marks a creek for those that come after it: they keep off, or join a run or a bend. On a symmetric map none can join, for
 * a meeting has not its sisters.
 */
void Mark_Creek(Creek const & creek)
{
	bool const can_join = RMGPlace::Symmetry() == RMGSymmetry::Mode::None;
	for (int n = 0; n < (int)creek.Parts.size(); n++) {
		Part const & part = creek.Parts[n];
		Piece const & piece = PIECES[part.Piece];
		for (int y = -1; y <= piece.Height; y++) {
			for (int x = -1; x <= piece.Width; x++) {
				Ground & ground = Ground_At(Cell(part.X + x, part.Y + y));
				ground.IsBeside = true;
				ground.Ends = Goal::NONE;
				if (x >= 0 && y >= 0 && x < piece.Width && y < piece.Height) {
					ground.IsFree = false;
					ground.Twin = NO_PIECE;
					ground.In = NO_SIDE;
					ground.Out = NO_SIDE;
				}
			}
		}
		int const in = Way_In(creek.Parts, n);
		Cell const cell(part.X, part.Y);
		if (can_join && in >= 0 && (piece.Is == Kind::RUN || piece.Is == Kind::BEND) && Ground_At(cell).Cut == NO_SIDE && RMGPlace::Nearest(cell, Bridges) > 1) {
			Ground_At(cell).In = piece.Open[in].At;
			Ground_At(cell).Out = piece.Open[1 - in].At;
		}
	}
}


// Lays a creek and its copies.
void Lay_Creek(Creek const & creek)
{
	int const copies = RMGSymmetry::Copy_Count(RMGPlace::Symmetry());
	for (int n = 0; n < (int)creek.Parts.size(); n++) {
		Part const & part = creek.Parts[n];
		Piece const & piece = PIECES[part.Piece];
		bool const is_crossed = Ground_At(Cell(part.X, part.Y)).IsCrossed;
		bool const is_wooden = is_crossed && Roll(0, 1) == 0;
		for (int copy = 0; copy < copies; copy++) {
			Cell const at = Copy_Of(Cell(part.X, part.Y), piece.Width, piece.Height, copy);
			if (is_crossed && Lay_Bridge(at, is_wooden)) {
				Bridges.push_back(at);
			} else {
				Lay_Piece(at, Sister(part.Piece, copy));
			}
		}
		for (int y = -BRIDGES_APART; is_crossed && y <= BRIDGES_APART; y++) {
			for (int x = -BRIDGES_APART; x <= BRIDGES_APART; x++) {
				Cell const other(part.X + x, part.Y + y);
				if (My_In_Radar(other) && Ground_At(other).IsCrossed) {
					Ground_At(other).IsFree = false;
				}
			}
		}
		Tallied.Kinds[(int)piece.Is]++;
		Tallied.SecondRuns += n > 0 && piece.Is == Kind::RUN && Is_Kind(creek.Parts[n - 1].Piece, Kind::RUN) ? 1 : 0;
	}
	Mark_Creek(creek);
}


// Has a wood grow beside an end of an early creek, and beside its copies.
void Plant_Wood(Part const & part)
{
	for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
		Cell const cell = Adjacent_Cell(Cell(part.X, part.Y), (FacingType)dir);
		if (!My_In_Radar(cell) || !Ground_At(cell).IsFree || Ground_At(cell).IsCrossed || Ground_At(cell).Down != NO_SIDE) {
			continue;
		}
		for (int copy = 0; copy < RMGSymmetry::Copy_Count(RMGPlace::Symmetry()); copy++) {
			MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(Copy_Of(cell, 1, 1, copy));
			data.RoughTileChance = 0.003;		// Seed_Vegetation leaves a cell alone that has a chance already.
			data.GreenTileChance = 0;
			data.SandTileChance = 0;
			data.ForestChance = 1;
		}
		return;
	}
}


// Keeps the hills and the beaches off an early creek, and gives it the woods it comes from and ends in.
void Guard_Creek(Creek const & creek)
{
	for (Part const & part : creek.Parts) {
		Piece const & piece = PIECES[part.Piece];
		for (int copy = 0; copy < RMGSymmetry::Copy_Count(RMGPlace::Symmetry()); copy++) {
			for (int y = -1; y <= piece.Height; y++) {
				for (int x = -1; x <= piece.Width; x++) {
					Cell const cell = Copy_Of(Cell(part.X + x, part.Y + y), 1, 1, copy);
					if (My_In_Radar(cell)) {
						MapRegionClass::Get_Cell_Data(cell).HillFlat = true;
						RMG_Clear_Beach(cell);
					}
				}
			}
		}
	}
	if (creek.From == FROM_WOOD) {
		Plant_Wood(creek.Parts.front());
	}
	if (creek.To == Goal::THICKET) {
		Plant_Wood(creek.Parts.back());
	}
}


// Gives the ground beside a creek its edges.
void Blend_Banks(Creek const & creek)
{
	int const copies = RMGSymmetry::Copy_Count(RMGPlace::Symmetry());
	for (Part const & part : creek.Parts) {
		Piece const & piece = PIECES[part.Piece];
		for (int copy = 0; copy < copies; copy++) {
			Cell const at = Copy_Of(Cell(part.X, part.Y), piece.Width, piece.Height, copy);
			bool const is_swapped = (copy & 2) != 0;
			for (int y = -1; y <= (is_swapped ? piece.Width : piece.Height); y++) {
				for (int x = -1; x <= (is_swapped ? piece.Height : piece.Width); x++) {
					if (My_In_Radar(at + Cell(x, y))) {
						Map[at + Cell(x, y)].Fixup_LAT();
					}
				}
			}
		}
	}
}


// How many pieces show their water running another way than the creek was laid (creekway.h). It may where neither end tells.
int Count_Turned(void)
{
	int turned = 0;
	for (Creek const & creek : Creeks) {
		for (int n = 0; n < (int)creek.Parts.size(); n++) {
			Part const & part = creek.Parts[n];
			Cell const cell(part.X, part.Y);
			if (Map[cell].ITType != Tile_Of(part.Piece)) {
				continue;		// Another creek has joined here.
			}
			bool const is_against = n == 0 ? Is_Kind(part.Piece, Kind::END) : Way_In(creek.Parts, n) == 1 && !Is_Kind(part.Piece, Kind::MEET);
			turned += CreekWay::Against(cell) != is_against ? 1 : 0;
		}
	}
	return(turned);
}


// Has the theater every piece, each in its size?
bool Has_Pieces(void)
{
	if (IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_CREEKS] < PIECE_COUNT) {
		return(false);
	}
	for (int number = 0; number < PIECE_COUNT; number++) {
		IsometricTileTypeClass * type = IsometricTileTypes[Tile_Of(number)];
		if (!type->Load_Tile_Image() || type->Width != PIECES[number].Width || type->Height != PIECES[number].Height) {
			DebugString("[CREEK] ERROR tile %d is not the creek piece it should be, no creeks\n", (int)Tile_Of(number));
			return(false);
		}
	}
	return(true);
}


void Log_Creeks(int dry, int wanted)
{
	static char const * const FROM[SOURCES] = {"spring", "rock", "wood"};
	static char const * const TO[(int)Goal::COUNT] = {"none", "lowland", "thicket", "bog", "meeting", "mouth"};

	std::string text;
	int cells = 0;
	for (Creek const & creek : Creeks) {
		Part const & source = creek.Parts.front();
		text += std::string(" ") + FROM[creek.From] + ">" + TO[(int)creek.To] + "=" + std::to_string(creek.Cells) + "@" + std::to_string(source.X) + "," + std::to_string(source.Y);
		cells += creek.Cells;
	}
	auto const count = [](Kind kind) { return(Tallied.Kinds[(int)kind]); };
	DebugString("[CREEK] generated map: creeks=%d of %d copies=%d cells=%d dry=%d springs=%d mouths=%d falls=%d meetings=%d slopes=%d pools=%d runs=%d second_runs=%d bends=%d swings=%d wide=%d ends=%d opened=%d closed=%d turned=%d bridges=%d crossings=%d searches=%d ways:%s\n",
		(int)Creeks.size(), wanted, RMGSymmetry::Copy_Count(RMGPlace::Symmetry()), cells, dry, count(Kind::SPRING), count(Kind::MOUTH), count(Kind::FALL), count(Kind::MEET),
		count(Kind::SLOPE), count(Kind::POOL), count(Kind::RUN), Tallied.SecondRuns, count(Kind::BEND), count(Kind::SWING), count(Kind::WIDE), count(Kind::END),
		Tallied.Opened, Tallied.Closed, Count_Turned(), Tallied.Bridges, (int)Crossings.size(), Tallied.Searches, text.c_str());
}


// Gives back what only one pass needs.
void Clear_Up(void)
{
	Land = Field();
	Crossings.clear();
	for (std::vector<Part> & list : Sources) {
		list.clear();
	}
}

}


/*
 * Lays the creeks that pass under a road. Once the hills have risen their small slopes leave few of them a way, and so they
 * come before the hills, as the roads do. It draws from a random stream of its own.
 */
void RMG_Lay_Road_Creeks(unsigned terrain_seed)
{
	Tallied = Tally();
	Creeks.clear();
	Bridges.clear();
	if (!Has_Pieces()) {
		return;
	}
	IsEarly = true;
	Stream = Random2Class(terrain_seed ^ 0x42524944u);
	std::vector<Cell> cells;
	int const dry = Look_At_Ground(cells);
	if (!Crossings.empty()) {
		Find_Sources(cells);
		bool is_found = true;
		for (int left = Creeks_For(dry, RandomMapGen.SeedData.WaterAmount, RMGSymmetry::Copy_Count(RMGPlace::Symmetry()), Roll); left > 0 && is_found; left--) {
			Creek creek;
			if (Roll(0, 99) < CROSS_CHANCE) {
				is_found = Find_Creek(Wish::BRIDGE, creek);
				if (is_found) {
					Lay_Creek(creek);
					Guard_Creek(creek);
					Creeks.push_back(creek);
				}
			}
		}
	}
	DebugString("[CREEK] under roads: creeks=%d crossings=%d searches=%d\n", (int)Creeks.size(), (int)Crossings.size(), Tallied.Searches);
	IsEarly = false;
	Clear_Up();
}


/*
 * Lays the other creeks. Runs when the land has its shape, its roads, buildings and trees, and before the things beside
 * the roads and the undergrowth, which go round them. It draws from a random stream of its own: a theater without creeks
 * gives the maps it gave before.
 */
void RMG_Lay_Creeks(unsigned terrain_seed)
{
	if (!Has_Pieces()) {
		return;
	}
	Stream = Random2Class(terrain_seed ^ 0x43524545u);
	std::vector<Cell> cells;
	int const dry = Look_At_Ground(cells);
	for (Creek const & creek : Creeks) {
		Mark_Creek(creek);
	}
	Find_Sources(cells);

	int const copies = RMGSymmetry::Copy_Count(RMGPlace::Symmetry());
	int const wanted = Creeks_For(dry, RandomMapGen.SeedData.WaterAmount, copies, Roll);
	for (int misses = 0; (int)Creeks.size() < wanted && misses < MISSES;) {
		Wish const wish = copies == 1 && !Creeks.empty() && Roll(0, 99) < JOIN_CHANCE ? Wish::MEETING : Wish::NONE;
		Creek creek;
		if (Find_Creek(wish, creek)) {
			Lay_Creek(creek);
			Creeks.push_back(creek);
		} else if (wish == Wish::NONE) {
			misses++;
		}
	}
	for (Creek const & creek : Creeks) {
		Blend_Banks(creek);
	}
	CreekWay::Look_At_Map();
	Log_Creeks(dry, wanted);

	Clear_Up();
	Creeks.clear();
	Bridges.clear();
}
