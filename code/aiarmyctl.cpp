/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aichatterctl.h"

#include "aiarmyctl.h"

#include "_map.h"
#include "_rules.h"
#include "aiarmy.h"
#include "aiattackctl.h"
#include "aibase.h"
#include "aidefend.h"
#include "aifix.h"
#include "aiknowctl.h"	// tactics-2441
#include "ailearnctl.h"	// learn-2431
#include "aipersonality.h"
#include "ailog.h"
#include "aimemory.h"
#include "aiscoutctl.h"
#include "aisearch.h"
#include "aisearchctl.h"
#include "aitactics.h"	// tactics-2441
#include "aitacticsctl.h"	// tactics-2441
#include "aivision.h"
#include "building.h"
#include "factory.h"
#include "builtype.h"
#include "cell.h"
#include "ccrand.h"
#include "globals.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "isotype.h"
#include "map.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

/*
 * Simulation code. Whole numbers only; the shared random numbers (Random_Pick) for the variation of rally points and
 * leaving times. Teams are walked in heap order, members in their team's list order, Units, Infantry and Buildings in
 * array order. The army's step runs every UPDATE_PERIOD frames per house (staggered by its heap id), and at once when
 * the deadline asks it to leave.
 */
namespace
{
	constexpr int UPDATE_PERIOD = 15;

	struct HouseState
	{
		AIArmy::Record Record;
		uint32_t Digest = 0;
		bool Dirty = false;
	};

	HouseState States[AIVision::HOUSE_SLOTS];

	struct Member
	{
		FootClass * Foot;
		int Index;		// into Army::Units
	};

	HouseState * State_Of(HouseClass const * house)
	{
		if (house == NULL) {
			return(NULL);
		}
		int const slot = (int)house->HeapID;
		return(slot >= 0 && slot < AIVision::HOUSE_SLOTS ? &States[slot] : NULL);
	}

	AIArmy::Record & Edit(HouseState & state)
	{
		state.Dirty = true;
		return(state.Record);
	}

	AIArmy::Values Values_Now(void)
	{
		AIArmy::Values values = Rule->Army;
		values.RouteCap = std::max(1, values.RouteCap);
		values.HomeDistance = std::max(0, values.HomeDistance);
		values.StageDistance = std::max(1, values.StageDistance);
		values.RouteSpread = std::max(0, values.RouteSpread);
		values.ArrivePercent = std::clamp(values.ArrivePercent, 1, 100);
		values.ArriveCells = std::max(1, values.ArriveCells);
		values.HopCells = std::max(1, values.HopCells);
		values.StrikeCells = std::max(0, values.StrikeCells);
		values.Jitter = std::max(0, values.Jitter);
		values.JitterFrames = std::max(0, values.JitterFrames);
		values.Outmatch = std::max(1, values.Outmatch);
		values.DefenceRadius = std::max(0, values.DefenceRadius);
		values.AnswerCells = std::max(0, values.AnswerCells);
		values.HitMemory = std::max(0, values.HitMemory);
		values.OutmatchRecheck = std::max(UPDATE_PERIOD, values.OutmatchRecheck);
		values.MaxTurns = std::max(0, values.MaxTurns);
		values.LeashCells = std::max(1, values.LeashCells);
		values.ModeHold = std::max(0, values.ModeHold);
		values.BlockCells = std::max(0, values.BlockCells);
		values.FollowCells = std::max(0, values.FollowCells);
		values.FightTime = std::max(UPDATE_PERIOD, values.FightTime);
		values.FightMin = std::max(0, values.FightMin);
		values.RaidSize = std::max(0, values.RaidSize);
		values.RaidTime = std::max(UPDATE_PERIOD, values.RaidTime);
		values.SensorSpare = std::max(1, values.SensorSpare);
		values.SensorSafe = std::max(0, values.SensorSafe);
		values.DeadlineGather = std::max(0, values.DeadlineGather);	// ai-567
		return(values);
	}

	// The values for one house: its style keeps its signature (Rusher's first wave leaves with its first team, Urbanist
	// waits longer at home).
	AIArmy::Values Values_For(HouseClass const * house, AIArmy::Record const & record)
	{
		AIArmy::Values values = Values_Now();
		if (house->Personality == AIP_RUSHER && record.Sent == 0) {
			values.JoinWait = std::max(0, values.RusherJoinWait);
		} else if (house->Personality == AIP_URBANIST) {
			int const percent = std::max(0, values.UrbanistWaitPercent);
			values.JoinWait = (int)((int64_t)values.JoinWait * percent / 100);
			values.HomeWait = (int)((int64_t)values.HomeWait * percent / 100);
		}
		// styles-2432: the style's wave mark (stage 7) scales the home waits; 100 changes nothing.
		values.JoinWait = AIPersonality::Wave_Wait(house, values.JoinWait);
		values.HomeWait = AIPersonality::Wave_Wait(house, values.HomeWait);
		return(values);
	}

	bool Is_Attack_Team(TeamClass const * team)
	{
		return(team != NULL && team->Class != NULL && !team->Class->IsBaseDefense && !AIScoutControl::Is_Scout_Team(team));
	}

	bool Breathing(FootClass const * foot)
	{
		return(foot != NULL && foot->IsActive && !foot->IsInLimbo && foot->Strength > 0);
	}

	// Aircraft strike on their own: a team whose task force has any keeps the old launch.
	bool Has_Aircraft(TeamTypeClass const * type)
	{
		if (type == NULL || type->TaskForce == NULL) {
			return(false);
		}
		TaskForceClass const * force = type->TaskForce;
		for (int index = 0; index < force->ClassCount; index++) {
			if (force->Members[index].Class != NULL && force->Members[index].Class->RTTI == RTTI_AIRCRAFTTYPE) {
				return(true);
			}
		}
		return(false);
	}

	bool Has_Ground_Member(TeamClass const * team)
	{
		for (FootClass const * foot = team->Member; foot != NULL; foot = foot->Member) {
			if (Breathing(foot) && foot->RTTI != RTTI_AIRCRAFT) {
				return(true);
			}
		}
		return(false);
	}

	TeamClass * Team_By_Key(HouseClass const * house, int key)
	{
		for (int index = 0; index < Teams.Count(); index++) {
			TeamClass * team = Teams[index];
			if (team != NULL && team->House == house && team->AttackKey == key) {
				return(team);
			}
		}
		return(NULL);
	}

	Cell Cell_Of(TechnoClass const * techno)
	{
		return(techno->Center_Coord().As_Cell());
	}

	int Worth(TechnoClass const * techno)
	{
		if (techno == NULL || techno->TClass == NULL || techno->House == NULL) {
			return(0);
		}
		int const cost = std::max(0, techno->TClass->Cost_Of(techno->House));
		int const most = std::max(1, techno->TClass->MaxStrength);
		return((int)((int64_t)cost * std::clamp(techno->Strength, 0, most) / most));
	}

	bool AI_Building_Is_Armed(BuildingClass const * b)
	{
		return(b != NULL && AIBase::Building_Is_Armed(b->Is_Weapon_Equipped(), b->Is_Garrison_Firing()));
	}

	int AI_Building_Effective_Worth(BuildingClass const * b)
	{
		if (b == NULL) {
			return(0);
		}
		int const base_worth = Worth(b);
		if (!b->Is_Garrison_Firing()) {
			return(base_worth);
		}
		int occ_sum = 0;
		for (ObjectClass const * o = b->Cargo.Attached_Object(); o != NULL; o = o->Next) {
			if (o->RTTI == RTTI_INFANTRY) {
				InfantryClass const * inf = static_cast<InfantryClass const *>(o);
				if (inf->TClass != NULL) {
					HouseClass * owner = inf->House != NULL ? inf->House : b->House;
					if (owner != NULL) {
						occ_sum += std::max(0, inf->TClass->Cost_Of(owner));
					}
				}
			}
		}
		return(AIBase::Building_Effective_Worth(base_worth, occ_sum, true));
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
		Cell const here = Cell_Of(foot);
		if (!Map.In_Radar(here)) {
			return(-1);
		}
		bool const here_bridge = foot->IsOnBridge && Map[here].IsUnderBridge
			&& (!Map[here].Is_Overlay_Elevated_Rail() || is_train);
		int const zone = Map.Get_Cell_Zone(here, foot->TClass->MZone, here_bridge);
		return(zone >= 0 ? zone : Map.Get_Cell_Zone(here, foot->TClass->MZone, false));
	}

	bool Known_Enemy(HouseClass const * house, TechnoClass const * techno)
	{
		return(techno != NULL && techno->IsActive && !techno->IsInLimbo && techno->Strength > 0 && techno->House != NULL
			&& AIArmy::Enemy_Owner(house->Is_Ally(techno->House), techno->House->Class != NULL && techno->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL)
			&& AIVision::Is_Known(techno, house));
	}

	// What the house knows of a base at (x,y): the armed enemy buildings, units and soldiers seen within radius cells, by
	// cost and health, and the enemy factories seen there.
	void Base_Look(HouseClass const * house, int x, int y, int radius, int & defence, int & factories)
	{
		defence = 0;
		factories = 0;
		auto count = [&](TechnoClass const * techno, bool building) {
			if (!Known_Enemy(house, techno)) {
				return;
			}
			Cell const cell = Cell_Of(techno);
			if (AISearch::Cell_Distance(cell.X, cell.Y, x, y) > radius) {
				return;
			}
			bool const armed = building
				? AI_Building_Is_Armed(static_cast<BuildingClass const *>(techno))
				: techno->Is_Weapon_Equipped();
			if (armed) {
				defence += building
					? AI_Building_Effective_Worth(static_cast<BuildingClass const *>(techno))
					: Worth(techno);
			}
			if (building) {
				BuildingTypeClass const * type = static_cast<BuildingClass const *>(techno)->Class;
				factories += type->ToBuild != RTTI_NONE && !type->IsConstructionYard ? 1 : 0;
			}
		};
		for (int index = 0; index < Buildings.Count(); index++) {
			count(Buildings[index], true);
		}
		for (int index = 0; index < Units.Count(); index++) {
			count(Units[index], false);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			count(Infantry[index], false);
		}
	}

	// What fresh news decides: the target is the found base the house believes weakest (the defence last seen there and
	// an allowance for its factories that grows with the age of the sighting; the nearer one on a tie), else the start of
	// the search's best guess (a search in force). False when it knows of neither (the teams then leave as before).
	// belief: what it believes of the target's defence (0 for a guess).
	bool Target_Of(HouseClass const * house, int & x, int & y, int & owner, int * belief = NULL, char const ** why = NULL)
	{
		AISearch::Record const * record = AISearchControl::Record_Of(house);
		if (record == NULL || !record->Started) {
			return(false);
		}
		AIArmy::Values const values = Values_Now();
		Cell home;
		bool const has_home = AISearchControl::Home_Cell(house, home);
		int best = -1;
		int best_belief = 0;
		int best_distance = 0;
		for (int index = 0; index < (int)record->Bases.size(); index++) {
			AISearch::Base const & base = record->Bases[index];
			if (base.State == AISearch::BASE_GONE) {
				continue;
			}
			int defence = 0;
			int factories = 0;
			Base_Look(house, base.X, base.Y, values.DefenceRadius, defence, factories);
			int const seen = base.LastSeen >= 0 ? base.LastSeen : base.Found;
			int const thought = AIArmy::Belief(defence, seen >= 0 ? Frame - seen : 0, factories, values);
			int const distance = has_home ? AIArmy::Straight(home.X, home.Y, base.X, base.Y) : 0;
			if (best < 0 || thought < best_belief || (thought == best_belief && distance < best_distance)) {
				best = index;
				best_belief = thought;
				best_distance = distance;
			}
		}
		if (best >= 0) {
			x = record->Bases[best].X;
			y = record->Bases[best].Y;
			owner = record->Bases[best].Owner;
			if (belief != NULL) {
				*belief = best_belief;
			}
			if (why != NULL) {
				*why = "weakest";
			}
			return(true);
		}
		int const guess = AISearch::Best_Guess(*record);
		int const index = guess >= 0 ? AISearch::Find_Start(*record, guess) : -1;
		if (index < 0) {
			return(false);
		}
		x = record->Starts[index].X;
		y = record->Starts[index].Y;
		owner = -1;
		if (belief != NULL) {
			*belief = 0;
		}
		if (why != NULL) {
			*why = "search_in_force";
		}
		return(true);
	}

	// What the house has seen that would fight the wave within radius cells of the target: armed enemy buildings it
	// knows, and armed enemy units and soldiers it saw lately, by cost and health.
	int Defence_Near(HouseClass const * house, int tx, int ty, int radius)
	{
		int total = 0;
		auto count = [&](TechnoClass const * techno, bool building) {
			if (!Known_Enemy(house, techno)) {
				return;
			}
			bool const armed = building
				? AI_Building_Is_Armed(static_cast<BuildingClass const *>(techno))
				: techno->Is_Weapon_Equipped();
			if (!armed) {
				return;
			}
			Cell const cell = Cell_Of(techno);
			if (AISearch::Cell_Distance(cell.X, cell.Y, tx, ty) <= radius) {
				total += building
					? AI_Building_Effective_Worth(static_cast<BuildingClass const *>(techno))
					: Worth(techno);
			}
		};
		for (int index = 0; index < Buildings.Count(); index++) {
			count(Buildings[index], true);
		}
		for (int index = 0; index < Units.Count(); index++) {
			count(Units[index], false);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			count(Infantry[index], false);
		}
		return(total);
	}

	bool Hurt_By_Tiberium(FootClass const * foot)
	{
		return(foot->RTTI == RTTI_INFANTRY && static_cast<InfantryClass const *>(foot)->Is_Hurt_By_Tiberium());
	}

	bool Is_Small_Bridge_Cell(CellClass const & cell)
	{
		return(IsometricTileTypeClass::Further_Set(cell.ITType) == HalfCliff::FURTHER_SMALL_BRIDGES);
	}

