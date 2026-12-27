/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"
#include "habitatmap.h"
#include "_map.h"
#include "_rules.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "ion.h"
#include "isotype.h"
#include "map.h"
#include "mapgen.h"
#include "ramp.hh"
#include "rules.h"
#include "savestamps.h"
#include "savestream.h"
#include "scenario.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "wildlife.h"

#include <algorithm>
#include <vector>


namespace {

/*
 * The sorted map is saved rather than sorted again on loading: a town's houses and a dam count as they stood at the
 * start of the match, and a saved game may hold only their ruins.
 */
std::vector<Habitat::CellKinds> _Cells;
int _Stride = 0;
bool _IsReady = false;
unsigned _Digest = 0;

constexpr int STRAY_GRACE = 2 * TICKS_PER_SECOND;		// Frames off its ground before an animal does something about it.
constexpr int STRAY_LIFE = 10;							// Seconds it lives there.
constexpr int DETOUR_CELLS = 8;							// How far round an animal looks for its way home.


void Update_Digest(void)
{
	unsigned digest = 0;
	if (!_Cells.empty()) {
		digest = 2166136261u;
		for (Habitat::CellKinds const & cell : _Cells) {
			digest = (digest ^ cell.Kinds) * 16777619u;
			digest = (digest ^ cell.FallCells) * 16777619u;
		}
		digest |= 1u;
	}
	_Digest = digest;
}


bool In_Tile_Set(IsometricTileType tile, IsometricTileType first, int count)
{
	return(first != ISOTILE_INVALID && tile >= first && tile < first + count);
}


// The bogs and mountains the theater has beside the tiles of 1999. They come from its control file, which is the same on
// every machine.
Habitat::OwnSets Own_Sets(void)
{
	Habitat::OwnSets sets;
	sets.SwampFirst = IsometricTileTypeClass::SwampPatchSet;
	sets.SwampCount = IsometricTileTypeClass::SwampPatchCount;
	sets.MountainFirst = IsometricTileTypeClass::MountainSet;
	sets.MountainCount = IsometricTileTypeClass::MountainCount;
	sets.IsFalls = RMG_Flowing_Mountains();
	return(sets);
}


Habitat::Ground Ground_Of(CellClass const & cell, Habitat::OwnSets const & own)
{
	Habitat::Ground ground;
	ground.IsInside = Map.In_Radar(cell.CellID);
	ground.Height = std::int8_t(cell.Height);

	// The tile's own land type: a low bridge, a wall or Tiberium on top does not change what the ground is.
	IsometricTileType const tile = cell.ITType;
	bool const has_tile = tile != ISOTILE_NONE && tile >= 0 && tile < IsometricTileTypes.Count();
	LandType const land = has_tile ? IsometricTileTypes[tile]->Land_Type(cell.SubTile) : LAND_CLEAR;
	ground.IsWater = land == LAND_WATER;
	ground.IsBeach = land == LAND_BEACH;
	ground.IsRock = land == LAND_ROCK || cell.Land_Type() == LAND_ROCK;
	ground.IsRamp = cell.Ramp != RAMP_NONE;
	ground.IsPaved = land == LAND_TUNNEL;
	if (has_tile) {
		typedef IsometricTileTypeClass Tiles;
		ground.IsSwamp = cell.Is_Tile_Swamp();
		ground.IsCliff = cell.Is_Tile_Cliff();
		ground.IsPaved = ground.IsPaved
			|| In_Tile_Set(tile, Tiles::PaveTile, PAVE_TILE_COUNT)
			|| In_Tile_Set(tile, Tiles::MiscPaveTile, MISC_PAVE_TILE_COUNT)
			|| In_Tile_Set(tile, Tiles::PavedRoads, PAVED_ROAD_COUNT)
			|| In_Tile_Set(tile, Tiles::PavedRoadEnds, PAVED_ROAD_ENDS_COUNT)
			|| In_Tile_Set(tile, Tiles::PavedRoadSlopes, PAVED_ROAD_SLOPES_COUNT)
			|| In_Tile_Set(tile, Tiles::Medians, 14);
		ground.IsFalls = In_Tile_Set(tile, Tiles::WaterfallEast, WATERFALL_EAST_COUNT)
			|| In_Tile_Set(tile, Tiles::WaterfallWest, WATERFALL_WEST_COUNT)
			|| In_Tile_Set(tile, Tiles::WaterfallNorth, WATERFALL_NORTH_COUNT)
			|| In_Tile_Set(tile, Tiles::WaterfallSouth, WATERFALL_SOUTH_COUNT);
		Habitat::Add_Own_Sets(ground, tile, own);
	}
	return(ground);
}


// A house of the map: owned by nobody who plays, seen by the player and more than a lamp, a wall or a bridge's hut.
bool Is_Town_Building(BuildingClass const & building)
{
	BuildingTypeClass const & type = *building.Class;
	return(building.House != NULL && building.House->Class != NULL && building.House->Class->IsMultiplayPassive
		&& !type.IsInvisibleInGame && !type.IsWall && !type.IsBridgeRepairHut && type.LightIntensity == 0);
}


bool Is_Dam(BuildingClass const & building)
{
	return(building.Class->IniName == "CTDAM");
}


void Sort_Cells(void)
{
	_Cells.clear();
	_Stride = 0;
	_IsReady = true;
	if (Habitat::In_Use()) {
		_Stride = std::min(Map.PlayRect.Width + Map.PlayRect.Height + 1, MAP_CELL_W);
		std::vector<Habitat::Ground> ground(std::size_t(_Stride) * std::size_t(_Stride));
		Habitat::OwnSets const own = Own_Sets();
		for (int y = 0; y < _Stride; y++) {
			for (int x = 0; x < _Stride; x++) {
				Cell const id(x, y);
				if (Map.In_Radar(id)) {
					ground[std::size_t(y) * _Stride + x] = Ground_Of(Map[id], own);
				}
			}
		}
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * const building = Buildings[index];
			if (building == NULL || building->IsInLimbo) continue;
			bool const dam = Is_Dam(*building);
			if (!dam && !Is_Town_Building(*building)) continue;
			Cell const corner = building->PositionCell;
			for (int dy = 0; dy < std::max(1, building->Class->Height()); dy++) {
				for (int dx = 0; dx < std::max(1, building->Class->Width()); dx++) {
					int const x = corner.X + dx;
					int const y = corner.Y + dy;
					if (x < 0 || y < 0 || x >= _Stride || y >= _Stride) continue;
					Habitat::Ground & cell = ground[std::size_t(y) * _Stride + x];
					cell.IsFalls = cell.IsFalls || dam;
					cell.IsTown = cell.IsTown || !dam;
				}
			}
		}
		_Cells = Habitat::Classify(ground, _Stride);

		int counts[8] = {};
		int falls = 0;
		for (Habitat::CellKinds const & cell : _Cells) {
			for (int bit = 0; bit < 8; bit++) {
				counts[bit] += (cell.Kinds >> bit) & 1;
			}
			falls += cell.FallCells <= Habitat::DEFAULT_RANGE;
		}
		DebugString("[HABITAT] sorted: water=%d open=%d shore=%d swamp=%d cliff edge=%d urban=%d falls=%d all=%d snow=%d\n",
			counts[0], counts[1], counts[2], counts[3], counts[4], counts[5], falls, counts[6], (int)(Scen->Theater == THEATER_SNOW));
	}
	Update_Digest();
}


