/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's farms: finds the ground for them beside the roads, lays their fields and tracks, puts their
// buildings up and leaves the things on them, by the rules of rmgfarm.h.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "overlay.hh"
#include "rmgcity.h"
#include "rmgfarm.h"
#include "rmgplace.h"
#include "rmgsymmetry.h"
#include "gamemode.h"
#include "session.h"
#include "terrain.h"
#include "terrtype.h"

#include "ramp.hh"

#include <algorithm>
#include <string>
#include <vector>


namespace {

using namespace RMGFarm;
using namespace RMGPlace;

int const START_REACH = 14;		// Cells kept free round a start,
int const TREE_REACH = 6;		// round a tree that makes Tiberium,
int const TIBERIUM_REACH = 4;	// round Tiberium,
int const CLIFF_REACH = 4;		// from the foot of a cliff,
int const WATER_REACH = 2;		// from water,
int const HOUSE_REACH = 5;		// from other buildings and from bridges,
int const NEAR_HOUSES = 2;		// or so few in a town, where no farm finds room otherwise,
int const EDGE_REACH = 3;		// and along the edge of the map.
int const COPY_GAP = 4;			// The free cells between a farm and its copy on a symmetric map.
int const FARM_ROOM = 45;		// Between two farms.
int const ROAD_REACH = 3;		// So far from its road a track may begin: the edge of a road is no open ground.
int const PLANS = 400;			// So many farms are drawn, and the best one is laid.
int const TRIES = 4;			// So often another one is taken where a building of the best would close a way.

// The first cell of a track, and the side it goes to.
struct Site
{
	Cell At;
	Way Out;
	bool IsAtRoad;
};

struct Laid
{
	Farm Is;
	int Height;
};

// The buildings and things of the theater in use, as its control file has them, and how many farms it wants.
Table Listed;
int PerMap = 0;

// Those of them the rules know, what this map has so far, and the cells that belong to its farms.
Table Known;
std::vector<Laid> Farms;
std::vector<unsigned char> IsOnFarm;

Random2Class Stream;

int Roll(int lo, int hi)
{
	return(Stream(lo, hi));
}


int Copies(void)
{
	return(RMGSymmetry::Copy_Count(Symmetry()));
}


bool Is_On_Grid(Cell const & cell)
{
	return(cell.X >= 0 && cell.Y >= 0 && cell.X < (int)MapCellStride && cell.Y < (int)MapCellStride);
}


bool Is_Set_There(int set)
{
	return(IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_PLOUGH_X + set] >= PIECES_OF_SET[set]);
}


// Plain ground without a slope that holds nothing.
bool Is_Bare_Ground(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	return(ground.Is_Tile_Clear() && ground.Ramp == RAMP_NONE && ground.Overlay == OVERLAY_NONE && ground.Smudge == SMUDGE_NONE
		&& ground.Cell_Occupier() == NULL && !ground.IsUnderBridge && !ground.IsBridgeDeck && MapRegionClass::CellData::Is_Not_Inviolate(cell)
		&& !RMG_Is_By_Planned_Rail(cell) && !RMG_Is_Tokyo_Park_Cell(cell.X, cell.Y));
}


void Close(std::vector<unsigned char> & open, Cell const & middle, int reach)
{
	for (int y = -reach; y <= reach; y++) {
		for (int x = -reach; x <= reach; x++) {
			Cell const cell = middle + Cell(x, y);
			if (Is_On_Grid(cell)) {
				open[Index(cell)] = 0;
			}
		}
	}
}


/*
 * The cells a farm may lie on, by their index. On a symmetric map every copy of a cell has to be as good and as high, or
 * none is, so what is planned on one side fits on all.
 */
