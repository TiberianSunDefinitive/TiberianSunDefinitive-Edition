/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "standplayer.h"

#include "_map.h"
#include "benchplay.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "ini.h"
#include "inline.h"
#include "queue.h"
#include "scenario.h"
#include "session.h"
#include "standplay.h"
#include "target.h"
#include "techno.h"
#include "unit.h"
#include "unittype.h"

#include <cstdio>
#include <cstring>
#include <vector>


/*
 * The presets (standplayer.h). Each is one or two squads; a squad has a role for the phase machine of standplay.h and a
 * way to choose its goal:
 *   poke       one heavy unit: goes for the nearest enemy building it knows (else the nearest start it has not seen),
 *              fights for a short while or until hurt, pulls back home, rests, and comes again
 *   group      five heavy units doing the same, fighting until hurt
 *   artillery  three deploy-to-fire guns: stop at the stand-off point of their range from the nearest known enemy
 *              building, shell the defences first, run home when an armed enemy unit comes close
 *   ambush     a trap of four heavy units holding a third of the way from home to the enemy, and one fast bait unit
 *              that pokes the enemy and runs home past the trap
 *   raider     three fast units hunting harvesters: strike a harvester in reach first, then run from armed enemy units
 *              close by (after the strike, or at once when there is nothing to hit), rest, come again
 *   rush       eight fast units at once, straight at the enemy, never pulling back, one wave
 */
namespace {

using StandPlay::Phase;
using StandPlay::Point;

enum class Preset { NONE, POKE, GROUP, ARTILLERY, AMBUSH, RAIDER, RUSH };
enum class Aim { ENEMY, STANDOFF, POST, HARVESTERS };

int const MAX_SQUAD = 16;
int const HOME_RADIUS = 6;		// cells: the squad's middle this close to its rally cell counts as home
int const GOAL_RADIUS = 2;		// cells: at its post or stand-off point
int const DANGER_RADIUS = 5;	// cells: an armed enemy this close is danger for a raider or artillery
int const NEAR_RADIUS = 10;		// cells: an armed enemy (unit or building) this close is one a hurt squad pulls back from
int const REFRESH = 600;		// frames: an unchanged move or attack order is given again after this long (a second click)
int const LEPTONS = 256;		// per cell
int const VISIT_RADIUS = 4;		// cells: a squad's middle this close to a start has looked at it
int const STRIKE_RADIUS = 25;	// cells: a poke's hit and run counts this close to its goal (the computer's base)

struct Squad
{
	char Name[8];
	char Type[32];
	int Count;
	StandPlay::Role Role;
	Aim How;

	int Ids[MAX_SQUAD];
	int Made;
	Phase Now;
	int PhaseFrame;
	int SortieStrength;
	int Sorties;
	int Waves;
	int GoneFrame;
	int LastAlive;
	Cell Rally;

