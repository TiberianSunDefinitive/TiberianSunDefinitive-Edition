/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's undergrowth: looks what grows where on the finished ground, plants groups by the rules
// of rmgundergrowth.h, and shows on the trees what Tiberium has made of them. The plants Tiberium brings with it
// (rmgxenoflora.h) go by the same look at the ground.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "_rules.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "overlay.h"
#include "overtype.h"
#include "quarantine.h"
#include "rmgedge.h"
#include "rmgplace.h"
#include "rmgsymmetry.h"
#include "rmgundergrowth.h"
#include "rmgxenoflora.h"
#include "scenario.h"
#include "terrain.h"
#include "terrtype.h"
#include "theatertraits.h"
#include "tiberium.h"
#include "tibflora.h"

#include "ramp.hh"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>


namespace {

using namespace RMGPlace;
using RMGUndergrowth::Plant;
using RMGUndergrowth::Table;

int const START_REACH = 13;		// Cells kept free round a start,
int const ROAD_REACH = 1;		// beside a road,
int const GROUP_ROOM = 4;		// between two groups,
int const LONE_ROOM = 12;		// and between two plants of a name of which only one stands in a group.
int const WOOD_REACH = 2;
int const BANK_REACH = 2;
int const SHORE_REACH = 3;
int const FAR_OFF = 9;			// Counted as no Tiberium near.

// The plants of the theater in use, as its control file has them.
Table Listed;

// Those the rules know, and their terrain types: healthy, touched and changed.
struct Types
{
	TerrainType Stage[RMGUndergrowth::STAGES];
};
Table Known;
std::vector<Types> KnownTypes;

// A cell as the plants see it.
struct Spot
{
	unsigned char Ground = 0;	// 0 where nothing may stand
	unsigned char Places = 0;
	unsigned char Far = FAR_OFF;	// cells to the nearest Tiberium
	bool IsByCreek = false;		// plain ground where what likes swamp ground grows as well
	bool IsShore = false;		// beside water, for the xeno-plants
	short Line = -1;			// the plant that stands here
	int Group = 0;
};
std::vector<Spot> Spots;

Random2Class Stream;

int Roll(int lo, int hi)
{
	return(Stream(lo, hi));
}

struct Tally
{
	int Plants = 0;
	int Groups = 0;
	int Refused = 0;			// would have closed a way
	int Stages[RMGUndergrowth::STAGES] = {};
	int Places[RMGUndergrowth::PLACE_COUNT] = {};
	int FootCells = 0;			// at the mountains, and what lies there
	int FootPlants = 0;
	int Boulders = 0;
	int Tongues = 0;			// cells turned to rough ground
	int Trees[RMGUndergrowth::STAGES] = {};
	int Swapped = 0;			// trees that stood too near to their like
	int Beyond = 0;				// plants beyond the edge of the playable area
};


Spot & Spot_At(Cell const & cell)
{
	return(Spots[Index(cell)]);
}


// What a plant would stand on. 0 for roads, rock, ramps, water and whatever holds something already.
unsigned Ground_Of(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	if (ground.Ramp != RAMP_NONE || ground.Overlay != OVERLAY_NONE || ground.Cell_Occupier() != NULL || ground.Cell_Terrain(false) != NULL
		|| ground.IsUnderBridge || ground.IsBridgeDeck || RMG_Is_On_Airport(cell)
		|| HalfCliff::Is_Airport_Ground(IsometricTileTypeClass::Further_Set(ground.ITType))
		|| (!Map.In_Local_Radar(cell) && !RMG_Is_Beyond_Edge(cell))) {
		return(0);
	}
	if (Is_In_Tiles(ground, IsometricTileTypeClass::SwampPatchSet, IsometricTileTypeClass::SwampPatchCount)) {
		return(RMGUndergrowth::SWAMP);
	}
	if (!MapRegionClass::CellData::Is_Not_Inviolate(cell) || Is_Land_Closed(ground.Land_Type())
		|| HalfCliff::Is_Logging_Ground(IsometricTileTypeClass::Further_Set(ground.ITType))) {
		return(0);
	}
	if (MapRegionClass::Get_Cell_Data(cell).IsDryRiver) {
		return(ground.Is_Tile_Dry_River() ? RMGUndergrowth::DRY : 0);
	}
	if (ground.ITType == IsometricTileTypeClass::SandTile || Is_In_Tiles(ground, IsometricTileTypeClass::ClearToSandLat, LAT_TILES)) {
		return(RMGUndergrowth::SAND);
	}
	if (ground.ITType == IsometricTileTypeClass::GreenTile || Is_In_Tiles(ground, IsometricTileTypeClass::ClearToGreenLat, LAT_TILES)) {
		return(RMGUndergrowth::GREEN);
	}
	if (ground.ITType == IsometricTileTypeClass::RoughTile || Is_In_Tiles(ground, IsometricTileTypeClass::ClearToRoughLat, LAT_TILES)) {
		return(RMGUndergrowth::ROUGH);
	}
	return(ground.Is_Tile_Clear() ? RMGUndergrowth::CLEAR : 0);
}


// The grounds a plant is chosen by.
unsigned Grounds_For(Spot const & spot)
{
	return(spot.IsByCreek ? spot.Ground | RMGUndergrowth::SWAMP : spot.Ground);
}


bool Is_Mountain(Cell const & cell)
{
	return(Is_In_Tiles(Map[cell], IsometricTileTypeClass::MountainSet, IsometricTileTypeClass::MountainCount));
}


// Is there such a cell within reach?
template<class Test>
bool Is_Near(Cell const & cell, int reach, Test && test)
{
	for (int y = -reach; y <= reach; y++) {
		for (int x = -reach; x <= reach; x++) {
			Cell const other = cell + Cell(x, y);
			if (My_In_Radar(other) && test(other)) {
				return(true);
			}
		}
	}
	return(false);
}


bool Is_Pool(Cell const & cell)
{
	return(Is_In_Tiles(Map[cell], IsometricTileTypeClass::SwampPatchSet, IsometricTileTypeClass::SwampPatchCount));
}


bool Is_Road_Or_Path(Cell const & cell)
{
	return(Is_Road(cell) || HalfCliff::Is_Walk_Path(IsometricTileTypeClass::Further_Set(Map[cell].ITType)));
}


unsigned Places_Of(Cell const & cell, unsigned ground)
{
	auto is_water = [](Cell const & other) { return(Map[other].Is_Tile_With_Water()); };
	unsigned places = 0;
	if (ground == RMGUndergrowth::SWAMP) {
		// The rim of a pool is its bank.
		places = Is_Near(cell, 1, [](Cell const & other) { return(!Is_Pool(other)); }) ? RMGUndergrowth::BANK : 0;
	} else if (ground == RMGUndergrowth::DRY) {
		places = Is_Near(cell, BANK_REACH, [](Cell const & other) { return(!Map[other].Is_Tile_Dry_River()); }) ? RMGUndergrowth::BANK : 0;
	} else if (MapRegionClass::Get_Cell_Data(cell).Beach != RMGCoast::Coast::NONE) {
		places = Is_Near(cell, SHORE_REACH, is_water) ? RMGUndergrowth::SHORE : 0;
	} else if (Is_Near(cell, BANK_REACH, [&](Cell const & other) { return(is_water(other) || Is_Pool(other) || Map[other].Is_Tile_Dry_River() || Map[other].Is_Tile_Creek()); })) {
		places = RMGUndergrowth::BANK;
	}
	if (Is_Near(cell, WOOD_REACH, [](Cell const & other) { return(Map[other].Cell_Terrain(false) != NULL && !RMG_Is_Roadside(Map[other].Cell_Terrain(false)->Class)); })) {
		places |= RMGUndergrowth::WOOD;
	}
	return(places != 0 ? places : RMGUndergrowth::OPEN);
}


// Counts the cells from everywhere to the nearest Tiberium.
void Measure_Tiberium(void)
{
	std::vector<Cell> front;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (cptr->Overlay != OVERLAY_NONE && OverlayTypes[cptr->Overlay]->IsTiberium) {
			Spot_At(cptr->CellID).Far = 0;
			front.push_back(cptr->CellID);
		}
	}
	for (int distance = 1; distance < FAR_OFF; distance++) {
		std::vector<Cell> next;
		for (Cell const & cell : front) {
			for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const beside = Adjacent_Cell(cell, (FacingType)dir);
				if (My_In_Radar(beside) && Spot_At(beside).Far > distance) {
					Spot_At(beside).Far = (unsigned char)distance;
					next.push_back(beside);
				}
			}
		}
		front.swap(next);
	}
}


