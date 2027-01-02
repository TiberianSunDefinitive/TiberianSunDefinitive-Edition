/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aiscoutctl.h"
#include "aiarmyctl.h"
#include "ailearnctl.h"	// learn-2431

#include "_map.h"
#include "_rules.h"
#include "aibase.h"
#include "aircraft.h"
#include "airctype.h"
#include "builtype.h"
#include "ailog.h"
#include "aisearchctl.h"
#include "aivision.h"
#include "cell.h"
#include "factory.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "map.h"
#include "rules.h"
#include "script.h"
#include "session.h"
#include "stance.h"
#include "sun.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
	using namespace AISearch;

	// The recruiting rank of a scout team: above every team type of the game (4, 8 and 12 in AI.INI), so no team
	// may take its member, and above SuspendPriority, so base defence never suspends it.
	constexpr int SCOUT_PRIORITY = 1000000;

	// Frames between two SCOUTPOS trace lines of a scout.
	constexpr int SCOUTPOS_PERIOD = 300;

	// Cells inside its array's radius a mobile sensor must stand from the start before it deploys.
	constexpr int SENSOR_DEPLOY_SPARE = 4;
	// How far around itself a standing mobile sensor looks for a cell to deploy on (the reach of the engine's Goto_Clear_Spot).
	constexpr int DEPLOY_SCAN = 4;

	// The scout team types' names start so ("AISC<slot>_<n>"); the shared empty script is named SCRIPT_NAME.
	char const SCOUT_PREFIX[] = "AISC";
	char const SCRIPT_NAME[] = "AISCOUTS";
	// Stage 4: the team that holds an army's mobile sensor ("AISCS<slot>_<id>"; a scout team the scout pass leaves alone).
	char const SENSOR_PREFIX[] = "AISCS";

	int Slot_Of(HouseClass const * house)
	{
		return(house != NULL ? (int)house->HeapID : -1);
	}

	// Log only: the means each house's scout was last sought by (-1 none yet), so SCOUTMEANS is written on a change.
	constexpr int MEANS_SLOTS = 64;
	int MeansLogged[MEANS_SLOTS] = { -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };

	char const * Type_Name(TechnoClass const * object)
	{
		return((object != NULL && object->TClass != NULL) ? object->TClass->Name() : "?");
	}

	bool Is_Fast(TechnoTypeClass const * type)
	{
		return((int)type->MaxSpeed >= Speed_Scaled(Rule->AISearch.ScoutFastSpeed));
	}

	bool Is_Strong_Means(FootClass const * foot)
	{
		return(foot->RTTI == RTTI_AIRCRAFT || foot->TClass->Speed == SPEED_HOVER);
	}

	// May the unit become (or join) the house's scout? Never a harvester, a unit that deploys into a building (but a
	// seer: a mobile sensor or artillery that sees over walls), an engineer, a unit another team, the hill or a factory
	// holds, or an aircraft without ammunition. A ground unit in radio contact is still leaving its factory; an aircraft
	// stays in contact with its pad while it stands there, so for it contact means nothing.
	bool Is_Candidate(HouseClass const * house, FootClass const * foot, bool seer = false)
	{
		if (foot == NULL || foot->House != house || foot->IsInLimbo || foot->Strength <= 0 || !foot->Is_Recruitable(house)
			|| !foot->IsAutocreateRecruitable || foot->IsHoldingHill || (foot->RTTI != RTTI_AIRCRAFT && foot->In_Radio_Contact())) {
			return(false);
		}
		// A unit deploying (a mobile sensor let go to unfold) is not taken back.
		if (foot->Get_Mission() == MISSION_UNLOAD) {
			return(false);
		}
		if (foot->TClass->DeploysInto != NULL && !(seer && AISearchControl::Seer_Does(foot->TClass) != 0)) {
			return(false);
		}
		// A unit that was hit (a scout that turned back among them) is not sent to look, nor a scout let go as stuck.
		if (foot->Strength < foot->TClass->MaxStrength) {
			return(false);
		}
		Record const * record = AISearchControl::Record_Of(house);
		if (record != NULL && Was_Lost(*record, foot->ID)) {
			return(false);
		}
		if (foot->RTTI == RTTI_UNIT && ((UnitClass const *)foot)->Class->IsToHarvest) {
			return(false);
		}
		if (foot->RTTI == RTTI_INFANTRY && ((InfantryClass const *)foot)->Class->IsEngineer) {
			return(false);
		}
		if (foot->RTTI == RTTI_AIRCRAFT && foot->PrimaryWeapon != NULL && foot->Ammo == 0) {
			return(false);
		}
		return(true);
	}

	// Better scout first: faster, then the lower ID (heap order is the same on every machine, IDs break ties).
	bool Better(FootClass const * a, FootClass const * b)
	{
		if (b == NULL) {
			return(true);
		}
		if ((int)a->TClass->MaxSpeed != (int)b->TClass->MaxSpeed) {
			return((int)a->TClass->MaxSpeed > (int)b->TClass->MaxSpeed);
		}
		return(a->ID < b->ID);
	}

	enum PickKind { PICK_ANY, PICK_FAST, PICK_STRONG, PICK_ARMED, PICK_SEER };

	bool Fits(FootClass const * foot, PickKind kind, int need)
	{
		switch (kind) {
			case PICK_ANY: return(foot->RTTI != RTTI_AIRCRAFT);
			case PICK_FAST: return(foot->RTTI != RTTI_AIRCRAFT && Is_Fast(foot->TClass));
			case PICK_STRONG: return(Is_Strong_Means(foot));
			case PICK_ARMED: return(foot->RTTI != RTTI_AIRCRAFT && foot->Is_Weapon_Equipped());
			case PICK_SEER: return((AISearchControl::Seer_Does(foot->TClass) & need) != 0);
		}
		return(false);
	}

	// Better seer first: the cheaper, then the lower ID.
	bool Cheaper(HouseClass * house, FootClass const * a, FootClass const * b)
	{
		if (b == NULL) {
			return(true);
		}
		int const ca = a->TClass->Cost_Of(house);
		int const cb = b->TClass->Cost_Of(house);
		if (ca != cb) {
			return(ca < cb);
		}
		return(a->ID < b->ID);
	}

	// The best idle units of the house of a kind, at most count, best first. need: the NEED_ bits a seer must settle.
	void Find_Idle(HouseClass * house, PickKind kind, int count, std::vector<FootClass *> & found, int need = 0)
	{
		found.clear();
		bool const seer = kind == PICK_SEER;
		auto consider = [&](FootClass * foot) {
			if (!Is_Candidate(house, foot, seer) || !Fits(foot, kind, need)) {
				return;
			}
			size_t at = 0;
			while (at < found.size() && !(seer ? Cheaper(house, foot, found[at]) : Better(foot, found[at]))) {
				at++;
			}
			if ((int)at < count) {
				found.insert(found.begin() + at, foot);
				if ((int)found.size() > count) {
					found.pop_back();
				}
			}
		};
		for (int index = 0; index < Units.Count(); index++) {
			consider(Units[index]);
		}
		if (kind == PICK_ANY || kind == PICK_ARMED || kind == PICK_SEER) {
			for (int index = 0; index < Infantry.Count(); index++) {
				consider(Infantry[index]);
			}
		}
		if (kind == PICK_STRONG || (kind == PICK_SEER && (need & NEED_OVER_WALLS) != 0)) {
			for (int index = 0; index < Aircraft.Count(); index++) {
				consider(Aircraft[index]);
			}
		}
	}

	// The cheapest type the house can build now for the means (fast ground unit; hover unit or aircraft), or NULL.
	TechnoTypeClass const * Cheapest_Buildable(HouseClass * house, bool strong, bool & aircraft)
	{
		TechnoTypeClass const * best = NULL;
		int bestcost = 0;
		aircraft = false;
		auto consider = [&](TechnoTypeClass const * type, bool air) {
			if (type == NULL || !AIScoutControl::Can_Order(house, type)) {
				return;
			}
			int const cost = type->Cost_Of(house);
			if (best == NULL || cost < bestcost || (cost == bestcost && (int)type->MaxSpeed > (int)best->MaxSpeed)) {
				best = type;
				bestcost = cost;
				aircraft = air;
			}
		};
		for (int index = 0; index < UnitTypes.Count(); index++) {
			UnitTypeClass const * type = UnitTypes[index];
			if (type == NULL || type->IsToHarvest) {
				continue;
			}
			if (strong ? type->Speed == SPEED_HOVER : Is_Fast(type)) {
				consider(type, false);
			}
		}
		if (strong) {
			for (int index = 0; index < AircraftTypes.Count(); index++) {
				AircraftTypeClass const * type = AircraftTypes[index];
				if (type != NULL && !type->IsDropship && !type->IsCarryall) {
					consider(type, true);
				}
			}
		}
		return(best);
	}

	// The cheapest type the house can build now that settles some of need as a seer (aircraft says which factory), or
	// NULL. Vehicles and aircraft only: those are the factories the scout's order goes through.
	TechnoTypeClass const * Cheapest_Seer(HouseClass * house, int need, bool & aircraft)
	{
		TechnoTypeClass const * best = NULL;
		int bestcost = 0;
		aircraft = false;
		auto consider = [&](TechnoTypeClass const * type, bool air) {
			if (type == NULL || (AISearchControl::Seer_Does(type) & need) == 0 || !AIScoutControl::Can_Order(house, type, true)) {
				return;
			}
			int const cost = type->Cost_Of(house);
			if (best == NULL || cost < bestcost) {
				best = type;
				bestcost = cost;
				aircraft = air;
			}
		};
		for (int index = 0; index < UnitTypes.Count(); index++) {
			UnitTypeClass const * type = UnitTypes[index];
			if (type != NULL && !type->IsToHarvest) {
				consider(type, false);
			}
		}
		if ((need & NEED_OVER_WALLS) != 0) {
			for (int index = 0; index < AircraftTypes.Count(); index++) {
				AircraftTypeClass const * type = AircraftTypes[index];
				if (type != NULL && !type->IsDropship && !type->IsCarryall) {
					consider(type, true);
				}
			}
		}
		return(best);
	}

	ScriptTypeClass * Shared_Script(void)
	{
		for (int index = 0; index < ScriptTypes.Count(); index++) {
			if (ScriptTypes[index] != NULL && strcmp(ScriptTypes[index]->IniName, SCRIPT_NAME) == 0) {
				return(ScriptTypes[index]);
			}
		}
		return(new ScriptTypeClass(SCRIPT_NAME));
	}

	void Send_To(FootClass * foot, Cell const & cell)
	{
		foot->Assign_Mission(MISSION_MOVE);
		foot->Assign_Destination(&Map[cell]);
		if (foot->Ready_To_Commence()) {
			foot->Commence();
		}
	}

	// Whether the unit may deploy standing on the cell (the cell its building takes, as Try_To_Deploy reads it).
	bool Deploy_Legal(UnitClass * unit, Cell const & cell)
	{
		BuildingTypeClass const * into = unit->Class->DeploysInto;
		Cell const place = into->Is_Mobile_Deployer() ? cell : Adjacent_Cell(cell, FACING_NW);
		unit->Mark(MARK_UP);
		unit->Locomotion->Mark_All_Occupation_Bits(MARK_UP);
		bool const legal = into->Legal_Placement(place, NULL);
		unit->Locomotion->Mark_All_Occupation_Bits(MARK_DOWN);
		unit->Mark(MARK_DOWN);
		return(legal);
	}

	int Foot_Movement_Zone(FootClass const * foot)
	{
		if (foot == NULL || foot->TClass == NULL) {
			return(-1);
		}
		bool const is_train = (foot->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(foot)->Class->IsTrain);
		Cell const dest = foot->Destination_Coord().As_Cell();
		if (Map.In_Radar(dest)) {
			bool const dest_bridge = foot->Is_Moving_Onto_Bridge() && Map[dest].IsUnderBridge
				&& (!Map[dest].Is_Overlay_Elevated_Rail() || is_train);
			int const zone = Map.Get_Cell_Zone(dest, foot->TClass->MZone, dest_bridge);
			if (zone >= 0) {
				return(zone);
			}
		}
		Cell const here = foot->Center_Coord().As_Cell();
		if (!Map.In_Radar(here)) {
			return(-1);
		}
		bool const here_bridge = foot->IsOnBridge && Map[here].IsUnderBridge
			&& (!Map[here].Is_Overlay_Elevated_Rail() || is_train);
		int const zone = Map.Get_Cell_Zone(here, foot->TClass->MZone, here_bridge);
		return(zone >= 0 ? zone : Map.Get_Cell_Zone(here, foot->TClass->MZone, false));
	}

	// The nearest cell around a standing mobile sensor, on its own ground and still within reach of the start, where it
	// may deploy; rings outward in a fixed order. False when there is none.
	bool Deploy_Cell(UnitClass * unit, int sx, int sy, int reach, Cell & found)
	{
		Cell const here = unit->Get_Cell();
		int const zone = Foot_Movement_Zone(unit);
		for (int ring = 0; ring <= DEPLOY_SCAN; ring++) {
			for (int dy = -ring; dy <= ring; dy++) {
				for (int dx = -ring; dx <= ring; dx++) {
					if ((dx < 0 ? -dx : dx) != ring && (dy < 0 ? -dy : dy) != ring) {
						continue;
					}
					Cell const cell((short)(here.X + dx), (short)(here.Y + dy));
					if (!Map.Is_Valid(cell) || Cell_Distance(cell.X, cell.Y, sx, sy) > reach) {
						continue;
					}
					LandType const land = Map[cell].Land_Type();
					if (Map[cell].IsUnderBridge || land == LAND_RAILROAD || land == LAND_TUNNEL) {
						continue;
					}
					if (ring > 0 && zone >= 0 && Map.Get_Cell_Zone(cell, unit->TClass->MZone, false) != zone) {
						continue;
					}
					if (Deploy_Legal(unit, cell)) {
						found = cell;
						return(true);
					}
				}
			}
		}
		return(false);
	}

	void Send_Home(HouseClass const * house, FootClass * foot)
	{
		Cell home;
		if (!AISearchControl::Home_Cell(house, home)) {
			return;
		}
		Cell cell = home;
		if (foot->RTTI != RTTI_AIRCRAFT) {
			int const zone = Foot_Movement_Zone(foot);
			cell = Map.Nearby_Location(home, foot->TClass->Speed, zone, foot->TClass->MZone);
			if (cell == CELL_NONE) {
				cell = Map.Nearby_Location(home, foot->TClass->Speed);
			}
		}
		if (cell == CELL_NONE) {
			cell = home;
		}
		Send_To(foot, cell);
	}

	// The scout teams of the house, in team order.
	void Scout_Teams(HouseClass const * house, std::vector<TeamClass *> & teams)
	{
		teams.clear();
		for (int index = 0; index < Teams.Count(); index++) {
			TeamClass * team = Teams[index];
			if (team != NULL && team->House == house && AIScoutControl::Is_Scout_Team(team) && !AIScoutControl::Is_Sensor_Team(team)) {
				teams.push_back(team);
			}
		}
	}

	TeamClass * Team_Of_Scout(std::vector<TeamClass *> const & teams, int id)
	{
		for (TeamClass * team : teams) {
			for (FootClass * member = team->Member; member != NULL; member = member->Member) {
				if (member->ID == id) {
					return(team);
				}
			}
		}
		return(NULL);
	}

	// The house's vehicle, soldier or aircraft with this ID, dying ones included (they stay in the lists until deleted).
	FootClass * Find_Foot(int id)
	{
		for (int index = 0; index < Units.Count(); index++) {
			if (Units[index]->ID == id) {
				return(Units[index]);
			}
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			if (Infantry[index]->ID == id) {
				return(Infantry[index]);
			}
		}
		for (int index = 0; index < Aircraft.Count(); index++) {
			if (Aircraft[index]->ID == id) {
				return(Aircraft[index]);
			}
		}
		return(NULL);
	}

	// Gives a unit the house held for scouting back to the teams and base defence (what Adopt or Just_Built set);
	// stance puts it back on guard when Adopt had told it to hold fire.
	void Unhold(FootClass * foot, bool stance)
	{
		foot->IsTeamRecruitable = true;
		foot->IsAutocreateRecruitable = true;
		if (stance) {
			foot->Stance = STANCE_GUARD;
		}
	}

	// Deletes a scout team and the task force made for it (its type goes with the team).
	void Delete_Team(TeamClass * team)
	{
		TaskForceClass * force = team->Class != NULL ? team->Class->TaskForce : NULL;
		delete team;
		delete force;
	}

	// Lets go of a scout team: the members go home and may be recruited again.
	void Release(HouseClass * house, TeamClass * team, char const * why)
	{
		int members = 0;
		int id = team->Member != NULL ? team->Member->ID : -1;
		for (FootClass * member = team->Member; member != NULL; ) {
			FootClass * next = member->Member;
			team->Remove(member);
			member->IsTeamRecruitable = true;
			member->IsAutocreateRecruitable = true;
			member->Stance = STANCE_GUARD;
			Send_Home(house, member);
			members++;
			member = next;
		}
		AI_Log(house, "SCOUTFREE id=%d team=%s members=%d why=%s", id, team->Class != NULL ? team->Class->Name() : "?", members, why);
		Delete_Team(team);
	}

	// Gives the scout its next leg: a start or a re-check (the search), else other ground when the rhythm allows. A seer
	// looks at starts only.
	void Next_Leg(HouseClass * house, TeamClass * team, FootClass * scout)
	{
		Record const * record = AISearchControl::Record_Of(house);
		bool seer = false;
		for (Scout const & entry : record->Scouts) {
			seer = seer || (entry.ID == scout->ID && entry.Does != 0);
		}
		Cell cell;
		bool leg = AISearchControl::Pick_Look(scout, cell);
		bool rest = false;
		if (!leg && !seer && (Live_Bases(*record) == 0 || Frame >= record->NextRest)) {
			leg = AIVision::Pick_Scout_Cell(scout, cell, AISearchControl::Near_Found_Base);
			rest = leg;
		}
		Record * edit = AISearchControl::Edit_Record(house);
		for (Scout & entry : edit->Scouts) {
			if (entry.ID == scout->ID && entry.Kind == SCOUT_DEDICATED) {
				entry.Leg = Frame;
			}
		}
		if (!leg) {
			// Nothing to do yet: a scout does not wait in the field (by a found base or a start) but at home.
			Cell const at = scout->Center_Coord().As_Cell();
			Cell home;
			if (AISearchControl::Home_Cell(house, home) && Cell_Distance(at.X, at.Y, home.X, home.Y) > Rule->AISearch.StartReach) {
				for (FootClass * member = team->Member; member != NULL; member = member->Member) {
					Send_Home(house, member);
				}
				AI_Log(house, "SCOUTLEG id=%d target=home from=%d,%d at=%d,%d", scout->ID, at.X, at.Y, home.X, home.Y);
			}
			return;
		}
		if (rest && Live_Bases(*edit) > 0) {
			edit->NextRest = Frame + Rule->AISearch.ScoutRestFrames;
		}
		for (FootClass * member = team->Member; member != NULL; member = member->Member) {
			Send_To(member, cell);
		}
		if (rest) {
			AI_Log(house, "SCOUTLEG id=%d target=rest at=%d,%d next_rest=%d", scout->ID, cell.X, cell.Y,
				Live_Bases(*edit) > 0 ? edit->NextRest : -1);
		}
	}

	// Makes the house's scout team of the units (the first leads) and sends it. does: the NEED_ bits a seer settles (0
	// for the plain scout).
	void Adopt(HouseClass * house, std::vector<FootClass *> const & units, char const * how, int does = 0)
	{
		Record * record = AISearchControl::Edit_Record(house);
		if (record == NULL || units.empty()) {
			return;
		}
		int const slot = Slot_Of(house);
		char name[24];
		snprintf(name, sizeof(name), "%s%d_%d", SCOUT_PREFIX, slot, record->Sent + 1);

		TaskForceClass * force = new TaskForceClass(name);
		force->ClassCount = 0;
		for (FootClass const * unit : units) {
			int at = 0;
			while (at < force->ClassCount && force->Members[at].Class != unit->TClass) {
				at++;
			}
			if (at == force->ClassCount) {
				if (force->ClassCount >= MAX_TEAM_CLASSCOUNT) {
					continue;
				}
				force->Members[at] = EnlistedMemberClass(0, unit->TClass);
				force->ClassCount++;
			}
			force->Members[at].Quantity++;
		}

		TeamTypeClass * type = new TeamTypeClass(name);
		type->House = house;
		type->RecruitPriority = SCOUT_PRIORITY;
		type->IsAutocreate = false;
		type->AreTeamMembersRecruitable = false;
		type->MaxAllowed = 1;
		type->TaskForce = force;
		type->Script = Shared_Script();

		TeamClass * team = new TeamClass(type, house);
		team->IsDeleteTypeWhenDone = true;
		for (FootClass * unit : units) {
			unit->IsTeamRecruitable = true;
			if (unit->RTTI == RTTI_AIRCRAFT && unit->In_Radio_Contact()) {
				// An aircraft standing on its pad stays in radio contact with it, and no team takes a unit in contact:
				// it signs off from the pad, as it does when it takes off on any order.
				unit->Transmit_Message(RADIO_OVER_OUT);
			}
			if (team->Add(unit)) {
				unit->IsTeamRecruitable = false;
				unit->IsAutocreateRecruitable = false;
				unit->Stance = STANCE_HOLD_FIRE;
			}
		}
		if (team->Member == NULL) {
			// Nobody joined: the units stay free for the teams and base defence.
			for (FootClass * unit : units) {
				Unhold(unit, false);
			}
			AI_Log(house, "SCOUTSENT failed unit=%s id=%d how=%s", Type_Name(units[0]), units[0]->ID, how);
			Delete_Team(team);
			return;
		}
		team->IsForcedActive = true;
		team->IsHasBeen = true;
		team->IsMoving = true;
		team->IsUnderStrength = false;
		team->IsFullStrength = true;
		team->IsAltered = false;

		FootClass * leader = team->Member;
		int role = Note_Scout(*record, leader->ID, TARGET_REST, Frame, SCOUT_DEDICATED);
		Scout * entry = Find_Scout(*record, leader->ID);
		if (does != 0) {
			entry->Role = SEER_ROLE;
			role = SEER_ROLE;
		}
		entry->Does = does;
		entry->Repeat = 0;
		entry->MovedAt = Frame;
		entry->LastX = leader->Center_Coord().As_Cell().X;
		entry->LastY = leader->Center_Coord().As_Cell().Y;
		record->Sent++;
		if (does != 0) {
			AISearchControl::Count(house, AISearchControl::COUNT_SEER_SENT);
		}
		AI_Log(house, "SCOUTSENT unit=%s id=%d role=%d how=%s members=%d means=%d backoff=%d sent=%d team=%s does=%d", Type_Name(leader), leader->ID,
			role, how, team->Total, record->Means, record->Backoff, record->Sent, name, does);
		Next_Leg(house, team, leader);
	}

	/*
	 * The unit a factory built for a scout (does 0) or a seer (does: what it settles) becomes it; true when it did.
	 * A ground unit still leaving its factory is waited for; an aircraft on its pad is not (it stays in radio contact
	 * with the pad while it stands there).
	 */
	bool Take_Pending(HouseClass * house, char const * how, int does)
	{
		Record * record = AISearchControl::Edit_Record(house);
		int const id = record->Pending;
		int const pending_for = record->PendingFor;
		record->Pending = -1;
		record->PendingFor = 0;
		FootClass * built = Find_Foot(id);
		if (built != NULL && (built->RTTI == RTTI_UNIT || built->RTTI == RTTI_AIRCRAFT) && built->House == house && !built->IsInLimbo
			&& built->Team == NULL && (pending_for == 0 || does != 0)) {
			if (built->RTTI != RTTI_AIRCRAFT && built->In_Radio_Contact()) {
				record->Pending = id;	// still leaving the factory
				record->PendingFor = pending_for;
				record->NextTry = Frame;
				return(true);
			}
			std::vector<FootClass *> found(1, built);
			Adopt(house, found, how, does);
			return(true);
		}
		if (built != NULL && built->Team == NULL) {
			// It cannot be the scout: the teams may have it.
			Unhold(built, false);
			AI_Log(house, "SCOUTFREE id=%d why=built_unusable", id);
		}
		return(false);
	}

	// Finds, orders or picks a new scout.
	void Acquire(HouseClass * house)
	{
		Record * record = AISearchControl::Edit_Record(house);
		record->NextTry = Frame + Rule->AISearch.ScoutTryFrames;
		std::vector<FootClass *> found;

		// The strong means (hover unit or aircraft) only while one can be had: an idle one or a factory that can build one
		// now (a helipad lost, none built yet). Else the plain scout at once, and the strong means again once it can.
		int means = record->Means;
		if (means == MEANS_STRONG) {
			bool air = false;
			Find_Idle(house, PICK_STRONG, 1, found);
			means = Means_Now(means, !found.empty() || Cheapest_Buildable(house, true, air) != NULL);
			found.clear();
		}
		int const slot = Slot_Of(house);
		if (slot >= 0 && slot < MEANS_SLOTS && MeansLogged[slot] != means) {
			if (MeansLogged[slot] >= 0 || means != record->Means) {
				AI_Log(house, "SCOUTMEANS means=%d wanted=%d why=%s", means, record->Means,
					means == record->Means ? "to_be_had" : "none_to_be_had");
			}
			MeansLogged[slot] = means;
		}
		bool const strong = means == MEANS_STRONG;

		// A unit the factory built for the purpose.
		if (record->Pending >= 0 && record->PendingFor == 0 && Take_Pending(house, "built", 0)) {
			return;
		}

		// An idle unit: at the opening pass any unit the house started with (fastest first, any speed); later a fast
		// one; after losses on one approach a hover unit or an aircraft. Only a search that began at the match start has an
		// opening pass: one that begins later (a computer taking over a seat, a load of a save with no search record) takes
		// no idle unit of any speed.
		bool const first = record->Lost + record->TurnedBack == 0;
		bool const opening = record->Sent == 0 && record->Begun >= 0 && record->Begun < Rule->AISearch.ScoutTryFrames
			&& Frame - record->Begun < Rule->AISearch.ScoutTryFrames;
		Find_Idle(house, strong ? PICK_STRONG : (opening ? PICK_ANY : PICK_FAST), 1, found);
		if (!found.empty()) {
			Adopt(house, found, strong ? "idle_strong" : (opening ? "start" : "idle"));
			return;
		}

		// No scout sent long after the search began (no factory has made a fast unit): an idle armed unit of any speed.
		if (first && record->Sent == 0 && record->Begun >= 0 && Frame - record->Begun >= Rule->AISearch.ScoutFirstWait) {
			Find_Idle(house, PICK_ARMED, 1, found);
			if (!found.empty()) {
				Adopt(house, found, "armed_wait");
				return;
			}
		}

		// One from a factory: the cheapest of the means its side can build now.
		bool aircraft = false;
		TechnoTypeClass const * type = Cheapest_Buildable(house, strong, aircraft);
		if (type != NULL && type->Cost_Of(house) <= house->Available_Money()) {
			int const heap = type->Fetch_Heap_ID();
			if (record->Want != heap || record->WantAir != aircraft || record->WantFor != 0) {
				record->Want = heap;
				record->WantAir = aircraft;
				record->WantFor = 0;
				AI_Log(house, "SCOUTWANT type=%s cost=%d means=%d", type->Name(), type->Cost_Of(house), record->Means);
			}
			return;
		}
		if (record->Want >= 0) {
			AI_Log(house, "SCOUTWANT type=none (no factory or no money) dropped=%d", record->Want);
			record->Want = -1;
		}

		// A replacement with no factory or no money: an armed group for the strong means, else one idle armed unit.
		// The first scouts wait for a factory instead.
		if (first) {
			return;
		}
		Find_Idle(house, PICK_ARMED, strong ? Rule->AISearch.ScoutGroupSize : 1, found);
		if (!found.empty()) {
			Adopt(house, found, strong ? "group" : "armed");
		}
	}

	// Finds, orders or picks a seer for a start that wants a second look (need: the NEED_ bits wanted).
	void Acquire_Seer(HouseClass * house, int need)
	{
		Record * record = AISearchControl::Edit_Record(house);
		record->NextTry = Frame + Rule->AISearch.ScoutTryFrames;
		std::vector<FootClass *> found;

		if (record->Pending >= 0 && record->PendingFor != 0) {
			if (Take_Pending(house, "built", record->PendingFor & need)) {
				return;
			}
		}

		// The cheapest idle unit that does the job, else the cheapest the side can build now.
		Find_Idle(house, PICK_SEER, 1, found, need);
		if (!found.empty()) {
			Adopt(house, found, "seer_idle", AISearchControl::Seer_Does(found[0]->TClass) & need);
			return;
		}
		bool aircraft = false;
		TechnoTypeClass const * type = Cheapest_Seer(house, need, aircraft);
		if (type != NULL && type->Cost_Of(house) <= house->Available_Money()) {
			int const heap = type->Fetch_Heap_ID();
			int const does = AISearchControl::Seer_Does(type) & need;
			if (record->Want != heap || record->WantAir != aircraft || record->WantFor != does) {
				record->Want = heap;
				record->WantAir = aircraft;
				record->WantFor = does;
				AI_Log(house, "SEERWANT type=%s cost=%d need=%d does=%d", type->Name(), type->Cost_Of(house), need, does);
				AISearchControl::Count(house, AISearchControl::COUNT_SEER_WANT);
			}
			return;
		}
		// Nothing the side can build now settles it: the start stays as it is (the teams' best guess covers it).
		if (AI_Log_Due(house, 7, 1800)) {
			AI_Log(house, "SEERNONE need=%d why=%s", need, type == NULL ? "none_buildable" : "no_money");
			AISearchControl::Count(house, AISearchControl::COUNT_SEER_NONE);
		}
	}
}