	int OrderMission;	// the last order given: mission, and the target's ID or the cell (x * 1000 + y)
	int OrderWhat;
	int OrderFrame;
};

Preset _Preset = Preset::NONE;
int _React = 1000;
int _Fps = 20;
int _From = 600;
int _Period = 20;
char _Type[32] = "";
int _Count = 0;
int _Flee = -1;
int _Rest = 450;
int _Rebuy = 1800;
int _Waves = -1;
int _Reach = 8;
std::vector<Squad> _Squads;
bool _Made = false;
// What the player remembers between looks (standplay.h): enemy buildings it has seen and starts it has looked at.
StandPlay::Memory _Memory;

// One enemy object the local house can see on this decision frame.
struct Seen
{
	TechnoClass * Object;
	int Id;
	Cell At;
	bool Building;
	bool Armed;
	bool Harvester;
	bool Refinery;
};


Point To_Point(Cell const & cell)
{
	return(Point{ (int)cell.X, (int)cell.Y });
}


Cell To_Cell(Point const & point)
{
	return(Cell(point.X, point.Y));
}


int Cells(Cell const & a, Cell const & b)
{
	return(StandPlay::Distance((int)a.X - (int)b.X, (int)a.Y - (int)b.Y));
}


char const * Preset_Name(Preset preset)
{
	switch (preset) {
	case Preset::POKE: return("poke");
	case Preset::GROUP: return("group");
	case Preset::ARTILLERY: return("artillery");
	case Preset::AMBUSH: return("ambush");
	case Preset::RAIDER: return("raider");
	case Preset::RUSH: return("rush");
	default: return("none");
	}
}


Squad Make_Squad(char const * name, char const * type, int count, StandPlay::Role role, Aim how)
{
	Squad squad{};
	std::snprintf(squad.Name, sizeof(squad.Name), "%s", name);
	std::snprintf(squad.Type, sizeof(squad.Type), "%s", type);
	squad.Count = count < 1 ? 1 : (count > MAX_SQUAD ? MAX_SQUAD : count);
	squad.Role = role;
	squad.How = how;
	squad.Now = StandPlay::GONE;
	squad.GoneFrame = -1000000;
	squad.OrderMission = -1;
	return(squad);
}


// The squads of the preset for the local house's side; PlayerType, PlayerCount and PlayerFlee change the first squad.
void Build_Squads(void)
{
	_Squads.clear();
	bool const gdi = PlayerPtr->Class->Side == SIDE_GDI;
	char const * const heavy = gdi ? "MMCH" : "TTNK";
	char const * const fast = gdi ? "HVR" : "BIKE";
	char const * const bait = gdi ? "SMECH" : "BGGY";
	char const * const gun = gdi ? "JUGG" : "ART2";
	char const * const rusher = gdi ? "SMECH" : "BGGY";
	int const rest = _Rest;
	switch (_Preset) {
	case Preset::POKE:
		_Squads.push_back(Make_Squad("main", heavy, 1, StandPlay::Role{ true, false, 60, 200, rest, false, false, true }, Aim::ENEMY));
		break;
	case Preset::GROUP:
		_Squads.push_back(Make_Squad("main", heavy, 5, StandPlay::Role{ true, false, 40, 0, rest }, Aim::ENEMY));
		break;
	case Preset::ARTILLERY:
		_Squads.push_back(Make_Squad("main", gun, 3, StandPlay::Role{ true, true, 50, 0, rest, false, true }, Aim::STANDOFF));
		break;
	case Preset::AMBUSH:
		_Squads.push_back(Make_Squad("trap", heavy, 4, StandPlay::Role{ false, true, 0, 0, 0 }, Aim::POST));
		_Squads.push_back(Make_Squad("bait", bait, 1, StandPlay::Role{ true, false, 0, 60, rest }, Aim::ENEMY));
		break;
	case Preset::RAIDER:
		_Squads.push_back(Make_Squad("main", fast, 3, StandPlay::Role{ true, false, 50, 150, rest, true }, Aim::HARVESTERS));
		break;
	case Preset::RUSH:
		_Squads.push_back(Make_Squad("main", rusher, 8, StandPlay::Role{ false, false, 0, 0, 0 }, Aim::ENEMY));
		break;
	default:
		return;
	}
	Squad & first = _Squads[0];
	if (_Type[0] != '\0') {
		std::snprintf(first.Type, sizeof(first.Type), "%s", _Type);
	}
	if (_Count > 0) {
		first.Count = _Count > MAX_SQUAD ? MAX_SQUAD : _Count;
	}
	if (_Flee >= 0) {
		first.Role.FleePercent = _Flee;
	}
}


// A new wave of the squad: its units made next to the local house's start, on guard.
void Make_Wave(Squad & squad, Cell const & start, int index)
{
	// Each squad gathers on its own side of the start, clear of the stand-in base (benchplay.h, cells up to 6 out).
	Cell const want(start.X + (index == 0 ? -3 : 3), start.Y - 8);
	squad.Made = 0;
	for (int n = 0; n < squad.Count; n++) {
		TechnoClass * techno = Benchplay_Make_Techno(squad.Type, PlayerPtr, want);
		if (techno == NULL) {
			break;
		}
		techno->Assign_Mission(MISSION_GUARD);
		squad.Ids[squad.Made++] = techno->Fetch_ID();
	}
	squad.Rally = want;
	squad.Waves++;
	squad.GoneFrame = (int)Frame;	// a wave that could not be made is tried again after PlayerRebuy
	squad.LastAlive = squad.Made;
	squad.OrderMission = -1;
	DebugString("[BENCHPLAY] frame=%d player squad=%s WAVE n=%d type=%s made=%d of %d at=%d,%d\n", (int)Frame, squad.Name, squad.Waves, squad.Type,
		squad.Made, squad.Count, (int)want.X, (int)want.Y);
}


// Every enemy object the local house sees now: of a house that is not its ally, not passive and not watching, on a
// mapped cell and not hidden by a cloak. In the order of the game's object list.
void Look_Around(std::vector<Seen> & seen)
{
	seen.clear();
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * techno = Technos[index];
		if (techno == NULL || !techno->IsActive || techno->IsInLimbo || techno->Strength <= 0 || techno->House == NULL) continue;
		HouseClass const * house = techno->House;
		if (house == PlayerPtr || PlayerPtr->Is_Ally(house) || house->IsObserver || house->Class->IsMultiplayPassive) continue;
		if (techno->RTTI == RTTI_AIRCRAFT) continue;
		Cell const at = techno->Center_Coord().As_Cell();
		if (!Map[at].IsMapped || techno->Is_Stealth_Hidden_From(PlayerPtr)) continue;
		Seen s{};
		s.Object = techno;
		s.Id = techno->Fetch_ID();
		s.At = at;
		s.Building = techno->RTTI == RTTI_BUILDING;
		s.Armed = techno->Is_Weapon_Equipped();
		s.Harvester = techno->RTTI == RTTI_UNIT && (((UnitClass *)techno)->Class->IsToHarvest || ((UnitClass *)techno)->Class->IsToVeinHarvest);
		s.Refinery = s.Building && ((BuildingClass *)techno)->Class->IsRefinery;
		seen.push_back(s);
	}
}