std::vector<unsigned char> Find_Open_Ground(int house_reach)
{
	std::vector<unsigned char> open((size_t)MapCellStride * MapCellStride, 0);
	std::vector<std::pair<Cell, int>> closed;
	for (Cell const & start : Start_Cells()) {
		closed.push_back({start, START_REACH});
	}
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell)) {
			continue;
		}
		TerrainClass const * const tree = cptr->Cell_Terrain();
		if (tree != NULL && tree->Class->IsTiberiumSpawn) {
			closed.push_back({cell, TREE_REACH});
		}
		if (cptr->Tiberium_Type_Here() != TIBERIUM_NONE) {
			closed.push_back({cell, TIBERIUM_REACH});
		}
		if (cptr->Is_Tile_Cliff() || cptr->Is_Half_Cliff_Rock()) {
			closed.push_back({cell, CLIFF_REACH});
		}
		if (cptr->Is_Tile_With_Water()) {
			closed.push_back({cell, WATER_REACH});
		}
		if (cptr->IsUnderBridge || cptr->IsBridgeDeck || Overlay_Is_Any_Low_Bridge(cptr->Overlay)) {
			closed.push_back({cell, HOUSE_REACH});
		}
		bool is_inside = true;
		for (int side = 0; side < SIDES; side++) {
			Offset const step = Step((Way)side);
			is_inside = is_inside && Map.In_Local_Radar(cell + Cell(step.X * EDGE_REACH, step.Y * EDGE_REACH));
		}
		open[Index(cell)] = is_inside && Is_Bare_Ground(cell);
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const & building = *Buildings[i];
		for (Cell const * part = building.Class->Occupy_List(true); !building.IsInLimbo && *part != REFRESH_EOL; part++) {
			closed.push_back({building.Get_Cell() + *part, house_reach});
		}
	}
	for (std::pair<Cell, int> const & spot : closed) {
		Close(open, spot.first, spot.second);
	}
	if (Copies() == 1) {
		return(open);
	}

	std::vector<unsigned char> whole(open.size(), 0);
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!Is_On_Grid(cell) || open[Index(cell)] == 0) {
			continue;
		}
		bool is_whole = true;
		for (int copy = 1; copy < Copies() && is_whole; copy++) {
			Cell const other = Copy_Of(cell, 1, 1, copy);
			is_whole = Is_On_Grid(other) && open[Index(other)] != 0 && Map[other].Height == cptr->Height;
		}
		whole[Index(cell)] = is_whole;
	}
	return(whole);
}


bool Is_Track_Road(Cell const & cell)
{
	if (!My_In_Radar(cell)) {
		return(false);
	}
	CellClass const & ground = Map[cell];
	int const set = IsometricTileTypeClass::Further_Set(ground.ITType);
	return(ground.Land_Type() == LAND_ROAD && ground.Ramp == RAMP_NONE && !ground.IsUnderBridge && !ground.IsBridgeDeck && !Overlay_Is_Any_Low_Bridge(ground.Overlay)
		&& !RMG_Is_On_Airport(cell) && !HalfCliff::Is_Airport_Ground(set)
		&& set != HalfCliff::FURTHER_SEA_WALLS && set != HalfCliff::FURTHER_SEA_PATHS && set != HalfCliff::FURTHER_QUAYS && set != HalfCliff::FURTHER_WHARVES);
}


// The open cells beside a road as high as they are, with nothing but the road's own edge between.
std::vector<Site> Find_Sites(std::vector<unsigned char> const & open)
{
	std::vector<Site> sites;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!Is_On_Grid(cell) || open[Index(cell)] == 0 || !Is_Own_Half(cell)) {
			continue;
		}
		for (int side = 0; side < SIDES; side++) {
			Offset const step = Step((Way)side);
			for (int away = 1; away <= ROAD_REACH; away++) {
				Cell const next = cell + Cell(step.X * away, step.Y * away);
				if (!My_In_Radar(next) || Map[next].Height != cptr->Height || Map[next].Ramp != RAMP_NONE) {
					break;
				}
				if (Is_Track_Road(next)) {
					// A large town has hundreds of kerb cells but very few seven-cell tracks.
					Farm farm;
					farm.X = cell.X;
					farm.Y = cell.Y;
					farm.Out = Opposite((Way)side);
					farm.Yard = (Way)((side + 1) % SIDES);
					int const room = Track_Room(farm, [&](int x, int y) {
						Cell const at(x, y);
						return(Is_On_Grid(at) && open[Index(at)] != 0 && Map[at].Height == cptr->Height);
					});
					if (room >= SMALL.Track) sites.push_back({cell, farm.Out, away == 1});
					break;
				}
				if (!Is_Way(next)) {
					break;
				}
			}
		}
	}
	return(sites);
}