bool AIScoutControl::Can_Order(HouseClass * house, TechnoTypeClass const * type, bool seer)
{
	// A type of the house's side that a factory of its own can build now (Who_Can_Build_Me with the legal test, as
	// HouseClass::AI checks its orders), never one that deploys into a building (but a seer that does: a mobile sensor,
	// artillery), and an aircraft only with pad room.
	if (type == NULL || (type->DeploysInto != NULL && !(seer && AISearchControl::Seer_Does(type) != 0)) || type->Cost_Of(house) <= 0
		|| house->Can_Build(type, false, false) <= 0 || type->Who_Can_Build_Me(true, true, true, house) == NULL) {
		return(false);
	}
	return(type->RTTI != RTTI_AIRCRAFTTYPE || !house->Is_Pad_Aircraft_Full(type));
}


bool AIScoutControl::Is_Scout_Team(TeamClass const * team)
{
	// The type of a scout team was made for it alone; a scenario's own type is an ordinary one, whatever its name and rank.
	return(team != NULL && team->IsDeleteTypeWhenDone && team->Class != NULL && team->Class->RecruitPriority == SCOUT_PRIORITY && !team->Class->IsAutocreate
		&& strncmp(team->Class->IniName, SCOUT_PREFIX, sizeof(SCOUT_PREFIX) - 1) == 0);
}