// Can the squad's lead unit (its first in the object list) drive to the cell, from where it stands or from its rally
// cell? A cell in another movement zone (on a plateau, across water) is never chosen as a goal: a human would not click
// there twice. FootClass::Is_In_Same_Zone is not used: it starts from the unit's destination, so a squad once sent to a
// cell it cannot use (an occupied start) found no goal reachable after that and stayed home.
bool Reachable(TechnoClass const * lead, Cell const & cell, Cell const & rally)
{
	if (lead == NULL || !lead->Is_Foot() || lead->TClass == NULL || lead->TClass->MZone == MZONE_NONE) {
		return(true);
	}
	MZoneType const zone = lead->TClass->MZone;
	return(Map.Is_Same_Cell_Zone(lead->Center_Coord().As_Cell(), cell, zone) || Map.Is_Same_Cell_Zone(rally, cell, zone));
}


// The nearest start (map waypoints 0 to 7) other than the local house's own whose cell it has not seen yet, else the
// nearest other start at all, that the lead unit can reach. False when the map has none.
bool Nearest_Start(Cell const & home, bool unseen_only, TechnoClass const * lead, Cell const & rally, Cell & best)
{
	int best_distance = -1;
	for (int waypoint = 0; waypoint < 8; waypoint++) {
		if (!Scen->Is_Valid_Waypoint(waypoint)) continue;
		Cell const at = Scen->Get_Waypoint_Cell(waypoint);
		int const distance = Cells(at, home);
		if (distance <= HOME_RADIUS) continue;
		// A start counts as looked at once its cell was mapped or a squad stood near it: a person remembers where it has
		// been (the cell of one Grand Canyon start never came out of the shroud with a unit on it).
		if (unseen_only && (Map[at].IsMapped || _Memory.Visited(waypoint))) continue;
		if (!Reachable(lead, at, rally)) continue;
		if (best_distance < 0 || distance < best_distance) {
			best_distance = distance;
			best = at;
		}
	}
	return(best_distance >= 0);
}


