/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's things beside the roads: looks where the roads run, and sets lamps, poles, rails, signs
// and wrecks beside them, by the houses and on the beaches, by the rules of rmgroadside.h.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "overlay.hh"
#include "overtype.h"
#include "rmgplace.h"
#include "rmgroadside.h"
#include "rmgsymmetry.h"
#include "scenario.h"
#include "session.h"
#include "terrain.h"
#include "terrtype.h"

#include "ramp.hh"

#include <algorithm>
#include <map>
#include <string>
#include <string_view>
#include <vector>


namespace {

using namespace RMGPlace;
using RMGRoadside::Offset;
using RMGRoadside::SIDES;
using RMGRoadside::Table;
using RMGRoadside::Thing;
using RMGRoadside::Way;

int const START_REACH = 13;		// Cells kept free round a start.
int const TOWN_REACH = 6;		// A road so near to a house belongs to the town,
int const LAMP_REACH = 8;		// and so near to one it has lamps.
int const HEAD_REACH = 5;		// So near to a bridge a road is its end,
int const FIELD_REACH = 5;		// and so near to a field a place lies by the Tiberium.
int const ROAD_LEAST = 9;		// The shortest road with rows, in cells from end to end.
int const RAIL_LEAST = 3;
int const RAIL_MOST = 6;
int const RAIL_ROOM = 9;		// Between two runs of rails.
int const RAIL_RUNS = 8;
int const NAME_ROOM = 24;		// Between two things of one name.

// The things of the theater in use, as its control file has them.
Table Listed;

// Those the rules know, and their terrain types.
struct Type
{
	TerrainType Id = TERRAIN_NONE;
	int Width = 1;
	int Height = 1;
};
Table Known;
std::vector<Type> KnownTypes;
std::vector<unsigned char> IsKnownType;		// by terrain type

// A cell as the things see it.
struct Spot
{
	bool IsRoad = false;
	bool IsEnd = false;			// of a road, at a bridge
	bool IsFree = false;
	bool IsApproach = false;		// free as well, but beside the way up to a bridge: for rails only
	bool IsRailMargin = false;		// free ground within 1 cell of a grade crossing: for PNWXNG masts only
	bool IsStamped = false;			// road tile already upgraded to a crosswalk or grade-crossing approach
	unsigned char Sides[SIDES] = {};	// how far off a road lies on each side: one or two cells, 0 for none
	short Road = -1;			// of a road cell: which road it belongs to,
	short Walk = -1;			// and how far along that it lies
};
std::vector<Spot> Spots;

// What stands already. A lone one is no part of a row.
struct Stand
{
	Cell At;
	int Line;
	bool IsLone;
};
std::vector<Stand> Standing;
std::vector<Cell> Homes;
int ActiveMaxThings = RMGRoadside::MOST_THINGS;
int ActiveMaxLamps = RMGRoadside::MOST_LAMPS;

bool Is_Tokyo_Theater(void)
{
	return(Scen != NULL && Scen->Theater == THEATER_TOKYO);
}

bool Is_Urban_Sidewalk_Pavement(CellClass const & ground)
{
	return(ground.Is_Tile_Pavement()
		|| ground.Is_Tile_Misc_Pavement()
		|| Is_In_Tiles(ground, IsometricTileTypeClass::ClearToPaveLat, LAT_TILES));
}

struct Tally
{
	int Poles = 0;				// in rows,
	int Lamps = 0;
	int Rails = 0;
	int Town = 0;				// along the roads of the towns, and along the others,
	int Road = 0;
	int ByHouses = 0;
	int Yards = 0;				// and off the roads
	int Shore = 0;
	int Signals = 0;			// BC intersection signals, crossings, and barrier bullnose ends
	int Crosswalks = 0;
	int Refused = 0;			// would have closed a way
} Tallied;

Random2Class Stream;

int Roll(int lo, int hi)
{
	return(Stream(lo, hi));
}


Spot & Spot_At(Cell const & cell)
{
	return(Spots[Index(cell)]);
}


Cell Beside(Cell const & cell, Way side, int cells = 1)
{
	Offset const step = RMGRoadside::Step(side);
	return(cell + Cell(step.X * cells, step.Y * cells));
}


void Shuffle(std::vector<Cell> & cells)
{
	for (int i = (int)cells.size() - 1; i > 0; i--) {
		int const other = Roll(0, i);
		std::swap(cells[i], cells[other]);
	}
}


int Cells_Between(Cell const & a, Cell const & b)
{
	return(std::max(abs(a.X - b.X), abs(a.Y - b.Y)));
}


bool Is_By_House(Cell const & cell, int reach)
{
	return(Nearest(cell, Homes) <= reach);
}


bool Is_Lone_Near(Cell const & cell, int reach)
{
	return(std::any_of(Standing.begin(), Standing.end(), [&](Stand const & stand) { return(stand.IsLone && Cells_Between(stand.At, cell) <= reach); }));
}


bool Is_Kind_Near(Cell const & cell, std::string_view kind, int reach)
{
	return(std::any_of(Standing.begin(), Standing.end(), [&](Stand const & stand) { return(Known[stand.Line].Kind == kind && Cells_Between(stand.At, cell) <= reach); }));
}


// Stands the very same thing within reach, or one of its kind?
bool Is_Like_Near(Cell const & cell, int line, int name_reach, int kind_reach)
{
	return(std::any_of(Standing.begin(), Standing.end(), [&](Stand const & stand) { return(stand.Line == line && Cells_Between(stand.At, cell) <= name_reach); })
		|| Is_Kind_Near(cell, Known[line].Kind, kind_reach));
}


// Has the map all the things of a kind it may have? Only the lamps are counted, for they light the ground at night.
bool Is_Kind_Full(std::string_view kind)
{
	return(kind == "lamp" && std::count_if(Standing.begin(), Standing.end(), [&](Stand const & stand) { return(Known[stand.Line].Kind == kind); })
		+ RMGSymmetry::Copy_Count(Symmetry()) > ActiveMaxLamps);
}


bool Is_Tiberium_Near(Cell const & cell)
{
	for (int y = -FIELD_REACH; y <= FIELD_REACH; y++) {
		for (int x = -FIELD_REACH; x <= FIELD_REACH; x++) {
			Cell const other = cell + Cell(x, y);
			if (My_In_Radar(other) && Map[other].Tiberium_Type_Here() != TIBERIUM_NONE) {
				return(true);
			}
		}
	}
	return(false);
}


bool Is_Dirt(Cell const & road)
{
	return(Map[road].Is_Tile_Dirt_Road() || Map[road].Is_Tile_Footpath());
}


// Open ground that holds nothing, off the roads. The two cells below a tree lie behind its picture.
// On THEATER_TOKYO, urban PaveTile / MiscPaveTile / ClearToPaveLat cells form sidewalks & plazas rather than road carriageways.
bool Is_Free_Ground(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	LandType const land = ground.Land_Type();
	bool const open_land = (land == LAND_CLEAR || land == LAND_ROUGH || (Is_Tokyo_Theater() && Is_Urban_Sidewalk_Pavement(ground)));
	return(open_land && !ground.Is_Tile_Creek() && Map.In_Local_Radar(cell) && ground.Ramp == RAMP_NONE && ground.Overlay == OVERLAY_NONE
		&& ground.Cell_Occupier() == NULL && !ground.IsUnderBridge && !ground.IsBridgeDeck
		&& Map[cell + Cell(-1, 0)].Cell_Terrain(false) == NULL && Map[cell + Cell(0, -1)].Cell_Terrain(false) == NULL);
}


/*
 * Looks at the finished ground: where its roads run, and which cells beside them are free. The cells round a building stay
 * empty, for its door and for whoever repairs the bridge (on dense Tokyo streets, 1-cell urban sidewalks stay open beside
 * regular buildings while bridge repair huts and unit factories keep their 1-cell clearance ring).
 */
void Look_At_Ground(void)
{
	bool const is_tokyo = Is_Tokyo_Theater();
	Spots.assign((size_t)MapCellStride * MapCellStride, Spot());
	Standing.clear();
	Homes.clear();
	std::vector<Cell> const starts = Start_Cells();
	std::vector<Cell> cells;
	std::vector<Cell> bridges;
	std::vector<Cell> rails;
	int playable_cells = 0;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell)) {
			continue;
		}
		cells.push_back(cell);
		if (Map.In_Local_Radar(cell)) {
			playable_cells++;
		}
		bool const is_bridge = cptr->IsUnderBridge || cptr->IsBridgeDeck || Overlay_Is_Any_Low_Bridge(cptr->Overlay);
		if (is_bridge) {
			bridges.push_back(cell);
		}
		bool const is_rail = (cptr->Land_Type() == LAND_RAILROAD);
		if (is_rail) {
			rails.push_back(cell);
		}
		bool const is_tokyo_sidewalk = is_tokyo && Is_Urban_Sidewalk_Pavement(*cptr);
		Spot_At(cell).IsRoad = !is_bridge && !is_rail && !is_tokyo_sidewalk && cptr->Land_Type() == LAND_ROAD;
		bool const is_free = !is_rail && Is_Free_Ground(cell) && Nearest(cell, starts) > START_REACH;
		Spot_At(cell).IsFree = is_free && MapRegionClass::CellData::Is_Not_Inviolate(cell);
		Spot_At(cell).IsApproach = is_free && !Spot_At(cell).IsFree;
	}
	ActiveMaxThings = RMGRoadside::Max_Things(playable_cells, is_tokyo);
	ActiveMaxLamps = RMGRoadside::Max_Lamps(playable_cells, is_tokyo);

	// Keep roadside props and poles off railroad tracks and out of a 1-cell margin around grade crossings.
	for (Cell const & rail : rails) {
		Spot_At(rail).IsFree = false;
		Spot_At(rail).IsApproach = false;
		bool is_crossing = false;
		for (int side = 0; side < SIDES && !is_crossing; side++) {
			Cell const adj = Beside(rail, (Way)side);
			is_crossing = My_In_Radar(adj) && Spot_At(adj).IsRoad;
		}
		if (is_crossing) {
			for (int y = -1; y <= 1; y++) {
				for (int x = -1; x <= 1; x++) {
					Cell const margin = rail + Cell(x, y);
					if (My_In_Radar(margin)) {
						if (Spot_At(margin).IsFree && Map[margin].Land_Type() != LAND_RAILROAD) {
							Spot_At(margin).IsRailMargin = true;
						}
						Spot_At(margin).IsFree = false;
						Spot_At(margin).IsApproach = false;
					}
				}
			}
		}
	}

	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const & building = *Buildings[i];
		if (!building.Class->IsBridgeRepairHut && (RandomMapGen.SeedData.Cities > 0 || is_tokyo)) {
			Homes.push_back(building.Get_Cell());
		}
		int const ring = (!is_tokyo || building.Class->IsBridgeRepairHut || building.Class->ToBuild == RTTI_UNITTYPE) ? 1 : 0;
		for (Cell const * part = building.Class->Occupy_List(true); *part != REFRESH_EOL; part++) {
			for (int y = -ring; y <= ring; y++) {
				for (int x = -ring; x <= ring; x++) {
					Cell const cell = building.Get_Cell() + *part + Cell(x, y);
					if (My_In_Radar(cell)) {
						Spot_At(cell).IsFree = false;
						Spot_At(cell).IsApproach = false;
						Spot_At(cell).IsRailMargin = false;
					}
				}
			}
		}
	}

	for (Cell const & bridge : bridges) {
		for (int y = -HEAD_REACH; y <= HEAD_REACH; y++) {
			for (int x = -HEAD_REACH; x <= HEAD_REACH; x++) {
				Cell const cell = bridge + Cell(x, y);
				if (My_In_Radar(cell)) {
					Spot_At(cell).IsEnd = Spot_At(cell).IsRoad;
				}
			}
		}
	}

	for (Cell const & cell : cells) {
		Spot & spot = Spot_At(cell);
		bool is_end = false;
		for (int side = 0; (spot.IsFree || spot.IsApproach) && side < SIDES; side++) {
			Cell const first = Beside(cell, (Way)side);
			Cell const second = Beside(cell, (Way)side, 2);
			if (My_In_Radar(first) && Spot_At(first).IsRoad) {
				spot.Sides[side] = 1;
				is_end = is_end || Spot_At(first).IsEnd;
			} else if (My_In_Radar(first) && My_In_Radar(second) && Spot_At(second).IsRoad && Is_Way(first)) {
				spot.Sides[side] = 2;
			}
		}
		spot.IsApproach = spot.IsApproach && is_end;
	}
}


