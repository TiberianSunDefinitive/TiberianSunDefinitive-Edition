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
#include "memstats.h"

#include "_map.h"
#include "_rules.h"
#include "_tactica.h"
#include "aircraft.h"
#include "airctype.h"
#include "airharv.h"
#include "airharvloco.h"
#include "aivision.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "cell.h"
#include "combat.h"
#include "crc.h"
#include "dbgprint.h"
#include "factory.h"
#include "fly.h"
#include "flightdynamics.h"
#include "event.h"
#include "foot.h"
#include "frameprof.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "hover.h"
#include "infantry.h"
#include "infantryphysics.h"
#include "infatype.h"
#include "ini.h"
#include "inline.h"
#include "jumpjet.h"
#include "observerview.h"
#include "overtype.h"
#include "queue.h"
#include "rules.h"
#include "saveload.h"
#include "scenario.h"
#include "session.h"
#include "startdelivery.h"
#include "standplayer.h"
#include "super.h"
#include "suprtype.h"
#include "tactical.h"
#include "unit.h"
#include "vehicle3d.h"
#include "voxmeta.h"
#include "unittype.h"
#include "warhead.h"
#include "vehicledynamics.h"
#include "weapon.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <vector>

#include <psapi.h>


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
bool _AIWatch = false;		// AIWatch=yes: the decision log's measurement lines (ailog.h); log only.
	bool _HtolTest = false;
	bool _InfPhysTest = false;
int _InfPhysOverride = -1;
int _InfPhysStage = 0;
int _InfPhysTimer = 0;
Cell _InfPhysPatch = CELL_NONE;
int _InfPhysVehId = -1;
int _InfPhysIdA = -1;
int _InfPhysIdB = -1;
int _InfPhysIdC = -1;
int _InfPhysStartYA = 0;
int _InfPhysStartYB = 0;
int _InfPhysStartYC = 0;
int _InfPhysAllyPrevX = 0;
int _InfPhysAllyPrevY = 0;
int _InfPhysAllyMaxStep = 0;
int _InfPhysStartHpA = 0;
int _InfPhysStartHpB = 0;
int _InfPhysStartHpC = 0;
bool _InfPhysSawKbA = false;
bool _InfPhysSawKbB = false;
bool _InfPhysSpawned = false;
bool _InfPhysSaved = false;
bool _InfPhysReloadedKb = false;
bool _InfPhysPass[4] = { false, false, false, false };
bool _FlightTest = false;
bool _VehicleTest = false;
int _VehStage = 0;
int _VehTimer = 0;
int _VehIds[5] = { -1, -1, -1, -1, -1 };	// 0=BGGY, 1=TTNK, 2=HARV, 3=HVR, 4=MMCH
int _VehFoeId = -1;
int _VehMaxHoverDrift = 0;
int _VehMovedMask = 0;
int _VehSavedDriftX = 0;
int _VehSavedDriftY = 0;
bool _VehSavedHasDyn = false;
bool _VehSavedLoaded = false;
Cell _VehWayA = CELL_NONE;
Cell _VehWayB = CELL_NONE;
bool _AirHarvTest = false;
int _AirHarvStage = 0;
int _AirHarvTimer = 0;
int _AirHarvRigId = -1;
int _AirHarvUnitId = -1;
int _AirHarvUnit2Id = -1;
int _AirHarvCreditsBefore = 0;
bool _AirHarvSawAirOut = false;
bool _AirHarvSawWheelHarv = false;
bool _AirHarvSaved = false;
bool _AirHarvLoaded = false;
bool _AirHarvSawHoverWait = false;
bool _BiteLog = false;		// BiteLog=yes: Benchplay_Bite writes its line; log only.
int _MapCostFrame = -1;
int _SaveLoad[4] = { -1, -1, -1, -1 };	// SaveLoad<n>=frame (bench only): save and reload the game on that frame, then find the Go units again by ID.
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
int _FlightStage = 0;
int _FlightTimer = 0;
int _FlightOrcaIds[4] = { -1, -1, -1, -1 };
int _FlightPadIds[4] = { -1, -1, -1, -1 };
int _FlightJumpjetIds[3] = { -1, -1, -1 };
int _FlightCarryId = -1;
int _FlightTankId = -1;
int _FlightCrashId = -1;
int _FlightBestMinPair = 0;
int _FlightBestMaxPair = 0;
int _FlightCruiseTicks = 0;
int _FlightDockSettle = 0;
int _FlightCrashMaxPerp = 0;
int _FlightCrashFwdX = 0;
int _FlightCrashFwdY = 0;
bool _FlightCarryOrdered = false;
bool _FlightCarryToted = false;
Coord _FlightCrashOrigin = COORD_NONE;
Coord _FlightCrashLast = COORD_NONE;
Cell _FlightTargetCell = CELL_NONE;
bool _FlightSaved = false;
bool _FlightLoaded = false;
bool _FlightCrashStarted = false;

// Go<n>=TYPE:fromX:fromY:toX:toY:frame[:stance] (bench only): a unit, soldier or aircraft of the local house made at
// frame 10 near from and given a move order to the cell at frame, through the same Move_Order a click uses; the
// optional stance (stance.h) is set when it is made.
struct GoOrder
{
	char Type[32];
	int FromX, FromY, ToX, ToY, Frame, Stance;
	FootClass * Unit;
	int UnitId;		// Fetch_ID of Unit when it was made: a pointer whose object was deleted may name another object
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
// repeated click would give it. A fifth field changes the order: 1 queues the cell as a player's queue-move click does,
// 2 sends the unit to the structure at the cell as a player's enter click does, 3 damages that structure, turns its repair on
// and empties the local house's credits, 4 gives the house 2000 credits, 5 clicks the unit to the cell ten times, 6 tells
// it to deploy as the player's Deploy command does, and 7 hurts it down to a fifth of its strength.
struct AgainOrder
{
	int Go, ToX, ToY, Frame, Kind;
};
std::vector<AgainOrder> _Agains;
Cell _RepairWatch = CELL_NONE;

// Stand<n>, StandRing<n> and StandFar<n> (benchplay.h): one stand-in placement each, fired once on its frame.
enum class StandKind { AT, RING, CORNER, PROBE };
struct StandOrder
{
	char Type[32];
	StandKind Kind;
	int DX, DY, Frame, Stance;
};
std::vector<StandOrder> _Stands;
int _StandDeploy = -1;
int _StandReport = -1;	// StandReport=frame: one line on the local house's buildings, cloak and power on that frame.

// StandWatch=radius:every (bench only, log only): every `every` frames, the enemy vehicles and soldiers within `radius`
// cells of the local house's start are noted by ID. One that is no longer alive on a later look is logged KILLED, one
// that is found alive more than two cells beyond the radius ESCAPED: whether the stand-in kills what reaches its edge.
int _WatchRadius = 0;
int _WatchEvery = 0;
struct Intruder
{
	int Id;
	int In;
	char Type[16];
};
std::vector<Intruder> _Inside;
int _WatchKilled = 0;
int _WatchEscaped = 0;
int _WatchEntered = 0;

// Site<n>=TYPE:house:x:y:frame (bench only): a finished building of the house with that heap ID, placed on its frame as a
// map's own at the first level site near x,y. An upgrade type is installed on that house's host building nearest x,y.
struct SiteOrder
{
	char Type[32];
	int House, X, Y, Frame;
};
std::vector<SiteOrder> _Sites;
bool _DefLog = false;	// DefLog=yes: one line whenever an armed structure's target changes, every house (log only).
std::vector<std::pair<int, int>> _DefTargets;
// SiteFire=x:y:toX:toY:frame: the local house's armed structure nearest x,y is ordered to attack the structure nearest
// toX,toY, by the event a click sends.
int _SiteFire[5] = { -1, -1, -1, -1, -1 };
int _AirLogEvery = 0;	// AirLog=n: every n frames, each anti-aircraft structure and the airborne enemies near it (log only).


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


// The cell the local house started on: its start waypoint, else its first construction yard.
bool Stand_Start(Cell & start)
{
	if (PlayerPtr == NULL) {
		return(false);
	}
	if (PlayerPtr->SpawnWaypoint >= 0 && Scen->Is_Valid_Waypoint(PlayerPtr->SpawnWaypoint)) {
		start = Scen->Get_Waypoint_Cell(PlayerPtr->SpawnWaypoint);
		return(true);
	}
	if (PlayerPtr->ConYards.Count() > 0 && PlayerPtr->ConYards[0] != NULL) {
		start = PlayerPtr->ConYards[0]->Center_Coord().As_Cell();
		return(true);
	}
	return(false);
}


// A building of the type, finished and placed as a map's own, at the first site of a fixed ring search around want.
// A wall takes any free cell; a larger building wants level ground (Level_Site).
BuildingClass * Stand_Building(BuildingTypeClass * type, Cell const & want, int reach, HouseClass * house)
{
	int const width = type->Width();
	int const height = type->Height();
	for (int ring = 0; ring <= reach; ring++) {
		for (int dy = -ring; dy <= ring; dy++) {
			for (int dx = -ring; dx <= ring; dx++) {
				if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
				Cell const at(want.X + dx, want.Y + dy);
				if (type->IsWall) {
					if (!Map.In_Local_Radar(at) || !Map[at].Is_Clear_To_Build(SPEED_TRACK)) continue;
				} else if (!Level_Site(at, width, height)) {
					continue;
				}
				// Nothing may stand on the footprint: a building put over a unit (a construction vehicle still
				// deploying) would leave the cell's occupier list wrong.
				bool vacant = true;
				for (int y = 0; y < height && vacant; y++) {
					for (int x = 0; x < width && vacant; x++) {
						CellClass const & cell = Map[Cell(at.X + x, at.Y + y)];
						vacant = cell.Cell_Solid_Occupier() == NULL && cell.Cell_Occupier(true) == NULL;
					}
				}
				if (!vacant) continue;
				ScenarioInit++;
				BuildingClass * building = (BuildingClass *)type->Create_One_Of(house);
				if (building != NULL && !building->Unlimbo(Coord(at, 0), DIR_N)) {
					delete building;
					building = NULL;
				}
				ScenarioInit--;
				if (building != NULL) {
					return(building);
				}
			}
		}
	}
	return(NULL);
}


// The playable cell nearest the screen corner of the map that lies farthest from the start, moved inset cells inwards.
Cell Stand_Far_Cell(Cell const & start, int inset)
{
	// A cell's screen position: x runs with X - Y, y with X + Y.
	int lo_sx = INT_MAX, hi_sx = INT_MIN, lo_sy = INT_MAX, hi_sy = INT_MIN;
	for (int y = 0; y < MAP_CELL_H; y++) {
		for (int x = 0; x < MAP_CELL_W; x++) {
			if (!Map.In_Local_Radar(Cell(x, y))) continue;
			lo_sx = std::min(lo_sx, x - y);
			hi_sx = std::max(hi_sx, x - y);
			lo_sy = std::min(lo_sy, x + y);
			hi_sy = std::max(hi_sy, x + y);
		}
	}
	if (lo_sx > hi_sx) {
		return(start);
	}
	int const corner_sx[4] = { lo_sx, hi_sx, lo_sx, hi_sx };
	int const corner_sy[4] = { lo_sy, lo_sy, hi_sy, hi_sy };
	Cell best = start;
	int best_distance = -1;
	for (int c = 0; c < 4; c++) {
		// Inset along the screen diagonal towards the middle, then the playable cell nearest that point.
		int const sx = corner_sx[c] + (c % 2 == 0 ? inset : -inset);
		int const sy = corner_sy[c] + (c < 2 ? inset : -inset);
		Cell spot = start;
		int spot_error = INT_MAX;
		for (int y = 0; y < MAP_CELL_H; y++) {
			for (int x = 0; x < MAP_CELL_W; x++) {
				int const error = std::abs((x - y) - sx) + std::abs((x + y) - sy);
				if (error < spot_error && Map.In_Local_Radar(Cell(x, y))) {
					spot_error = error;
					spot = Cell(x, y);
				}
			}
		}
		int const distance = Distance(spot, start);
		if (distance > best_distance) {
			best_distance = distance;
			best = spot;
		}
	}
	return(best);
}


void Stand_Run(StandOrder const & order)
{
	Cell start;
	if (!Stand_Start(start)) {
		DebugString("[BENCHPLAY] frame=%d stand %s: the local house has no start\n", (int)Frame, order.Type);
		return;
	}
	if (order.Kind == StandKind::PROBE) {
		// A scout of the rival house made at start + (dx,dy) and sent at once to the start. No pointer is kept: StandWatch
		// follows it by ID.
		Cell const want(start.X + order.DX, start.Y + order.DY);
		TechnoClass * const techno = Make_Techno(order.Type, Rival_House(), want);
		Cell to = CELL_NONE;
		if (techno != NULL && techno->Is_Foot()) {
			to = ((FootClass *)techno)->Move_Order(start, false);
			if (to != CELL_NONE) {
				techno->Assign_Mission(MISSION_MOVE);
				techno->Assign_Destination(&Map[to]);
			}
		}
		Cell const at = techno != NULL ? techno->Center_Coord().As_Cell() : want;
		DebugString("[BENCHPLAY] frame=%d stand probe %s #%d at %d,%d (start %d,%d, want %d,%d) sent to %d,%d: %s\n", (int)Frame, order.Type,
			techno != NULL ? techno->Fetch_ID() : -1, (int)at.X, (int)at.Y, (int)start.X, (int)start.Y, (int)want.X, (int)want.Y,
			to != CELL_NONE ? (int)to.X : -1, to != CELL_NONE ? (int)to.Y : -1, techno != NULL ? "made" : "not made");
		return;
	}
	StructType const structure = BuildingTypeClass::From_Name(order.Type);
	BuildingTypeClass * const btype = structure != STRUCT_NONE ? BuildingTypes[(int)structure] : NULL;
	if (order.Kind == StandKind::RING) {
		int placed = 0;
		int r = order.DX;
		for (int dy = -r; dy <= r && btype != NULL; dy++) {
			for (int dx = -r; dx <= r; dx++) {
				if (std::max(std::abs(dx), std::abs(dy)) != r) continue;
				Cell const at(start.X + dx, start.Y + dy);
				if (Map.In_Local_Radar(at) && Map[at].Is_Clear_To_Build(SPEED_TRACK) && Stand_Building(btype, at, 0, PlayerPtr) != NULL) {
					placed++;
				}
			}
		}
		DebugString("[BENCHPLAY] frame=%d stand ring %s r=%d around %d,%d: %d placed of %d\n", (int)Frame, order.Type, r, (int)start.X, (int)start.Y,
			placed, 8 * r);
		return;
	}
	Cell const want = order.Kind == StandKind::CORNER ? Stand_Far_Cell(start, order.DX) : Cell(start.X + order.DX, start.Y + order.DY);
	if (btype != NULL) {
		BuildingClass * const building = Stand_Building(btype, want, 8, PlayerPtr);
		Cell const at = building != NULL ? building->Center_Coord().As_Cell() : want;
		DebugString("[BENCHPLAY] frame=%d stand %s%s at %d,%d (start %d,%d, want %d,%d): %s\n", (int)Frame, order.Type,
			order.Kind == StandKind::CORNER ? " far" : "", (int)at.X, (int)at.Y, (int)start.X, (int)start.Y, (int)want.X, (int)want.Y,
			building != NULL ? "made" : "not made");
		return;
	}
	TechnoClass * techno = Make_Techno(order.Type, PlayerPtr, want);
	if (techno != NULL && techno->Is_Foot()) {
		((FootClass *)techno)->Stance = (StanceType)std::clamp(order.Stance, 0, (int)STANCE_COUNT - 1);
		techno->Assign_Mission(MISSION_GUARD);
	}
	Cell const at = techno != NULL ? techno->Center_Coord().As_Cell() : want;
	DebugString("[BENCHPLAY] frame=%d stand %s #%d at %d,%d (start %d,%d) stance %d: %s\n", (int)Frame, order.Type, techno != NULL ? techno->Fetch_ID() : -1,
		(int)at.X, (int)at.Y, (int)start.X, (int)start.Y, order.Stance, techno != NULL ? "made" : "not made");
}


// The StandWatch look (see _WatchRadius). Reads game state only and writes the log: it changes nothing in the game.
void Stand_Watch(void)
{
	Cell start;
	if (!Stand_Start(start)) {
		return;
	}
	struct Alive
	{
		int Id;
		int Distance;
		TechnoClass const * Object;
	};
	std::vector<Alive> alive;
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass const * techno = Technos[index];
		if (techno == NULL || !techno->IsActive || techno->Strength <= 0 || !techno->Is_Foot() || techno->RTTI == RTTI_AIRCRAFT) continue;
		if (techno->House == NULL || techno->House == PlayerPtr || PlayerPtr->Is_Ally(techno->House)) continue;
		// A unit inside a transport or a building is in limbo: it is still alive, at its last cell.
		alive.push_back(Alive{ techno->Fetch_ID(), Distance(techno->Center_Coord().As_Cell(), start), techno });
	}
	auto const find = [&alive](int id) -> Alive const * {
		for (Alive const & a : alive) {
			if (a.Id == id) return(&a);
		}
		return(NULL);
	};
	for (int index = (int)_Inside.size() - 1; index >= 0; index--) {
		Intruder const & in = _Inside[index];
		Alive const * const a = find(in.Id);
		if (a == NULL) {
			_WatchKilled++;
			DebugString("[BENCHPLAY] frame=%d stand watch KILLED %s#%d in=%d killed=%d escaped=%d\n", (int)Frame, in.Type, in.Id, in.In, _WatchKilled, _WatchEscaped);
		} else if (a->Distance > _WatchRadius + 2) {
			_WatchEscaped++;
			DebugString("[BENCHPLAY] frame=%d stand watch ESCAPED %s#%d in=%d dist=%d killed=%d escaped=%d\n", (int)Frame, in.Type, in.Id, in.In, a->Distance,
				_WatchKilled, _WatchEscaped);
		} else {
			continue;
		}
		_Inside.erase(_Inside.begin() + index);
	}
	for (Alive const & a : alive) {
		if (a.Distance > _WatchRadius || a.Object->IsInLimbo) continue;
		bool known = false;
		for (Intruder const & in : _Inside) {
			known = known || in.Id == a.Id;
		}
		if (known) continue;
		Intruder in{};
		in.Id = a.Id;
		in.In = (int)Frame;
		std::snprintf(in.Type, sizeof(in.Type), "%s", a.Object->Class_Of()->Name());
		_Inside.push_back(in);
		_WatchEntered++;
		Cell const at = a.Object->Center_Coord().As_Cell();
		DebugString("[BENCHPLAY] frame=%d stand watch ENTERED %s#%d house=%d at=%d,%d dist=%d entered=%d\n", (int)Frame, in.Type, in.Id,
			(int)a.Object->House->HeapID, (int)at.X, (int)at.Y, a.Distance, _WatchEntered);
	}
}


