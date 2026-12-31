// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright 2026 OpenTS contributors
// See LICENSE.md for applicable additional terms and warranty disclaimers.

#include "always.h"
#include "badlandsflood.h"
#include "badlandsfloodruntime.h"

#include "_astar.h"
#include "_map.h"
#include "_rules.h"
#include "anim.h"
#include "astar.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "cheats.h"
#include "crc.h"
#include "globals.h"
#include "ground.hh"
#include "infantry.h"
#include "ion.h"
#include "isotype.h"
#include "isotype.hh"
#include "rules.h"
#include "scenario.h"
#include "sun.h"
#include "unit.h"
#include "inline.h"
#include "overtype.h"

#include <array>
#include <cstdlib>
#include <vector>

namespace BadlandsFlood {
namespace {

struct Crossing {
	Cell At;
	int Twin;
	std::array<int, SPEED_COUNT> Steps{};
};

State Pulse;
std::vector<int> Index;
std::vector<Crossing> Wash;
bool ExitsDirty = false;


bool Affected(SpeedType speed)
{
	return(speed >= SPEED_FIRST && speed < SPEED_COUNT && speed != SPEED_WINGED
		&& speed != SPEED_HOVER && speed != SPEED_FLOAT && speed != SPEED_AMPHIBIOUS);
}


Crossing * Find(Cell const & cell)
{
	if (Index.empty() || !Map.In_Radar(cell)) return nullptr;
	int const index = Map.Get_Cell_Zone_Index(cell);
	if (index < 0 || std::size_t(index) >= Index.size()) return nullptr;
	int const slot = Index[index];
	return slot < 0 ? nullptr : &Wash[slot];
}


bool Can_Cross(Cell const & from, Cell const & to, SpeedType speed)
{
	if (!Map.In_Radar(to) || !Map.In_Local_Radar(to)) return false;
	CellClass const & a = Map[from];
	CellClass const & b = Map[to];
	int const rise = b.Height - a.Height;
	if (rise != 0 && !(rise == 1 && a.Ramp) && !(rise == -1 && b.Ramp)) return false;
	LandType const land = b.Land_Type();
	if (land < 0 || land >= LAND_COUNT || land == LAND_WATER || land == LAND_BEACH || b.Cell_Building() || b.Cell_Solid_Terrain()
		|| (b.Overlay != OVERLAY_NONE && OverlayTypes[b.Overlay]->IsWall)) return false;
	return Ground[land].Cost[speed] > 0;
}


// Reverse breadth-first search ignores transient vehicles and infantry. Recheck them on arrival.
void Measure_Exits(SpeedType speed)
{
	std::vector<Cell> queue;
	for (Crossing & crossing : Wash) {
		crossing.Steps[speed] = 0;
		for (int d = FACING_FIRST; d < FACING_COUNT; ++d) {
			FacingType const dir = static_cast<FacingType>(d);
			Cell const next = Adjacent_Cell(crossing.At, dir);
			if (Can_Cross(crossing.At, next, speed) && (!Find(next) || Map[next].Is_Overlay_Low_Bridge())) {
				crossing.Steps[speed] = 1;
				queue.push_back(crossing.At);
				break;
			}
		}
	}
	for (std::size_t i = 0; i < queue.size(); ++i) {
		Cell const to = queue[i];
		int const steps = Find(to)->Steps[speed] + 1;
		for (int d = FACING_FIRST; d < FACING_COUNT; ++d) {
			FacingType const dir = static_cast<FacingType>(d);
			Crossing * from = Find(Adjacent_Cell(to, dir));
			if (from && !from->Steps[speed] && Can_Cross(from->At, to, speed)) {
				from->Steps[speed] = steps;
				queue.push_back(from->At);
			}
		}
	}
}


void Measure_All_Exits()
{
	for (SpeedType speed : {SPEED_FOOT, SPEED_TRACK, SPEED_WHEEL, SPEED_CREEP}) Measure_Exits(speed);
	ExitsDirty = false;
}


void Refresh_Zones()
{
	for (Crossing const & crossing : Wash) {
		CellClass & cell = Map[crossing.At];
		cell.Recalc_Passability();
		Map.CellZones[Map.Get_Cell_Zone_Index(crossing.At)].Passability = cell.Passability;
	}
	Map.Zone_Reset();
	Map.Reset_All_Subzones();
	Search.Invalidate_Walk_Memo();
}


void Route(FootClass * foot, bool changed)
{
	if (!foot || !foot->IsActive || foot->IsInLimbo || !foot->TClass || !foot->Locomotion
		|| !Affected(foot->TClass->Speed) || foot->IsFalling || foot->TClass->IsTrain) return;
	Cell const from = foot->PositionCell;
	bool const stranded = Is_Stranded(*foot);
	if ((!changed && !stranded) || foot->In_Air()) return;
	if (changed && (foot->NavCom || foot->Locomotion->Is_Moving() || stranded)) {
		// Keep the committed leg, mission, queue and harvester target.
		foot->Path[0] = FACING_NONE;
		foot->PathDelay = 0;
	}
	if (!stranded || foot->Is_Immobilized() || foot->Locomotion->Is_Moving_Now()
		|| foot->IsTethered || foot->Path[0] != FACING_NONE) return;
	SpeedType const speed = foot->TClass->Speed;
	int const distance = Find(from)->Steps[speed];
	if (!distance) return;
	for (int d = FACING_FIRST; d < FACING_COUNT; ++d) {
		FacingType const dir = static_cast<FacingType>(d);
		Cell const next = Adjacent_Cell(from, dir);
		Crossing const * crossing = Find(next);
		if (!Can_Cross(from, next, speed)) continue;
		if ((crossing && !Map[next].Is_Overlay_Low_Bridge() ? crossing->Steps[speed] : 0) != distance - 1) continue;
		if (foot->Can_Enter_Cell(&Map[next], dir, Map[from].Height, &Map[from]) != MOVE_OK) continue;
		// A flooded source is outside the destination's land zone. Supply one legal step directly.
		if (!foot->Locomotion->Is_Moving()) foot->Locomotion->Move_To(Map[next].Center_Coord());
		foot->Path[0] = dir;
		foot->Path[1] = FACING_NONE;
		foot->PathDelay = 0;
		break;
	}
}


void Damage_Stranded_Foot(FootClass * foot)
{
	if (!foot || !foot->IsActive || foot->IsInLimbo || foot->Strength <= 0 || !foot->TClass
		|| foot->In_Air() || !Is_Stranded(*foot)
		|| foot->Class_Of()->IsImmune || foot->Is_Iron_Curtained() || Cheats::Spares(foot)) return;
	int dmg = flood_damage(foot->TClass->MaxStrength);
	if (dmg <= 0) return;
	Coord const pos = foot->PositionCoord;
	ResultType const res = foot->Take_Damage(dmg, 0, Rule->C4Warhead, NULL, true, true);
	if (res != RESULT_NONE && res != RESULT_DESTROYED && Rule->SplashList.Count() > 0 && Rule->SplashList[0] != NULL) {
		new AnimClass(Rule->SplashList[0], pos + Coord(0, 0, 4));
	}
}


bool Building_In_Flood(BuildingClass const & b)
{
	if (!b.Class) return false;
	for (Cell const * off = b.Class->Occupy_List(true); off && *off != REFRESH_EOL; ++off) {
		if (Is_Closed(b.PositionCell + *off)) return true;
	}
	return false;
}


void Damage_Stranded()
{
	if (!Rule || !Rule->C4Warhead) return;
	std::vector<UnitClass *> units;
	for (int i = 0; i < Units.Count(); ++i) {
		UnitClass * u = Units[i];
		if (u && u->IsActive && !u->IsInLimbo && u->Strength > 0 && Is_Stranded(*u)) {
			units.push_back(u);
		}
	}
	std::vector<InfantryClass *> infantry;
	for (int i = 0; i < Infantry.Count(); ++i) {
		InfantryClass * inf = Infantry[i];
		if (inf && inf->IsActive && !inf->IsInLimbo && inf->Strength > 0 && Is_Stranded(*inf)) {
			infantry.push_back(inf);
		}
	}
	std::vector<BuildingClass *> buildings;
	for (int i = 0; i < Buildings.Count(); ++i) {
		BuildingClass * b = Buildings[i];
		if (b && b->IsActive && !b->IsInLimbo && b->Strength > 0 && !b->IsRubble && b->Class
			&& b->Class->Is_Mobile_Deployer() && !b->Class->IsImmune && !b->Class->IsIndestructible
			&& !b->Is_Iron_Curtained() && !Cheats::Spares(b) && Building_In_Flood(*b)) {
			buildings.push_back(b);
		}
	}
	for (UnitClass * u : units) Damage_Stranded_Foot(u);
	for (InfantryClass * inf : infantry) Damage_Stranded_Foot(inf);
	for (BuildingClass * b : buildings) {
		if (!b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->IsRubble || !b->Class
			|| b->Class->IsImmune || b->Class->IsIndestructible || b->Is_Iron_Curtained() || Cheats::Spares(b)) continue;
		int dmg = flood_damage(b->Class->MaxStrength);
		if (dmg <= 0) continue;
		Coord const pos = b->PositionCoord;
		ResultType const res = b->Take_Damage(dmg, 0, Rule->C4Warhead, NULL, true, true);
		if (res != RESULT_NONE && res != RESULT_DESTROYED && Rule->SplashList.Count() > 0 && Rule->SplashList[0] != NULL) {
			new AnimClass(Rule->SplashList[0], pos + Coord(0, 0, 4));
		}
	}
}

}


int Wet_Twin(CellClass const & cell)
{
	using Tiles = IsometricTileTypeClass;
	if (!cell.Is_Tile_Dry_River() || cell.ITType < 0 || cell.ITType >= IsometricTileTypes.Count()) return -1;
	auto const * dry = IsometricTileTypes[cell.ITType];
	if (!dry) return -1;
	bool const bed = dry->TileSetBaseID == Tiles::DryRiverSet;
	if (!bed && dry->TileSetBaseID != Tiles::DryShoreSet) return -1;
	int const first = bed ? Tiles::WaterSet : Tiles::ShorePieces;
	int const offset = cell.ITType - dry->TileSetBaseID;
	if (first < 0 || offset < 0 || offset >= (bed ? WATER_COUNT : SHORE_PIECES_COUNT)
		|| first + offset >= IsometricTileTypes.Count()) return -1;
	auto const * wet = IsometricTileTypes[first + offset];
	if (!wet || wet->TileSetBaseID != first) return -1;
	auto const * a = static_cast<IsoTileSet const *>(dry->Get_Image_Data());
	auto const * b = static_cast<IsoTileSet const *>(wet->Get_Image_Data());
	if (!a || !b || a->Map_Width() != b->Map_Width() || a->Map_Height() != b->Map_Height()
		|| cell.SubTile >= a->Tile_Count()) return -1;
	auto const * slot = a->Fetch_Record_Pointer_Unsafe(cell.SubTile);
	auto const * twin = b->Fetch_Record_Pointer_Unsafe(cell.SubTile);
	return slot && twin && channel(true, slot->TileType, twin->TileType) ? first + offset : -1;
}


void Reset()
{
	Pulse = {};
	Index.clear();
	Wash.clear();
	ExitsDirty = false;
}


void Rebuild_Channel_Map()
{
	Index.clear();
	Wash.clear();
	ExitsDirty = false;
	if (!Scen || Scen->Theater != THEATER_BADLANDS) {
		Pulse = {};
		return;
	}
	Index.assign(Map.CellZoneCount, -1);
	Map.Reset_Iterator();
	for (CellClass * cell = Map.Iterate(); cell; cell = Map.Iterate()) {
		if (!Map.In_Radar(cell->CellID)) continue;
		int const twin = Wet_Twin(*cell);
		if (twin < 0) continue;
		int const index = Map.Get_Cell_Zone_Index(cell->CellID);
		if (index < 0 || index >= Map.CellZoneCount) continue;
		Index[index] = static_cast<int>(Wash.size());
		Wash.push_back({cell->CellID, twin});
	}
	Measure_All_Exits();
}


// A wall, destroyed bridge or new obstruction can change which bank is reachable.
// Coalesce any number of terrain edits into one search before the next evacuation.
void Invalidate_Exits(Cell const & cell)
{
	if (!Pulse.closed() || Wash.empty() || ExitsDirty) return;
	ExitsDirty = Find(cell) != nullptr;
	for (int d = FACING_FIRST; !ExitsDirty && d < FACING_COUNT; ++d) {
		FacingType const dir = static_cast<FacingType>(d);
		ExitsDirty = Find(Adjacent_Cell(cell, dir)) != nullptr;
	}
}


void Advance_Tick()
{
	bool const badlands = Scen && Scen->Theater == THEATER_BADLANDS;
	if (badlands && (ScenarioInit || Scen->IsReadingScenario)) return;
	State const before = Pulse;
	Pulse = advance(before, badlands, badlands ? IonStormClass::Sim_Rain_Level() : 0);
	if (!badlands || Wash.empty()) return;
	if (water_level(before) != Water_Level()) {
		for (Crossing const & crossing : Wash) Map[crossing.At].Register_For_Redraw();
	}
	bool const changed = before.closed() != Pulse.closed();
	if (changed) {
		if (Pulse.closed()) Rebuild_Channel_Map();
		Refresh_Zones();
	}
	if (Pulse.closed() && ExitsDirty) Measure_All_Exits();
	if (damage_tick(Pulse)) Damage_Stranded();
	if (changed || Pulse.closed()) {
		for (int i = 0; i < Units.Count(); ++i) Route(Units[i], changed);
		for (int i = 0; i < Infantry.Count(); ++i) Route(Infantry[i], changed);
	}
}


std::uint32_t Snapshot() { return snapshot(Pulse); }
void Compute_CRC(CRCEngine & crc) { crc(static_cast<int>(Snapshot())); }
int Water_Level() { return water_level(Pulse); }


void Restore(std::uint32_t word)
{
	Pulse = {};
	bool const valid = restore(word, Pulse);
	Rebuild_Channel_Map();
	if ((!valid || Pulse.closed()) && !Wash.empty()) Refresh_Zones();
}


int Draw_Twin(Cell const & cell)
{
	Crossing const * crossing = Find(cell);
	return crossing ? crossing->Twin : -1;
}


bool Is_Stranded(FootClass const & foot)
{
	return Pulse.closed() && !foot.IsOnBridge && foot.In_Which_Layer() == LAYER_GROUND
		&& foot.HeightAGL >= 0 && Is_Closed(foot.PositionCell)
		&& Affected(foot.TClass->Speed) && !foot.TClass->IsTrain;
}


bool Is_Channel_Cell(Cell const & cell) { return Find(cell) != nullptr; }
bool Is_Closed(Cell const & cell)
{
	return Pulse.closed() && Is_Channel_Cell(cell) && !Map[cell].Is_Overlay_Low_Bridge();
}


bool Blocks_Move(Cell const & from, Cell const & to, SpeedType loco, bool on_bridge_from, bool on_bridge_to, bool same_occupied_site)
{
	if (!Pulse.closed() || !Affected(loco) || on_bridge_to || !Is_Closed(to)) return false;
	auto site = [loco](Cell const & cell, bool deck) -> Site {
		if (deck) return {Surface::BridgeDeck};
		Crossing const * crossing = Find(cell);
		return crossing && !Map[cell].Is_Overlay_Low_Bridge() ? Site{Surface::Channel, crossing->Steps[loco]} : Site{};
	};
	return blocks(Pulse, site(from, on_bridge_from), site(to, false), same_occupied_site && from == to);
}


bool Blocks_Entry(FootClass const & foot, CellClass const & to, CellClass const * source, int height, bool deck)
{
	if (!Pulse.closed() || !Affected(foot.TClass->Speed) || !Is_Closed(to.CellID)) return false;
	if (deck && to.IsBridgeTraversable) return false;
	if (foot.IsInLimbo || !foot.Locomotion || foot.In_Air() || !Is_Stranded(foot)) return true;
	Cell const occupied = foot.PositionCell;
	Cell const from = source ? source->CellID : occupied;
	bool const from_deck = source && height >= 0 ? source->IsUnderBridge && height > source->Height + 1 : foot.IsOnBridge;
	if (std::abs(from.X - to.CellID.X) > 1 || std::abs(from.Y - to.CellID.Y) > 1) return true;
	return Blocks_Move(from, to.CellID, foot.TClass->Speed, from_deck, false, occupied == to.CellID && !foot.IsOnBridge);
}

}