void Look_At_Ground(std::vector<Cell> const & starts)
{
	Spots.assign((size_t)MapCellStride * MapCellStride, Spot());
	Measure_Tiberium();
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell) || Nearest(cell, starts) < START_REACH) {
			continue;
		}
		Spot & spot = Spot_At(cell);
		spot.Ground = (unsigned char)Ground_Of(cell);
		if (spot.Ground == 0 || (spot.Ground != RMGUndergrowth::SWAMP && Is_Near(cell, ROAD_REACH, Is_Road_Or_Path))) {
			spot.Ground = 0;
			continue;
		}
		spot.Places = (unsigned char)Places_Of(cell, spot.Ground);
		spot.IsByCreek = (spot.Ground & (RMGUndergrowth::CLEAR | RMGUndergrowth::GREEN | RMGUndergrowth::ROUGH)) != 0
			&& Is_Near(cell, BANK_REACH, [](Cell const & other) { return(Map[other].Is_Tile_Creek()); });
		if (spot.Far <= RMGUndergrowth::TOUCHED_REACH) {
			spot.Places |= RMGUndergrowth::TIBERIUM;
		}
	}
}


// Looks up the types a plant has by its name. A stage without a type of its own follows TiberiumMutatesTo or keeps the one before.
Types Types_Of(std::string const & name)
{
	static char const * const ENDINGS[RMGUndergrowth::STAGES] = {"", "TI", "TC"};

	Types types;
	for (int stage = 0; stage < RMGUndergrowth::STAGES; stage++) {
		types.Stage[stage] = TerrainTypeClass::From_Name((name + ENDINGS[stage]).c_str());
		if (types.Stage[stage] == TERRAIN_NONE && stage > 0) {
			TerrainType const prev = types.Stage[stage - 1];
			if (prev != TERRAIN_NONE && int(prev) < TerrainTypes.Count()) {
				TerrainTypeClass const * next = TiberiumFlora::Next(TerrainTypes[prev]);
				if (next != NULL) {
					types.Stage[stage] = next->HeapID;
				}
			}
		}
		if (types.Stage[stage] == TERRAIN_NONE && stage > 0) {
			types.Stage[stage] = types.Stage[stage - 1];
		}
	}
	return(types);
}


// Finds the listed plants in the rules. One they do not know is left out.
void Find_Types(void)
{
	Known.clear();
	KnownTypes.clear();
	for (Plant const & plant : Listed) {
		Types const types = Types_Of(plant.Name);
		if (types.Stage[0] != TERRAIN_NONE) {
			Known.push_back(plant);
			KnownTypes.push_back(types);
		}
	}
}


/*
 * Can a plant of this group stand on a cell and its copies? The other groups keep some room. Vehicles do not drive
 * through any plant, so none may close a way. Copies side by side would be twins.
 */
bool Is_Free(Places const & places, int group, bool is_solid)
{
	if (!Are_Places_Apart(places, 2, 2)) {
		return(false);
	}
	for (int i = 0; i < places.Count; i++) {
		Cell const & cell = places.At[i];
		if (!My_In_Radar(cell) || Spot_At(cell).Ground == 0 || Spot_At(cell).Line >= 0) {
			return(false);
		}
		if (Is_Near(cell, GROUP_ROOM, [&](Cell const & other) { return(Spot_At(other).Line >= 0 && Spot_At(other).Group != group); })) {
			return(false);
		}
		if (is_solid && Is_Near(cell, 1, [&](Cell const & other) { return(Spot_At(other).Line >= 0 && Known[Spot_At(other).Line].IsSolid); })) {
			return(false);
		}
	}
	return(true);
}


bool Is_Way_Kept(Places const & places)
{
	static Piece const rock = Single_Rock();

	for (int i = 0; i < places.Count; i++) {
		if (Spot_At(places.At[i]).Ground != RMGUndergrowth::SWAMP && !Is_Way_Left(places.At[i], rock, false)) {
			return(false);
		}
	}
	return(true);
}


// Plants one, and its copies. They change alike.
void Set_Plant(Places const & places, int line, int group, Tally & tally)
{
	Spot const & own = Spot_At(places.At[0]);
	int const stage = RMGUndergrowth::Stage_Of(own.Far, Roll);
	for (int n = 0; n < RMGUndergrowth::PLACE_COUNT; n++) {
		tally.Places[n] += (own.Places >> n) & 1;
	}
	for (int i = 0; i < places.Count; i++) {
		new TerrainClass(TerrainTypes[KnownTypes[line].Stage[stage]], places.At[i]);
		Spot & spot = Spot_At(places.At[i]);
		spot.Line = (short)line;
		spot.Group = group;
		tally.Plants++;
		tally.Stages[stage]++;
		if (Known[line].Kind != "log") {
			continue;
		}
		for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell const beside = Adjacent_Cell(places.At[i], (FacingType)dir);
			if (My_In_Radar(beside)) {
				Spot_At(beside).Places |= RMGUndergrowth::LOG;
			}
		}
	}
}