void Site_Run(SiteOrder const & order)
{
	HouseClass * house = order.House >= 0 && order.House < Houses.Count() ? Houses[order.House] : NULL;
	StructType const structure = BuildingTypeClass::From_Name(order.Type);
	Cell const want(order.X, order.Y);
	if (house == NULL || structure == STRUCT_NONE) {
		DebugString("[BENCHPLAY] frame=%d site %s of house %d: no such house or type\n", (int)Frame, order.Type, order.House);
		return;
	}
	BuildingTypeClass * const btype = BuildingTypes[(int)structure];
	if (btype->PowersUpBuilding.empty()) {
		BuildingClass * const building = Stand_Building(btype, want, 8, house);
		Cell const at = building != NULL ? building->Center_Coord().As_Cell() : want;
		DebugString("[BENCHPLAY] frame=%d site %s #%d of house %d at %d,%d (want %d,%d): %s\n", (int)Frame, order.Type,
			building != NULL ? building->Fetch_ID() : -1, order.House, (int)at.X, (int)at.Y, (int)want.X, (int)want.Y,
			building != NULL ? "made" : "not made");
		return;
	}
	BuildingClass * host = NULL;
	int best = INT_MAX;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * building = Buildings[index];
		if (building == NULL || building->IsInLimbo || building->House != house || stricmp(building->Class->IniName, btype->PowersUpBuilding) != 0) continue;
		int const distance = Distance(building->Center_Coord().As_Cell(), want);
		if (distance < best) {
			best = distance;
			host = building;
		}
	}
	bool made = false;
	if (host != NULL) {
		ScenarioInit++;
		BuildingClass * upgrade = (BuildingClass *)btype->Create_One_Of(house);
		made = upgrade != NULL && upgrade->Unlimbo(host->Center_Coord(), DIR_N);
		if (upgrade != NULL && !made) {
			delete upgrade;
		}
		ScenarioInit--;
	}
	Cell const at = host != NULL ? host->Center_Coord().As_Cell() : want;
	DebugString("[BENCHPLAY] frame=%d site %s on %s #%d of house %d at %d,%d: %s\n", (int)Frame, order.Type, (char const *)btype->PowersUpBuilding,
		host != NULL ? host->Fetch_ID() : -1, order.House, (int)at.X, (int)at.Y, made ? "made" : "not made");
}


// The DefLog look: reads game state only and writes the log.
void Log_Defence_Targets(void)
{
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || building->IsInLimbo || building->House == NULL || !building->Is_Weapon_Equipped()) continue;
		int const id = building->Fetch_ID();
		int const aim = building->TarCom != NULL ? building->TarCom->Fetch_ID() : -1;
		auto entry = std::find_if(_DefTargets.begin(), _DefTargets.end(), [id](std::pair<int, int> const & known) { return(known.first == id); });
		if (entry == _DefTargets.end()) {
			entry = _DefTargets.insert(_DefTargets.end(), { id, -1 });
		}
		if (entry->second == aim) continue;
		entry->second = aim;
		Cell const at = building->Center_Coord().As_Cell();
		ObjectClass const * target = building->TarCom != NULL ? building->TarCom->As_ObjectClass() : NULL;
		Cell const there = building->TarCom != NULL ? building->TarCom->Center_Coord().As_Cell() : Cell(-1, -1);
		DebugString("[BENCHPLAY] frame=%d defence %s #%d house=%d human=%d at=%d,%d target=%s #%d at=%d,%d ordered=%d\n", (int)Frame,
			building->Class->Name(), id, (int)building->House->HeapID, (int)building->House->Is_Human_Player(), (int)at.X, (int)at.Y,
			target != NULL ? target->Class_Of()->Name() : "none", aim, (int)there.X, (int)there.Y, (int)building->IsTargetOrdered);
	}
}


// BiteLog: every wall and structure within three cells of a local vehicle with a contact weapon. Reads game state only.
void Log_Bite_Surroundings(void)
{
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass const * unit = Units[index];
		if (unit == NULL || unit->IsInLimbo || unit->House != PlayerPtr || !unit->Has_Contact_Tertiary()) continue;
		Cell const at = unit->Center_Coord().As_Cell();
		for (int dy = -3; dy <= 3; dy++) {
			for (int dx = -3; dx <= 3; dx++) {
				Cell const near_cell(at.X + dx, at.Y + dy);
				if (!Map.In_Radar(near_cell)) continue;
				CellClass const & cell = Map[near_cell];
				if (cell.Overlay != OVERLAY_NONE && OverlayTypes[cell.Overlay]->IsWall) {
					DebugString("[BENCHPLAY] frame=%d near #%d wall %s at=%d,%d owner=%d damage=%d\n", (int)Frame, unit->Fetch_ID(),
						OverlayTypes[cell.Overlay]->IniName.c_str(), (int)near_cell.X, (int)near_cell.Y, (int)cell.Owner, cell.OverlayData >> 4);
				}
				BuildingClass const * building = cell.Cell_Building();
				if (building != NULL && building->PositionCell == near_cell) {
					DebugString("[BENCHPLAY] frame=%d near #%d structure %s at=%d,%d owner=%d strength=%d\n", (int)Frame, unit->Fetch_ID(),
						building->Class->Name(), (int)near_cell.X, (int)near_cell.Y, (int)building->House->HeapID, building->Strength);
				}
			}
		}
	}
}


void Site_Fire(void)
{
	BuildingClass * shooter = NULL;
	BuildingClass * target = NULL;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass * building = Buildings[index];
		if (building == NULL || building->IsInLimbo) continue;
		Cell const at = building->Center_Coord().As_Cell();
		if (building->House == PlayerPtr && building->Is_Weapon_Equipped()
			&& (shooter == NULL || Distance(at, Cell(_SiteFire[0], _SiteFire[1])) < Distance(shooter->Center_Coord().As_Cell(), Cell(_SiteFire[0], _SiteFire[1])))) {
			shooter = building;
		}
		if (building->House != PlayerPtr
			&& (target == NULL || Distance(at, Cell(_SiteFire[2], _SiteFire[3])) < Distance(target->Center_Coord().As_Cell(), Cell(_SiteFire[2], _SiteFire[3])))) {
			target = building;
		}
	}
	if (shooter == NULL || target == NULL) return;
	DebugString("[BENCHPLAY] frame=%d order %s #%d attacks %s #%d\n", (int)Frame, shooter->Class->Name(), shooter->Fetch_ID(), target->Class->Name(), target->Fetch_ID());
	shooter->Player_Assign_Mission(MISSION_ATTACK, target);
}


// The AirLog look: reads game state only and writes the log.
void Log_Air_Defence(void)
{
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || building->IsInLimbo || building->House == NULL || building->House->Class->IsMultiplayPassive) continue;
		WeaponTypeClass const * weapon = building->PrimaryWeapon;
		if (weapon == NULL || weapon->Bullet == NULL || !weapon->Bullet->IsAntiAircraft) continue;
		Cell const at = building->Center_Coord().As_Cell();
		Cell const aim = building->TarCom != NULL ? building->TarCom->Center_Coord().As_Cell() : Cell(-1, -1);
		DebugString("[BENCHPLAY] frame=%d airdef %s #%d house=%d human=%d at=%d,%d powered=%d weapon_on=%d mission=%d target=%d,%d sight=%d range=%d\n",
			(int)Frame, building->Class->Name(), building->Fetch_ID(), (int)building->House->HeapID, (int)building->House->Is_Human_Player(),
			(int)at.X, (int)at.Y, (int)building->Is_Powered_On(), (int)building->Is_Weapon_Powered_On(0), (int)building->Get_Mission(),
			(int)aim.X, (int)aim.Y, building->Look_Range(), building->Weapon_Range(0));
		ThreatType method = ThreatType(THREAT_NORMAL | weapon->Allowed_Threats() | THREAT_RANGE);
		if (building->House->Is_Human_Player()) {
			method = ThreatType(method & ~THREAT_BUILDINGS);
		}
		int const mask = (1 << RTTI_AIRCRAFT) | (1 << RTTI_INFANTRY);
		for (int other = 0; other < Technos.Count(); other++) {
			TechnoClass * techno = Technos[other];
			if (techno == NULL || techno->IsInLimbo || techno->RTTI == RTTI_BUILDING || techno->House == NULL || building->House->Is_Ally(techno)) continue;
			bool const jumper = techno->RTTI == RTTI_INFANTRY && ((InfantryClass const *)techno)->Class->IsJumpJet;
			if (!techno->In_Air() && !jumper && techno->RTTI != RTTI_AIRCRAFT) continue;
			int const distance = building->Distance_To(techno);
			if (distance > 20 * CELL_LEPTON) continue;
			int value = 0;
			bool const eval = building->Evaluate_Object(method, mask, building->Threat_Range(0), techno, value);
			Cell const there = techno->Center_Coord().As_Cell();
			DebugString("[BENCHPLAY]   air %s #%d house=%d at=%d,%d dist=%d agl=%d inair=%d onground=%d layer=%d inrange=%d canfire=%d eval=%d known=%d strength=%d\n",
				techno->Class_Of()->Name(), techno->Fetch_ID(), (int)techno->House->HeapID, (int)there.X, (int)there.Y, distance, techno->HeightAGL,
				(int)techno->In_Air(), (int)techno->On_Ground(), (int)techno->In_Which_Layer(), (int)building->In_Range(techno, 0),
				(int)building->Can_Fire(techno, 0), (int)eval, (int)AIVision::Is_Known(techno, building->House), techno->Strength);
		}
	}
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
		if (unit == NULL || unit->IsInLimbo || !SuperClass::Is_Support_Loaner(unit)) continue;
		Cell const at = unit->Center_Coord().As_Cell();
		DebugString("[BENCHPLAY] frame=%d transport %s #%d cell=%d,%d agl=%d layer=%d mission=%d status=%d aboard=%d facing=%d\n", (int)Frame,
			unit->Class->Name(), unit->Fetch_ID(), (int)at.X, (int)at.Y, unit->HeightAGL, (int)unit->In_Which_Layer(),
			(int)unit->Get_Mission(), unit->Status, unit->Cargo.How_Many(), (int)unit->PrimaryFacing.Current().As_Dir256());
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
			order.Stance = -1;
			if (text[0] != '\0' && std::sscanf(text, "%31[^:]:%d:%d:%d:%d:%d:%d", order.Type, &order.FromX, &order.FromY, &order.ToX, &order.ToY, &order.Frame, &order.Stance) >= 6) {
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
		if (text[0] != '\0' && std::sscanf(text, "%d:%d:%d:%d:%d", &order.Go, &order.ToX, &order.ToY, &order.Frame, &order.Kind) >= 4) {
			_Agains.push_back(order);
		}
	}
	_Stands.clear();
	for (int kind = 0; kind < 4; kind++) {
		static char const * const _prefix[4] = { "Stand", "StandRing", "StandFar", "StandProbe" };
		for (int index = 0; index < 64; index++) {
			char key[32];
			char text[96];
			std::snprintf(key, sizeof(key), "%s%d", _prefix[kind], index);
			ini.Get_String("Benchmark", key, "", text, sizeof(text));
			if (text[0] == '\0') continue;
			StandOrder order = {};
			order.Kind = (StandKind)kind;
			bool const at = kind == 0 || kind == 3;
			int const got = at
				? std::sscanf(text, "%31[^:]:%d:%d:%d:%d", order.Type, &order.DX, &order.DY, &order.Frame, &order.Stance)
				: std::sscanf(text, "%31[^:]:%d:%d", order.Type, &order.DX, &order.Frame);
			if ((at && got >= 4) || (!at && got == 3)) {
				_Stands.push_back(order);
			} else {
				DebugString("[BENCHPLAY] %s=%s not understood\n", key, text);
			}
		}
	}
	Standplayer_Configure(ini);
	_StandDeploy = ini.Get_Int("Benchmark", "StandDeploy", -1);
	_StandReport = ini.Get_Int("Benchmark", "StandReport", -1);
	char watch_text[32] = {};
	ini.Get_String("Benchmark", "StandWatch", "", watch_text, sizeof(watch_text));
	if (watch_text[0] == 0 || std::sscanf(watch_text, "%d:%d", &_WatchRadius, &_WatchEvery) != 2 || _WatchRadius <= 0 || _WatchEvery <= 0) {
		_WatchRadius = 0;
		_WatchEvery = 0;
	}
	_Inside.clear();
	_WatchKilled = 0;
	_WatchEscaped = 0;
	_WatchEntered = 0;
	MemStats::Card_Limit = int64_t(std::max(0, ini.Get_Int("Benchmark", "CardMB", 0))) << 20;
	_LogEvery = std::max(0, ini.Get_Int("Benchmark", "PlayLog", 0));
	_AirLogEvery = std::max(0, ini.Get_Int("Benchmark", "AirLog", 0));
	_DefLog = ini.Get_Bool("Benchmark", "DefLog", false);
	_DefTargets.clear();
	char fire[64] = {};
	ini.Get_String("Benchmark", "SiteFire", "", fire, sizeof(fire));
	if (std::sscanf(fire, "%d:%d:%d:%d:%d", &_SiteFire[0], &_SiteFire[1], &_SiteFire[2], &_SiteFire[3], &_SiteFire[4]) != 5) {
		_SiteFire[4] = -1;
	}
	_Sites.clear();
	for (int index = 0; index < 16; index++) {
		char key[32];
		char text[96];
		std::snprintf(key, sizeof(key), "Site%d", index);
		ini.Get_String("Benchmark", key, "", text, sizeof(text));
		SiteOrder order = {};
		if (text[0] != '\0' && std::sscanf(text, "%31[^:]:%d:%d:%d:%d", order.Type, &order.House, &order.X, &order.Y, &order.Frame) == 5) {
			_Sites.push_back(order);
		}
	}
	_RepairWatch = CELL_NONE;
	_MapCostFrame = ini.Get_Int("Benchmark", "MapCost", -1);
	_AIWatch = ini.Get_Bool("Benchmark", "AIWatch", false);
	_HtolTest = ini.Get_Bool("Benchmark", "HtolTest", false);
	_InfPhysTest = ini.Get_Bool("Benchmark", "InfantryPhysicsTest", false);
	_InfPhysOverride = -1;
	if (_InfPhysTest) {
		_InfPhysOverride = 1;
	} else {
		char ip_val[16] = {};
		ini.Get_String("Benchmark", "InfantryPhysics", "", ip_val, sizeof(ip_val));
		if (ip_val[0] != '\0') {
			if (_stricmp(ip_val, "yes") == 0 || _stricmp(ip_val, "true") == 0 || ip_val[0] == '1') {
				_InfPhysOverride = 1;
			} else if (_stricmp(ip_val, "no") == 0 || _stricmp(ip_val, "false") == 0 || ip_val[0] == '0') {
				_InfPhysOverride = 0;
			}
		}
	}
	_InfPhysStage = 0;
	_InfPhysTimer = 0;
	_InfPhysPatch = CELL_NONE;
	_InfPhysVehId = -1;
	_InfPhysIdA = -1;
	_InfPhysIdB = -1;
	_InfPhysIdC = -1;
	_InfPhysSawKbA = false;
	_InfPhysSawKbB = false;
	_InfPhysAllyPrevX = 0;
	_InfPhysAllyPrevY = 0;
	_InfPhysAllyMaxStep = 0;
	_InfPhysSpawned = false;
	_InfPhysSaved = false;
	_InfPhysReloadedKb = false;
	for (bool & p : _InfPhysPass) p = false;
	_FlightTest = ini.Get_Bool("Benchmark", "FlightTest", false);
	_VehicleTest = ini.Get_Bool("Benchmark", "VehicleTest", false);
	_VehStage = 0;
	_VehTimer = 0;
	for (int & id : _VehIds) id = -1;
	_VehFoeId = -1;
	_VehMaxHoverDrift = 0;
	_VehMovedMask = 0;
	_VehSavedDriftX = 0;
	_VehSavedDriftY = 0;
	_VehSavedHasDyn = false;
	_VehSavedLoaded = false;
	_VehWayA = CELL_NONE;
	_VehWayB = CELL_NONE;
	_AirHarvTest = ini.Get_Bool("Benchmark", "AirHarvTest", false);
	_BiteLog = ini.Get_Bool("Benchmark", "BiteLog", false);
	for (int index = 0; index < 4; index++) {
		char key[32];
		std::snprintf(key, sizeof(key), "SaveLoad%d", index);
		_SaveLoad[index] = ini.Get_Int("Benchmark", key, -1);
	}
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
	_FlightStage = 0;
	_FlightTimer = 0;
	for (int & id : _FlightOrcaIds) id = -1;
	for (int & id : _FlightPadIds) id = -1;
	for (int & id : _FlightJumpjetIds) id = -1;
	_FlightCarryId = -1;
	_FlightTankId = -1;
	_FlightCrashId = -1;
	_FlightBestMinPair = 0;
	_FlightBestMaxPair = 0;
	_FlightCruiseTicks = 0;
	_FlightDockSettle = 0;
	_FlightCrashMaxPerp = 0;
	_FlightCrashFwdX = 0;
	_FlightCrashFwdY = 0;
	_FlightCarryOrdered = false;
	_FlightCarryToted = false;
	_FlightCrashOrigin = COORD_NONE;
	_FlightCrashLast = COORD_NONE;
	_FlightTargetCell = CELL_NONE;
	_FlightSaved = false;
	_FlightLoaded = false;
	_FlightCrashStarted = false;
	_AirHarvStage = 0;
	_AirHarvTimer = 0;
	_AirHarvRigId = -1;
	_AirHarvUnitId = -1;
	_AirHarvUnit2Id = -1;
	_AirHarvCreditsBefore = 0;
	_AirHarvSawAirOut = false;
	_AirHarvSawWheelHarv = false;
	_AirHarvSaved = false;
	_AirHarvLoaded = false;
	_AirHarvSawHoverWait = false;
}