	bool Rally_Ground_Passable(Cell const & cell, SpeedType speed, int zone, MZoneType mzone)
	{
		if (!Map.In_Local_Radar(cell)) {
			return(false);
		}
		if (zone >= 0 && Map.Get_Cell_Zone(cell, mzone, false) != zone) {
			return(false);
		}
		CellClass const & c = Map[cell];
		if (c.Cell_Building() != NULL || c.Cell_Solid_Terrain() != NULL) {
			return(false);
		}
		LandType const land = c.Land_Type();
		if (land == LAND_RAILROAD || land == LAND_TUNNEL || c.IsUnderBridge || c.Is_Bridge_Here()
			|| c.Is_Tile_High_Bridge() || Is_Small_Bridge_Cell(c)) {
			return(false);
		}
		return(c.Is_Clear_To_Move(speed, true, true, zone, mzone));
	}

	int Open_3x3_Count(Cell const & center, SpeedType speed, int zone, MZoneType mzone)
	{
		int open = 0;
		for (int oy = -1; oy <= 1; oy++) {
			for (int ox = -1; ox <= 1; ox++) {
				if (Rally_Ground_Passable(Cell((short)(center.X + ox), (short)(center.Y + oy)), speed, zone, mzone)) {
					open++;
				}
			}
		}
		return(open);
	}

	bool Is_Canal_Bridgehead(Cell const & cell, int open_3x3)
	{
		static int const dx4[4] = { 1, -1, 0, 0 };
		static int const dy4[4] = { 0, 0, 1, -1 };
		bool adj_bridge = false;
		bool adj_water = false;
		for (int d = 0; d < 4; d++) {
			Cell const nb((short)(cell.X + dx4[d]), (short)(cell.Y + dy4[d]));
			if (!Map.In_Radar(nb)) {
				continue;
			}
			CellClass const & nc = Map[nb];
			if (nc.IsUnderBridge || nc.Is_Tile_High_Bridge() || Is_Small_Bridge_Cell(nc)) {
				adj_bridge = true;
			}
			if (nc.Land_Type() == LAND_WATER) {
				adj_water = true;
			}
		}
		return(adj_bridge && (adj_water || open_3x3 < 6));
	}