// The plants a cell has within two cells of it. The close ones come first.
struct Company
{
	int Lines[24];
	int Count = 0;
	int Close = 0;
	bool HasSolid = false;		// right beside it
};

Company Company_Of(Cell const & cell)
{
	// Close are the cells round it, and those two steps to the left and right on the screen: twins show most in a line across it.
	int const NEXT_ONES = 10;
	static Cell const ROUND[] = {
		Cell(0, -1), Cell(1, -1), Cell(1, 0), Cell(1, 1), Cell(0, 1), Cell(-1, 1), Cell(-1, 0), Cell(-1, -1), Cell(2, -2), Cell(-2, 2),
		Cell(-2, -2), Cell(-1, -2), Cell(0, -2), Cell(1, -2), Cell(2, -1), Cell(2, 0), Cell(2, 1), Cell(2, 2), Cell(1, 2), Cell(0, 2), Cell(-1, 2),
		Cell(-2, 1), Cell(-2, 0), Cell(-2, -1)
	};

	Company company;
	static_assert(std::size(ROUND) == std::size(company.Lines));
	for (int i = 0; i < (int)std::size(ROUND); i++) {
		int const line = My_In_Radar(cell + ROUND[i]) ? Spot_At(cell + ROUND[i]).Line : -1;
		if (line >= 0) {
			company.HasSolid = company.HasSolid || (std::max(abs(ROUND[i].X), abs(ROUND[i].Y)) <= 1 && Known[line].IsSolid);
			company.Lines[company.Count++] = line;
			company.Close += i < NEXT_ONES ? 1 : 0;
		}
	}
	return(company);
}


// Picks a plant for a cell by the first wish that can be had: one that has no like within two cells, or else none that is close.
// -1 without one.
int Choose_In(Company const & company, std::vector<RMGUndergrowth::Need> wishes)
{
	for (int const count : {company.Count, company.Close}) {
		for (RMGUndergrowth::Need & wish : wishes) {
			wish.IsLow = company.HasSolid;
			wish.Beside = company.Lines;
			wish.BesideCount = count;
			int const line = RMGUndergrowth::Choose_Plant(Known, wish, Roll);
			if (line >= 0) {
				return(line);
			}
		}
	}
	return(-1);
}


/*
 * Plants a group round a cell: first the one that was drawn, then others of its kind, or what else grows there, and
 * never the same one side by side. Round a log stands what likes logs.
 */
void Plant_Group(Cell const & at, int group, Tally & tally)
{
	int const LONE_COMPANY = 5;

	Spot const & seed = Spot_At(at);
	RMGUndergrowth::Need need;
	need.Ground = Grounds_For(seed);
	need.Places = seed.Places;
	need.Highest = std::min(need.Highest, RMG_Plant_Room(at));
	int const first = Choose_In(Company_Of(at), {need});
	Places const places = Find_Places(at, 1, 1);
	if (first < 0 || !Is_Free(places, group, Known[first].IsSolid)) {
		return;
	}
	Plant const & lead = Known[first];
	if (lead.Clump == 1 && Is_Near(at, LONE_ROOM, [&](Cell const & other) { return(Spot_At(other).Line == first); })) {
		return;
	}
	if (!Is_Way_Kept(places)) {
		tally.Refused++;
		return;
	}
	Set_Plant(places, first, group, tally);
	tally.Groups++;

	int left = lead.Clump > 1 ? RMGUndergrowth::Group_Size(lead, Roll) - 1 : Roll(0, LONE_COMPANY);
	bool const is_belt = (seed.Places & (RMGUndergrowth::BANK | RMGUndergrowth::SHORE)) != 0;
	int const reach = is_belt ? 5 : left > 8 ? 3 : 2;
	for (RMGUndergrowth::Offset const & offset : RMGUndergrowth::Group_Cells(reach, Roll)) {
		if (left <= 0) {
			break;
		}
		Cell const cell = at + Cell(offset.X, offset.Y);
		if (!My_In_Radar(cell)) {
			continue;
		}
		Spot const & spot = Spot_At(cell);
		Places const members = Find_Places(cell, 1, 1);
		// A belt follows the water.
		if (spot.Ground == 0 || (is_belt && (spot.Places & seed.Places & (RMGUndergrowth::BANK | RMGUndergrowth::SHORE)) == 0) || !Is_Free(members, group, false)) {
			continue;
		}

		RMGUndergrowth::Need any;
		any.Ground = Grounds_For(spot);
		any.Places = spot.Places;
		any.Highest = std::min(RMGUndergrowth::Highest_At(lead.Height, offset.X * offset.X + offset.Y * offset.Y), RMG_Plant_Room(cell));
		any.IsInGroup = true;
		need = any;
		if (lead.Kind == "log") {
			need.Places = RMGUndergrowth::LOG;
		} else {
			need.Kind = lead.Kind;
		}
		int const line = Choose_In(Company_Of(cell), {need, any});
		if (line < 0) {
			continue;
		}
		if (!Is_Way_Kept(members)) {
			tally.Refused++;
			continue;
		}
		Set_Plant(members, line, group, tally);
		left--;
	}
}


// Free ground at the foot of a mountain: level with it, and not at a ramp.
bool Is_Foot(Cell const & cell, int reach)
{
	if (!My_In_Radar(cell) || Spot_At(cell).Line >= 0
		|| (Spot_At(cell).Ground & (RMGUndergrowth::CLEAR | RMGUndergrowth::GREEN | RMGUndergrowth::ROUGH)) == 0) {
		return(false);
	}
	int const level = Map[cell].Height;
	return(Is_Near(cell, reach, [&](Cell const & other) { return(Is_Mountain(other) && Map[other].Height >= level); })
		&& !Is_Near(cell, 1, [](Cell const & other) { return(Map[other].Ramp != RAMP_NONE); }));
}