void AIScoutControl::Update(HouseClass * house, int period)
{
	if (!AISearchControl::Runs(house)) {
		return;
	}
	Record const * record = AISearchControl::Record_Of(house);
	if (record == NULL) {
		return;
	}

	std::vector<TeamClass *> teams;
	Scout_Teams(house, teams);

	// The dedicated scouts in the record against the teams that hold them.
	std::vector<Scout> scouts = record->Scouts;
	// A second look is asked for only while an enemy of the setup is still unfound.
	bool const unfound = AISearchControl::Enemy_Unfound(house);
	int const seer_need = Rule->AISearch.Seer && unfound ? Seer_Need(*record, Rule->AISearch.StartReach) : 0;
	for (Scout const & scout : scouts) {
		if (scout.Kind != SCOUT_DEDICATED) {
			continue;
		}
		TeamClass * team = Team_Of_Scout(teams, scout.ID);
		if (team == NULL) {
			// No team holds it: it is dying (counted now, once), it left its team alive (let go of), or it is gone.
			FootClass * unit = Find_Foot(scout.ID);
			int const fate = Orphan_Fate(unit != NULL, unit != NULL ? (int)unit->Strength : 0, unit != NULL && unit->IsActive);
			if (fate == ORPHAN_DIED) {
				AISearchControl::Note_Scout_Died(house, unit);
			} else if (fate == ORPHAN_LEFT) {
				Remove_Scout(*AISearchControl::Edit_Record(house), scout.ID);
				Unhold(unit, true);
				AI_Log(house, "SCOUTFREE id=%d unit=%s why=left_team at=%d,%d limbo=%d", scout.ID, Type_Name(unit),
					unit->Center_Coord().As_Cell().X, unit->Center_Coord().As_Cell().Y, unit->IsInLimbo ? 1 : 0);
			} else {
				Remove_Scout(*AISearchControl::Edit_Record(house), scout.ID);
				AI_Log(house, "SCOUTFREE id=%d why=gone", scout.ID);
			}
			continue;
		}
		teams.erase(std::find(teams.begin(), teams.end(), team));
		if (scout.Back >= 0) {
			Remove_Scout(*AISearchControl::Edit_Record(house), scout.ID);
			Release(house, team, "turned_back");
			continue;
		}
		FootClass * leader = team->Member;
		bool const standing = leader->NavCom == NULL && (leader->Locomotion == NULL || !leader->Locomotion->Is_Moving());
		Cell const at = leader->Center_Coord().As_Cell();
		Scout * entry = Find_Scout(*AISearchControl::Edit_Record(house), scout.ID);
		// Time on one cell counts only while a leg is open: a scout that stands waiting for its next leg is not stuck.
		if (at.X != entry->LastX || at.Y != entry->LastY || entry->MovedAt < 0 || standing) {
			entry->LastX = at.X;
			entry->LastY = at.Y;
			entry->MovedAt = Frame;
		}
		if ((Frame / SCOUTPOS_PERIOD) != ((Frame - period) / SCOUTPOS_PERIOD)) {
			// A trace of where the scouts stand (output only).
			AI_Log(house, "SCOUTPOS id=%d unit=%s at=%d,%d target=%d does=%d moving=%d still=%d", scout.ID, Type_Name(leader), at.X, at.Y,
				entry->Target, entry->Does, standing ? 0 : 1, Frame - entry->MovedAt);
		}

		// On one cell too long while its leg is open: stuck (a path that fails, a unit wedged in).
		if (Is_Stuck(0, 0, !standing, entry->MovedAt, Frame, Rule->AISearch.ScoutStuckFrames)) {
			AISearchControl::Note_Stuck(house, leader, "not_moving", Frame - entry->MovedAt);
			Remove_Scout(*AISearchControl::Edit_Record(house), scout.ID);
			Release(house, team, "stuck");
			continue;
		}

		// A seer with nothing left to settle goes home.
		if (scout.Does != 0 && (seer_need & scout.Does) == 0) {
			Remove_Scout(*AISearchControl::Edit_Record(house), scout.ID);
			Release(house, team, "seer_done");
			continue;
		}

		// A mobile sensor within its array's reach of the start it was sent to deploys there and stops being a scout.
		int const radius = AISearchControl::Sensor_Radius(leader->TClass);
		if ((scout.Does & NEED_SENSOR) != 0 && radius > SENSOR_DEPLOY_SPARE && scout.Target >= 0 && leader->RTTI == RTTI_UNIT) {
			int const index = Find_Start(*record, scout.Target);
			if (index >= 0 && Cell_Distance(at.X, at.Y, record->Starts[index].X, record->Starts[index].Y) <= radius - SENSOR_DEPLOY_SPARE) {
				UnitClass * unit = (UnitClass *)leader;
				if (!standing) {
					// Within reach and still on its way (to its look cell or to a cell it can deploy on): let it arrive.
					continue;
				}
				Cell spot;
				if (!Deploy_Cell(unit, record->Starts[index].X, record->Starts[index].Y, radius - 1, spot)
					|| Is_Stuck(entry->Repeat, Rule->AISearch.ScoutSameLegs, false, -1, Frame, 0)) {
					// No cell around it to deploy on, or sent to one again and again: stuck.
					AISearchControl::Note_Stuck(house, leader, "cannot_deploy", 0);
					Remove_Scout(*AISearchControl::Edit_Record(house), scout.ID);
					Release(house, team, "stuck");
					continue;
				}
				if (spot != unit->Get_Cell()) {
					entry->Repeat++;
					Send_To(leader, spot);
					AI_Log(house, "SEERSPOT unit=%s id=%d at=%d,%d to=%d,%d spot=%d try=%d", Type_Name(leader), leader->ID, at.X, at.Y,
						spot.X, spot.Y, scout.Target, entry->Repeat);
					continue;
				}
				Remove_Scout(*AISearchControl::Edit_Record(house), scout.ID);
				team->Remove(leader);
				Unhold(leader, true);
				leader->Assign_Mission(MISSION_UNLOAD);
				leader->Commence();
				AI_Log(house, "SEERDEPLOY unit=%s id=%d at=%d,%d spot=%d radius=%d", Type_Name(leader), leader->ID, at.X, at.Y, scout.Target, radius);
				// It is no scout any more (for the summaries that end a scout's time out on SCOUTLOST or SCOUTFREE).
				AI_Log(house, "SCOUTFREE id=%d unit=%s why=deployed", leader->ID, Type_Name(leader));
				AISearchControl::Count(house, AISearchControl::COUNT_SEER_DEPLOY);
				continue;
			}
		}

		if (standing || scout.Leg < 0 || Frame - scout.Leg >= Rule->AISearch.ScoutLegFrames) {
			// A leg to a start that ended short of it: from outside a start it cannot stand on, what it sees decides.
			AISearchControl::Leg_Ended(leader, standing);
			Next_Leg(house, team, leader);
			Scout const * after = Find_Scout(*AISearchControl::Edit_Record(house), scout.ID);
			if (after != NULL && Is_Stuck(after->Repeat, Rule->AISearch.ScoutSameLegs, false, -1, Frame, 0)) {
				// Given the same leg again and again: stuck.
				AISearchControl::Note_Stuck(house, leader, "same_leg", Frame - after->MovedAt);
				Remove_Scout(*AISearchControl::Edit_Record(house), scout.ID);
				Release(house, team, "stuck");
				continue;
			}
		}
	}
	// A scout team the record does not hold (its leader died and others remain): let it go.
	for (TeamClass * team : teams) {
		Release(house, team, "unheld");
	}

	record = AISearchControl::Record_Of(house);
	int const out = Scouts_Out(*record);
	int const need_now = Rule->AISearch.Seer && AISearchControl::Enemy_Unfound(house) ? Seer_Need(*record, Rule->AISearch.StartReach) : 0;
	int const use = Pending_Use(record->Pending >= 0, record->PendingFor, out, Scouts_Wanted(*record), Seers_Out(*record), need_now);
	if (use == PENDING_TAKE_SEER) {
		// A seer the factory built is taken at once, whatever the plain scouts do (out, lost, waiting out a back-off),
		// so it never holds back the plain scout's order.
		Take_Pending(house, "built", record->PendingFor & need_now);
		record = AISearchControl::Record_Of(house);
	} else if (use == PENDING_RELEASE) {
		// A unit built for a scout that is no longer wanted (a base was found meanwhile): the teams may have it.
		int const id = record->Pending;
		AISearchControl::Edit_Record(house)->Pending = -1;
		AISearchControl::Edit_Record(house)->PendingFor = 0;
		FootClass * built = Find_Foot(id);
		if (built != NULL && built->House == house && built->Team == NULL) {
			Unhold(built, false);
		}
		AI_Log(house, "SCOUTFREE id=%d why=not_wanted", id);
	}
	if (out == 0 && AISearchControl::Enemy_Unfound(house)) {
		AISearchControl::Edit_Record(house)->NoScout += period;
	}
	if (out < Scouts_Wanted(*record) && Frame >= record->ReplaceAt && Frame >= record->NextTry) {
		Acquire(house);
	} else if (need_now != 0 && Seers_Out(*record) == 0 && Frame >= record->ReplaceAt && Frame >= record->NextTry) {
		// A start a look could not settle: a second look by a unit that can (plan lines 369 to 374).
		Acquire_Seer(house, need_now);
	}
}