// The best seen object for the filter, by rank, then distance from `from`, then ID. NULL for none.
template<class RANK>
Seen const * Best(std::vector<Seen> const & seen, Cell const & from, int reach, RANK rank)
{
	std::vector<StandPlay::Candidate> list;
	std::vector<int> where;
	for (int index = 0; index < (int)seen.size(); index++) {
		int const r = rank(seen[index]);
		if (r < 0) continue;
		int const distance = Cells(seen[index].At, from);
		if (reach >= 0 && distance > reach) continue;
		list.push_back(StandPlay::Candidate{ seen[index].Id, r, distance });
		where.push_back(index);
	}
	int const pick = StandPlay::Pick(list.data(), (int)list.size());
	return(pick < 0 ? NULL : &seen[where[pick]]);
}


// What a squad may fight, ranked (lower first; -1 not at all).
int Fight_Rank(Squad const & squad, Seen const & s)
{
	switch (squad.How) {
	case Aim::HARVESTERS:
		return(s.Harvester ? 0 : -1);
	case Aim::STANDOFF:
		return(s.Building ? (s.Armed ? 0 : 1) : -1);
	default:
		if (!s.Building) return(s.Armed ? 0 : 2);
		return(s.Armed ? 1 : 3);
	}
}


void Order(Squad & squad, std::vector<TechnoClass *> const & units, Cell const & middle, MissionType mission, TechnoClass * target, Cell const & cell)
{
	int const what = target != NULL ? target->Fetch_ID() : (mission == MISSION_GUARD ? 0 : (int)cell.X * 1000 + (int)cell.Y);
	bool const same = squad.OrderMission == (int)mission && squad.OrderWhat == what;
	if (same && (mission == MISSION_GUARD || (int)Frame - squad.OrderFrame < REFRESH)) {
		return;
	}
	for (TechnoClass * unit : units) {
		TargetClass whom(unit);
		// An empty target is made from a null pointer, which sets its ID to 0: TargetClass() leaves the ID unset, and the
		// order event carries those bytes into the command statistics and so into game= (cmdstats.cpp Group_Key).
		TargetClass aim = target != NULL ? TargetClass(target) : TargetClass((AbstractClass const *)NULL);
		TargetClass dest = mission == MISSION_MOVE ? TargetClass(cell) : TargetClass((AbstractClass const *)NULL);
		Queue_Mission(whom, mission, aim, dest);
	}
	squad.OrderMission = (int)mission;
	squad.OrderWhat = what;
	squad.OrderFrame = (int)Frame;
	if (target != NULL) {
		Cell const at = target->Center_Coord().As_Cell();
		DebugString("[BENCHPLAY] frame=%d player squad=%s ORDER mission=attack target=%s#%d at=%d,%d units=%d from=%d,%d%s\n", (int)Frame, squad.Name,
			target->Class_Of()->Name(), target->Fetch_ID(), (int)at.X, (int)at.Y, (int)units.size(), (int)middle.X, (int)middle.Y, same ? " again" : "");
	} else {
		DebugString("[BENCHPLAY] frame=%d player squad=%s ORDER mission=%s at=%d,%d units=%d from=%d,%d%s\n", (int)Frame, squad.Name,
			mission == MISSION_MOVE ? "move" : "guard", (int)cell.X, (int)cell.Y, (int)units.size(), (int)middle.X, (int)middle.Y, same ? " again" : "");
	}
}