bool Is_Beside_Road(Cell const & cell, int reach)
{
	Spot const & spot = Spot_At(cell);
	return(std::any_of(std::begin(spot.Sides), std::end(spot.Sides), [&](int cells) { return(cells != 0 && cells <= reach); }));
}


// The cell of the road on this side of a free cell.
Cell Road_At(Cell const & cell, Way side)
{
	return(Beside(cell, side, Spot_At(cell).Sides[(int)side]));
}


// The axis a road runs along at one of its cells. ANY where neither is longer.
Way Axis_At(Cell const & road)
{
	int const FAR_ENOUGH = 8;
	int runs[SIDES] = {};
	for (int side = 0; side < SIDES; side++) {
		Cell next = Beside(road, (Way)side);
		while (runs[side] < FAR_ENOUGH && My_In_Radar(next) && Spot_At(next).IsRoad) {
			runs[side]++;
			next = Beside(next, (Way)side);
		}
	}
	int const x = runs[(int)Way::EAST] + runs[(int)Way::WEST];
	int const y = runs[(int)Way::NORTH] + runs[(int)Way::SOUTH];
	return(x > y ? Way::X : y > x ? Way::Y : Way::ANY);
}


unsigned Places_At(Cell const & cell, Way side)
{
	Cell const road = Road_At(cell, side);
	unsigned places = Is_By_House(cell, TOWN_REACH) ? RMGRoadside::TOWN : Is_Dirt(road) ? RMGRoadside::DIRT : RMGRoadside::PAVED;
	if (Spot_At(road).IsEnd) {
		places |= RMGRoadside::BRIDGE;
	}
	if (Is_Tiberium_Near(cell)) {
		places |= RMGRoadside::TIBERIUM;
	}
	return(places);
}


/*
 * How many places something gets that has its road on this side. Few roads of a symmetric map are copies of each other. So
 * each side of the map gets things of its own beside them, and such a thing has copies only where they lie by a road as well.
 */
int Copies_At(Cell const & at, int width, int height, Way side, Way faces)
{
	int const copies = RMGSymmetry::Copy_Count(Symmetry());
	for (int copy = 1; copy < copies; copy++) {
		Cell const place = Copy_Of(at, width, height, copy);
		Way const turned = RMGRoadside::Turned(side, copy);
		if (!My_In_Radar(place) || Spot_At(place).Sides[(int)turned] == 0) {
			return(1);
		}
		if ((faces == Way::X || faces == Way::Y) && Axis_At(Road_At(place, turned)) != RMGRoadside::Turned(faces, copy)) {
			return(1);
		}
	}
	return(copies);
}


// Can a cell hold a thing? Beside the way up to a bridge only a rail stands.
bool Is_Open(Cell const & cell, bool is_rail)
{
	return(My_In_Radar(cell) && (Spot_At(cell).IsFree || (is_rail && Spot_At(cell).IsApproach)));
}


// Is there room for something of this size, and for its copies? Vehicles do not drive through any of it, so none may close a way.
bool Is_Room(Cell const & at, int width, int height, int copies, bool is_rail = false)
{
	int const room = std::max(width, height);
	Cell places[4];
	for (int copy = 0; copy < copies; copy++) {
		Cell const place = Copy_Of(at, width, height, copy);
		if (std::any_of(places, places + copy, [&](Cell const & other) { return(Cells_Between(other, place) <= room); })) {
			return(false);
		}
		places[copy] = place;

		Piece piece = Single_Rock();
		piece.Width = copy < 2 ? width : height;
		piece.Height = copy < 2 ? height : width;
		piece.Ground.assign((size_t)width * height, LAND_ROCK);
		for (int y = 0; y < piece.Height; y++) {
			for (int x = 0; x < piece.Width; x++) {
				if (!Is_Open(place + Cell(x, y), is_rail)) {
					return(false);
				}
			}
		}
		if (!Is_Way_Left(place, piece, true, is_rail)) {
			Tallied.Refused++;
			return(false);
		}
	}
	return(true);
}


/*
 * Puts a thing down where there is room, and its copies. A copy gets the sister of the thing that faces its road; without one
 * nobody gets anything. How many stand now, 0 for none.
 */
int Put_Down(int line, Cell const & at, int copies, bool is_lone)
{
	Type const type = KnownTypes[line];
	int lines[4];
	if ((int)Standing.size() + copies > ActiveMaxThings) {
		return(0);
	}
	for (int copy = 0; copy < copies; copy++) {
		bool const is_swapped = copy >= 2;
		lines[copy] = RMGRoadside::Find_Sister(Known, line, RMGRoadside::Turned(Known[line].Faces, copy));
		if (lines[copy] < 0 || KnownTypes[lines[copy]].Width != (is_swapped ? type.Height : type.Width)
			|| KnownTypes[lines[copy]].Height != (is_swapped ? type.Width : type.Height)) {
			return(0);
		}
	}
	for (int copy = 0; copy < copies; copy++) {
		Cell const place = Copy_Of(at, type.Width, type.Height, copy);
		Type const & own = KnownTypes[lines[copy]];
		new TerrainClass(TerrainTypes[own.Id], place);
		Standing.push_back({place, lines[copy], is_lone});
		for (int y = 0; y < own.Height; y++) {
			for (int x = 0; x < own.Width; x++) {
				Spot_At(place + Cell(x, y)).IsFree = false;
				Spot_At(place + Cell(x, y)).IsApproach = false;
				Spot_At(place + Cell(x, y)).IsRailMargin = false;
			}
		}
	}
	return(copies);
}


int Set_Down(int line, Cell const & at, int copies, bool is_lone)
{
	return(line >= 0 && Is_Room(at, KnownTypes[line].Width, KnownTypes[line].Height, copies) ? Put_Down(line, at, copies, is_lone) : 0);
}


int Set_By_Road(int line, Cell const & at, Way side, bool is_lone)
{
	return(line >= 0 ? Set_Down(line, at, Copies_At(at, KnownTypes[line].Width, KnownTypes[line].Height, side, Known[line].Faces), is_lone) : 0);
}