// Lays a boulder, and its copies: another picture than those within two cells have.
void Set_Boulder(Places const & places, Tally & tally)
{
	int const VARIANTS = 5;

	int variant = Roll(0, VARIANTS - 1);
	for (int tries = 1; tries < VARIANTS; tries++) {
		if (!Is_Near(places.At[0], 2, [&](Cell const & other) { return(Map[other].Overlay == OverlayType(OVERLAY_CLEAR_ROCK_01 + variant)); })) {
			break;
		}
		variant = (variant + 1) % VARIANTS;
	}
	for (int i = 0; i < places.Count; i++) {
		CellClass & ground = Map[places.At[i]];
		ground.Overlay = OverlayType(OVERLAY_CLEAR_ROCK_01 + variant);
		ground.OverlayData = 0;
		ground.Recalc_Attributes();
		Spot_At(places.At[i]).Ground = 0;
		tally.Boulders++;
	}
}


/*
 * Dresses the feet of the mountains, which would else run in straight lines of tiles: rough ground reaches out from them in
 * tongues, and boulders, shrubs and young trees gather there. The feet beyond the edge of the playable area count apart.
 */
void Dress_Feet(int group, Tally & tally, bool is_beyond)
{
	int const TALL = 30;		// in pixels

	std::uint32_t const salt = (std::uint32_t)Roll(0, 0x7FFFFFFE);
	std::vector<Cell> feet;
	std::vector<Cell> tongues;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell) || !Is_Own_Half(cell) || RMG_Is_Beyond_Edge(cell) != is_beyond || !Is_Foot(cell, RMGUndergrowth::TONGUE_REACH)) {
			continue;
		}
		bool const is_beside = Is_Foot(cell, 1);
		if (is_beside) {
			feet.push_back(cell);
		}
		if (!RMGUndergrowth::Is_Tongue(is_beside ? 1 : 2, cell.X, cell.Y, salt)) {
			continue;
		}
		Places const places = Find_Places(cell, 1, 1);
		for (int i = 0; i < places.Count; i++) {
			if (Is_Foot(places.At[i], RMGUndergrowth::TONGUE_REACH) && Spot_At(places.At[i]).Ground != RMGUndergrowth::ROUGH) {
				tongues.push_back(places.At[i]);
			}
		}
	}
	for (Cell const & cell : tongues) {
		Set_Tile(cell, IsometricTileTypeClass::RoughTile, 0);
		Spot_At(cell).Ground = RMGUndergrowth::ROUGH;
	}
	for (Cell const & cell : tongues) {
		for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell const beside = Adjacent_Cell(cell, (FacingType)dir);
			if (My_In_Radar(beside)) {
				Map[beside].Fixup_LAT();
			}
		}
		Map[cell].Fixup_LAT();
	}
	tally.Tongues += (int)tongues.size();
	int const copies = RMGSymmetry::Copy_Count(Symmetry());
	tally.FootCells += (int)feet.size() * copies;

	int wanted = RMGUndergrowth::Things_At_Feet((int)feet.size() * copies) / copies;
	for (int tries = (int)feet.size(); tries > 0 && wanted > 0; tries--) {
		Cell const middle = feet[Roll(0, (int)feet.size() - 1)];
		std::vector<RMGUndergrowth::Offset> clump = RMGUndergrowth::Group_Cells(2, Roll);
		clump.insert(clump.begin(), RMGUndergrowth::Offset());
		group++;
		int left = Roll(2, 4);
		for (RMGUndergrowth::Offset const & offset : clump) {
			Cell const cell = middle + Cell(offset.X, offset.Y);
			if (left <= 0 || wanted <= 0) {
				break;
			}
			if (!Is_Foot(cell, 1)) {
				continue;
			}
			Places const places = Find_Places(cell, 1, 1);
			if (!std::all_of(places.At, places.At + places.Count, [](Cell const & place) { return(Is_Foot(place, 1)); }) || !Is_Way_Kept(places)) {
				tally.Refused++;
				continue;
			}

			// A boulder or something tall stands in the middle, and what is lower round it.
			bool const is_first = offset.X == 0 && offset.Y == 0;
			int const draw = Roll(0, 99);
			if (draw < 40) {
				Set_Boulder(places, tally);
			} else {
				RMGUndergrowth::Need any;
				any.Ground = Spot_At(cell).Ground;
				any.Places = RMGUndergrowth::WOOD | RMGUndergrowth::LOG;
				(is_first ? any.Lowest : any.Highest) = TALL;
				any.Highest = std::min(any.Highest, RMG_Plant_Room(cell));
				RMGUndergrowth::Need need = any;
				need.Kind = !is_first && draw < 70 ? "shrub" : std::string_view();
				int const line = Choose_In(Company_Of(cell), {need, any});
				if (line < 0) {
					continue;
				}
				Set_Plant(places, line, group, tally);
				tally.FootPlants += places.Count;
			}
			left--;
			wanted--;
		}
	}
}


/*
 * Plants the woods beyond the edge of the playable area, by the same rules but thicker. They have a number of their own.
 */
void Plant_Beyond_Edge(int vegetation, int & group, Tally & tally)
{
	std::vector<Cell> cells;
	std::vector<int> shares;
	int total = 0;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!RMG_Is_Beyond_Edge(cell) || Spot_At(cell).Ground == 0) {
			continue;
		}
		total += RMGUndergrowth::Moisture(Spot_At(cell).Ground, Spot_At(cell).Places);
		cells.push_back(cell);
		shares.push_back(total);
	}
	int const inside = tally.Plants;
	int const most = inside + RMGEdge::Plant_Limit((int)cells.size()) * std::min(vegetation, 50) / 50;
	for (int tries = 2 * most; tries > 0 && total > 0 && tally.Plants < most; tries--) {
		int const share = Roll(1, total);
		Plant_Group(cells[std::lower_bound(shares.begin(), shares.end(), share) - shares.begin()], ++group, tally);
	}
	tally.Beyond = tally.Plants - inside;
}


/*
 * Gives every tree what Tiberium has made of it, so that a belt of sick ones stands round every field from the start. No two
 * of one picture stay close together, nor two dead trunks. The copies of a tree change alike, and none comes or goes.
 */
