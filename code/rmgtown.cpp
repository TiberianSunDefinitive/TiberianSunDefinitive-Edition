/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's small towns, and its buildings that stand alone by the water, in the woods, by a road or
// over a cliff: finds the ground for them, lays the streets and puts the houses up, by the rules of rmgtown.h.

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
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "isotype.h"
#include "overlay.hh"
#include "rmgcoast.h"
#include "rmgplace.h"
#include "rmgroadlay.h"
#include "rmgsymmetry.h"
#include "rmgtown.h"
#include "terrain.h"
#include "terrtype.h"

#include "ramp.hh"

#include <algorithm>
#include <initializer_list>
#include <string>
#include <vector>


namespace {

using namespace RMGPlace;
using namespace RMGTown;

int const START_REACH = 14;		// Cells kept free round a start,
int const FIELD_REACH = 4;		// round Tiberium,
int const EDGE_REACH = 3;		// along the edge of the map,
int const COPY_REACH = 5;		// and where a symmetric map meets its copy.
int const HOUSE_REACH = 9;		// Cells between a new building and those of others,
int const ROAD_HOUSE_REACH = 5;		// fewer for one beside a road,
int const BRIDGE_REACH = 5;		// and between it and a bridge.
int const TOWN_ROOM = 45;		// Between the middles of two towns.
int const TOWN_REACH = 24;		// Another settlement keeps so far from the middle of a town.
int const PLANS = 800;			// So many towns are drawn, and the best one is built.
int const COAST_REACH = 18;
int const ROAD_REACH = 35;		// So far from its end a main street looks for a dirt road,
int const DETOUR = 12;			// and goes so many cells more than the straight way.
int const WAY_MARGIN = 5;		// Ground looked at round a planned house.
int const LEVELS_OF_CLIFF = 4;

// A place for a building that stands alone.
struct Site
{
	int Line;
	Cell At;
	int Score;
};

// The buildings of the theater in use, as its control file has them, and the lines that this map can have.
Table Listed;
std::vector<int> Whole;

// What this map has so far: the towns with their middles, the ground of theirs that waits for the things beside the
// streets, and the buildings in the woods and by the water.
int LastSettlement = -1;
std::vector<Cell> Middles;
std::vector<Layout> Laid;
std::vector<Cell> Gardens;
std::vector<Site> InWoods;
std::vector<House> ByWater;
std::vector<Cell> Sawmills;

struct Tally
{
	int Houses = 0;
	int Streets = 0;			// cells of them
	int Alone = 0;
	int Refused = 0;			// would have closed a way
} Tallied;

Random2Class Stream;

int Roll(int lo, int hi)
{
	return(Stream(lo, hi));
}


bool Is_On_Grid(Cell const & cell)
{
	return(cell.X >= 0 && cell.Y >= 0 && cell.X < (int)MapCellStride && cell.Y < (int)MapCellStride);
}


bool Is_Beside_Cliff(Cell const & cell)
{
	for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
		Cell const beside = Adjacent_Cell(cell, (FacingType)dir);
		if (My_In_Radar(beside) && Map[beside].Is_Tile_Cliff()) {
			return(true);
		}
	}
	return(false);
}


