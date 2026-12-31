/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's small harbors: looks at the coasts, lays quays, wharves, floats, breakwaters and boats where the
// rules of rmgharbor.h find a place for them, and takes a harbor back that cannot be reached in the end.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "astar.h"
#include "building.h"
#include "builtype.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "isotype.h"
#include "overlay.hh"
#include "overtype.h"
#include "rmgharbor.h"
#include "rmgplace.h"
#include "rmgroadlay.h"
#include "rmgtravel.h"
#include "gamemode.h"
#include "session.h"
#include "smudge.hh"
#include "terrain.h"
#include "terrtype.h"

#include "ramp.hh"

#include <algorithm>
#include <climits>
#include <string>
#include <vector>


namespace {

using RMGHarbor::Board;
using RMGHarbor::Country;
using RMGHarbor::Harbor;
using RMGHarbor::Item;
using RMGHarbor::Land;
using RMGHarbor::Offset;
using RMGHarbor::Put;
using RMGHarbor::Report;
using RMGHarbor::Sort;

int const CHANCE = 70;			// How many of a hundred harbors are built, where the theater's file does not say.
int const PLACES_TRIED = 4;		// Places looked at before a quay is left without a road.

// The boats, sheds and things of the theater in use, and what its file says besides.
RMGHarbor::Table Listed;
int Chance = CHANCE;
std::string Cannery;
RMGHarbor::Style HarborStyle = RMGHarbor::Style::COASTAL;

// What was there before a harbor, on every side of the map, and what stands in it.
struct OldCell
{
	Cell At;
	int Tile;
	int SubTile;
	int Height;
};

struct Works
{
	std::vector<OldCell> Old;
	std::vector<Cell> Deck;
	std::vector<Cell> Boats;			// their upper corners
	std::vector<Cell> Houses;
};

std::vector<Works> Laid;

Random2Class Stream;

int Roll(int lo, int hi)
{
	return(Stream(lo, hi));
}


Cell Cell_At(Offset const & at)
{
	return(Cell(at.X, at.Y));
}


char const * Name_Of(Sort sort)
{
	return(sort == Sort::VILLAGE ? "village" : sort == Sort::CANNERY ? "cannery wharf" : "landing");
}


bool Are_Tiles_There(void)
{
	auto is_there = [](int further, int pieces) { return(IsometricTileTypeClass::FurtherSetCounts[further] >= pieces); };
	return(is_there(HalfCliff::FURTHER_QUAYS, HalfCliff::QUAY_COUNT) && is_there(HalfCliff::FURTHER_WHARVES, 16)
		&& is_there(HalfCliff::FURTHER_FLOATS, 6) && is_there(HalfCliff::FURTHER_BREAKWATERS, 10)
		&& is_there(HalfCliff::FURTHER_SEA_WALLS, HalfCliff::SEA_WALL_COUNT));
}


Land Land_Of(CellClass const & ground)
{
	switch (ground.Land_Type()) {
		case LAND_WATER: return(Land::WATER);
		case LAND_BEACH: return(Land::BEACH);
		case LAND_ROCK:
		case LAND_WALL: return(Land::CLOSED);
		default: return(Land::GROUND);
	}
}


/*
 * The tiles of the open water a deck may be built over. One with a rock in it counts where it is a single cell, for plain water
 * can take its place. A larger one would be cut in two.
 */
std::vector<bool> Find_Open_Water(void)
{
	std::vector<bool> open(WATER_COUNT, false);
	for (int i = 0; i < WATER_COUNT && IsometricTileTypeClass::WaterSet != ISOTILE_INVALID; i++) {
		IsometricTileTypeClass * const type = IsometricTileTypes[IsometricTileTypeClass::WaterSet + i];
		open[i] = type->Load_Tile_Image();
		for (int subtile = 0; subtile < type->Width * type->Height && type->Width * type->Height > 1; subtile++) {
			if (type->Is_Tile_Index_Valid(subtile, false) && type->Land_Type(subtile) != LAND_WATER) {
				open[i] = false;
			}
		}
	}
	return(open);
}


void Look_At_Cell(CellClass const & ground, RMGTravel::Travel const & travel, std::vector<bool> const & open_water, RMGHarbor::Ground & seen)
{
	Cell const cell = ground.CellID;
	seen.Level = (signed char)ground.Height;
	seen.Ramp = (unsigned char)ground.Ramp;
	seen.Front = (short)RMG_Waterfront_House(cell);
	seen.IsReached = travel.Is_Reached(cell);
	if (!Map.In_Local_Radar(cell) || ground.IsUnderBridge || ground.IsBridgeDeck || Overlay_Is_Any_Low_Bridge(ground.Overlay)
		|| ground.Cell_Occupier() != NULL || (ground.Overlay != OVERLAY_NONE && OverlayTypes[ground.Overlay]->IsWall)) {
		return;
	}
	seen.Is = Land_Of(ground);
	seen.IsRoad = RMGPlace::Is_Road(cell);
	int const water = (int)ground.ITType - (int)IsometricTileTypeClass::WaterSet;
	seen.IsOpenWater = water >= 0 && water < WATER_COUNT && open_water[water];

	int const further = IsometricTileTypeClass::Further_Set(ground.ITType);
	int const shore = (int)IsometricTileTypeClass::Plain_Twin(ground.ITType) - (int)IsometricTileTypeClass::ShorePieces;
	if (shore >= 0 && shore < SHORE_PIECES_COUNT) {
		WaterBodyType const body = MapRegionClass::Get_Cell_Data(cell).WaterBody;
		int const piece = further < 0 ? 0 : (int)ground.ITType - HalfCliff::FURTHER_SETS[further].FirstTile;
		seen.Shore = (signed char)shore;
		seen.SubTile = ground.SubTile;
		seen.IsWall = further == HalfCliff::FURTHER_SEA_WALLS;
		seen.IsEnd = seen.IsWall && piece >= HalfCliff::WALL_ENDS && piece < HalfCliff::SEA_WALL_STEPS;
		// No harbor on a footpath, at the mouth of a creek, on another harbor or by a river.
		seen.IsBarred = (further >= 0 && !seen.IsWall) || (body != WATER_BODY_LAKE && body != WATER_BODY_SEA);
	}

	LandType const land = ground.Land_Type();
	seen.IsFree = (land == LAND_CLEAR || land == LAND_ROUGH || land == LAND_BEACH) && ground.Ramp == RAMP_NONE && !seen.IsWall
		&& ground.Overlay == OVERLAY_NONE && ground.Smudge == SMUDGE_NONE && MapRegionClass::CellData::Is_Not_Inviolate(cell)
		&& !seen.IsRoad && !RMG_Is_Planned_Rail(cell);
	seen.IsBarred = seen.IsBarred || RMG_Is_By_Planned_Rail(cell);
}


void Look_At_Map(Country & country, RMGTravel::Travel const & travel)
{
	int left = INT_MAX;
	int top = INT_MAX;
	int right = INT_MIN;
	int bottom = INT_MIN;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (My_In_Radar(cptr->CellID)) {
			left = std::min(left, (int)cptr->CellID.X);
			top = std::min(top, (int)cptr->CellID.Y);
			right = std::max(right, (int)cptr->CellID.X);
			bottom = std::max(bottom, (int)cptr->CellID.Y);
		}
	}
	if (left > right) {
		return;
	}
	std::vector<bool> const open_water = Find_Open_Water();
	country.Area = Board(left, top, right - left + 1, bottom - top + 1);
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (My_In_Radar(cptr->CellID)) {
			Look_At_Cell(*cptr, travel, open_water, country.Area.Cells[country.Area.Index(cptr->CellID.X, cptr->CellID.Y)]);
		}
	}
}