void AIScoutControl::Team_AI(TeamClass * team)
{
	if (team->Member == NULL) {
		Delete_Team(team);
	}
}


void AIScoutControl::Took_Damage(TeamClass * team, FootClass * unit, TechnoClass const * source)
{
	if (team == NULL || unit == NULL || source == NULL || source->House == NULL
		|| !AIBase::Active_Enemy_Owner(team->House->Is_Ally(source->House), source->House->Class != NULL && source->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL)) {
		return;
	}
	HouseClass * house = team->House;
	Record const * record = AISearchControl::Record_Of(house);
	if (record == NULL) {
		return;
	}
	for (Scout const & scout : record->Scouts) {
		if (scout.Kind != SCOUT_DEDICATED || scout.Back >= 0) {
			continue;
		}
		for (FootClass * member = team->Member; member != NULL; member = member->Member) {
			if (member->ID != scout.ID) {
				continue;
			}
			AISearchControl::Note_Turned_Back(house, member);
			for (FootClass * other = team->Member; other != NULL; other = other->Member) {
				Send_Home(house, other);
			}
			return;
		}
	}
}


static bool Search_Build_Request(HouseClass * house, bool aircraft, int & type);


bool AIScoutControl::Build_Request(HouseClass * house, bool aircraft, int & type)
{
	// The search's scout or seer first, then a stage 4 army's mobile sensor.
	// learn-2431: last, stage 6's mobile sensor for home.
	return(Search_Build_Request(house, aircraft, type) || (!aircraft && AIArmyControl::Sensor_Request(house, type))
		|| (!aircraft && AILearnControl::Sensor_Request(house, type)));
}