void Decide_Squad(Squad & squad, Cell const & home, std::vector<Seen> const & seen, std::vector<TechnoClass *> const & units)
{
	int const frame = (int)Frame;
	int strength = 0;
	long long sum_x = 0;
	long long sum_y = 0;
	int range = 0;
	for (TechnoClass * unit : units) {
		Cell const at = unit->Center_Coord().As_Cell();
		sum_x += at.X;
		sum_y += at.Y;
		strength += unit->Strength;
		int const r = unit->Weapon_Range(0) / LEPTONS;
		range = r > range ? r : range;
	}
	int const alive = (int)units.size();
	Cell const middle = alive > 0 ? Cell((int)(sum_x / alive), (int)(sum_y / alive)) : home;

	if (alive < squad.LastAlive) {
		DebugString("[BENCHPLAY] frame=%d player squad=%s LOSS lost=%d alive=%d\n", frame, squad.Name, squad.LastAlive - alive, alive);
	}
	squad.LastAlive = alive;

	// The starts it has now looked at.
	for (int waypoint = 0; waypoint < 8 && alive > 0; waypoint++) {
		if (Scen->Is_Valid_Waypoint(waypoint) && Cells(Scen->Get_Waypoint_Cell(waypoint), middle) <= VISIT_RADIUS) {
			_Memory.Visit(waypoint);
		}
	}

	// The goal: an enemy building it remembers (nearest to home), else the nearest start it has not looked at.
	Cell goal = home;
	bool post = false;
	int const known = _Memory.Best(To_Point(home), [](StandPlay::Known const & k) { return(k.Armed ? 0 : 1); });
	StandPlay::Known const * const building = known >= 0 ? &_Memory.Items[known] : NULL;
	TechnoClass const * const lead = alive > 0 ? units[0] : NULL;
	Cell start;
	bool const have_start = Nearest_Start(home, true, lead, squad.Rally, start);
	if (squad.How == Aim::HARVESTERS) {
		// A harvester in sight, else a refinery it remembers (harvesters come there), else a start it has not looked at,
		// else the base it remembers: never home while there is somewhere to look.
		Seen const * prey = Best(seen, middle, -1, [](Seen const & s) { return(s.Harvester ? 0 : -1); });
		int const refinery = _Memory.Best(To_Point(middle), [](StandPlay::Known const & k) { return(k.Refinery ? 0 : -1); });
		if (prey != NULL) {
			goal = prey->At;
		} else if (refinery >= 0) {
			goal = To_Cell(_Memory.Items[refinery].At);
		} else if (have_start) {
			goal = start;
		} else if (building != NULL) {
			goal = To_Cell(building->At);
		}
	} else if (squad.How == Aim::STANDOFF && building != NULL) {
		// The stand-off point at its range less one, else a little closer (down to half its range) where that is reachable.
		int const keep = range > 2 ? range - 1 : 1;
		for (int r = keep; r >= keep / 2 && !post; r--) {
			Cell const at = To_Cell(StandPlay::Stand_Off(To_Point(home), building->At, r));
			if (Reachable(lead, at, squad.Rally)) {
				goal = at;
				post = true;
			}
		}
	} else if (squad.How == Aim::POST) {
		Cell enemy = home;
		if (building != NULL) {
			enemy = To_Cell(building->At);
		} else if (!Nearest_Start(home, true, lead, squad.Rally, enemy)) {
			Nearest_Start(home, false, lead, squad.Rally, enemy);
		}
		// A third of the way, else the reachable point on the line nearest to a third (twelfths: 4, 3, 5, 2, 6, 1, 7).
		static int const _twelfths[] = { 4, 3, 5, 2, 6, 1, 7 };
		for (int k : _twelfths) {
			Cell const at = To_Cell(StandPlay::Between(To_Point(home), To_Point(enemy), k, 12));
			if (Reachable(lead, at, squad.Rally)) {
				goal = at;
				post = true;
				break;
			}
		}
	} else if (building != NULL) {
		goal = To_Cell(building->At);
	} else if (have_start) {
		goal = start;
	}

	// What it sees from where it is (a holding squad: from its post).
	Cell from = post && squad.Role.Holds ? goal : middle;
	int const reach = squad.How == Aim::STANDOFF ? range + 1 : _Reach;
	Seen const * target = Best(seen, from, reach, [&squad](Seen const & s) { return(Fight_Rank(squad, s)); });
	// Guns that already stand within their reach of an enemy building (they came by another way than the stand-off
	// line) fire from where they are rather than drive back to the stand-off point.
	if (squad.How == Aim::STANDOFF && squad.Now == StandPlay::ADVANCE && alive > 0) {
		Seen const * const here = Best(seen, middle, reach, [&squad](Seen const & s) { return(Fight_Rank(squad, s)); });
		if (here != NULL) {
			goal = middle;
			post = true;
			from = middle;
			target = here;
		}
	}
	bool danger = false;
	if (squad.How == Aim::HARVESTERS || squad.How == Aim::STANDOFF) {
		// Danger is an armed enemy unit close by. Buildings do not count: they cannot follow, so a raider drives past a
		// tower to its harvester, and artillery stands off out of their reach anyway.
		danger = Best(seen, middle, DANGER_RADIUS, [](Seen const & s) { return(s.Armed && !s.Harvester && !s.Building ? 0 : -1); }) != NULL;
	}

	bool const enemy_near = Best(seen, middle, NEAR_RADIUS, [](Seen const & s) { return(s.Armed && !s.Harvester ? 0 : -1); }) != NULL;

	StandPlay::Look look{};
	look.Frame = frame;
	look.PhaseFrame = squad.PhaseFrame;
	look.Alive = alive;
	look.Strength = strength;
	// What it lost with no armed enemy in sight (a veinhole on the way) does not count toward pulling back: a person
	// judges a fight by what it costs in the fight. The sortie's reference strength follows such losses down.
	if (!enemy_near && (squad.Now == StandPlay::ADVANCE || squad.Now == StandPlay::HOLD) && strength < squad.SortieStrength) {
		squad.SortieStrength = strength;
	}
	look.SortieStrength = squad.SortieStrength;
	// Home is where the squad gathers (its rally cell beside the start), where a retreat leads.
	look.AtHome = Cells(middle, squad.Rally) <= HOME_RADIUS;
	look.AtGoal = post && Cells(middle, goal) <= GOAL_RADIUS;
	look.TargetSeen = target != NULL;
	look.Danger = danger;
	look.EnemyNear = enemy_near;
	look.NearGoal = Cells(middle, goal) <= STRIKE_RADIUS;
	Phase const next = StandPlay::Next(squad.Now, squad.Role, look);
	if (next != squad.Now) {
		bool const sortie = next == StandPlay::ADVANCE && (squad.Now == StandPlay::REST || squad.Now == StandPlay::GONE);
		if (sortie) {
			squad.SortieStrength = strength;
			squad.Sorties++;
		}
		DebugString("[BENCHPLAY] frame=%d player squad=%s PHASE from=%s to=%s alive=%d strength=%d sortie=%d at=%d,%d goal=%d,%d target=%d danger=%d\n",
			frame, squad.Name, StandPlay::Phase_Name(squad.Now), StandPlay::Phase_Name(next), alive, strength, squad.Sorties, (int)middle.X,
			(int)middle.Y, (int)goal.X, (int)goal.Y, target != NULL ? target->Id : -1, (int)danger);
		if (next == StandPlay::GONE) {
			squad.GoneFrame = frame;
		}
		squad.Now = next;
		squad.PhaseFrame = frame;
	}

	switch (squad.Now) {
	case StandPlay::ADVANCE:
		Order(squad, units, middle, MISSION_MOVE, NULL, goal);
		break;
	case StandPlay::HOLD:
		Order(squad, units, middle, MISSION_GUARD, NULL, goal);
		break;
	case StandPlay::ENGAGE:
		if (target != NULL) {
			Order(squad, units, middle, MISSION_ATTACK, target->Object, target->At);
		}
		break;
	case StandPlay::RETREAT:
		Order(squad, units, middle, MISSION_MOVE, NULL, squad.Rally);
		break;
	default:
		break;
	}
}