// Picks one of the things that pass a test, by their weights. -1 without any.
template<class Test>
int Choose_Thing(Test && test)
{
	std::vector<int> lines;
	for (int line = 0; line < (int)Known.size(); line++) {
		if (test(line, Known[line])) {
			lines.push_back(line);
		}
	}
	return(RMGRoadside::Choose(Known, lines, Roll));
}


// The roads of the map, the greatest first: each is a field of cells that hang together.
std::vector<std::vector<Cell>> Find_Roads(void)
{
	std::vector<std::vector<Cell>> roads;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (!My_In_Radar(cptr->CellID) || !Spot_At(cptr->CellID).IsRoad || Spot_At(cptr->CellID).Road >= 0) {
			continue;
		}
		short const number = (short)roads.size();
		std::vector<Cell> road(1, cptr->CellID);
		Spot_At(road[0]).Road = number;
		for (size_t i = 0; i < road.size(); i++) {
			Cell const cell = road[i];
			for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const next = Adjacent_Cell(cell, (FacingType)dir);
				if (My_In_Radar(next) && Spot_At(next).IsRoad && Spot_At(next).Road < 0) {
					Spot_At(next).Road = number;
					road.push_back(next);
				}
			}
		}
		roads.push_back(road);
	}
	std::stable_sort(roads.begin(), roads.end(), [](std::vector<Cell> const & a, std::vector<Cell> const & b) { return(a.size() > b.size()); });
	return(roads);
}


// Counts how far every cell of a road lies from one of them, and gives the farthest.
Cell Walk_Road(std::vector<Cell> const & road, Cell const & from)
{
	for (Cell const & cell : road) {
		Spot_At(cell).Walk = -1;
	}
	std::vector<Cell> line(1, from);
	Spot_At(from).Walk = 0;
	for (size_t i = 0; i < line.size(); i++) {
		Cell const cell = line[i];
		for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell const next = Adjacent_Cell(cell, (FacingType)dir);
			if (My_In_Radar(next) && Spot_At(next).IsRoad && Spot_At(next).Walk < 0) {
				Spot_At(next).Walk = (short)(Spot_At(cell).Walk + 1);
				line.push_back(next);
			}
		}
	}
	return(line.back());
}


// A free cell beside a road, and the side on which that lies.
struct Verge
{
	Cell At;
	Way Side;
};
using Verges = std::vector<std::vector<Verge>>;		// by the place along the road


/*
 * Sets a row along one side of a road: one make for all of it, and a thing every few cells. Where no cell beside the road is
 * free the row goes on behind. Poles stand off the road where they can, lamps close to it and only by the houses.
 */
void Set_Row(Verges const & verges, std::string_view kind)
{
	bool const is_lamps = kind == "lamp";
	int & count = is_lamps ? Tallied.Lamps : Tallied.Poles;
	auto is_make = [&](Thing const & thing) { return(thing.Kind == kind && RMGRoadside::Is_In_Rows(thing)); };
	int const make = Choose_Thing([&](int, Thing const & thing) { return(is_make(thing)); });
	if (make < 0) {
		return;
	}
	Thing const family = Known[make];
	int at = Roll(0, 3);
	while (at < (int)verges.size()) {
		std::vector<Verge> spots = verges[at];
		std::stable_partition(spots.begin(), spots.end(), [&](Verge const & verge) { return(Spot_At(verge.At).Sides[(int)verge.Side] == (is_lamps ? 1 : 2)); });
		int set = 0;
		for (Verge const & verge : spots) {
			if (is_lamps && (!Is_By_House(verge.At, LAMP_REACH) || Is_Kind_Full(kind))) {
				continue;
			}

			// Another row may end here, or on a symmetric map the copies of one may stand here.
			if (Is_Kind_Near(verge.At, kind, family.Gap / 2)) {
				continue;
			}
			Way const axis = Axis_At(Road_At(verge.At, verge.Side));
			set = Set_By_Road(Choose_Thing([&](int, Thing const & thing) {
				return(is_make(thing) && thing.Gap == family.Gap && thing.Weight == family.Weight && RMGRoadside::Is_Facing(thing.Faces, verge.Side, axis));
			}), verge.At, verge.Side, false);
			if (set > 0) {
				break;
			}
		}
		count += set;
		at += set > 0 ? family.Gap + 1 : 1;
	}
}


/*
 * Rows of poles and lamps along the roads. Each road is walked from one end to the other, so every free cell beside it has a
 * place along the way and lies to the left or right of it. The poles take the side with more room.
 */
void Set_Rows(void)
{
	for (std::vector<Cell> const & road : Find_Roads()) {
		short const number = Spot_At(road[0]).Road;
		int const length = Spot_At(Walk_Road(road, Walk_Road(road, road[0]))).Walk;
		if (length < ROAD_LEAST) {
			continue;
		}

		Verges sides[2];
		sides[0].resize(length + 1);
		sides[1].resize(length + 1);
		for (Cell const & cell : road) {
			int const walk = Spot_At(cell).Walk;
			Offset ahead;
			for (int y = -3; y <= 3; y++) {
				for (int x = -3; x <= 3; x++) {
					Cell const other = cell + Cell(x, y);
					if (My_In_Radar(other) && Spot_At(other).Road == number && Spot_At(other).Walk != walk) {
						int const sign = Spot_At(other).Walk > walk ? 1 : -1;
						ahead.X += sign * x;
						ahead.Y += sign * y;
					}
				}
			}
			for (int side = 0; side < SIDES; side++) {
				Offset const step = RMGRoadside::Step((Way)side);
				int const turn = ahead.Y * step.X - ahead.X * step.Y;
				for (int cells = 1; cells <= 2 && turn != 0; cells++) {
					Cell const verge = Beside(cell, (Way)side, -cells);
					if (My_In_Radar(verge) && Spot_At(verge).IsFree && Spot_At(verge).Sides[side] == cells) {
						sides[turn > 0 ? 1 : 0][walk].push_back({verge, (Way)side});
					}
				}
			}
		}
		auto room = [](Verges const & verges) { return(std::count_if(verges.begin(), verges.end(), [](std::vector<Verge> const & spots) { return(!spots.empty()); })); };
		int const wide = room(sides[1]) > room(sides[0]) ? 1 : 0;
		Set_Row(sides[wide], "pole");
		Set_Row(sides[1 - wide], "lamp");
	}
}


// Does the ground fall away behind this cell, or does water lie there? A rock face that goes up is no drop.
bool Is_Drop(Cell const & cell, Way road)
{
	int const FACE = 3;		// the cells of a cliff at most
	int const height = Map[cell].Height;
	for (int cells = 1; cells <= FACE; cells++) {
		Cell const other = Beside(cell, road, -cells);
		if (!My_In_Radar(other) || (!Is_Land_Closed(Map[other].Land_Type()) && !Map[other].Is_Tile_With_Water())) {
			return(false);
		}
		if (Map[other].Is_Tile_With_Water() || Map[other].Height < height) {
			return(true);
		}
		if (Map[other].Height > height) {
			return(false);
		}
	}
	return(false);
}


/*
 * Rails where the ground falls away beside a road, or water lies there, and at the ends of the bridges: short runs with an
 * end piece on both sides.
 */
void Set_Rails(std::vector<Cell> cells)
{
	Shuffle(cells);
	int runs = 0;
	for (Cell const & cell : cells) {
		Spot const & spot = Spot_At(cell);
		int const side = (int)(std::find(std::begin(spot.Sides), std::end(spot.Sides), 1) - std::begin(spot.Sides));
		if (runs >= RAIL_RUNS || side >= SIDES || !Is_Open(cell, true) || Is_Kind_Near(cell, "rail", RAIL_ROOM)) {
			continue;
		}
		Way const axis = Axis_At(Road_At(cell, (Way)side));
		if (axis == Way::ANY || !RMGRoadside::Is_Facing(axis, (Way)side, axis) || (!Spot_At(Road_At(cell, (Way)side)).IsEnd && !Is_Drop(cell, (Way)side))) {
			continue;
		}

		bool const is_x = axis == Way::X;
		Cell const step = is_x ? Cell(1, 0) : Cell(0, 1);
		auto is_verge = [&](Cell const & other) { return(Is_Open(other, true) && Spot_At(other).Sides[side] == 1 && Map[other].Height == Map[cell].Height); };
		Cell first = cell;
		Cell last = cell;
		int length = 1;
		while (length < RAIL_MOST && is_verge(last + step)) {
			last = last + step;
			length++;
		}
		while (length < RAIL_MOST && is_verge(first - step)) {
			first = first - step;
			length++;
		}
		int const width = is_x ? length : 1;
		int const height = is_x ? 1 : length;
		int const copies = Copies_At(first, width, height, (Way)side, axis);
		if (length < RAIL_LEAST || !Is_Room(first, width, height, copies, true)) {
			continue;
		}
		int count = 0;
		Cell at = first;
		for (int i = 0; i < length; i++) {
			bool const is_end = i == 0 || i == length - 1;
			Way const faces = !is_end ? axis : i == 0 ? (is_x ? Way::WEST : Way::NORTH) : (is_x ? Way::EAST : Way::SOUTH);
			int const line = Choose_Thing([&](int, Thing const & thing) { return(thing.Kind == (is_end ? "railend" : "rail") && thing.Faces == faces); });
			count += line >= 0 ? Put_Down(line, at, copies, false) : 0;
			at = at + step;
		}
		runs += count > 0 ? 1 : 0;
		Tallied.Rails += count;
	}
}