// Plain, level ground that holds nothing. The bed of a dry river is none.
bool Is_Bare_Ground(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	return(ground.Is_Tile_Clear() && Map.In_Local_Radar(cell) && ground.Ramp == RAMP_NONE && ground.Overlay == OVERLAY_NONE
		&& ground.Cell_Occupier() == NULL && !ground.IsUnderBridge && !ground.IsBridgeDeck);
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
 * Could a building stand on this cell, and on a symmetric map on every copy of it? They have to lie equally high and
 * apart. The rock of a cliff hangs over the cells beside it, so none of them will do.
 */
bool Is_Free_On_All_Sides(Cell const & cell)
{
	Places const places = Find_Places(cell, 1, 1);
	if (places.Count != RMGSymmetry::Copy_Count(Symmetry()) || !Are_Places_Apart(places, COPY_REACH, COPY_REACH)) {
		return(false);
	}
	return(std::all_of(places.At, places.At + places.Count, [&](Cell const & place) {
		return(My_In_Radar(place) && Is_Bare_Ground(place) && MapRegionClass::CellData::Is_Not_Inviolate(place)
			&& !RMG_Is_By_Planned_Rail(place) && Map[place].Height == Map[cell].Height && !Is_Beside_Cliff(place));
	}));
}


/*
 * The cells a building may stand on, by their index: bare ground on this side of a symmetric map, away from the starts,
 * from Tiberium, from bridges and from the edge, and so many cells from the buildings that stand already.
 */
std::vector<unsigned char> Find_Open_Ground(int house_reach)
{
	std::vector<unsigned char> open((size_t)MapCellStride * MapCellStride, 0);
	std::vector<Cell> const starts = Start_Cells();
	std::vector<Cell> fields;
	std::vector<Cell> bridges;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell)) {
			continue;
		}
		if (cptr->Tiberium_Type_Here() != TIBERIUM_NONE) {
			fields.push_back(cell);
		}
		if (cptr->IsUnderBridge || cptr->IsBridgeDeck || Overlay_Is_Any_Low_Bridge(cptr->Overlay)) {
			bridges.push_back(cell);
		}
		bool is_inside = true;
		for (int side = 0; side < RMGRoadside::SIDES; side++) {
			Offset const step = Step((Way)side);
			is_inside = is_inside && Map.In_Local_Radar(cell + Cell(step.X * EDGE_REACH, step.Y * EDGE_REACH));
		}
		open[Index(cell)] = is_inside && Is_Own_Half(cell) && Is_Free_On_All_Sides(cell) && Nearest(cell, starts) > START_REACH;
	}
	for (Cell const & field : fields) {
		Close(open, field, FIELD_REACH);
	}
	for (Cell const & bridge : bridges) {
		Close(open, bridge, BRIDGE_REACH);
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const & building = *Buildings[i];
		for (Cell const * part = building.Class->Occupy_List(true); !building.IsInLimbo && *part != REFRESH_EOL; part++) {
			Close(open, building.Get_Cell() + *part, house_reach);
		}
	}
	return(open);
}


bool Is_Still_Water(Cell const & cell)
{
	if (!My_In_Radar(cell)) {
		return(false);
	}
	WaterBodyType const body = MapRegionClass::Get_Cell_Data(cell).WaterBody;
	return(Map[cell].Is_Tile_With_Water() && (body == WATER_BODY_LAKE || body == WATER_BODY_SEA));
}


// Does something to a cell and, on a symmetric map, to its copies.
template<class Work>
void On_Every_Copy(Cell const & cell, Work && work)
{
	Places const places = Find_Places(cell, 1, 1);
	for (int i = 0; i < places.Count; i++) {
		if (My_In_Radar(places.At[i])) {
			work(places.At[i]);
		}
	}
}


// A building and, on a symmetric map, its twins on the other sides, each with its place.
std::vector<House> Twins_Of(int line, Cell const & at)
{
	std::vector<House> twins;
	for (int copy = 0; copy < RMGSymmetry::Copy_Count(Symmetry()); copy++) {
		RMGSymmetry::Point const point = RMGSymmetry::Transform_Footprint({at.X, at.Y}, Listed[line].Width, Listed[line].Height, Symmetry_Sum(), Symmetry(), copy);
		twins.push_back({Find_Twin(Listed, line, copy), point.X, point.Y});
	}
	return(twins);
}


/*
 * Puts a building up, and on a symmetric map its twins on the other sides. Nothing is built where one of them would close
 * a way or finds no room.
 */
bool Put_Up(int line, Cell const & at)
{
	std::vector<RMGHouse> houses;
	for (House const & twin : Twins_Of(line, at)) {
		houses.push_back({BuildingTypeClass::From_Name(Listed[twin.Line].Name.c_str()), Cell(twin.X, twin.Y)});
	}
	if (!RMG_Is_Way_Left_By(houses)) {
		Tallied.Refused++;
		return(false);
	}
	return(RMG_Raise_Houses(houses));
}