	// Searches rings 0..RALLY_OPEN_RADIUS around origin for the highest-openness safe rally cell in zone.
	bool Find_Open_Rally_Cell(Cell const & origin, SpeedType speed, int zone, MZoneType mzone, bool soldiers, Cell & out_cell)
	{
		bool found = false;
		int best_score = INT32_MIN;
		Cell best = origin;
		for (int ring = 0; ring <= AIBase::RALLY_OPEN_RADIUS; ring++) {
			if (found && AIBase::Rally_Cell_Score(9, ring, false) <= best_score) {
				break;
			}
			for (int dy = -ring; dy <= ring; dy++) {
				for (int dx = -ring; dx <= ring; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != ring) {
						continue;
					}
					Cell const cand((short)(origin.X + dx), (short)(origin.Y + dy));
					if (!Map.In_Local_Radar(cand)) {
						continue;
					}
					CellClass const & c = Map[cand];
					bool const passable = Rally_Ground_Passable(cand, speed, zone, mzone);
					int const open_3x3 = passable ? Open_3x3_Count(cand, speed, zone, mzone) : 0;
					LandType const land = c.Land_Type();
					bool const allowed = AIBase::Rally_Cell_Allowed(
						passable,
						land == LAND_RAILROAD,
						land == LAND_TUNNEL,
						c.IsUnderBridge || c.Is_Bridge_Here(),
						c.Is_Tile_High_Bridge(),
						Is_Small_Bridge_Cell(c),
						passable && Is_Canal_Bridgehead(cand, open_3x3));
					if (!allowed) {
						continue;
					}
					bool const tib_hazard = soldiers && c.Tiberium_Type_Here() != TIBERIUM_NONE;
					int const score = AIBase::Rally_Cell_Score(open_3x3, ring, tib_hazard);
					if (!found || score > best_score) {
						found = true;
						best_score = score;
						best = cand;
					}
				}
			}
		}
		if (found) {
			out_cell = best;
		}
		return(found);
	}

	// A cell for the army near (x,y) in the leader's movement zone; avoids rail/tunnels/viaducts/canal bridgeheads,
	// scores candidate cells in rings 0..6 by 3x3 passable openness (preferring NRD2 boulevards/plazas over 1-cell
	// NRD1 alleys), and keeps off Tiberium when soldiers that Tiberium hurts are with it.
	Cell Pick_Point(FootClass const * leader, int x, int y, bool soldiers)
	{
		x = std::clamp(x, 1, Map.Table_Side() - 2);
		y = std::clamp(y, 1, Map.Table_Side() - 2);
		Cell const want(x, y);
		if (leader == NULL) {
			return(want);
		}
		int const zone = Foot_Movement_Zone(leader);
		SpeedType const speed = leader->TClass->Speed;
		MZoneType const mzone = leader->TClass->MZone;

		Cell picked = want;
		if (Find_Open_Rally_Cell(want, speed, zone, mzone, soldiers, picked)) {
			return(picked);
		}

		Cell cell = Map.Nearby_Location(want, speed, zone, mzone);
		if (cell == CELL_NONE) {
			cell = want;
		}
		if (Find_Open_Rally_Cell(cell, speed, zone, mzone, soldiers, picked)) {
			return(picked);
		}
		if (!soldiers || Map[cell].Tiberium_Type_Here() == TIBERIUM_NONE) {
			return(cell);
		}
		for (int ring = 1; ring <= 5; ring++) {
			for (int dy = -ring; dy <= ring; dy++) {
				for (int dx = -ring; dx <= ring; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != ring) {
						continue;
					}
					Cell const other(cell.X + dx, cell.Y + dy);
					if (!Map.In_Local_Radar(other) || Map[other].Tiberium_Type_Here() != TIBERIUM_NONE
						|| Map.Get_Cell_Zone(other, mzone, false) != zone) {
						continue;
					}
					return(other);
				}
			}
		}
		return(cell);
	}

	void Order(FootClass * foot, int x, int y)
	{
		Cell const want(std::clamp(x, 1, Map.Table_Side() - 2), std::clamp(y, 1, Map.Table_Side() - 2));
		int const zone = Foot_Movement_Zone(foot);
		Cell dest = Map.Nearby_Location(want, foot->TClass->Speed, zone, foot->TClass->MZone);
		if (dest == CELL_NONE) {
			dest = want;
		}
		if (foot->RTTI == RTTI_INFANTRY) {
			dest = static_cast<InfantryClass *>(foot)->Clear_Of_Tiberium(dest);
		}
		foot->Assign_Target(NULL);
		foot->Assign_Mission(MISSION_MOVE);
		if (foot->Ready_To_Commence()) {
			foot->Commence();
		}
		foot->Assign_Destination(&Map[dest]);
	}

	// Deterministically snaps a PHASE_HOP point off skyscraper blocks / rail / viaducts via bounded ring search,
	// requiring zero extra AIMemory fields so Order_All and Note_Arrivals agree on the exact street cell.
	void Snap_Hop_Point(AIArmy::Army const & army, int route, int & x, int & y)
	{
		x = std::clamp(x, 1, Map.Table_Side() - 2);
		y = std::clamp(y, 1, Map.Table_Side() - 2);
		Cell const raw((short)x, (short)y);
		Cell const stage((short)std::clamp(army.StageX[route], 1, Map.Table_Side() - 2),
			(short)std::clamp(army.StageY[route], 1, Map.Table_Side() - 2));
		int const stage_zone = Map.In_Local_Radar(stage) ? Map.Get_Cell_Zone(stage, MZONE_NORMAL, false) : -1;

		if (Rally_Ground_Passable(raw, SPEED_TRACK, stage_zone, MZONE_NORMAL)) {
			return;
		}
		for (int pass = 0; pass < 2; pass++) {
			int const req_zone = (pass == 0) ? stage_zone : -1;
			if (pass == 1 && stage_zone < 0) {
				break;
			}
			bool found = false;
			int best_score = INT32_MIN;
			Cell best = raw;
			for (int ring = 1; ring <= AIBase::HOP_SNAP_RADIUS; ring++) {
				if (found && AIBase::Rally_Cell_Score(9, ring, false) <= best_score) {
					break;
				}
				for (int dy = -ring; dy <= ring; dy++) {
					for (int dx = -ring; dx <= ring; dx++) {
						if (std::max(std::abs(dx), std::abs(dy)) != ring) {
							continue;
						}
						Cell const cand((short)(raw.X + dx), (short)(raw.Y + dy));
						if (!Rally_Ground_Passable(cand, SPEED_TRACK, req_zone, MZONE_NORMAL)) {
							continue;
						}
						int const open_3x3 = Open_3x3_Count(cand, SPEED_TRACK, req_zone, MZONE_NORMAL);
						int const score = AIBase::Rally_Cell_Score(open_3x3, ring, false);
						if (!found || score > best_score) {
							found = true;
							best_score = score;
							best = cand;
						}
					}
				}
			}
			if (found) {
				x = best.X;
				y = best.Y;
				return;
			}
		}
	}

	// The point a unit of the army heads for in the current phase.
	void Point_Of(AIArmy::Army const & army, AIArmy::Unit const & unit, AIArmy::Values const & values, int & x, int & y)
	{
		int const route = std::clamp(unit.Route, 0, AIArmy::MAX_ROUTES - 1);
		switch (army.Phase) {
			case AIArmy::PHASE_MARCH:
			case AIArmy::PHASE_WAIT:
				x = army.StageX[route];
				y = army.StageY[route];
				return;
			case AIArmy::PHASE_HOP:
				AIArmy::Hop_Point(army.StageX[route], army.StageY[route], army.TargetX, army.TargetY, values.StrikeCells, army.Hop, army.Hops, x, y);
				Snap_Hop_Point(army, route, x, y);
				return;
			case AIArmy::PHASE_FIGHT:
				x = army.AnchorX;
				y = army.AnchorY;
				return;
			default:
				x = army.HomeX;
				y = army.HomeY;
				return;
		}
	}

	// Brings the army's unit list up to date with the members of its teams and returns them; drops the keys of teams
	// that are gone.
	std::vector<Member> Sync(HouseClass const * house, HouseState & state)
	{
		AIArmy::Army const & now = state.Record.Now;
		std::vector<TeamClass *> teams;
		bool gone = false;
		for (int key : now.Teams) {
			TeamClass * team = Team_By_Key(house, key);
			if (team != NULL) {
				teams.push_back(team);
			} else {
				gone = true;
			}
		}
		if (gone) {
			AIArmy::Army & army = Edit(state).Now;
			std::vector<int> keep;
			for (TeamClass const * team : teams) {
				keep.push_back(team->AttackKey);
			}
			AI_Log(house, "ARMYTEAMGONE army=%d teams=%d left=%d", army.Id, (int)army.Teams.size(), (int)keep.size());
			army.Teams = keep;
		}
		std::vector<FootClass *> feet;
		for (TeamClass * team : teams) {
			for (FootClass * foot = team->Member; foot != NULL; foot = foot->Member) {
				if (Breathing(foot) && foot->RTTI != RTTI_AIRCRAFT) {
					feet.push_back(foot);
				}
			}
		}
		auto has_foot = [&](int id) {
			for (FootClass const * foot : feet) {
				if (foot->ID == id) {
					return(true);
				}
			}
			return(false);
		};
		bool drop = false;
		for (AIArmy::Unit const & unit : now.Units) {
			drop = drop || !has_foot(unit.Id);
		}
		if (drop) {
			AIArmy::Army & army = Edit(state).Now;
			army.Units.erase(std::remove_if(army.Units.begin(), army.Units.end(), [&](AIArmy::Unit const & unit) { return(!has_foot(unit.Id)); }),
				army.Units.end());
		}
		std::vector<Member> members;
		for (FootClass * foot : feet) {
			int index = -1;
			for (int at = 0; at < (int)state.Record.Now.Units.size(); at++) {
				if (state.Record.Now.Units[at].Id == foot->ID) {
					index = at;
					break;
				}
			}
			if (index < 0) {
				AIArmy::Army & army = Edit(state).Now;
				if ((int)army.Units.size() >= AIArmy::MAX_UNITS) {
					continue;
				}
				AIArmy::Unit unit;
				unit.Id = foot->ID;
				unit.Route = AIArmy::Least_Route(army);
				army.Units.push_back(unit);
				index = (int)army.Units.size() - 1;
			}
			members.push_back(Member{ foot, index });
		}
		return(members);
	}

	FootClass const * Leader_Of(std::vector<Member> const & members, int route = -1, AIArmy::Army const * army = NULL)
	{
		for (Member const & member : members) {
			if (route < 0 || army == NULL || army->Units[member.Index].Route == route) {
				return(member.Foot);
			}
		}
		return(members.empty() ? NULL : members.front().Foot);
	}

	bool Has_Soldiers(std::vector<Member> const & members)
	{
		for (Member const & member : members) {
			if (Hurt_By_Tiberium(member.Foot)) {
				return(true);
			}
		}
		return(false);
	}

	int Wave_Value(std::vector<Member> const & members)
	{
		int total = 0;
		for (Member const & member : members) {
			total += Worth(member.Foot);
		}
		return(total);
	}

	// Orders every unit to its point (all of them on a new point; with idle_only, those that stand idle short of it).
	void Order_All(HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values, bool idle_only)
	{
		AIArmy::Army const & army = state.Record.Now;
		for (Member const & member : members) {
			AIArmy::Unit const & unit = army.Units[member.Index];
			int x = 0;
			int y = 0;
			Point_Of(army, unit, values, x, y);
			FootClass * foot = member.Foot;
			if (AITacticsControl::Holds_Unit(foot->House, foot)) {
				continue;
			}
			if (idle_only) {
				Cell const here = Cell_Of(foot);
				int const away = AISearch::Cell_Distance(here.X, here.Y, x, y);
				if (foot->TarCom != NULL) {
					// A unit that fights (it answered a shooter, or its guard took one) fights on near its point; on the march or
					// while the army waits, an answer goes on while the army is shot at and the target stays within the leash
					// of the unit (AIArmy::Keep_Target); otherwise it comes back.
					Cell const aim = foot->TarCom->Center_Coord().As_Cell();
					if (AIArmy::Keep_Target(army.Phase, AIArmy::Engaged(army, Frame, values), away, AISearch::Cell_Distance(here.X, here.Y, aim.X, aim.Y),
						values)) {
						continue;
					}
				} else if (away <= values.ArriveCells || foot->NavCom != NULL || foot->Locomotion->Is_Moving()) {
					continue;
				}
			}
			Order(foot, x, y);
		}
	}

	// Marks the units that stand at their point now.
	void Note_Arrivals(HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values)
	{
		AIArmy::Army const & now = state.Record.Now;
		for (Member const & member : members) {
			AIArmy::Unit const & unit = now.Units[member.Index];
			if (unit.Arrived >= 0) {
				continue;
			}
			int x = 0;
			int y = 0;
			Point_Of(now, unit, values, x, y);
			Cell const here = Cell_Of(member.Foot);
			if (AISearch::Cell_Distance(here.X, here.Y, x, y) <= values.ArriveCells) {
				AIArmy::Note_Arrival(Edit(state).Now, member.Index, Frame);
			}
		}
	}

	void Set_Stages(HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values, bool jitter)
	{
		AIArmy::Army & army = Edit(state).Now;
		int dx = 0;
		int dy = 0;
		if (jitter && values.Jitter > 0) {
			dx = Random_Pick(-values.Jitter, values.Jitter);
			dy = Random_Pick(-values.Jitter, values.Jitter);
		}
		bool const soldiers = Has_Soldiers(members);
		for (int route = 0; route < AIArmy::MAX_ROUTES; route++) {
			if (route >= army.Routes) {
				army.StageX[route] = 0;
				army.StageY[route] = 0;
				continue;
			}
			int x = 0;
			int y = 0;
			AIArmy::Stage_Point(army.HomeX, army.HomeY, army.TargetX, army.TargetY, values.StageDistance, route, values.RouteSpread, x, y);
			Cell const cell = Pick_Point(Leader_Of(members, route, &army), x + dx, y + dy, soldiers);
			army.StageX[route] = cell.X;
			army.StageY[route] = cell.Y;
		}
	}

	void Leave_Home(HouseClass * house, HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values)
	{
		int const arrived = AIArmy::Arrived_Count(state.Record.Now.Units);
		int const spread = AIArmy::Spread(state.Record.Now.Units);
		AIArmy::Army & army = Edit(state).Now;
		int x = 0;
		int y = 0;
		int owner = -1;
		int belief = 0;
		char const * why = "none";
		if (Target_Of(house, x, y, owner, &belief, &why)) {
			army.TargetX = x;
			army.TargetY = y;
			army.TargetOwner = owner;
			army.Belief = belief;
		}
		// learn-2431: within that base, the spot it has seen least guarded.
		if (army.TargetX >= 0) {
			AILearnControl::Weak_Target(house, army.TargetX, army.TargetY);
		}
		AI_Log(house, "ARMYNEWS army=%d target=%d,%d owner=%d belief=%d value=%d then=%s", army.Id, army.TargetX, army.TargetY, army.TargetOwner, belief,
			Wave_Value(members), why);
		Edit(state).Sent++;
		army.Routes = AIArmy::Route_Count((int)members.size(), values.RouteCap);
		for (int index = 0; index < (int)army.Units.size(); index++) {
			army.Units[index].Route = AIArmy::Route_Of(index, army.Routes);
		}
		army.Left = Frame;
		army.Sent = (int)members.size();
		bool const go_now = army.GoNow != 0;
		army.GoNow = 0;
		army.Shot = AIArmy::SHOT_NONE;
		Set_Stages(state, members, values, true);
		AILearnControl::Army_Left(house, Edit(state).Now);	// learn-2431: a wave for the fading; another crossing first
		AIArmy::New_Point(Edit(state).Now, AIArmy::PHASE_MARCH, Frame);
		AIArmy::Army const & now = state.Record.Now;
		AI_Log(house, "ARMYLEAVE army=%d where=home present=%d of=%d spread=%d teams=%d routes=%d stage=%d,%d target=%d,%d owner=%d why=%s",
			now.Id, arrived, (int)members.size(), spread, (int)now.Teams.size(), now.Routes, now.StageX[0], now.StageY[0], now.TargetX, now.TargetY,
			now.TargetOwner, go_now ? "deadline" : "gathered");
		AIChatterControl::Notify(house, AIChatter::EV_MAJOR_WAVE);
		Order_All(state, members, values, false);
		// The teams count as sent now (stage 3's record and log, the defence-team lock).
		AI_Log_First_Attack(house);
		for (int key : std::vector<int>(now.Teams)) {
			TeamClass * team = Team_By_Key(house, key);
			if (team != NULL) {
				AIAttackControl::Team_Sent(team);
			}
		}
	}

	void Begin_Hops(HouseClass const * house, HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values, char const * why)
	{
		int const arrived = AIArmy::Arrived_Count(state.Record.Now.Units);
		int const spread = AIArmy::Spread(state.Record.Now.Units);
		AIArmy::Army & army = Edit(state).Now;
		int longest = 0;
		for (int route = 0; route < army.Routes; route++) {
			longest = std::max(longest, AIArmy::Straight(army.StageX[route], army.StageY[route], army.TargetX, army.TargetY));
		}
		army.Hops = AIArmy::Hops_For(longest, values.HopCells, values.StrikeCells);
		army.Hop = std::min(1, army.Hops);
		army.Shot = AIArmy::SHOT_NONE;
		army.HitAt = -1;	// a hit before the last leg does not end it
		AIArmy::New_Point(army, AIArmy::PHASE_HOP, Frame);
		AI_Log(house, "ARMYLEAVE army=%d where=stage present=%d of=%d spread=%d hops=%d target=%d,%d why=%s", army.Id, arrived, (int)members.size(),
			spread, army.Hops, army.TargetX, army.TargetY, why);
		Order_All(state, members, values, false);
	}

	// The arrival of the army at its target: kept for the summary (ARMYARRIVE).
	void Note_Arrive(HouseClass const * house, HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values, char const * why)
	{
		AIArmy::Army const & now = state.Record.Now;
		int present = 0;
		for (Member const & member : members) {
			int x = 0;
			int y = 0;
			Point_Of(now, now.Units[member.Index], values, x, y);
			Cell const here = Cell_Of(member.Foot);
			present += AISearch::Cell_Distance(here.X, here.Y, x, y) <= values.ArriveCells * 2 ? 1 : 0;
		}
		AIArmy::Done done;
		done.Id = now.Id;
		done.Left = now.Left;
		done.Arrived = Frame;
		done.Size = now.Sent;
		done.Present = present;
		done.Spread = AIArmy::Spread(now.Units);
		AI_Log(house, "ARMYARRIVE army=%d present=%d of=%d sent=%d spread=%d hops=%d of_hops=%d target=%d,%d left=%d why=%s", now.Id, present,
			(int)members.size(), now.Sent, done.Spread, now.Hop, now.Hops, now.TargetX, now.TargetY, now.Left, why);
		AIArmy::Add_Done(Edit(state), done);
	}

	// Lets the teams of a team list go: their scripts run from here (counted as sent before).
	// Flag_Into_Action counts each as sent (AIAttackControl::Team_Sent, once per team): a team that joined the army after it
	// left home, while it waited outmatched, counts from here.
	void Let_Go(HouseClass * house, std::vector<int> const & keys)
	{
		for (int key : keys) {
			TeamClass * team = Team_By_Key(house, key);
			if (team == NULL) {
				continue;
			}
			for (FootClass * foot = team->Member; foot != NULL; foot = foot->Member) {
				foot->IsInitiated = true;
			}
			team->Flag_Into_Action();
		}
	}

	// The army's fight is over (or it never came to one): its teams run their scripts from here.
	void Release(HouseClass * house, HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values, char const * why)
	{
		AILearnControl::Army_End(house, state.Record.Now, (int)members.size());	// learn-2431: what its crossing achieved
		AIArmy::Army const & now = state.Record.Now;
		if (now.FightAt < 0) {
			Note_Arrive(house, state, members, values, why);
		} else {
			for (AIArmy::Done & done : Edit(state).History) {
				if (done.Id == now.Id) {
					done.Switches = now.Switches;
				}
			}
			AI_Log(house, "ARMYRELEASE army=%d members=%d fought=%d switches=%d mode=%d why=%s", now.Id, (int)members.size(), Frame - now.FightAt,
				now.Switches, now.Mode, why);
		}
		std::vector<int> const keys = now.Teams;
		AIArmy::Record & record = Edit(state);
		record.Now = AIArmy::Army{};
		Let_Go(house, keys);
	}

	// The army goes back to its home rally point and waits there for more teams (outmatched, or shot at while it waited).
	void Retreat(HouseClass const * house, HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values, char const * why)
	{
		AIArmy::Record & record = Edit(state);
		record.Retreats++;
		AIArmy::Army & army = record.Now;
		army.Turns++;
		army.Made = Frame;
		army.WaitSince = -1;
		army.Shot = AIArmy::SHOT_NONE;
		AIArmy::New_Point(army, AIArmy::PHASE_HOME, Frame);
		AI_Log(house, "ARMYRETREAT army=%d members=%d value=%d defence=%d home=%d,%d turns=%d why=%s", army.Id, (int)members.size(), army.Value,
			army.Defence, army.HomeX, army.HomeY, army.Turns, why);
		Order_All(state, members, values, false);
	}

	// An outmatched army that has turned away MaxTurns times is outmatched once more: its teams go to their scripts, as
	// they would without an army (the home, march and wait cycle ends here).
	void Give_Up(HouseClass * house, HouseState & state, std::vector<Member> const & members, char const * why)
	{
		AILearnControl::Army_End(house, state.Record.Now, (int)members.size());	// learn-2431
		AIArmy::Army const & now = state.Record.Now;
		AI_Log(house, "ARMYRELEASE army=%d members=%d fought=0 switches=0 mode=%d turns=%d value=%d defence=%d target=%d,%d why=outmatched_cap then=%s",
			now.Id, (int)members.size(), now.Mode, now.Turns, now.Value, now.Defence, now.TargetX, now.TargetY, why);
		std::vector<int> const keys = now.Teams;
		AIArmy::Record & record = Edit(state);
		record.Caps++;
		record.Now = AIArmy::Army{};
		Let_Go(house, keys);
	}

	// For an outmatched army that waited long enough: another found base it would not be outmatched at, the one with the
	// fewest defences seen (the first in the search's order on a tie). -1 when there is none.
	int Other_Target(HouseClass const * house, HouseState const & state, AIArmy::Values const & values, int wave, int & best_defence)
	{
		AISearch::Record const * search = AISearchControl::Record_Of(house);
		best_defence = 0;
		if (search == NULL) {
			return(-1);
		}
		AIArmy::Army const & now = state.Record.Now;
		int best = -1;
		for (int index = 0; index < (int)search->Bases.size(); index++) {
			AISearch::Base const & base = search->Bases[index];
			if (base.State == AISearch::BASE_GONE || (base.X == now.TargetX && base.Y == now.TargetY)) {
				continue;
			}
			int const defence = Defence_Near(house, base.X, base.Y, values.DefenceRadius);
			if (AIArmy::Outmatched(wave, defence, values.Outmatch)) {
				continue;
			}
			if (best < 0 || defence < best_defence) {
				best = index;
				best_defence = defence;
			}
		}
		return(best);
	}

	// The army marches on the base Other_Target found (best, a search base index).
	void Retarget(HouseClass const * house, HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values, int wave, int best,
		int best_defence)
	{
		AISearch::Record const * search = AISearchControl::Record_Of(house);
		AIArmy::Record & record = Edit(state);
		record.Retargets++;
		AIArmy::Army & army = record.Now;
		army.Turns++;
		int const old_x = army.TargetX;
		int const old_y = army.TargetY;
		army.TargetX = search->Bases[best].X;
		army.TargetY = search->Bases[best].Y;
		army.TargetOwner = search->Bases[best].Owner;
		army.WaitSince = -1;
		army.Shot = AIArmy::SHOT_NONE;
		Set_Stages(state, members, values, true);
		AIArmy::New_Point(Edit(state).Now, AIArmy::PHASE_MARCH, Frame);
		AI_Log(house, "ARMYRETARGET army=%d from=%d,%d to=%d,%d defence=%d value=%d turns=%d", army.Id, old_x, old_y, army.TargetX, army.TargetY, best_defence,
			wave, army.Turns);
		Order_All(state, members, values, false);
	}

	// The strength check at the staging point: go on, or wait for more.
	void Check(HouseClass const * house, HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values, char const * why)
	{
		int const wave = Wave_Value(members);
		AIArmy::Army const & now = state.Record.Now;
		int const defence = Defence_Near(house, now.TargetX, now.TargetY, values.DefenceRadius);
		bool const outmatched = AIArmy::Outmatched(wave, defence, values.Outmatch);
		AIArmy::Record & record = Edit(state);
		AIArmy::Army & army = record.Now;
		bool const changed = army.CheckAt < 0 || army.Value != wave || army.Defence != defence || army.Phase != AIArmy::PHASE_WAIT;
		record.Checks += changed ? 1 : 0;
		army.Value = wave;
		army.Defence = defence;
		army.CheckAt = Frame;
		if (changed) {
			AI_Log(house, "ARMYCHECK army=%d value=%d defence=%d ratio=%d outmatch=%d verdict=%s members=%d target=%d,%d", army.Id, wave, defence,
				wave > 0 ? (int)((int64_t)defence * 100 / wave) : -1, values.Outmatch, outmatched ? "wait" : "go", (int)members.size(), army.TargetX,
				army.TargetY);
		}
		if (!outmatched) {
			// tactics-2441: hold at staging for an almost-charged superweapon and strike the target cluster as hops begin.
			if (AITacticsControl::Wave_Hold(const_cast<HouseClass *>(house), army.Id, AIArmy::PHASE_MARCH, army.TargetX, army.TargetY,
				army.Shot == AIArmy::SHOT_EARLY)) {
				Order_All(state, members, values, true);
				return;
			}
			Begin_Hops(house, state, members, values, why);
			return;
		}
		if (army.Phase != AIArmy::PHASE_WAIT) {
			record.Waits++;
			army.Phase = AIArmy::PHASE_WAIT;
			army.PhaseAt = Frame;
			army.WaitSince = Frame;
			army.LeaveAt = -1;
			army.Shot = AIArmy::SHOT_NONE;
			AI_Log(house, "ARMYWAIT army=%d value=%d defence=%d for=more_teams", army.Id, wave, defence);
		}
	}

	// The share of a shooter's damage its weapon does to a target's armour (the engine's Verses table), whole percent; 0
	// for no weapon.
	int Verses(TechnoClass const * shooter, TechnoClass const * target)
	{
		if (shooter == NULL || target == NULL || target->TClass == NULL || !shooter->Is_Weapon_Equipped()) {
			return(0);
		}
		WeaponDataStruct const * data = shooter->Get_Class_Weapon_Data(0);
		WeaponTypeClass const * weapon = data != NULL ? data->Weapon : NULL;
		int const armor = (int)target->TClass->Armor;
		if (weapon == NULL || weapon->WarheadPtr == NULL || armor < 0 || armor >= ARMOR_COUNT) {
			return(0);
		}
		return(std::max(0, (int)std::lround(weapon->WarheadPtr->Armor_Modifier(static_cast<ArmorType>(armor)) * 100.0)));
	}

	// The shooter's damage to the target per frame, in thousandths of a hit point.
	int64_t Rate(TechnoClass const * shooter, TechnoClass const * target)
	{
		int const verses = Verses(shooter, target);
		if (verses <= 0) {
			return(0);
		}
		WeaponTypeClass const * weapon = shooter->Get_Class_Weapon_Data(0)->Weapon;
		return((int64_t)std::max(0, weapon->Attack) * verses * 10 / std::max(1, weapon->ROF));
	}

	// The reach of a shooter's weapon in cells (0 unarmed).
	int Reach(TechnoClass const * shooter)
	{
		if (shooter == NULL) {
			return(0);
		}
		if (shooter->RTTI == RTTI_BUILDING) {
			BuildingClass const * b = static_cast<BuildingClass const *>(shooter);
			if (!AI_Building_Is_Armed(b)) {
				return(0);
			}
			if (b->Is_Garrison_Firing()) {
				return(b->Weapon_Range(0) / 256);
			}
		} else if (!shooter->Is_Weapon_Equipped()) {
			return(0);
		}
		WeaponDataStruct const * data = shooter->Get_Class_Weapon_Data(0);
		return(data != NULL && data->Weapon != NULL ? (int)data->Weapon->Range / 256 : 0);
	}

	int Kind_Of(BuildingClass const * building)
	{
		BuildingTypeClass const * type = building->Class;
		if (type->IsConstructionYard) {
			return(AIArmy::KIND_YARD);
		}
		if (AI_Building_Is_Armed(building)) {
			return(AIArmy::KIND_DEFENCE);
		}
		if (type->IsRefinery || type->Power > 0) {
			return(AIArmy::KIND_ECONOMY);
		}
		if (type->ToBuild != RTTI_NONE) {
			return(AIArmy::KIND_FACTORY);
		}
		return(AIArmy::KIND_OTHER);
	}

	struct Seen
	{
		TechnoClass * Object;
		int X;
		int Y;
	};

	// Cloaked, and no sensor of the house covers it: its units cannot target it.
	bool Hidden(TechnoClass const * techno, HouseClass const * house)
	{
		return(techno->Cloak == CLOAKED && !techno->Is_Sensed_By_House(house));
	}

	// The enemy buildings and the armed enemy units and soldiers the house knows within radius cells of (x,y) and can
	// target now, in array order; hidden (when given) counts the known buildings there that are cloaked to it.
	void Known_Near(HouseClass const * house, int x, int y, int building_radius, int unit_radius, std::vector<Seen> & buildings, std::vector<Seen> & units,
		int * hidden = NULL, std::vector<Member> const * members = NULL)
	{
		buildings.clear();
		units.clear();
		if (hidden != NULL) {
			*hidden = 0;
		}
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (Known_Enemy(house, building) && !building->Class->IsWall) {
				Cell const cell = Cell_Of(building);
				if (AISearch::Cell_Distance(cell.X, cell.Y, x, y) <= building_radius) {
					if (Hidden(building, house)) {
						if (hidden != NULL) {
							(*hidden)++;
						}
						continue;
					}
					buildings.push_back(Seen{ building, cell.X, cell.Y });
				}
			}
		}
		auto unit = [&](TechnoClass * techno) {
			if (Known_Enemy(house, techno) && techno->Is_Weapon_Equipped() && !techno->IsSinking && !Hidden(techno, house)) {
				if (members != NULL) {
					bool any_hits = false;
					for (Member const & member : *members) {
						if (member.Foot != NULL && member.Foot->Is_Weapon_Equipped() && member.Foot->Has_Weapon_That_May_Hit_Layer(techno)) {
							any_hits = true;
							break;
						}
					}
					if (!any_hits) {
						return;
					}
				}
				Cell const cell = Cell_Of(techno);
				if (AISearch::Cell_Distance(cell.X, cell.Y, x, y) <= unit_radius) {
					units.push_back(Seen{ techno, cell.X, cell.Y });
				}
			}
		};
		for (int index = 0; index < Units.Count(); index++) {
			unit(Units[index]);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			unit(Infantry[index]);
		}
	}

	int Health(TechnoClass const * techno)
	{
		int const most = std::max(1, (int)techno->TClass->MaxStrength);
		return((int)((int64_t)std::clamp((int)techno->Strength, 0, most) * 100 / most));
	}

	void Attack(FootClass * foot, TechnoClass * target)
	{
		if (foot->TarCom == target) {
			return;
		}
		foot->Assign_Mission(MISSION_ATTACK);
		foot->Assign_Target(target);
		if (foot->Ready_To_Commence()) {
			foot->Commence();
		}
	}

	// The wave begins its fight at the target (the hops ended, or it met the enemy on the last leg).
	void Begin_Fight(HouseClass * house, HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values, char const * why)
	{
		Note_Arrive(house, state, members, values, why);
		AIArmy::Army & army = Edit(state).Now;
		army.Phase = AIArmy::PHASE_FIGHT;
		army.PhaseAt = Frame;
		army.FightAt = Frame;
		army.Mode = AIArmy::MODE_BUILDINGS;
		army.ModeAt = Frame;
		army.Focus = -1;
		army.AnchorX = army.TargetX;
		army.AnchorY = army.TargetY;
		army.ProbeUntil = -1;
		army.Shot = AIArmy::SHOT_NONE;
	}

	/*
	 * One step of the fight (plan: "Targets with a leash"). Known targets near the anchor are scored by kind, damage done,
	 * distance and the defences seen around them, with the engine's Verses table; the wave switches from buildings to units
	 * when the units shooting it would kill a quarter of it before its building falls or when they block its path, stays
	 * in a mode for ModeHold frames, keeps a bonus for its current target, and never chases a unit beyond LeashCells of
	 * the anchor. Loops: the enemy buildings, units and soldiers once (array order), then members x targets near it.
	 */
	void Fight(HouseClass * house, HouseState & state, std::vector<Member> const & members, AIArmy::Values const & values)
	{
		AIArmy::Army const & now = state.Record.Now;
		if (Frame - now.FightAt >= values.FightTime) {
			Release(house, state, members, values, "fight_time");
			return;
		}
		if (now.ProbeUntil >= 0 && Frame >= now.ProbeUntil) {
			AIArmy::Army & army = Edit(state).Now;
			army.ProbeUntil = -1;
			for (AIArmy::Unit & unit : army.Units) {
				unit.Probe = 0;
			}
		}
		std::vector<Seen> buildings;
		std::vector<Seen> threats;
		int hidden = 0;
		Known_Near(house, now.AnchorX, now.AnchorY, values.DefenceRadius, values.LeashCells, buildings, threats, &hidden, &members);
		if (buildings.empty() && threats.empty()) {
			// Cleared (or all it knows there is cloaked to it): the next known enemy building within FollowCells, else the
			// teams' scripts take over.
			AIArmy::Record const & record = state.Record;
			bool const sensor_coming = record.SensorArmy == now.Id && (record.SensorState == AIArmy::SENSOR_WANTED
				|| record.SensorState == AIArmy::SENSOR_BUILT || record.SensorState == AIArmy::SENSOR_HELD);
			if (hidden > 0 && AI_Log_Due(house, 9, 900)) {
				AI_Log(house, "ARMYHIDDEN army=%d buildings=%d at=%d,%d then=%s", now.Id, hidden, now.AnchorX, now.AnchorY,
					sensor_coming ? "wait_for_sensor" : "go_on");
			}
			if (hidden > 0 && sensor_coming) {
				return;	// Its sensor is on the way: the wave holds at the anchor (FightTime bounds the wait).
			}
			std::vector<Seen> further;
			std::vector<Seen> none;
			Known_Near(house, now.AnchorX, now.AnchorY, values.FollowCells, -1, further, none);
			int best = -1;
			int best_distance = 0;
			for (int index = 0; index < (int)further.size(); index++) {
				int const distance = AIArmy::Straight(now.AnchorX, now.AnchorY, further[index].X, further[index].Y);
				if (best < 0 || distance < best_distance) {
					best = index;
					best_distance = distance;
				}
			}
			if (best < 0) {
				Release(house, state, members, values, "cleared");
				return;
			}
			AIArmy::Army & army = Edit(state).Now;
			AI_Log(house, "ARMYFOLLOW army=%d from=%d,%d to=%d,%d building=%s", army.Id, army.AnchorX, army.AnchorY, further[best].X, further[best].Y,
				further[best].Object->Class_Of()->Name());
			army.AnchorX = further[best].X;
			army.AnchorY = further[best].Y;
			army.Focus = -1;
			for (Member const & member : members) {
				Order(member.Foot, army.AnchorX, army.AnchorY);
			}
			return;
		}

		// The wave: its centre, hit points and armed members.
		int64_t sx = 0;
		int64_t sy = 0;
		int hp = 0;
		for (Member const & member : members) {
			Cell const here = Cell_Of(member.Foot);
			sx += here.X;
			sy += here.Y;
			hp += std::max(0, (int)member.Foot->Strength);
		}
		int const cx = (int)(sx / (int64_t)members.size());
		int const cy = (int)(sy / (int64_t)members.size());
		bool const steamroller = house->Personality == AIP_STEAMROLLER;

		// The building to fight: the best score (the first in array order on a tie).
		int focus = -1;
		int focus_score = 0;
		for (int index = 0; index < (int)buildings.size(); index++) {
			Seen const & seen = buildings[index];
			int verses = 0;
			int armed = 0;
			for (Member const & member : members) {
				if (member.Foot->Is_Weapon_Equipped()) {
					verses += Verses(member.Foot, seen.Object);
					armed++;
				}
			}
			verses = armed > 0 ? verses / armed : 0;
			int defence = 0;
			for (Seen const & other : buildings) {
				BuildingClass const * ob = static_cast<BuildingClass const *>(other.Object);
				if (other.Object != seen.Object && AI_Building_Is_Armed(ob)
					&& AISearch::Cell_Distance(other.X, other.Y, seen.X, seen.Y) <= values.DefenceRadius / 2) {
					defence += AI_Building_Effective_Worth(ob);
				}
			}
			int const value = AIArmy::Kind_Value(Kind_Of(static_cast<BuildingClass const *>(seen.Object)), steamroller, values);
			int const score = AIArmy::Score(value, verses, Health(seen.Object), AIArmy::Straight(cx, cy, seen.X, seen.Y), defence,
				seen.Object->ID == now.Focus, values);
			if (focus < 0 || score > focus_score) {
				focus = index;
				focus_score = score;
			}
		}

		// The units shooting it: how soon they would kill a quarter of it, against how soon its building falls; and
		// whether one stands in its path.
		int64_t threat_rate = 0;
		bool blocked = false;
		for (Seen const & seen : threats) {
			int64_t rate = 0;
			for (Member const & member : members) {
				rate += Rate(seen.Object, member.Foot);
			}
			threat_rate += rate / (int64_t)members.size();
			if (focus >= 0 && AIArmy::Line_Distance(cx, cy, buildings[focus].X, buildings[focus].Y, seen.X, seen.Y) <= values.BlockCells) {
				blocked = true;
			}
		}
		int64_t wave_rate = 0;
		if (focus >= 0) {
			for (Member const & member : members) {
				wave_rate += Rate(member.Foot, buildings[focus].Object);
			}
		}
		int const quarter = AIArmy::Frames_To((int)((int64_t)hp * std::clamp(values.QuarterPercent, 0, 100) / 100), threat_rate);
		int const fall = focus >= 0 ? AIArmy::Frames_To(buildings[focus].Object->Strength, wave_rate) : 1000000000;
		bool const want_units = AIArmy::Want_Units(!threats.empty(), quarter, fall, blocked) || (focus < 0 && !threats.empty());
		int const mode = AIArmy::Next_Mode(now.Mode, want_units, Frame, now.ModeAt, values.ModeHold);
		if (mode != now.Mode) {
			AIArmy::Record & record = Edit(state);
			record.Switches++;
			AIArmy::Army & army = record.Now;
			AI_Log(house, "ARMYMODE army=%d from=%s to=%s why=%s quarter=%d fall=%d threats=%d buildings=%d members=%d at=%d,%d", army.Id,
				army.Mode == AIArmy::MODE_UNITS ? "units" : "buildings", mode == AIArmy::MODE_UNITS ? "units" : "buildings",
				mode == AIArmy::MODE_BUILDINGS ? (threats.empty() ? "no_threats" : "building_sooner") : (blocked ? "blocked" : (focus < 0 ? "no_building" : "quarter_first")),
				quarter >= 1000000000 ? -1 : quarter, fall >= 1000000000 ? -1 : fall, (int)threats.size(), (int)buildings.size(), (int)members.size(), cx, cy);
			army.Mode = mode;
			army.ModeAt = Frame;
			army.Switches++;
		}
		if (focus >= 0 && buildings[focus].Object->ID != now.Focus) {
			AIArmy::Army & army = Edit(state).Now;
			army.Focus = buildings[focus].Object->ID;
			army.AnchorX = buildings[focus].X;
			army.AnchorY = buildings[focus].Y;
			AI_Log(house, "ARMYFOCUS army=%d building=%s id=%d at=%d,%d score=%d mode=%d", army.Id, buildings[focus].Object->Class_Of()->Name(), army.Focus,
				army.AnchorX, army.AnchorY, focus_score, army.Mode);
		}

		// Orders: in the units mode each member takes the threat it scores best; in the buildings mode the focus (a member
		// that cannot hurt it takes the best threat). A member beyond the leash comes back; a probe is left alone.
		AIArmy::Army const & army = state.Record.Now;
		for (Member const & member : members) {
			FootClass * foot = member.Foot;
			if (army.Units[member.Index].Probe != 0 || AITacticsControl::Holds_Unit(house, foot)) {
				continue;
			}
			Cell const here = Cell_Of(foot);
			if (AISearch::Cell_Distance(here.X, here.Y, army.AnchorX, army.AnchorY) > values.LeashCells + values.ArriveCells) {
				Order(foot, army.AnchorX, army.AnchorY);
				continue;
			}
			if (!foot->Is_Weapon_Equipped()) {
				continue;
			}
			TechnoClass * target = NULL;
			if (army.Mode == AIArmy::MODE_BUILDINGS && focus >= 0 && Verses(foot, buildings[focus].Object) > 0) {
				target = buildings[focus].Object;
			} else {
				int best_score = 0;
				for (Seen const & seen : threats) {
					if (foot->May_Never_Hit_Target(seen.Object)) {
						continue;
					}
					int const verses = Verses(foot, seen.Object);
					if (verses <= 0) {
						continue;
					}
					int const score = AIArmy::Score(Worth(seen.Object) / 4, verses, Health(seen.Object), AIArmy::Straight(here.X, here.Y, seen.X, seen.Y), 0,
						foot->TarCom == seen.Object, values);
					if (target == NULL || score > best_score) {
						target = seen.Object;
						best_score = score;
					}
				}
				if (target == NULL && focus >= 0 && Verses(foot, buildings[focus].Object) > 0) {
					target = buildings[focus].Object;
				}
			}
			if (target != NULL) {
				Attack(foot, target);
			}
		}
	}

	// Fire from out of sight during the fight: part of the wave goes there, within its leash.
	void Probe(HouseClass const * house, HouseState & state, Cell const & from, AIArmy::Values const & values)
	{
		AIArmy::Army const & now = state.Record.Now;
		if (now.ProbeUntil >= 0 || AISearch::Cell_Distance(from.X, from.Y, now.AnchorX, now.AnchorY) > values.LeashCells) {
			return;
		}
		std::vector<Member> members = Sync(house, state);
		std::vector<std::pair<int, Member>> armed;
		for (Member const & member : members) {
			if (member.Foot->Is_Weapon_Equipped()) {
				Cell const here = Cell_Of(member.Foot);
				armed.push_back({ AISearch::Cell_Distance(here.X, here.Y, from.X, from.Y), member });
			}
		}
		std::stable_sort(armed.begin(), armed.end(), [](std::pair<int, Member> const & a, std::pair<int, Member> const & b) {
			return(a.first != b.first ? a.first < b.first : a.second.Foot->ID < b.second.Foot->ID);
		});
		int const count = AIArmy::Probe_Count((int)armed.size(), values.ProbePercent);
		if (count <= 0) {
			return;
		}
		AIArmy::Record & record = Edit(state);
		record.Probes++;
		AIArmy::Army & army = record.Now;
		army.ProbeUntil = Frame + values.ProbeTime;
		army.ProbeX = from.X;
		army.ProbeY = from.Y;
		for (int index = 0; index < count; index++) {
			army.Units[armed[index].second.Index].Probe = 1;
			Order(armed[index].second.Foot, from.X, from.Y);
		}
		AI_Log(house, "ARMYPROBE army=%d at=%d,%d sent=%d of=%d until=%d", army.Id, from.X, from.Y, count, (int)members.size(), army.ProbeUntil);
	}

	TechnoClass * Building_By_Id(int id)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			if (Buildings[index]->ID == id) {
				return(Buildings[index]);
			}
		}
		return(NULL);
	}

	TechnoClass * Raid_Target_By_Id(int id)
	{
		TechnoClass * building = Building_By_Id(id);
		if (building != NULL) {
			return(building);
		}
		for (int index = 0; index < Units.Count(); index++) {
			if (Units[index]->ID == id) {
				return(Units[index]);
			}
		}
		return(NULL);
	}

	int Ground_Count(TeamClass const * team)
	{
		int count = 0;
		for (FootClass const * foot = team->Member; foot != NULL; foot = foot->Member) {
			count += Breathing(foot) && foot->RTTI != RTTI_AIRCRAFT ? 1 : 0;
		}
		return(count);
	}

	// A known economic target for a raid (a refinery or a power plant of an enemy): the nearest to home, the first in
	// array order on a tie.
	BuildingClass * Economic_Target(HouseClass const * house)
	{
		Cell home;
		if (!AISearchControl::Home_Cell(house, home)) {
			return(NULL);
		}
		BuildingClass * best = NULL;
		int best_distance = 0;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * building = Buildings[index];
			if (!Known_Enemy(house, building) || Kind_Of(building) != AIArmy::KIND_ECONOMY) {
				continue;
			}
			Cell const cell = Cell_Of(building);
			int const distance = AIArmy::Straight(home.X, home.Y, cell.X, cell.Y);
			if (best == NULL || distance < best_distance) {
				best = building;
				best_distance = distance;
			}
		}
		return(best);
	}

	// A small team goes on its own toward a known economic target while the army gathers (one per army).
	bool Start_Raid(HouseClass * house, HouseState & state, TeamClass * team, AIArmy::Values const & values)
	{
		AIArmy::Record const & record = state.Record;
		if (record.Now.Phase != AIArmy::PHASE_HOME || record.RaidKey >= 0 || record.RaidArmy == record.Now.Id || values.RaidSize <= 0
			|| Ground_Count(team) > values.RaidSize) {
			return(false);
		}
		bool armed = false;
		for (FootClass const * foot = team->Member; foot != NULL; foot = foot->Member) {
			armed = armed || (Breathing(foot) && foot->Is_Weapon_Equipped());
		}
		// styles-2432 begin: the style's raid share, scaled by the level (stage 7), picks which armies raid (tested before
		// the walk over the buildings for a target; the result is the same, the walk is spared).
		if (armed && !AIPersonality::Raid_Turn(house, record.Now.Id)) {
			if (AI_Log_Changed(house, 14, record.Now.Id)) {
				AIPersonality::Note(house, AIPersonality::NOTE_RAID_SKIP);
				AI_Log(house, "STYLERAID army=%d team=%s key=%d share=%d then=join why=level_or_style", record.Now.Id, team->Class->Name(),
					team->AttackKey, AIPersonality::Raid_Share(house));
			}
			return(false);
		}
		// styles-2432 end
		BuildingClass * target = armed ? Economic_Target(house) : NULL;
		if (target == NULL) {
			return(false);
		}
		AIArmy::Record & edit = Edit(state);
		edit.RaidKey = team->AttackKey;
		edit.RaidTarget = target->ID;
		edit.RaidAt = Frame;
		edit.RaidArmy = edit.Now.Id;
		edit.Raids++;
		team->IsHasBeen = true;
		team->IsUnderStrength = false;
		Cell const at = Cell_Of(target);
		AI_Log(house, "ARMYRAID army=%d team=%s key=%d size=%d target=%s id=%d at=%d,%d", edit.Now.Id, team->Class->Name(), team->AttackKey,
			Ground_Count(team), target->Class->Name(), target->ID, at.X, at.Y);
		AI_Log_First_Attack(house);
		AIAttackControl::Team_Sent(team);
		for (FootClass * foot = team->Member; foot != NULL; foot = foot->Member) {
			if (Breathing(foot) && foot->Is_Weapon_Equipped()) {
				Attack(foot, target);
			}
		}
		return(true);
	}

	// tactics-2441: far-side economic target (harvester, refinery, or power plant) relative to the main wave's approach.
	TechnoClass * Far_Economic_Target(HouseClass const * house, AIArmy::Army const & army, TeamClass const * raid_team, Cell & out_cell)
	{
		Cell home(army.HomeX, army.HomeY);
		if (home.X <= 0 && home.Y <= 0 && !AISearchControl::Home_Cell(house, home)) {
			return(NULL);
		}
		int bx = army.TargetX;
		int by = army.TargetY;
		if (bx < 0 || by < 0) {
			int owner = -1;
			if (!Target_Of(house, bx, by, owner)) {
				bx = home.X;
				by = home.Y;
			}
		}
		FootClass const * leader = NULL;
		for (FootClass const * f = raid_team != NULL ? raid_team->Member : NULL; f != NULL; f = f->Member) {
			if (Breathing(f) && f->RTTI != RTTI_AIRCRAFT) {
				leader = f;
				break;
			}
		}
		int const zone = leader != NULL ? Foot_Movement_Zone(leader) : -1;
		auto reaches = [&](Cell const & c) {
			if (leader == NULL || zone < 0) {
				return(true);
			}
			Cell const near_c = Map.Nearby_Location(c, leader->TClass->Speed, zone, leader->TClass->MZone);
			return(near_c != CELL_NONE && AISearch::Cell_Distance(near_c.X, near_c.Y, c.X, c.Y) <= 6);
		};

		TechnoClass * best = NULL;
		int best_score = 0;
		Cell best_cell(0, 0);
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * b = Buildings[index];
			if (!Known_Enemy(house, b) || Kind_Of(b) != AIArmy::KIND_ECONOMY || Hidden(b, house)) {
				continue;
			}
			Cell const c = Cell_Of(b);
			if (!reaches(c)) {
				continue;
			}
			int const score = AITactics::Score_Far_Raid_Target(home.X, home.Y, bx, by, c.X, c.Y, false);
			if (best == NULL || score > best_score) {
				best = b;
				best_score = score;
				best_cell = c;
			}
		}
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass * u = Units[index];
			if (!Known_Enemy(house, u) || !u->Class->IsToHarvest || Hidden(u, house)) {
				continue;
			}
			Cell c = Cell_Of(u);
			if (AIKnowControl::Last_Seen_Cell(house, u, c) && c == CELL_NONE) {
				continue;
			}
			if (!reaches(c)) {
				continue;
			}
			int const score = AITactics::Score_Far_Raid_Target(home.X, home.Y, bx, by, c.X, c.Y, true);
			if (best == NULL || score > best_score) {
				best = u;
				best_score = score;
				best_cell = c;
			}
		}
		if (best != NULL) {
			out_cell = best_cell;
		}
		return(best);
	}

	// The raid's step: on toward its target; its script takes over when the target is gone or the raid time is over.
	void Raid_Step(HouseClass * house, HouseState & state, AIArmy::Values const & values)
	{
		AIArmy::Record const & record = state.Record;
		TeamClass * team = Team_By_Key(house, record.RaidKey);
		TechnoClass * target = Raid_Target_By_Id(record.RaidTarget);
		bool live = target != NULL && Known_Enemy(house, target) && !Hidden(target, house);
		Cell unseen_place = CELL_NONE;
		bool walk_to_place = false;
		if (live && target->RTTI != RTTI_BUILDING) {
			int const mark = AIVision::Mark_Frame(target, (int)house->HeapID);
			bool const in_sight = mark >= 0 && (int)Frame - mark <= Rule->Know.SeenNow;
			if (!in_sight && AIKnowControl::Last_Seen_Cell(house, target, unseen_place)) {
				if (unseen_place == CELL_NONE) {
					live = false;
				} else {
					walk_to_place = true;
					for (FootClass const * f = team != NULL ? team->Member : NULL; f != NULL; f = f->Member) {
						if (Breathing(f) && AISearch::Cell_Distance(Cell_Of(f).X, Cell_Of(f).Y, unseen_place.X, unseen_place.Y) <= 3) {
							live = false;
							break;
						}
					}
				}
			}
		}
		if (team == NULL || !live || Frame - record.RaidAt >= values.RaidTime) {
			AI_Log(house, "ARMYRAIDEND key=%d after=%d why=%s", record.RaidKey, Frame - record.RaidAt, team == NULL ? "team_gone" : (!live ? "target_gone" : "time"));
			AIArmy::Record & edit = Edit(state);
			edit.RaidKey = -1;
			edit.RaidTarget = -1;
			if (team != NULL) {
				Let_Go(house, std::vector<int>(1, team->AttackKey));
			}
			return;
		}
		for (FootClass * foot = team->Member; foot != NULL; foot = foot->Member) {
			if (Breathing(foot) && foot->Is_Weapon_Equipped() && !AITacticsControl::Holds_Unit(house, foot)) {
				if (walk_to_place) {
					Order(foot, unseen_place.X, unseen_place.Y);
				} else {
					Attack(foot, target);
				}
			}
		}
	}

	// styles-2432 begin: Hard's raid launched with the main wave (stage 7). When no raid went while the army gathered, its
	// smallest armed team of at most RaidSize ground units leaves the army as it leaves home and goes for a known economic
	// target. Teams are looked at in the order they joined; no random number.
	bool Raid_With_Wave(HouseClass * house, HouseState & state, AIArmy::Values const & values)
	{
		AIArmy::Record const & record = state.Record;
		AIArmy::Army const & now = record.Now;
		if (!AIPersonality::Raid_With_Wave(house) || record.RaidKey >= 0 || record.RaidArmy == now.Id || values.RaidSize <= 0
			|| now.Teams.size() < 2 || !AIPersonality::Raid_Turn(house, now.Id)) {
			return(false);
		}
		TeamClass * pick = NULL;
		int pick_size = 0;
		for (int key : now.Teams) {
			TeamClass * team = Team_By_Key(house, key);
			if (team == NULL || team->Class == NULL) {
				continue;
			}
			int const size = Ground_Count(team);
			bool armed = false;
			for (FootClass const * foot = team->Member; foot != NULL; foot = foot->Member) {
				armed = armed || (Breathing(foot) && foot->Is_Weapon_Equipped());
			}
			if (armed && size > 0 && size <= values.RaidSize && (pick == NULL || size < pick_size)) {
				pick = team;
				pick_size = size;
			}
		}
		Cell at(0, 0);
		TechnoClass * target = pick != NULL ? Far_Economic_Target(house, now, pick, at) : NULL;
		if (target == NULL) {
			return(false);
		}
		auto const held = std::find(record.Now.Teams.begin(), record.Now.Teams.end(), pick->AttackKey);
		if (held == record.Now.Teams.end()) {
			return(false);
		}
		AIArmy::Record & edit = Edit(state);
		edit.Now.Teams.erase(edit.Now.Teams.begin() + (held - record.Now.Teams.begin()));
		edit.RaidKey = pick->AttackKey;
		edit.RaidTarget = target->ID;
		edit.RaidAt = Frame;
		edit.RaidArmy = edit.Now.Id;
		edit.Raids++;
		AIPersonality::Note(house, AIPersonality::NOTE_RAID_WITH_WAVE);
		AI_Log(house, "ARMYRAID army=%d team=%s key=%d size=%d target=%s id=%d at=%d,%d with=wave side=far", edit.Now.Id,
			pick->Class->Name(), pick->AttackKey, pick_size, target->TClass->Name(), target->ID, at.X, at.Y);
		// Leave_Home sends the army's teams; this one has left it, so it is sent here.
		AIAttackControl::Team_Sent(pick);
		bool walk_to_place = false;
		if (target->RTTI != RTTI_BUILDING) {
			int const mark = AIVision::Mark_Frame(target, (int)house->HeapID);
			walk_to_place = mark < 0 || (int)Frame - mark > Rule->Know.SeenNow;
		}
		for (FootClass * foot = pick->Member; foot != NULL; foot = foot->Member) {
			if (Breathing(foot) && foot->Is_Weapon_Equipped()) {
				if (walk_to_place) {
					Order(foot, at.X, at.Y);
				} else {
					Attack(foot, target);
				}
			}
		}
		return(true);
	}
	// styles-2432 end

	// Does the house know or suspect the army's target to be cloaked? The search holds the base as found and possibly
	// cloaked, or a stealth generator of the enemy was seen near it.
	bool Cloaked_Target(HouseClass const * house, AIArmy::Army const & army, AIArmy::Values const & values)
	{
		AISearch::Record const * search = AISearchControl::Record_Of(house);
		if (search != NULL) {
			for (AISearch::Base const & base : search->Bases) {
				if (base.State == AISearch::BASE_CLOAKED && AISearch::Cell_Distance(base.X, base.Y, army.TargetX, army.TargetY) <= values.DefenceRadius) {
					return(true);
				}
			}
		}
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (!Known_Enemy(house, building)) {
				continue;
			}
			Cell const cell = Cell_Of(building);
			int const distance = AISearch::Cell_Distance(cell.X, cell.Y, army.TargetX, army.TargetY);
			if (building->Class->IsCloakGenerator && distance <= values.DefenceRadius + (int)building->Class->CloakRadiusInCells) {
				return(true);
			}
			// A building it found there that has vanished from its sight under a cloak.
			if (distance <= values.DefenceRadius && Hidden(building, house)) {
				return(true);
			}
		}
		return(false);
	}

	// Does one of the house's own sensor arrays cover the cell?
	bool Covered(HouseClass const * house, int x, int y)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building->House == house && building->IsActive && !building->IsInLimbo && building->Strength > 0 && building->Class->IsSensorArray
				&& building->Is_Powered_On()) {
				Cell const cell = Cell_Of(building);
				if (AISearch::Cell_Distance(cell.X, cell.Y, x, y) <= (int)building->Class->CloakRadiusInCells) {
					return(true);
				}
			}
		}
		return(false);
	}

	// Where the sensor deploys: reach cells short of the target toward its home rally point, or a spot beside that, outside the reach of
	// the armed enemy buildings seen (plus SensorSafe cells); the first such in a fixed order, else the plain spot.
	Cell Sensor_Spot(HouseClass const * house, AIArmy::Army const & army, int reach, AIArmy::Values const & values)
	{
		int hx = army.HomeX;
		int hy = army.HomeY;
		std::vector<Seen> buildings;
		std::vector<Seen> units;
		Known_Near(house, army.TargetX, army.TargetY, values.DefenceRadius + reach, -1, buildings, units);
		// The spot on the line, then 4 cells either side of it, then 8 (Route_Side's order).
		Cell first(0, 0);
		for (int index = 0; index < AIArmy::MAX_ROUTES; index++) {
			int x = 0;
			int y = 0;
			AIArmy::Stage_Point(hx, hy, army.TargetX, army.TargetY, reach, index, 4, x, y);
			x = std::clamp(x, 1, Map.Table_Side() - 2);
			y = std::clamp(y, 1, Map.Table_Side() - 2);
			if (index == 0) {
				first = Cell(x, y);
			}
			bool safe = true;
			for (Seen const & seen : buildings) {
				BuildingClass const * b = static_cast<BuildingClass const *>(seen.Object);
				if (AI_Building_Is_Armed(b) && AISearch::Cell_Distance(seen.X, seen.Y, x, y) <= Reach(seen.Object) + values.SensorSafe) {
					safe = false;
					break;
				}
			}
			if (safe) {
				return(Cell(x, y));
			}
		}
		return(first);
	}

	// The army's sensor: taken along (an idle one, else one ordered) when its target is (possibly) cloaked and no array
	// of the house covers it; it travels with the wave and deploys where its reach covers the target. A lost one is
	// replaced with the next army.
	void Sensor_Step(HouseClass * house, HouseState & state, AIArmy::Values const & values)
	{
		AIArmy::Record const & record = state.Record;
		AIArmy::Army const & army = record.Now;
		bool const live_army = army.Phase != AIArmy::PHASE_NONE;
		bool const need = values.Sensor != 0 && live_army && army.TargetX >= 0 && Cloaked_Target(house, army, values)
			&& !Covered(house, army.TargetX, army.TargetY);
		switch (record.SensorState) {
			case AIArmy::SENSOR_NONE:
			{
				if (!need || record.SensorArmy == army.Id) {
					return;
				}
				int const id = AIScoutControl::Take_Sensor(house, -1);
				AIArmy::Record & edit = Edit(state);
				edit.SensorArmy = army.Id;
				if (id >= 0) {
					edit.SensorState = AIArmy::SENSOR_HELD;
					edit.SensorId = id;
					edit.SensorX = -1;
					edit.SensorY = -1;
					edit.SensorTaken++;
					AI_Log(house, "ARMYSENSOR army=%d then=take id=%d how=idle target=%d,%d", army.Id, id, army.TargetX, army.TargetY);
					return;
				}
				int const type = AIScoutControl::Sensor_Type(house);
				if (type < 0) {
					AI_Log(house, "ARMYSENSOR army=%d then=none why=none_buildable target=%d,%d", army.Id, army.TargetX, army.TargetY);
					return;
				}
				edit.SensorState = AIArmy::SENSOR_WANTED;
				edit.SensorType = type;
				edit.SensorOrders++;
				AI_Log(house, "ARMYSENSOR army=%d then=order type=%s target=%d,%d", army.Id, UnitTypes[type]->Name(), army.TargetX, army.TargetY);
				return;
			}

			case AIArmy::SENSOR_WANTED:
				if (!need) {
					AI_Log(house, "ARMYSENSOR army=%d then=cancel why=%s", army.Id, live_army ? "not_needed" : "army_gone");
					Edit(state).SensorState = AIArmy::SENSOR_NONE;
					Edit(state).SensorType = -1;
				}
				return;

			case AIArmy::SENSOR_BUILT:
			{
				int const id = AIScoutControl::Take_Sensor(house, record.SensorId);
				if (id == -2) {
					return;	// still leaving its factory
				}
				AIArmy::Record & edit = Edit(state);
				if (id < 0) {
					edit.SensorState = AIArmy::SENSOR_NONE;
					edit.SensorId = -1;
					AI_Log(house, "ARMYSENSOR army=%d then=none why=built_unusable", army.Id);
					return;
				}
				edit.SensorState = AIArmy::SENSOR_HELD;
				edit.SensorX = -1;
				edit.SensorY = -1;
				edit.SensorTaken++;
				AI_Log(house, "ARMYSENSOR army=%d then=take id=%d how=built", army.Id, id);
				return;
			}

			case AIArmy::SENSOR_HELD:
			{
				FootClass * sensor = AIScoutControl::Sensor_Unit(house, record.SensorId);
				if (sensor == NULL) {
					AI_Log(house, "ARMYSENSOR army=%d then=lost id=%d", army.Id, record.SensorId);
					Edit(state).SensorState = AIArmy::SENSOR_NONE;
					Edit(state).SensorId = -1;
					return;
				}
				if (!live_army || (army.Id != record.SensorArmy && record.SensorArmy >= 0 && army.Phase != AIArmy::PHASE_HOME)) {
					AIScoutControl::Free_Sensor(house, record.SensorId, "army_gone");
					AI_Log(house, "ARMYSENSOR army=%d then=free id=%d why=army_gone", army.Id, record.SensorId);
					Edit(state).SensorState = AIArmy::SENSOR_NONE;
					Edit(state).SensorId = -1;
					return;
				}
				Cell const here = Cell_Of(sensor);
				bool const standing = sensor->NavCom == NULL && (sensor->Locomotion == NULL || !sensor->Locomotion->Is_Moving());
				if (army.Phase != AIArmy::PHASE_HOP && army.Phase != AIArmy::PHASE_FIGHT) {
					// With the wave: to the point of its first route.
					AIArmy::Unit unit;
					int x = 0;
					int y = 0;
					Point_Of(army, unit, values, x, y);
					if (standing && AISearch::Cell_Distance(here.X, here.Y, x, y) > values.ArriveCells) {
						Order(sensor, x, y);
					}
					return;
				}
				int const radius = AISearchControl::Sensor_Radius(sensor->TClass);
				int const reach = std::max(1, radius - values.SensorSpare);
				if (record.SensorX < 0) {
					Cell const spot = Sensor_Spot(house, army, reach, values);
					AIArmy::Record & edit = Edit(state);
					edit.SensorX = spot.X;
					edit.SensorY = spot.Y;
					AI_Log(house, "ARMYSENSOR army=%d then=go id=%d spot=%d,%d target=%d,%d reach=%d", army.Id, record.SensorId, spot.X, spot.Y, army.TargetX,
						army.TargetY, radius);
					Order(sensor, spot.X, spot.Y);
					return;
				}
				if (AISearch::Cell_Distance(here.X, here.Y, army.TargetX, army.TargetY) > radius - 1) {
					if (standing) {
						Order(sensor, record.SensorX, record.SensorY);
					}
					return;
				}
				int const done = AIScoutControl::Deploy_Sensor(house, record.SensorId, army.TargetX, army.TargetY, radius - 1);
				if (done == 0) {
					return;
				}
				AIArmy::Record & edit = Edit(state);
				edit.SensorState = AIArmy::SENSOR_NONE;
				edit.SensorId = -1;
				if (done > 0) {
					edit.SensorDeploys++;
					AI_Log(house, "ARMYSENSOR army=%d then=deploy id=%d at=%d,%d target=%d,%d", army.Id, sensor->ID, here.X, here.Y, army.TargetX, army.TargetY);
				} else {
					AI_Log(house, "ARMYSENSOR army=%d then=free id=%d why=cannot_deploy", army.Id, sensor->ID);
				}
				return;
			}

			default:
				Edit(state).SensorState = AIArmy::SENSOR_NONE;
				return;
		}
	}

	void Update(HouseClass * house, HouseState & state, AIArmy::Values const & values)
	{
		std::vector<Member> members = Sync(house, state);
		AIArmy::Army const & now = state.Record.Now;
		if (members.empty()) {
			// Every ground unit is gone: the teams still held (none, or only members in limbo) go as they are.
			AI_Log(house, "ARMYEND army=%d phase=%d teams=%d why=no_ground_units", now.Id, now.Phase, (int)now.Teams.size());
			Release(house, state, members, values, "empty");
			return;
		}
		int const count = (int)members.size();
		Note_Arrivals(state, members, values);
		// learn-2431: which crossing the army takes on its way.
		if (now.Phase == AIArmy::PHASE_MARCH || now.Phase == AIArmy::PHASE_WAIT || now.Phase == AIArmy::PHASE_HOP) {
			std::vector<FootClass *> feet;
			for (Member const & member : members) {
				feet.push_back(member.Foot);
			}
			AILearnControl::Army_Step(house, now, feet.data(), (int)feet.size());
		}
		switch (now.Phase) {
			case AIArmy::PHASE_HOME:
				if (AIArmy::Home_Due(now, Frame, count, values)) {
					if (now.LeaveAt < 0) {
						int wait = 0;
						int tx = 0;
						int ty = 0;
						int owner = -1;
						int belief = 0;
						char const * why = "";
						if (Target_Of(house, tx, ty, owner, &belief, &why)) {
							int const wave = Wave_Value(members);
							if (AIArmy::News_Wait(now, wave, belief, Frame, AIAttackControl::Deadline_Ahead(house), values)) {
								wait = values.NewsWait;
								Edit(state).Now.NewsWaited = 1;
								AI_Log(house, "ARMYNEWS army=%d target=%d,%d belief=%d value=%d then=wait_one_more until=%d", now.Id, tx, ty, belief, wave,
									Frame + wait);
							}
						}
						wait += AILearnControl::Home_Wait(house, now);	// learn-2431: around an expected attack; no other crossing
						Edit(state).Now.LeaveAt = Frame + wait + (now.GoNow != 0 || values.JitterFrames <= 0 ? 0 : Random_Pick(0, values.JitterFrames));
					}
					if (Frame >= state.Record.Now.LeaveAt || state.Record.Now.GoNow != 0) {
						// tactics-2441: hold at home up to AISuperWaveHold frames when an offensive superweapon is nearly charged.
						if (state.Record.Now.GoNow == 0) {
							int tx = state.Record.Now.TargetX;
							int ty = state.Record.Now.TargetY;
							int owner = -1;
							if (tx < 0 && Target_Of(house, tx, ty, owner)) {
								Edit(state).Now.TargetX = tx;
								Edit(state).Now.TargetY = ty;
							}
							if (AITacticsControl::Wave_Hold(house, state.Record.Now.Id, AIArmy::PHASE_HOME, tx, ty, false)) {
								Order_All(state, members, values, true);
								return;
							}
						}
						// styles-2432: Hard's raid leaves with the wave; the army keeps the rest.
						if (Raid_With_Wave(house, state, values)) {
							members = Sync(house, state);
							if (members.empty()) {
								Release(house, state, members, values, "empty");
								return;
							}
						}
						Leave_Home(house, state, members, values);
						return;
					}
				}
				Order_All(state, members, values, true);
				return;

			case AIArmy::PHASE_MARCH:
				if (AIArmy::Stage_Due(now, Frame, count, values)) {
					// learn-2431: the point at another crossing is reached: on to the staging points.
					if (AILearnControl::Via_Reached(house, Edit(state).Now)) {
						AIArmy::New_Point(Edit(state).Now, AIArmy::PHASE_MARCH, Frame);
						Order_All(state, members, values, false);
						return;
					}
					bool const early = now.Shot == AIArmy::SHOT_EARLY;
					if (now.LeaveAt < 0) {
						Edit(state).Now.LeaveAt = Frame + (early || values.JitterFrames <= 0 ? 0 : Random_Pick(0, values.JitterFrames));
					}
					if (Frame >= state.Record.Now.LeaveAt) {
						if (early) {
							Edit(state).Early++;
						}
						Check(house, state, members, values, early ? "shot_at" : (AIArmy::Arrived_Enough(AIArmy::Arrived_Count(now.Units), count,
							values.ArrivePercent) ? "arrived" : "timeout"));
						return;
					}
				}
				Order_All(state, members, values, true);
				return;

			case AIArmy::PHASE_WAIT:
			{
				// The decisions are AIArmy::Wait_Step and AIArmy::Turn_Away (tests/aiarmy).
				int step = AIArmy::Wait_Step(now, Frame, values);
				if (step == AIArmy::STEP_RECHECK) {
					Check(house, state, members, values, "reinforced");
					if (state.Record.Now.Phase != AIArmy::PHASE_WAIT) {
						return;
					}
					step = AIArmy::Wait_Step(state.Record.Now, Frame, values);
				}
				if (step == AIArmy::STEP_SHOT || step == AIArmy::STEP_TIMEOUT) {
					bool const shot = step == AIArmy::STEP_SHOT;
					char const * why = shot ? "shot_at" : "outmatched";
					int const wave = Wave_Value(members);
					int other = -1;
					int other_defence = 0;
					if (AIArmy::Turn_Away(state.Record.Now, shot, true, values) == AIArmy::TURN_RETARGET) {
						other = Other_Target(house, state, values, wave, other_defence);
					}
					switch (AIArmy::Turn_Away(state.Record.Now, shot, other >= 0, values)) {
						case AIArmy::TURN_RETARGET:
							Retarget(house, state, members, values, wave, other, other_defence);
							return;
						case AIArmy::TURN_HOME:
							Retreat(house, state, members, values, why);
							return;
						default:
							Give_Up(house, state, members, why);
							return;
					}
				}
				Order_All(state, members, values, true);
				return;
			}

			case AIArmy::PHASE_HOP:
			{
				bool const engaged = AIArmy::Engaged(now, Frame, values);
				if (engaged || now.Hops <= 0) {
					Begin_Fight(house, state, members, values, engaged ? "engaged" : "reached");
					Fight(house, state, members, values);
					return;
				}
				if (AIArmy::Hop_Due(now, Frame, count, values)) {
					if (now.Hop >= now.Hops) {
						Begin_Fight(house, state, members, values, "reached");
						Fight(house, state, members, values);
						return;
					}
					int const arrived = AIArmy::Arrived_Count(now.Units);
					int const spread = AIArmy::Spread(now.Units);
					AIArmy::Army & army = Edit(state).Now;
					army.Hop++;
					AIArmy::New_Point(army, AIArmy::PHASE_HOP, Frame);
					AI_Log(house, "ARMYHOP army=%d hop=%d of=%d present=%d members=%d spread=%d", army.Id, army.Hop, army.Hops, arrived, count, spread);
					Order_All(state, members, values, false);
					return;
				}
				Order_All(state, members, values, true);
				return;
			}

			case AIArmy::PHASE_FIGHT:
				Fight(house, state, members, values);
				return;

			default:
				return;
		}
	}

	// The ARMY record of the memory block.
	void Write_Record(HouseClass const * house, AIBlock::Writer & out)
	{
		HouseState const * state = State_Of(house);
		AIArmy::Write(state != NULL ? state->Record : AIArmy::Record{}, out);
	}

	void Read_Record(HouseClass * house, AIBlock::Reader & in)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			AIArmy::Read(state->Record, in);
			state->Dirty = true;
		}
	}

	void Clear_Record(HouseClass * house)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			*state = HouseState{};
		}
	}

	uint32_t Digest_Record(HouseClass const * house)
	{
		HouseState * state = State_Of(house);
		if (state == NULL) {
			return(0);
		}
		if (state->Dirty) {
			state->Digest = AIArmy::Digest(state->Record);
			state->Dirty = false;
		}
		return(state->Digest);
	}

	bool const Registered = AIMemory::Register({ AIBlock::Tag('A', 'R', 'M', 'Y'), Write_Record, Read_Record, Clear_Record, Digest_Record });
}