Box Turned_Box(Box const & box, int copy)
{
	Cell const at = Copy_Of(Cell(box.X, box.Y), box.Width, box.Height, copy);
	return(copy >= 2 ? Box{at.X, at.Y, box.Height, box.Width} : Box{at.X, at.Y, box.Width, box.Height});
}


// Does a farm keep clear of its own copies?
bool Is_Apart(Farm const & farm)
{
	for (int copy = 1; copy < Copies(); copy++) {
		for (Box const & box : farm.Boxes) {
			Box const turned = Turned_Box(box, copy);
			if (std::any_of(farm.Boxes.begin(), farm.Boxes.end(), [&turned](Box const & other) { return(Touches(turned, other, COPY_GAP)); })) {
				return(false);
			}
		}
	}
	return(true);
}


// Puts the buildings of a farm up on every side of the map. Without its barn it is no farm.
bool Build_Houses(Farm & farm)
{
	std::vector<House> stands;
	for (House const & house : farm.Houses) {
		std::vector<RMGHouse> twins;
		for (int copy = 0; copy < Copies(); copy++) {
			Box const box = Turned_Box(house.Area, copy);
			twins.push_back({BuildingTypeClass::From_Name(Known[Find_Twin(Known, house.Line, copy)].Name.c_str()), Cell(box.X, box.Y)});
		}
		if (RMG_Is_Way_Left_By(twins) && RMG_Raise_Houses(twins)) {
			stands.push_back(house);
		} else if (stands.empty()) {
			return(false);
		}
	}
	farm.Houses = stands;
	return(true);
}


// Keeps what comes later off a cell: no hill rises there, no tree grows and no road or creek passes.
void Guard_Cell(Cell const & cell)
{
	if (!My_In_Radar(cell)) {
		return;
	}
	MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cell);
	data.HillFlat = true;
	data.TilePlaced = true;
	data.Forested = true;
	data.ForestChance = 0.0;
	data.Inviolate = true;
	IsOnFarm[Index(cell)] = 1;
	RMG_Keep_Beach_Bare(cell);
}


void Lay_Farm(Farm const & farm)
{
	int const MARGIN = 2;
	for (int copy = 0; copy < Copies(); copy++) {
		for (RMGFarm::Ground const & tile : farm.Tiles) {
			RMGFarm::Ground const turned = Turned_Ground(tile, copy);
			int const first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_PLOUGH_X + turned.Set].FirstTile;
			Cell const cell = Copy_Of(Cell(tile.X, tile.Y), 1, 1, copy);
			Set_Tile(cell, first + turned.Piece - 1, turned.Part);
			Guard_Cell(cell);
		}
		for (Thing const & thing : farm.Things) {
			Guard_Cell(Copy_Of(Cell(thing.X, thing.Y), 1, 1, copy));
		}
		for (Box const & box : farm.Boxes) {
			for (int y = box.Y - MARGIN; y < box.Y + box.Height + MARGIN; y++) {
				for (int x = box.X - MARGIN; x < box.X + box.Width + MARGIN; x++) {
					Cell const cell = Copy_Of(Cell(x, y), 1, 1, copy);
					if (My_In_Radar(cell) && (Map[cell].Is_Tile_Clear() || box.Has(x, y))) {
						Guard_Cell(cell);
					}
				}
			}
		}
	}
}


// What fields the theater has the tiles and the things for.
std::vector<Crop> Find_Crops(void)
{
	auto has = [](Kind kind, unsigned sides) { return(Find_Line(Known, kind, sides, 0) >= 0); };
	std::vector<Crop> crops = {Crop::PLOUGH, Crop::STUBBLE, Crop::CABBAGE, Crop::FALLOW};
	if (Is_Set_There(SET_BOG)) {
		crops.push_back(Crop::BOG);
	}
	if (has(Kind::POLE, ALONG_X) && has(Kind::POLE, ALONG_Y)) {
		crops.push_back(Crop::HOPS);
	}
	if (has(Kind::APPLE, 0)) {
		crops.push_back(Crop::ORCHARD);
	}
	return(crops);
}

}


/*
 * Reads the farms of a theater from its control file: [Farms] says how many a map of ordinary size has, and has one
 * numbered line for each building and thing. A theater without that section has none.
 */