// Takes the houses out of a plan that would close a way, with those before them in place.
void Leave_Ways(Town & town)
{
	std::vector<House> kept;
	std::vector<Rect> boxes;
	for (House const & house : town.Houses) {
		Rect const own(house.X, house.Y, Listed[house.Line].Width, Listed[house.Line].Height);
		int const width = own.Width + 2 * WAY_MARGIN;
		int const height = own.Height + 2 * WAY_MARGIN;
		RMGCoast::WayWindow window(width, height);
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++) {
				Point2D const spot(own.X + x - WAY_MARGIN, own.Y + y - WAY_MARGIN);
				if (own.Is_Point_Within(spot)) {
					window.Set_Closing(x, y);
				} else if (Is_Way(Cell(spot.X, spot.Y)) && std::none_of(boxes.begin(), boxes.end(), [&](Rect const & box) { return(box.Is_Point_Within(spot)); })) {
					window.Set_Open(x, y);
				}
			}
		}
		if (window.Is_Way_Left()) {
			kept.push_back(house);
			boxes.push_back(own);
		}
	}
	town.Houses = kept;
}


// Lays the streets of a town, on a symmetric map on every side of it.
void Lay_Streets(Layout const & layout)
{
	RMGRoads::Plan mains;
	RMGRoads::Plan sides;
	mains.Is = RMGRoads::Kind::WIDE;
	sides.Is = RMGRoads::Kind::NARROW;
	for (Paving const & piece : Pave(layout)) {
		(piece.IsMain ? mains : sides).Pieces.push_back({piece.X, piece.Y, RMGRoads::Piece_For(piece.Open)});
	}
	RMGRoads::Lay_Road(mains);
	RMGRoads::Lay_Road(sides);
}


// Leads the main street of a town on to the dirt roads near it, each end to those that lie nearer to it than to the other.
void Join_Dirt_Roads(Layout const & layout)
{
	int const NEXT_TO = 3;		// An end so near to a road is joined to it as it is.

	auto cells_between = [](Cell const & a, Cell const & b) { return(abs(a.X - b.X) + abs(a.Y - b.Y)); };
	std::vector<Cell> ends;
	for (Paving const & piece : Pave(layout)) {
		if (piece.IsMain && (piece.Open & (piece.Open - 1)) == 0) {
			ends.push_back(Cell(piece.X, piece.Y));
		}
	}
	for (Cell const & end : ends) {
		std::vector<Cell> roads;
		int nearest = ROAD_REACH;
		for (Cell const & cell : RMGRoads::Roads_In(Rect(end.X - ROAD_REACH, end.Y - ROAD_REACH, 2 * ROAD_REACH, 2 * ROAD_REACH))) {
			int const away = cells_between(cell, end);
			if (away <= ROAD_REACH && Map[cell].Is_Tile_Dirt_Road()
				&& std::all_of(ends.begin(), ends.end(), [&](Cell const & other) { return(away <= cells_between(cell, other)); })) {
				roads.push_back(cell);
				nearest = std::min(nearest, away);
			}
		}
		if (roads.empty() || nearest <= NEXT_TO) {
			continue;
		}
		RMGRoads::Order order;
		order.Is = RMGRoads::Kind::WIDE;
		order.Most = nearest + DETOUR;
		RMGRoads::Add_Joints(order.From, order.Is, {end});
		RMGRoads::Add_Beside_Roads(order.To, order.Is, roads);
		RMGRoads::Plan plan;
		if (!order.From.empty() && !order.To.empty() && RMGRoads::Plan_Road(order, plan)) {
			RMGRoads::Lay_Road(plan);
			DebugString("[TOWN] road of %d cells from the main street to %d,%d\n", plan.Length, plan.Pieces.back().X, plan.Pieces.back().Y);
		}
	}
}


/*
 * Keeps what comes later away from a town: no hill under it, no dirt road of another settlement through it, and nothing
 * between its houses until its gardens are given free. No tree grows in them.
 */
void Guard_Town(Town const & town)
{
	int const REACH = 2;
	auto guard = [](int x, int y, int width, int height) {
		for (int row = y - REACH; row < y + height + REACH; row++) {
			for (int col = x - REACH; col < x + width + REACH; col++) {
				On_Every_Copy(Cell(col, row), [](Cell const & cell) {
					MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cell);
					data.HillFlat = true;
					data.TilePlaced = true;
					data.Forested = true;
					if (!data.Inviolate && Map[cell].Is_Tile_Clear() && Map[cell].Cell_Occupier() == NULL) {
						Gardens.push_back(cell);
					}
					data.Inviolate = true;
				});
			}
		}
	};
	for (Street const & street : town.Streets.Streets) {
		guard(street.X, street.Y, street.Size_X(), street.Size_Y());
	}
	for (House const & house : town.Houses) {
		guard(house.X, house.Y, Listed[house.Line].Width, Listed[house.Line].Height);
	}
}