Cell Cell_Of(AbstractClass * target)
{
	if (target->RTTI == RTTI_CELL) {
		return(static_cast<CellClass *>(target)->CellID);
	}
	return(target->Center_Coord().As_Cell());
}


void Remove_Misplaced(FootClass * foot)
{
	if (foot == NULL || !foot->TClass->HabitatTerms.IsLocked || foot->IsInLimbo) {
		return;
	}
	if (!Habitat::Allows(*foot->TClass, *foot->Get_Cell_Ptr(), foot->IsOnBridge)) {
		DebugString("[HABITAT] %s at %d,%d is outside its habitat and is removed\n", foot->TClass->Name(), foot->PositionCell.X, foot->PositionCell.Y);
		foot->Delete_Me();
	}
}


// The nearest cell of the map within `radius` that `suits`. Rings outward, in a fixed order.
template<typename Function>
Cell Search_Outward(Cell const & around, int radius, Function const & suits)
{
	for (int ring = 0; ring <= radius; ring++) {
		Cell best = CELL_NONE;
		int best_square = 0;
		for (int dy = -ring; dy <= ring; dy++) {
			for (int dx = -ring; dx <= ring; dx++) {
				if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
				Cell const cell(around.X + dx, around.Y + dy);
				if (!Map.In_Radar(cell) || !suits(cell)) continue;
				int const square = dx * dx + dy * dy;
				if (best == CELL_NONE || square < best_square) {
					best = cell;
					best_square = square;
				}
			}
		}
		if (best != CELL_NONE) {
			return(best);
		}
	}
	return(CELL_NONE);
}

}