static UnitClass * InfPhys_Find_Unit(int id)
{
	if (id < 0) return(NULL);
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass * u = Units[i];
		if (u != NULL && u->IsActive && !u->IsInLimbo && u->Fetch_ID() == id) return(u);
	}
	return(NULL);
}

static InfantryClass * InfPhys_Find_Infantry(int id)
{
	if (id < 0) return(NULL);
	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass * inf = Infantry[i];
		if (inf != NULL && inf->IsActive && !inf->IsInLimbo && inf->Fetch_ID() == id) return(inf);
	}
	return(NULL);
}

static bool InfPhys_Is_Flat_Clear(Cell const & origin, int w, int h)
{
	if (!Map.In_Local_Radar(origin)) return(false);
	int const ref_h = Map[origin].Height;
	for (int dy = 0; dy < h; dy++) {
		for (int dx = 0; dx < w; dx++) {
			Cell const c(origin.X + dx, origin.Y + dy);
			if (!Map.In_Local_Radar(c)) return(false);
			CellClass const & cell = Map[c];
			if (cell.Height != ref_h || cell.Ramp != 0 || cell.IsUnderBridge) return(false);
			LandType const lt = cell.Land_Type();
			if (lt != LAND_CLEAR && lt != LAND_ROAD && lt != LAND_ROUGH) return(false);
			if (cell.Cell_Building() != NULL || cell.Cell_Occupier(false) != NULL) return(false);
			if (cell.Overlay != OVERLAY_NONE || cell.Flag.Occupy.Monolith) return(false);
		}
	}
	return(true);
}

static Cell InfPhys_Find_Clear_Patch(void)
{
	Cell anchor = Cell(Map.LocalRect.X + Map.LocalRect.Width / 2, Map.LocalRect.Y + Map.LocalRect.Height / 2);
	Stand_Start(anchor);
	for (int ring = 0; ring <= 40; ring++) {
		for (int dy = -ring; dy <= ring; dy++) {
			for (int dx = -ring; dx <= ring; dx++) {
				if (std::max(std::abs(dx), std::abs(dy)) != ring) continue;
				Cell const origin(anchor.X + dx - 6, anchor.Y + dy - 3);
				if (InfPhys_Is_Flat_Clear(origin, 14, 7)) {
					return(origin);
				}
			}
		}
	}
	return(CELL_NONE);
}

static UnitClass * InfPhys_Spawn_Unit(char const * name, HouseClass * house, Coord const & at, Dir256 dir)
{
	UnitType const id = UnitTypeClass::From_Name(name);
	if (id == UNIT_NONE || house == NULL) return(NULL);
	UnitClass * u = (UnitClass *)UnitTypes[(int)id]->Create_One_Of(house);
	if (u == NULL) return(NULL);
	ScenarioInit++;
	bool const ok = u->Unlimbo(at, dir);
	ScenarioInit--;
	if (!ok) {
		delete u;
		return(NULL);
	}
	u->IsTeamRecruitable = false;
	u->IsAutocreateRecruitable = false;
	u->Stance = STANCE_HOLD_FIRE;
	u->Assign_Mission(MISSION_GUARD);
	return(u);
}

static InfantryClass * InfPhys_Spawn_Infantry(char const * name, HouseClass * house, Coord const & at, Dir256 dir)
{
	InfantryType const id = InfantryTypeClass::From_Name(name);
	if (id == INFANTRY_NONE || house == NULL) return(NULL);
	InfantryClass * inf = (InfantryClass *)InfantryTypes[(int)id]->Create_One_Of(house);
	if (inf == NULL) return(NULL);
	ScenarioInit++;
	bool const ok = inf->Unlimbo(at, dir);
	ScenarioInit--;
	if (!ok) {
		delete inf;
		return(NULL);
	}
	inf->IsTeamRecruitable = false;
	inf->IsAutocreateRecruitable = false;
	inf->Assign_Mission(MISSION_SLEEP);
	return(inf);
}

static Coord InfPhys_Cell_Coord(Cell const & base, int dx, int dy, int sub_x = 128, int sub_y = 128)
{
	Coord c((base.X + dx) * CELL_LEPTON + sub_x, (base.Y + dy) * CELL_LEPTON + sub_y, 0);
	c.Z = Map.Get_Height_GL(c);
	return(c);
}

static void InfPhys_Clear_Patch(Cell const & base)
{
	if (base == CELL_NONE) return;
	for (int i = Units.Count() - 1; i >= 0; i--) {
		UnitClass * u = Units[i];
		if (u == NULL || !u->IsActive || u->IsInLimbo) continue;
		Cell const c = u->Center_Coord().As_Cell();
		if (c.X >= base.X - 4 && c.X <= base.X + 18 && c.Y >= base.Y - 4 && c.Y <= base.Y + 11) {
			u->Mark(MARK_UP);
			u->Limbo();
			u->Delete_Me();
		}
	}
	for (int i = Infantry.Count() - 1; i >= 0; i--) {
		InfantryClass * inf = Infantry[i];
		if (inf == NULL || !inf->IsActive || inf->IsInLimbo) continue;
		Cell const c = inf->Center_Coord().As_Cell();
		if (c.X >= base.X - 4 && c.X <= base.X + 18 && c.Y >= base.Y - 4 && c.Y <= base.Y + 11) {
			inf->Mark(MARK_UP);
			inf->Limbo();
			inf->Delete_Me();
		}
	}
	for (int y = base.Y - 2; y <= base.Y + 9; y++) {
		for (int x = base.X - 2; x <= base.X + 16; x++) {
			Cell const c(x, y);
			if (!Map.In_Radar(c)) continue;
			if (BuildingClass * b = Map[c].Cell_Building()) {
				b->Mark(MARK_UP);
				b->Limbo();
				b->Delete_Me();
			}
			if (Map[c].Overlay != OVERLAY_NONE && OverlayTypes[Map[c].Overlay]->IsWall) {
				Map[c].Overlay = OVERLAY_NONE;
				Map[c].OverlayData = 0;
				Map[c].Flag.Occupy.Monolith = 0;
			}
		}
	}
}

static int InfPhys_Audit_Occupy_Bits(Cell const & base)
{
	if (base == CELL_NONE) return(-1);
	int mismatch = 0;
	for (int y = base.Y - 2; y <= base.Y + 9; y++) {
		for (int x = base.X - 2; x <= base.X + 16; x++) {
			Cell const c(x, y);
			if (!Map.In_Radar(c)) continue;
			CellClass const & cell = Map[c];
			if (cell.IsUnderBridge || cell.Cell_Building() != NULL) continue;
			unsigned char expected = 0;
			bool skip = false;
			for (int i = 0; i < Infantry.Count(); i++) {
				InfantryClass const * inf = Infantry[i];
				if (inf == NULL || !inf->IsActive || inf->IsInLimbo || !inf->IsDown || inf->Strength <= 0) continue;
				if (inf->Center_Coord().As_Cell() != c) continue;
				if (inf->Is_Knocked_Back() || (inf->Locomotion != NULL && inf->Locomotion->Is_Moving_Now())) {
					skip = true;
					break;
				}
				expected |= static_cast<unsigned char>(1u << CellClass::Spot_Index(inf->PositionCoord));
			}
			if (skip) continue;
			unsigned char const actual = cell.Flag.Composite & 0x1C;
			if (actual != (expected & 0x1C)) {
				mismatch++;
				DebugString("[INFPHYSTEST] occ_mismatch cell=%d,%d actual=0x%02x expected=0x%02x\n", x, y, (unsigned)actual, (unsigned)(expected & 0x1C));
			}
		}
	}
	return(mismatch);
}

static BuildingClass * Htol_Place_Instant_Building(HouseClass * house, char const * name, Cell fallback = CELL_NONE);

