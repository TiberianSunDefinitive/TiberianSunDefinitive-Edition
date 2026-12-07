/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "benchplay.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "aircraft.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "factory.h"
#include "fly.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "ini.h"
#include "observerview.h"
#include "rules.h"
#include "saveload.h"
#include "super.h"
#include "suprtype.h"
#include "tactical.h"
#include "unit.h"
#include "unittype.h"

#include <algorithm>
#include <cstdio>
#include <vector>


namespace {

struct PlayOrder
{
	char Type[32];
	int X, Y, Frame;
	UnitClass * Unit;
};

std::vector<PlayOrder> _Supers;
std::vector<PlayOrder> _Foes;
std::vector<PlayOrder> _Deploys;
std::vector<PlayOrder> _Owns;
std::vector<PlayOrder> _Rows;		// Row<n>=TYPE:x:y:frame: one of TYPE for every house, side by side across the screen, to compare house colours.
int _WatchFrame = -1;		// WatchAt=frame:n: on that frame a spectator watches the n-th house it can watch (pictures of the switcher).
int _WatchIndex = 0;
int _RowReach = 0;		// RowReach=n: a colour row moves a thing up to n cells down or up the screen to level ground.
int _LogEvery = 0;
bool _HtolTest = false;
int _HtolStage = 0;
int _HtolTimer = 0;
int _HtolMaxRoll = 0;
int _HtolLastPhase = -1;
bool _HtolSawStrafe = false;
bool _HtolSawDownwind = false;
bool _HtolSawBase = false;
bool _HtolSawFinal = false;
bool _HtolSawRollout = false;
bool _HtolSawLoseOrbit = false;
bool _HtolSaved = false;
bool _HtolLoaded = false;
bool _HtolSpawnedOrca = false;
bool _HtolSpawnedFoe = false;
Coord _HtolRollOrigin = COORD_NONE;

// Go<n>=TYPE:fromX:fromY:toX:toY:frame (bench only): a unit, soldier or aircraft of the local house made at frame 10
// near from and given a move order to the cell at frame, through the same Move_Order a click uses.
struct GoOrder
{
	char Type[32];
	int FromX, FromY, ToX, ToY, Frame;
	FootClass * Unit;
	int LastCode;
	bool Rival;
};
std::vector<GoOrder> _Goes;

// Run<n>= is Go<n>= for a unit of the rival house; Run orders follow the Go orders in the list Again and Hunt index.
// Hunt<n>=chaser:target:frame (bench only): the chaser gets an attack order on the target at frame.
struct HuntOrder
{
	int Chaser, Target, Frame;
};
std::vector<HuntOrder> _Hunts;

// Again<n>=goIndex:toX:toY:frame (bench only): the Go<goIndex> unit gets a new move order to the cell at frame, as a
// repeated click would give it.
struct AgainOrder
{
	int Go, ToX, ToY, Frame;
};
std::vector<AgainOrder> _Agains;


void Read_Orders(INIClass const & ini, char const * prefix, std::vector<PlayOrder> & orders)
{
	orders.clear();
	for (int index = 0; index < 16; index++) {
		char key[32];
		char text[96];
		std::snprintf(key, sizeof(key), "%s%d", prefix, index);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		PlayOrder order = {};
		if (text[0] != '\0' && std::sscanf(text, "%31[^:]:%d:%d:%d", order.Type, &order.X, &order.Y, &order.Frame) == 4) {
			orders.push_back(order);
		}
	}
}


HouseClass * Rival_House(void)
{
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass * house = Houses[index];
		if (house != NULL && house != PlayerPtr && !house->IsObserver && !house->Class->IsMultiplayPassive && (PlayerPtr == NULL || !PlayerPtr->Is_Ally(house))) {
			return(house);
		}
	}
	return(NULL);
}


// Makes a vehicle or soldier of the named type for the house on the cell, or on the nearest free one.
/*
**	A level site for a colour row: the footprint and a ring of one cell around it on one height,
**	with no slope, and the footprint free to build on. The rows are for judging colours, so a
**	thing half behind a cliff edge or tilted on a slope is no use.
*/
bool Level_Site(Cell const & at, int width, int height)
{
	if (!Map.In_Local_Radar(at)) {
		return(false);
	}
	int const level = Map[at].Height;
	for (int y = -1; y <= height; y++) {
		for (int x = -1; x <= width; x++) {
			Cell const cell(at.X + x, at.Y + y);
			if (!Map.In_Local_Radar(cell)) return(false);
			CellClass const & here = Map[cell];
			if (here.Height != level || here.Ramp != 0) return(false);
			bool const inside = x >= 0 && y >= 0 && x < width && y < height;
			if (inside && !here.Is_Clear_To_Build(SPEED_TRACK)) return(false);
		}
	}
	return(true);
}


/*
**	Where a colour row puts one house's thing: the cell asked for when it is level, else the
**	nearest level one in the same screen column (one cell along x and y moves it straight down
**	the screen), up to `reach` cells either way. Falls back to the cell asked for.
*/
Cell Row_Site(Cell const & want, int width, int height, int reach)
{
	for (int step = 0; step <= reach; step++) {
		for (int sign = 1; sign >= -1; sign -= 2) {
			Cell const cell(want.X + sign * step, want.Y + sign * step);
			if (Level_Site(cell, width, height)) {
				return(cell);
			}
			if (step == 0) break;
		}
	}
	return(want);
}


TechnoClass * Make_Techno(char const * name, HouseClass * house, Cell const & want)
{
	TechnoTypeClass const * type = NULL;
	UnitType const unit = UnitTypeClass::From_Name(name);
	if (unit != UNIT_NONE) {
		type = UnitTypes[(int)unit];
	} else {
		InfantryType const infantry = InfantryTypeClass::From_Name(name);
		if (infantry != INFANTRY_NONE) {
			type = InfantryTypes[(int)infantry];
		}
	}
	if (type == NULL) {
		AircraftType const craft = AircraftTypeClass::From_Name(name);
		if (craft != AIRCRAFT_NONE) {
			type = AircraftTypes[(int)craft];
		}
	}
	if (type == NULL || house == NULL) {
		return(NULL);
	}
	for (int ring = 0; ring < 6; ring++) {
		for (int dy = -ring; dy <= ring; dy++) {
			for (int dx = -ring; dx <= ring; dx++) {
				if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
				TechnoClass * techno = (TechnoClass *)type->Create_One_Of(house);
				if (techno == NULL) {
					return(NULL);
				}
				if (techno->Unlimbo(Coord(Cell(want.X + dx, want.Y + dy), 0), DIR_SE)) {
					return(techno);
				}
				delete techno;
			}
		}
	}
	return(NULL);
}