bool AIArmyControl::Runs(HouseClass const * house)
{
	return(Registered && State_Of(house) != NULL && AIFix::New_Army(house));
}


bool AIArmyControl::Gathers(TeamClass const * team)
{
	if (team == NULL || team->AttackKey < 0 || team->House == NULL || !Runs(team->House)) {
		return(false);
	}
	return(AIArmy::Holds(State_Of(team->House)->Record.Now, team->AttackKey));
}


bool AIArmyControl::Gathers_Home(TeamClass const * team)
{
	if (team == NULL || team->AttackKey < 0 || team->House == NULL || !Runs(team->House)) {
		return(false);
	}
	return(AIArmy::Gathers_Home(State_Of(team->House)->Record.Now, team->AttackKey));
}


bool AIArmyControl::Release_Unit(FootClass * foot)
{
	if (!Breathing(foot) || !Gathers_Home(foot->Team) || Ground_Count(foot->Team) < 2) {
		return(false);
	}
	TeamClass * team = foot->Team;
	HouseState & state = *State_Of(team->House);
	// The team was full when it joined and counts as launched, so it neither recruits nor waits for another in its place.
	team->Remove(foot);
	foot->Assign_Destination(NULL);	// no longer to the rally point
	AIArmy::Drop_Unit(Edit(state).Now, foot->ID);
	AI_Log(team->House, "ARMYUNITOUT army=%d team=%s key=%d unit=%s id=%d team_left=%d army_left=%d", state.Record.Now.Id, team->Class->Name(),
		team->AttackKey, foot->TClass->Name(), foot->ID, team->Total, (int)state.Record.Now.Units.size());
	return(true);
}