static void Step_Infantry_Physics_Bench(void)
{
	if (_InfPhysStage >= 90 || PlayerPtr == NULL || Rival_House() == NULL || Frame < 20) {
		return;
	}
	HouseClass * foe = Rival_House();
	if (_InfPhysStage == 0 && (StartDelivery::Is_Shielded(PlayerPtr) || StartDelivery::Is_Shielded(foe))) {
		return;
	}

	if (_InfPhysStage == 0) {
		_InfPhysPatch = InfPhys_Find_Clear_Patch();
		if (_InfPhysPatch == CELL_NONE) {
			DebugString("[INFPHYSTEST] ERROR no clear patch ALL_PASSED=0\n");
			_InfPhysStage = 99;
			return;
		}
		if (TacticalMap != NULL) {
			TacticalMap->Set_Tactical_Position(InfPhys_Cell_Coord(_InfPhysPatch, 6, 3));
		}
		InfPhys_Clear_Patch(_InfPhysPatch);
		InfantryClass * e_center = InfPhys_Spawn_Infantry("E1", foe, InfPhys_Cell_Coord(_InfPhysPatch, 4, 3, 128, 128), DIR_W);
		InfantryClass * e_fender = InfPhys_Spawn_Infantry("E1", foe, InfPhys_Cell_Coord(_InfPhysPatch, 5, 3, 128, 223), DIR_W);
		UnitClass * mmch = InfPhys_Spawn_Unit("MMCH", PlayerPtr, InfPhys_Cell_Coord(_InfPhysPatch, 1, 3, 128, 128), DIR_E);
		if (e_center == NULL || e_fender == NULL || mmch == NULL) {
			DebugString("[INFPHYSTEST] ERROR stage=1 spawn failed ALL_PASSED=0\n");
			_InfPhysStage = 99;
			return;
		}
		_InfPhysVehId = mmch->Fetch_ID();
		_InfPhysIdA = e_center->Fetch_ID();
		_InfPhysIdB = e_fender->Fetch_ID();
		_InfPhysStartYB = e_fender->PositionCoord.Y;
		_InfPhysStartHpB = e_fender->Strength;
		_InfPhysSawKbB = false;
		Cell const dest(_InfPhysPatch.X + 10, _InfPhysPatch.Y + 3);
		mmch->Assign_Mission(MISSION_MOVE);
		mmch->Assign_Destination(&Map[dest]);
		DebugString("[INFPHYSTEST] stage=1 start patch=%d,%d frame=%d rule_on=%d\n", (int)_InfPhysPatch.X, (int)_InfPhysPatch.Y, (int)Frame, (int)Rule->IsInfantryPhysics);
		_InfPhysStage = 1;
		_InfPhysTimer = 0;
		return;
	}

	if (_InfPhysStage == 1) {
		_InfPhysTimer++;
		UnitClass * mmch = InfPhys_Find_Unit(_InfPhysVehId);
		InfantryClass * e_fender = InfPhys_Find_Infantry(_InfPhysIdB);
		if (e_fender != NULL && e_fender->Is_Knocked_Back()) _InfPhysSawKbB = true;
		bool const arrived = (mmch == NULL) || (mmch->Center_Coord().As_Cell().X >= _InfPhysPatch.X + 8);
		if (arrived || _InfPhysTimer >= 220) {
			InfantryClass * e_center = InfPhys_Find_Infantry(_InfPhysIdA);
			int const c_alive = (e_center != NULL && e_center->Strength > 0) ? 1 : 0;
			int const f_alive = (e_fender != NULL && e_fender->Strength > 0) ? 1 : 0;
			int const f_hp = e_fender != NULL ? e_fender->Strength : -1;
			int const f_dy = e_fender != NULL ? (e_fender->PositionCoord.Y - _InfPhysStartYB) : 0;
			int crush_corpse = 0;
			Cell const crush_cell(_InfPhysPatch.X + 4, _InfPhysPatch.Y + 3);
			for (int i = 0; i < Anims.Count(); i++) {
				AnimClass const * a = Anims[i];
				if (a == NULL || !a->IsActive || a->IsInLimbo) continue;
				if (a->Center_Coord().As_Cell() != crush_cell) continue;
				for (int j = 0; j < Rule->DeadBodies.Count(); j++) {
					if (Rule->DeadBodies[j] == a->Class) {
						crush_corpse++;
						break;
					}
				}
			}
			_InfPhysPass[0] = (c_alive == 0) && (crush_corpse >= 1) && (f_alive == 1) && (f_hp < _InfPhysStartHpB) && (_InfPhysSawKbB || std::abs(f_dy) > 12);
			DebugString("[INFPHYSTEST] stage=1 done frame=%d pass=%d center_alive=%d crush_corpse=%d fender_alive=%d fender_hp=%d/%d fender_dy=%d fender_kb=%d\n",
				(int)Frame, (int)_InfPhysPass[0], c_alive, crush_corpse, f_alive, f_hp, _InfPhysStartHpB, f_dy, (int)_InfPhysSawKbB);

			InfPhys_Clear_Patch(_InfPhysPatch);
			UnitClass * bike = InfPhys_Spawn_Unit("BIKE", PlayerPtr, InfPhys_Cell_Coord(_InfPhysPatch, 1, 3, 128, 128), DIR_E);
			if (bike == NULL) {
				DebugString("[INFPHYSTEST] ERROR stage=2 spawn failed ALL_PASSED=0\n");
				_InfPhysStage = 99;
				return;
			}
			_InfPhysVehId = bike->Fetch_ID();
			_InfPhysIdA = -1;
			_InfPhysIdB = -1;
			_InfPhysSawKbA = false;
			_InfPhysSawKbB = false;
			_InfPhysSpawned = false;
			Cell const dest(_InfPhysPatch.X + 11, _InfPhysPatch.Y + 3);
			bike->Assign_Mission(MISSION_MOVE);
			bike->Assign_Destination(&Map[dest]);
			DebugString("[INFPHYSTEST] stage=2 start frame=%d\n", (int)Frame);
			_InfPhysStage = 2;
			_InfPhysTimer = 0;
		}
		return;
	}

	if (_InfPhysStage == 2) {
		_InfPhysTimer++;
		UnitClass * bike = InfPhys_Find_Unit(_InfPhysVehId);
		if (!_InfPhysSpawned && bike != NULL && bike->Center_Coord().As_Cell().X >= _InfPhysPatch.X + 2) {
			InfantryClass * ally = InfPhys_Spawn_Infantry("E1", PlayerPtr, InfPhys_Cell_Coord(_InfPhysPatch, 5, 3, 128, 128), DIR_W);
			InfantryClass * enemy = InfPhys_Spawn_Infantry("E1", foe, InfPhys_Cell_Coord(_InfPhysPatch, 8, 3, 128, 128), DIR_W);
			if (ally == NULL || enemy == NULL) {
				DebugString("[INFPHYSTEST] ERROR stage=2 dummy spawn failed ALL_PASSED=0\n");
				_InfPhysStage = 99;
				return;
			}
			_InfPhysIdA = ally->Fetch_ID();
			_InfPhysIdB = enemy->Fetch_ID();
			_InfPhysStartYA = ally->PositionCoord.Y;
			_InfPhysStartYB = enemy->PositionCoord.Y;
			_InfPhysAllyPrevX = ally->PositionCoord.X;
			_InfPhysAllyPrevY = ally->PositionCoord.Y;
			_InfPhysAllyMaxStep = 0;
			_InfPhysStartHpA = ally->Strength;
			_InfPhysStartHpB = enemy->Strength;
			_InfPhysSpawned = true;
		}
		InfantryClass * ally = InfPhys_Find_Infantry(_InfPhysIdA);
		InfantryClass * enemy = InfPhys_Find_Infantry(_InfPhysIdB);
		if (ally != NULL) {
			if (ally->Is_Knocked_Back()) _InfPhysSawKbA = true;
			int const step_dx = ally->PositionCoord.X - _InfPhysAllyPrevX;
			int const step_dy = ally->PositionCoord.Y - _InfPhysAllyPrevY;
			int const step_xy = InfantryPhysics::Isqrt(int64_t(step_dx) * step_dx + int64_t(step_dy) * step_dy);
			if (step_xy > _InfPhysAllyMaxStep) _InfPhysAllyMaxStep = step_xy;
			_InfPhysAllyPrevX = ally->PositionCoord.X;
			_InfPhysAllyPrevY = ally->PositionCoord.Y;
		}
		if (enemy != NULL && enemy->Is_Knocked_Back()) _InfPhysSawKbB = true;
		bool const arrived = _InfPhysSpawned && ((bike == NULL) || (bike->Center_Coord().As_Cell().X >= _InfPhysPatch.X + 10));
		if (arrived || _InfPhysTimer >= 220) {
			int const a_hp = ally != NULL ? ally->Strength : -1;
			int const a_dy = ally != NULL ? std::abs(ally->PositionCoord.Y - _InfPhysStartYA) : 0;
			int const e_hp = enemy != NULL ? enemy->Strength : 0;
			int const e_dy = enemy != NULL ? std::abs(enemy->PositionCoord.Y - _InfPhysStartYB) : 0;
			_InfPhysPass[1] = _InfPhysSpawned && (a_hp == _InfPhysStartHpA) && _InfPhysSawKbA
				&& (a_dy >= 60 && a_dy <= 220) && (_InfPhysAllyMaxStep <= 24)
				&& (e_hp < _InfPhysStartHpB) && (_InfPhysSawKbB || e_dy > 8);
			DebugString("[INFPHYSTEST] stage=2 done frame=%d pass=%d ally_hp=%d/%d ally_dy=%d ally_kb=%d ally_max_step=%d enemy_hp=%d/%d enemy_dy=%d enemy_kb=%d\n",
				(int)Frame, (int)_InfPhysPass[1], a_hp, _InfPhysStartHpA, a_dy, (int)_InfPhysSawKbA, _InfPhysAllyMaxStep, e_hp, _InfPhysStartHpB, e_dy, (int)_InfPhysSawKbB);

			InfPhys_Clear_Patch(_InfPhysPatch);
			Htol_Place_Instant_Building(foe, "GAWALL", Cell(_InfPhysPatch.X + 4, _InfPhysPatch.Y + 4));
			Htol_Place_Instant_Building(foe, "GAWALL", Cell(_InfPhysPatch.X + 4, _InfPhysPatch.Y + 2));
			UnitClass * mmch = InfPhys_Spawn_Unit("MMCH", PlayerPtr, InfPhys_Cell_Coord(_InfPhysPatch, 1, 3, 128, 128), DIR_E);
			if (mmch == NULL) {
				DebugString("[INFPHYSTEST] ERROR stage=3 spawn failed ALL_PASSED=0\n");
				_InfPhysStage = 99;
				return;
			}
			_InfPhysVehId = mmch->Fetch_ID();
			_InfPhysIdA = -1;
			_InfPhysSawKbA = false;
			_InfPhysSpawned = false;
			Cell const dest(_InfPhysPatch.X + 10, _InfPhysPatch.Y + 3);
			mmch->Assign_Mission(MISSION_MOVE);
			mmch->Assign_Destination(&Map[dest]);
			DebugString("[INFPHYSTEST] stage=3 start frame=%d\n", (int)Frame);
			_InfPhysStage = 3;
			_InfPhysTimer = 0;
		}
		return;
	}

	if (_InfPhysStage == 3) {
		_InfPhysTimer++;
		UnitClass * mmch = InfPhys_Find_Unit(_InfPhysVehId);
		if (!_InfPhysSpawned && mmch != NULL && mmch->Center_Coord().As_Cell().X >= _InfPhysPatch.X + 2) {
			InfantryClass * cyb = InfPhys_Spawn_Infantry("CYBORG", foe, InfPhys_Cell_Coord(_InfPhysPatch, 4, 3, 128, 128), DIR_W);
			if (cyb == NULL) {
				DebugString("[INFPHYSTEST] ERROR stage=3 dummy spawn failed ALL_PASSED=0\n");
				_InfPhysStage = 99;
				return;
			}
			_InfPhysIdA = cyb->Fetch_ID();
			_InfPhysStartHpA = cyb->Strength;
			_InfPhysSpawned = true;
		}
		InfantryClass * cyb = InfPhys_Find_Infantry(_InfPhysIdA);
		if (cyb != NULL && cyb->Is_Knocked_Back()) _InfPhysSawKbA = true;
		bool const arrived = _InfPhysSpawned && ((mmch == NULL) || (mmch->Center_Coord().As_Cell().X >= _InfPhysPatch.X + 8));
		if ((_InfPhysSawKbA && _InfPhysTimer >= 45 && arrived) || _InfPhysTimer >= 220) {
			int const c_alive = (cyb != NULL && cyb->Strength > 0) ? 1 : 0;
			int const c_hp = cyb != NULL ? cyb->Strength : -1;
			_InfPhysPass[2] = _InfPhysSpawned && (c_alive == 1) && (c_hp < _InfPhysStartHpA) && _InfPhysSawKbA;
			DebugString("[INFPHYSTEST] stage=3 done frame=%d pass=%d cyb_alive=%d cyb_hp=%d/%d cyb_kb=%d\n",
				(int)Frame, (int)_InfPhysPass[2], c_alive, c_hp, _InfPhysStartHpA, (int)_InfPhysSawKbA);

			InfPhys_Clear_Patch(_InfPhysPatch);
			InfantryClass * a = InfPhys_Spawn_Infantry("E1", foe, InfPhys_Cell_Coord(_InfPhysPatch, 5, 3, 200, 128), DIR_W);
			InfantryClass * b = InfPhys_Spawn_Infantry("E1", foe, InfPhys_Cell_Coord(_InfPhysPatch, 5, 3, 56, 128), DIR_E);
			InfantryClass * c = InfPhys_Spawn_Infantry("E1", foe, InfPhys_Cell_Coord(_InfPhysPatch, 5, 3, 128, 200), DIR_N);
			if (a == NULL || b == NULL || c == NULL) {
				DebugString("[INFPHYSTEST] ERROR stage=4 spawn failed ALL_PASSED=0\n");
				_InfPhysStage = 99;
				return;
			}
			_InfPhysIdA = a->Fetch_ID();
			_InfPhysIdB = b->Fetch_ID();
			_InfPhysIdC = c->Fetch_ID();
			_InfPhysSaved = false;
			_InfPhysReloadedKb = false;
			WarheadTypeClass const * he = WarheadTypeClass::From_Name("ARTYHE");
			if (he == NULL) he = WarheadTypeClass::From_Name("HE");
			if (he == NULL) he = Rule->C4Warhead;
			Explosion_Damage(InfPhys_Cell_Coord(_InfPhysPatch, 5, 3, 128, 128), 50, NULL, he, false);
			DebugString("[INFPHYSTEST] stage=4 start frame=%d warhead=%s\n", (int)Frame, he ? he->IniName.c_str() : "null");
			_InfPhysStage = 4;
			_InfPhysTimer = 0;
		}
		return;
	}

	if (_InfPhysStage == 4) {
		_InfPhysTimer++;
		if (!_InfPhysSaved) {
			InfantryClass * a = InfPhys_Find_Infantry(_InfPhysIdA);
			InfantryClass * b = InfPhys_Find_Infantry(_InfPhysIdB);
			InfantryClass * c = InfPhys_Find_Infantry(_InfPhysIdC);
			bool const any_kb = (a && a->Is_Knocked_Back()) || (b && b->Is_Knocked_Back()) || (c && c->Is_Knocked_Back());
			if (any_kb) {
				_InfPhysSaved = true;
				bool const saved = Save_Game("INFPHYS.SAV", "InfPhys Bench");
				Clear_Active_Playthrough_Run();
				bool const loaded = saved && Load_Game("INFPHYS.SAV");
				a = InfPhys_Find_Infantry(_InfPhysIdA);
				b = InfPhys_Find_Infantry(_InfPhysIdB);
				c = InfPhys_Find_Infantry(_InfPhysIdC);
				_InfPhysReloadedKb = loaded && ((a && a->Is_Knocked_Back()) || (b && b->Is_Knocked_Back()) || (c && c->Is_Knocked_Back()));
				DebugString("[INFPHYSTEST] stage=4 saveload saved=%d loaded=%d reloaded_kb=%d\n", (int)saved, (int)loaded, (int)_InfPhysReloadedKb);
			} else if (_InfPhysTimer >= 40) {
				DebugString("[INFPHYSTEST] stage=4 no knockback triggered from HE blast\n");
				_InfPhysSaved = true;
			}
			return;
		}

		InfantryClass * a = InfPhys_Find_Infantry(_InfPhysIdA);
		InfantryClass * b = InfPhys_Find_Infantry(_InfPhysIdB);
		InfantryClass * c = InfPhys_Find_Infantry(_InfPhysIdC);
		bool const any_kb = (a && a->Is_Knocked_Back()) || (b && b->Is_Knocked_Back()) || (c && c->Is_Knocked_Back());
		if (!any_kb || _InfPhysTimer >= 160) {
			int const occ_mismatch = InfPhys_Audit_Occupy_Bits(_InfPhysPatch);
			_InfPhysPass[3] = _InfPhysReloadedKb && !any_kb && (occ_mismatch == 0);
			bool const all = _InfPhysPass[0] && _InfPhysPass[1] && _InfPhysPass[2] && _InfPhysPass[3];
			DebugString("[INFPHYSTEST] ALL_PASSED=%d s1=%d s2=%d s3=%d s4=%d occ_mismatch=%d\n",
				(int)all, (int)_InfPhysPass[0], (int)_InfPhysPass[1], (int)_InfPhysPass[2], (int)_InfPhysPass[3], occ_mismatch);
			_InfPhysStage = 90;
		}
	}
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

static BuildingClass * Htol_Place_Instant_Building(HouseClass * house, char const * name, Cell fallback)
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


static Cell AirHarv_Find_Water_Site(Cell const & anchor, int min_dist_from_used, std::vector<Cell> const & used)
{
	Cell best = CELL_NONE;
	int best_d = INT_MAX;
	int const x0 = Map.LocalRect.X + 4;
	int const y0 = Map.LocalRect.Y + 4;
	int const x1 = Map.LocalRect.X + Map.LocalRect.Width - 7;
	int const y1 = Map.LocalRect.Y + Map.LocalRect.Height - 7;
	for (int y = y0; y <= y1; y++) {
		for (int x = x0; x <= x1; x++) {
			bool ok = true;
			for (int dy = 0; dy < 3 && ok; dy++) {
				for (int dx = 0; dx < 3 && ok; dx++) {
					Cell const c((short)(x + dx), (short)(y + dy));
					if (!Map.In_Local_Radar(c)) { ok = false; break; }
					CellClass const & cell = Map[c];
					if (cell.Land_Type() != LAND_WATER || cell.Cell_Building() != NULL || cell.IsUnderBridge) {
						ok = false;
						break;
					}
				}
			}
			if (!ok) continue;
			Cell const cand((short)x, (short)y);
			bool far_enough = true;
			for (Cell const & u : used) {
				if (std::abs(cand.X - u.X) < min_dist_from_used && std::abs(cand.Y - u.Y) < min_dist_from_used) {
					far_enough = false;
					break;
				}
			}
			if (!far_enough) continue;
			int const d = std::abs(cand.X - anchor.X) + std::abs(cand.Y - anchor.Y);
			if (d >= 5 && d < best_d) {
				best_d = d;
				best = cand;
			}
		}
	}
	return best;
}


static Cell AirHarv_Find_Tiberium_Near_Water(Cell & out_water)
{
	std::vector<Cell> none;
	Cell best_tib = CELL_NONE;
	Cell best_water = CELL_NONE;
	int best_dist = INT_MAX;
	int const x0 = Map.LocalRect.X + 4;
	int const y0 = Map.LocalRect.Y + 4;
	int const x1 = Map.LocalRect.X + Map.LocalRect.Width - 5;
	int const y1 = Map.LocalRect.Y + Map.LocalRect.Height - 5;
	for (int y = y0; y <= y1; y += 2) {
		for (int x = x0; x <= x1; x += 2) {
			Cell const c((short)x, (short)y);
			if (!Map.In_Local_Radar(c) || Map[c].Land_Type() != LAND_TIBERIUM) continue;
			Cell const w = AirHarv_Find_Water_Site(c, 0, none);
			if (w == CELL_NONE) continue;
			int const d = std::abs(w.X - c.X) + std::abs(w.Y - c.Y);
			if (d >= 6 && d < best_dist) {
				best_dist = d;
				best_tib = c;
				best_water = w;
			}
		}
	}
	out_water = best_water;
	return best_tib;
}


static UnitClass * AirHarv_Find_Unit(int id)
{
	for (int i = 0; i < Units.Count(); i++) {
		if (Units[i] != NULL && Units[i]->IsActive && !Units[i]->IsInLimbo && Units[i]->Fetch_ID() == id) {
			return Units[i];
		}
	}
	return NULL;
}


static BuildingClass * AirHarv_Find_Rig(int id)
{
	for (int i = 0; i < Buildings.Count(); i++) {
		if (Buildings[i] != NULL && Buildings[i]->IsActive && !Buildings[i]->IsInLimbo && Buildings[i]->Fetch_ID() == id) {
			return Buildings[i];
		}
	}
	return NULL;
}


static int AirHarv_Count_Owned(HouseClass const * house, UnitType oh07_id)
{
	int count = 0;
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass const * u = Units[i];
		if (u != NULL && u->IsActive && !u->IsInLimbo && u->House == house && u->Class->HeapID == (int)oh07_id) {
			count++;
		}
	}
	return count;
}


static HouseClass * AirHarv_Neutral_House(void)
{
	for (int i = 0; i < Houses.Count(); i++) {
		if (Houses[i] != NULL && Houses[i]->Class != NULL && Houses[i]->Class->IsMultiplayPassive) {
			return Houses[i];
		}
	}
	return Rival_House();
}


static BuildingClass * AirHarv_Place_Water_Rig(char const * name, HouseClass * owner, Cell const & at)
{
	StructType const sid = BuildingTypeClass::From_Name(name);
	if (sid == STRUCT_NONE || owner == NULL || at == CELL_NONE) return NULL;
	BuildingClass * b = new BuildingClass(BuildingTypes[(int)sid], owner);
	if (b == NULL) return NULL;
	ScenarioInit++;
	bool const ok = b->Unlimbo(at.As_Coord(), DIR_N);
	ScenarioInit--;
	if (!ok) {
		delete b;
		return NULL;
	}
	return b;
}