bool Is_Road(Cell const & cell)
{
	return(My_In_Radar(cell) && Map[cell].Land_Type() == LAND_ROAD && !Map[cell].IsUnderBridge && !Map[cell].IsBridgeDeck);
}


/*
 * How good a place this is for a building that stands alone, 0 where it does not belong. The ground under it is known to
 * be open and level.
 */
int Score_Of(Building const & building, unsigned place, Cell const & at, std::vector<unsigned char> const & open)
{
	int const level = Map[at].Height;
	int const middle_x = at.X + (building.Width - 1) / 2;
	int const middle_y = at.Y + (building.Height - 1) / 2;
	auto is_level = [&](int x, int y) { return(Is_Way(Cell(x, y)) && Map[Cell(x, y)].Height == level && Map[Cell(x, y)].Ramp == RAMP_NONE); };
	int const to_town = Middles.empty() ? 100 : Nearest(at, Middles);

	switch (place) {
		case SHORE: {
			auto is_shore = [&](int x, int y) { return(Is_Still_Water(Cell(x, y)) && Map[Cell(x, y)].Is_Tile_Shore() && Map[Cell(x, y)].Height == level); };
			std::vector<int> const ahead = Look_Ahead(at.X, at.Y, building.Width, building.Height, building.Front, 2, is_shore, is_level);
			if (!Is_Before(ahead, 1, 2)) {
				return(0);
			}
			auto is_water = [](int x, int y) { return(Is_Still_Water(Cell(x, y)) && Map[Cell(x, y)].Land_Type() == LAND_WATER); };
			auto is_passed = [](int x, int y) { return(My_In_Radar(Cell(x, y)) && Map[Cell(x, y)].Land_Type() != LAND_ROCK); };
			std::vector<int> const wet = Look_Ahead(at.X, at.Y, building.Width, building.Height, building.Front, 5, is_water, is_passed);
			if (*std::max_element(wet.begin(), wet.end()) > 5) {
				return(0);
			}
			int const straight = (int)std::count(ahead.begin(), ahead.end(), 1);
			return(4 + straight * 6 / (int)ahead.size() + std::max(0, 40 - to_town) / 4);
		}
		case CAPE: {
			auto is_sea = [](int x, int y) {
				Cell const cell(x, y);
				return(My_In_Radar(cell) && Map[cell].Land_Type() == LAND_WATER && MapRegionClass::Get_Cell_Data(cell).WaterBody == WATER_BODY_SEA);
			};
			int const seen = Seen_Around(middle_x, middle_y, 7, is_sea);
			bool const is_over_sea = seen >= 2 && RMG_Is_On_Sea_Cliff(Rect(at.X - 2, at.Y - 2, building.Width + 4, building.Height + 4));
			return(is_over_sea ? 20 + seen : seen >= 4 ? seen * 2 : 0);
		}
		case WOOD: {
			auto is_goal = [](int x, int y) { return(Is_Road(Cell(x, y)) || (My_In_Radar(Cell(x, y)) && Map[Cell(x, y)].Is_Tile_Shore())); };
			int const seen = Seen_Around(middle_x, middle_y, 9, is_goal);
			for (int y = -1; y <= building.Height; y++) {
				for (int x = -1; x <= building.Width; x++) {
					Cell const cell = at + Cell(x, y);
					if (!Is_On_Grid(cell) || open[Index(cell)] == 0 || Map[cell].Height != level
						|| MapRegionClass::Get_Cell_Data(cell).Beach != RMGCoast::Coast::NONE) {
						return(0);
					}
				}
			}
			return(seen > 0 && seen <= 4 ? 4 : 0);
		}
		case ROAD: {
			auto is_goal = [](int x, int y) { return(Is_Road(Cell(x, y))); };
			return(Is_Before(Look_Ahead(at.X, at.Y, building.Width, building.Height, building.Front, 3, is_goal, is_level), 2, 3) ? 4 : 0);
		}
		case RIM: {
			auto is_low = [&](int x, int y) { return(My_In_Radar(Cell(x, y)) && Map[Cell(x, y)].Height <= level - LEVELS_OF_CLIFF); };
			int const seen = Seen_Around(middle_x, middle_y, 4, is_low);
			return(seen >= 2 ? level * 2 + seen : 0);
		}
		default:
			return(0);
	}
}