void Decide(void)
{
	Cell home;
	if (!Benchplay_Start_Cell(home)) {
		return;
	}
	if (!_Made) {
		_Made = true;
		Build_Squads();
		DebugString("[BENCHPLAY] frame=%d player START preset=%s react_ms=%d fps=%d period=%d squads=%d home=%d,%d\n", (int)Frame, Preset_Name(_Preset),
			_React, _Fps, _Period, (int)_Squads.size(), (int)home.X, (int)home.Y);
	}

	// Waves: a squad that is gone gets new units after PlayerRebuy frames, up to PlayerWaves.
	int const waves = _Waves >= 0 ? _Waves : (_Preset == Preset::RUSH ? 1 : 0);
	for (int index = 0; index < (int)_Squads.size(); index++) {
		Squad & squad = _Squads[index];
		if (squad.Now != StandPlay::GONE) continue;
		if (waves > 0 && squad.Waves >= waves) continue;
		if (squad.Waves > 0 && (int)Frame - squad.GoneFrame < _Rebuy) continue;
		Make_Wave(squad, home, index);
	}

	// One pass over the game's objects: what the house sees, and each squad's living units (by ID).
	static std::vector<Seen> seen;
	Look_Around(seen);
	for (Seen const & s : seen) {
		if (s.Building) {
			_Memory.See(StandPlay::Known{ s.Id, To_Point(s.At), s.Armed, s.Refinery });
		}
	}
	std::vector<std::vector<TechnoClass *>> units(_Squads.size());
	static std::vector<int> standing;		// IDs of the enemy buildings that still stand where they stood
	standing.clear();
	for (int index = 0; index < Technos.Count(); index++) {
		TechnoClass * techno = Technos[index];
		if (techno != NULL && techno->RTTI == RTTI_BUILDING && techno->IsActive && !techno->IsInLimbo && techno->Strength > 0 &&
				techno->House != PlayerPtr && !PlayerPtr->Is_Ally(techno->House)) {
			standing.push_back(techno->Fetch_ID());
		}
		if (techno == NULL || techno->House != PlayerPtr || !techno->IsActive || techno->IsInLimbo || techno->Strength <= 0) continue;
		int const id = techno->Fetch_ID();
		for (int s = 0; s < (int)_Squads.size(); s++) {
			for (int k = 0; k < _Squads[s].Made; k++) {
				if (_Squads[s].Ids[k] == id) {
					units[s].push_back(techno);
				}
			}
		}
	}
	// A remembered building is forgotten once its cell is in sight again and it no longer stands there (destroyed, sold
	// or taken). One that is only hidden (a stealth generator shrouds its base again) stays remembered, as a person who
	// saw the base remembers it.
	int const forgot = _Memory.Forget([](StandPlay::Known const & k) {
		if (!Map[To_Cell(k.At)].IsMapped) return(false);
		for (int id : standing) {
			if (id == k.Id) return(false);
		}
		return(true);
	});
	if (forgot > 0) {
		DebugString("[BENCHPLAY] frame=%d player FORGET buildings=%d known=%d\n", (int)Frame, forgot, _Memory.Count);
	}
	for (int index = 0; index < (int)_Squads.size(); index++) {
		Decide_Squad(_Squads[index], home, seen, units[index]);
	}
}

}