static void Step_AirHarv_Bench(void)
{
	if (PlayerPtr == NULL || Frame < 15 || _AirHarvStage >= 5) return;

	UnitType const oh07_id = UnitTypeClass::From_Name("OH07");
	StructType const caplat_id = BuildingTypeClass::From_Name("CAPLAT");
	UnitType const harv_id = UnitTypeClass::From_Name("HARV");
	if (oh07_id == UNIT_NONE || caplat_id == STRUCT_NONE || harv_id == UNIT_NONE) {
		if (_AirHarvStage == 0) {
			DebugString("[AIRHARVTEST] ERROR missing types oh07=%d caplat=%d harv=%d\n", (int)oh07_id, (int)caplat_id, (int)harv_id);
			_AirHarvStage = 99;
		}
		return;
	}
	UnitTypeClass const * oh07_type = UnitTypes[(int)oh07_id];

	if (_AirHarvStage == 0) {
		Cell water_site = CELL_NONE;
		Cell const tib_site = AirHarv_Find_Tiberium_Near_Water(water_site);
		if (tib_site == CELL_NONE || water_site == CELL_NONE) {
			DebugString("[AIRHARVTEST] ERROR could not find coastal water near Tiberium\n");
			_AirHarvStage = 99;
			return;
		}

		PlayerPtr->Refund_Money(20000);
		BuildingClass * powr = Htol_Place_Instant_Building(PlayerPtr, "GAPOWR", tib_site);
		BuildingClass * fact = Htol_Place_Instant_Building(PlayerPtr, "GAOLLW", tib_site);
		if (fact == NULL) {
			fact = Htol_Place_Instant_Building(PlayerPtr, "GAWEAP", tib_site);
		}
		Map.Sight_From(water_site, 24, PlayerPtr, false);
		Map.Sight_From(tib_site, 24, PlayerPtr, false);
		PlayerPtr->Recalc_Power_Drain();
		PlayerPtr->IsRecalcNeeded = true;

		HouseClass * neutral = AirHarv_Neutral_House();
		if (neutral == NULL) {
			DebugString("[AIRHARVTEST] ERROR no Neutral house found\n");
			_AirHarvStage = 99;
			return;
		}
		BuildingClass * rig = AirHarv_Place_Water_Rig("CAPLAT", neutral, water_site);
		if (rig == NULL) {
			DebugString("[AIRHARVTEST] ERROR failed to place CAPLAT at %d,%d\n", (int)water_site.X, (int)water_site.Y);
			_AirHarvStage = 99;
			return;
		}
		// Pre-stock like RMG so we also test neutral tank fill (30 -> 58) and captured overflow.
		if (rig->Storage.Get_Total_Amount() == 0 && rig->Class->Capacity >= 60) {
			rig->Storage.Increase_Amount(30, 0);
			neutral->Tiberium.Increase_Amount(30, 0);
		}

		int const pre_cap_build = PlayerPtr->Can_Build(oh07_type, false, false);
		UnitClass * stock_harv = dynamic_cast<UnitClass *>(Make_Techno("HARV", PlayerPtr, tib_site));
		int const harv_rejected = (stock_harv != NULL && stock_harv->Transmit_Message(RADIO_CAN_LOAD, rig) != RADIO_ROGER) ? 1 : 0;
		if (stock_harv != NULL) {
			stock_harv->Assign_Mission(MISSION_GUARD);
		}

		UnitClass * spawned = NULL;
		int neutral_cnt = 0;
		int player_cnt = 0;
		for (int i = 0; i < Units.Count(); i++) {
			UnitClass * u = Units[i];
			if (u != NULL && u->IsActive && !u->IsInLimbo && u->Class->HeapID == (int)oh07_id) {
				if (u->House == neutral) {
					neutral_cnt++;
					spawned = u;
				} else if (u->House == PlayerPtr) {
					player_cnt++;
				}
			}
		}

		// Verify indestructibility against both normal and forced damage.
		int indestr_ok = 0;
		if (spawned != NULL) {
			int const hp0 = spawned->Strength;
			int dmg1 = 500;
			int dmg2 = spawned->Strength * 2;
			ResultType const r1 = spawned->Take_Damage(dmg1, 0, Rule->C4Warhead, NULL, false, false);
			ResultType const r2 = spawned->Take_Damage(dmg2, 0, Rule->C4Warhead, NULL, true, true);
			if (r1 == RESULT_NONE && r2 == RESULT_NONE && spawned->IsActive && spawned->Strength == hp0 && hp0 > 0) {
				indestr_ok = 1;
			}
		}

		int const live_hva = (oh07_type->Voxel.MotLib != NULL && !oh07_type->Voxel.MotLib->Load_Failed()) ? (int)oh07_type->Voxel.MotLib->Get_Frame_Count() : 0;
		int const hva_frames = VoxMeta::Resolve_Hva_Frames(live_hva, VoxMeta::Global().Find(oh07_type->Graphic_Name()));
		int const vox_ok = ((oh07_type->Voxel.VoxLib != NULL && oh07_type->Voxel.MotLib != NULL)
			|| (VoxMeta::Global().Find(oh07_type->Graphic_Name()) != nullptr && (Vehicle3D::Has_Candidate(*oh07_type) || !Vehicle3D::Enabled()))) ? 1 : 0;
		int const perched_ok = (spawned != NULL && spawned->Is_Aerial_Perched()
			&& Point2D(spawned->PositionCoord).Distance_To(Point2D(rig->Docking_Coord())) <= 16) ? 1 : 0;
		int const pad_agl = (spawned != NULL) ? spawned->HeightAGL : -1;

		if (TacticalMap != NULL) {
			TacticalMap->Set_Tactical_Position(rig->Docking_Coord());
		}

		DebugString("[AIRHARVTEST] stage=0 frame=%d rig=%d,%d tib=%d,%d powr=%d fact=%d neutral_cnt=%d player_cnt=%d perched=%d pad_agl=%d pre_build=%d harv_rej=%d indestr=%d vox=%d hva=%d\n",
			(int)Frame, (int)water_site.X, (int)water_site.Y, (int)tib_site.X, (int)tib_site.Y,
			(int)(powr != NULL), (int)(fact != NULL), neutral_cnt, player_cnt, perched_ok, pad_agl,
			pre_cap_build, harv_rejected, indestr_ok, vox_ok, hva_frames);

		if (neutral_cnt != 1 || player_cnt != 0 || !perched_ok || pre_cap_build != 0 || !harv_rejected || !indestr_ok || !vox_ok || hva_frames != 16) {
			DebugString("[AIRHARVTEST] ERROR stage=0 invariant failed\n");
			_AirHarvStage = 99;
			return;
		}
		_AirHarvRigId = rig->Fetch_ID();
		_AirHarvUnitId = spawned->Fetch_ID();
		_AirHarvCreditsBefore = rig->Storage.Get_Total_Amount();
		_AirHarvStage = 1;
		_AirHarvTimer = 0;
		return;
	}

	BuildingClass * rig = AirHarv_Find_Rig(_AirHarvRigId);
	UnitClass * oh07 = AirHarv_Find_Unit(_AirHarvUnitId);
	HouseClass * neutral = AirHarv_Neutral_House();
	if (rig == NULL || oh07 == NULL || neutral == NULL) {
		DebugString("[AIRHARVTEST] ERROR frame=%d lost rig=%d or oh07=%d in stage=%d\n", (int)Frame, (int)(rig != NULL), (int)(oh07 != NULL), _AirHarvStage);
		_AirHarvStage = 99;
		return;
	}

	if (_AirHarvStage == 1) {
		_AirHarvTimer++;
		Map.Sight_From(oh07->Center_Coord().As_Cell(), 10, PlayerPtr, false);
		if (TacticalMap != NULL && _AirHarvTimer >= 12) {
			TacticalMap->Set_Tactical_Position(oh07->Is_Aerial_Perched() ? rig->Docking_Coord() : oh07->Center_Coord());
		}
		if (oh07->Is_Aerial_Flight_Active() && !oh07->Is_Aerial_Perched() && oh07->HeightAGL >= 300) {
			if (!_AirHarvSawAirOut) {
				_AirHarvSawAirOut = true;
				DebugString("[AIRHARVTEST] stage=1 frame=%d outbound_flight agl=%d\n", (int)Frame, oh07->HeightAGL);
			}
		}
		if (_AirHarvSawAirOut && !oh07->Is_Aerial_Flight_Active() && oh07->HeightAGL == 0 && oh07->Tiberium_Load() > 0.0) {
			if (!_AirHarvSawWheelHarv) {
				_AirHarvSawWheelHarv = true;
				DebugString("[AIRHARVTEST] stage=1 frame=%d wheeled_harvest load=%.2f harvesting=%d\n",
					(int)Frame, oh07->Tiberium_Load(), (int)oh07->IsHarvesting);
			}
		}
		// Wait for full autonomous neutral harvest + return + unload into the neutral rig.
		if (_AirHarvSawAirOut && _AirHarvSawWheelHarv && oh07->Is_Aerial_Perched() && oh07->Tiberium_Load() == 0.0) {
			int const rig_bails_after = rig->Storage.Get_Total_Amount();
			int const rig_gained = rig_bails_after - _AirHarvCreditsBefore;
			int const pad_dist = Point2D(oh07->PositionCoord).Distance_To(Point2D(rig->Docking_Coord()));

			// Capture the rig while the civilian OH-07 is actively perched on it!
			bool const cap_ok = rig->Captured(PlayerPtr);
			PlayerPtr->Recalc_Power_Drain();
			int const post_cap_build = PlayerPtr->Can_Build(oh07_type, false, false);
			int const still_neutral = (oh07->House == neutral) ? 1 : 0;
			int const neutral_after = AirHarv_Count_Owned(neutral, oh07_id);
			int const player_after = AirHarv_Count_Owned(PlayerPtr, oh07_id);

			DebugString("[AIRHARVTEST] stage=1 frame=%d neutral_unload bails=%d->%d (+%d) pad_dist=%d cap=%d still_neutral=%d n_cnt=%d p_cnt=%d post_build=%d\n",
				(int)Frame, _AirHarvCreditsBefore, rig_bails_after, rig_gained, pad_dist,
				(int)cap_ok, still_neutral, neutral_after, player_after, post_cap_build);

			if (rig_gained <= 0 || pad_dist > 24 || !cap_ok || !still_neutral || neutral_after != 1 || player_after != 0 || post_cap_build != 0) {
				DebugString("[AIRHARVTEST] ERROR stage=1 neutral unload or capture invariant failed\n");
				_AirHarvStage = 99;
				return;
			}

			// Stage 2: let the civilian OH-07 automatically fly out, harvest, mid-flight save/load, and unload at the CAPTURED rig.
			_AirHarvCreditsBefore = PlayerPtr->Available_Money();
			_AirHarvStage = 2;
			_AirHarvTimer = 0;
		} else if (_AirHarvTimer > 1600) {
			DebugString("[AIRHARVTEST] ERROR stage=1 timeout air_out=%d wheel_harv=%d load=%.2f agl=%d air=%d perched=%d mission=%d\n",
				(int)_AirHarvSawAirOut, (int)_AirHarvSawWheelHarv, oh07->Tiberium_Load(), oh07->HeightAGL,
				(int)oh07->Is_Aerial_Flight_Active(), (int)oh07->Is_Aerial_Perched(), (int)oh07->Get_Mission());
			_AirHarvStage = 99;
		}
		return;
	}

	if (_AirHarvStage == 2) {
		_AirHarvTimer++;
		Map.Sight_From(oh07->Center_Coord().As_Cell(), 10, PlayerPtr, false);
		if (TacticalMap != NULL) {
			TacticalMap->Set_Tactical_Position(oh07->Is_Aerial_Perched() ? rig->Docking_Coord() : oh07->Center_Coord());
		}

		// Save/Load round-trip while cruising back to the CAPTURED rig with full payload.
		if (!_AirHarvSaved && oh07->Tiberium_Load() >= 0.9 && oh07->Is_Aerial_Flight_Active() && !oh07->Is_Aerial_Perched() && oh07->HeightAGL >= 350) {
			_AirHarvSaved = Save_Game("AIRHARVBENCH.SAV", "AirHarv Bench");
			DebugString("[AIRHARVTEST] stage=2 frame=%d midflight_saved=%d agl=%d load=%.2f\n",
				(int)Frame, (int)_AirHarvSaved, oh07->HeightAGL, oh07->Tiberium_Load());
			return;
		}
		if (_AirHarvSaved && !_AirHarvLoaded) {
			_AirHarvLoaded = true;
			bool const loaded = Load_Game("AIRHARVBENCH.SAV");
			oh07 = AirHarv_Find_Unit(_AirHarvUnitId);
			rig = AirHarv_Find_Rig(_AirHarvRigId);
			neutral = AirHarv_Neutral_House();
			DebugString("[AIRHARVTEST] stage=2 frame=%d midflight_loaded=%d oh07=%d rig=%d agl=%d air=%d load=%.2f neutral=%d\n",
				(int)Frame, (int)loaded, (int)(oh07 != NULL), (int)(rig != NULL),
				oh07 ? oh07->HeightAGL : -1, oh07 ? (int)oh07->Is_Aerial_Flight_Active() : -1,
				oh07 ? oh07->Tiberium_Load() : -1.0, (oh07 && neutral && oh07->House == neutral) ? 1 : 0);
			if (!loaded || oh07 == NULL || rig == NULL || !oh07->Is_Aerial_Flight_Active() || oh07->Tiberium_Load() < 0.9 || oh07->House != neutral) {
				DebugString("[AIRHARVTEST] ERROR stage=2 save/load check failed\n");
				_AirHarvStage = 99;
			}
			return;
		}

		if (_AirHarvLoaded && oh07->Is_Aerial_Perched() && oh07->Tiberium_Load() == 0.0) {
			int const credits_after = PlayerPtr->Available_Money();
			int const gained = credits_after - _AirHarvCreditsBefore;
			int const pad_dist = Point2D(oh07->PositionCoord).Distance_To(Point2D(rig->Docking_Coord()));
			int const still_neutral = (oh07->House == neutral) ? 1 : 0;
			DebugString("[AIRHARVTEST] stage=2 frame=%d captured_unload_done gained=%d pad_dist=%d agl=%d still_neutral=%d\n",
				(int)Frame, gained, pad_dist, oh07->HeightAGL, still_neutral);
			if (gained <= 0 || pad_dist > 24 || !still_neutral) {
				DebugString("[AIRHARVTEST] ERROR stage=2 unload credits=%d pad_dist=%d still_neutral=%d\n", gained, pad_dist, still_neutral);
				_AirHarvStage = 99;
				return;
			}

			// Stage 3 setup: top up civilian oh07 #1 and spawn a second loaded civilian OH07 so both contend for the captured CAPLAT.
			oh07->Storage.Increase_Amount(28, 0);
			oh07->Assign_Mission(MISSION_HARVEST);
			UnitClass * oh07_2 = new UnitClass(const_cast<UnitTypeClass *>(oh07_type), neutral);
			if (oh07_2 != NULL) {
				Coord spawn_pt = rig->Docking_Coord();
				spawn_pt.X += 640;
				spawn_pt.Y += 320;
				ScenarioInit++;
				bool const ok2 = oh07_2->Unlimbo(spawn_pt, DIR_NW);
				ScenarioInit--;
				if (ok2) {
					oh07_2->Storage.Increase_Amount(28, 0);
					oh07_2->Engage_Aerial_Flight(spawn_pt, false, true);
					oh07_2->Assign_Mission(MISSION_HARVEST);
					oh07_2->Commence();
					_AirHarvUnit2Id = oh07_2->Fetch_ID();
				} else {
					delete oh07_2;
				}
			}
			_AirHarvCreditsBefore = PlayerPtr->Available_Money();
			_AirHarvStage = 3;
			_AirHarvTimer = 0;
		} else if (_AirHarvTimer > 1600) {
			DebugString("[AIRHARVTEST] ERROR stage=2 timeout saved=%d loaded=%d load=%.2f agl=%d perched=%d air=%d mission=%d\n",
				(int)_AirHarvSaved, (int)_AirHarvLoaded, oh07->Tiberium_Load(), oh07->HeightAGL,
				(int)oh07->Is_Aerial_Perched(), (int)oh07->Is_Aerial_Flight_Active(), (int)oh07->Get_Mission());
			_AirHarvStage = 99;
		}
		return;
	}

	if (_AirHarvStage == 3) {
		_AirHarvTimer++;
		if (TacticalMap != NULL) {
			TacticalMap->Set_Tactical_Position(rig->Docking_Coord());
		}
		UnitClass * oh07_2 = AirHarv_Find_Unit(_AirHarvUnit2Id);
		if (oh07_2 == NULL) {
			DebugString("[AIRHARVTEST] ERROR stage=3 missing second OH07\n");
			_AirHarvStage = 99;
			return;
		}
		if (oh07_2->Is_Aerial_Flight_Active() && !oh07_2->Is_Aerial_Perched() && oh07->Is_Aerial_Perched()) {
			_AirHarvSawHoverWait = true;
		}
		if (oh07_2->Is_Aerial_Perched() && oh07_2->Tiberium_Load() == 0.0) {
			int const gained2 = PlayerPtr->Available_Money() - _AirHarvCreditsBefore;
			DebugString("[AIRHARVTEST] stage=3 frame=%d second_harv_unloaded hover_wait=%d gained2=%d\n",
				(int)Frame, (int)_AirHarvSawHoverWait, gained2);

			// Stage 4: verify all 3 remaining orientations (CAPLATE, CAPLATW, CAPLATN) auto-spawn 1 Neutral OH07,
			// recapture does not duplicate or flip OH07, and destroying a rig spares its indestructible perched OH07.
			std::vector<Cell> used;
			used.push_back(rig->PositionCell);
			HouseClass * rival = Rival_House();
			char const * const orients[3] = { "CAPLATE", "CAPLATW", "CAPLATN" };
			int orient_ok = 0;
			int recapture_ok = 1;
			int destroy_surv_ok = 0;
			for (int k = 0; k < 3; k++) {
				Cell const site = AirHarv_Find_Water_Site(rig->PositionCell, 4, used);
				if (site == CELL_NONE) continue;
				used.push_back(site);
				int const before_n = AirHarv_Count_Owned(neutral, oh07_id);
				BuildingClass * b = AirHarv_Place_Water_Rig(orients[k], neutral, site);
				if (b == NULL) continue;
				Coord const dc = b->Docking_Coord();
				Coord const cc = b->Center_Coord();
				int const dx = dc.X - cc.X;
				int const dy = dc.Y - cc.Y;
				int const dz = dc.Z - Map.Get_Height_GL(b->PositionCoord);
				int const after_place = AirHarv_Count_Owned(neutral, oh07_id);

				UnitClass * pad_unit = NULL;
				for (int u = 0; u < Units.Count(); u++) {
					UnitClass * cand = Units[u];
					if (cand != NULL && cand->IsActive && !cand->IsInLimbo && cand->Class->HeapID == (int)oh07_id
						&& Point2D(cand->PositionCoord).Distance_To(Point2D(dc)) <= 32) {
						pad_unit = cand;
						break;
					}
				}

				b->Captured(PlayerPtr);
				if (k == 0 && rival != NULL) {
					b->Captured(rival);
					b->Captured(PlayerPtr);
				}
				int const after_cap_n = AirHarv_Count_Owned(neutral, oh07_id);
				int const after_cap_p = AirHarv_Count_Owned(PlayerPtr, oh07_id);
				if (after_cap_n != after_place || after_cap_p != 0 || (pad_unit != NULL && pad_unit->House != neutral)) {
					recapture_ok = 0;
				}
				if (k == 2 && pad_unit != NULL) {
					int const hp_before = pad_unit->Strength;
					int kill = b->Strength * 2;
					b->Take_Damage(kill, 0, Rule->C4Warhead, NULL, true, true);
					if (pad_unit->IsActive && !pad_unit->IsInLimbo && pad_unit->Strength == hp_before) {
						destroy_surv_ok = 1;
					}
				}
				DebugString("[AIRHARVTEST] stage=4 orient=%s dx=%d dy=%d dz=%d init_spawn=%d recap_ok=%d destroy_surv=%d\n",
					orients[k], dx, dy, dz, after_place - before_n, recapture_ok, destroy_surv_ok);
				if (dz == 295 && after_place == before_n + 1) {
					orient_ok++;
				}
			}
			if (gained2 > 0 && orient_ok == 3 && recapture_ok == 1 && destroy_surv_ok == 1) {
				DebugString("[AIRHARVTEST] frame=%d ALL_PASSED=1\n", (int)Frame);
				_AirHarvStage = 5;
			} else {
				DebugString("[AIRHARVTEST] ERROR stage=4 gained2=%d orient_ok=%d recap_ok=%d destroy_surv=%d\n",
					gained2, orient_ok, recapture_ok, destroy_surv_ok);
				_AirHarvStage = 99;
			}
		} else if (_AirHarvTimer > 1200) {
			DebugString("[AIRHARVTEST] ERROR stage=3 timeout oh07_2 load=%.2f agl=%d air=%d perched=%d\n",
				oh07_2->Tiberium_Load(), oh07_2->HeightAGL, (int)oh07_2->Is_Aerial_Flight_Active(), (int)oh07_2->Is_Aerial_Perched());
			_AirHarvStage = 99;
		}
	}
}


