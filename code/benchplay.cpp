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
#include "aivision.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "cell.h"
#include "dbgprint.h"
#include "factory.h"
#include "fly.h"
#include "event.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "ini.h"
#include "inline.h"
#include "observerview.h"
#include "queue.h"
#include "rules.h"
#include "saveload.h"
#include "scenario.h"
#include "session.h"
#include "standplayer.h"
#include "super.h"
#include "suprtype.h"
#include "tactical.h"
#include "unit.h"
#include "unittype.h"
#include "weapon.h"

#include <algorithm>
#include <climits>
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
bool _AIWatch = false;		// AIWatch=yes: the decision log's measurement lines (ailog.h); log only.
bool _HtolTest = false;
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
						vacant = cell.Cell_Occupier() == NULL && cell.Cell_Occupier(true) == NULL;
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
	_AIWatch = ini.Get_Bool("Benchmark", "AIWatch", false);
	_HtolTest = ini.Get_Bool("Benchmark", "HtolTest", false);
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
	if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
		return;
	}
	for (int & at : _SaveLoad) {
		if (at < 0 || (int)Frame != at) continue;
		at = -1;
		bool const saved = Save_Game("BENCHPLAY.SAV", "Bench save");
		bool const loaded = saved && Load_Game("BENCHPLAY.SAV");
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
		if (!super->Is_Ready() && (super->Class->Type == SUPER_ION_CANNON || super->Class->Type == SUPER_EM_PULSE)) {
			// An Ion Cannon or EMP order fires on its frame, as if the weapon had finished charging (bench only).
			super->Enable();
			super->Forced_Charge(false);
		}
		super->Place(super_cell, false);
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
}


bool Benchplay_AI_Watch(void)
{
	return(_AIWatch);
}


bool Benchplay_Is_Htol_Test(void)
{
	return(_HtolTest);
}


TechnoClass * Benchplay_Make_Techno(char const * name, HouseClass * house, Cell const & want)
{
	return(Make_Techno(name, house, want));
}


bool Benchplay_Start_Cell(Cell & start)
{
	return(Stand_Start(start));
}