void RMG_Read_Farms(CCINIClass const & ini, char const * theater)
{
	int const MOST_PER_MAP = 3;
	Listed.clear();
	PerMap = 0;
	if (!ini.Is_Present("Farms")) {
		return;
	}
	PerMap = std::clamp(ini.Get_Int("Farms", "PerMap", 1), 0, MOST_PER_MAP);
	for (int number = 1; number <= LINES; number++) {
		std::string const text = ini.Get_String("Farms", std::to_string(number).c_str());
		Line line;
		if (Read_Line(text, line)) {
			Listed.push_back(line);
		} else if (!text.empty()) {
			DebugString("[FARM] ERROR %s: %d=%.60s is neither a building nor a thing of a farm, left out\n", theater, number, text.c_str());
		}
	}
	DebugString("[FARM] %s: %d for a map, %d buildings and things\n", theater, PerMap, (int)Listed.size());
}


bool RMG_Wants_Farms(void)
{
	return(Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT
		&& !Listed.empty() && PerMap > 0 && RandomMapGen.SeedData.Cities > 0);
}


// Forgets the last map's farms. They draw from a random stream of their own.
void RMG_Prepare_Farms(unsigned terrain_seed)
{
	Known.clear();
	Farms.clear();
	IsOnFarm.clear();
	Stream = Random2Class(terrain_seed ^ 0x4641524Du);
}


/*
 * Lays the farms beside the roads that lie by now, and puts their buildings up. Runs before the hills, for a farm stays
 * level, and before the map is judged. Where the theater lacks a set of tiles or the barn, there is none.
 */
void RMG_Lay_Farms(void)
{
	if (!RMG_Wants_Farms()) {
		return;
	}
	for (int set = 0; set < SET_BOG; set++) {
		if (!Is_Set_There(set)) {
			DebugString("[FARM] tile set %d is not whole: no farms\n", HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_PLOUGH_X + set].Set);
			return;
		}
	}
	for (Line line : Listed) {
		if (!Is_Building(line.Is)) {
			if (TerrainTypeClass::From_Name(line.Name.c_str()) != TERRAIN_NONE) {
				Known.push_back(line);
			}
			continue;
		}
		StructType const type = BuildingTypeClass::From_Name(line.Name.c_str());
		if (type != STRUCT_NONE) {
			line.Width = BuildingTypes[type]->Width();
			line.Height = BuildingTypes[type]->Height();
			Known.push_back(line);
		}
	}
	std::vector<int> const whole = Whole_Lines(Known, Copies());
	if (std::none_of(whole.begin(), whole.end(), [](int line) { return(Known[line].Is == Kind::BARN); })) {
		DebugString("[FARM] no barn for every side of the map: no farms\n");
		return;
	}
	std::vector<Crop> const crops = Find_Crops();
	bool const has_hedge = Find_Line(Known, Kind::HEDGE, ALONG_X, 0) >= 0 && Find_Line(Known, Kind::HEDGE, ALONG_Y, 0) >= 0;

	int reach = HOUSE_REACH;
	std::vector<unsigned char> open = Find_Open_Ground(reach);
	std::vector<Site> sites = Find_Sites(open);
	int const wanted = std::max(1, Farms_For_Map(std::max(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight), PerMap) / Copies());
	int const found = (int)sites.size();
	int small_farms = 0;
	IsOnFarm.assign(open.size(), 0);
	for (int number = 0; number < wanted; number++) {
		bool is_laid = false;
		for (int tries = 0; tries < TRIES && !is_laid && !sites.empty(); tries++) {
			Farm best;
			Site best_site = sites.front();
			int best_score = 0;
			// A small farm is only drawn where no other finds room.
			for (int plan = 0; plan < 2 * PLANS && (plan < PLANS || best_score == 0); plan++) {
				Measures const & least = plan < PLANS ? USUAL : SMALL;
				Site const site = sites[Roll(0, (int)sites.size() - 1)];
				int const height = Map[site.At].Height;
				Farm farm;
				farm.X = site.At.X;
				farm.Y = site.At.Y;
				farm.Out = site.Out;
				farm.Yard = (Way)(((int)site.Out + (Roll(0, 1) == 1 ? 1 : 3)) % SIDES);
				int const fields = Roll(least.Fields, MOST_FIELDS);
				bool const is_planned = Plan_Farm(farm, Known, whole, crops, fields, [&open, height](int x, int y) {
					Cell const cell(x, y);
					return(Is_On_Grid(cell) && open[Index(cell)] != 0 && Map[cell].Height == height);
				}, Roll, least);
				int const score = is_planned ? 2 * (int)farm.Fields.size() + (int)farm.Houses.size() : 0;
				if (score > best_score && Is_Apart(farm)) {
					best = farm;
					best_site = site;
					best_score = score;
				}
			}
			if (best_score == 0) {
				break;
			}
			if (!Build_Houses(best)) {
				std::erase_if(sites, [&best_site](Site const & site) { return(site.At == best_site.At); });
				continue;
			}
			int const height = Map[best_site.At].Height;
			Dress_Farm(best, best_site.IsAtRoad, has_hedge, [&open, height](int x, int y) {
				Cell const cell(x, y);
				return(Is_On_Grid(cell) && open[Index(cell)] != 0 && Map[cell].Height == height);
			}, Roll);
			Lay_Farm(best);
			Farms.push_back({best, height});
			is_laid = true;
			small_farms += best.Length < SHORTEST_TRACK || (int)best.Fields.size() < FEWEST_FIELDS ? 1 : 0;
			DebugString("[FARM] farm at %d,%d: %d fields, %d buildings, a track of %d cells\n", best.X, best.Y, (int)best.Fields.size(), (int)best.Houses.size(), best.Length);
			for (Box const & box : best.Boxes) {
				for (int copy = 0; copy < Copies(); copy++) {
					Box const turned = Turned_Box(box, copy);
					Close(open, Cell(turned.X + turned.Width / 2, turned.Y + turned.Height / 2), FARM_ROOM);
				}
			}
			std::erase_if(sites, [&open](Site const & site) { return(open[Index(site.At)] == 0); });
		}
		if (!is_laid && Farms.empty() && reach != NEAR_HOUSES) {
			reach = NEAR_HOUSES;
			open = Find_Open_Ground(reach);
			sites = Find_Sites(open);
			number--;
			continue;
		}
		if (!is_laid) {
			break;
		}
	}
	DebugString("[FARM] %d farms of %d wanted, %d of them small, %d places beside roads, %d cells from houses\n", (int)Farms.size(), wanted, small_farms, found, reach);
}