void Change_Trees(Tally & tally)
{
	int const FAR_AWAY = 9900;
	bool const is_blue_zone = (Scen != NULL && Theater_Traits(Scen->Theater).IsBlueZone);
	int const tree_max = is_blue_zone ? 25 : RMGUndergrowth::TREES;

	std::vector<Types> types(1);
	for (int tree = 1; tree <= tree_max; tree++) {
		types.push_back(Types_Of((tree < 10 ? "TREE0" : "TREE") + std::to_string(tree)));
	}
	auto number_of = [&](Cell const & cell) {
		TerrainClass const * terrain = Spot_At(cell).Line < 0 ? Map[cell].Cell_Terrain(false) : NULL;
		int tree = terrain != NULL ? tree_max : 0;
		while (tree > 0 && (types[tree].Stage[0] == TERRAIN_NONE || TerrainTypes[types[tree].Stage[0]] != terrain->Class)) {
			tree--;
		}
		return(tree);
	};

	std::vector<unsigned char> trees(Spots.size(), 0);
	std::vector<unsigned char> is_done(Spots.size(), 0);
	std::vector<unsigned char> is_field(Spots.size(), 0);
	std::vector<Cell> cells;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell)) {
			continue;
		}
		TerrainClass const * terrain = cptr->Cell_Terrain(false);
		is_field[Index(cell)] = cptr->Tiberium_Type_Here() != TIBERIUM_NONE || (terrain != NULL && terrain->Class->IsTiberiumSpawn);
		trees[Index(cell)] = (unsigned char)number_of(cell);
		if (trees[Index(cell)] != 0) {
			cells.push_back(cell);
		}
	}

	std::uint32_t const salt = (std::uint32_t)Roll(0, 0x7FFFFFFE);
	for (Cell const & cell : cells) {
		if (is_done[Index(cell)]) {
			continue;
		}
		Places const places = Find_Places(cell, 1, 1);
		unsigned beside = 0;
		bool is_dead_near = false;
		if (!is_blue_zone) {
			for (int i = 0; i < places.Count; i++) {
				for (int y = -RMGUndergrowth::DEAD_ROOM; y <= RMGUndergrowth::DEAD_ROOM; y++) {
					for (int x = -RMGUndergrowth::DEAD_ROOM; x <= RMGUndergrowth::DEAD_ROOM; x++) {
						Cell const other = places.At[i] + Cell(x, y);
						if (!My_In_Radar(other) || !is_done[Index(other)]) {
							continue;
						}
						is_dead_near = is_dead_near || RMGUndergrowth::Is_Dead_Tree(trees[Index(other)]);
						if (std::max(abs(x), abs(y)) <= RMGUndergrowth::TREE_ROOM) {
							beside |= 1u << trees[Index(other)];
						}
					}
				}
			}
		}

		int distance = FAR_AWAY;
		for (int y = -RMGUndergrowth::TREE_REACH; y <= RMGUndergrowth::TREE_REACH; y++) {
			for (int x = -RMGUndergrowth::TREE_REACH; x <= RMGUndergrowth::TREE_REACH; x++) {
				Cell const other = cell + Cell(x, y);
				if (My_In_Radar(other) && is_field[Index(other)]) {
					distance = std::min(distance, RMGUndergrowth::Distance(x, y));
				}
			}
		}

		int const own = trees[Index(cell)];
		int const tree = is_blue_zone ? own : RMGUndergrowth::Tree_Of(own, beside, is_dead_near, Roll);
		int const stage = is_blue_zone
			? Quarantine::BlueZone_Tree_Stage(distance, RMGUndergrowth::Slow_Noise(cell.X, cell.Y, salt), Roll)
			: RMGUndergrowth::Tree_Stage(distance, RMGUndergrowth::Slow_Noise(cell.X, cell.Y, salt), Roll);
		TerrainType const type = types[types[tree].Stage[0] != TERRAIN_NONE ? tree : own].Stage[stage];
		for (int i = 0; i < places.Count; i++) {
			if (!My_In_Radar(places.At[i]) || trees[Index(places.At[i])] == 0 || is_done[Index(places.At[i])]) {
				continue;
			}
			is_done[Index(places.At[i])] = 1;
			trees[Index(places.At[i])] = (unsigned char)tree;
			Map[places.At[i]].Cell_Terrain(false)->Mutate_To(TerrainTypes[type]);
			tally.Trees[stage]++;
			tally.Swapped += tree != own ? 1 : 0;
		}
	}
}


// Reads the list [XenoFlora] of the rules. A line that is not what it should be, or names no terrain type, is left out.
RMGXenoFlora::Table Read_Xeno_Flora(void)
{
	RMGXenoFlora::Table table;
	if (RuleINI == NULL || !RuleINI->Is_Present("XenoFlora")) {
		return(table);
	}
	for (int line = 1; line <= RMGXenoFlora::LINES; line++) {
		std::string const text = RuleINI->Get_String("XenoFlora", std::to_string(line).c_str());
		RMGXenoFlora::Plant plant;
		if (!RMGXenoFlora::Read_Plant(text, plant)) {
			if (!text.empty()) {
				DebugString("[XENOFLORA] ERROR %d=%.60s is no plant, left out\n", line, text.c_str());
			}
			continue;
		}
		std::erase_if(plant.Sprites, [](std::string const & name) { return(TerrainTypeClass::From_Name(name.c_str()) == TERRAIN_NONE); });
		if (!plant.Sprites.empty()) {
			// What the types themselves stop counts, whatever the line says: none may close a way.
			plant.IsSolid = plant.IsSolid || std::any_of(plant.Sprites.begin(), plant.Sprites.end(), [](std::string const & name) {
				return(TerrainTypes[TerrainTypeClass::From_Name(name.c_str())]->Occupation_Bits(Scen->Theater) != 0); });
			table.push_back(plant);
		}
	}
	return(table);
}


// Numbers the Tiberium fields, and gives every cell near one its number. The cells of a field lie at most two steps apart.
std::vector<short> Number_Fields(std::vector<int> & sizes)
{
	std::vector<short> fields(Spots.size(), -1);
	std::vector<Cell> front;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (!My_In_Radar(cptr->CellID) || Spot_At(cptr->CellID).Far != 0 || fields[Index(cptr->CellID)] >= 0) {
			continue;
		}
		short const number = (short)sizes.size();
		std::vector<Cell> open(1, cptr->CellID);
		fields[Index(cptr->CellID)] = number;
		sizes.push_back(0);
		while (!open.empty()) {
			Cell const cell = open.back();
			open.pop_back();
			front.push_back(cell);
			sizes[number]++;
			for (int y = -2; y <= 2; y++) {
				for (int x = -2; x <= 2; x++) {
					Cell const other = cell + Cell(x, y);
					if (My_In_Radar(other) && Spot_At(other).Far == 0 && fields[Index(other)] < 0) {
						fields[Index(other)] = number;
						open.push_back(other);
					}
				}
			}
		}
	}
	for (int distance = 1; distance < FAR_OFF; distance++) {
		std::vector<Cell> next;
		for (Cell const & cell : front) {
			for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const beside = Adjacent_Cell(cell, (FacingType)dir);
				if (My_In_Radar(beside) && fields[Index(beside)] < 0) {
					fields[Index(beside)] = fields[Index(cell)];
					next.push_back(beside);
				}
			}
		}
		front.swap(next);
	}
	return(fields);
}