void Log_State(void)
{
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass const * techno = Technos[index];
		if (techno == NULL || techno->IsInLimbo || !techno->Is_Foot() || techno->RTTI == RTTI_AIRCRAFT || !techno->Is_Weapon_Equipped()) continue;
		FootClass const * foot = (FootClass const *)techno;
		Cell const at = techno->Center_Coord().As_Cell();
		Cell const aim = techno->TarCom != NULL ? techno->TarCom->Center_Coord().As_Cell() : Cell(-1, -1);
		DebugString("[BENCHPLAY] frame=%d %s %s #%d at=%d,%d mission=%d stance=%d strength=%d target=%d,%d moving=%d\n", (int)Frame,
			techno->House == PlayerPtr ? "own" : "other", techno->Class_Of()->Name(), techno->Fetch_ID(), (int)at.X, (int)at.Y,
			(int)techno->Get_Mission(), (int)foot->Stance, techno->Strength, (int)aim.X, (int)aim.Y, (int)(foot->NavCom != NULL));
	}
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass const * unit = Units[index];
		if (unit == NULL || unit->IsInLimbo || !unit->Class->IsToHarvest) continue;
		Cell const at = unit->Center_Coord().As_Cell();
		Cell const go = unit->NavCom != NULL ? unit->NavCom->Center_Coord().As_Cell() : Cell(-1, -1);
		Cell const field = unit->Get_Harvest_Field();
		DebugString("[BENCHPLAY] frame=%d harvester #%d at=%d,%d mission=%d dest=%d,%d field=%d,%d load=%d\n", (int)Frame, unit->Fetch_ID(),
			(int)at.X, (int)at.Y, (int)unit->Get_Mission(), (int)go.X, (int)go.Y, (int)field.X, (int)field.Y, (int)(unit->Tiberium_Load() * 100.0));
	}
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || building->House != PlayerPtr || building->IsInLimbo || !building->Is_Weapon_Equipped()) continue;
		Cell const at = building->Center_Coord().As_Cell();
		Cell const aim = building->TarCom != NULL ? building->TarCom->Center_Coord().As_Cell() : Cell(-1, -1);
		DebugString("[BENCHPLAY] frame=%d structure %s at=%d,%d mission=%d status=%d target=%d,%d arm=%d\n", (int)Frame, building->Class->Name(),
			(int)at.X, (int)at.Y, (int)building->Get_Mission(), building->Status, (int)aim.X, (int)aim.Y, (int)building->Arm.Value());
		for (int other = 0; other < Technos.Count(); other++) {
			TechnoClass * techno = Technos[other];
			if (techno == NULL || techno->IsInLimbo || techno->RTTI == RTTI_BUILDING || building->House->Is_Ally(techno)) continue;
			int const distance = building->Distance_To(techno);
			if (distance > 20 * CELL_LEPTON) continue;
			Cell const there = techno->Center_Coord().As_Cell();
			DebugString("[BENCHPLAY]   foe %s at=%d,%d dist=%d inrange=%d canfire=%d\n", techno->Class_Of()->Name(), (int)there.X, (int)there.Y, distance,
				(int)building->In_Range(techno, 0), (int)building->Can_Fire(techno, 0));
		}
	}
	for (int index = 0; index < Aircraft.Count(); index++) {
		AircraftClass const * craft = Aircraft[index];
		if (craft == NULL || craft->IsInLimbo || !SuperClass::Is_Support_Loaner(craft)) continue;
		Coord const at = craft->Center_Coord();
		Cell const aim = craft->TarCom != NULL ? craft->TarCom->Center_Coord().As_Cell() : Cell(-1, -1);
		DebugString("[BENCHPLAY] frame=%d craft %s #%d at=%d,%d cell=%d,%d local=%d mission=%d status=%d ammo=%d target=%d,%d\n", (int)Frame,
			craft->Class->Name(), craft->Fetch_ID(), at.X, at.Y, (int)at.As_Cell().X, (int)at.As_Cell().Y, (int)Map.In_Local_Radar(at.As_Cell()),
			(int)craft->Get_Mission(), craft->Status, craft->Ammo, (int)aim.X, (int)aim.Y);
	}
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass const * unit = Units[index];
		if (unit == NULL || unit->IsInLimbo || !unit->Class->IsTrain) continue;
		Coord const at = unit->Center_Coord();
		DebugString("[BENCHPLAY] frame=%d train %s #%d at=%d,%d cell=%d,%d next=%d following=%d tube=%d speed=%d mission=%d\n", (int)Frame,
			unit->Class->Name(), unit->Fetch_ID(), at.X, at.Y, (int)at.As_Cell().X, (int)at.As_Cell().Y,
			unit->FollowingMe != NULL ? unit->FollowingMe->Fetch_ID() : -1, (int)unit->IsFollowing, (int)unit->CurrentTube,
			(int)(unit->Speed * 100.0), (int)unit->Get_Mission());
	}
}

}