// Does this cell belong to a farm, or lie right beside it?
bool RMG_Is_On_Farm(Cell const & cell)
{
	return(!IsOnFarm.empty() && Is_On_Grid(cell) && IsOnFarm[Index(cell)] != 0);
}


/*
 * Leaves the fences and all else on the farms. Runs behind everything that grows, for a thing on a cell would stop those
 * passes there. What no longer finds its cell bare is left out, on every side of the map.
 */
void RMG_Finish_Farms(void)
{
	if (Farms.empty() || !Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		return;
	}
	int things = 0;
	int left_out = 0;
	for (Laid const & laid : Farms) {
		for (Thing const & thing : laid.Is.Things) {
			std::vector<std::pair<int, Cell>> stands;
			for (int copy = 0; copy < Copies(); copy++) {
				int const line = Find_Line(Known, thing.Is, Turned_Sides(thing.Sides, copy), thing.Pick);
				Cell const cell = Copy_Of(Cell(thing.X, thing.Y), 1, 1, copy);
				CellClass const & ground = Map[cell];
				bool const is_farm = ground.Is_Tile_Clear() || HalfCliff::Is_Farm_Ground(IsometricTileTypeClass::Further_Set(ground.ITType));
				if (line >= 0 && My_In_Radar(cell) && is_farm && ground.Height == laid.Height && ground.Ramp == RAMP_NONE && ground.Overlay == OVERLAY_NONE
					&& ground.Smudge == SMUDGE_NONE && ground.Cell_Occupier() == NULL && (thing.Is != Kind::APPLE || Is_Way_Left(cell, Single_Rock(), true))) {
					stands.push_back({line, cell});
				}
			}
			if ((int)stands.size() != Copies()) {
				left_out++;
				continue;
			}
			for (std::pair<int, Cell> const & stand : stands) {
				new TerrainClass(TerrainTypes[TerrainTypeClass::From_Name(Known[stand.first].Name.c_str())], stand.second);
			}
			things++;
		}
	}
	if (!Farms.empty()) {
		DebugString("[FARM] generated map: farms=%d things=%d left out=%d\n", (int)Farms.size(), things, left_out);
	}
}