bool AIArmyControl::Holds(TeamClass const * team)
{
	if (team == NULL || team->AttackKey < 0 || team->House == NULL || !Runs(team->House)) {
		return(false);
	}
	AIArmy::Record const & record = State_Of(team->House)->Record;
	return(AIArmy::Holds(record.Now, team->AttackKey) || record.RaidKey == team->AttackKey);
}


bool AIArmyControl::Soldier_Steps_Off(TeamClass const * team)
{
	return(Holds(team));
}


bool AIArmyControl::Wave_Near_Commit(HouseClass const * house, int max_frames, int & army_id, int & tx, int & ty)
{
	army_id = -1;
	tx = -1;
	ty = -1;
	if (!Runs(house) || max_frames <= 0) {
		return(false);
	}
	HouseState const & state = *State_Of(house);
	AIArmy::Army const & now = state.Record.Now;
	if (now.Phase == AIArmy::PHASE_NONE || now.Units.empty()) {
		return(false);
	}
	army_id = now.Id;
	tx = now.TargetX;
	ty = now.TargetY;
	AIArmy::Values const values = Values_For(house, state.Record);
	int const count = (int)now.Units.size();
	if (now.Phase == AIArmy::PHASE_HOME) {
		if (now.GoNow != 0) {
			return(false);
		}
		if (tx < 0 || ty < 0) {
			int owner = -1;
			if (!Target_Of(house, tx, ty, owner)) {
				return(false);
			}
		}
		if (now.LeaveAt >= 0) {
			return(now.LeaveAt - (int)Frame <= max_frames);
		}
		if (AIArmy::Home_Due(now, (int)Frame, count, values)) {
			return(true);
		}
		if (count < std::max(2, values.FightMin)) {
			return(false);
		}
		int const near_window = std::min(max_frames, 150);
		bool const arrived_enough = AIArmy::Arrived_Enough(AIArmy::Arrived_Count(now.Units), count, values.ArrivePercent);
		return((arrived_enough && (int)Frame - now.Made + near_window >= values.JoinWait)
			|| (int)Frame - now.PhaseAt + near_window >= values.HomeWait);
	}
	if (now.Phase == AIArmy::PHASE_MARCH) {
		return(tx >= 0 && ty >= 0);
	}
	return(false);
}