// Reads the sizes of the listed types from the rules, and leaves those at 0 that the rules do not know.
void Measure_Types(void)
{
	for (Item & item : Listed) {
		StructType const house = BuildingTypeClass::From_Name(item.Name.c_str());
		TerrainType const boat = house == STRUCT_NONE ? TerrainTypeClass::From_Name(item.Name.c_str()) : TERRAIN_NONE;
		item.Width = 0;
		item.Height = 0;
		if (house != STRUCT_NONE) {
			item.Width = BuildingTypes[house]->Width();
			item.Height = BuildingTypes[house]->Height();
		} else if (boat != TERRAIN_NONE) {
			item.Width = BuildingTypeClass::SizeWidth[TerrainTypes[boat]->Foundation];
			item.Height = BuildingTypeClass::SizeHeight[TerrainTypes[boat]->Foundation];
		}
	}
}


bool Set_Down(Item const & item, Cell const & at, Works & works)
{
	StructType const type = BuildingTypeClass::From_Name(item.Name.c_str());
	if (type == STRUCT_NONE) {
		new TerrainClass(TerrainTypes[TerrainTypeClass::From_Name(item.Name.c_str())], at);
		if (Map[at].Cell_Terrain() == NULL) {
			return(false);
		}
		works.Boats.push_back(at);
		return(true);
	}
	HouseClass * const neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (neutral == NULL) {
		return(false);
	}
	BuildingClass * const house = new BuildingClass(BuildingTypes[type], neutral);
	if (!house->Unlimbo(Coord(at, 0))) {
		delete house;
		return(false);
	}
	house->Strength = house->Class->MaxStrength;
	house->Mark(MARK_CHANGE);
	works.Houses.push_back(at);
	return(true);
}