// No tree, no hill and nothing that lies on a beach comes so near to a building that stands alone.
void Keep_Clear(Cell const & at, Building const & building, int reach)
{
	for (int y = -reach; y < building.Height + reach; y++) {
		for (int x = -reach; x < building.Width + reach; x++) {
			On_Every_Copy(at + Cell(x, y), [](Cell const & cell) {
				MapRegionClass::Get_Cell_Data(cell).Forested = true;
				MapRegionClass::Get_Cell_Data(cell).HillFlat = true;
				RMG_Keep_Beach_Bare(cell);
			});
		}
	}
}


// The wood round a building: stumps close by, and trees begin to grow a little farther off.
void Dress_Wood(Cell const & at, Building const & building)
{
	std::vector<int> stumps;
	for (int line = 0; line < (int)Listed.size(); line++) {
		if ((Listed[line].Places & YARD) != 0 && TerrainTypeClass::From_Name(Listed[line].Name.c_str()) != TERRAIN_NONE) {
			stumps.insert(stumps.end(), (size_t)Listed[line].Weight, line);
		}
	}
	int const wanted = stumps.empty() ? 0 : Roll(4, 6);
	for (int tries = 0, placed = 0; tries < 60 && placed < wanted; tries++) {
		int const y = Roll(-3, building.Height + 2);
		int const x = Roll(-3, building.Width + 2);
		Cell const cell = at + Cell(x, y);
		bool const is_close = cell.X >= at.X - 1 && cell.Y >= at.Y - 1 && cell.X <= at.X + building.Width && cell.Y <= at.Y + building.Height;
		Places const places = Find_Places(cell, 1, 1);
		if (is_close || !std::all_of(places.At, places.At + places.Count, [](Cell const & place) {
			return(My_In_Radar(place) && Is_Bare_Ground(place) && Is_Way_Left(place, Single_Rock(), true));
		})) {
			continue;
		}
		TerrainTypeClass * const type = TerrainTypes[TerrainTypeClass::From_Name(Listed[stumps[Roll(0, (int)stumps.size() - 1)]].Name.c_str())];
		On_Every_Copy(cell, [type](Cell const & other) { new TerrainClass(type, other); });
		placed++;
	}
	for (int side = 0; side < RMGRoadside::SIDES; side++) {
		Offset const step = Step((Way)side);
		int const y = building.Height / 2 + step.Y * 6 + Roll(-2, 2);
		int const x = building.Width / 2 + step.X * 6 + Roll(-2, 2);
		Cell const cell = at + Cell(x, y);
		On_Every_Copy(cell, [](Cell const & other) { MapRegionClass::Get_Cell_Data(other).ForestChance = 1.0; });
	}
}