void Benchplay_Configure(INIClass const & ini)
{
	Read_Orders(ini, "Super", _Supers);
	Read_Orders(ini, "Foe", _Foes);
	Read_Orders(ini, "Deploy", _Deploys);
	Read_Orders(ini, "Own", _Owns);
	Read_Orders(ini, "Row", _Rows);
	_RowReach = std::clamp(ini.Get_Int("Benchmark", "RowReach", 0), 0, 8);
	char watch[32] = {};
	ini.Get_String("Benchmark", "WatchAt", "", watch, sizeof(watch));
	if (watch[0] == 0 || sscanf(watch, "%d:%d", &_WatchFrame, &_WatchIndex) != 2) {
		_WatchFrame = -1;
	}
	_Goes.clear();
	for (int rival = 0; rival < 2; rival++) {
		for (int index = 0; index < 16; index++) {
			char key[32];
			char text[96];
			std::snprintf(key, sizeof(key), rival ? "Run%d" : "Go%d", index);
			ini.Get_String("Benchmark", key, "", text, sizeof(text));
			GoOrder order = {};
			if (text[0] != '\0' && std::sscanf(text, "%31[^:]:%d:%d:%d:%d:%d", order.Type, &order.FromX, &order.FromY, &order.ToX, &order.ToY, &order.Frame) == 6) {
				order.LastCode = -1;
				order.Rival = rival != 0;
				_Goes.push_back(order);
			}
		}
	}
	_Hunts.clear();
	for (int index = 0; index < 16; index++) {
		char key[32];
		char text[96];
		std::snprintf(key, sizeof(key), "Hunt%d", index);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		HuntOrder order = {};
		if (text[0] != '\0' && std::sscanf(text, "%d:%d:%d", &order.Chaser, &order.Target, &order.Frame) == 3) {
			_Hunts.push_back(order);
		}
	}
	_Agains.clear();
	for (int index = 0; index < 16; index++) {
		char key[32];
		char text[96];
		std::snprintf(key, sizeof(key), "Again%d", index);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		AgainOrder order = {};
		if (text[0] != '\0' && std::sscanf(text, "%d:%d:%d:%d", &order.Go, &order.ToX, &order.ToY, &order.Frame) == 4) {
			_Agains.push_back(order);
		}
	}
	_LogEvery = std::max(0, ini.Get_Int("Benchmark", "PlayLog", 0));
	_HtolTest = ini.Get_Bool("Benchmark", "HtolTest", false);
	_HtolStage = 0;
	_HtolTimer = 0;
	_HtolMaxRoll = 0;
	_HtolLastPhase = -1;
	_HtolSawStrafe = false;
	_HtolSawDownwind = false;
	_HtolSawBase = false;
	_HtolSawFinal = false;
	_HtolSawRollout = false;
	_HtolSawLoseOrbit = false;
	_HtolSaved = false;
	_HtolLoaded = false;
	_HtolSpawnedOrca = false;
	_HtolSpawnedFoe = false;
	_HtolRollOrigin = COORD_NONE;
}

static BuildingClass * Htol_Find_Strip(HouseClass * house)
{
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * b = Buildings[i];
		if (b != NULL && b->IsActive && !b->IsInLimbo && b->House == house && b->Class->IsAirstrip) {
			return(b);
		}
	}
	return(NULL);
}

static AircraftClass * Htol_Find_Firehawk(HouseClass * house)
{
	for (int i = 0; i < Aircraft.Count(); i++) {
		AircraftClass * a = Aircraft[i];
		if (a != NULL && a->IsActive && !a->IsInLimbo && a->House == house && a->Class->IsHTOL) {
			return(a);
		}
	}
	return(NULL);
}

static Cell Htol_Find_Build_Cell(HouseClass * house, BuildingTypeClass const * btype, Cell const & center, bool check_proximity)
{
	if (house == NULL || btype == NULL) return(CELL_NONE);
	int const w = btype->Width();
	int const h = btype->Height();
	for (int pass = 0; pass < 2; pass++) {
		bool const require_level = (pass == 0);
		for (int ring = 0; ring <= 24; ring++) {
			for (int dy = -ring; dy <= ring; dy++) {
				for (int dx = -ring; dx <= ring; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
					Cell const pos(center.X + dx, center.Y + dy);
					if (!Map.In_Local_Radar(pos)) continue;
					if (require_level && !Level_Site(pos, w, h)) continue;
					if (!btype->Legal_Placement(pos, house)) continue;
					if (check_proximity && !Map.Passes_Proximity_Check(btype, house->Class->House, btype->Occupy_List(true), pos)) continue;
					return(pos);
				}
			}
		}
	}
	return(CELL_NONE);
}

static BuildingClass * Htol_Place_Instant_Building(HouseClass * house, char const * name, Cell fallback = CELL_NONE)
{
	StructType const id = BuildingTypeClass::From_Name(name);
	if (id == STRUCT_NONE || house == NULL) return(NULL);
	BuildingTypeClass const * btype = BuildingTypes[(int)id];
	BuildingClass * b = (BuildingClass *)btype->Create_One_Of(house);
	if (b == NULL) return(NULL);
	Cell anchor = fallback;
	if (anchor == CELL_NONE) {
		anchor = (house->ConYards.Count() > 0)
			? house->ConYards[0]->Center_Coord().As_Cell()
			: Cell(Map.LocalRect.X + Map.LocalRect.Width / 2, Map.LocalRect.Y + Map.LocalRect.Height / 2);
	}
	Cell cell = CELL_NONE;
	if (fallback != CELL_NONE && Map.In_Local_Radar(fallback) && Level_Site(fallback, btype->Width(), btype->Height()) && btype->Legal_Placement(fallback, house)) {
		cell = fallback;
	} else {
		cell = Htol_Find_Build_Cell(house, btype, anchor, false);
	}
	if (cell == CELL_NONE && fallback != CELL_NONE) {
		cell = fallback;
	}
	ScenarioInit++;
	bool const ok = (cell != CELL_NONE) && b->Unlimbo(cell.As_Coord(), DIR_N);
	ScenarioInit--;
	if (!ok) {
		delete b;
		return(NULL);
	}
	return(b);
}