bool Habitat::In_Use(void)
{
	for (int index = 0; index < UnitTypes.Count(); index++) {
		if (UnitTypes[index]->HabitatTerms.IsLocked) return(true);
	}
	for (int index = 0; index < InfantryTypes.Count(); index++) {
		if (InfantryTypes[index]->HabitatTerms.IsLocked) return(true);
	}
	return(false);
}


bool Habitat::On_Deck(CellClass const & cell, int cell_height)
{
	return(cell.IsUnderBridge && cell_height != -1 && std::abs(cell_height - cell.Height) > 1);
}


Habitat::CellKinds Habitat::Kinds_At(Cell const & cell)
{
	if (cell.X < 0 || cell.Y < 0 || cell.X >= _Stride || cell.Y >= _Stride) {
		return(CellKinds());
	}
	return(_Cells[std::size_t(cell.Y) * _Stride + cell.X]);
}


bool Habitat::Allows(TechnoTypeClass const & type, CellClass const & cell, bool on_deck)
{
	Terms const & terms = type.HabitatTerms;
	if (!terms.IsLocked) {
		return(true);
	}
	Conditions now;
	now.IsSnowTheater = Scen->Theater == THEATER_SNOW;
	if (!_IsReady) {
		return(!now.IsSnowTheater);
	}
	if (on_deck && !(terms.Kinds & KIND_AIR)) {
		return(false);
	}
	now.IsStorm = IonStormClass::Is_Ion_Storm_Active();
	now.IsWaterNow = cell.Land_Type() == LAND_WATER;
	return(Fits(terms, Kinds_At(cell.CellID), now));
}


bool Habitat::Allows_Step(TechnoTypeClass const & type, CellClass const & cell, FacingType facing, bool on_deck)
{
	if (!Allows(type, cell, on_deck)) {
		return(false);
	}
	if (facing < FACING_FIRST || facing >= FACING_COUNT || (facing & 1) == 0) {
		return(true);
	}
	WildRules::Step const step = WildRules::Facing_Step(facing);
	Cell const beside_x(cell.CellID.X - step.X, cell.CellID.Y);
	Cell const beside_y(cell.CellID.X, cell.CellID.Y - step.Y);
	return(Map.In_Radar(beside_x) && Map.In_Radar(beside_y) && Allows(type, Map[beside_x], on_deck) && Allows(type, Map[beside_y], on_deck));
}


int Habitat::Count_Cells(Terms const & terms)
{
	Terms calm = terms;
	calm.IsStormOnly = false;
	Conditions now;
	now.IsSnowTheater = Scen->Theater == THEATER_SNOW;
	int count = 0;
	for (int y = 0; y < _Stride; y++) {
		for (int x = 0; x < _Stride; x++) {
			CellKinds const & cell = _Cells[std::size_t(y) * _Stride + x];
			now.IsWaterNow = (cell.Kinds & KIND_WATER) != 0;
			count += cell.Kinds != 0 && Fits(calm, cell, now) && Is_In_Play(Cell(x, y));
		}
	}
	return(count);
}


// By the flat diamond a unit may not leave, and by the one that allows for the height of the ground, which is what is seen.
bool Habitat::Is_In_Play(Cell const & cell)
{
	return(Map.In_Radar(cell) && Map.In_Local_Radar(cell) && Map.In_Playable_Radar(cell));
}