static bool Search_Build_Request(HouseClass * house, bool aircraft, int & type)
{
	using namespace AIScoutControl;
	if (!AISearchControl::Runs(house)) {
		return(false);
	}
	Record const * record = AISearchControl::Record_Of(house);
	// A unit of the same kind (plain scout or seer) already built and kept back holds the order; one of the other kind
	// never does (Just_Built lets it go if the new one comes first).
	if (record == NULL || record->Want < 0 || record->WantAir != aircraft
		|| (record->Pending >= 0 && (record->PendingFor == 0) == (record->WantFor == 0))
		|| (record->WantFor == 0 ? Scouts_Out(*record) >= Scouts_Wanted(*record) : Seers_Out(*record) > 0)) {
		return(false);
	}
	// A seer ordered for a start that no longer needs one (every enemy found, or the start settled) is not built.
	if (record->WantFor != 0 && (!Rule->AISearch.Seer || !AISearchControl::Enemy_Unfound(house)
		|| (Seer_Need(*record, Rule->AISearch.StartReach) & record->WantFor) == 0)) {
		return(false);
	}
	if (record->Want >= (aircraft ? AircraftTypes.Count() : UnitTypes.Count())) {
		return(false);
	}
	TechnoTypeClass const * wanted = aircraft ? (TechnoTypeClass const *)AircraftTypes[record->Want] : (TechnoTypeClass const *)UnitTypes[record->Want];
	if (wanted == NULL || !Can_Order(house, wanted, record->WantFor != 0) || wanted->Cost_Of(house) > house->Available_Money()) {
		return(false);
	}
	FactoryClass const * factory = house->Fetch_Factory(aircraft ? RTTI_AIRCRAFT : RTTI_UNIT);
	if (factory != NULL && factory->Get_Object() != NULL && factory->Get_Object()->TClass == wanted) {
		return(false);
	}
	type = record->Want;
	return(true);
}