// Does a plant like this place? With is_young set the seeds have gone a little further.
bool Is_Place_For(RMGXenoFlora::Plant const & plant, Spot const & spot, bool is_young)
{
	int const further = is_young ? 3 : 1;
	return(((plant.Places & RMGXenoFlora::TIBERIUM) != 0 && spot.Far <= RMGXenoFlora::TIBERIUM_REACH + further - 1)
		|| ((plant.Places & RMGXenoFlora::CLOSE) != 0 && spot.Far <= RMGXenoFlora::CLOSE_REACH)
		|| ((plant.Places & RMGXenoFlora::SHORE) != 0 && spot.IsShore)
		|| ((plant.Places & RMGXenoFlora::WATER) != 0 && (spot.IsByCreek || spot.Ground == RMGUndergrowth::SWAMP || (spot.Places & RMGUndergrowth::BANK) != 0)));
}


bool Can_Xeno_Stand(Cell const & cell, RMGXenoFlora::Plant const & plant, bool is_young)
{
	if (!My_In_Radar(cell) || !Is_Own_Half(cell)) {
		return(false);
	}
	Places const places = Find_Places(cell, 1, 1);
	if (!Are_Places_Apart(places, 2, 2)) {
		return(false);
	}
	for (int i = 0; i < places.Count; i++) {
		Cell const & own = places.At[i];
		if (!My_In_Radar(own) || !Map.In_Local_Radar(own) || Spot_At(own).Ground == 0 || Spot_At(own).Far == 0 || !Is_Place_For(plant, Spot_At(own), is_young)
			|| Map[own].Cell_Terrain(false) != NULL) {
			return(false);
		}
		if (plant.IsSolid && Is_Near(own, 1, [](Cell const & other) {
				return(Map[other].Cell_Terrain(false) != NULL && !Is_Ground_Cover(Map[other].Cell_Terrain(false))); })) {
			return(false);
		}
	}
	// Unlike the undergrowth in a swamp too, for vehicles cross one.
	static Piece const rock = Single_Rock();
	return(!plant.IsSolid || std::all_of(places.At, places.At + places.Count, [](Cell const & own) { return(Is_Way_Left(own, rock, false)); }));
}


// Is there water within reach, or a swamp? A dry river is none.
bool Is_Shore(Cell const & cell)
{
	return(Is_Near(cell, BANK_REACH, [](Cell const & other) {
		CellClass const & ground = Map[other];
		return(ground.Is_Tile_With_Water() || ground.Is_Tile_Creek() || Is_Pool(other)); }));
}


bool Is_Blue(Cell const & cell)
{
	TiberiumType const type = Which_Tiberium_Type(Map[cell].Overlay);
	return(type == TIBERIUM_CRUENTUS || type == TIBERIUM_VINIFERA);
}


// The fields of blue Tiberium. The cells of one lie at most two steps apart, green ones between them or not.
std::vector<std::vector<Cell>> Blue_Fields(void)
{
	std::vector<std::vector<Cell>> fields;
	std::vector<char> is_seen(Spots.size(), 0);
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const first = cptr->CellID;
		if (!My_In_Radar(first) || is_seen[Index(first)] || !Is_Blue(first)) {
			continue;
		}
		std::vector<Cell> field(1, first);
		is_seen[Index(first)] = 1;
		for (size_t next = 0; next < field.size(); next++) {
			Cell const cell = field[next];
			for (int y = -2; y <= 2; y++) {
				for (int x = -2; x <= 2; x++) {
					Cell const other = cell + Cell(x, y);
					if (My_In_Radar(other) && !is_seen[Index(other)] && Is_Blue(other)) {
						is_seen[Index(other)] = 1;
						field.push_back(other);
					}
				}
			}
		}
		fields.push_back(field);
	}
	return(fields);
}


int Set_Xeno(Places const & places, RMGXenoFlora::Plant const & plant, int sprite)
{
	for (int i = 0; i < places.Count; i++) {
		new TerrainClass(TerrainTypes[TerrainTypeClass::From_Name(plant.Sprites[sprite].c_str())], places.At[i]);
	}
	return(places.Count);
}


/*
 * Sets one in the heart of a blue field, where most of the field lies round it. It takes the place of the Tiberium in its cell, as a
 * blossom tree does. Returns how many stand now, its copies among them.
 */
int Set_Heart(std::vector<Cell> const & field, RMGXenoFlora::Table const & table, RMGXenoFlora::Kind const & kind, std::vector<Cell> const & starts,
	std::vector<Cell> & hearts)
{
	int const START_ROOM = 6;		// Cells between it and a start.
	int const REACH = 3;			// How far round a cell its field counts.

	std::vector<int> const lines = RMGXenoFlora::Heart_Lines(kind, (int)field.size());
	if (lines.empty()) {
		return(0);
	}
	std::vector<char> is_field(Spots.size(), 0);
	for (Cell const & cell : field) {
		is_field[Index(cell)] = 1;
	}
	// The copy of another field's may stand here already.
	if (std::any_of(hearts.begin(), hearts.end(), [&](Cell const & cell) { return(is_field[Index(cell)] != 0); })) {
		return(0);
	}
	struct Seat
	{
		Cell At;
		int Share;
	};
	std::vector<Seat> seats;
	for (Cell const & cell : field) {
		int share = 0;
		for (int y = -REACH; y <= REACH; y++) {
			for (int x = -REACH; x <= REACH; x++) {
				Cell const other = cell + Cell(x, y);
				share += My_In_Radar(other) && is_field[Index(other)] ? 1 : 0;
			}
		}
		seats.push_back(Seat{cell, share * 16 + Roll(0, 15)});
	}
	std::stable_sort(seats.begin(), seats.end(), [](Seat const & a, Seat const & b) { return(a.Share > b.Share); });
	static Piece const rock = Single_Rock();
	auto const is_free = [&](Cell const & own, bool is_solid) {
		CellClass const & ground = Map[own];
		return(My_In_Radar(own) && Map.In_Local_Radar(own) && ground.Ramp == RAMP_NONE
			&& ground.Cell_Occupier() == NULL && ground.Cell_Terrain(false) == NULL && !ground.IsUnderBridge && !ground.IsBridgeDeck
			&& Nearest(own, starts) >= START_ROOM && !Is_Road_Or_Path(own) && (!is_solid || Is_Way_Left(own, rock, false)));
	};
	for (int const line : lines) {
		RMGXenoFlora::Plant const & plant = table[line];
		for (Seat const & seat : seats) {
			// The field at a start has no copy where nobody starts at the other side.
			Places places = Find_Places(seat.At, 1, 1);
			places.Count = (int)(std::remove_if(places.At, places.At + places.Count, [](Cell const & own) { return(!My_In_Radar(own) || !Is_Blue(own)); }) - places.At);
			if (Are_Places_Apart(places, 2, 2) && std::all_of(places.At, places.At + places.Count, [&](Cell const & own) { return(is_free(own, plant.IsSolid)); })) {
				hearts.insert(hearts.end(), places.At, places.At + places.Count);
				return(Set_Xeno(places, plant, Roll(0, (int)plant.Sprites.size() - 1)));
			}
		}
	}
	DebugString("[XENOFLORA] a blue field of %d cells at %d,%d has no room for its plant\n", (int)field.size(), field[0].X, field[0].Y);
	return(0);
}

}