// Builds one of a kind that stands alone, where it fits best, and closes the open ground round it to the next one.
bool Build_Alone(std::string const & kind, unsigned place, std::vector<unsigned char> & open, int house_reach)
{
	int const LIKE_BEST = 3;		// So far below the best place another one is as good.
	int const TRIES = 60;
	int const SPREAD = 2;			// Where one place fails, those so near to it do too.

	std::vector<Site> sites;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const at = cptr->CellID;
		if (!Is_On_Grid(at) || open[Index(at)] == 0) {
			continue;
		}
		for (int const line : Whole) {
			Building const & building = Listed[line];
			if (building.Kind != kind || (building.Places & place) == 0) {
				continue;
			}
			bool is_free = true;
			for (int y = 0; y < building.Height && is_free; y++) {
				for (int x = 0; x < building.Width && is_free; x++) {
					Cell const cell = at + Cell(x, y);
					is_free = Is_On_Grid(cell) && open[Index(cell)] != 0 && Map[cell].Height == cptr->Height;
				}
			}
			int const score = is_free ? Score_Of(building, place, at, open) : 0;
			if (score > 0) {
				sites.push_back({line, at, score});
			}
		}
	}
	for (int tries = 0; tries < TRIES && !sites.empty(); tries++) {
		int best = 0;
		for (Site const & site : sites) {
			best = std::max(best, site.Score);
		}
		std::vector<Site> good;
		for (Site const & site : sites) {
			if (site.Score >= best - LIKE_BEST) {
				good.push_back(site);
			}
		}
		Site const site = good[Roll(0, (int)good.size() - 1)];

		// The ground of its twins is as free, and has to suit them as well. A wood grows anywhere.
		std::vector<House> const twins = Twins_Of(site.Line, site.At);
		bool const is_right = place == WOOD || std::all_of(twins.begin(), twins.end(), [&](House const & twin) {
			return(Score_Of(Listed[twin.Line], place, Cell(twin.X, twin.Y), open) > 0);
		});
		if (is_right && Put_Up(site.Line, site.At)) {
			Building const & building = Listed[site.Line];
			DebugString("[TOWN] %s at %d,%d\n", building.Name.c_str(), site.At.X, site.At.Y);
			Keep_Clear(site.At, building, place == WOOD ? 2 : 1);
			for (House const & twin : twins) {
				for (int i = 0; i < building.Width * building.Height; i++) {
					Close(open, Cell(twin.X + i % Listed[twin.Line].Width, twin.Y + i / Listed[twin.Line].Width), house_reach);
				}
			}
			if (place == WOOD) {
				InWoods.push_back(site);
			}
			if (place == SHORE) {
				ByWater.insert(ByWater.end(), twins.begin(), twins.end());
			}
			if (Is_Sawmill_Name(building.Name)) {
				for (House const & twin : twins) {
					Building const & placed = Listed[twin.Line];
					Sawmills.push_back(Cell(twin.X + placed.Width / 2, twin.Y + placed.Height / 2));
				}
			}
			return(true);
		}
		std::erase_if(sites, [&site](Site const & other) {
			return(other.Line == site.Line && abs(other.At.X - site.At.X) <= SPREAD && abs(other.At.Y - site.At.Y) <= SPREAD);
		});
	}
	return(false);
}

}


// Can everybody still pass with these buildings on the map, each looked at by itself?
bool RMG_Is_Way_Left_By(std::vector<RMGHouse> const & houses)
{
	return(std::all_of(houses.begin(), houses.end(), [](RMGHouse const & house) {
		Piece rock;
		rock.Width = BuildingTypes[house.Type]->Width();
		rock.Height = BuildingTypes[house.Type]->Height();
		rock.Ground.assign((size_t)rock.Width * rock.Height, LAND_ROCK);
		return(Is_Way_Left(house.At, rock, true));
	}));
}


// Puts these buildings up, all of them or, where one finds no room, none. They belong to nobody.
bool RMG_Raise_Houses(std::vector<RMGHouse> const & houses)
{
	HouseClass * const neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (neutral == NULL) {
		return(false);
	}

	std::vector<BuildingClass *> built;
	for (RMGHouse const & place : houses) {
		BuildingClass * const house = new BuildingClass(BuildingTypes[place.Type], neutral);
		if (!house->Unlimbo(Coord(place.At, 0))) {
			delete house;
			for (BuildingClass * const other : built) {
				other->Limbo();
				delete other;
			}
			return(false);
		}
		built.push_back(house);
	}
	for (BuildingClass * const house : built) {
		house->Strength = house->Class->MaxStrength;
		house->Mark(MARK_CHANGE);
		for (Cell const * part = house->Class->Occupy_List(true); *part != REFRESH_EOL; part++) {
			MapRegionClass::CellData::Set_Inviolate(house->Get_Cell() + *part);
		}
	}
	return(true);
}


/*
 * Reads the towns' buildings from a theater's control file: [Town], one numbered line each. A theater without that section
 * has none.
 */
void RMG_Read_Town(CCINIClass const & ini, char const * theater)
{
	Listed.clear();
	Whole.clear();
	if (!ini.Is_Present("Town")) {
		return;
	}
	for (int line = 1; line <= RMGTown::LINES; line++) {
		std::string const text = ini.Get_String("Town", std::to_string(line).c_str());
		Building building;
		if (Read_Building(text, building)) {
			Listed.push_back(building);
		} else if (!text.empty()) {
			DebugString("[TOWN] ERROR %s: %d=%.60s is no building, left out\n", theater, line, text.c_str());
		}
	}
	DebugString("[TOWN] %s: %d buildings\n", theater, (int)Listed.size());
}


// Nothing of the last map's towns may show in a map that has none: two machines of a game need not have made the same one before.
void RMG_Forget_Towns(void)
{
	LastSettlement = -1;
	Middles.clear();
	Laid.clear();
	Gardens.clear();
	InWoods.clear();
	ByWater.clear();
	Sawmills.clear();
	Tallied = Tally();
}