int Find_Line_By_Name(std::string_view name)
{
	for (int i = 0; i < (int)Known.size(); i++) {
		if (Known[i].Name == name) {
			return(i);
		}
	}
	return(-1);
}


bool Place_Direct_Thing(char const * name, Cell const & at, bool allow_rail_margin, int level_ref, int line = -1)
{
	if (!My_In_Radar(at) || (int)Standing.size() >= ActiveMaxThings || Map[at].Height != level_ref) {
		return(false);
	}
	Spot & spot = Spot_At(at);
	if (!(spot.IsFree || (allow_rail_margin && spot.IsRailMargin))) {
		return(false);
	}
	TerrainType const id = TerrainTypeClass::From_Name(name);
	if (id == TERRAIN_NONE) {
		return(false);
	}
	Piece piece = Single_Rock();
	if (!Is_Way_Left(at, piece, true, false)) {
		Tallied.Refused++;
		return(false);
	}
	new TerrainClass(TerrainTypes[id], at);
	if (line >= 0) {
		Standing.push_back({at, line, true});
	}
	spot.IsFree = false;
	spot.IsApproach = false;
	spot.IsRailMargin = false;
	return(true);
}


bool Place_Signal_At(char const * name, Cell const & at, Way road_side, bool allow_rail_margin, int level_ref)
{
	if (!My_In_Radar(at) || Map[at].Height != level_ref) {
		return(false);
	}
	Spot const & spot = Spot_At(at);
	if (!(spot.IsFree || (allow_rail_margin && spot.IsRailMargin))) {
		return(false);
	}
	// Tiberium-mutated variants and direct rail-crossing masts absent from [Roadside].
	int const line = Find_Line_By_Name(name);
	if (line < 0) {
		if ((allow_rail_margin || RMGSymmetry::Copy_Count(Symmetry()) == 1) && Place_Direct_Thing(name, at, allow_rail_margin, level_ref)) {
			Tallied.Signals++;
			return(true);
		}
		return(false);
	}
	if (allow_rail_margin) {
		if (Place_Direct_Thing(name, at, true, level_ref, line)) {
			Tallied.Signals++;
			return(true);
		}
		return(false);
	}
	int const copies = Copies_At(at, 1, 1, road_side, Known[line].Faces);
	int const placed = Set_Down(line, at, copies, true);
	if (placed > 0) {
		Tallied.Signals += placed;
		return(true);
	}
	return(false);
}


bool Can_Stamp_Road_Tile(Cell const & origin, int w, int h, int expected_tile)
{
	for (int dy = 0; dy < h; dy++) {
		for (int dx = 0; dx < w; dx++) {
			Cell const c = origin + Cell(dx, dy);
			if (!My_In_Radar(c)) {
				return(false);
			}
			CellClass const & g = Map[c];
			Spot const & s = Spot_At(c);
			if (s.IsStamped || (int)g.ITType != expected_tile || (int)g.SubTile != dy * w + dx
				|| g.Ramp != RAMP_NONE || g.IsUnderBridge || g.IsBridgeDeck) {
				return(false);
			}
		}
	}
	return(true);
}


void Stamp_Road_Tile(Cell const & origin, int w, int h, int tile_no)
{
	for (int dy = 0; dy < h; dy++) {
		for (int dx = 0; dx < w; dx++) {
			Cell const c = origin + Cell(dx, dy);
			RMGPlace::Set_Tile(c, tile_no, dy * w + dx);
			Spot_At(c).IsStamped = true;
		}
	}
	Tallied.Crosswalks++;
}