/*
 * Reads the undergrowth of a theater out of its control file. A line that is not what it should be is left out.
 */
void RMG_Read_Undergrowth(CCINIClass const & ini, char const * theater)
{
	Listed.clear();
	if (!ini.Is_Present("Undergrowth")) {
		return;
	}
	for (int line = 1; line <= RMGUndergrowth::LINES; line++) {
		std::string const text = ini.Get_String("Undergrowth", std::to_string(line).c_str());
		Plant plant;
		if (RMGUndergrowth::Read_Plant(text, plant)) {
			Listed.push_back(plant);
		} else if (!text.empty()) {
			DebugString("[UNDERGROWTH] ERROR %s: %d=%.60s is no plant, left out\n", theater, line, text.c_str());
		}
	}
	DebugString("[UNDERGROWTH] %s: %d plants\n", theater, (int)Listed.size());
}


/*
 * Does the theater in use have undergrowth? Its random maps begin with a belt of changed plants and trees round every field.
 */
bool RMG_Has_Undergrowth(void)
{
	return(!Listed.empty());
}


/*
 * Plants the undergrowth and changes the trees by the Tiberium. Runs last of all that grows, since it goes by the trees,
 * the banks and the Tiberium there are. It draws from a random stream of its own: a theater without undergrowth gives the
 * maps it gave before.
 */
void RMG_Plant_Undergrowth(unsigned terrain_seed)
{
	int const vegetation = std::clamp((int)RandomMapGen.SeedData.Vegetation, 0, 100);
	bool const is_blue_zone = (Scen != NULL && Theater_Traits(Scen->Theater).IsBlueZone);
	if (!is_blue_zone && (Listed.empty() || !RandomMapGen.Has_Coasts())) {
		return;
	}
	Find_Types();
	Tally tally;
	int limit = 0;
	Stream = Random2Class(terrain_seed ^ 0x4645524Eu);
	Look_At_Ground(Start_Cells());
	if (!Known.empty() && vegetation > 0) {

		// A group begins where the draw falls among the shares of all the cells.
		std::vector<Cell> cells;
		std::vector<Cell> pools;
		std::vector<int> shares;
		int all = 0;
		int total = 0;
		Map.Reset_Iterator();
		for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			Cell const cell = cptr->CellID;
			if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell)) {
				continue;
			}
			all++;
			Spot const & spot = Spot_At(cell);
			if (spot.Ground != 0 && Is_Own_Half(cell)) {
				total += RMGUndergrowth::Moisture(spot.Ground, spot.Places);
				cells.push_back(cell);
				shares.push_back(total);
				if (spot.Ground == RMGUndergrowth::SWAMP) {
					pools.push_back(cell);
				}
			}
		}

		// The slider thins the undergrowth out below its middle.
		limit = RMGUndergrowth::Plant_Limit(all) * std::min(vegetation, 50) / 50;
		int const most = limit - 20 * RMGSymmetry::Copy_Count(Symmetry());
		int group = 0;

		// The pools get theirs first, for they are small, and the feet of the mountains last.
		for (int tries = (int)pools.size(); tries > 0 && tally.Plants <= most / 3; tries--) {
			Plant_Group(pools[Roll(0, (int)pools.size() - 1)], ++group, tally);
		}
		for (int tries = limit; tries > 0 && total > 0 && tally.Plants <= most; tries--) {
			int const share = Roll(1, total);
			Plant_Group(cells[std::lower_bound(shares.begin(), shares.end(), share) - shares.begin()], ++group, tally);
		}
		if (Map.IsEdgeScenery) {
			Plant_Beyond_Edge(vegetation, group, tally);
			if (!is_blue_zone) {
				Dress_Feet(group, tally, true);
			}
		}
		if (!is_blue_zone) {
			Dress_Feet(group, tally, false);
		}
	}
	Change_Trees(tally);
	DebugString("[UNDERGROWTH] generated map: plants=%d of %d groups=%d known=%d of %d healthy=%d touched=%d changed=%d open=%d wood=%d bank=%d log=%d shore=%d tiberium=%d refused=%d feet(cells=%d boulders=%d plants=%d rough=%d) trees(healthy=%d touched=%d changed=%d swapped=%d) beyond the edge=%d\n",
		tally.Plants - tally.FootPlants - tally.Beyond, limit, tally.Groups, (int)Known.size(), (int)Listed.size(), tally.Stages[0], tally.Stages[1], tally.Stages[2],
		tally.Places[0], tally.Places[1], tally.Places[2], tally.Places[3], tally.Places[4], tally.Places[5], tally.Refused,
		tally.FootCells, tally.Boulders, tally.FootPlants, tally.Tongues, tally.Trees[0], tally.Trees[1], tally.Trees[2], tally.Swapped, tally.Beyond);
	Spots.clear();
}


/*
 * Plants what [XenoFlora] of the rules lists: colonies at the Tiberium fields, one or two by the water for the species that like it,
 * and a lone young one here and there; along the shores those that grow nowhere else, and one in the heart of each blue field. Runs last of all, on ground that changes no more, and draws from a random stream of its
 * own, so the rest of a map stays what it was. Nothing of it grows in the cold.
 */