void AIScoutControl::Just_Built(HouseClass * house, TechnoClass * product)
{
	if (AIArmyControl::Sensor_Built(house, product)) {
		return;
	}
	if (AILearnControl::Sensor_Built(house, product)) {	// learn-2431: the sensor ordered for home
		return;
	}
	if (product == NULL || (product->RTTI != RTTI_UNIT && product->RTTI != RTTI_AIRCRAFT) || !AISearchControl::Runs(house)) {
		return;
	}
	Record const * record = AISearchControl::Record_Of(house);
	bool const aircraft = product->RTTI == RTTI_AIRCRAFT;
	if (record == NULL || record->Want < 0 || record->WantAir != aircraft || product->TClass->Fetch_Heap_ID() != record->Want) {
		return;
	}
	Record * edit = AISearchControl::Edit_Record(house);
	edit->Want = -1;
	int const wanted_for = edit->WantFor;
	edit->WantFor = 0;
	if (wanted_for == 0 ? Scouts_Out(*edit) >= Scouts_Wanted(*edit) : Seers_Out(*edit) > 0) {
		return;
	}
	if (edit->Pending >= 0 && edit->Pending != product->ID) {
		// A unit of the other kind still kept back: let go, so that the teams may have it.
		FootClass * held = Find_Foot(edit->Pending);
		if (held != NULL && held->House == house && held->Team == NULL) {
			Unhold(held, false);
		}
		AI_Log(house, "SCOUTFREE id=%d why=replaced", edit->Pending);
		edit->Pending = -1;
		edit->PendingFor = 0;
	}
	// Kept back from the teams and from base defence until the next pass makes it the scout.
	FootClass * foot = (FootClass *)product;
	foot->IsTeamRecruitable = false;
	foot->IsAutocreateRecruitable = false;
	edit->Pending = product->ID;
	edit->PendingFor = wanted_for;
	edit->NextTry = Frame;
	AI_Log(house, "SCOUTBUILT unit=%s id=%d for=%d", Type_Name(product), product->ID, wanted_for);
}