void Standplayer_Configure(INIClass const & ini)
{
	char text[32];
	ini.Get_String("Benchmark", "Player", "", text, sizeof(text));
	_Preset = Preset::NONE;
	Preset const all[] = { Preset::POKE, Preset::GROUP, Preset::ARTILLERY, Preset::AMBUSH, Preset::RAIDER, Preset::RUSH };
	for (Preset preset : all) {
		if (_stricmp(text, Preset_Name(preset)) == 0) {
			_Preset = preset;
		}
	}
	_React = ini.Get_Int("Benchmark", "PlayerReact", 1000);
	_Fps = ini.Get_Int("Benchmark", "PlayerFps", 20);
	_From = ini.Get_Int("Benchmark", "PlayerFrom", 600);
	_Period = StandPlay::React_Frames(_React, _Fps);
	ini.Get_String("Benchmark", "PlayerType", "", _Type, sizeof(_Type));
	_Count = ini.Get_Int("Benchmark", "PlayerCount", 0);
	_Flee = ini.Get_Int("Benchmark", "PlayerFlee", -1);
	_Rest = ini.Get_Int("Benchmark", "PlayerRest", 450);
	_Rebuy = ini.Get_Int("Benchmark", "PlayerRebuy", 1800);
	_Waves = ini.Get_Int("Benchmark", "PlayerWaves", -1);
	_Reach = ini.Get_Int("Benchmark", "PlayerReach", 8);
	_Squads.clear();
	_Made = false;
	_Memory.Clear();
	if (text[0] != '\0' && _Preset == Preset::NONE) {
		DebugString("[BENCHPLAY] player: unknown preset %s\n", text);
	}
}


void Standplayer_Tick(void)
{
	if (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET) {
		return;
	}
	if (_Preset == Preset::NONE || PlayerPtr == NULL || PlayerPtr->IsObserver) {
		return;
	}
	if (!StandPlay::Is_Decision_Frame((int)Frame, _From, _Period)) {
		return;
	}
	Decide();
}