/*
 * Forgets the last map's towns and looks which buildings this one can have: those the rules know, and on a symmetric map
 * those with a twin for every side. The towns draw from a random stream of their own.
 */
void RMG_Prepare_Towns(unsigned terrain_seed)
{
	RMG_Forget_Towns();
	Stream = Random2Class(terrain_seed ^ 0x544F574Eu);
	for (Building & building : Listed) {
		StructType const type = (building.Places & YARD) != 0 ? STRUCT_NONE : BuildingTypeClass::From_Name(building.Name.c_str());
		building.Width = type == STRUCT_NONE ? 0 : BuildingTypes[type]->Width();
		building.Height = type == STRUCT_NONE ? 0 : BuildingTypes[type]->Height();
	}
	Whole = Whole_Lines(Listed, RMGSymmetry::Copy_Count(Symmetry()));
}


/*
 * Builds a small town in place of a settlement, the first one of the map or about every third of the others. Returns with
 * its middle, or false where the settlement stays what it was: by chance, or because the map has no room for a town.
 */
bool RMG_Build_Town(int settlement, Cell & middle)
{
	if (Whole.empty() || settlement == LastSettlement || !RMGRoads::Is_Kind_There(RMGRoads::Kind::WIDE) || !RMGRoads::Is_Kind_There(RMGRoads::Kind::NARROW)) {
		return(false);
	}
	LastSettlement = settlement;
	if (settlement > 0 && Roll(1, 3) != 1) {
		return(false);
	}

	std::vector<unsigned char> const open = Find_Open_Ground(HOUSE_REACH);
	std::vector<Cell> sites;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (Is_On_Grid(cptr->CellID) && open[Index(cptr->CellID)] != 0 && Nearest(cptr->CellID, Middles) > TOWN_ROOM) {
			sites.push_back(cptr->CellID);
		}
	}

	int const wanted = Town_Size(Map_Cell_Count() / RMGSymmetry::Copy_Count(Symmetry()), RandomMapGen.SeedData.Cities);
	Town best;
	int best_score = 0;
	for (int i = 0; i < PLANS && !sites.empty(); i++) {
		Cell const site = sites[Roll(0, (int)sites.size() - 1)];
		int const level = Map[site].Height;
		Town town = Plan_Town(Listed, Whole, site.X, site.Y, wanted, [&](int x, int y) {
			Cell const cell(x, y);
			return(Is_On_Grid(cell) && open[Index(cell)] != 0 && Map[cell].Height == level);
		}, Roll);
		bool const is_by_water = Seen_Around(site.X, site.Y, COAST_REACH, [](int x, int y) { return(Is_Still_Water(Cell(x, y))); }) > 0;
		auto score = [&town, is_by_water](void) { return((int)town.Houses.size() * 2 + (is_by_water ? 5 : 0)); };
		if (score() <= best_score) {
			continue;
		}
		Leave_Ways(town);
		if ((int)town.Houses.size() >= FEWEST_HOUSES && score() > best_score) {
			best_score = score();
			best = town;
			middle = site;
		}
	}
	if (best.Houses.empty()) {
		DebugString("[TOWN] settlement %d: no room for a town of %d among %d cells\n", settlement, wanted, (int)sites.size());
		return(false);
	}

	Lay_Streets(best.Streets);
	int cells = 0;
	for (Street const & street : best.Streets.Streets) {
		cells += street.Length * street.Width;
	}
	std::string names;
	int houses = 0;
	for (House const & house : best.Houses) {
		if (Put_Up(house.Line, Cell(house.X, house.Y))) {
			houses++;
			names += " " + Listed[house.Line].Name;
			if (Is_Sawmill_Name(Listed[house.Line].Name)) {
				for (House const & twin : Twins_Of(house.Line, Cell(house.X, house.Y))) {
					Building const & placed = Listed[twin.Line];
					Sawmills.push_back(Cell(twin.X + placed.Width / 2, twin.Y + placed.Height / 2));
				}
			}
		}
	}
	Guard_Town(best);
	Middles.push_back(middle);
	Laid.push_back(best.Streets);
	Tallied.Houses += houses;
	Tallied.Streets += cells;
	DebugString("[TOWN] town at %d,%d: %d houses of %d wanted, %d streets with %d cells:%s\n", middle.X, middle.Y, houses, wanted,
		(int)best.Streets.Streets.size(), cells, names.c_str());
	return(true);
}