void RMG_Plant_Xeno_Flora(unsigned terrain_seed)
{
	int const TRIES = 60;
	int const SHORE_TRIES = 300;		// A shore is narrow, and few of its cells have room for three.
	int const LONE_ROOM_XENO = 5;		// Cells between a lone one and all others,
	int const WATER_COLONIES = 2;		// and the most colonies that stand by the water without a field.

	int const biome = RandomMapGen.SeedData.Biome;
	if ((biome != BIOME_TEMPERATE && biome != BIOME_DESERT && biome != BIOME_MUTATED && biome != BIOME_PACIFICNW) || Biome_Theater(biome) == THEATER_SNOW) {
		return;
	}
	RMGXenoFlora::Table const table = Read_Xeno_Flora();
	std::vector<RMGXenoFlora::Kind> kinds = RMGXenoFlora::Kinds_Of(table);
	if (kinds.empty()) {
		return;
	}
	Stream = Random2Class(terrain_seed ^ 0x58454E4Fu);
	Look_At_Ground(Start_Cells());
	std::vector<int> sizes;
	std::vector<short> const fields = Number_Fields(sizes);
	int const all_kinds = (int)kinds.size();
	std::vector<RMGXenoFlora::Kind> const heart_kinds = RMGXenoFlora::Take_Kinds(kinds, [&](RMGXenoFlora::Kind const & kind) { return(RMGXenoFlora::Is_Of_Blue_Field(table, kind)); });
	std::vector<RMGXenoFlora::Kind> const shore_kinds = RMGXenoFlora::Take_Kinds(kinds, [&](RMGXenoFlora::Kind const & kind) { return(RMGXenoFlora::Is_Of_Shore(table, kind)); });
	kinds = RMGXenoFlora::Choose_Kinds(table, kinds, Roll);
	bool const is_shore_drawn = RMGXenoFlora::Has_Shore(table, kinds);

	// The cells round each field and those by the water, on the half that decides for its copies.
	std::vector<std::vector<Cell>> round(sizes.size());
	std::vector<Cell> banks;
	std::vector<Cell> shores;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell) || Spot_At(cell).Ground == 0 || Spot_At(cell).Far == 0) {
			continue;
		}
		// On both halves, for the copies are looked at too.
		Spot_At(cell).IsShore = (!shore_kinds.empty() || is_shore_drawn) && Is_Shore(cell);
		if (!Is_Own_Half(cell)) {
			continue;
		}
		if (Spot_At(cell).IsShore) {
			shores.push_back(cell);
		}
		if (fields[Index(cell)] >= 0) {
			round[fields[Index(cell)]].push_back(cell);
		} else if (Spot_At(cell).IsByCreek || Spot_At(cell).Ground == RMGUndergrowth::SWAMP || (Spot_At(cell).Places & RMGUndergrowth::BANK) != 0 || (is_shore_drawn && Spot_At(cell).IsShore)) {
			banks.push_back(cell);
		}
	}

	int plants = 0;
	int colonies = 0;
	int lone = 0;
	std::vector<Cell> middles;
	std::vector<Cell> all;
	auto lay_one = [&](std::vector<Cell> const & cells, std::vector<RMGXenoFlora::Kind> const & kinds, int tries) {
		for (; tries > 0 && !cells.empty(); tries--) {
			Cell const at = cells[Roll(0, (int)cells.size() - 1)];
			if (Nearest(at, middles) < RMGXenoFlora::COLONY_ROOM) {
				continue;
			}
			std::vector<int> weights;
			for (RMGXenoFlora::Kind const & kind : kinds) {
				RMGXenoFlora::Plant const & big = table[kind.Lines[RMGXenoFlora::BIG]];
				weights.push_back(Is_Place_For(big, Spot_At(at), false) ? big.Weight : 0);
			}
			int const kind = RMGXenoFlora::Draw(weights, Roll);
			if (kind < 0) {
				continue;
			}
			std::vector<RMGXenoFlora::Member> const colony = RMGXenoFlora::Lay_Colony(table, kinds[kind], Roll,
				[&](RMGUndergrowth::Offset const & offset, RMGXenoFlora::Plant const & plant) { return(Can_Xeno_Stand(at + Cell(offset.X, offset.Y), plant, false)); });
			if (colony.empty()) {
				continue;
			}
			for (RMGXenoFlora::Member const & member : colony) {
				Cell const cell = at + Cell(member.At.X, member.At.Y);
				// Those that stand already may have left this one the only way.
				if (Can_Xeno_Stand(cell, table[member.Line], false)) {
					plants += Set_Xeno(Find_Places(cell, 1, 1), table[member.Line], member.Sprite);
					all.push_back(cell);
				}
			}
			middles.push_back(at);
			colonies++;
			return;
		}
	};

	std::vector<std::vector<Cell>> const blue_fields = heart_kinds.empty() ? std::vector<std::vector<Cell>>() : Blue_Fields();
	std::vector<Cell> const starts = Start_Cells();
	std::vector<Cell> hearts;
	int patches = 0;
	for (std::vector<Cell> const & field : blue_fields) {
		patches += (int)field.size() < RMGXenoFlora::FIELD_LEAST ? 1 : 0;
		plants += Set_Heart(field, table, heart_kinds[Roll(0, (int)heart_kinds.size() - 1)], starts, hearts);
	}
	if (!shore_kinds.empty()) {
		for (int left = RMGXenoFlora::Shore_Colonies((int)shores.size(), Roll); left > 0; left--) {
			lay_one(shores, shore_kinds, SHORE_TRIES);
		}
	}
	int const by_shore = colonies;
	for (int field = 0; field < (int)sizes.size(); field++) {
		if (round[field].empty()) {
			continue;
		}
		for (int left = RMGXenoFlora::Colonies_At(sizes[field], Roll); left > 0; left--) {
			lay_one(round[field], kinds, TRIES);
		}
		if (kinds.empty() || sizes[field] < RMGXenoFlora::FIELD_LEAST || Roll(0, 99) >= 60) {
			continue;
		}
		for (int tries = TRIES; tries > 0; tries--) {
			Cell const at = round[field][Roll(0, (int)round[field].size() - 1)];
			RMGXenoFlora::Kind const & kind = kinds[Roll(0, (int)kinds.size() - 1)];
			int const line = kind.Lines[RMGXenoFlora::SMALL];
			if (line < 0 || Nearest(at, all) < LONE_ROOM_XENO || !Can_Xeno_Stand(at, table[line], true)) {
				continue;
			}
			plants += Set_Xeno(Find_Places(at, 1, 1), table[line], Roll(0, (int)table[line].Sprites.size() - 1));
			all.push_back(at);
			lone++;
			break;
		}
	}
	for (int left = Roll(0, WATER_COLONIES); left > 0; left--) {
		lay_one(banks, kinds, TRIES);
	}
	DebugString("[XENOFLORA] generated map: plants=%d colonies=%d lone=%d fields=%d species=%d of %d lines=%d shores(cells=%d colonies=%d) blue fields=%d patches=%d hearts=%d\n",
		plants, colonies, lone, (int)sizes.size(), (int)kinds.size(), all_kinds, (int)table.size(), (int)shores.size(), by_shore, (int)blue_fields.size(), patches, (int)hearts.size());
	Spots.clear();
}