bool AIArmyControl::Join(TeamClass * team)
{
	if (team == NULL || team->House == NULL || !Runs(team->House)) {
		return(false);
	}
	HouseClass * house = team->House;
	HouseState & state = *State_Of(house);
	if (AIArmy::Holds(state.Record.Now, team->AttackKey) || state.Record.RaidKey == team->AttackKey) {
		return(true);
	}
	if (!Is_Attack_Team(team) || team->AttackKey < 0 || Has_Aircraft(team->Class) || team->Total <= 0 || !Has_Ground_Member(team)) {
		return(false);
	}
	AIArmy::Values const values = Values_For(house, state.Record);
	// styles-2432 begin (review M2): the level scales Guerrilla's signature down ("an Easy Guerrilla still raids, less
	// often"): only the raid share of its small teams, picked by their saved keys in order, leave alone; the rest go on
	// into the army like any team. A classic seat, or a share of 100, keeps every small team leaving alone.
	bool guerrilla_alone = house->Personality == AIP_GUERRILLA && Ground_Count(team) <= values.RaidSize;
	if (guerrilla_alone && AIPersonality::From_Rules(house) && !AIStyles::Leaves_Alone(team->AttackKey, AIPersonality::Raid_Share(house))) {
		guerrilla_alone = false;
		if (AI_Log_Changed(house, 12, team->AttackKey)) {
			AIPersonality::Note(house, AIPersonality::NOTE_RAID_SKIP);
			AI_Log(house, "STYLERAID team=%s key=%d size=%d share=%d then=join why=guerrilla_level", team->Class->Name(), team->AttackKey,
				Ground_Count(team), AIPersonality::Raid_Share(house));
		}
	}
	// styles-2432 end
	// Guerrilla's raid teams do not gather: a small team leaves on its own, as before.
	if (guerrilla_alone) {	// styles-2432: was the Guerrilla and size test, now in guerrilla_alone
		AI_Log(house, "ARMYSTYLE team=%s key=%d size=%d then=leave_alone why=guerrilla_raid", team->Class->Name(), team->AttackKey, Ground_Count(team));
		return(false);
	}
	// While the army gathers at home, one small team goes on its own toward a known economic target.
	if (Start_Raid(house, state, team, values)) {
		return(true);
	}
	if (AIArmy::Fight_Yields(state.Record.Now, Frame, values)) {
		// The army has fought FightMin frames at its target: its teams' scripts take over, and this team makes the next army.
		std::vector<Member> fighting = Sync(house, state);
		Release(house, state, fighting, values, "next_wave");
	}
	AIArmy::Army const & now = state.Record.Now;
	if (now.Phase == AIArmy::PHASE_MARCH || now.Phase == AIArmy::PHASE_HOP || now.Phase == AIArmy::PHASE_FIGHT) {
		// The army is on its way: a team that would trail it waits at home and makes the next army when this one has
		// arrived. Only an army that waits outmatched at its staging point takes the next team.
		if (AI_Log_Due(house, 1, 450)) {
			AI_Log(house, "ARMYQUEUE team=%s key=%d size=%d army=%d why=%s", team->Class->Name(), team->AttackKey, team->Total, now.Id,
				now.Phase == AIArmy::PHASE_HOP ? "last_leg" : (now.Phase == AIArmy::PHASE_FIGHT ? "fighting" : "marching"));
		}
		return(true);
	}
	// styles-2432 begin: the level's wave cap (stage 7, Easy "one at a time, smaller"): a team that would overfill the
	// gathering wave waits at home and makes the next one.
	if ((now.Phase == AIArmy::PHASE_HOME || now.Phase == AIArmy::PHASE_WAIT)
		&& AIStyles::Wave_Full(AIPersonality::Wave_Cap(house), (int)now.Units.size(), Ground_Count(team))) {
		if (AI_Log_Changed(house, 15, now.Id)) {
			AIPersonality::Note(house, AIPersonality::NOTE_WAVE_FULL);
			AI_Log(house, "STYLEWAVE army=%d team=%s key=%d size=%d have=%d cap=%d then=next_wave", now.Id, team->Class->Name(), team->AttackKey,
				Ground_Count(team), (int)now.Units.size(), AIPersonality::Wave_Cap(house));
		}
		return(true);
	}
	// styles-2432 end
	if (now.Phase != AIArmy::PHASE_NONE && (int)now.Teams.size() >= AIArmy::MAX_TEAMS) {
		return(false);
	}

	if (now.Phase == AIArmy::PHASE_NONE) {
		int tx = 0;
		int ty = 0;
		int owner = -1;
		Cell home;
		if (!Target_Of(house, tx, ty, owner) || !AISearchControl::Home_Cell(house, home)) {
			return(false);
		}
		AIArmy::Record & record = Edit(state);
		AIArmy::Army army;
		army.Id = record.NextId++;
		army.Made = Frame;
		army.TargetX = tx;
		army.TargetY = ty;
		army.TargetOwner = owner;
		if (record.GoNextAt >= 0 && Frame - record.GoNextAt <= UPDATE_PERIOD * 2) {
			army.GoNow = std::max(1, (int)Frame);	// ai-567: the frame of the ask, for the short gather
		}
		record.GoNextAt = -1;
		int hx = 0;
		int hy = 0;
		AIArmy::Toward(home.X, home.Y, tx, ty, values.HomeDistance, hx, hy);
		if (values.Jitter > 0) {
			hx += Random_Pick(-values.Jitter, values.Jitter);
			hy += Random_Pick(-values.Jitter, values.Jitter);
		}
		FootClass const * leader = NULL;
		bool soldiers = false;
		for (FootClass const * foot = team->Member; foot != NULL; foot = foot->Member) {
			if (Breathing(foot) && foot->RTTI != RTTI_AIRCRAFT) {
				leader = leader != NULL ? leader : foot;
				soldiers = soldiers || Hurt_By_Tiberium(foot);
			}
		}
		Cell const rally = Pick_Point(leader, hx, hy, soldiers);
		army.HomeX = rally.X;
		army.HomeY = rally.Y;
		AIArmy::New_Point(army, AIArmy::PHASE_HOME, Frame);
		record.Now = army;
		AI_Log(house, "ARMY begin army=%d rally=%d,%d target=%d,%d owner=%d home=%d,%d style=%s join_wait=%d home_wait=%d%s", army.Id, army.HomeX,
			army.HomeY, tx, ty, owner, home.X, home.Y, AIPersonality::Of(house).Name, values.JoinWait, values.HomeWait, army.GoNow != 0 ? " go=deadline" : "");
	}

	AIArmy::Army & army = Edit(state).Now;
	army.Teams.push_back(team->AttackKey);
	// The team counts as launched: no other team draws its units, the defence keeps them, and it never dissolves unfilled.
	team->IsHasBeen = true;
	team->IsUnderStrength = false;
	AI_Log(house, "ARMYJOIN army=%d team=%s key=%d size=%d teams=%d phase=%d", army.Id, team->Class->Name(), team->AttackKey, team->Total,
		(int)army.Teams.size(), army.Phase);
	if (army.Phase == AIArmy::PHASE_WAIT) {
		// The army left home before: the team leaves home now, toward its staging point (stage 3's record and log).
		AI_Log_First_Attack(house);
		AIAttackControl::Team_Sent(team);
	}
	std::vector<Member> members = Sync(house, state);
	Order_All(state, members, values, false);
	return(true);
}