/*
 * Stage 4's sensor (aiarmyctl.cpp): a mobile sensor array that goes with an army against a cloaked base. It is held as
 * the scout is, in a one-unit team of its own ("AISCS<slot>_<id>", the scout's priority and empty script), so no other
 * team takes it; the scout pass leaves these teams alone.
 */
bool AIScoutControl::Is_Sensor_Team(TeamClass const * team)
{
	return(Is_Scout_Team(team) && strncmp(team->Class->IniName, SENSOR_PREFIX, sizeof(SENSOR_PREFIX) - 1) == 0);
}


int AIScoutControl::Sensor_Type(HouseClass * house)
{
	// The cheapest ground unit the house can order now that unfolds into a sensor array (by what it does, not by name).
	UnitTypeClass const * best = NULL;
	for (int index = 0; index < UnitTypes.Count(); index++) {
		UnitTypeClass const * type = UnitTypes[index];
		if (type == NULL || type->IsToHarvest || AISearchControl::Sensor_Radius(type) <= 0 || !Can_Order(house, type, true)) {
			continue;
		}
		if (best == NULL || type->Cost_Of(house) < best->Cost_Of(house)) {
			best = type;
		}
	}
	return(best != NULL && best->Cost_Of(house) <= house->Available_Money() ? best->Fetch_Heap_ID() : -1);
}


