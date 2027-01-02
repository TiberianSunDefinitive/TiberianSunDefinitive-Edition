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
#include "quarantine.h"
#include "rmgcity.h"
#include "rmgplace.h"
#include "rmgroads.h"
#include "rmgroadside.h"
#include "rmgsymmetry.h"
#include "scenario.h"
#include "session.h"
#include "terrain.h"
#include "terrainlight.h"
#include "terrtype.h"
#include "trafficsignal.h"

#include "ramp.hh"

#include <algorithm>
#include <cstring>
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
	bool Restricted = false;
	bool PadEdge = false;
	unsigned char RoadWidth = 0;
	unsigned char RoadOpen = 0;
	unsigned char RoadSubTile = 0;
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


int Count_Nearby_Houses(Cell const & cell, int reach)
{
	return int(std::count_if(Homes.begin(), Homes.end(), [&](Cell const & home) {
		return Cells_Between(cell, home) <= reach;
	}));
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
		bool const is_elev_rail = cptr->Is_Overlay_Elevated_Rail();
		bool const is_bridge = !is_elev_rail && (cptr->IsUnderBridge || cptr->IsBridgeDeck || Overlay_Is_Any_Low_Bridge(cptr->Overlay));
		if (is_bridge) {
			bridges.push_back(cell);
		}
		bool const is_rail = !is_elev_rail && (cptr->Land_Type() == LAND_RAILROAD);
		if (is_rail) {
			rails.push_back(cell);
		}
		Spot & spot = Spot_At(cell);
		TerrainClass const * tree = cptr->Cell_Terrain(false);
		if (cptr->Tiberium_Type_Here() != TIBERIUM_NONE || cptr->Land_Type() == LAND_TIBERIUM
			|| (tree && tree->Class && (tree->Class->IsTiberiumSpawn || !_strnicmp(tree->Class->IniName, "TIBTRE", 6)))) {
			for (int dy = -2; dy <= 2; ++dy) {
				for (int dx = -2; dx <= 2; ++dx) {
					Cell const other = cell + Cell(dx, dy);
					if (My_In_Radar(other)) Spot_At(other).Restricted = true;
				}
			}
		}
		bool const pad = IsometricTileTypeClass::Further_Set(cptr->ITType) == HalfCliff::FURTHER_QUARANTINE_PAD;
		bool const garden = RMG_Is_Tokyo_Park_Cell(cell.X, cell.Y) || RMG_Is_Tokyo_Plaza_Cell(cell.X, cell.Y);
		spot.Restricted = spot.Restricted || pad || garden;
		spot.PadEdge = pad && !garden && !is_bridge && !cptr->Ramp && cptr->Overlay == OVERLAY_NONE
			&& cptr->Cell_Occupier() == nullptr && Map.In_Local_Radar(cell) && Nearest(cell, starts) > START_REACH
			&& MapRegionClass::CellData::Is_Not_Inviolate(cell);
		spot.IsRoad = !is_bridge && !is_elev_rail && !is_rail && !Is_Urban_Sidewalk_Pavement(*cptr) && cptr->Land_Type() == LAND_ROAD;
		if (spot.IsRoad) {
			int const set = IsometricTileTypeClass::Further_Set(cptr->ITType);
			if (set == HalfCliff::FURTHER_WIDE_ROADS || set == HalfCliff::FURTHER_NARROW_ROADS || HalfCliff::Is_Crosswalk_Set(set)) {
				int const piece = (int)cptr->ITType - HalfCliff::FURTHER_SETS[set].FirstTile;
				bool const wide = set == HalfCliff::FURTHER_WIDE_ROADS || set == HalfCliff::FURTHER_WIDE_CROSSWALKS;
				spot.RoadWidth = wide ? 2 : 1;
				spot.RoadSubTile = cptr->SubTile;
				if (HalfCliff::Is_Crosswalk_Set(set)) {
					bool const along_x = piece <= 1 || piece == 4 || piece == 6 || piece == 7;
					spot.RoadOpen = (unsigned char)RMGRoads::Open_Sides(along_x ? 0 : 1);
				} else {
					spot.RoadOpen = (unsigned char)RMGRoads::Open_Sides(piece);
				}
			}
		}
		bool const is_free = !is_rail && !is_elev_rail && Is_Free_Ground(cell) && Nearest(cell, starts) > START_REACH;
		Spot_At(cell).IsFree = is_free && MapRegionClass::CellData::Is_Not_Inviolate(cell);
		Spot_At(cell).IsApproach = is_free && !Spot_At(cell).IsFree;
	}
	for (Cell const & cell : cells) {
		Spot & spot = Spot_At(cell);
		if (!spot.Restricted) continue;
		spot.IsRoad = spot.IsFree = spot.IsApproach = false;
		spot.RoadWidth = spot.RoadOpen = 0;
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
						CellClass const & mg = Map[margin];
						bool const tokyo_margin_ok = is_tokyo && Map.In_Local_Radar(margin) && !Spot_At(margin).Restricted
							&& !Spot_At(margin).IsRoad && mg.Land_Type() != LAND_RAILROAD && !mg.Is_Overlay_Elevated_Rail()
							&& mg.Ramp == RAMP_NONE && mg.Overlay == OVERLAY_NONE && mg.Cell_Occupier() == NULL
							&& mg.Cell_Building() == NULL && !mg.IsUnderBridge && !mg.IsBridgeDeck
							&& !mg.Is_Tile_With_Water() && !mg.Is_Tile_Cliff() && !mg.Is_Half_Cliff_Rock()
							&& mg.Land_Type() != LAND_ROCK && mg.Land_Type() != LAND_WALL && mg.Land_Type() != LAND_TUNNEL;
						if ((Spot_At(margin).IsFree || tokyo_margin_ok) && mg.Land_Type() != LAND_RAILROAD) {
							Spot_At(margin).IsRailMargin = true;
						}
						Spot_At(margin).PadEdge = false;
						Spot_At(margin).IsFree = false;
						Spot_At(margin).IsApproach = false;
					}
				}
			}
		}
	}

	// Reserve Tokyo road x rail crossing corners exclusively for fumikiri gates (never streetlamps/poles/barriers).
	if (is_tokyo) {
		for (Cell const & cell : cells) {
			if (!RMG_Is_Tokyo_Crossing_Corner(cell.X, cell.Y)) continue;
			Spot & spot = Spot_At(cell);
			CellClass const & g = Map[cell];
			spot.PadEdge = false;
			spot.IsFree = false;
			spot.IsApproach = false;
			if (!spot.Restricted && !spot.IsRoad && Map.In_Local_Radar(cell)
				&& g.Land_Type() != LAND_RAILROAD && !g.Is_Overlay_Elevated_Rail()
				&& g.Ramp == RAMP_NONE && g.Overlay == OVERLAY_NONE && g.Cell_Occupier() == NULL
				&& g.Cell_Building() == NULL && !g.IsUnderBridge && !g.IsBridgeDeck
				&& !g.Is_Tile_With_Water() && !g.Is_Tile_Cliff() && !g.Is_Half_Cliff_Rock()
				&& g.Land_Type() != LAND_ROCK && g.Land_Type() != LAND_WALL && g.Land_Type() != LAND_TUNNEL) {
				spot.IsRailMargin = true;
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
						Spot_At(cell).PadEdge = false;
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
		for (Cell const step : {Cell(1, 0), Cell(0, 1)}) {
			auto road_at = [&](int distance) {
				Cell const other = cell + Cell(step.X * distance, step.Y * distance);
				return My_In_Radar(other) && Spot_At(other).IsRoad;
			};
			if ((road_at(-1) && (road_at(1) || road_at(2))) || (road_at(-2) && road_at(1))) {
				spot.IsFree = false;
				spot.IsApproach = false;
				if (!(is_tokyo && RMG_Is_Tokyo_Crossing_Corner(cell.X, cell.Y))) {
					spot.IsRailMargin = false;
				}
				break;
			}
		}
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
	bool const town = Is_Urban_Sidewalk_Pavement(Map[cell]) || Count_Nearby_Houses(cell, TOWN_REACH) >= 2;
	unsigned places = town ? RMGRoadside::TOWN : Is_Dirt(road) ? RMGRoadside::DIRT : RMGRoadside::PAVED;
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


bool By_Water(Cell const & at)
{
	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			Cell const c = at + Cell(dx, dy);
			if (!My_In_Radar(c)) continue;
			CellClass const & g = Map[c];
			if (g.Is_Tile_With_Water() || g.Is_Tile_Creek() || g.Is_Bridge_Here() || g.Is_Tile_High_Bridge()) return true;
		}
	}
	return false;
}


bool Fits_Verge(Thing const & thing, Cell const & at, Way side, unsigned places = 0)
{
	if (thing.Kind != "pole" && thing.Kind != "lamp") return true;
	if (!Spot_At(at).IsFree || !Spot_At(at).Sides[int(side)] || Is_Lone_Near(at, 1)) return false;
	if (!places) places = Places_At(at, side);
	if (!(places & thing.Places)) return false;
	if (thing.Kind == "pole") return !(places & RMGRoadside::TOWN) || (thing.Places & RMGRoadside::TOWN);
	int number = 0;
	if (TrafficSignal::Match_Prefix_Number(thing.Name.c_str(), "TKYLMP", 9, 12, number) && !By_Water(at)) return false;
	int ax = 0, ay = 0;
	if (!TerrainLight::Lamp_Arm(thing.Name.c_str(), ax, ay)) return true;
	Offset const toward = RMGRoadside::Step(side);
	if (Spot_At(at).Sides[int(side)] != 1 || ax != toward.X || ay != toward.Y) return false;
	Cell const road = Road_At(at, side);
	if (Is_Dirt(road) || Map[road].Height != Map[at].Height) return false;
	unsigned const open = Spot_At(road).RoadOpen;
	if (open) return open == RMGRoads::Open_Sides(ax ? 1 : 0);
	return Axis_At(road) == (ax ? Way::Y : Way::X);
}


int Set_By_Road(int line, Cell const & at, Way side, bool is_lone)
{
	if (line < 0) return 0;
	Type const & type = KnownTypes[line];
	int const copies = Copies_At(at, type.Width, type.Height, side, Known[line].Faces);
	for (int copy = 0; copy < copies; ++copy) {
		int const sister = RMGRoadside::Find_Sister(Known, line, RMGRoadside::Turned(Known[line].Faces, copy));
		if (sister < 0 || !Fits_Verge(Known[sister], Copy_Of(at, type.Width, type.Height, copy), RMGRoadside::Turned(side, copy))) return 0;
	}
	return Set_Down(line, at, copies, is_lone);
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
	bool const is_tokyo = Is_Tokyo_Theater();
	int const tokyo_row_cap = (ActiveMaxThings * 82) / 100;
	int const tokyo_pole_cap = (ActiveMaxThings * 15) / 100;
	int at = Roll(0, 3);
	while (at < (int)verges.size()) {
		if (is_tokyo && ((int)Standing.size() >= tokyo_row_cap || (!is_lamps && Tallied.Poles >= tokyo_pole_cap))) {
			break;
		}
		std::vector<Verge> spots = verges[at];
		std::stable_partition(spots.begin(), spots.end(), [&](Verge const & verge) { return(Spot_At(verge.At).Sides[(int)verge.Side] == (is_lamps ? 1 : 2)); });
		int set = 0;
		int gap = family.Gap;
		for (Verge const & verge : spots) {
			if (is_lamps && (Is_Kind_Full(kind) || (!Is_By_House(verge.At, LAMP_REACH) && !Is_Urban_Sidewalk_Pavement(Map[verge.At])))) continue;
			if (Is_Kind_Near(verge.At, kind, family.Gap / 2)) continue;
			Way const axis = Axis_At(Road_At(verge.At, verge.Side));
			unsigned const places = Places_At(verge.At, verge.Side);
			auto fits = [&](int, Thing const & thing) {
				return is_make(thing) && (thing.Places & places) && RMGRoadside::Is_Facing(thing.Faces, verge.Side, axis)
					&& Fits_Verge(thing, verge.At, verge.Side, places);
			};
			int line = Choose_Thing([&](int n, Thing const & thing) {
				return thing.Gap == family.Gap && thing.Weight == family.Weight && fits(n, thing);
			});
			if (line < 0) line = Choose_Thing(fits);
			set = Set_By_Road(line, verge.At, verge.Side, false);
			if (set > 0) {
				gap = Known[line].Gap;
				break;
			}
		}
		count += set;
		at += set > 0 ? gap + 1 : 1;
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


void Set_Pad_Perimeters(void)
{
	if (!Is_Tokyo_Theater()) return;
	int const first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_QUARANTINE_PAD].FirstTile;
	auto axis = [&](Cell const & c) {
		if (!My_In_Radar(c) || !Spot_At(c).PadEdge) return Way::ANY;
		switch (int(Map[c].ITType) - first) {
		case Quarantine::PAD_EDGE_N:
		case Quarantine::PAD_EDGE_S: return Way::X;
		case Quarantine::PAD_EDGE_E:
		case Quarantine::PAD_EDGE_W: return Way::Y;
		default: return Way::ANY;
		}
	};
	int const copies = RMGSymmetry::Copy_Count(Symmetry());
	int const max_pad_standing = (ActiveMaxThings * 60) / 100;
	Map.Reset_Iterator();
	for (CellClass const * ground = Map.Iterate(); ground; ground = Map.Iterate()) {
		if ((int)Standing.size() + copies > max_pad_standing) break;
		Cell const at = ground->CellID;
		Way const edge = axis(at);
		if (edge == Way::ANY || !Is_Own_Half(at)) continue;
		auto const group = Find_Places(at, 1, 1);
		if (group.Count != copies || !Are_Places_Apart(group, 1, 1)) continue;
		bool clear = true;
		for (int copy = 0; copy < copies; ++copy) {
			Cell const place = Copy_Of(at, 1, 1, copy);
			if (axis(place) != RMGRoadside::Turned(edge, copy) || Map[place].Cell_Occupier()
				|| Is_Lone_Near(place, 2) || !Is_Way_Left(place, Single_Rock(), true)) {
				clear = false;
				break;
			}
		}
		if (!clear) continue;
		int const line = Choose_Thing([&](int i, Thing const & thing) {
			return (thing.Name.starts_with("TKQCRB") || thing.Name.starts_with("TKQWNG") || thing.Name.starts_with("TKQTAP")
				|| thing.Name.starts_with("TKQMON") || (thing.Name.starts_with("TKQ") && thing.Kind == "beacon"))
				&& thing.Faces == edge && KnownTypes[i].Width == 1 && KnownTypes[i].Height == 1;
		});
		if (line >= 0) Put_Down(line, at, copies, true);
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
	// Reflections reverse handedness. Each Tokyo junction supplies its own authored corners.
	if (allow_rail_margin || Is_Tokyo_Theater()) {
		if (Place_Direct_Thing(name, at, allow_rail_margin, level_ref, line)) {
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


// Follow the original road pieces even when a previous junction has already marked the pavement.
bool Has_Long_Arm(Cell const & junction, int side, int width, int length = 0)
{
	constexpr int MIN_ARM = 5;
	Cell visited[MIN_ARM + 1] = {junction};
	auto follow = [&](auto && self, RMGRoads::Cut const & cut, int cells, int count) -> bool {
		Cell const edge(cut.X, cut.Y);
		if (!My_In_Radar(edge)) return false;
		Spot const & road = Spot_At(edge);
		int const back = RMGRoads::Opposite(cut.Dir);
		if (road.RoadWidth != width || !(road.RoadOpen & RMGRoads::Bit(back))) return false;
		bool const straight = road.RoadOpen == (RMGRoads::Bit(cut.Dir) | RMGRoads::Bit(back));
		int const depth = straight ? 1 : width;
		Cell const at = edge - Cell(cut.Dir == RMGRoads::WEST ? depth - 1 : 0, cut.Dir == RMGRoads::NORTH ? depth - 1 : 0);
		if (std::find(visited, visited + count, at) != visited + count) return false;
		visited[count] = at;
		int const columns = RMGRoads::Is_Along_X(cut.Dir) ? depth : width;
		for (int i = 0; i < depth * width; ++i) {
			Cell const part = at + Cell(i % columns, i / columns);
			if (!My_In_Radar(part)) return false;
			Spot const & other = Spot_At(part);
			if (other.RoadWidth != width || other.RoadOpen != road.RoadOpen || other.RoadSubTile != i) return false;
		}
		if (cells + depth >= MIN_ARM) return true;
		for (int next = 0; next < SIDES; ++next) {
			if (next == back || !(road.RoadOpen & RMGRoads::Bit(next))) continue;
			if (self(self, RMGRoads::Cut_From(at.X, at.Y, next, depth), cells + depth, count + 1)) return true;
		}
		return false;
	};
	return follow(follow, RMGRoads::Cut_From(junction.X, junction.Y, side, width), length, 1);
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
			if (!s.IsRoad || s.IsStamped || (int)g.ITType != expected_tile || (int)g.SubTile != dy * w + dx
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


bool Has_Tokyo_Crossing_Gate_At(Cell const & at)
{
	if (!My_In_Radar(at)) return(false);
	TerrainClass const * t = Map[at].Cell_Terrain(false);
	if (t == NULL || t->Class == NULL) return(false);
	char const * n = t->Class->Name();
	return(_strnicmp(n, "TKYXNG", 6) == 0 || _strnicmp(n, "JPSB6", 5) == 0);
}


bool Is_Clearable_Non_Tiberium_Tree(CellClass const & g)
{
	bool saw_tree = false;
	for (ObjectClass const * obj = g.Cell_Occupier(); obj != NULL; obj = obj->Next) {
		if (obj->RTTI != RTTI_TERRAIN) {
			return(false);
		}
		TerrainClass const * t = static_cast<TerrainClass const *>(obj);
		if (t->Class == NULL || t->Class->IsTiberiumSpawn || t->Class->IsRailPillar || RMG_Is_Roadside(t->Class)) {
			return(false);
		}
		char const * n = t->Class->Name();
		if (n != NULL && (_strnicmp(n, "TKYXNG", 6) == 0 || _strnicmp(n, "JPSB6", 5) == 0 || _strnicmp(n, "JPRC", 4) == 0 || _strnicmp(n, "JPRP", 4) == 0)) {
			return(false);
		}
		Cell const * occ = t->Class->Occupy_List();
		if (occ != NULL && occ[0] != REFRESH_EOL && (occ[0] != Cell(0, 0) || occ[1] != REFRESH_EOL)) {
			return(false);
		}
		saw_tree = true;
	}
	return(saw_tree);
}


void Clear_Non_Tiberium_Trees(Cell const & at)
{
	if (!My_In_Radar(at)) return;
	CellClass & c = Map[at];
	for (ObjectClass * obj = c.Cell_Occupier(); obj != NULL;) {
		ObjectClass * const next = obj->Next;
		if (obj->RTTI == RTTI_TERRAIN) {
			TerrainClass const * t = static_cast<TerrainClass const *>(obj);
			if (t->Class != NULL && !t->Class->IsTiberiumSpawn && !t->Class->IsRailPillar && !RMG_Is_Roadside(t->Class)) {
				delete obj;
			}
		}
		obj = next;
	}
}


// Places a safety-critical Tokyo fumikiri gate at a road x rail crossing corner (including PavedRoads & paved sidewalks),
// honoring RMG_Is_Tokyo_Crossing_Corner(), clearing non-Tiberium trees on the corner, and bypassing ActiveMaxThings.
bool Place_Tokyo_Crossing_Gate(char const * name, Cell const & at, int level_ref)
{
	if (name == nullptr || !My_In_Radar(at) || !Map.In_Local_Radar(at)) {
		return(false);
	}
	CellClass const & g = Map[at];
	Spot & spot = Spot_At(at);
	bool const occ_ok = (g.Cell_Occupier() == NULL && g.Cell_Terrain(false) == NULL)
		|| (g.Cell_Building() == NULL && Is_Clearable_Non_Tiberium_Tree(g));
	if (g.Height != level_ref || g.Ramp != RAMP_NONE || g.Overlay != OVERLAY_NONE
		|| g.Cell_Building() != NULL || !occ_ok
		|| spot.IsRoad || spot.Restricted || g.Land_Type() == LAND_RAILROAD || g.Is_Overlay_Elevated_Rail()
		|| g.IsUnderBridge || g.IsBridgeDeck || g.Is_Tile_With_Water()
		|| g.Is_Tile_Cliff() || g.Is_Half_Cliff_Rock()
		|| g.Land_Type() == LAND_ROCK || g.Land_Type() == LAND_WALL || g.Land_Type() == LAND_TUNNEL) {
		return(false);
	}
	bool const reserved_corner = RMG_Is_Tokyo_Crossing_Corner(at.X, at.Y);
	bool const surface_ok = reserved_corner || spot.IsRailMargin || spot.IsFree
		|| Is_Urban_Sidewalk_Pavement(g) || g.Is_Tile_Clear();
	if (!surface_ok) {
		return(false);
	}
	TerrainType const id = TerrainTypeClass::From_Name(name);
	if (id == TERRAIN_NONE || TerrainTypes[id] == NULL) {
		return(false);
	}
	if (!reserved_corner && !Is_Way_Left(at, Single_Rock(), true, false)) {
		Tallied.Refused++;
		return(false);
	}
	if (g.Cell_Occupier() != NULL) {
		Clear_Non_Tiberium_Trees(at);
	}
	new TerrainClass(TerrainTypes[id], at);
	int const line = Find_Line_By_Name(name);
	if (line >= 0) {
		Standing.push_back({ at, line, true });
	}
	spot.IsFree = false;
	spot.IsApproach = false;
	spot.IsRailMargin = false;
	Tallied.Signals++;
	return(true);
}


void Place_Traffic_Signals_And_Crossings(unsigned terrain_seed)
{
	if (!Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		return;
	}
	bool const use_tokyo = Is_Tokyo_Theater();
	bool const use_pnw = Scen != nullptr && Scen->Theater == THEATER_PACIFICNW;
	if (!use_tokyo && !use_pnw) return;
	bool const has_xwalk_wide = IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_WIDE_CROSSWALKS] >= 10;
	bool const has_xwalk_narrow = IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_NARROW_CROSSWALKS] >= 10;
	bool const has_pnw_trf = use_pnw && TerrainTypeClass::From_Name("PNWTRF01") != TERRAIN_NONE;
	bool const has_tky_sign = TerrainTypeClass::From_Name("TKYSIGN01") != TERRAIN_NONE;
	bool const has_tky_sig1 = TerrainTypeClass::From_Name("TKYSIG01") != TERRAIN_NONE;
	bool const has_tky_sig5 = TerrainTypeClass::From_Name("TKYSIG05") != TERRAIN_NONE;
	bool const has_tky_trf = use_tokyo && (has_tky_sign || has_tky_sig1 || has_tky_sig5);
	bool const has_trf = has_pnw_trf || has_tky_trf;

	bool const has_pnw_xng = use_pnw && TerrainTypeClass::From_Name("PNWXNG01") != TERRAIN_NONE;
	bool const has_tky_xng4 = TerrainTypeClass::From_Name("TKYXNG01") != TERRAIN_NONE;
	bool const has_jpsb_xng = TerrainTypeClass::From_Name("JPSB61") != TERRAIN_NONE && TerrainTypeClass::From_Name("JPSB62") != TERRAIN_NONE;
	bool const has_tky_xng = use_tokyo && (has_tky_xng4 || has_jpsb_xng);
	bool const has_xng = has_pnw_xng || has_tky_xng;

	bool const has_tky_stop4 = TerrainTypeClass::From_Name("TKYSTOP01") != TERRAIN_NONE;
	bool const has_tky_sgn12 = TerrainTypeClass::From_Name("TKYSGN01") != TERRAIN_NONE && TerrainTypeClass::From_Name("TKYSGN02") != TERRAIN_NONE;
	bool const has_tky_stop = use_tokyo && (has_tky_stop4 || has_tky_sgn12);

	bool const has_pnw_ped = use_pnw && TerrainTypeClass::From_Name("PNWPED01") != TERRAIN_NONE;
	bool const has_tky_ped4 = TerrainTypeClass::From_Name("TKYPED01") != TERRAIN_NONE;
	bool const has_tky_sig9 = TerrainTypeClass::From_Name("TKYSIG09") != TERRAIN_NONE;
	bool const has_tky_ped = use_tokyo && (has_tky_ped4 || has_tky_sig9);
	bool const has_ped = has_pnw_ped || has_tky_ped;

	if (!has_trf && !has_xng && !has_tky_stop && !has_ped) {
		return;
	}

	Random2Class tstream(terrain_seed ^ 0x54524146u);
	auto troll = [&](int lo, int hi) { return(tstream(lo, hi)); };

	int const nrd2_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_WIDE_ROADS].FirstTile;
	int const nrd1_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_NARROW_ROADS].FirstTile;
	int const pxwlk_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_WIDE_CROSSWALKS].FirstTile;
	int const pxnrw_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_NARROW_CROSSWALKS].FirstTile;

	auto minor_approach = [](Cell const & j, int toward_major) {
		Cell const major = Beside(j, (Way)toward_major);
		if (!My_In_Radar(major) || Spot_At(major).RoadWidth != 2) return false;
		unsigned const across = RMGRoads::Open_Sides(RMGRoads::Is_Along_X(toward_major) ? 1 : 0);
		return (Spot_At(major).RoadOpen & across) == across && Count_Nearby_Houses(j, 8) >= 3
			&& Has_Long_Arm(j, RMGRoads::Opposite(toward_major), 1, 1);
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
		if (h < 88) {
			out[0] = "PNWTRF01"; out[1] = "PNWTRF02"; out[2] = "PNWTRF03"; out[3] = "PNWTRF04";
		} else {
			out[0] = "PNWTRF09"; out[1] = "PNWTRF10"; out[2] = "PNWTRF11"; out[3] = "PNWTRF12";
		}
	};

	auto pick_minor_stop_quartet = [&](char const * out[4]) {
		if (has_tky_stop4) {
			out[0] = "TKYSTOP01"; out[1] = "TKYSTOP02"; out[2] = "TKYSTOP03"; out[3] = "TKYSTOP04";
		} else {
			out[0] = "TKYSGN02"; out[1] = "TKYSGN01"; out[2] = "TKYSGN02"; out[3] = "TKYSGN01";
		}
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
		auto tokyo_rail_mast = [&](int dir_idx) -> char const * {
			if (has_tky_xng4) {
				static char const * const TKY_XNG[4] = { "TKYXNG01", "TKYXNG02", "TKYXNG03", "TKYXNG04" };
				return(TKY_XNG[dir_idx & 3]);
			}
			int const d = dir_idx & 3;
			if (d == 0) return("JPSB62");
			if (d == 1) return("JPSB61");
			if (d == 2) return(has_jpsb_opp ? "JPSB62R" : "JPSB62");
			return(has_jpsb_opp ? "JPSB61R" : "JPSB61");
		};

		Map.Reset_Iterator();
		for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			Cell const r = cptr->CellID;
			if (!My_In_Radar(r) || cptr->Land_Type() != LAND_RAILROAD || cptr->Is_Overlay_Rail_Bridge() || cptr->Is_Overlay_Elevated_Rail()) {
				continue;
			}
			int const lev = cptr->Height;
			bool const tib = Is_Tiberium_Near(r);
			int const h = troll(0, 99);
			auto rail_mast = [&](int dir_idx, bool wide) -> char const * {
				if (use_tokyo && has_tky_xng) {
					return(tokyo_rail_mast(dir_idx));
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
					if (!use_tokyo) {
						Place_Signal_At(rail_mast(1, true), r + Cell(-1, 2), Way::NORTH, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(1, 0), 1, 2, nrd2_first + 0)) {
					Stamp_Road_Tile(r + Cell(1, 0), 1, 2, pxwlk_first + 7);
					cross_locs.push_back(r + Cell(1, 0));
					if (!use_tokyo) {
						Place_Signal_At(rail_mast(3, true), r + Cell(1, -1), Way::SOUTH, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(0, -1), 2, 1, nrd2_first + 1)) {
					Stamp_Road_Tile(r + Cell(0, -1), 2, 1, pxwlk_first + 8);
					cross_locs.push_back(r + Cell(0, -1));
					if (!use_tokyo) {
						Place_Signal_At(rail_mast(0, true), r + Cell(-1, -1), Way::EAST, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(0, 1), 2, 1, nrd2_first + 1)) {
					Stamp_Road_Tile(r + Cell(0, 1), 2, 1, pxwlk_first + 9);
					cross_locs.push_back(r + Cell(0, 1));
					if (!use_tokyo) {
						Place_Signal_At(rail_mast(2, true), r + Cell(2, 1), Way::WEST, true, lev);
					}
				}
			}
			if (has_xwalk_narrow && RMGRoadside::Classify_Junction_Control(RMGRoadside::RoadTier::MINOR, RMGRoadside::RoadTier::NONE, true) == RMGRoadside::ControlKind::RAIL_GATE) {
				if (Can_Stamp_Road_Tile(r + Cell(-1, 0), 1, 1, nrd1_first + 0)) {
					Stamp_Road_Tile(r + Cell(-1, 0), 1, 1, pxnrw_first + 6);
					cross_locs.push_back(r + Cell(-1, 0));
					if (!use_tokyo) {
						Place_Signal_At(rail_mast(1, false), r + Cell(-1, 1), Way::NORTH, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(1, 0), 1, 1, nrd1_first + 0)) {
					Stamp_Road_Tile(r + Cell(1, 0), 1, 1, pxnrw_first + 7);
					cross_locs.push_back(r + Cell(1, 0));
					if (!use_tokyo) {
						Place_Signal_At(rail_mast(3, false), r + Cell(1, -1), Way::SOUTH, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(0, -1), 1, 1, nrd1_first + 1)) {
					Stamp_Road_Tile(r + Cell(0, -1), 1, 1, pxnrw_first + 8);
					cross_locs.push_back(r + Cell(0, -1));
					if (!use_tokyo) {
						Place_Signal_At(rail_mast(0, false), r + Cell(-1, -1), Way::EAST, true, lev);
					}
				}
				if (Can_Stamp_Road_Tile(r + Cell(0, 1), 1, 1, nrd1_first + 1)) {
					Stamp_Road_Tile(r + Cell(0, 1), 1, 1, pxnrw_first + 9);
					cross_locs.push_back(r + Cell(0, 1));
					if (!use_tokyo) {
						Place_Signal_At(rail_mast(2, false), r + Cell(1, 1), Way::WEST, true, lev);
					}
				}
			}
		}

		// Tokyo: guarantee clean two-sided TKYXNG01..04 fumikiri gates at EVERY straight ground road x rail crossing
		// (covering NRD2, NRD1, PavedRoads, and sidewalk corners using RMG_Is_Tokyo_Crossing_Corner()).
		if (use_tokyo && has_tky_xng) {
			auto is_road_at = [](Cell const & c) {
				return(My_In_Radar(c) && Spot_At(c).IsRoad);
			};
			auto is_ground_straight = [](Cell const & c, OverlayType want_ov) {
				if (!My_In_Radar(c)) return(false);
				CellClass const & g = Map[c];
				return(g.Overlay == want_ov && g.Land_Type() == LAND_RAILROAD
					&& !g.Is_Overlay_Rail_Bridge() && !g.Is_Overlay_Elevated_Rail());
			};
			Map.Reset_Iterator();
			for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
				Cell const r = cptr->CellID;
				if (!My_In_Radar(r) || cptr->Land_Type() != LAND_RAILROAD || cptr->Is_Overlay_Rail_Bridge() || cptr->Is_Overlay_Elevated_Rail()) {
					continue;
				}
				int const lev = cptr->Height;
				if (cptr->Overlay == OVERLAY_TRAIN_04) {
					// EW ground rail crossed by NS road (1-lane NRD1/PavedRoads or 2-lane NRD2).
					bool const road_n = is_road_at(r + Cell(0, -1));
					bool const road_s = is_road_at(r + Cell(0, 1));
					if (!road_n && !road_s) continue;
					// Process from west-most lane of a 2-lane crossing.
					if (is_ground_straight(r + Cell(-1, 0), OVERLAY_TRAIN_04)
						&& (is_road_at(r + Cell(-1, -1)) || is_road_at(r + Cell(-1, 1)))) {
						continue;
					}
					int const road_w = (is_ground_straight(r + Cell(1, 0), OVERLAY_TRAIN_04)
						&& (is_road_at(r + Cell(1, -1)) || is_road_at(r + Cell(1, 1)))) ? 2 : 1;
					cross_locs.push_back(r);
					if (road_n) {
						Cell const pri = r + Cell(road_w, -1);
						Cell const alt = r + Cell(-1, -1);
						if (!Has_Tokyo_Crossing_Gate_At(pri) && !Has_Tokyo_Crossing_Gate_At(alt)) {
							if (!Place_Tokyo_Crossing_Gate(tokyo_rail_mast(2), pri, lev)) {
								Place_Tokyo_Crossing_Gate(tokyo_rail_mast(0), alt, lev);
							}
						}
					}
					if (road_s) {
						Cell const pri = r + Cell(-1, 1);
						Cell const alt = r + Cell(road_w, 1);
						if (!Has_Tokyo_Crossing_Gate_At(pri) && !Has_Tokyo_Crossing_Gate_At(alt)) {
							if (!Place_Tokyo_Crossing_Gate(tokyo_rail_mast(0), pri, lev)) {
								Place_Tokyo_Crossing_Gate(tokyo_rail_mast(2), alt, lev);
							}
						}
					}
				} else if (cptr->Overlay == OVERLAY_TRAIN_03) {
					// NS ground rail crossed by EW road (1-lane NRD1/PavedRoads or 2-lane NRD2).
					bool const road_w = is_road_at(r + Cell(-1, 0));
					bool const road_e = is_road_at(r + Cell(1, 0));
					if (!road_w && !road_e) continue;
					// Process from north-most lane of a 2-lane crossing.
					if (is_ground_straight(r + Cell(0, -1), OVERLAY_TRAIN_03)
						&& (is_road_at(r + Cell(-1, -1)) || is_road_at(r + Cell(1, -1)))) {
						continue;
					}
					int const road_h = (is_ground_straight(r + Cell(0, 1), OVERLAY_TRAIN_03)
						&& (is_road_at(r + Cell(-1, 1)) || is_road_at(r + Cell(1, 1)))) ? 2 : 1;
					cross_locs.push_back(r);
					if (road_w) {
						Cell const pri = r + Cell(-1, -1);
						Cell const alt = r + Cell(-1, road_h);
						if (!Has_Tokyo_Crossing_Gate_At(pri) && !Has_Tokyo_Crossing_Gate_At(alt)) {
							if (!Place_Tokyo_Crossing_Gate(tokyo_rail_mast(3), pri, lev)) {
								Place_Tokyo_Crossing_Gate(tokyo_rail_mast(1), alt, lev);
							}
						}
					}
					if (road_e) {
						Cell const pri = r + Cell(1, road_h);
						Cell const alt = r + Cell(1, -1);
						if (!Has_Tokyo_Crossing_Gate_At(pri) && !Has_Tokyo_Crossing_Gate_At(alt)) {
							if (!Place_Tokyo_Crossing_Gate(tokyo_rail_mast(1), pri, lev)) {
								Place_Tokyo_Crossing_Gate(tokyo_rail_mast(3), alt, lev);
							}
						}
					}
				}
			}
		}
	}

	auto long_arms = [](Cell const & j, int piece, int width) {
		std::string arms;
		for (int side = 0; side < SIDES; ++side) {
			if ((RMGRoads::Open_Sides(piece) & RMGRoads::Bit(side)) && Has_Long_Arm(j, side, width)) {
				arms.push_back("NESW"[side]);
			}
		}
		return arms;
	};

	// Pass T2: Automatic road-hierarchy intersection control (Major x Major -> signals; Minor x Major / Minor x Minor -> stop signs).
	// On Tokyo, cap TKYSTOP01..04 at ActiveMaxThings / 4 and keep traffic control within 45% of ActiveMaxThings
	// so Set_Rows (streetlamps/poles) and Set_Things (in_town furniture) are never starved on Giant maps.
	if (has_trf || has_tky_stop) {
		int stop_signs_placed = 0;
		int const max_stop_signs = std::max(4, ActiveMaxThings / 4);
		int const max_tokyo_traffic_standing = (ActiveMaxThings * 45) / 100;
		auto try_tokyo_stop = [&](char const * name, Cell const & at, Way side, int lev) {
			if (stop_signs_placed >= max_stop_signs || (int)Standing.size() >= max_tokyo_traffic_standing) {
				return(false);
			}
			if (Place_Signal_At(name, at, side, false, lev)) {
				stop_signs_placed++;
				return(true);
			}
			return(false);
		};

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
				if (use_tokyo && (int)Standing.size() >= max_tokyo_traffic_standing) continue;
				if (Count_Nearby_Houses(j, 8) < 3) continue;
				auto const open_s = long_arms(j, t - nrd2_first, 2);
				if (open_s.size() < 3) continue;
				char const * q[4] = {};
				pick_signal_quartet(j, q);
				cross_locs.push_back(j);
				if (open_s.find('W') != std::string_view::npos && has_xwalk_wide && Can_Stamp_Road_Tile(j + Cell(-1, 0), 1, 2, nrd2_first + 0)) {
					Stamp_Road_Tile(j + Cell(-1, 0), 1, 2, pxwlk_first + 0);
					if (use_tokyo) {
						Place_Signal_At(q[3], j + Cell(2, -1), Way::SOUTH, false, lev);
					} else {
						Place_Signal_At(q[1], j + Cell(-1, 2), Way::NORTH, false, lev);
					}
				}
				if (open_s.find('E') != std::string_view::npos && has_xwalk_wide && Can_Stamp_Road_Tile(j + Cell(2, 0), 1, 2, nrd2_first + 0)) {
					Stamp_Road_Tile(j + Cell(2, 0), 1, 2, pxwlk_first + 1);
					if (use_tokyo) {
						Place_Signal_At(q[1], j + Cell(-1, 2), Way::NORTH, false, lev);
					} else {
						Place_Signal_At(q[3], j + Cell(2, -1), Way::SOUTH, false, lev);
					}
				}
				if (open_s.find('N') != std::string_view::npos && has_xwalk_wide && Can_Stamp_Road_Tile(j + Cell(0, -1), 2, 1, nrd2_first + 1)) {
					Stamp_Road_Tile(j + Cell(0, -1), 2, 1, pxwlk_first + 2);
					if (use_tokyo) {
						Place_Signal_At(q[2], j + Cell(2, 2), Way::WEST, false, lev);
					} else {
						Place_Signal_At(q[0], j + Cell(-1, -1), Way::EAST, false, lev);
					}
				}
				if (open_s.find('S') != std::string_view::npos && has_xwalk_wide && Can_Stamp_Road_Tile(j + Cell(0, 2), 2, 1, nrd2_first + 1)) {
					Stamp_Road_Tile(j + Cell(0, 2), 2, 1, pxwlk_first + 3);
					if (use_tokyo) {
						Place_Signal_At(q[0], j + Cell(-1, -1), Way::EAST, false, lev);
					} else {
						Place_Signal_At(q[2], j + Cell(2, 2), Way::WEST, false, lev);
					}
				}
			} else if (has_tky_stop && stop_signs_placed < max_stop_signs && (int)Standing.size() < max_tokyo_traffic_standing
				&& t >= nrd1_first + 6 && t <= nrd1_first + 10
				&& RMGRoadside::Classify_Junction_Control(RMGRoadside::RoadTier::MINOR, RMGRoadside::RoadTier::MINOR, false) == RMGRoadside::ControlKind::STOP_SIGN) {
				if (Count_Nearby_Houses(j, 8) < 3) continue;
				auto const open_s = long_arms(j, t - nrd1_first, 1);
				if (open_s.size() < 3) continue;
				char const * q[4] = {};
				pick_minor_stop_quartet(q);
				cross_locs.push_back(j);
				if (open_s.find('W') != std::string_view::npos && has_xwalk_narrow && Can_Stamp_Road_Tile(j + Cell(-1, 0), 1, 1, nrd1_first + 0)) {
					Stamp_Road_Tile(j + Cell(-1, 0), 1, 1, pxnrw_first + 0);
					try_tokyo_stop(q[3], j + Cell(-1, -1), Way::SOUTH, lev);
				}
				if (open_s.find('E') != std::string_view::npos && has_xwalk_narrow && Can_Stamp_Road_Tile(j + Cell(1, 0), 1, 1, nrd1_first + 0)) {
					Stamp_Road_Tile(j + Cell(1, 0), 1, 1, pxnrw_first + 1);
					try_tokyo_stop(q[1], j + Cell(1, 1), Way::NORTH, lev);
				}
				if (open_s.find('N') != std::string_view::npos && has_xwalk_narrow && Can_Stamp_Road_Tile(j + Cell(0, -1), 1, 1, nrd1_first + 1)) {
					Stamp_Road_Tile(j + Cell(0, -1), 1, 1, pxnrw_first + 2);
					try_tokyo_stop(q[2], j + Cell(1, -1), Way::WEST, lev);
				}
				if (open_s.find('S') != std::string_view::npos && has_xwalk_narrow && Can_Stamp_Road_Tile(j + Cell(0, 1), 1, 1, nrd1_first + 1)) {
					Stamp_Road_Tile(j + Cell(0, 1), 1, 1, pxnrw_first + 3);
					try_tokyo_stop(q[0], j + Cell(-1, 1), Way::EAST, lev);
				}
			} else if (has_tky_stop && stop_signs_placed < max_stop_signs && (int)Standing.size() < max_tokyo_traffic_standing
				&& t == nrd1_first + 1 && has_xwalk_narrow
				&& RMGRoadside::Classify_Junction_Control(RMGRoadside::RoadTier::MINOR, RMGRoadside::RoadTier::MAJOR, false) == RMGRoadside::ControlKind::STOP_SIGN) {
				// Minor NS lane joining Major EW arterial: major arterial keeps free-flow priority, minor approach gets a STOP sign.
				if (minor_approach(j, RMGRoads::SOUTH) && Can_Stamp_Road_Tile(j, 1, 1, nrd1_first + 1)) {
					char const * q[4] = {};
					pick_minor_stop_quartet(q);
					cross_locs.push_back(j);
					Stamp_Road_Tile(j, 1, 1, pxnrw_first + 2);
					try_tokyo_stop(q[2], j + Cell(1, 0), Way::WEST, lev);
				} else if (minor_approach(j, RMGRoads::NORTH) && Can_Stamp_Road_Tile(j, 1, 1, nrd1_first + 1)) {
					char const * q[4] = {};
					pick_minor_stop_quartet(q);
					cross_locs.push_back(j);
					Stamp_Road_Tile(j, 1, 1, pxnrw_first + 3);
					try_tokyo_stop(q[0], j + Cell(-1, 0), Way::EAST, lev);
				}
			} else if (has_tky_stop && stop_signs_placed < max_stop_signs && (int)Standing.size() < max_tokyo_traffic_standing
				&& t == nrd1_first + 0 && has_xwalk_narrow
				&& RMGRoadside::Classify_Junction_Control(RMGRoadside::RoadTier::MINOR, RMGRoadside::RoadTier::MAJOR, false) == RMGRoadside::ControlKind::STOP_SIGN) {
				// Minor EW lane joining Major NS arterial: major arterial keeps free-flow priority, minor approach gets a STOP sign.
				if (minor_approach(j, RMGRoads::EAST) && Can_Stamp_Road_Tile(j, 1, 1, nrd1_first + 0)) {
					char const * q[4] = {};
					pick_minor_stop_quartet(q);
					cross_locs.push_back(j);
					Stamp_Road_Tile(j, 1, 1, pxnrw_first + 0);
					try_tokyo_stop(q[3], j + Cell(0, -1), Way::SOUTH, lev);
				} else if (minor_approach(j, RMGRoads::WEST) && Can_Stamp_Road_Tile(j, 1, 1, nrd1_first + 0)) {
					char const * q[4] = {};
					pick_minor_stop_quartet(q);
					cross_locs.push_back(j);
					Stamp_Road_Tile(j, 1, 1, pxnrw_first + 1);
					try_tokyo_stop(q[1], j + Cell(0, 1), Way::NORTH, lev);
				}
			}
		}
	}

	// Keep the landings open. The two masts stand one cell along the curb from the zebra.
	if (!has_ped) return;
	std::vector<Cell> ped_locs;
	int const max_tokyo_ped_crosswalks = std::clamp(ActiveMaxThings / 24, 12, 36);
	int tokyo_ped_crosswalks = 0;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr; cptr = Map.Iterate()) {
		Cell const p = cptr->CellID;
		if (!My_In_Radar(p) || cptr->SubTile || !Spot_At(p).IsRoad || !Is_By_House(p, 12)) continue;
		int const lanes = Spot_At(p).RoadWidth;
		if (lanes == 2 ? !has_xwalk_wide : (lanes != 1 || !has_xwalk_narrow || !has_tky_ped)) continue;
		int const base = lanes == 2 ? nrd2_first : nrd1_first;
		int const piece = int(cptr->ITType) - base;
		if (piece != 0 && piece != 1) continue;
		int const min_cross_gap = (use_tokyo && lanes == 2) ? 6 : 18;
		if (std::any_of(cross_locs.begin(), cross_locs.end(), [&](Cell const & o) { return Cells_Between(p, o) < min_cross_gap; })) continue;
		if (use_tokyo && std::any_of(ped_locs.begin(), ped_locs.end(), [&](Cell const & o) { return Cells_Between(p, o) < 14; })) continue;
		bool const ew = piece == 0;
		int const w = ew ? 1 : lanes;
		int const h = ew ? lanes : 1;
		Cell const along(ew ? 1 : 0, ew ? 0 : 1);
		Cell const across(ew ? 0 : 1, ew ? 1 : 0);
		bool straight = true;
		for (int d = -2; d <= 2 && straight; ++d) {
			Cell const c = p + Cell(along.X * d, along.Y * d);
			straight = Can_Stamp_Road_Tile(c, w, h, base + piece) && Map[c].Height == cptr->Height;
			if (straight && lanes == 2) straight = Map[c + across].Height == cptr->Height;
		}
		if (!straight) continue;
		auto landing = [&](Cell const & c) {
			return My_In_Radar(c) && Spot_At(c).IsFree && Is_Way(c) && Map[c].Height == cptr->Height
				&& !Map[c].Is_Tile_Cliff() && !Map[c].Ramp && !Map[c].Is_Tile_With_Water();
		};
		Cell const a = p - across;
		Cell const b = p + Cell(across.X * lanes, across.Y * lanes);
		if (!landing(a) || !landing(b)) continue;
		if (use_tokyo) {
			if (tokyo_ped_crosswalks >= max_tokyo_ped_crosswalks) continue;
		} else if (int(Standing.size()) + 2 > ActiveMaxThings) {
			continue;
		}
		auto pole_line = [&](int facing) {
			char const * name = use_tokyo ? tky_ped_name(facing) : TrafficSignal::PNW_Pedestrian_Pole(lanes, facing);
			return name ? Find_Line_By_Name(name) : -1;
		};
		int const first = pole_line(ew ? 3 : 0);
		int const second = pole_line(ew ? 1 : 2);
		if (first < 0 || second < 0) continue;
		for (int sign : {1, -1}) {
			Cell const offset(along.X * sign, along.Y * sign);
			Cell const left = a + offset;
			Cell const right = b - offset;
			if (!landing(left) || !landing(right) || !Is_Room(left, 1, 1, 1) || !Is_Room(right, 1, 1, 1)) continue;
			if (use_tokyo) {
				// Decoupled from stop-sign-exhausted ActiveMaxThings: stamp both TKYPED masts atomically.
				Type const & t1 = KnownTypes[first];
				Type const & t2 = KnownTypes[second];
				if (t1.Id == TERRAIN_NONE || t2.Id == TERRAIN_NONE || TerrainTypes[t1.Id] == NULL || TerrainTypes[t2.Id] == NULL) continue;
				new TerrainClass(TerrainTypes[t1.Id], left);
				new TerrainClass(TerrainTypes[t2.Id], right);
				Standing.push_back({left, first, true});
				Standing.push_back({right, second, true});
				Spot_At(left).IsFree = Spot_At(left).IsApproach = Spot_At(left).IsRailMargin = false;
				Spot_At(right).IsFree = Spot_At(right).IsApproach = Spot_At(right).IsRailMargin = false;
				Tallied.Signals += 2;
				tokyo_ped_crosswalks++;
				ped_locs.push_back(p);
			} else {
				Tallied.Signals += Put_Down(first, left, 1, true);
				Tallied.Signals += Put_Down(second, right, 1, true);
			}
			Spot_At(a).IsFree = Spot_At(b).IsFree = false;
			Stamp_Road_Tile(p, w, h, (lanes == 2 ? pxwlk_first : pxnrw_first) + 4 + piece);
			cross_locs.push_back(p);
			break;
		}
	}
}


// Ensures ground JR straight runs on Tokyo have sparse catenary (JPRC01..03 every 3-4 cells, NONE over crossings or elevated rail)
// and sidewalk-capable JPRC05/JPRC05B wayside signals spaced along block boundaries.
void Place_Tokyo_Rail_Roadside_Polish(void)
{
	if (!Is_Tokyo_Theater() || !Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		return;
	}
	TerrainType const cat_ew[3] = {
		TerrainTypeClass::From_Name("JPRC01"),
		TerrainTypeClass::From_Name("JPRC02"),
		TerrainTypeClass::From_Name("JPRC03"),
	};
	TerrainType const cat_ns[3] = {
		TerrainTypeClass::From_Name("JPRC01B"),
		TerrainTypeClass::From_Name("JPRC02B"),
		TerrainTypeClass::From_Name("JPRC03B"),
	};
	TerrainType const sig_ew = TerrainTypeClass::From_Name("JPRC05");
	TerrainType const sig_ns = TerrainTypeClass::From_Name("JPRC05B");

	auto is_ground_straight = [](Cell const & c, OverlayType want_ov) {
		if (!My_In_Radar(c) || !Map.In_Local_Radar(c)) return(false);
		CellClass const & g = Map[c];
		return(g.Overlay == want_ov && g.Land_Type() == LAND_RAILROAD
			&& !g.Is_Overlay_Rail_Bridge() && !g.Is_Overlay_Elevated_Rail());
	};
	auto near_road_crossing = [](Cell const & c) {
		for (int dy = -1; dy <= 1; ++dy) {
			for (int dx = -1; dx <= 1; ++dx) {
				Cell const nb = c + Cell(dx, dy);
				if (My_In_Radar(nb) && Spot_At(nb).IsRoad) return(true);
			}
		}
		return(false);
	};
	auto has_rail_overhead = [](Cell const & c) {
		if (!My_In_Radar(c)) return(false);
		TerrainClass const * t = Map[c].Cell_Terrain(false);
		if (t == NULL || t->Class == NULL) return(false);
		char const * n = t->Class->Name();
		return(_strnicmp(n, "JPRC01", 6) == 0 || _strnicmp(n, "JPRC02", 6) == 0
			|| _strnicmp(n, "JPRC03", 6) == 0 || _strnicmp(n, "JPRP10", 6) == 0);
	};
	auto has_wayside_signal_near = [](Cell const & c, int radius) {
		for (int dy = -radius; dy <= radius; ++dy) {
			for (int dx = -radius; dx <= radius; ++dx) {
				Cell const nb = c + Cell(dx, dy);
				if (!My_In_Radar(nb)) continue;
				TerrainClass const * t = Map[nb].Cell_Terrain(false);
				if (t != NULL && t->Class != NULL && _strnicmp(t->Class->Name(), "JPRC05", 6) == 0) {
					return(true);
				}
			}
		}
		return(false);
	};

	auto process_axis = [&](OverlayType want_ov, Cell const & step, Cell const & side_a, Cell const & side_b, TerrainType const cats[3], TerrainType sig_id) {
		Map.Reset_Iterator();
		for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			Cell const start = cptr->CellID;
			if (!is_ground_straight(start, want_ov) || is_ground_straight(start - step, want_ov)) {
				continue;
			}
			std::vector<Cell> run;
			for (Cell cur = start; is_ground_straight(cur, want_ov); cur = cur + step) {
				run.push_back(cur);
			}
			int const len = (int)run.size();
			if (len < 4) continue;

			// Sparse catenary every 4 straight cells where not already electrified by RMG_Lay_Rails.
			for (int i = 1; i + 1 < len; ++i) {
				Cell const at = run[(size_t)i];
				if (near_road_crossing(at) || Map[at].Cell_Terrain(false) != NULL) continue;
				bool has_nearby = false;
				for (int d = -3; d <= 3 && !has_nearby; ++d) {
					int const j = i + d;
					if (j >= 0 && j < len && has_rail_overhead(run[(size_t)j])) {
						has_nearby = true;
					}
				}
				if (has_nearby) continue;
				TerrainType tid = cats[(i / 4) % 3];
				if (tid == TERRAIN_NONE) tid = cats[0];
				if (tid != TERRAIN_NONE && TerrainTypes[tid] != NULL) {
					new TerrainClass(TerrainTypes[tid], at);
				}
			}

			// Sidewalk-capable JPRC05/JPRC05B wayside signals spaced along block boundaries (~9 cells apart).
			if (sig_id == TERRAIN_NONE || TerrainTypes[sig_id] == NULL) continue;
			for (int i = 3; i + 3 < len; i += 9) {
				Cell const tc = run[(size_t)i];
				if (near_road_crossing(tc) || has_wayside_signal_near(tc, 7)) continue;
				int const lev = Map[tc].Height;
				for (Cell const & side : { side_a, side_b }) {
					Cell const at = tc + side;
					if (!My_In_Radar(at) || !Map.In_Local_Radar(at) || RMG_Is_Tokyo_Crossing_Corner(at.X, at.Y)) continue;
					CellClass const & g = Map[at];
					Spot & spot = Spot_At(at);
					bool const surface_ok = g.Is_Tile_Clear() || Is_Urban_Sidewalk_Pavement(g);
					bool const occ_ok = (g.Cell_Occupier() == NULL) || (g.Cell_Building() == NULL && Is_Clearable_Non_Tiberium_Tree(g));
					if (!surface_ok || g.Height != lev || g.Ramp != RAMP_NONE || g.Overlay != OVERLAY_NONE
						|| spot.IsRoad || spot.Restricted || g.Land_Type() == LAND_RAILROAD || g.Is_Overlay_Elevated_Rail()
						|| g.Cell_Building() != NULL || !occ_ok
						|| g.IsUnderBridge || g.IsBridgeDeck || !Is_Way_Left(at, Single_Rock(), true, false)) {
						continue;
					}
					if (g.Cell_Occupier() != NULL) {
						Clear_Non_Tiberium_Trees(at);
					}
					new TerrainClass(TerrainTypes[sig_id], at);
					spot.IsFree = false;
					spot.IsApproach = false;
					spot.IsRailMargin = false;
					Tallied.Signals++;
					break;
				}
			}
		}
	};

	process_axis(OVERLAY_TRAIN_04, Cell(1, 0), Cell(0, -1), Cell(0, 1), cat_ew, sig_ew);
	process_axis(OVERLAY_TRAIN_03, Cell(0, 1), Cell(1, 0), Cell(-1, 0), cat_ns, sig_ns);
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
			return(!thing.Name.starts_with("TKQ") && !RMGRoadside::Is_Rail(thing.Kind) && !RMGRoadside::Is_Traffic_Kind(thing.Kind) && !RMGRoadside::Is_In_Rows(thing) && (thing.Places & places) != 0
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
				return(!thing.Name.starts_with("TKQ") && thing.Kind == lead.Kind && thing.Most == lead.Most && (thing.Places & here) != 0 && RMGRoadside::Is_Facing(thing.Faces, side, turn));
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
		if ((_strnicmp(thing.Name.c_str(), "TKY", 3) == 0 || _strnicmp(thing.Name.c_str(), "JPSB", 4) == 0) && !Is_Tokyo_Theater()) continue;
		if (_strnicmp(thing.Name.c_str(), "PNW", 3) == 0 && (Scen == nullptr || Scen->Theater != THEATER_PACIFICNW)) continue;
		Type type;
		type.Id = TerrainTypeClass::From_Name(thing.Name.c_str());
		if (type.Id == TERRAIN_NONE || thing.Name.starts_with("PNWSPX")) {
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
	Place_Tokyo_Rail_Roadside_Polish();
	Set_Pad_Perimeters();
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