void Benchplay_Log_Memory(char const * when)
{
	PROCESS_MEMORY_COUNTERS memory = {};
	if (K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))) {
		DebugString("BENCH memory when=%s frame=%d working=%uMB peak_working=%uMB commit=%uMB peak_commit=%uMB\n", when, (int)Frame,
			(unsigned)(memory.WorkingSetSize >> 20), (unsigned)(memory.PeakWorkingSetSize >> 20),
			(unsigned)(memory.PagefileUsage >> 20), (unsigned)(memory.PeakPagefileUsage >> 20));
		DebugString("BENCH mem frame=%d when=%s %s\n", (int)Frame, when, MemStats::Line().c_str());
		FrameProf::PopinStats const pop = FrameProf::Total_Popin();
		DebugString("BENCH popin when=%s frame=%d frames=%u jumped=%llu fallback2d=%llu standin=%llu miss_max_ms=%.2f reloads=%llu sign_standin=%llu terrain_coarse=%llu d3d12_creates=%llu tex_live=%llu tex_live_max=%llu invisible3d=%llu\n",
			when, (int)Frame, pop.Frames, pop.ViewJumped, pop.MeshFallback2D, pop.MeshStandinStage,
			pop.MeshMissWaitMaxMs, pop.MeshReloads, pop.SignStandin, pop.TerrainCoarse,
			pop.D3D12TexCreates, pop.TexHandlesLive, pop.TexHandlesLiveMax, pop.Invisible3D);
	}
}


static AircraftClass * Flight_Find_Aircraft_By_ID(int id)
{
	if (id < 0) return(NULL);
	for (int i = 0; i < Aircraft.Count(); i++) {
		AircraftClass * a = Aircraft[i];
		if (a != NULL && a->IsActive && !a->IsInLimbo && a->Fetch_ID() == id) {
			return(a);
		}
	}
	return(NULL);
}

static BuildingClass * Flight_Find_Building_By_ID(int id)
{
	if (id < 0) return(NULL);
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * b = Buildings[i];
		if (b != NULL && b->IsActive && !b->IsInLimbo && b->Fetch_ID() == id) {
			return(b);
		}
	}
	return(NULL);
}

static InfantryClass * Flight_Find_Infantry_By_ID(int id)
{
	if (id < 0) return(NULL);
	for (int i = 0; i < Infantry.Count(); i++) {
		InfantryClass * inf = Infantry[i];
		if (inf != NULL && inf->IsActive && !inf->IsInLimbo && inf->Fetch_ID() == id) {
			return(inf);
		}
	}
	return(NULL);
}

static Cell Flight_Find_Target_Cell(Cell const & origin, int dx, int dy)
{
	int const steps = std::max(1, std::max(std::abs(dx), std::abs(dy)));
	for (int s = steps; s >= 0; s--) {
		Cell const c(origin.X + (dx * s) / steps, origin.Y + (dy * s) / steps);
		if (Map.In_Local_Radar(c) && Map[c].Is_Clear_To_Move(SPEED_TRACK, true, true)) {
			return(c);
		}
	}
	return(origin);
}

struct FlightOrcaSnap {
	Coord Pos = COORD_NONE;
	int VelX = 0;
	int VelY = 0;
	int VelZ = 0;
	int RemX = 0;
	int RemY = 0;
	int RemZ = 0;
	unsigned int CRC = 0;
};
static FlightOrcaSnap _FlightSnap[4];

static FlightOrcaSnap Flight_Snapshot(AircraftClass const * orca)
{
	FlightOrcaSnap s;
	s.Pos = orca->PositionCoord;
	if (FlyLocomotionClass const * fly = dynamic_cast<FlyLocomotionClass const *>(orca->Locomotion.GetInterfacePtr())) {
		s.VelX = fly->Vel_X_Q8();
		s.VelY = fly->Vel_Y_Q8();
		s.VelZ = fly->Vel_Z_Q8();
		CRCEngine crc;
		fly->Compute_CRC(crc);
		s.CRC = crc();
	}
	return(s);
}

static UnitClass * Flight_Find_Unit_By_ID(int id)
{
	if (id < 0) return(NULL);
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass * u = Units[i];
		if (u != NULL && u->IsActive && !u->IsInLimbo && u->Fetch_ID() == id) {
			return(u);
		}
	}
	return(NULL);
}