static void Step_Htol_Bench(void)
{
	if (PlayerPtr == NULL || Frame < 15 || _HtolStage >= 8) return;

	StructType const gaairs_id = BuildingTypeClass::From_Name("GAAIRS");
	AircraftType const fhawk_id = AircraftTypeClass::From_Name("FIREHAWK");
	AircraftType const orca_id = AircraftTypeClass::From_Name("ORCA");
	if (gaairs_id == STRUCT_NONE || fhawk_id == AIRCRAFT_NONE) {
		if (_HtolStage == 0) {
			DebugString("[HTOLTEST] ERROR missing types gaairs=%d firehawk=%d\n", (int)gaairs_id, (int)fhawk_id);
			_HtolStage = 99;
		}
		return;
	}
	BuildingTypeClass const * gaairs = BuildingTypes[(int)gaairs_id];
	AircraftTypeClass const * fhawk_type = AircraftTypes[(int)fhawk_id];
	AircraftTypeClass const * orca_type = (orca_id != AIRCRAFT_NONE) ? AircraftTypes[(int)orca_id] : NULL;

	if (_HtolStage == 0) {
		if (PlayerPtr->ConYards.Count() == 0) {
			for (int i = 0; i < Units.Count(); i++) {
				UnitClass * u = Units[i];
				if (u != NULL && u->IsActive && !u->IsInLimbo && u->House == PlayerPtr && u->Class->DeploysInto != NULL) {
					if (u->Get_Mission() != MISSION_UNLOAD) {
						u->Assign_Mission(MISSION_UNLOAD);
					}
					return;
				}
			}
			Htol_Place_Instant_Building(PlayerPtr, "GACNST",
				Cell(Map.LocalRect.X + Map.LocalRect.Width / 2, Map.LocalRect.Y + Map.LocalRect.Height / 2));
			return;
		}
		BuildingClass * yard = PlayerPtr->ConYards[0];
		if (yard == NULL || yard->Get_Mission() == MISSION_CONSTRUCTION) {
			return;
		}
		int const pre_radar = PlayerPtr->Can_Build(gaairs, false, false);
		PlayerPtr->Refund_Money(25000);
		Cell const cy = yard->Center_Coord().As_Cell();
		Htol_Place_Instant_Building(PlayerPtr, "GAPOWR", Cell(cy.X - 4, cy.Y));
		Htol_Place_Instant_Building(PlayerPtr, "GAPOWR", Cell(cy.X + 4, cy.Y));
		BuildingClass * radr = Htol_Place_Instant_Building(PlayerPtr, "GARADR", Cell(cy.X, cy.Y - 4));
		BuildingClass * pad = Htol_Place_Instant_Building(PlayerPtr, "GAHPAD", Cell(cy.X - 4, cy.Y + 4));
		PlayerPtr->Recalc_Power_Drain();
		PlayerPtr->Recalc_Radar_Availability();
		int const with_radar = PlayerPtr->Can_Build(gaairs, false, false);
		int const pre_strip_fhawk = PlayerPtr->Can_Build(fhawk_type, false, false);
		int const begin_strip = (int)PlayerPtr->Begin_Production(RTTI_BUILDINGTYPE, (int)gaairs_id);
		if (TacticalMap != NULL) {
			TacticalMap->Set_Tactical_Position(yard->Center_Coord());
		}
		DebugString("[HTOLTEST] stage=0 frame=%d radr=%d pad=%d pre_radar=%d with_radar=%d pre_strip_fhawk=%d begin_gaairs=%d\n",
			(int)Frame, (int)(radr != NULL), (int)(pad != NULL), pre_radar, with_radar, pre_strip_fhawk, begin_strip);
		_HtolStage = 1;
		_HtolTimer = 0;
		return;
	}

	if (_HtolStage == 1) {
		_HtolTimer++;
		FactoryClass * bf = PlayerPtr->Fetch_Factory(RTTI_BUILDINGTYPE, (int)gaairs_id);
		if (bf != NULL && bf->Has_Completed() && bf->Get_Object() != NULL) {
			BuildingClass * pending = (BuildingClass *)bf->Get_Object();
			Cell const cy = PlayerPtr->ConYards.Count() > 0
				? PlayerPtr->ConYards[0]->Center_Coord().As_Cell()
				: Cell(Map.LocalRect.X + Map.LocalRect.Width / 2, Map.LocalRect.Y + Map.LocalRect.Height / 2);
			Cell const loc = Htol_Find_Build_Cell(PlayerPtr, pending->Class, cy, true);
			bool const placed = (loc != CELL_NONE) && PlayerPtr->Place_Object(RTTI_BUILDING, loc);
			BuildingClass * strip = Htol_Find_Strip(PlayerPtr);
			if (strip != NULL) {
				if (TacticalMap != NULL) {
					TacticalMap->Set_Tactical_Position(strip->Center_Coord());
				}
				int const img_ok = (strip->Class->Get_Image_Data() != NULL) ? 1 : 0;
				int const bld_ok = (strip->Class->Get_Buildup_Data() != NULL) ? 1 : 0;
				int const cam_ok = (strip->Class->Get_Cameo_Data() != NULL) ? 1 : 0;
				// Pool isolation: fill helipad with 1 ORCA, confirm FIREHAWK slot remains open.
				if (orca_type != NULL && !_HtolSpawnedOrca) {
					_HtolSpawnedOrca = true;
					Cell const near_base = PlayerPtr->ConYards.Count() > 0 ? PlayerPtr->ConYards[0]->Center_Coord().As_Cell() : Cell(20, 20);
					TechnoClass * orca = Make_Techno("ORCA", PlayerPtr, near_base);
					if (orca != NULL) {
						orca->Enter_Idle_Mode();
					}
				}
				int const orca_full = (orca_type != NULL) ? (int)PlayerPtr->Is_Pad_Aircraft_Full(orca_type) : -1;
				int const fhawk_full = (int)PlayerPtr->Is_Pad_Aircraft_Full(fhawk_type);
				int const can_fhawk = PlayerPtr->Can_Build(fhawk_type, false, false);
				int const begin_fhawk = (int)PlayerPtr->Begin_Production(RTTI_AIRCRAFTTYPE, (int)fhawk_id);
				DebugString("[HTOLTEST] stage=1 frame=%d placed_gaairs=%d cell=%d,%d img=%d buildup=%d cameo=%d pads=%d strips=%d orca_full=%d fhawk_full=%d can_fhawk=%d begin_fhawk=%d\n",
					(int)Frame, (int)placed, (int)loc.X, (int)loc.Y, img_ok, bld_ok, cam_ok,
					PlayerPtr->Pads_Owned(), PlayerPtr->Airstrips_Owned(),
					orca_full, fhawk_full, can_fhawk, begin_fhawk);
				_HtolStage = 2;
				_HtolTimer = 0;
			} else if (loc == CELL_NONE || _HtolTimer > 1500) {
				DebugString("[HTOLTEST] ERROR frame=%d stage=1 could not place GAAIRS loc=%d,%d placed=%d\n",
					(int)Frame, (int)loc.X, (int)loc.Y, (int)placed);
				_HtolStage = 99;
			}
		} else if (_HtolTimer > 1500) {
			DebugString("[HTOLTEST] ERROR frame=%d stage=1 gaairs production timeout\n", (int)Frame);
			_HtolStage = 99;
		}
		return;
	}

	if (_HtolStage == 2) {
		_HtolTimer++;
		FactoryClass * af = PlayerPtr->Fetch_Factory(RTTI_AIRCRAFTTYPE, (int)fhawk_id);
		if (af != NULL && af->Has_Completed()) {
			PlayerPtr->Place_Object(RTTI_AIRCRAFT, CELL_NONE);
		}
		AircraftClass * fhawk = Htol_Find_Firehawk(PlayerPtr);
		BuildingClass * strip = Htol_Find_Strip(PlayerPtr);
		if (fhawk != NULL && strip != NULL) {
			int const full_2nd = (int)PlayerPtr->Is_Pad_Aircraft_Full(fhawk_type);
			int const begin_2nd = (int)PlayerPtr->Begin_Production(RTTI_AIRCRAFTTYPE, (int)fhawk_id);
			Cell const sc = strip->Center_Coord().As_Cell();
			Cell const foe_cell(std::min(115, (int)sc.X + 4), std::min(115, (int)sc.Y + 14));
			TechnoClass * foe = NULL;
			if (!_HtolSpawnedFoe) {
				_HtolSpawnedFoe = true;
				foe = Htol_Place_Instant_Building(Rival_House(), "NAPOWR", foe_cell);
				if (foe == NULL) {
					foe = Make_Techno("MCV", Rival_House(), foe_cell);
				}
			}
			DebugString("[HTOLTEST] stage=2 frame=%d fhawk_spawn id=%d agl=%d dir=%d ammo=%d radio=%d full_2nd=%d begin_2nd=%d foe=%d\n",
				(int)Frame, fhawk->Fetch_ID(), fhawk->HeightAGL, (int)fhawk->PrimaryFacing.Current().As_Dir256(),
				fhawk->Ammo, (int)(fhawk->In_Radio_Contact() != NULL), full_2nd, begin_2nd, (int)(foe != NULL));
			if (foe != NULL) {
				_HtolRollOrigin = fhawk->Center_Coord();
				fhawk->Assign_Target(foe);
				fhawk->Assign_Mission(MISSION_ATTACK);
				_HtolStage = 3;
				_HtolTimer = 0;
			} else {
				DebugString("[HTOLTEST] ERROR frame=%d stage=2 could not spawn foe\n", (int)Frame);
				_HtolStage = 99;
			}
		} else if (_HtolTimer > 1800) {
			DebugString("[HTOLTEST] ERROR frame=%d stage=2 firehawk build timeout fhawk=%p strip=%p\n", (int)Frame, fhawk, strip);
			_HtolStage = 99;
		}
		return;
	}

	AircraftClass * fhawk = Htol_Find_Firehawk(PlayerPtr);
	BuildingClass * strip = Htol_Find_Strip(PlayerPtr);
	if (fhawk == NULL) {
		DebugString("[HTOLTEST] ERROR frame=%d stage=%d firehawk missing\n", (int)Frame, _HtolStage);
		_HtolStage = 99;
		return;
	}
	if (TacticalMap != NULL && (_HtolStage == 3 || _HtolStage == 4 || _HtolStage == 6 || _HtolStage == 7)) {
		TacticalMap->Set_Tactical_Position(fhawk->Center_Coord());
	}
	FlyLocomotionClass * fly = dynamic_cast<FlyLocomotionClass *>(fhawk->Locomotion.GetInterfacePtr());
	int const phase = (fly != NULL) ? (int)fly->HTOL_Phase() : -1;
	if (phase != _HtolLastPhase) {
		_HtolLastPhase = phase;
		DebugString("[HTOLTEST] frame=%d stage=%d phase=%d agl=%d ammo=%d dir=%d orbit=%d mission=%d\n",
			(int)Frame, _HtolStage, phase, fhawk->HeightAGL, fhawk->Ammo,
			(int)fhawk->PrimaryFacing.Current().As_Dir256(), fly ? (int)fly->Is_HTOL_Orbiting() : -1, (int)fhawk->Get_Mission());
	}

	if (_HtolStage == 3) {
		if (phase == HTOL_TAKEOFF_ROLL && fhawk->HeightAGL == 0 && _HtolRollOrigin != COORD_NONE) {
			int const d = ::Distance(Point2D(_HtolRollOrigin), Point2D(fhawk->Center_Coord()));
			if (d > _HtolMaxRoll) _HtolMaxRoll = d;
		}
		if (fhawk->Is_Strafe() && fhawk->Ammo < fhawk->Class->MaxAmmo) _HtolSawStrafe = true;
		if (phase == HTOL_DOWNWIND) _HtolSawDownwind = true;
		if (phase == HTOL_BASE) _HtolSawBase = true;
		if (phase == HTOL_FINAL_GLIDE) _HtolSawFinal = true;
		if (phase == HTOL_ROLLOUT) _HtolSawRollout = true;

		_HtolTimer++;
		if (_HtolSawStrafe && fhawk->HeightAGL == 0 && fhawk->Contact_With_Whom() == strip &&
			fhawk->Ammo == fhawk->Class->MaxAmmo) {
			DebugString("[HTOLTEST] stage=3 frame=%d cycle_done max_roll=%d strafe=%d downwind=%d base=%d final=%d rollout=%d rearmed=%d\n",
				(int)Frame, _HtolMaxRoll, (int)_HtolSawStrafe, (int)_HtolSawDownwind,
				(int)_HtolSawBase, (int)_HtolSawFinal, (int)_HtolSawRollout, fhawk->Ammo);
			if (strip != NULL) {
				Cell const sc = strip->Center_Coord().As_Cell();
				Cell const move_cell(std::min(115, (int)sc.X + 8), std::min(115, (int)sc.Y + 8));
				fhawk->Assign_Target(NULL);
				fhawk->Assign_Mission(MISSION_MOVE);
				fhawk->Assign_Destination(&Map[move_cell]);
			}
			_HtolStage = 4;
			_HtolTimer = 0;
		} else if (_HtolTimer > 1500) {
			DebugString("[HTOLTEST] ERROR frame=%d stage=3 timeout max_roll=%d strafe=%d downwind=%d base=%d final=%d rollout=%d ammo=%d agl=%d mission=%d phase=%d\n",
				(int)Frame, _HtolMaxRoll, (int)_HtolSawStrafe, (int)_HtolSawDownwind,
				(int)_HtolSawBase, (int)_HtolSawFinal, (int)_HtolSawRollout, fhawk->Ammo, fhawk->HeightAGL, (int)fhawk->Get_Mission(), phase);
			_HtolStage = 99;
		}
		return;
	}

	if (_HtolStage == 4) {
		_HtolTimer++;
		if (fly != NULL && fly->Is_HTOL_Orbiting() && fhawk->HeightAGL > 0) {
			if (!_HtolSaved && _HtolTimer > 80) {
				_HtolSaved = Save_Game("HTOLBENCH.SAV", "HTOL Bench");
				DebugString("[HTOLTEST] stage=4 frame=%d orbit_agl=%d saved=%d\n", (int)Frame, fhawk->HeightAGL, (int)_HtolSaved);
				return;
			}
			if (_HtolSaved && !_HtolLoaded) {
				_HtolLoaded = true;
				bool const loaded = Load_Game("HTOLBENCH.SAV");
				fhawk = Htol_Find_Firehawk(PlayerPtr);
				BuildingClass * lstrip = Htol_Find_Strip(PlayerPtr);
				FlyLocomotionClass * lfly = (fhawk != NULL) ? dynamic_cast<FlyLocomotionClass *>(fhawk->Locomotion.GetInterfacePtr()) : NULL;
				DebugString("[HTOLTEST] stage=4 frame=%d loaded=%d reloaded_agl=%d reloaded_orbit=%d\n",
					(int)Frame, (int)loaded, fhawk ? fhawk->HeightAGL : -1, lfly ? (int)lfly->Is_HTOL_Orbiting() : -1);
				if (fhawk != NULL && lstrip != NULL) {
					fhawk->Assign_Mission(MISSION_ENTER);
					fhawk->Assign_Destination(lstrip);
					_HtolStage = 5;
					_HtolTimer = 0;
				} else {
					DebugString("[HTOLTEST] ERROR frame=%d stage=4 missing reloaded objects\n", (int)Frame);
					_HtolStage = 99;
				}
				return;
			}
		} else if (_HtolTimer > 1200) {
			DebugString("[HTOLTEST] ERROR frame=%d stage=4 orbit/save timeout orbit=%d agl=%d mission=%d phase=%d\n",
				(int)Frame, fly ? (int)fly->Is_HTOL_Orbiting() : -1, fhawk->HeightAGL, (int)fhawk->Get_Mission(), phase);
			_HtolStage = 99;
		}
		return;
	}

	if (_HtolStage == 5) {
		_HtolTimer++;
		if (strip != NULL && phase >= HTOL_DOWNWIND && phase <= HTOL_FINAL_GLIDE) {
			DebugString("[HTOLTEST] stage=5 frame=%d destroying_strip_mid_pattern phase=%d\n", (int)Frame, phase);
			strip->Take_Damage(strip->Strength, 0, Rule->C4Warhead, NULL, true, true);
			_HtolTimer = 0;
			_HtolStage = 6;
		} else if (_HtolTimer > 1200) {
			DebugString("[HTOLTEST] ERROR frame=%d stage=5 pattern timeout phase=%d mission=%d\n", (int)Frame, phase, (int)fhawk->Get_Mission());
			_HtolStage = 99;
		}
		return;
	}

	if (_HtolStage == 6) {
		_HtolTimer++;
		if (fly != NULL && fly->Is_HTOL_Orbiting() && fhawk->HeightAGL > 0 && PlayerPtr->Airstrips_Owned() == 0) {
			_HtolSawLoseOrbit = true;
		}
		if (_HtolSawLoseOrbit && _HtolTimer >= 60 && strip == NULL) {
			BuildingClass * rebuilt = Htol_Place_Instant_Building(PlayerPtr, "GAAIRS");
			DebugString("[HTOLTEST] stage=6 frame=%d lost_strip_orbit=%d rebuilt=%d strips=%d\n",
				(int)Frame, (int)_HtolSawLoseOrbit, (int)(rebuilt != NULL), PlayerPtr->Airstrips_Owned());
			if (rebuilt != NULL) {
				_HtolStage = 7;
				_HtolTimer = 0;
			} else {
				DebugString("[HTOLTEST] ERROR frame=%d stage=6 could not rebuild GAAIRS\n", (int)Frame);
				_HtolStage = 99;
			}
		} else if (_HtolTimer > 1200) {
			DebugString("[HTOLTEST] ERROR frame=%d stage=6 lost-strip timeout saw_orbit=%d strips=%d agl=%d phase=%d\n",
				(int)Frame, (int)_HtolSawLoseOrbit, PlayerPtr->Airstrips_Owned(), fhawk->HeightAGL, phase);
			_HtolStage = 99;
		}
		return;
	}

	if (_HtolStage == 7) {
		_HtolTimer++;
		if (strip != NULL && fhawk->HeightAGL == 0 && fhawk->Contact_With_Whom() == strip) {
			DebugString("[HTOLTEST] stage=7 frame=%d recovered_dock=1 ALL_PASSED=1\n", (int)Frame);
			_HtolStage = 8;
		} else if (_HtolTimer > 1200) {
			DebugString("[HTOLTEST] ERROR frame=%d stage=7 recovery dock timeout agl=%d mission=%d phase=%d want_dock=%d\n",
				(int)Frame, fhawk->HeightAGL, (int)fhawk->Get_Mission(), phase, 0);
			_HtolStage = 99;
		}
	}
}