bool AIArmyControl::Took_Damage(TeamClass * team, FootClass * unit, TechnoClass * source)
{
	if (!Holds(team)) {
		return(false);
	}
	HouseClass * house = team->House;
	if (source == NULL || source->House == NULL || unit == NULL
		|| !AIBase::Active_Enemy_Owner(house->Is_Ally(source->House), source->House->Class != NULL && source->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL)) {
		return(true);
	}
	HouseState & state = *State_Of(house);
	AIArmy::Values const values = Values_Now();
	if (state.Record.RaidKey == team->AttackKey) {
		return(true);	// A raid keeps to its economic target.
	}
	AIArmy::Army const & now = state.Record.Now;
	if (now.Phase == AIArmy::PHASE_FIGHT) {
		Edit(state).Now.HitAt = Frame;
		Edit(state).Now.HitBy = source->ID;
		if (source->RTTI != RTTI_AIRCRAFT && !AIDefend::Shooter_Seen(source, house)) {
			Probe(house, state, Cell_Of(source), values);
		}
		return(true);
	}
	// At home the base defence answers; on the last leg the hit begins the fight at the next step.
	AIArmy::Record & record = Edit(state);
	AIArmy::Army & army = record.Now;
	army.HitAt = Frame;
	army.HitBy = source->ID;
	if (army.Phase != AIArmy::PHASE_MARCH && army.Phase != AIArmy::PHASE_WAIT) {
		return(true);
	}
	Cell const at = Cell_Of(unit);
	Cell const from = Cell_Of(source);
	// Seen before its shot marked it (every hit marks the shooter as known, AIVision::Note_Attacker).
	bool const seen = source->RTTI != RTTI_AIRCRAFT && AIDefend::Shooter_Seen(source, house);
	bool const close = AISearch::Cell_Distance(at.X, at.Y, from.X, from.Y) <= values.AnswerCells;
	// Is the shooter answered last still fought? A member still has it as its target (dead, it is no one's target; beyond
	// the leash, the step recalled the member).
	bool last_engaged = false;
	if (army.AnswerBy >= 0) {
		for (int key : army.Teams) {
			TeamClass const * held = Team_By_Key(house, key);
			for (FootClass const * foot = held != NULL ? held->Member : NULL; foot != NULL && !last_engaged; foot = foot->Member) {
				last_engaged = Breathing(foot) && foot->TarCom != NULL && foot->TarCom->ID == army.AnswerBy;
			}
		}
	}
	// Does the hit unit stand at its staging point (arrived, or within AnswerCells of it)?
	bool near_point = false;
	for (AIArmy::Unit const & entry : army.Units) {
		if (entry.Id != unit->ID) {
			continue;
		}
		int x = 0;
		int y = 0;
		Point_Of(army, entry, values, x, y);
		near_point = entry.Arrived >= 0 || AISearch::Cell_Distance(at.X, at.Y, x, y) <= values.AnswerCells;
		break;
	}
	bool const due = AIArmy::Answer_Due(army, Frame, source->ID, last_engaged, values);
	int const reaction = AIArmy::Hit_Reaction(army.Phase, seen, close, due, near_point);
	if (reaction == AIArmy::HIT_ANSWER) {
		// Answer: every armed member near the hit unit takes the shooter; it keeps it while the army is shot at and the
		// shooter stays within the leash of the member, then returns to its point (Order_All, AIArmy::Keep_Target).
		int answered = 0;
		for (int key : std::vector<int>(army.Teams)) {
			TeamClass * held = Team_By_Key(house, key);
			for (FootClass * foot = held != NULL ? held->Member : NULL; foot != NULL; foot = foot->Member) {
				if (!Breathing(foot) || foot->RTTI == RTTI_AIRCRAFT || !foot->Is_Weapon_Equipped() || foot->May_Never_Hit_Target(source)) {
					continue;
				}
				Cell const here = Cell_Of(foot);
				if (AISearch::Cell_Distance(here.X, here.Y, at.X, at.Y) > values.AnswerCells) {
					continue;
				}
				foot->Assign_Mission(MISSION_ATTACK);
				foot->Assign_Target(source);
				answered++;
			}
		}
		if (answered > 0) {
			army.AnswerAt = Frame;
			army.AnswerBy = source->ID;
			record.Answers++;
			AI_Log(house, "ARMYANSWER army=%d by=%s id=%d at=%d,%d members=%d phase=%d", army.Id, source->Class_Of()->Name(), source->ID, from.X, from.Y,
				answered, army.Phase);
		}
		return(true);
	}
	int const shot = reaction == AIArmy::HIT_EARLY ? AIArmy::SHOT_EARLY : (reaction == AIArmy::HIT_RETREAT ? AIArmy::SHOT_RETREAT : AIArmy::SHOT_NONE);
	if (shot == AIArmy::SHOT_NONE || army.Shot == shot) {
		return(true);
	}
	army.Shot = shot;
	AI_Log(house, "ARMYSHOT army=%d by=%s id=%d at=%d,%d seen=%d dist=%d then=%s", army.Id, source->Class_Of()->Name(), source->ID, from.X, from.Y,
		seen ? 1 : 0, AISearch::Cell_Distance(at.X, at.Y, from.X, from.Y), army.Shot == AIArmy::SHOT_EARLY ? "leave_early" : "turn_away");
	return(true);
}