static void Step_Flight_Bench(void)
{
	if (PlayerPtr == NULL || Frame < 15 || _FlightStage >= 5) return;

	if (_FlightStage == 0) {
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
		PlayerPtr->Refund_Money(25000);
		Cell const cy = yard->Center_Coord().As_Cell();
		Htol_Place_Instant_Building(PlayerPtr, "GAPOWR", Cell(cy.X - 4, cy.Y));
		Htol_Place_Instant_Building(PlayerPtr, "GARADR", Cell(cy.X, cy.Y - 4));
		Htol_Place_Instant_Building(PlayerPtr, "GAPILE", Cell(cy.X + 4, cy.Y - 4));

		Cell const pad_offsets[4] = { Cell(-5, 4), Cell(-2, 4), Cell(2, 4), Cell(5, 4) };
		for (int i = 0; i < 4; i++) {
			BuildingClass * pad = Htol_Place_Instant_Building(PlayerPtr, "GAHPAD", Cell(cy.X + pad_offsets[i].X, cy.Y + pad_offsets[i].Y));
			if (pad == NULL) {
				DebugString("[FLIGHTTEST] ERROR frame=%d stage=0 could not place GAHPAD %d\n", (int)Frame, i);
				_FlightStage = 99;
				return;
			}
			_FlightPadIds[i] = pad->Fetch_ID();
			TechnoClass * orca = Make_Techno("ORCA", PlayerPtr, pad->Docking_Coord().As_Cell());
			if (orca == NULL) {
				DebugString("[FLIGHTTEST] ERROR frame=%d stage=0 could not spawn ORCA %d\n", (int)Frame, i);
				_FlightStage = 99;
				return;
			}
			_FlightOrcaIds[i] = orca->Fetch_ID();
		}

		TechnoClass * carry = Make_Techno("TRNSPORT", PlayerPtr, Cell(cy.X - 8, cy.Y + 4));
		if (carry != NULL) {
			_FlightCarryId = carry->Fetch_ID();
		}
		TechnoClass * tank = Make_Techno("4TNK", PlayerPtr, Cell(cy.X - 8, cy.Y + 6));
		if (tank != NULL) {
			_FlightTankId = tank->Fetch_ID();
		}

		for (int i = 0; i < 3; i++) {
			TechnoClass * jj = Make_Techno("JUMPJET", PlayerPtr, Cell(cy.X + 4 + i, cy.Y));
			if (jj == NULL) {
				DebugString("[FLIGHTTEST] ERROR frame=%d stage=0 could not spawn JUMPJET %d\n", (int)Frame, i);
				_FlightStage = 99;
				return;
			}
			_FlightJumpjetIds[i] = jj->Fetch_ID();
		}

		_FlightTargetCell = Flight_Find_Target_Cell(cy, 16, 2);
		for (int i = 0; i < 4; i++) {
			if (AircraftClass * orca = Flight_Find_Aircraft_By_ID(_FlightOrcaIds[i])) {
				orca->Assign_Mission(MISSION_MOVE);
				orca->Assign_Destination(&Map[_FlightTargetCell]);
			}
		}
		if (TacticalMap != NULL) {
			TacticalMap->Set_Tactical_Position(Map[_FlightTargetCell].Center_Coord());
		}
		DebugString("[FLIGHTTEST] stage=0 frame=%d spawned=4_orca_3_jj carry=%d tank=%d target=%d,%d\n",
			(int)Frame, _FlightCarryId, _FlightTankId, (int)_FlightTargetCell.X, (int)_FlightTargetCell.Y);
		_FlightStage = 1;
		_FlightTimer = 0;
		_FlightBestMinPair = 0;
		_FlightBestMaxPair = 0;
		_FlightCruiseTicks = 0;
		return;
	}

	if (_FlightStage == 1) {
		_FlightTimer++;
		AircraftClass * orcas[4] = {};
		int alive = 0;
		int airborne = 0;
		for (int i = 0; i < 4; i++) {
			orcas[i] = Flight_Find_Aircraft_By_ID(_FlightOrcaIds[i]);
			if (orcas[i] == NULL) continue;
			alive++;
			if (orcas[i]->HeightAGL > 100) airborne++;
		}
		if (alive < 4) {
			DebugString("[FLIGHTTEST] ERROR frame=%d stage=1 lost orca alive=%d\n", (int)Frame, alive);
			_FlightStage = 99;
			return;
		}
		if (TacticalMap != NULL && orcas[0] != NULL) {
			TacticalMap->Set_Tactical_Position(orcas[0]->Center_Coord());
		}
		if (airborne == 4) {
			_FlightCruiseTicks++;
			int min_pair = INT_MAX;
			int max_pair = 0;
			for (int i = 0; i < 4; i++) {
				for (int j = i + 1; j < 4; j++) {
					int const d = ::Distance(Point2D(orcas[i]->PositionCoord), Point2D(orcas[j]->PositionCoord));
					min_pair = std::min(min_pair, d);
					max_pair = std::max(max_pair, d);
				}
			}
			if (min_pair > _FlightBestMinPair) {
				_FlightBestMinPair = min_pair;
				_FlightBestMaxPair = max_pair;
			}
		}
		if (_FlightCruiseTicks >= 40) {
			if (_FlightBestMinPair < 48) {
				DebugString("[FLIGHTTEST] ERROR frame=%d stage=1 weak separation best_min=%d best_max=%d\n",
					(int)Frame, _FlightBestMinPair, _FlightBestMaxPair);
				_FlightStage = 99;
				return;
			}
			DebugString("[FLIGHTTEST] stage=1 frame=%d sep_ok best_min=%d best_max=%d cruise_ticks=%d\n",
				(int)Frame, _FlightBestMinPair, _FlightBestMaxPair, _FlightCruiseTicks);
			for (int i = 0; i < 4; i++) {
				BuildingClass * pad = Flight_Find_Building_By_ID(_FlightPadIds[i]);
				if (pad != NULL) {
					orcas[i]->Assign_Mission(MISSION_ENTER);
					orcas[i]->Assign_Destination(pad);
				}
			}
			if (!_FlightCarryOrdered) {
				AircraftClass * carry = Flight_Find_Aircraft_By_ID(_FlightCarryId);
				UnitClass * tank = Flight_Find_Unit_By_ID(_FlightTankId);
				if (carry != NULL && tank != NULL) {
					carry->Assign_Mission(MISSION_ENTER);
					carry->Assign_Destination(tank);
					_FlightCarryOrdered = true;
				}
			}
			_FlightDockSettle = 0;
			_FlightStage = 2;
			_FlightTimer = 0;
		} else if (_FlightTimer > 900) {
			DebugString("[FLIGHTTEST] ERROR frame=%d stage=1 timeout airborne=%d cruise_ticks=%d\n", (int)Frame, airborne, _FlightCruiseTicks);
			_FlightStage = 99;
		}
		return;
	}

	if (_FlightStage == 2) {
		_FlightTimer++;
		if (AircraftClass * carry = Flight_Find_Aircraft_By_ID(_FlightCarryId)) {
			if (carry->Has_Toted_Vehicle()) {
				_FlightCarryToted = true;
			}
		}
		int docked = 0;
		for (int i = 0; i < 4; i++) {
			AircraftClass * orca = Flight_Find_Aircraft_By_ID(_FlightOrcaIds[i]);
			BuildingClass * pad = Flight_Find_Building_By_ID(_FlightPadIds[i]);
			if (orca != NULL && pad != NULL && orca->HeightAGL == 0 && orca->Contact_With_Whom() == pad &&
				::Distance(Point2D(orca->PositionCoord), Point2D(pad->Docking_Coord())) <= 64) {
				docked++;
			}
		}
		if (docked == 4) {
			_FlightDockSettle++;
			if (_FlightDockSettle >= 15) {
				DebugString("[FLIGHTTEST] stage=2 frame=%d docked=4 carry_toted=%d\n", (int)Frame, (int)_FlightCarryToted);
				for (int i = 0; i < 4; i++) {
					if (AircraftClass * orca = Flight_Find_Aircraft_By_ID(_FlightOrcaIds[i])) {
						orca->Assign_Mission(MISSION_MOVE);
						orca->Assign_Destination(&Map[_FlightTargetCell]);
					}
				}
				for (int i = 0; i < 3; i++) {
					if (InfantryClass * jj = Flight_Find_Infantry_By_ID(_FlightJumpjetIds[i])) {
						Cell const dest = Flight_Find_Target_Cell(_FlightTargetCell, 0, i);
						jj->Assign_Mission(MISSION_MOVE);
						jj->Assign_Destination(&Map[dest]);
					}
				}
				_FlightStage = 3;
				_FlightTimer = 0;
			}
		} else if (_FlightTimer > 1200) {
			DebugString("[FLIGHTTEST] ERROR frame=%d stage=2 docking timeout docked=%d carry_toted=%d\n", (int)Frame, docked, (int)_FlightCarryToted);
			_FlightStage = 99;
		}
		return;
	}

	if (_FlightStage == 3) {
		_FlightTimer++;
		if (!_FlightSaved && _FlightTimer >= 70) {
			int airborne_with_vel = 0;
			int jj_airborne = 0;
			for (int i = 0; i < 4; i++) {
				if (AircraftClass * orca = Flight_Find_Aircraft_By_ID(_FlightOrcaIds[i])) {
					FlyLocomotionClass const * fly = dynamic_cast<FlyLocomotionClass const *>(orca->Locomotion.GetInterfacePtr());
					if (orca->HeightAGL > 100 && fly != NULL && fly->Has_Flight_Vel()) {
						airborne_with_vel++;
						_FlightSnap[i] = Flight_Snapshot(orca);
					}
				}
			}
			for (int i = 0; i < 3; i++) {
				if (InfantryClass * jj = Flight_Find_Infantry_By_ID(_FlightJumpjetIds[i])) {
					if (jj->HeightAGL > 20) jj_airborne++;
				}
			}
			if (airborne_with_vel == 4 && jj_airborne >= 1) {
				_FlightSaved = Save_Game("FLIGHTBENCH.SAV", "Flight Bench");
				DebugString("[FLIGHTTEST] stage=3 frame=%d saved=%d air_vel=%d jj_air=%d\n",
					(int)Frame, (int)_FlightSaved, airborne_with_vel, jj_airborne);
				if (!_FlightSaved) {
					DebugString("[FLIGHTTEST] ERROR frame=%d stage=3 save failed\n", (int)Frame);
					_FlightStage = 99;
				}
				return;
			}
		}
		if (_FlightSaved && !_FlightLoaded) {
			_FlightLoaded = true;
			bool const loaded = Load_Game("FLIGHTBENCH.SAV");
			int exact_match = 0;
			for (int i = 0; i < 4; i++) {
				if (AircraftClass * orca = Flight_Find_Aircraft_By_ID(_FlightOrcaIds[i])) {
					FlightOrcaSnap const after = Flight_Snapshot(orca);
					if (after.Pos == _FlightSnap[i].Pos && after.VelX == _FlightSnap[i].VelX &&
						after.VelY == _FlightSnap[i].VelY && after.VelZ == _FlightSnap[i].VelZ &&
						after.CRC == _FlightSnap[i].CRC && orca->HeightAGL > 50) {
						exact_match++;
					}
				}
			}
			DebugString("[FLIGHTTEST] stage=3 frame=%d loaded=%d exact_match=%d\n",
				(int)Frame, (int)loaded, exact_match);
			if (!loaded || exact_match < 4) {
				DebugString("[FLIGHTTEST] ERROR frame=%d stage=3 reload exact mismatch matched=%d\n", (int)Frame, exact_match);
				_FlightStage = 99;
				return;
			}
		}
		if (_FlightLoaded) {
			int jj_landed = 0;
			for (int i = 0; i < 3; i++) {
				if (InfantryClass * jj = Flight_Find_Infantry_By_ID(_FlightJumpjetIds[i])) {
					if (jj->HeightAGL == 0 && !jj->Locomotion->Is_Moving()) {
						jj_landed++;
					}
				}
			}
			if (jj_landed == 3) {
				DebugString("[FLIGHTTEST] stage=3 frame=%d jj_landed=3\n", (int)Frame);
				AircraftClass * victim = Flight_Find_Aircraft_By_ID(_FlightOrcaIds[0]);
				if (victim == NULL) {
					DebugString("[FLIGHTTEST] ERROR frame=%d stage=3 victim orca missing\n", (int)Frame);
					_FlightStage = 99;
					return;
				}
				Cell const return_cell = Flight_Find_Target_Cell(_FlightTargetCell, -16, 0);
				victim->Assign_Mission(MISSION_MOVE);
				victim->Assign_Destination(&Map[return_cell]);
				_FlightCrashId = victim->Fetch_ID();
				_FlightCrashStarted = false;
				_FlightCrashMaxPerp = 0;
				_FlightStage = 4;
				_FlightTimer = 0;
				return;
			}
		}
		if (_FlightTimer > 1200) {
			DebugString("[FLIGHTTEST] ERROR frame=%d stage=3 timeout saved=%d loaded=%d\n", (int)Frame, (int)_FlightSaved, (int)_FlightLoaded);
			_FlightStage = 99;
		}
		return;
	}

	if (_FlightStage == 4) {
		_FlightTimer++;
		AircraftClass * victim = Flight_Find_Aircraft_By_ID(_FlightCrashId);
		if (!_FlightCrashStarted) {
			if (victim == NULL) {
				DebugString("[FLIGHTTEST] ERROR frame=%d stage=4 victim gone before crash\n", (int)Frame);
				_FlightStage = 99;
				return;
			}
			if (TacticalMap != NULL) {
				TacticalMap->Set_Tactical_Position(victim->Center_Coord());
			}
			if (_FlightTimer >= 35 && victim->HeightAGL > 100) {
				_FlightCrashOrigin = victim->PositionCoord;
				_FlightCrashLast = victim->PositionCoord;
				FlightDynamics::Heading_Unit_Q12(static_cast<uint16_t>(victim->PrimaryFacing.Current().As_Int() & 0xFFFF), _FlightCrashFwdX, _FlightCrashFwdY);
				int dmg = victim->Strength;
				victim->Take_Damage(dmg, 0, Rule->C4Warhead, NULL, true, true);
				_FlightCrashStarted = true;
				_FlightTimer = 0;
				DebugString("[FLIGHTTEST] stage=4 frame=%d crash_started pos=%d,%d agl=%d\n",
					(int)Frame, _FlightCrashOrigin.X, _FlightCrashOrigin.Y, victim->HeightAGL);
			} else if (_FlightTimer > 400) {
				DebugString("[FLIGHTTEST] ERROR frame=%d stage=4 pre-crash timeout agl=%d\n", (int)Frame, victim->HeightAGL);
				_FlightStage = 99;
			}
			return;
		}
		if (victim != NULL) {
			_FlightCrashLast = victim->PositionCoord;
			int const dx = _FlightCrashLast.X - _FlightCrashOrigin.X;
			int const dy = _FlightCrashLast.Y - _FlightCrashOrigin.Y;
			int const perp = std::abs(static_cast<int>((int64_t(dx) * -_FlightCrashFwdY + int64_t(dy) * _FlightCrashFwdX) / FlightDynamics::Q12));
			if (perp > _FlightCrashMaxPerp) {
				_FlightCrashMaxPerp = perp;
			}
			if (TacticalMap != NULL) {
				TacticalMap->Set_Tactical_Position(victim->Center_Coord());
			}
			if (_FlightTimer > 600) {
				DebugString("[FLIGHTTEST] ERROR frame=%d stage=4 crash did not finish agl=%d\n", (int)Frame, victim->HeightAGL);
				_FlightStage = 99;
			}
			return;
		}
		int const travel = ::Distance(Point2D(_FlightCrashOrigin), Point2D(_FlightCrashLast));
		if (travel > 64 && _FlightCrashMaxPerp >= 8) {
			DebugString("[FLIGHTTEST] stage=4 frame=%d crash_arc_travel=%d max_perp=%d ALL_PASSED=1\n", (int)Frame, travel, _FlightCrashMaxPerp);
			_FlightStage = 5;
		} else {
			DebugString("[FLIGHTTEST] ERROR frame=%d stage=4 crash_arc_failed travel=%d max_perp=%d\n", (int)Frame, travel, _FlightCrashMaxPerp);
			_FlightStage = 99;
		}
	}
}


static UnitClass * Veh_Find_Unit_By_ID(int id)
{
	if (id < 0) return(NULL);
	for (int i = 0; i < Units.Count(); i++) {
		UnitClass * u = Units[i];
		if (u != NULL && u->IsActive && !u->IsInLimbo && u->Fetch_ID() == id) {
			return(u);
		}
	}
	return(NULL);
}


static void Step_Vehicle_Bench(void)
{
	if (!_VehicleTest || PlayerPtr == NULL || Frame < 10) {
		return;
	}
	if (_VehStage >= 5) {
		return;
	}

	if (_VehStage == 0) {
		if (Rule == NULL || !Rule->IsVehicleDynamics || !Rule->IsFlightDynamics) {
			DebugString("[VEHTEST] ERROR frame=%d expected default-on dynamics veh=%d flight=%d\n",
				(int)Frame, Rule != NULL ? (int)Rule->IsVehicleDynamics : -1, Rule != NULL ? (int)Rule->IsFlightDynamics : -1);
			_VehStage = 99;
			return;
		}
		Cell start = CELL_NONE;
		if (!Stand_Start(start)) {
			return;
		}
		static char const * const kTypes[5] = { "BGGY", "TTNK", "HARV", "HVR", "MMCH" };
		int spawned = 0;
		for (int i = 0; i < 5; i++) {
			Cell spot(start.X + (i - 2) * 2, start.Y + 3);
			TechnoClass * t = Make_Techno(kTypes[i], PlayerPtr, spot);
			if (t != NULL && t->RTTI == RTTI_UNIT) {
				UnitClass * u = static_cast<UnitClass *>(t);
				_VehIds[i] = u->Fetch_ID();
				// Seed Harvester with ~75% ore load to exercise loaded-mass scaling.
				if (i == 2 && u->Class->IsToHarvest && u->Class->Capacity > 0) {
					int const fill = (u->Class->Capacity * 3) / 4;
					for (int b = 0; b < fill; b++) {
						u->Storage.Increase_Amount(1, TIBERIUM_FIRST);
					}
				}
				spawned++;
			}
		}

		// Spawn an enemy target within range so TTNK/BGGY exercise azimuthal weapon recoil.
		HouseClass * rival = NULL;
		for (int h = 0; h < Houses.Count(); h++) {
			HouseClass * cand = Houses[h];
			if (cand != NULL && cand != PlayerPtr && !PlayerPtr->Is_Ally(cand) && !cand->Class->IsMultiplayPassive) {
				rival = cand;
				break;
			}
		}
		if (rival != NULL) {
			Cell foe_spot(start.X + 7, start.Y + 3);
			TechnoClass * foe = Make_Techno("GAPOWR", rival, foe_spot);
			if (foe == NULL) {
				foe = Make_Techno("BGGY", rival, foe_spot);
			}
			if (foe != NULL) {
				_VehFoeId = foe->Fetch_ID();
			}
		}

		_VehWayA = Cell(start.X + 6, start.Y + 3);
		_VehWayB = Cell(start.X + 6, start.Y + 9);
		if (!Map.In_Radar(_VehWayA)) _VehWayA = start;
		if (!Map.In_Radar(_VehWayB)) _VehWayB = start;

		for (int i = 0; i < 5; i++) {
			UnitClass * u = Veh_Find_Unit_By_ID(_VehIds[i]);
			if (u != NULL) {
				Cell dest(_VehWayA.X + (i % 3) - 1, _VehWayA.Y + (i / 3));
				if (Map.In_Radar(dest)) {
					u->Assign_Destination(&Map[dest]);
					u->Assign_Mission(MISSION_MOVE);
				}
			}
		}
		if (TacticalMap != NULL) {
			TacticalMap->Set_Tactical_Position(Map[start].Cell_Coord());
		}
		DebugString("[VEHTEST] stage=0 frame=%d spawned=%d veh_dyn=%d flight_dyn=%d foe=%d\n",
			(int)Frame, spawned, (int)Rule->IsVehicleDynamics, (int)Rule->IsFlightDynamics, _VehFoeId);
		if (spawned < 5) {
			DebugString("[VEHTEST] ERROR frame=%d only spawned %d of 5 archetypes\n", (int)Frame, spawned);
			_VehStage = 99;
			return;
		}
		_VehStage = 1;
		_VehTimer = 0;
		return;
	}

	if (_VehStage == 1) {
		++_VehTimer;
		for (int i = 0; i < 5; i++) {
			UnitClass * u = Veh_Find_Unit_By_ID(_VehIds[i]);
			if (u == NULL) continue;
			if (u->Locomotion != NULL && u->Locomotion->Is_Moving_Now()) {
				_VehMovedMask |= (1 << i);
			}
			if (i == 3 && u->Locomotion != NULL) {
				if (HoverLocomotionClass const * hover = dynamic_cast<HoverLocomotionClass const *>(u->Locomotion.GetInterfacePtr())) {
					int const mag = VehicleDynamics::Isqrt64(
						int64_t(hover->Drift_X_Q8()) * hover->Drift_X_Q8()
						+ int64_t(hover->Drift_Y_Q8()) * hover->Drift_Y_Q8()) / VehicleDynamics::Q8;
					_VehMaxHoverDrift = std::max(_VehMaxHoverDrift, mag);
				}
			}
		}
		if (_VehTimer == 40) {
			// Turn the whole column 90 degrees south while cruising at full speed to exercise hover cushion drift.
			for (int i = 0; i < 5; i++) {
				UnitClass * u = Veh_Find_Unit_By_ID(_VehIds[i]);
				if (u != NULL) {
					Cell dest(_VehWayB.X + (i % 3) - 1, _VehWayB.Y + (i / 3));
					if (Map.In_Radar(dest)) {
						u->Assign_Destination(&Map[dest]);
						u->Assign_Mission(MISSION_MOVE);
					}
				}
			}
		}
		bool hover_has_live_drift = false;
		if (_VehTimer > 45) {
			UnitClass * hvr = Veh_Find_Unit_By_ID(_VehIds[3]);
			if (hvr != NULL && hvr->Locomotion != NULL) {
				if (HoverLocomotionClass const * hover = dynamic_cast<HoverLocomotionClass const *>(hvr->Locomotion.GetInterfacePtr())) {
					hover_has_live_drift = (hover->Drift_X_Q8() != 0 || hover->Drift_Y_Q8() != 0);
				}
			}
		}
		if ((_VehTimer >= 50 && hover_has_live_drift && _VehMovedMask == 0x1F) || _VehTimer >= 120) {
			DebugString("[VEHTEST] stage=1 frame=%d moved_mask=0x%x max_hover_drift=%d\n",
				(int)Frame, _VehMovedMask, _VehMaxHoverDrift);
			if (_VehMovedMask != 0x1F) {
				DebugString("[VEHTEST] ERROR frame=%d not all 5 archetypes moved mask=0x%x\n", (int)Frame, _VehMovedMask);
				_VehStage = 99;
				return;
			}
			if (_VehMaxHoverDrift <= 0 || _VehMaxHoverDrift > VehicleDynamics::MAX_HOVER_DRIFT_LEP) {
				DebugString("[VEHTEST] ERROR frame=%d hover drift out of expected range: %d\n", (int)Frame, _VehMaxHoverDrift);
				_VehStage = 99;
				return;
			}
			_VehStage = 2;
			_VehTimer = 0;
		}
		return;
	}

	if (_VehStage == 2) {
		// Mid-move save/load roundtrip verifying exact bit-for-bit Q8 Hover drift & latched rule flags.
		UnitClass * hvr = Veh_Find_Unit_By_ID(_VehIds[3]);
		_VehSavedDriftX = 0;
		_VehSavedDriftY = 0;
		_VehSavedHasDyn = false;
		if (hvr != NULL && hvr->Locomotion != NULL) {
			if (HoverLocomotionClass const * hover = dynamic_cast<HoverLocomotionClass const *>(hvr->Locomotion.GetInterfacePtr())) {
				_VehSavedDriftX = hover->Drift_X_Q8();
				_VehSavedDriftY = hover->Drift_Y_Q8();
				_VehSavedHasDyn = hover->Has_Hover_Dyn();
			}
		}
		bool const saved = Save_Game("VEH_DYN_TEST.SAV", "Vehicle dynamics bench save");
		Clear_Active_Playthrough_Run();
		bool const loaded = saved && Load_Game("VEH_DYN_TEST.SAV");
		bool match = loaded && (Rule != NULL && Rule->IsVehicleDynamics && Rule->IsFlightDynamics);
		int after_dx = 0;
		int after_dy = 0;
		bool after_has = false;
		UnitClass * hvr_after = Veh_Find_Unit_By_ID(_VehIds[3]);
		if (hvr_after != NULL && hvr_after->Locomotion != NULL) {
			if (HoverLocomotionClass const * hover = dynamic_cast<HoverLocomotionClass const *>(hvr_after->Locomotion.GetInterfacePtr())) {
				after_dx = hover->Drift_X_Q8();
				after_dy = hover->Drift_Y_Q8();
				after_has = hover->Has_Hover_Dyn();
				if (after_dx != _VehSavedDriftX || after_dy != _VehSavedDriftY || after_has != _VehSavedHasDyn) {
					match = false;
				}
			}
		} else {
			match = false;
		}
		DebugString("[VEHTEST] stage=2 frame=%d saved=%d loaded=%d exact_match=%d drift_before=%d,%d drift_after=%d,%d\n",
			(int)Frame, (int)saved, (int)loaded, (int)match, _VehSavedDriftX, _VehSavedDriftY, after_dx, after_dy);
		if (!match) {
			DebugString("[VEHTEST] ERROR frame=%d save/load mismatch\n", (int)Frame);
			_VehStage = 99;
			return;
		}
		_VehSavedLoaded = true;
		_VehStage = 3;
		_VehTimer = 0;
		return;
	}

	if (_VehStage == 3) {
		++_VehTimer;
		int alive = 0;
		int settled = 0;
		for (int i = 0; i < 5; i++) {
			UnitClass * u = Veh_Find_Unit_By_ID(_VehIds[i]);
			if (u != NULL) {
				alive++;
				if (u->Locomotion == NULL || !u->Locomotion->Is_Moving()) {
					settled++;
				}
			}
		}
		if (settled >= alive || _VehTimer >= 280) {
			DebugString("[VEHTEST] stage=3 frame=%d alive=%d settled=%d max_hover_drift=%d saveload=%d ALL_PASSED=1\n",
				(int)Frame, alive, settled, _VehMaxHoverDrift, (int)_VehSavedLoaded);
			_VehStage = 5;
		}
	}
}