Habitat::Territory::Territory(FootClass const & foot, Cell const & middle, int radius) :
	CornerX(middle.X - radius),
	CornerY(middle.Y - radius),
	Width(2 * radius + 1)
{
	Cells = WildRules::Walk(Width, foot.PositionCell.X - CornerX, foot.PositionCell.Y - CornerY, [&](int x, int y, int facing) {
		Cell const to(CornerX + x, CornerY + y);
		if (!Map.In_Radar(to)) {
			return(false);
		}
		WildRules::Step const step = WildRules::Facing_Step(facing);
		CellClass const & from = Map[Cell(to.X - step.X, to.Y - step.Y)];
		return(foot.Can_Enter_Cell(&Map[to], FacingType(facing), from.Height, &from) != MOVE_NO);
	});
}


bool Habitat::Territory::Includes(Cell const & cell) const
{
	int const x = cell.X - CornerX;
	int const y = cell.Y - CornerY;
	return(x >= 0 && y >= 0 && x < Width && y < Width && Cells[std::size_t(y) * Width + x]);
}


bool Habitat::Territory::Touches(Cell const & cell) const
{
	if (Includes(cell)) {
		return(true);
	}
	for (int facing = 0; facing < 8; facing++) {
		WildRules::Step const step = WildRules::Facing_Step(facing);
		Cell const beside(cell.X + step.X, cell.Y + step.Y);
		if (Includes(beside) && std::abs(Map[beside].Height - Map[cell].Height) <= 1) {
			return(true);
		}
	}
	return(false);
}


bool Habitat::Is_In_Pod(FootClass const & foot)
{
	IPersistPtr persist = foot.Locomotion;
	CLSID clsid;
	return(persist != NULL && SUCCEEDED(persist->GetClassID(&clsid)) && clsid == CLSID_BallisticLocomotion);
}


Cell Habitat::Nearest(TechnoTypeClass const & type, Cell const & around, int radius, Territory const * within)
{
	return(Search_Outward(around, radius, [&](Cell const & cell) {
		return(Allows(type, Map[cell]) && (within == nullptr || within->Includes(cell)));
	}));
}


Cell Habitat::Landing_Cell(TechnoTypeClass const & type, Cell const & around)
{
	return(Search_Outward(around, 3, [&](Cell const & cell) {
		return(Allows(type, Map[cell]) && Map[cell].Is_Clear_To_Move(type.Speed, true, false));
	}));
}


AbstractClass * Habitat::Destination_For(FootClass const & foot, AbstractClass * target)
{
	if (target == NULL || !foot.TClass->HabitatTerms.IsLocked) {
		return(target);
	}
	if (foot.TClass->WildTraits.Behavior == WildRules::BEHAVIOR_ROD || foot.TClass->WildTraits.Behavior == WildRules::BEHAVIOR_DRIFT) {
		return(NULL);
	}
	Cell const cell = Cell_Of(target);
	if (Map.In_Radar(cell) && Allows(*foot.TClass, Map[cell])) {
		return(target);
	}
	if (target->RTTI != RTTI_CELL) {
		return(NULL);
	}
	Cell const spot = Nearest(*foot.TClass, cell, 3);
	return(spot != CELL_NONE && spot != foot.PositionCell ? &Map[spot] : NULL);
}


bool Habitat::Can_Hunt(TechnoClass const & hunter, AbstractClass * target)
{
	if (target == NULL || !hunter.TClass->HabitatTerms.IsLocked) {
		return(true);
	}
	Cell const cell = Cell_Of(target);
	if (Map.In_Radar(cell) && Allows(*hunter.TClass, Map[cell])) {
		return(true);
	}
	return(Is_In_Range(hunter, target));
}


bool Habitat::Is_In_Range(TechnoClass const & hunter, AbstractClass * target)
{
	return(hunter.Is_Weapon_Equipped() && hunter.In_Range(target, hunter.What_Weapon_Should_I_Use(target)));
}