// Would another settlement here grow into a town?
bool RMG_Is_In_Town(Cell const & cell)
{
	return(!Middles.empty() && Nearest(cell, Middles) <= TOWN_REACH);
}


// The buildings by the water, each with its upper corner and its kind.
std::vector<RMGWaterHouse> RMG_Water_Houses(void)
{
	std::vector<RMGWaterHouse> houses;
	for (House const & house : ByWater) {
		houses.push_back({Cell(house.X, house.Y), Listed[house.Line].Kind});
	}
	return(houses);
}


// The center cells of placed sawmills (PTMILL* / PTSAW*), including symmetric copies.
std::vector<Cell> RMG_Sawmills(void)
{
	return(Sawmills);
}


// Which of the buildings by the water does this cell lie before? -1 for none.
int RMG_Waterfront_House(Cell const & cell)
{
	int const DEPTH = 5;
	for (int i = 0; i < (int)ByWater.size(); i++) {
		Building const & building = Listed[ByWater[i].Line];
		if (Is_In_Front(ByWater[i].X, ByWater[i].Y, building.Width, building.Height, building.Front, DEPTH, cell.X, cell.Y)) {
			return(i);
		}
	}
	return(-1);
}


// Does this cell lie between a building by the water and the water?
bool RMG_Is_Waterfront(Cell const & cell)
{
	return(RMG_Waterfront_House(cell) >= 0);
}


/*
 * Puts up the buildings that stand alone in these places, so many cells from all others. Each of a kind may be left out by
 * chance, and is where no place fits it.
 */
static void Build_In(std::initializer_list<unsigned> places, int house_reach)
{
	std::vector<unsigned char> open = Find_Open_Ground(house_reach);
	int const cells = Map_Cell_Count() / RMGSymmetry::Copy_Count(Symmetry());
	for (unsigned const place : places) {
		std::vector<std::string> kinds;
		for (int const line : Whole) {
			Building const & building = Listed[line];
			if ((building.Places & place) == 0 || std::find(kinds.begin(), kinds.end(), building.Kind) != kinds.end()) {
				continue;
			}
			kinds.push_back(building.Kind);
			for (int count = Lonely_Count(building.Most, cells); count > 0; count--) {
				if (Roll(1, 100) > 60 + RandomMapGen.SeedData.Cities * 2 / 5) {
					continue;
				}
				if (Build_Alone(building.Kind, place, open, house_reach)) {
					Tallied.Alone++;
				} else {
					DebugString("[TOWN] no place for another %s\n", building.Kind.c_str());
				}
			}
		}
	}
}


/*
 * Joins the towns to the dirt roads near them and puts up the buildings by the water, in the woods and over the cliffs.
 * Runs before the hills, which stop a road wherever they rise, and before any road across country, so that it can lead to
 * these buildings.
 */
void RMG_Build_Lonely_Houses(void)
{
	if (Whole.empty() || RandomMapGen.SeedData.Cities <= 0) {
		return;
	}
	for (Layout const & layout : Laid) {
		Join_Dirt_Roads(layout);
	}
	Build_In({CAPE, SHORE, WOOD, RIM}, HOUSE_REACH);
}


/*
 * Puts up the buildings beside the roads, once all roads lie, starts the woods round those that want one, and opens the
 * gardens of the towns for the things beside the streets. Runs before the woods grow.
 */
void RMG_Finish_Towns(void)
{
	if (Whole.empty() || RandomMapGen.SeedData.Cities <= 0) {
		return;
	}
	Build_In({ROAD}, ROAD_HOUSE_REACH);
	for (Site const & site : InWoods) {
		Dress_Wood(site.At, Listed[site.Line]);
	}
	for (Cell const & cell : Gardens) {
		if (Map[cell].Is_Tile_Clear() && Map[cell].Cell_Occupier() == NULL) {
			MapRegionClass::CellData::Clear_Inviolate(cell);
		}
	}
	Gardens.clear();
	DebugString("[TOWN] generated map: towns=%d houses=%d streets=%d alone=%d refused=%d\n", (int)Middles.size(), Tallied.Houses, Tallied.Streets,
		Tallied.Alone, Tallied.Refused);
}