void Lay_Cell(Cell const & cell, int tile, int subtile, int height)
{
	Map[cell].Height = (char)height;
	RMGPlace::Set_Tile(cell, tile, subtile);
}


void Take_Back(Works const & works)
{
	for (Cell const & cell : works.Boats) {
		delete Map[cell].Cell_Terrain();
	}
	for (Cell const & cell : works.Houses) {
		BuildingClass * const house = Map[cell].Cell_Building();
		if (house != NULL) {
			house->Limbo();
			delete house;
		}
	}
	for (size_t i = works.Old.size(); i > 0; i--) {
		OldCell const & old = works.Old[i - 1];
		Lay_Cell(old.At, old.Tile, old.SubTile, old.Height);
	}
}


// Lays a harbor on every side of the map. False where a tile is not what the rules take it for, or something does not stand.
bool Lay(std::vector<Harbor> const & harbors, Works & works)
{
	for (Harbor const & harbor : harbors) {
		for (Put const & put : harbor.Puts) {
			Cell const cell(put.X, put.Y);
			works.Old.push_back({cell, (int)Map[cell].ITType, (int)Map[cell].SubTile, (int)Map[cell].Height});
			if (put.Set == RMGHarbor::PLAIN_WATER) {
				IsometricTileTypeClass const & water = *IsometricTileTypes[IsometricTileTypeClass::WaterSet];
				Lay_Cell(cell, IsometricTileTypeClass::WaterSet, (cell.Y % water.Height) * water.Width + cell.X % water.Width, put.Is.Level);
				continue;
			}
			bool const is_plain = put.Set == RMGHarbor::PLAIN_SHORE;
			int const first = is_plain ? (int)IsometricTileTypeClass::ShorePieces : HalfCliff::FURTHER_SETS[put.Set].FirstTile;
			Lay_Cell(cell, first + put.Piece, put.SubTile, put.Is.Level);
			if (!is_plain && put.Set != HalfCliff::FURTHER_SEA_WALLS && (Land_Of(Map[cell]) != put.Is.Is || (int)Map[cell].Ramp != (int)put.Is.Ramp)) {
				DebugString("[HARBOR] ERROR tile %d is not what the harbors need, its cell %d has land %d and slope %d\n", first + put.Piece, put.SubTile,
					(int)Map[cell].Land_Type(), (int)Map[cell].Ramp);
				return(false);
			}
			if (put.Set == HalfCliff::FURTHER_WHARVES && put.Is.Is == Land::GROUND) {
				works.Deck.push_back(cell);
			}
		}
	}
	for (Harbor const & harbor : harbors) {
		for (RMGHarbor::Object const & object : harbor.Objects) {
			if (!Set_Down(Listed[object.Line], Cell(object.X, object.Y), works)) {
				DebugString("[HARBOR] %s does not stand at %d,%d\n", Listed[object.Line].Name.c_str(), object.X, object.Y);
				return(false);
			}
		}
	}
	return(true);
}


/*
 * Lays a road from the first quay to the roads there are; the road planner mirrors it on every copy of the harbor. False where
 * a quay stays without one. A harbor on a sea wall has the road on the wall, and one without a quay needs none.
 */