void Habitat::Go_Home(FootClass & foot)
{
	Cell const home = foot.HabitatHome;
	Cell const here = foot.PositionCell;
	int const apart = std::max(std::abs(here.X - home.X), std::abs(here.Y - home.Y));
	if (home == Cell(0, 0)) {
		foot.Assign_Destination(NULL);
		return;
	}
	if (apart <= 2) {
		return;
	}
	Cell const middle((here.X + home.X) / 2, (here.Y + home.Y) / 2);
	if (!Allows(*foot.TClass, Map[home]) || !Territory(foot, middle, apart / 2 + 1 + DETOUR_CELLS).Includes(home)) {
		DebugString("[HABITAT] %s %d cannot get back to %d,%d and settles at %d,%d\n", foot.TClass->Name(), foot.Fetch_ID(), home.X, home.Y, here.X, here.Y);
		foot.HabitatHome = here;
		foot.Assign_Destination(NULL);
		return;
	}
	foot.Assign_Mission(MISSION_MOVE);
	foot.Assign_Destination(&Map[home]);
}


void Habitat::AI(FootClass & foot)
{
	if (!foot.TClass->HabitatTerms.IsLocked || !_IsReady || foot.IsInLimbo || foot.Strength <= 0) {
		return;
	}
	if (foot.RTTI == RTTI_UNIT && static_cast<UnitClass &>(foot).DeathCounter >= 0) {
		return;
	}
	if (Wildlife::Is_Drying(foot) || Is_In_Pod(foot)) {
		return;
	}
	if (Allows(*foot.TClass, *foot.Get_Cell_Ptr(), foot.IsOnBridge)) {
		foot.HabitatStray = 0;
		if (foot.TarCom != NULL && !Can_Hunt(foot, foot.TarCom)) {
			foot.Assign_Target(NULL);
			Go_Home(foot);
		}
		return;
	}

	if (foot.HabitatStray == 0) {
		DebugString("[HABITAT] violation: %s %d at %d,%d frame %d\n", foot.TClass->Name(), foot.Fetch_ID(), foot.PositionCell.X, foot.PositionCell.Y, (int)Frame);
	}
	foot.HabitatStray = std::min(foot.HabitatStray + 1, 30000);
	if (foot.HabitatStray < STRAY_GRACE || foot.HabitatStray % TICKS_PER_SECOND != 0) {
		return;
	}
	Cell const near_cell = Nearest(*foot.TClass, foot.PositionCell, 1);
	if (near_cell != CELL_NONE) {
		foot.Assign_Target(NULL);
		foot.Assign_Mission(MISSION_MOVE);
		foot.Assign_Destination(&Map[near_cell]);
		return;
	}
	int damage = std::max(1, foot.TClass->MaxStrength / STRAY_LIFE);
	foot.Take_Damage(damage, 0, Rule->C4Warhead, NULL, true);
}


void Habitat::Build(void)
{
	Sort_Cells();
	for (int index = Units.Count() - 1; index >= 0; index--) {
		Remove_Misplaced(Units[index]);
	}
	for (int index = Infantry.Count() - 1; index >= 0; index--) {
		Remove_Misplaced(Infantry[index]);
	}
}


void Habitat::Reset(void)
{
	_Cells.clear();
	_Stride = 0;
	_IsReady = false;
	_Digest = 0;
}


void Habitat::Post_Load(void)
{
	if (!_IsReady) {
		Sort_Cells();
	}
}


void Habitat::Serialize(SaveStreamClass & stream)
{
	if (stream.Version() < SaveStamps::Habitats) {
		if (stream.Is_Loading()) {
			Reset();
		}
		return;
	}
	int stride = _Stride;
	stream.Serialize(stride);
	if (stream.Is_Loading()) {
		Reset();
		if (stride < 0 || stride > MAP_CELL_W) {
			stream.Fail();
			return;
		}
		_Stride = stride;
		_Cells.resize(std::size_t(stride) * std::size_t(stride));
		_IsReady = true;
	}
	if (stride > 0) {
		stream.Serialize_Bytes(_Cells.data(), int(_Cells.size() * sizeof(CellKinds)));
	}
	if (stream.Is_Loading()) {
		Update_Digest();
	}
}


unsigned Habitat::CRC(void)
{
	return(_Digest);
}