void Place_Traffic_Signals_And_Crossings(unsigned terrain_seed)
{
	if (!Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		return;
	}
	bool const has_xwalk_wide = IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_WIDE_CROSSWALKS] >= 10;
	bool const has_xwalk_narrow = IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_NARROW_CROSSWALKS] >= 10;
	bool const has_pnw_trf = TerrainTypeClass::From_Name("PNWTRF01") != TERRAIN_NONE;
	bool const has_tky_sign = TerrainTypeClass::From_Name("TKYSIGN01") != TERRAIN_NONE;
	bool const has_tky_sig1 = TerrainTypeClass::From_Name("TKYSIG01") != TERRAIN_NONE;
	bool const has_tky_sig5 = TerrainTypeClass::From_Name("TKYSIG05") != TERRAIN_NONE;
	bool const has_tky_trf = has_tky_sign || has_tky_sig1 || has_tky_sig5;
	bool const has_trf = has_pnw_trf || has_tky_trf;

	bool const has_pnw_xng = TerrainTypeClass::From_Name("PNWXNG01") != TERRAIN_NONE;
	bool const has_tky_xng4 = TerrainTypeClass::From_Name("TKYXNG01") != TERRAIN_NONE;
	bool const has_jpsb_xng = TerrainTypeClass::From_Name("JPSB61") != TERRAIN_NONE && TerrainTypeClass::From_Name("JPSB62") != TERRAIN_NONE;
	bool const has_tky_xng = has_tky_xng4 || has_jpsb_xng;
	bool const has_xng = has_pnw_xng || has_tky_xng;

	bool const has_tky_stop4 = TerrainTypeClass::From_Name("TKYSTOP01") != TERRAIN_NONE;
	bool const has_tky_sgn12 = TerrainTypeClass::From_Name("TKYSGN01") != TERRAIN_NONE && TerrainTypeClass::From_Name("TKYSGN02") != TERRAIN_NONE;
	bool const has_tky_stop = has_tky_stop4 || has_tky_sgn12;

	bool const has_pnw_ped = TerrainTypeClass::From_Name("PNWPED01") != TERRAIN_NONE;
	bool const has_tky_ped4 = TerrainTypeClass::From_Name("TKYPED01") != TERRAIN_NONE;
	bool const has_tky_sig9 = TerrainTypeClass::From_Name("TKYSIG09") != TERRAIN_NONE;
	bool const has_tky_ped = has_tky_ped4 || has_tky_sig9;
	bool const has_ped = has_pnw_ped || has_tky_ped;

	bool const has_spx = TerrainTypeClass::From_Name("PNWSPX01") != TERRAIN_NONE;
	bool const use_tokyo = Is_Tokyo_Theater()
		|| (!has_pnw_trf && !has_pnw_xng && (has_tky_trf || has_tky_xng || has_tky_stop || has_tky_ped));
	if (!has_trf && !has_xng && !has_tky_stop && !has_ped && !has_spx) {
		return;
	}

	Random2Class tstream(terrain_seed ^ 0x54524146u);
	auto troll = [&](int lo, int hi) { return(tstream(lo, hi)); };

	int const nrd2_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_WIDE_ROADS].FirstTile;
	int const nrd1_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_NARROW_ROADS].FirstTile;
	int const pxwlk_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_WIDE_CROSSWALKS].FirstTile;
	int const pxnrw_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_NARROW_CROSSWALKS].FirstTile;

	auto is_nrd_any = [&](Cell const & c, int first) {
		if (!My_In_Radar(c)) return(false);
		int const t = (int)Map[c].ITType;
		return(t >= first && t < first + 15);
	};

	// Direction quartet index: [0]=E (+x), [1]=N (-y), [2]=W (-x), [3]=S (+y).
	auto pick_signal_quartet = [&](Cell const & j, char const * out[4]) {
		if (use_tokyo && has_tky_trf) {
			if (has_tky_sign) {
				out[0] = "TKYSIGN01"; out[1] = "TKYSIGN02"; out[2] = "TKYSIGN03"; out[3] = "TKYSIGN04";
			} else if (has_tky_sig5 && (!has_tky_sig1 || troll(0, 99) < 60)) {
				out[0] = "TKYSIG05"; out[1] = "TKYSIG06"; out[2] = "TKYSIG07"; out[3] = "TKYSIG08";
			} else {
				out[0] = "TKYSIG01"; out[1] = "TKYSIG02"; out[2] = "TKYSIG03"; out[3] = "TKYSIG04";
			}
			return;
		}
		int const h = troll(0, 99);
		if (Is_Tiberium_Near(j)) {
			if (h < 45 && RMGSymmetry::Copy_Count(Symmetry()) == 1) {
				out[0] = "PNWTRF13C"; out[1] = "PNWTRF14C"; out[2] = "PNWTRF15C"; out[3] = "PNWTRF16C";
			} else if (h < 75) {
				out[0] = "PNWTRF13"; out[1] = "PNWTRF14"; out[2] = "PNWTRF15"; out[3] = "PNWTRF16";
			} else {
				out[0] = "PNWTRF09"; out[1] = "PNWTRF10"; out[2] = "PNWTRF11"; out[3] = "PNWTRF12";
			}
			return;
		}
		if (!Is_By_House(j, 9)) {
			if (h < 60) {
				out[0] = "PNWTRF05"; out[1] = "PNWTRF06"; out[2] = "PNWTRF07"; out[3] = "PNWTRF08";
			} else if (h < 82) {
				out[0] = "PNWTRF09"; out[1] = "PNWTRF10"; out[2] = "PNWTRF11"; out[3] = "PNWTRF12";
			} else {
				out[0] = "PNWTRF13"; out[1] = "PNWTRF14"; out[2] = "PNWTRF15"; out[3] = "PNWTRF16";
			}
			return;
		}
		if (h < 72) {
			out[0] = "PNWTRF01"; out[1] = "PNWTRF02"; out[2] = "PNWTRF03"; out[3] = "PNWTRF04";
		} else if (h < 88) {
			out[0] = "PNWTRF05"; out[1] = "PNWTRF06"; out[2] = "PNWTRF07"; out[3] = "PNWTRF08";
		} else {
			out[0] = "PNWTRF09"; out[1] = "PNWTRF10"; out[2] = "PNWTRF11"; out[3] = "PNWTRF12";
		}
	};

	auto pick_minor_stop_quartet = [&](Cell const & j, char const * out[4]) {
		if (use_tokyo && has_tky_stop) {
			if (has_tky_stop4) {
				out[0] = "TKYSTOP01"; out[1] = "TKYSTOP02"; out[2] = "TKYSTOP03"; out[3] = "TKYSTOP04";
			} else {
				// TKYSGN01 stands beside X-axis (N/S side) streets; TKYSGN02 stands beside Y-axis (E/W side) streets.
				out[0] = "TKYSGN02"; out[1] = "TKYSGN01"; out[2] = "TKYSGN02"; out[3] = "TKYSGN01";
			}
			return;
		}
		if (has_pnw_trf) {
			out[0] = "PNWTRF05"; out[1] = "PNWTRF06"; out[2] = "PNWTRF07"; out[3] = "PNWTRF08";
			return;
		}
		pick_signal_quartet(j, out);
	};

	auto tky_ped_name = [&](int dir_idx) -> char const * {
		static char const * const PED4[4] = { "TKYPED01", "TKYPED02", "TKYPED03", "TKYPED04" };
		static char const * const SIG9[4] = { "TKYSIG09", "TKYSIG10", "TKYSIG11", "TKYSIG12" };
		return(has_tky_ped4 ? PED4[dir_idx & 3] : SIG9[dir_idx & 3]);
	};

	bool const has_jpsb_opp = TerrainTypeClass::From_Name("JPSB61R") != TERRAIN_NONE
		&& TerrainTypeClass::From_Name("JPSB62R") != TERRAIN_NONE;

	std::vector<Cell> cross_locs;

	// Pass T1: Automatic railway grade crossings (PNW PNWXNG01..08 or Tokyo fumikiri TKYXNG01..04 / JPSB61..62R + approach tiles).
	if (has_xng) {
		Map.Reset_Iterator();
		for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			Cell const r = cptr->CellID;
			if (!My_In_Radar(r) || cptr->Land_Type() != LAND_RAILROAD || cptr->Is_Overlay_Rail_Bridge()) {
				continue;
			}
			int const lev = cptr->Height;
			bool const tib = Is_Tiberium_Near(r);
			int const h = troll(0, 99);
			auto rail_mast = [&](int dir_idx, bool wide) -> char const * {
				if (use_tokyo && has_tky_xng) {
					if (has_tky_xng4) {
						static char const * const TKY_XNG[4] = { "TKYXNG01", "TKYXNG02", "TKYXNG03", "TKYXNG04" };
						return(TKY_XNG[dir_idx & 3]);
					}
					int const d = dir_idx & 3;
					if (d == 0) return("JPSB62");
					if (d == 1) return("JPSB61");
					if (d == 2) return(has_jpsb_opp ? "JPSB62R" : "JPSB62");
					return(has_jpsb_opp ? "JPSB61R" : "JPSB61");
				}
				if (!wide) {
					static char const * const PNW_NARROW_TIB[4] = { "PNWXNG06", "PNWXNG05", "PNWXNG08", "PNWXNG07" };
					static char const * const PNW_NARROW[4] = { "PNWXNG01", "PNWXNG02", "PNWXNG03", "PNWXNG04" };
					return(tib ? PNW_NARROW_TIB[dir_idx & 3] : PNW_NARROW[dir_idx & 3]);
				}
				if (dir_idx == 1) return(tib ? (h < 50 ? "PNWXNG07C" : "PNWXNG05") : (h < 15 ? "PNWXNG05" : h < 30 ? "PNWXNG07" : "PNWXNG02"));
				if (dir_idx == 3) return(tib ? (h < 50 ? "PNWXNG07" : "PNWXNG05") : (h < 15 ? "PNWXNG05" : h < 30 ? "PNWXNG07" : "PNWXNG04"));
				if (dir_idx == 0) return(tib ? (h < 50 ? "PNWXNG08C" : "PNWXNG06") : (h < 15 ? "PNWXNG06" : h < 30 ? "PNWXNG08" : "PNWXNG01"));
				return(tib ? (h < 50 ? "PNWXNG08" : "PNWXNG06") : (h < 15 ? "PNWXNG06" : h < 30 ? "PNWXNG08" : "PNWXNG03"));
			};
			if (has_xwalk_wide && RMGRoadside::Classify_Junction_Control(RMGRoadside::RoadTier::MAJOR, RMGRoadside::RoadTier::NONE, true) == RMGRoadside::ControlKind::RAIL_GATE) {
				if (Can_Stamp_Road_Tile(r + Cell(-1, 0), 1, 2, nrd2_first + 0)) {
					Stamp_Road_Tile(r + Cell(-1, 0), 1, 2, pxwlk_first + 6);
					cross_locs.push_back(r + Cell(-1, 0));
					if (use_tokyo) {
						Place_Signal_At(rail_mast(3, true), r + Cell(-1, -1), Way::SOUTH, true, lev);
					} else {
						Place_Signal_At(rail_mast(1, true), r + Cell(-1, 2), Way::NORTH, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(1, 0), 1, 2, nrd2_first + 0)) {
					Stamp_Road_Tile(r + Cell(1, 0), 1, 2, pxwlk_first + 7);
					cross_locs.push_back(r + Cell(1, 0));
					if (use_tokyo) {
						Place_Signal_At(rail_mast(1, true), r + Cell(1, 2), Way::NORTH, true, lev);
					} else {
						Place_Signal_At(rail_mast(3, true), r + Cell(1, -1), Way::SOUTH, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(0, -1), 2, 1, nrd2_first + 1)) {
					Stamp_Road_Tile(r + Cell(0, -1), 2, 1, pxwlk_first + 8);
					cross_locs.push_back(r + Cell(0, -1));
					if (use_tokyo) {
						Place_Signal_At(rail_mast(2, true), r + Cell(2, -1), Way::WEST, true, lev);
					} else {
						Place_Signal_At(rail_mast(0, true), r + Cell(-1, -1), Way::EAST, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(0, 1), 2, 1, nrd2_first + 1)) {
					Stamp_Road_Tile(r + Cell(0, 1), 2, 1, pxwlk_first + 9);
					cross_locs.push_back(r + Cell(0, 1));
					if (use_tokyo) {
						Place_Signal_At(rail_mast(0, true), r + Cell(-1, 1), Way::EAST, true, lev);
					} else {
						Place_Signal_At(rail_mast(2, true), r + Cell(2, 1), Way::WEST, true, lev);
					}
				}
			}
			if (has_xwalk_narrow && RMGRoadside::Classify_Junction_Control(RMGRoadside::RoadTier::MINOR, RMGRoadside::RoadTier::NONE, true) == RMGRoadside::ControlKind::RAIL_GATE) {
				if (Can_Stamp_Road_Tile(r + Cell(-1, 0), 1, 1, nrd1_first + 0)) {
					Stamp_Road_Tile(r + Cell(-1, 0), 1, 1, pxnrw_first + 6);
					cross_locs.push_back(r + Cell(-1, 0));
					if (use_tokyo) {
						Place_Signal_At(rail_mast(3, false), r + Cell(-1, -1), Way::SOUTH, true, lev);
					} else {
						Place_Signal_At(rail_mast(1, false), r + Cell(-1, 1), Way::NORTH, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(1, 0), 1, 1, nrd1_first + 0)) {
					Stamp_Road_Tile(r + Cell(1, 0), 1, 1, pxnrw_first + 7);
					cross_locs.push_back(r + Cell(1, 0));
					if (use_tokyo) {
						Place_Signal_At(rail_mast(1, false), r + Cell(1, 1), Way::NORTH, true, lev);
					} else {
						Place_Signal_At(rail_mast(3, false), r + Cell(1, -1), Way::SOUTH, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(0, -1), 1, 1, nrd1_first + 1)) {
					Stamp_Road_Tile(r + Cell(0, -1), 1, 1, pxnrw_first + 8);
					cross_locs.push_back(r + Cell(0, -1));
					if (use_tokyo) {
						Place_Signal_At(rail_mast(2, false), r + Cell(1, -1), Way::WEST, true, lev);
					} else {
						Place_Signal_At(rail_mast(0, false), r + Cell(-1, -1), Way::EAST, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(0, 1), 1, 1, nrd1_first + 1)) {
					Stamp_Road_Tile(r + Cell(0, 1), 1, 1, pxnrw_first + 9);
					cross_locs.push_back(r + Cell(0, 1));
					if (use_tokyo) {
						Place_Signal_At(rail_mast(0, false), r + Cell(-1, 1), Way::EAST, true, lev);
					} else {
						Place_Signal_At(rail_mast(2, false), r + Cell(1, 1), Way::WEST, true, lev);
					}
				}
			}
		}
	}

	// Pass T2: Automatic road-hierarchy intersection control (Major x Major -> signals; Minor x Major / Minor x Minor -> stop signs).
	if (has_trf || has_tky_stop) {
		static char const * const OPEN_SIDES[5] = { "NEW", "NES", "ESW", "NSW", "NESW" };
		Map.Reset_Iterator();
		for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			Cell const j = cptr->CellID;
			if (!My_In_Radar(j) || cptr->SubTile != 0) {
				continue;
			}
			int const t = (int)cptr->ITType;
			int const lev = cptr->Height;
			if (t >= nrd2_first + 6 && t <= nrd2_first + 10 && has_trf
				&& RMGRoadside::Classify_Junction_Control(RMGRoadside::RoadTier::MAJOR, RMGRoadside::RoadTier::MAJOR, false) == RMGRoadside::ControlKind::TRAFFIC_SIGNAL) {
				std::string_view const open_s = OPEN_SIDES[t - (nrd2_first + 6)];
				char const * q[4] = {};
				pick_signal_quartet(j, q);
				cross_locs.push_back(j);
				if (open_s.find('W') != std::string_view::npos && has_xwalk_wide && Can_Stamp_Road_Tile(j + Cell(-1, 0), 1, 2, nrd2_first + 0)) {
					Stamp_Road_Tile(j + Cell(-1, 0), 1, 2, pxwlk_first + 0);
					if (use_tokyo) {
						if (!Place_Signal_At(q[3], j + Cell(-1, -1), Way::SOUTH, false, lev)) {
							Place_Signal_At(q[1], j + Cell(-1, 2), Way::NORTH, false, lev);
						}
					} else {
						Place_Signal_At(q[1], j + Cell(-1, 2), Way::NORTH, false, lev);
					}
				}
				if (open_s.find('E') != std::string_view::npos && has_xwalk_wide && Can_Stamp_Road_Tile(j + Cell(2, 0), 1, 2, nrd2_first + 0)) {
					Stamp_Road_Tile(j + Cell(2, 0), 1, 2, pxwlk_first + 1);
					if (use_tokyo) {
						if (!Place_Signal_At(q[1], j + Cell(2, 2), Way::NORTH, false, lev)) {
							Place_Signal_At(q[3], j + Cell(2, -1), Way::SOUTH, false, lev);
						}
					} else {
						Place_Signal_At(q[3], j + Cell(2, -1), Way::SOUTH, false, lev);
					}
				}
				if (open_s.find('N') != std::string_view::npos && has_xwalk_wide && Can_Stamp_Road_Tile(j + Cell(0, -1), 2, 1, nrd2_first + 1)) {
					Stamp_Road_Tile(j + Cell(0, -1), 2, 1, pxwlk_first + 2);
					if (use_tokyo) {
						if (!Place_Signal_At(q[2], j + Cell(2, -1), Way::WEST, false, lev)) {
							Place_Signal_At(q[0], j + Cell(-1, -1), Way::EAST, false, lev);
						}
					} else {
						Place_Signal_At(q[0], j + Cell(-1, -1), Way::EAST, false, lev);
					}
				}
				if (open_s.find('S') != std::string_view::npos && has_xwalk_wide && Can_Stamp_Road_Tile(j + Cell(0, 2), 2, 1, nrd2_first + 1)) {
					Stamp_Road_Tile(j + Cell(0, 2), 2, 1, pxwlk_first + 3);
					if (use_tokyo) {
						if (!Place_Signal_At(q[0], j + Cell(-1, 2), Way::EAST, false, lev)) {
							Place_Signal_At(q[2], j + Cell(2, 2), Way::WEST, false, lev);
						}
					} else {
						Place_Signal_At(q[2], j + Cell(2, 2), Way::WEST, false, lev);
					}
				}
			} else if (t >= nrd1_first + 6 && t <= nrd1_first + 10
				&& RMGRoadside::Classify_Junction_Control(RMGRoadside::RoadTier::MINOR, RMGRoadside::RoadTier::MINOR, false) == RMGRoadside::ControlKind::STOP_SIGN) {
				std::string_view const open_s = OPEN_SIDES[t - (nrd1_first + 6)];
				char const * q[4] = {};
				pick_minor_stop_quartet(j, q);
				cross_locs.push_back(j);
				if (open_s.find('W') != std::string_view::npos && has_xwalk_narrow && Can_Stamp_Road_Tile(j + Cell(-1, 0), 1, 1, nrd1_first + 0)) {
					Stamp_Road_Tile(j + Cell(-1, 0), 1, 1, pxnrw_first + 0);
					if (use_tokyo) {
						if (!Place_Signal_At(q[3], j + Cell(-1, -1), Way::SOUTH, false, lev)) {
							Place_Signal_At(q[1], j + Cell(-1, 1), Way::NORTH, false, lev);
						}
					} else {
						Place_Signal_At(q[1], j + Cell(-1, 1), Way::NORTH, false, lev);
					}
				}
				if (open_s.find('E') != std::string_view::npos && has_xwalk_narrow && Can_Stamp_Road_Tile(j + Cell(1, 0), 1, 1, nrd1_first + 0)) {
					Stamp_Road_Tile(j + Cell(1, 0), 1, 1, pxnrw_first + 1);
					if (use_tokyo) {
						if (!Place_Signal_At(q[1], j + Cell(1, 1), Way::NORTH, false, lev)) {
							Place_Signal_At(q[3], j + Cell(1, -1), Way::SOUTH, false, lev);
						}
					} else {
						Place_Signal_At(q[3], j + Cell(1, -1), Way::SOUTH, false, lev);
					}
				}
				if (open_s.find('N') != std::string_view::npos && has_xwalk_narrow && Can_Stamp_Road_Tile(j + Cell(0, -1), 1, 1, nrd1_first + 1)) {
					Stamp_Road_Tile(j + Cell(0, -1), 1, 1, pxnrw_first + 2);
					if (use_tokyo) {
						if (!Place_Signal_At(q[2], j + Cell(1, -1), Way::WEST, false, lev)) {
							Place_Signal_At(q[0], j + Cell(-1, -1), Way::EAST, false, lev);
						}
					} else {
						Place_Signal_At(q[0], j + Cell(-1, -1), Way::EAST, false, lev);
					}
				}
				if (open_s.find('S') != std::string_view::npos && has_xwalk_narrow && Can_Stamp_Road_Tile(j + Cell(0, 1), 1, 1, nrd1_first + 1)) {
					Stamp_Road_Tile(j + Cell(0, 1), 1, 1, pxnrw_first + 3);
					if (use_tokyo) {
						if (!Place_Signal_At(q[0], j + Cell(-1, 1), Way::EAST, false, lev)) {
							Place_Signal_At(q[2], j + Cell(1, 1), Way::WEST, false, lev);
						}
					} else {
						Place_Signal_At(q[2], j + Cell(1, 1), Way::WEST, false, lev);
					}
				}
			} else if (t == nrd1_first + 1 && has_xwalk_narrow
				&& RMGRoadside::Classify_Junction_Control(RMGRoadside::RoadTier::MINOR, RMGRoadside::RoadTier::MAJOR, false) == RMGRoadside::ControlKind::STOP_SIGN) {
				// Minor NS lane joining Major EW arterial: major arterial keeps free-flow priority, minor approach gets a STOP sign.
				if (is_nrd_any(j + Cell(0, 1), nrd2_first) && Can_Stamp_Road_Tile(j, 1, 1, nrd1_first + 1)) {
					char const * q[4] = {};
					pick_minor_stop_quartet(j, q);
					cross_locs.push_back(j);
					Stamp_Road_Tile(j, 1, 1, pxnrw_first + 2);
					if (use_tokyo) {
						if (!Place_Signal_At(q[2], j + Cell(1, 0), Way::WEST, false, lev)) {
							Place_Signal_At(q[0], j + Cell(-1, 0), Way::EAST, false, lev);
						}
					} else {
						Place_Signal_At(q[0], j + Cell(-1, 0), Way::EAST, false, lev);
					}
				} else if (is_nrd_any(j + Cell(0, -1), nrd2_first) && Can_Stamp_Road_Tile(j, 1, 1, nrd1_first + 1)) {
					char const * q[4] = {};
					pick_minor_stop_quartet(j, q);
					cross_locs.push_back(j);
					Stamp_Road_Tile(j, 1, 1, pxnrw_first + 3);
					if (use_tokyo) {
						if (!Place_Signal_At(q[0], j + Cell(-1, 0), Way::EAST, false, lev)) {
							Place_Signal_At(q[2], j + Cell(1, 0), Way::WEST, false, lev);
						}
					} else {
						Place_Signal_At(q[2], j + Cell(1, 0), Way::WEST, false, lev);
					}
				}
			} else if (t == nrd1_first + 0 && has_xwalk_narrow
				&& RMGRoadside::Classify_Junction_Control(RMGRoadside::RoadTier::MINOR, RMGRoadside::RoadTier::MAJOR, false) == RMGRoadside::ControlKind::STOP_SIGN) {
				// Minor EW lane joining Major NS arterial: major arterial keeps free-flow priority, minor approach gets a STOP sign.
				if (is_nrd_any(j + Cell(1, 0), nrd2_first) && Can_Stamp_Road_Tile(j, 1, 1, nrd1_first + 0)) {
					char const * q[4] = {};
					pick_minor_stop_quartet(j, q);
					cross_locs.push_back(j);
					Stamp_Road_Tile(j, 1, 1, pxnrw_first + 0);
					if (use_tokyo) {
						if (!Place_Signal_At(q[3], j + Cell(0, -1), Way::SOUTH, false, lev)) {
							Place_Signal_At(q[1], j + Cell(0, 1), Way::NORTH, false, lev);
						}
					} else {
						Place_Signal_At(q[1], j + Cell(0, 1), Way::NORTH, false, lev);
					}
				} else if (is_nrd_any(j + Cell(-1, 0), nrd2_first) && Can_Stamp_Road_Tile(j, 1, 1, nrd1_first + 0)) {
					char const * q[4] = {};
					pick_minor_stop_quartet(j, q);
					cross_locs.push_back(j);
					Stamp_Road_Tile(j, 1, 1, pxnrw_first + 1);
					if (use_tokyo) {
						if (!Place_Signal_At(q[1], j + Cell(0, 1), Way::NORTH, false, lev)) {
							Place_Signal_At(q[3], j + Cell(0, -1), Way::SOUTH, false, lev);
						}
					} else {
						Place_Signal_At(q[3], j + Cell(0, -1), Way::SOUTH, false, lev);
					}
				}
			}
		}
	}

	// Pass T3: Mid-block pedestrian crosswalks in towns (PNW PNWPED/PNWSPX or Tokyo TKYPED01..04 / TKYSIG09..12).
	if (has_ped || has_spx) {
		auto far_from_crossings = [&](Cell const & c) {
			return(std::all_of(cross_locs.begin(), cross_locs.end(), [&](Cell const & o) { return(Cells_Between(c, o) >= 7); }));
		};
		Map.Reset_Iterator();
		for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			Cell const p = cptr->CellID;
			if (!My_In_Radar(p) || cptr->SubTile != 0 || !Is_By_House(p, 12) || !far_from_crossings(p)) {
				continue;
			}
			int const lev = cptr->Height;
			bool const tib = Is_Tiberium_Near(p);
			bool const pick_spx = !use_tokyo && has_spx && (!has_ped || troll(0, 1) == 1);
			if (has_xwalk_wide
				&& Can_Stamp_Road_Tile(p + Cell(-1, 0), 1, 2, nrd2_first + 0)
				&& Can_Stamp_Road_Tile(p, 1, 2, nrd2_first + 0)
				&& Can_Stamp_Road_Tile(p + Cell(1, 0), 1, 2, nrd2_first + 0)) {
				if ((My_In_Radar(p + Cell(0, 2)) && Spot_At(p + Cell(0, 2)).IsFree)
					|| (My_In_Radar(p + Cell(0, -1)) && Spot_At(p + Cell(0, -1)).IsFree)) {
					Stamp_Road_Tile(p, 1, 2, pxwlk_first + 4);
					cross_locs.push_back(p);
					if (use_tokyo && has_tky_ped) {
						Place_Signal_At(tky_ped_name(1), p + Cell(0, 2), Way::NORTH, false, lev);
						Place_Signal_At(tky_ped_name(3), p + Cell(0, -1), Way::SOUTH, false, lev);
					} else if (pick_spx) {
						Place_Signal_At(tib ? "PNWSPX04" : "PNWSPX02", p + Cell(0, 2), Way::NORTH, false, lev);
					} else if (has_pnw_ped) {
						Place_Signal_At(tib ? "PNWPED06C" : "PNWPED02", p + Cell(0, 2), Way::NORTH, false, lev);
						Place_Signal_At(tib ? "PNWPED06" : "PNWPED04", p + Cell(0, -1), Way::SOUTH, false, lev);
					}
				}
			} else if (has_xwalk_wide
				&& Can_Stamp_Road_Tile(p + Cell(0, -1), 2, 1, nrd2_first + 1)
				&& Can_Stamp_Road_Tile(p, 2, 1, nrd2_first + 1)
				&& Can_Stamp_Road_Tile(p + Cell(0, 1), 2, 1, nrd2_first + 1)) {
				if ((My_In_Radar(p + Cell(-1, 0)) && Spot_At(p + Cell(-1, 0)).IsFree)
					|| (My_In_Radar(p + Cell(2, 0)) && Spot_At(p + Cell(2, 0)).IsFree)) {
					Stamp_Road_Tile(p, 2, 1, pxwlk_first + 5);
					cross_locs.push_back(p);
					if (use_tokyo && has_tky_ped) {
						Place_Signal_At(tky_ped_name(0), p + Cell(-1, 0), Way::EAST, false, lev);
						Place_Signal_At(tky_ped_name(2), p + Cell(2, 0), Way::WEST, false, lev);
					} else if (pick_spx) {
						Place_Signal_At(tib ? "PNWSPX03" : "PNWSPX01", p + Cell(-1, 0), Way::EAST, false, lev);
					} else if (has_pnw_ped) {
						Place_Signal_At(tib ? "PNWPED05C" : "PNWPED01", p + Cell(-1, 0), Way::EAST, false, lev);
						Place_Signal_At(tib ? "PNWPED05" : "PNWPED03", p + Cell(2, 0), Way::WEST, false, lev);
					}
				}
			} else if (has_xwalk_narrow && has_ped
				&& Can_Stamp_Road_Tile(p + Cell(-1, 0), 1, 1, nrd1_first + 0)
				&& Can_Stamp_Road_Tile(p, 1, 1, nrd1_first + 0)
				&& Can_Stamp_Road_Tile(p + Cell(1, 0), 1, 1, nrd1_first + 0)
				&& My_In_Radar(p + Cell(0, 1)) && Spot_At(p + Cell(0, 1)).IsFree) {
				Stamp_Road_Tile(p, 1, 1, pxnrw_first + 4);
				cross_locs.push_back(p);
				Place_Signal_At((use_tokyo && has_tky_ped) ? tky_ped_name(1) : (tib ? "PNWPED06" : "PNWPED02"), p + Cell(0, 1), Way::NORTH, false, lev);
			} else if (has_xwalk_narrow && has_ped
				&& Can_Stamp_Road_Tile(p + Cell(0, -1), 1, 1, nrd1_first + 1)
				&& Can_Stamp_Road_Tile(p, 1, 1, nrd1_first + 1)
				&& Can_Stamp_Road_Tile(p + Cell(0, 1), 1, 1, nrd1_first + 1)
				&& My_In_Radar(p + Cell(-1, 0)) && Spot_At(p + Cell(-1, 0)).IsFree) {
				Stamp_Road_Tile(p, 1, 1, pxnrw_first + 5);
				cross_locs.push_back(p);
				Place_Signal_At((use_tokyo && has_tky_ped) ? tky_ped_name(0) : (tib ? "PNWPED05" : "PNWPED01"), p + Cell(-1, 0), Way::EAST, false, lev);
			}
		}
	}
}


/*
 * Wrecks, signs, barriers and the rest along the roads. What stands only by Tiberium or a bridge comes first there.
 */
void Set_Things(std::vector<Cell> cells, int town_goal, int road_goal)
{
	unsigned const SPECIAL = RMGRoadside::TIBERIUM | RMGRoadside::BRIDGE;

	Shuffle(cells);
	for (Cell const & cell : cells) {
		std::vector<Way> sides;
		for (int side = 0; side < SIDES; side++) {
			if (Spot_At(cell).Sides[side] != 0) {
				sides.push_back((Way)side);
			}
		}
		Way const side = sides[Roll(0, (int)sides.size() - 1)];
		unsigned const places = Places_At(cell, side);
		bool const is_town = (places & RMGRoadside::TOWN) != 0;
		int & count = is_town ? Tallied.Town : Tallied.Road;
		if (!Spot_At(cell).IsFree || count >= (is_town ? town_goal : road_goal) || Is_Lone_Near(cell, is_town ? 2 : 3)) {
			continue;
		}

		Way const axis = Axis_At(Road_At(cell, side));
		auto fits = [&](int line, Thing const & thing) {
			return(!RMGRoadside::Is_Rail(thing.Kind) && !RMGRoadside::Is_Traffic_Kind(thing.Kind) && !RMGRoadside::Is_In_Rows(thing) && (thing.Places & places) != 0
				&& RMGRoadside::Is_Facing(thing.Faces, side, axis) && !Is_Kind_Full(thing.Kind) && !Is_Like_Near(cell, line, NAME_ROOM, RMGRoadside::Kind_Room(thing.Kind)));
		};
		int line = Choose_Thing([&](int number, Thing const & thing) { return((thing.Places & places & SPECIAL) != 0 && fits(number, thing)); });
		if (line < 0) {
			line = Choose_Thing(fits);
		}
		int const set = Set_By_Road(line, cell, side, true);
		if (set == 0) {
			continue;
		}
		count += set;

		// Barriers and drums stand joined, the lamps of a dirt road some way apart.
		Thing const lead = Known[line];
		if (lead.Most <= 1 || axis == Way::ANY) {
			continue;
		}
		Cell next = cell;
		Cell const step = (axis == Way::X ? Cell(lead.Gap + 1, 0) : Cell(0, lead.Gap + 1));
		for (int left = Roll(1, lead.Most - 1); left > 0; left--) {
			Cell const candidate = next + step;
			if (!My_In_Radar(candidate) || Spot_At(candidate).Sides[(int)side] == 0 || Is_Kind_Full(lead.Kind)) {
				break;
			}
			unsigned const here = Places_At(candidate, side);
			Way const turn = Axis_At(Road_At(candidate, side));
			if (Set_By_Road(Choose_Thing([&](int, Thing const & thing) {
				return(thing.Kind == lead.Kind && thing.Most == lead.Most && (thing.Places & here) != 0 && RMGRoadside::Is_Facing(thing.Faces, side, turn));
			}), candidate, side, false) == 0) {
				break;
			}
			next = candidate;
		}
		// Cap concrete Jersey barrier runs with BC MoTI CRB-E sloped bullnose ends when flanking cells are open.
		if (lead.Kind == "barrier" && Rulesets::Is_Definitive() && !Session.IsWDT && Find_Line_By_Name("PNWBAR09") >= 0) {
			int const lev = Map[cell].Height;
			Cell const before = cell - step;
			Cell const after = next + step;
			if (axis == Way::X) {
				Place_Signal_At("PNWBAR11", before, side, false, lev);
				Place_Signal_At(Is_Tiberium_Near(after) ? "PNWBAR09C" : "PNWBAR09", after, side, false, lev);
			} else if (axis == Way::Y) {
				Place_Signal_At(Is_Tiberium_Near(before) ? "PNWBAR10C" : "PNWBAR10", before, side, false, lev);
				Place_Signal_At("PNWBAR12", after, side, false, lev);
			}
		}
	}
}


/*
 * One or two small things for every house, a few cells from its walls. The houses of a symmetric map are copies of each other,
 * and so are these things.
 */
void Set_By_Houses(void)
{
	int const copies = RMGSymmetry::Copy_Count(Symmetry());
	int const TRIES = 12 * copies * copies;		// the more copies, the fewer places have room for all of them

	for (Cell const & house : Homes) {
		if (!Is_Own_Half(house)) {
			continue;
		}
		for (int left = Roll(0, 2) == 0 ? 2 : 1; left > 0; left--) {
			for (int tries = TRIES; tries > 0; tries--) {
				int const x = Roll(-3, 5);
				int const y = Roll(-3, 5);
				Cell const cell = house + Cell(x, y);
				if (!My_In_Radar(cell) || !Spot_At(cell).IsFree || Is_Lone_Near(cell, 1)) {
					continue;
				}
				bool is_place = true;
				for (int copy = 1; copy < copies && is_place; copy++) {
					Cell const place = Copy_Of(cell, 1, 1, copy);
					is_place = Is_Open(place, false) && Is_By_House(place, TOWN_REACH);
				}
				if (!is_place) {
					continue;
				}
				int const count = Set_Down(Choose_Thing([&](int line, Thing const & thing) {
					return(RMGRoadside::Is_By_Houses(thing.Kind) && thing.Most <= 2 && !Is_Like_Near(cell, line, 14, 5));
				}), cell, copies, true);
				if (count > 0) {
					Tallied.ByHouses += count;
					break;
				}
			}
		}
	}
}


// Things that stand by themselves, off the roads or on a beach, each with all its copies or not at all. How many it was.
int Set_Alone(std::vector<Cell> cells, unsigned place, int goal, int copies)
{
	Shuffle(cells);
	int count = 0;
	for (Cell const & cell : cells) {
		if (count >= goal) {
			break;
		}
		bool is_place = Spot_At(cell).IsFree && !Is_Lone_Near(cell, 4);
		for (int copy = 1; copy < copies && is_place; copy++) {
			is_place = std::find(cells.begin(), cells.end(), Copy_Of(cell, 1, 1, copy)) != cells.end();
		}
		if (is_place) {
			count += Set_Down(Choose_Thing([&](int line, Thing const & thing) { return((thing.Places & place) != 0 && !Is_Like_Near(cell, line, NAME_ROOM, 12)); }),
				cell, copies, true);
		}
	}
	return(count);
}


/*
 * Looks up the types of the listed things. One the rules do not know is left out, and so is a rail of more than one cell: a
 * run of rails has room for a single line of cells, with one piece in each.
 */
void Find_Types(void)
{
	Known.clear();
	KnownTypes.clear();
	IsKnownType.assign(TerrainTypes.Count(), 0);
	for (Thing const & thing : Listed) {
		Type type;
		type.Id = TerrainTypeClass::From_Name(thing.Name.c_str());
		if (type.Id == TERRAIN_NONE) {
			continue;
		}
		for (Cell const * part = TerrainTypes[type.Id]->Occupy_List(); *part != REFRESH_EOL; part++) {
			type.Width = std::max(type.Width, part->X + 1);
			type.Height = std::max(type.Height, part->Y + 1);
		}
		if (RMGRoadside::Is_Rail(thing.Kind) && (type.Width > 1 || type.Height > 1)) {
			DebugString("[ROADSIDE] ERROR %s: a %s takes one cell, not %d x %d, left out\n", thing.Name.c_str(), thing.Kind.c_str(), type.Width, type.Height);
			continue;
		}
		Known.push_back(thing);
		KnownTypes.push_back(type);
		IsKnownType[type.Id] = 1;
	}
}

}


/*
 * Reads the things beside the roads of a theater out of its control file. A line that is not what it should be is left out.
 */
void RMG_Read_Roadside(CCINIClass const & ini, char const * theater)
{
	Listed.clear();
	IsKnownType.clear();
	if (!ini.Is_Present("Roadside")) {
		return;
	}
	for (int line = 1; line <= RMGRoadside::LINES; line++) {
		std::string const text = ini.Get_String("Roadside", std::to_string(line).c_str());
		Thing thing;
		if (RMGRoadside::Read_Thing(text, thing)) {
			Listed.push_back(thing);
		} else if (!text.empty()) {
			DebugString("[ROADSIDE] ERROR %s: %d=%.60s is no thing, left out\n", theater, line, text.c_str());
		}
	}
	DebugString("[ROADSIDE] %s: %d things\n", theater, (int)Listed.size());
}


/*
 * Is this one of the things beside the roads? They are terrain objects as the trees are, but make no wood.
 */
bool RMG_Is_Roadside(TerrainTypeClass const * type)
{
	return(type != NULL && type->HeapID >= 0 && type->HeapID < (int)IsKnownType.size() && IsKnownType[type->HeapID] != 0);
}


/*
 * Sets the things beside the roads, by the houses and on the beaches. Runs after the towns and the trees, and before the
 * undergrowth, which goes round them. It draws from a random stream of its own: a theater without them gives the maps it
 * gave before.
 */
void RMG_Place_Roadside(unsigned terrain_seed)
{
	if (Listed.empty()) {
		return;
	}
	Find_Types();
	Tallied = Tally();
	Stream = Random2Class(terrain_seed ^ 0x524F4144u);
	Look_At_Ground();

	static Offset const YARDS[] = {{3, 0}, {-3, 0}, {0, 3}, {0, -3}, {2, 3}, {-3, 2}, {4, -2}, {-2, -4}};
	std::vector<Cell> close;		// free cells that touch a road,
	std::vector<Cell> verges;		// lie beside one,
	std::vector<Cell> yards;		// a few cells off,
	std::vector<Cell> sands;		// or on a beach
	int roads = 0;
	int town = 0;
	int dirt = 0;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell)) {
			continue;
		}
		if (Spot_At(cell).IsRoad) {
			roads++;
			town += Is_By_House(cell, TOWN_REACH) ? 1 : 0;
			dirt += Is_Dirt(cell) ? 1 : 0;
			for (Offset const & off : YARDS) {
				Cell const other = cell + Cell(off.X, off.Y);
				if (Is_Dirt(cell) && My_In_Radar(other) && Spot_At(other).IsFree && !Is_Beside_Road(other, 2)) {
					yards.push_back(other);
				}
			}
		}
		if (Is_Open(cell, true) && Is_Beside_Road(cell, 1)) {
			close.push_back(cell);
		}
		if (!Spot_At(cell).IsFree) {
			continue;
		}
		if (Is_Beside_Road(cell, 2)) {
			verges.push_back(cell);
		} else if (cptr->ITType == IsometricTileTypeClass::SandTile && MapRegionClass::Get_Cell_Data(cell).Beach != RMGCoast::Coast::NONE) {
			sands.push_back(cell);
		}
	}

	Place_Traffic_Signals_And_Crossings(terrain_seed);
	Set_Rows();
	Set_Rails(close);
	Set_Things(verges, RMGRoadside::Things_For_Town(town), RMGRoadside::Things_For_Road(roads - town));
	Set_By_Houses();
	Tallied.Yards = Set_Alone(yards, RMGRoadside::YARD, RMGRoadside::Things_For_Yards(dirt), 1);
	Tallied.Shore = Set_Alone(sands, RMGRoadside::SHORE, RMGRoadside::Things_For_Shore((int)sands.size()), RMGSymmetry::Copy_Count(Symmetry()));

	std::map<std::string, int> kinds;
	for (Stand const & stand : Standing) {
		kinds[Known[stand.Line].Kind]++;
	}
	std::string text;
	for (auto const & [kind, count] : kinds) {
		text += " " + kind + "=" + std::to_string(count);
	}
	DebugString("[ROADSIDE] generated map: things=%d of %d known=%d of %d road=%d town=%d dirt=%d houses=%d row_poles=%d row_lamps=%d rails=%d signals=%d crosswalks=%d in_town=%d on_road=%d by_houses=%d yards=%d shore=%d refused=%d kinds:%s\n",
		(int)Standing.size(), ActiveMaxThings, (int)Known.size(), (int)Listed.size(), roads, town, dirt, (int)Homes.size(), Tallied.Poles, Tallied.Lamps,
		Tallied.Rails, Tallied.Signals, Tallied.Crosswalks, Tallied.Town, Tallied.Road, Tallied.ByHouses, Tallied.Yards, Tallied.Shore, Tallied.Refused, text.c_str());
	Spots.clear();
	Standing.clear();
	Homes.clear();
}