void Benchplay_Tick(void)
{
	for (PlayOrder const & order : _Supers) {
		if (PlayerPtr == NULL || (int)Frame != order.Frame) continue;
		SuperWeaponType const type = SuperWeaponTypeClass::From_Name(order.Type);
		if (type == SUPER_NONE || (int)type >= PlayerPtr->SuperWeapon.Count()) {
			DebugString("[BENCHPLAY] no super weapon %s\n", order.Type);
			continue;
		}
		int open = 0;
		for (int dy = -2; dy <= 2; dy++) {
			for (int dx = -2; dx <= 2; dx++) {
				Cell const spot(order.X + dx, order.Y + dy);
				if (std::abs(dx) + std::abs(dy) <= 2 && Map.In_Radar(spot) && Map[spot].Can_Tiberium_Germinate(NULL)) open++;
			}
		}
		DebugString("[BENCHPLAY] frame=%d super %s at %d,%d local=%d plantable=%d of 13\n", (int)Frame, order.Type, order.X, order.Y,
			(int)Map.In_Local_Radar(Cell(order.X, order.Y)), open);
		PlayerPtr->SuperWeapon[(int)type]->Place(Cell(order.X, order.Y), false);
	}
	for (PlayOrder const & order : _Foes) {
		if ((int)Frame != order.Frame) continue;
		TechnoClass * techno = Make_Techno(order.Type, Rival_House(), Cell(order.X, order.Y));
		if (techno != NULL) {
			techno->Assign_Mission(MISSION_GUARD);
			Cell const at = techno->Center_Coord().As_Cell();
			DebugString("[BENCHPLAY] frame=%d foe %s of %s at %d,%d\n", (int)Frame, order.Type, (char const *)techno->House->IniName, (int)at.X, (int)at.Y);
		} else {
			DebugString("[BENCHPLAY] could not make foe %s\n", order.Type);
		}
	}
	for (PlayOrder & order : _Deploys) {
		if (PlayerPtr == NULL) break;
		if (Frame == 10 && order.Unit == NULL) {
			TechnoClass * techno = Make_Techno(order.Type, PlayerPtr, Cell(order.X, order.Y));
			if (techno != NULL && techno->RTTI == RTTI_UNIT) {
				order.Unit = (UnitClass *)techno;
				order.Unit->Assign_Mission(MISSION_GUARD);
				Cell const at = techno->Center_Coord().As_Cell();
				DebugString("[BENCHPLAY] made %s at %d,%d\n", order.Type, (int)at.X, (int)at.Y);
			}
		}
		if (order.Unit != NULL && (int)Frame == order.Frame && order.Unit->IsActive && !order.Unit->IsInLimbo) {
			DebugString("[BENCHPLAY] frame=%d deploy %s\n", (int)Frame, order.Type);
			order.Unit->Assign_Mission(MISSION_UNLOAD);
		}
	}
	if ((int)Frame == _WatchFrame) {
		HouseClass * houses[MAX_PLAYERS];
		int const count = Observer_View_Houses(houses, MAX_PLAYERS);
		if (_WatchIndex >= 0 && _WatchIndex < count) {
			Observer_View_Watch(houses[_WatchIndex]);
			DebugString("[BENCHPLAY] frame=%d watching house %d of %d\n", (int)Frame, _WatchIndex, count);
		}
	}
	for (PlayOrder const & order : _Rows) {
		if ((int)Frame != order.Frame) continue;

		// The rows are a still life: every computer house allies with every other house, so nothing fights.
		for (int index = 0; index < Houses.Count(); index++) {
			for (int other = 0; other < Houses.Count(); other++) {
				if (index != other && !Houses[index]->IsHuman && !Houses[index]->Is_Ally(Houses[other])) Houses[index]->Make_Ally(Houses[other]);
			}
		}

		// One step right on the screen is one cell along x and one back along y.
		StructType const structure = BuildingTypeClass::From_Name(order.Type);
		int const step = structure != STRUCT_NONE ? BuildingTypes[(int)structure]->Width() : 2;
		int placed = 0;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass * house = Houses[index];
			if (house == NULL || house->Class->IsMultiplayPassive) continue;
			int const fw = structure != STRUCT_NONE ? BuildingTypes[(int)structure]->Width() : 1;
			int const fh = structure != STRUCT_NONE ? BuildingTypes[(int)structure]->Height() : 1;
			Cell const want = Row_Site(Cell(order.X + placed * step, order.Y - placed * step), fw, fh, _RowReach);
			TechnoClass * techno = NULL;
			if (structure != STRUCT_NONE) {
				// Placed as a map's own buildings are, finished, with no build-up.
				ScenarioInit++;
				techno = (TechnoClass *)BuildingTypes[(int)structure]->Create_One_Of(house);
				if (techno != NULL && !techno->Unlimbo(Coord(want, 0), DIR_N)) {
					delete techno;
					techno = NULL;
				}
				ScenarioInit--;
			} else {
				techno = Make_Techno(order.Type, house, want);
			}
			if (techno != NULL && techno->Is_Foot()) {
				techno->IsTeamRecruitable = false;
				techno->IsAutocreateRecruitable = false;
				techno->Assign_Mission(MISSION_SLEEP);
			}
			DebugString("[BENCHPLAY] frame=%d row %s of house %d (scheme %d) at %d,%d: %s\n", (int)Frame, order.Type, index, house->Scheme,
				(int)want.X, (int)want.Y, techno != NULL ? "made" : "not made");
			placed++;
		}
	}
	for (PlayOrder & order : _Owns) {
		if (PlayerPtr == NULL || Frame != 10 || order.Unit != NULL) continue;
		TechnoClass * techno = Make_Techno(order.Type, PlayerPtr, Cell(order.X, order.Y));
		if (techno != NULL && techno->Is_Foot()) {
			// The last field is the stance; STANCE_COUNT puts the unit on guard stance and the map's sticky mission.
			bool const sticky = order.Frame == (int)STANCE_COUNT;
			((FootClass *)techno)->Stance = sticky ? STANCE_GUARD : (StanceType)std::clamp(order.Frame, 0, (int)STANCE_COUNT - 1);
			techno->Assign_Mission(sticky ? MISSION_STICKY : MISSION_GUARD);
			Cell const at = techno->Center_Coord().As_Cell();
			DebugString("[BENCHPLAY] made own %s #%d at %d,%d stance %d\n", order.Type, techno->Fetch_ID(), (int)at.X, (int)at.Y, order.Frame);
		}
	}
	for (GoOrder & order : _Goes) {
		if (PlayerPtr == NULL) break;
		if (Frame == 10 && order.Unit == NULL) {
			TechnoClass * techno = Make_Techno(order.Type, order.Rival ? Rival_House() : PlayerPtr, Cell(order.FromX, order.FromY));
			if (techno != NULL && techno->Is_Foot()) {
				order.Unit = (FootClass *)techno;
				techno->Assign_Mission(MISSION_GUARD);
				// A leaper builds the cliff links now, so the debug log lists them before any order.
				order.Unit->Cliff_Leap_Reaches(techno->Center_Coord().As_Cell(), techno->Center_Coord().As_Cell(), false, false);
				Cell const at = techno->Center_Coord().As_Cell();
				DebugString("[BENCHPLAY] made go %s #%d at %d,%d height=%d\n", order.Type, techno->Fetch_ID(), (int)at.X, (int)at.Y,
					(int)Map[at].Height);
			} else {
				DebugString("[BENCHPLAY] could not make go %s\n", order.Type);
			}
		}
		if (order.Unit == NULL || !order.Unit->IsActive || order.Unit->IsInLimbo) continue;
		if ((int)Frame == order.Frame) {
			Cell const from = order.Unit->Center_Coord().As_Cell();
			Cell const want(order.ToX, order.ToY);
			Cell const to = order.Unit->Move_Order(want, false);
			bool const reach = order.Unit->Is_In_Same_Zone(want.As_Coord());
			DebugString("[BENCHPLAY] frame=%d go %s #%d zones mzone=%d from=%d want=%d\n", (int)Frame, order.Type, order.Unit->Fetch_ID(),
				(int)order.Unit->TClass->MZone, Map.Get_Cell_Zone(from, order.Unit->TClass->MZone, false),
				Map.Get_Cell_Zone(want, order.Unit->TClass->MZone, false));
			DebugString("[BENCHPLAY] frame=%d go %s #%d from %d,%d (height %d) ordered %d,%d (height %d) reachable=%d sent to %d,%d\n", (int)Frame,
				order.Type, order.Unit->Fetch_ID(), (int)from.X, (int)from.Y, (int)Map[from].Height, (int)want.X, (int)want.Y,
				(int)Map[want].Height, (int)reach, to != CELL_NONE ? (int)to.X : -1, to != CELL_NONE ? (int)to.Y : -1);
			if (to != CELL_NONE) {
				order.Unit->Assign_Mission(MISSION_MOVE);
				order.Unit->Assign_Destination(&Map[to]);
			}
		}
		Cell const at = order.Unit->Center_Coord().As_Cell();
		int const code = (int)at.X * 1000 + (int)at.Y;
		if (code != order.LastCode || (_LogEvery > 0 && (int)Frame % _LogEvery == 0)) {
			order.LastCode = code;
			DebugString("[BENCHPLAY] frame=%d go %s #%d cell=%d,%d ground=%d land=%d agl=%d mission=%d status=%d ammo=%d moving=%d strength=%d\n", (int)Frame,
				order.Type, order.Unit->Fetch_ID(), (int)at.X, (int)at.Y, (int)Map[at].Height, (int)Map[at].Land_Type(), order.Unit->HeightAGL,
				(int)order.Unit->Get_Mission(), order.Unit->Status, order.Unit->Ammo, (int)(order.Unit->NavCom != NULL), order.Unit->Strength);
		}
		if (_LogEvery == 1) {
			Coord const pos = order.Unit->PositionCoord;
			DebugString("[BENCHPLAY] frame=%d track %s #%d pos=%d,%d speed=%d target=%d nav=%d,%d facing=%d\n", (int)Frame, order.Type, order.Unit->Fetch_ID(),
				pos.X, pos.Y, (int)(order.Unit->Speed * 100.0), (int)(order.Unit->TarCom != NULL),
				order.Unit->NavCom != NULL ? (int)order.Unit->NavCom->Center_Coord().As_Cell().X : -1,
				order.Unit->NavCom != NULL ? (int)order.Unit->NavCom->Center_Coord().As_Cell().Y : -1,
				order.Unit->PrimaryFacing.Current().As_Int() & 0xFFFF);
		}
	}
	for (HuntOrder const & order : _Hunts) {
		if ((int)Frame != order.Frame || order.Chaser < 0 || order.Chaser >= (int)_Goes.size() || order.Target < 0 || order.Target >= (int)_Goes.size()) continue;
		FootClass * chaser = _Goes[order.Chaser].Unit;
		FootClass * target = _Goes[order.Target].Unit;
		if (chaser == NULL || target == NULL || !chaser->IsActive || !target->IsActive) continue;
		DebugString("[BENCHPLAY] frame=%d hunt %s #%d attacks %s #%d\n", (int)Frame, chaser->TClass->Name(), chaser->Fetch_ID(), target->TClass->Name(),
			target->Fetch_ID());
		chaser->Assign_Mission(MISSION_ATTACK);
		chaser->Assign_Target(target);
		chaser->Assign_Destination(NULL);
	}
	for (AgainOrder const & order : _Agains) {
		if ((int)Frame != order.Frame || order.Go < 0 || order.Go >= (int)_Goes.size()) continue;
		FootClass * unit = _Goes[order.Go].Unit;
		if (unit == NULL || !unit->IsActive || unit->IsInLimbo) continue;
		Cell const want(order.ToX, order.ToY);
		DebugString("[BENCHPLAY] frame=%d again %s #%d ordered %d,%d land=%d\n", (int)Frame, unit->TClass->Name(), unit->Fetch_ID(),
			(int)want.X, (int)want.Y, (int)Map[want].Land_Type());
		unit->Assign_Mission(MISSION_MOVE);
		unit->Assign_Destination(&Map[want]);
	}
	if (_LogEvery > 0 && (int)Frame % _LogEvery == 0) {
		Log_State();
	}
	if (_HtolTest) {
		Step_Htol_Bench();
	}
}


bool Benchplay_Is_Htol_Test(void)
{
	return(_HtolTest);
}