bool Connect_Quay(Harbor const & harbor, Board const & before, Works & works)
{
	if (before.At(harbor.At.X, harbor.At.Y).IsWall) return(true);
	if (std::none_of(harbor.Puts.begin(), harbor.Puts.end(), [](Put const & put) { return(put.Set == HalfCliff::FURTHER_QUAYS); })) return(true);
	RMGRoads::Order order;
	order.Is = RMGRoads::Kind::NARROW;
	order.Least = 1;
	order.Most = RMGHarbor::ROAD_TO_QUAY;
	order.AlongCliffs = true;
	Offset const out = harbor.At.Out();
	for (Put const & put : harbor.Puts) {
		if (put.Set != HalfCliff::FURTHER_QUAYS || put.Is.Is != Land::GROUND || put.Is.Ramp != 0) continue;
		if ((put.X - harbor.At.X) * out.X + (put.Y - harbor.At.Y) * out.Y != 0) continue;
		if (Map[Cell(put.X, put.Y)].Cell_Occupier() != nullptr) continue;
		Cell const first(put.X - out.X, put.Y - out.Y);
		auto const & rear = before.At(first.X, first.Y);
		if (rear.Level != put.Is.Level || rear.Ramp != 0) continue;
		if (rear.IsRoad && rear.IsReached && Map[first].Is_Tile_Narrow_Road()) return(true);
		if (rear.IsFree) RMGRoads::Add_Open(order.From, first, (int)harbor.At.Side(0, -1));
	}
	if (order.From.empty()) return(false);

	int const reach = order.Most;
	std::vector<Cell> roads;
	for (auto const & gate : order.From) {
		for (Cell const & road : RMGRoads::Roads_In(Rect(gate.X - reach, gate.Y - reach, 2 * reach + 1, 2 * reach + 1))) {
			auto const & ground = before.At(road.X, road.Y);
			if (ground.IsRoad && ground.IsReached && Map[road].Is_Tile_Narrow_Road()
				&& std::find(roads.begin(), roads.end(), road) == roads.end()) roads.push_back(road);
		}
	}
	RMGRoads::Add_Joints(order.To, order.Is, roads);
	RMGRoads::Add_Beside_Roads(order.To, order.Is, roads);
	RMGRoads::Plan plan;
	if (order.To.empty() || !RMGRoads::Plan_Road(order, plan)) return(false);
	std::vector<Cell> const cells = RMGRoads::Cells_Of(plan);
	for (Cell const & cell : cells) {
		auto const & ground = before.At(cell.X, cell.Y);
		if (!ground.IsFree && !ground.IsRoad) return(false);
	}
	for (Cell const & cell : cells) {
		works.Old.push_back({cell, (int)Map[cell].ITType, (int)Map[cell].SubTile, (int)Map[cell].Height});
	}
	return(!RMGRoads::Lay_Road(plan).empty());
}


// Keeps hills, woods, creeks and what lies on beaches off a harbor and off the ways to it.
void Guard(Harbor const & harbor, Sort sort)
{
	auto guard = [](Cell const & cell) {
		if (My_In_Radar(cell)) {
			MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cell);
			data.HillFlat = true;
			data.Forested = true;
			data.Inviolate = true;
		}
	};
	for (Offset const & at : harbor.Bare) {
		guard(Cell_At(at));
		if (sort == Sort::LANDING) {
			RMG_Keep_Beach_Bare(Cell_At(at));
		} else {
			RMG_Clear_Beach(Cell_At(at));
		}
	}
	for (Offset const & at : harbor.Open) {
		guard(Cell_At(at));
		RMG_Keep_Beach_Bare(Cell_At(at));
	}
	for (Put const & put : harbor.Puts) {
		RMG_Clear_Beach(Cell(put.X, put.Y));
	}
}


std::string Contents_Of(Harbor const & harbor)
{
	std::string names;
	for (RMGHarbor::Object const & object : harbor.Objects) {
		names += " " + Listed[object.Line].Name;
	}
	return(names);
}

}


/*
 * Reads what lies in the harbors from a theater's control file: [Harbors], the chance of a harbor, the kind of the canneries
 * in [Town], and one numbered line for each boat, shed or thing. A theater without that section has no harbors.
 */
void RMG_Read_Harbors(CCINIClass const & ini, char const * theater)
{
	Listed.clear();
	HarborStyle = RMGHarbor::Style::COASTAL;
	if (!ini.Is_Present("Harbors")) {
		return;
	}
	Chance = std::clamp(ini.Get_Int("Harbors", "Chance", CHANCE), 0, 100);
	Cannery = ini.Get_String("Harbors", "Cannery");
	HarborStyle = RMGHarbor::Parse_Style(ini.Get_String("Harbors", "Style"));
	for (int line = 1; line <= RMGHarbor::LINES; line++) {
		std::string const text = ini.Get_String("Harbors", std::to_string(line).c_str());
		Item item;
		if (RMGHarbor::Read_Item(text, item)) {
			Listed.push_back(item);
		} else if (!text.empty()) {
			DebugString("[HARBOR] ERROR %s: %d=%.60s is nothing for a harbor, left out\n", theater, line, text.c_str());
		}
	}
	DebugString("[HARBOR] %s: %d boats, sheds and things (style=%d)\n", theater, (int)Listed.size(), (int)HarborStyle);
}