void AIArmyControl::House_AI(HouseClass * house)
{
	if (house == NULL || house->IsDefeated || !Runs(house)) {
		return;
	}
	HouseState & state = *State_Of(house);
	AIArmy::Army const & now = state.Record.Now;
	bool const due = (Frame + (int)house->HeapID) % UPDATE_PERIOD == 0;
	if (due && (now.Phase != AIArmy::PHASE_NONE || state.Record.RaidKey >= 0 || state.Record.SensorState != AIArmy::SENSOR_NONE)) {
		AIArmy::Values const values = Values_For(house, state.Record);
		if (state.Record.RaidKey >= 0) {
			Raid_Step(house, state, values);
		}
		Sensor_Step(house, state, values);
	}
	if (state.Record.Now.Phase == AIArmy::PHASE_NONE) {
		return;
	}
	// ai-567: off the update rhythm only once the deadline's short gather is over (it leaves on that frame).
	if (!due && (state.Record.Now.GoNow == 0 || Frame - state.Record.Now.GoNow < Values_Now().DeadlineGather)) {
		return;
	}
	Update(house, state, Values_For(house, state.Record));
}


bool AIArmyControl::Sensor_Request(HouseClass * house, int & type)
{
	if (house == NULL || !Runs(house)) {
		return(false);
	}
	AIArmy::Record const & record = State_Of(house)->Record;
	if (record.SensorState != AIArmy::SENSOR_WANTED || record.SensorType < 0 || record.SensorType >= UnitTypes.Count()) {
		return(false);
	}
	UnitTypeClass const * wanted = UnitTypes[record.SensorType];
	if (wanted == NULL || !AIScoutControl::Can_Order(house, wanted, true) || wanted->Cost_Of(house) > house->Available_Money()) {
		return(false);
	}
	FactoryClass const * factory = house->Fetch_Factory(RTTI_UNIT);
	if (factory != NULL && factory->Get_Object() != NULL && factory->Get_Object()->TClass == wanted) {
		return(false);
	}
	type = record.SensorType;
	return(true);
}


bool AIArmyControl::Sensor_Built(HouseClass * house, TechnoClass * product)
{
	if (house == NULL || product == NULL || product->RTTI != RTTI_UNIT || !Runs(house)) {
		return(false);
	}
	HouseState & state = *State_Of(house);
	if (state.Record.SensorState != AIArmy::SENSOR_WANTED || product->TClass->Fetch_Heap_ID() != state.Record.SensorType) {
		return(false);
	}
	FootClass * foot = (FootClass *)product;
	foot->IsTeamRecruitable = false;
	foot->IsAutocreateRecruitable = false;
	AIArmy::Record & edit = Edit(state);
	edit.SensorState = AIArmy::SENSOR_BUILT;
	edit.SensorId = product->ID;
	edit.SensorType = -1;
	AI_Log(house, "ARMYSENSOR army=%d then=built id=%d unit=%s", edit.Now.Id, product->ID, product->TClass->Name());
	return(true);
}


void AIArmyControl::Deadline(HouseClass * house)
{
	if (house == NULL || !Runs(house)) {
		return;
	}
	HouseState & state = *State_Of(house);
	if (state.Record.Now.Phase == AIArmy::PHASE_HOME) {
		Edit(state).Now.GoNow = std::max(1, (int)Frame);	// ai-567: the frame of the ask, for the short gather
		AI_Log(house, "ARMYDEADLINE army=%d then=leave_home gather=%d", state.Record.Now.Id, Values_Now().DeadlineGather);
	} else if (state.Record.Now.Phase == AIArmy::PHASE_NONE) {
		Edit(state).GoNextAt = Frame;
		AI_Log(house, "ARMYDEADLINE army=none then=next_army_leaves");
	}
}


void AIArmyControl::Summary(HouseClass const * house, char * buffer, int size)
{
	if (buffer == NULL || size <= 0) {
		return;
	}
	buffer[0] = '\0';
	if (!Runs(house)) {
		return;
	}
	AIArmy::Record const & record = State_Of(house)->Record;
	std::vector<int> sizes;
	std::vector<int> present;
	std::vector<int> spreads;
	for (AIArmy::Done const & done : record.History) {
		sizes.push_back(done.Size);
		present.push_back(done.Present);
		if (done.Spread >= 0) {
			spreads.push_back(done.Spread);
		}
	}
	std::snprintf(buffer, (size_t)size, "sent=%d waves=%d median_sent=%d median_present=%d median_spread=%d switches=%d checks=%d waits=%d answers=%d early=%d retreats=%d retargets=%d probes=%d raids=%d sensor_orders=%d sensor_taken=%d sensor_deploys=%d caps=%d open_phase=%d",
		record.Sent, (int)record.History.size(), AIArmy::Median(sizes), AIArmy::Median(present), AIArmy::Median(spreads), record.Switches, record.Checks,
		record.Waits, record.Answers, record.Early, record.Retreats, record.Retargets, record.Probes, record.Raids, record.SensorOrders, record.SensorTaken,
		record.SensorDeploys, record.Caps, record.Now.Phase);
}