void Benchplay_Tick(void)
{
	if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
		return;
	}
	if (_MapCostFrame >= 0 && (int)Frame == _MapCostFrame) {
		for (int pass = 0; pass < 3; pass++) {
			FrameProf::Clock::time_point const began = FrameProf::Now();
			Map.Zone_Reset();
			DebugString("[BENCHPLAY] frame=%d zone_reset ms=%.2f zones=%d size=%dx%d\n", (int)Frame, FrameProf::Ms_Since(began), Map.ZoneCount,
				Map.PlayRect.Width, Map.PlayRect.Height);
		}
		Benchplay_Log_Memory("mapcost");
	}
	for (int & at : _SaveLoad) {
		if (at < 0 || (int)Frame != at) continue;
		at = -1;
		FrameProf::Clock::time_point const began = FrameProf::Now();
		bool const saved = Save_Game("BENCHPLAY.SAV", "Bench save");
		double const save_ms = FrameProf::Ms_Since(began);
		Clear_Active_Playthrough_Run();	// Read as from the main menu: a save carries no run identity (savever.cpp), and a running match refuses it.
		bool const loaded = saved && Load_Game("BENCHPLAY.SAV");
		DebugString("[BENCHPLAY] frame=%d saveload save_ms=%.0f load_ms=%.0f\n", (int)Frame, save_ms, FrameProf::Ms_Since(began) - save_ms);
		int found = 0;
		for (GoOrder & order : _Goes) {
			order.Unit = NULL;
			for (int i = 0; i < Units.Count() && order.Unit == NULL; i++) if (Units[i]->Fetch_ID() == order.UnitId) order.Unit = Units[i];
			for (int i = 0; i < Infantry.Count() && order.Unit == NULL; i++) if (Infantry[i]->Fetch_ID() == order.UnitId) order.Unit = Infantry[i];
			found += order.Unit != NULL;
		}
		DebugString("[BENCHPLAY] frame=%d saveload saved=%d loaded=%d units found %d of %d\n", (int)Frame, (int)saved, (int)loaded, found, (int)_Goes.size());
	}
	if (PlayerPtr != NULL && (int)Frame == _StandDeploy) {
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass * unit = Units[index];
			// Construction vehicles only: with starting units (UnitCount=) the stand-in's guns and sensors stay as they came.
			if (unit != NULL && unit->House == PlayerPtr && !unit->IsInLimbo && unit->Class->DeploysInto != NULL && unit->Class->DeploysInto->IsConstructionYard) {
				Cell const at = unit->Center_Coord().As_Cell();
				DebugString("[BENCHPLAY] frame=%d stand deploy %s #%d at %d,%d\n", (int)Frame, unit->Class->Name(), unit->Fetch_ID(), (int)at.X, (int)at.Y);
				unit->Assign_Mission(MISSION_UNLOAD);
			}
		}
	}
	for (StandOrder const & order : _Stands) {
		if (PlayerPtr != NULL && (int)Frame == order.Frame) {
			Stand_Run(order);
		}
	}
	if (PlayerPtr != NULL && _WatchEvery > 0 && (int)Frame > 0 && (int)Frame % _WatchEvery == 0) {
		Stand_Watch();
	}
	if (PlayerPtr != NULL && (int)Frame == _StandReport) {
		int count = 0;
		int cloaked = 0;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building != NULL && building->House == PlayerPtr && !building->IsInLimbo) {
				count++;
				cloaked += building->Is_Using_Stealth() ? 1 : 0;
			}
		}
		DebugString("[BENCHPLAY] frame=%d stand report buildings=%d cloaked=%d yards=%d power=%d drain=%d\n", (int)Frame, count, cloaked,
			PlayerPtr->ConYards.Count(), PlayerPtr->Power, PlayerPtr->Drain);
	}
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
		Cell const super_cell(order.X, order.Y);
		if (!Map.In_Radar(super_cell)) {
			continue;
		}
		SuperClass * const super = PlayerPtr->SuperWeapon[(int)type];
		if (super == NULL) {
			continue;
		}
		if (!super->Is_Ready() && (super->Class->Type == SUPER_ION_CANNON || super->Class->Type == SUPER_EM_PULSE || super->Class->Type == SUPER_DROP_PODS)) {
			// An Ion Cannon, EMP or Drop Pod order fires on its frame, as if the weapon had finished charging (bench only).
			super->Enable();
			super->Forced_Charge(false);
		}
		super->Place(super_cell, false);
	}
	for (PlayOrder const & order : _Foes) {
		if ((int)Frame != order.Frame) continue;
		bool const forced = order.Type[0] == '!';
		ScenarioInit += forced;
		TechnoClass * techno = Make_Techno(order.Type + forced, Rival_House(), Cell(order.X, order.Y));
		ScenarioInit -= forced;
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
		if (order.Unit != NULL && Units.ID(order.Unit) < 0) {
			order.Unit = NULL;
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
				if (index != other && Houses[index] != NULL && Houses[other] != NULL && !Houses[index]->IsHuman && !Houses[index]->Is_Ally(Houses[other])) {
					Houses[index]->Make_Ally(Houses[other]);
				}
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
				order.UnitId = techno->Fetch_ID();
				techno->Assign_Mission(MISSION_GUARD);
				if (order.Stance >= 0) {
					order.Unit->Stance = (StanceType)std::clamp(order.Stance, 0, (int)STANCE_COUNT - 1);
				}
				// A leaper builds the cliff links now, so the debug log lists them before any order.
				order.Unit->Cliff_Leap_Reaches(techno->Center_Coord().As_Cell(), techno->Center_Coord().As_Cell(), false, false);
				Cell const at = techno->Center_Coord().As_Cell();
				DebugString("[BENCHPLAY] made go %s #%d at %d,%d height=%d\n", order.Type, techno->Fetch_ID(), (int)at.X, (int)at.Y,
					(int)Map[at].Height);
			} else {
				DebugString("[BENCHPLAY] could not make go %s\n", order.Type);
			}
		}
		// A deleted unit's memory may hold another object by now: keep the pointer only while it is still listed as a
		// unit, soldier or aircraft (so the object is live) and that object still has the ID the Go unit was made with.
		if (order.Unit != NULL) {
			bool listed = false;
			for (int at = 0; at < Units.Count() && !listed; at++) listed = (FootClass *)Units[at] == order.Unit;
			for (int at = 0; at < Infantry.Count() && !listed; at++) listed = (FootClass *)Infantry[at] == order.Unit;
			for (int at = 0; at < Aircraft.Count() && !listed; at++) listed = (FootClass *)Aircraft[at] == order.Unit;
			if (!listed || order.Unit->Fetch_ID() != order.UnitId) order.Unit = NULL;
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
		int const since = (int)Frame - order.Frame;
		if (order.Kind == 5 && since > 0 && since < 10 * 8 && since % 8 == 0 && order.Go >= 0 && order.Go < (int)_Goes.size()) {
			FootClass * walker = _Goes[order.Go].Unit;
			if (walker != NULL && walker->IsActive && !walker->IsInLimbo) {
				walker->Active_Click_With(ACTION_MOVE, Cell(order.ToX, order.ToY), false);
			}
			continue;
		}
		if ((int)Frame != order.Frame || order.Go < 0 || order.Go >= (int)_Goes.size()) continue;
		FootClass * unit = _Goes[order.Go].Unit;
		if (unit == NULL || !unit->IsActive || unit->IsInLimbo) continue;
		Cell const want(order.ToX, order.ToY);
		if (!Map.In_Radar(want)) continue;
		BuildingClass * const there = Map[want].Cell_Building();
		if (order.Kind == 1 || (order.Kind == 2 && there != NULL)) {
			TargetClass none((AbstractClass *)NULL);
			TargetClass dest(order.Kind == 1 ? (AbstractClass *)&Map[want] : (AbstractClass *)there);
			bool const enter = order.Kind == 2;
			DebugString("[BENCHPLAY] frame=%d %s %s #%d to %d,%d action=%d dock_busy=%d\n", (int)Frame, enter ? "enter" : "queue", unit->TClass->Name(),
				unit->Fetch_ID(), (int)want.X, (int)want.Y, enter ? (int)unit->What_Action(there, false) : -1, there != NULL ? (int)there->In_Radio_Contact() : -1);
			Queue_Mission(TargetClass(unit), enter ? MISSION_ENTER : MISSION_QMOVE, none, dest);
			continue;
		}
		if (order.Kind == 3 && there != NULL && PlayerPtr != NULL) {
			there->Strength = std::max(1, there->Class->MaxStrength / 2);
			there->IsRepairing = true;
			PlayerPtr->Spend_Money(PlayerPtr->Available_Money());
			_RepairWatch = want;
			continue;
		}
		if (order.Kind == 4 && PlayerPtr != NULL) {
			PlayerPtr->Refund_Money(2000);
			continue;
		}
		if (order.Kind == 5) {
			unit->Active_Click_With(ACTION_MOVE, want, false);
			continue;
		}
		if (order.Kind == 6 && PlayerPtr != NULL) {
			bool const can = unit->Can_Attack_Now() && unit->Can_Deploy_Now();
			DebugString("[BENCHPLAY] frame=%d deploy %s #%d can=%d\n", (int)Frame, unit->TClass->Name(), unit->Fetch_ID(), (int)can);
			if (can) {
				OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::DEPLOY, TargetClass(unit)));
			}
			continue;
		}
		if (order.Kind == 7) {
			int damage = unit->Strength - std::max(1, unit->TClass->MaxStrength / 5);
			if (damage > 0) {
				unit->Take_Damage(damage, 0, Rule->C4Warhead, NULL, true);
			}
			DebugString("[BENCHPLAY] frame=%d hurt %s #%d strength=%d prone=%d\n", (int)Frame, unit->TClass->Name(), unit->Fetch_ID(), unit->Strength,
				unit->RTTI == RTTI_INFANTRY ? (int)((InfantryClass *)unit)->IsProne : -1);
			continue;
		}
		if (order.Kind != 0) continue;
		DebugString("[BENCHPLAY] frame=%d again %s #%d ordered %d,%d land=%d\n", (int)Frame, unit->TClass->Name(), unit->Fetch_ID(),
			(int)want.X, (int)want.Y, (int)Map[want].Land_Type());
		unit->Assign_Mission(MISSION_MOVE);
		unit->Assign_Destination(&Map[want]);
	}
	if (_RepairWatch != CELL_NONE && PlayerPtr != NULL && (int)Frame % 15 == 0) {
		BuildingClass const * const building = Map[_RepairWatch].Cell_Building();
		if (building != NULL) {
			DebugString("[BENCHPLAY] frame=%d repair %s strength=%d repairing=%d held=%d money=%d\n", (int)Frame, building->Class->Name(),
				building->Strength, (int)building->IsRepairing, (int)building->Holds_Unpaid_Repair(), (int)PlayerPtr->Available_Money());
		}
	}
	if (_LogEvery > 0 && (int)Frame % _LogEvery == 0) {
		Log_State();
	}
	if (_BiteLog && (int)Frame % 30 == 0) {
		Log_Bite_Surroundings();
	}
	for (SiteOrder const & order : _Sites) {
		if ((int)Frame == order.Frame) {
			Site_Run(order);
		}
	}
	if ((int)Frame == _SiteFire[4]) {
		Site_Fire();
	}
	if (_DefLog) {
		Log_Defence_Targets();
	}
	if (_AirLogEvery > 0 && (int)Frame % _AirLogEvery == 0) {
		Log_Air_Defence();
	}
	Standplayer_Tick();
	if (_HtolTest) {
		Step_Htol_Bench();
	}
	if (_InfPhysTest) {
		Step_Infantry_Physics_Bench();
	}
	if (_FlightTest) {
		Step_Flight_Bench();
	}
	if (_VehicleTest) {
		Step_Vehicle_Bench();
	}
	if (_AirHarvTest) {
		Step_AirHarv_Bench();
	}
}


void Benchplay_Bite(TechnoClass const & source, AbstractClass const * target)
{
	if (!_BiteLog || target == NULL || !source.Is_Foot()) {
		return;
	}
	FootClass const & foot = static_cast<FootClass const &>(source);
	Coord const from = source.Center_Coord();
	Coord const to = target->Center_Coord();
	char what[64];
	int strength = 0;
	if (Is_Target_Cell(target)) {
		CellClass const * cell = static_cast<CellClass const *>(target);
		std::snprintf(what, sizeof(what), "wall %s owner=%d", cell->Overlay != OVERLAY_NONE ? OverlayTypes[cell->Overlay]->IniName.c_str() : "none", (int)cell->Owner);
		strength = cell->OverlayData >> 4;
	} else {
		TechnoClass const * techno = static_cast<TechnoClass const *>(target);
		std::snprintf(what, sizeof(what), "%s #%d", techno->Class_Of()->Name(), techno->Fetch_ID());
		strength = techno->Strength;
	}
	DebugString("[BENCHPLAY] frame=%d bite %s #%d at=%d,%d facing=%d on %s at=%d,%d strength=%d moving=%d surface=%d flame=%d order=%d\n", (int)Frame,
		source.Class_Of()->Name(), source.Fetch_ID(), from.X, from.Y, (int)source.PrimaryFacing.Current().As_Dir256(), what, to.X, to.Y, strength,
		(int)foot.Locomotion->Is_Moving(), (int)(foot.Locomotion->Can_Fire() == FIRE_OK),
		(int)(source.ParticleSystems[ATTACHED_PARTICLE_FIRE] != NULL), (int)(target == (AbstractClass const *)source.TarCom));
}


bool Benchplay_AI_Watch(void)
{
	return(_AIWatch);
}


bool Benchplay_Is_Htol_Test(void)
{
	return(_HtolTest);
}


int Benchplay_Infantry_Physics_Override(void)
{
	return(_InfPhysOverride);
}


bool Benchplay_Is_Flight_Test(void)
{
	return(_FlightTest);
}


bool Benchplay_Is_Vehicle_Test(void)
{
	return(_VehicleTest);
}


TechnoClass * Benchplay_Make_Techno(char const * name, HouseClass * house, Cell const & want)
{
	return(Make_Techno(name, house, want));
}


bool Benchplay_Start_Cell(Cell & start)
{
	return(Stand_Start(start));
}