/*
 * Lays the small harbors. Runs after the ways, whose sea walls a quay can take the place of, and before creeks, hills, beaches
 * and woods, which keep off them. It draws from a random stream of its own: a theater without harbors gives the maps it gave
 * before.
 */
void RMG_Lay_Harbors(unsigned terrain_seed)
{
	Laid.clear();
	if (!Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT
		|| Listed.empty() || Chance <= 0 || RandomMapGen.SeedData.Cities <= 0 || !Are_Tiles_There()) {
		return;
	}
	Stream = Random2Class(terrain_seed ^ 0x48415242u);
	Measure_Types();

	Country country;
	country.Mode = RMGPlace::Symmetry();
	country.Sum = RMGPlace::Symmetry_Sum();
	for (Cell const & start : RMGPlace::Start_Cells()) {
		country.Starts.push_back({start.X, start.Y});
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		if (!Buildings[i]->IsInLimbo) {
			Cell const cell = Buildings[i]->Get_Cell();
			country.Settled.push_back({cell.X, cell.Y});
		}
	}
	std::vector<RMGWaterHouse> const houses = RMG_Water_Houses();
	for (int i = 0; i < (int)houses.size(); i++) {
		if (houses[i].Kind == Cannery) {
			country.Canneries.push_back({{houses[i].At.X, houses[i].At.Y}, i});
		}
	}
	RMGTravel::Travel travel;
	travel.Measure();

	int const wanted = RMGHarbor::Most_Harbors(Map_Cell_Count(), RMGSymmetry::Copy_Count(country.Mode));
	std::vector<Sort> sorts = {Sort::VILLAGE, Sort::CANNERY, Sort::LANDING};
	if (Roll(0, 1) == 0) {
		std::swap(sorts[0], sorts[1]);
	}
	for (int count = 0; count < wanted; count++) {
		if (Roll(1, 100) > Chance) {
			continue;
		}
		Look_At_Map(country, travel);
		bool is_laid = false;
		for (size_t i = 0; i < sorts.size() && !is_laid; i++) {
			Sort const sort = sorts[i];
			std::vector<Harbor> harbors;
			Works works;
			country.Refused.clear();
			for (int place = 0; place < PLACES_TRIED; place++) {
				Report report;
				harbors = RMGHarbor::Find_Harbor(country, Listed, sort, report, Roll, HarborStyle);
				if (harbors.empty()) {
					DebugString("[HARBOR] no place for a %s: %d looked at, %d tried, %d too poor\n", Name_Of(sort), report.Sites, report.Tried, report.Poor);
					break;
				}
				if (!Lay(harbors, works)) {
					Take_Back(works);
					return;
				}
				if (Connect_Quay(harbors.front(), country.Area, works)) {
					break;
				}
				DebugString("[HARBOR] no road reaches the quay at %d,%d\n", harbors.front().At.X, harbors.front().At.Y);
				country.Refused.push_back({harbors.front().At.X, harbors.front().At.Y});
				Take_Back(works);
				works = Works();
				harbors.clear();
			}
			if (harbors.empty()) {
				continue;
			}
			for (Harbor const & harbor : harbors) {
				Guard(harbor, sort);
				country.Taken.push_back({harbor.At.X, harbor.At.Y});
				DebugString("[HARBOR] %s at %d,%d, water to side %d, %d cells:%s\n", Name_Of(sort), harbor.At.X, harbor.At.Y, (int)harbor.At.Water,
					(int)harbor.Puts.size(), Contents_Of(harbor).c_str());
			}
			Laid.push_back(works);
			is_laid = true;
			std::rotate(sorts.begin() + i, sorts.begin() + i + 1, sorts.end());		// The next one is of another sort, if it can be.
		}
	}
	DebugString("[HARBOR] generated map: %d of %d harbors on each side\n", (int)Laid.size(), wanted);
}


/*
 * Takes a harbor back, on every side of the map, whose deck the players cannot reach any more once everything else stands.
 * Runs before the last look for bare places.
 */
void RMG_Finish_Harbors(void)
{
	if (Laid.empty() || !Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		Laid.clear();
		return;
	}
	RMGTravel::Travel travel;
	travel.Measure();
	for (Works const & works : Laid) {
		int const lost = (int)std::count_if(works.Deck.begin(), works.Deck.end(), [&travel](Cell const & cell) {
			return(Map[cell].Cell_Occupier() == NULL && !travel.Is_Reached(cell));
		});
		if (lost > 0) {
			Take_Back(works);
			DebugString("[HARBOR] one is taken back, %d cells of its deck cannot be reached\n", lost);
		}
	}
	Laid.clear();
}