int AIScoutControl::Take_Sensor(HouseClass * house, int built)
{
	FootClass * unit = NULL;
	if (built >= 0) {
		unit = Find_Foot(built);
		if (unit == NULL || unit->RTTI != RTTI_UNIT || unit->House != house || unit->IsInLimbo || unit->Strength <= 0 || unit->Team != NULL) {
			if (unit != NULL && unit->House == house && unit->Team == NULL) {
				Unhold(unit, false);
			}
			return(-1);
		}
		if (unit->In_Radio_Contact()) {
			return(-2);	// still leaving its factory
		}
	} else {
		std::vector<FootClass *> found;
		Find_Idle(house, PICK_SEER, 4, found, NEED_SENSOR);
		for (FootClass * foot : found) {
			if (unit == NULL && foot->RTTI == RTTI_UNIT && AISearchControl::Sensor_Radius(foot->TClass) > SENSOR_DEPLOY_SPARE) {
				unit = foot;
			}
		}
		if (unit == NULL) {
			return(-1);
		}
	}
	char name[24];
	snprintf(name, sizeof(name), "%s%d_%d", SENSOR_PREFIX, Slot_Of(house), unit->ID);
	TaskForceClass * force = new TaskForceClass(name);
	force->ClassCount = 1;
	force->Members[0] = EnlistedMemberClass(1, unit->TClass);
	TeamTypeClass * type = new TeamTypeClass(name);
	type->House = house;
	type->RecruitPriority = SCOUT_PRIORITY;
	type->IsAutocreate = false;
	type->AreTeamMembersRecruitable = false;
	type->MaxAllowed = 1;
	type->TaskForce = force;
	type->Script = Shared_Script();
	TeamClass * team = new TeamClass(type, house);
	team->IsDeleteTypeWhenDone = true;
	unit->IsTeamRecruitable = true;
	if (!team->Add(unit)) {
		Unhold(unit, false);
		Delete_Team(team);
		return(-1);
	}
	unit->IsTeamRecruitable = false;
	unit->IsAutocreateRecruitable = false;
	team->IsForcedActive = true;
	team->IsHasBeen = true;
	team->IsMoving = true;
	team->IsUnderStrength = false;
	team->IsFullStrength = true;
	team->IsAltered = false;
	return(unit->ID);
}


FootClass * AIScoutControl::Sensor_Unit(HouseClass const * house, int id)
{
	FootClass * foot = id >= 0 ? Find_Foot(id) : NULL;
	if (foot == NULL || foot->House != house || foot->Strength <= 0 || !foot->IsActive || !Is_Sensor_Team(foot->Team)) {
		return(NULL);
	}
	return(foot);
}


void AIScoutControl::Free_Sensor(HouseClass * house, int id, char const * why)
{
	FootClass * foot = Sensor_Unit(house, id);
	if (foot == NULL) {
		return;
	}
	TeamClass * team = foot->Team;
	team->Remove(foot);
	Unhold(foot, true);
	Send_Home(house, foot);
	AI_Log(house, "SENSORFREE id=%d why=%s", id, why);
	Delete_Team(team);
}


int AIScoutControl::Deploy_Sensor(HouseClass * house, int id, int x, int y, int reach)
{
	FootClass * foot = Sensor_Unit(house, id);
	if (foot == NULL || foot->RTTI != RTTI_UNIT) {
		return(-1);
	}
	UnitClass * unit = (UnitClass *)foot;
	bool const standing = unit->NavCom == NULL && (unit->Locomotion == NULL || !unit->Locomotion->Is_Moving());
	if (!standing) {
		return(0);
	}
	Cell spot;
	if (!Deploy_Cell(unit, x, y, reach, spot)) {
		Free_Sensor(house, id, "cannot_deploy");
		return(-1);
	}
	if (spot != unit->Get_Cell()) {
		Send_To(unit, spot);
		return(0);
	}
	TeamClass * team = unit->Team;
	team->Remove(unit);
	Unhold(unit, true);
	unit->Assign_Mission(MISSION_UNLOAD);
	unit->Commence();
	Delete_Team(team);
	return(1);
}
