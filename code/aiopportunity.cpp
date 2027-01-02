/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aiopportunity.h"

#include "_astar.h"
#include "_map.h"
#include "_rules.h"
#include "astar.h"
#include "aibase.h"
#include "aiblock.h"
#include "aiarmyctl.h"
#include "aidefend.h"
#include "aifix.h"
#include "ailog.h"
#include "aimemory.h"
#include "aipersonality.h"
#include "aitacticsctl.h"
#include "aiveinthreat.h"
#include "aivision.h"
#include "anim.h"
#include "animtype.h"
#include "building.h"
#include "ccrand.h"
#include "builtype.h"
#include "cell.h"
#include "cheats.h"
#include "foot.h"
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
#include "techno.h"
#include "techtype.h"
#include "team.h"
#include "unit.h"
#include "_weapon.h"
#include "bullettype.h"
#include "unittype.h"
#include "vein.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

namespace
{
	constexpr int SLOTS = AIVision::HOUSE_SLOTS;

	constexpr int CLIFF_PERIOD = TICKS_PER_SECOND * 60;
	constexpr int CLIFF_GIVE_UP = TICKS_PER_SECOND * 150;
	/*
	**	Whether each playing style brings cliffs down for a shortcut, and not only when a cliff
	**	is the only route, in the order of AIPersonalityIndex. The defensive styles do not
	**	open new ways into the map.
	*/
	struct StyleType {
		bool Cliffs;
	};
	StyleType const Styles[] = {
		{true},		// Balanced
		{true},		// Rusher
		{false},	// Turtle
		{true},		// Guerrilla
		{true},		// Steamroller
		{false},	// Urbanist
	};

	StyleType const & Style_Of(HouseClass const * house)
	{
		int index = house->Personality;
		if (index < 0 || index >= (int)(sizeof(Styles) / sizeof(Styles[0]))) {
			index = 0;
		}
		return(Styles[index]);
	}

	// aifair-3602: veinholes one house keeps a record of, and how often it looks.
	constexpr int MAX_HOLES = 8;
	constexpr int VEIN_PERIOD = 150;
	constexpr int CH_VEIN_WAIT = 28;	// AI_Log_Changed channel of the VEINHOLE_WAIT line

	struct HouseStateType {
		int NextCliff = 0;
		Cell CliffCell = Cell(0, 0);
		int CliffStarted = 0;
		int NextVein = 0;
		AIVeinThreat::Threat Veins[MAX_HOLES];
	};
	HouseStateType State[SLOTS];

	std::vector<Cell> Cliffs;
	bool CliffsScanned = false;
	int LastFrame = 0;

	void Reset_All(void)
	{
		for (int slot = 0; slot < SLOTS; slot++) {
			State[slot] = HouseStateType();
		}
		Cliffs.clear();
		CliffsScanned = false;
	}

	inline int Cell_Distance(Cell const & a, Cell const & b)
	{
		return(std::max(std::abs(a.X - b.X), std::abs(a.Y - b.Y)));
	}

	Cell Home_Cell(HouseClass const * house)
	{
		if (house->Base.PlacementCenter != Cell(0, 0)) {
			return(house->Base.PlacementCenter);
		}
		if (house->Center != COORD_NONE) {
			return(house->Center.As_Cell());
		}
		return(Cell(0, 0));
	}

	/// Where the nearest opponent started. Start positions are public knowledge in a match.
	bool Enemy_Cell(HouseClass const * house, Cell const & home, Cell & result)
	{
		int best = INT_MAX;
		for (int index = 0; index < Houses.Count(); index++) {
			HouseClass const * other = Houses[index];
			if (other == NULL || other == house || other->IsDefeated || other->SpawnWaypoint < 0 || house->Is_Ally(other)) {
				continue;
			}
			if (other->Class != NULL && other->Class->IsMultiplayPassive) {
				continue;
			}
			Cell start = Scen->Get_Waypoint_Cell((WAYPOINT)other->SpawnWaypoint);
			int dist = Cell_Distance(home, start);
			if (dist < best) {
				best = dist;
				result = start;
			}
		}
		return(best != INT_MAX);
	}

	/// Has nothing better to do: not in a team, not on the move, guarding or idle.
	bool Is_Idle(FootClass const * foot)
	{
		if (foot == NULL || !foot->IsActive || foot->IsInLimbo || foot->Strength <= 0 || foot->Team != NULL) {
			return(false);
		}
		if (foot->NavCom != NULL || foot->TarCom != NULL || foot->MissionQueue != MISSION_NONE) {
			return(false);
		}
		MissionType mission = foot->CurrentMission;
		return(mission == MISSION_GUARD || mission == MISSION_GUARD_AREA || mission == MISSION_SLEEP || mission == MISSION_NONE);
	}

	int Ground_Zone(Cell const & cell)
	{
		return(Map.Get_Cell_Zone(cell, MZONE_NORMAL, false));
	}

	bool Passable(Cell const & cell)
	{
		if (!Map.In_Radar(cell) || !Map.In_Local_Radar(cell, false)) {
			return(false);
		}
		return(Map[cell].Is_Clear_To_Move(SPEED_TRACK, true, true));
	}

	/*
	**	---- Destroyable cliffs ----------------------------------------------------------
	*/

	void Scan_Cliffs(void)
	{
		CliffsScanned = true;
		Cliffs.clear();
		for (int y = 0; y < Map.Cell_Extent(); y++) {
			for (int x = 0; x < Map.Cell_Extent(); x++) {
				Cell const cell(x, y);
				if (Map.In_Local_Radar(cell, false) && Map[cell].Is_Tile_Destroyable_Cliff()) {
					Cliffs.push_back(cell);
				}
			}
		}
	}

	/// The passable cells either side of a cliff cell: one on the cell's own level or below,
	/// one above it. False if the cliff does not separate two pieces of open ground.
	bool Cliff_Sides(Cell const & cell, Cell & low, Cell & high)
	{
		int lowest = INT_MAX;
		int highest = INT_MIN;
		for (int y = -2; y <= 2; y++) {
			for (int x = -2; x <= 2; x++) {
				Cell spot(cell.X + x, cell.Y + y);
				if (!Passable(spot) || Map[spot].Is_Tile_Destroyable_Cliff()) {
					continue;
				}
				int height = Map[spot].Height;
				if (height < lowest) {
					lowest = height;
					low = spot;
				}
				if (height > highest) {
					highest = height;
					high = spot;
				}
			}
		}
		return(lowest != INT_MAX && highest - lowest >= 2);
	}

	/// Elevated-rail-safe movement zone lookup for a foot unit (mirrors aiarmyctl / ailearnctl / aiscoutctl).
	int Foot_Movement_Zone(FootClass const * foot)
	{
		if (foot == NULL || foot->TClass == NULL) {
			return(-1);
		}
		bool const is_train = foot->TClass->IsTrain;
		bool const water_only = foot->Uses_Water_Surface_Only();
		Cell const dest = foot->Destination_Coord().As_Cell();
		if (Map.In_Radar(dest)) {
			bool const dest_bridge = foot->Is_Moving_Onto_Bridge()
				&& AIBase::Is_Walkable_Bridge_For(Map[dest].IsUnderBridge, Map[dest].Is_Overlay_Elevated_Rail(), is_train, water_only);
			int const zone = Map.Get_Cell_Zone(dest, foot->TClass->MZone, dest_bridge);
			if (zone >= 0) {
				return(zone);
			}
		}
		Cell const here = foot->Center_Coord().As_Cell();
		if (!Map.In_Radar(here)) {
			return(-1);
		}
		bool const here_bridge = foot->IsOnBridge
			&& AIBase::Is_Walkable_Bridge_For(Map[here].IsUnderBridge, Map[here].Is_Overlay_Elevated_Rail(), is_train, water_only);
		return(Map.Get_Cell_Zone(here, foot->TClass->MZone, here_bridge));
	}

	/// A unit that could bring the cliff down from the side it can reach. Prefers the
	/// longest reach, so artillery does the job from safety.
	FootClass * Cliff_Breaker(HouseClass * house, int zone, Cell const & spot, std::vector<FootClass *> const & exclude)
	{
		FootClass * best = NULL;
		int bestscore = INT_MIN;
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass * unit = Units[index];
			if (unit == NULL || unit->House != house || !Is_Idle(unit)) {
				continue;
			}
			if (unit->Class->IsToHarvest || unit->Class->IsToVeinHarvest || !unit->Is_Weapon_Equipped() || unit->Combat_Damage() <= 0) {
				continue;
			}
			if (std::find(exclude.begin(), exclude.end(), unit) != exclude.end()) {
				continue;
			}
			if (Foot_Movement_Zone(unit) != zone) {
				continue;
			}
			int score = unit->Weapon_Range(0) - Cell_Distance(unit->Center_Coord().As_Cell(), spot) * 16;
			if (score > bestscore) {
				bestscore = score;
				best = unit;
			}
		}
		return(best);
	}

	void Think_Cliffs(HouseClass * house, HouseStateType & state, Cell const & home, Cell const & enemy)
	{
		/*
		**	A project in hand is followed through, or dropped once the cliff is down or the
		**	attempt has gone on too long.
		*/
		if (state.CliffCell != Cell(0, 0)) {
			bool standing = Map[state.CliffCell].Is_Tile_Destroyable_Cliff();
			if (standing && Frame - state.CliffStarted < CLIFF_GIVE_UP) {
				return;
			}
			state.CliffCell = Cell(0, 0);
		}

		if (!CliffsScanned) {
			Scan_Cliffs();
		}
		if (Cliffs.empty()) {
			return;
		}

		/*
		**	Not before the house has an army to spare.
		*/
		int armed = 0;
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass const * unit = Units[index];
			if (unit != NULL && unit->House == house && unit->IsActive && !unit->IsInLimbo && unit->Is_Weapon_Equipped() && !unit->Class->IsToHarvest) {
				armed++;
			}
		}
		if (armed < 6) {
			return;
		}

		StyleType const & style = Style_Of(house);
		int homezone = Ground_Zone(home);
		int enemyzone = Ground_Zone(enemy);
		int span = Cell_Distance(home, enemy);

		Cell bestcell(0, 0);
		Cell bestside(0, 0);
		int bestvalue = 0;
		int bestzone = -1;

		std::vector<Cell> looked;
		for (size_t index = 0; index < Cliffs.size(); index++) {
			Cell cell = Cliffs[index];
			if (!Map[cell].Is_Tile_Destroyable_Cliff()) {
				continue;
			}

			// One look per cliff piece is enough.
			bool seen = false;
			for (size_t i = 0; i < looked.size() && !seen; i++) {
				seen = Cell_Distance(looked[i], cell) <= 3;
			}
			if (seen) {
				continue;
			}

			Cell low;
			Cell high;
			if (!Cliff_Sides(cell, low, high)) {
				continue;
			}
			looked.push_back(cell);
			int lowzone = Ground_Zone(low);
			int highzone = Ground_Zone(high);

			/*
			**	The only way through: the cliff stands between this house's ground and the
			**	enemy's, and nothing else joins them.
			*/
			int value = 0;
			int nearzone = -1;
			Cell nearside(0, 0);
			if (homezone != enemyzone && lowzone != highzone &&
				((lowzone == homezone && highzone == enemyzone) || (highzone == homezone && lowzone == enemyzone))) {
				value = 1000;
				nearzone = homezone;
				nearside = (lowzone == homezone) ? low : high;
			} else if (style.Cliffs && lowzone == highzone && lowzone == homezone && homezone == enemyzone) {

				/*
				**	A shortcut: a cliff in the corridor between the bases, well away from
				**	home so the house does not open its own back door.
				*/
				int fromhome = Cell_Distance(home, cell);
				int toenemy = Cell_Distance(cell, enemy);
				if (fromhome >= 15 && fromhome + toenemy <= span + span / 4) {
					value = 400 - (fromhome + toenemy - span) * 10;
					nearzone = homezone;
					nearside = (Cell_Distance(low, home) <= Cell_Distance(high, home)) ? low : high;
				}
			}
			if (value > bestvalue) {
				bestvalue = value;
				bestcell = cell;
				bestside = nearside;
				bestzone = nearzone;
			}
		}

		if (bestvalue <= 0) {
			return;
		}

		/*
		**	A shortcut is only worth it if the way round is long. Measure the walk between
		**	the two sides with the first unit that would do the job.
		*/
		std::vector<FootClass *> chosen;
		FootClass * first = Cliff_Breaker(house, bestzone, bestside, chosen);
		if (first == NULL) {
			return;
		}
		if (bestvalue < 1000) {
			Cell low;
			Cell high;
			if (!Cliff_Sides(bestcell, low, high)) {
				return;
			}
			int straight = Cell_Distance(low, high);
			int walk = Search.Test_Cell_Walk(low, high, first, false, false, MZONE_NONE);
			if (walk <= 0 || walk < straight + 12) {
				return;
			}
		}

		/*
		**	Aim at a cell of the cliff piece on the spot side if there is one, so the units
		**	can get at it; any cell of the piece brings it down.
		*/
		Cell aim = bestcell;
		int aimdist = INT_MAX;
		for (int y = -3; y <= 3; y++) {
			for (int x = -3; x <= 3; x++) {
				Cell spot(bestcell.X + x, bestcell.Y + y);
				if (!Map.In_Radar(spot) || !Map[spot].Is_Tile_Destroyable_Cliff()) {
					continue;
				}
				if (Passable(spot) && Ground_Zone(spot) == bestzone) {
					int dist = Cell_Distance(spot, bestside);
					if (dist < aimdist) {
						aimdist = dist;
						aim = spot;
					}
				}
			}
		}

		chosen.push_back(first);
		FootClass * second = Cliff_Breaker(house, bestzone, bestside, chosen);
		if (second != NULL) {
			chosen.push_back(second);
		}
		for (size_t index = 0; index < chosen.size(); index++) {
			chosen[index]->Assign_Mission(MISSION_ATTACK);
			chosen[index]->Assign_Target(&Map[aim]);
		}
		state.CliffCell = aim;
		state.CliffStarted = Frame;
	}

	/*
	**	---- Veinholes (aifair-3602) ------------------------------------------------------
	*/

	bool Veins_Run(HouseClass const * house)
	{
		return(house != NULL && Session.Type != GAME_NORMAL && Rule->AIOverhaul.Veinhole && !house->IsDefeated && AIFix::New_Attack(house));
	}

	bool Full_Veins(Cell const & cell)
	{
		if (!Map.In_Radar(cell)) {
			return(false);
		}
		CellClass const & cptr = Map[cell];
		return(cptr.Overlay == OVERLAY_VEINS && cptr.OverlayData >= OVERLAYDATA_FIRST_SOLID_VEIN);
	}

	/// The standing veinhole whose patch the cell is part of, or NULL (VeinholeMonsterClass::Get_Vein_Owner_At, the living only).
	VeinholeMonsterClass * Hole_Owning(Cell const & cell)
	{
		int const index = Map_Cell_Index(cell);
		if (index < 0 || index >= Map_Cell_Count()) {
			return(NULL);
		}
		for (int i = VeinholeMonsterClass::VeinholeMonsters.Count() - 1; i >= 0; i--) {
			VeinholeMonsterClass * hole = VeinholeMonsterClass::VeinholeMonsters[i];
			if (hole != NULL && !hole->IsDead && hole->Strength > 0 && hole->GrowthState != NULL && hole->GrowthState[index]) {
				return(hole);
			}
		}
		return(NULL);
	}

	VeinholeMonsterClass * Standing_Hole(AIVeinThreat::Threat const & threat)
	{
		VeinholeMonsterClass * hole = VeinholeMonsterClass::Get_Monster_At(Cell(threat.HoleX, threat.HoleY));
		if (hole == NULL || hole->IsDead || hole->Strength <= 0) {
			return(NULL);
		}
		return(hole);
	}

	/// The house's record of the hole; a free one is taken when add is set (NULL when all are in use).
	AIVeinThreat::Threat * Threat_Of(HouseStateType & state, Cell const & hole, bool add)
	{
		AIVeinThreat::Threat * free = NULL;
		for (int i = 0; i < MAX_HOLES; i++) {
			AIVeinThreat::Threat & threat = state.Veins[i];
			if (threat.HoleX == (int)hole.X && threat.HoleY == (int)hole.Y) {
				return(&threat);
			}
			if (free == NULL && AIVeinThreat::Is_Empty(threat)) {
				free = &threat;
			}
		}
		if (!add || free == NULL) {
			return(NULL);
		}
		*free = AIVeinThreat::Threat();
		free->HoleX = hole.X;
		free->HoleY = hole.Y;
		return(free);
	}

	/// The damage the unit's weapon for the hole does against the hole's armour (its Attack times the warhead's modifier
	/// in whole percents), 0 when it cannot hurt the hole or does not fire direct (arcing artillery).
	int Hole_Damage(FootClass const * foot, VeinholeMonsterClass * hole)
	{
		if (!foot->Is_Weapon_Equipped() || foot->Combat_Damage() <= 0) {
			return(0);
		}
		WeaponDataStruct const * data = foot->Get_Class_Weapon_Data(foot->What_Weapon_Should_I_Use(hole));
		if (data == NULL || data->Weapon == NULL || data->Weapon->WarheadPtr == NULL || data->Weapon->Bullet == NULL
				|| !AIVeinThreat::Fires_Direct(data->Weapon->Bullet->IsAntiGround, data->Weapon->Bullet->IsArcing)) {
			return(0);
		}
		ObjectTypeClass const * type = hole->Class_Of();
		if (type == NULL || (int)type->Armor < 0 || (int)type->Armor >= ARMOR_COUNT) {
			return(0);
		}
		int const percent = (int)std::lround(data->Weapon->WarheadPtr->Armor_Modifier(type->Armor) * 100.0);
		return(AIVeinThreat::Damage_Score(percent, data->Weapon->Attack));
	}

	/// Can the unit get to a cell beside the hole on its own ground?
	bool Reaches_Hole(FootClass const * foot, Cell const & hole)
	{
		MZoneType const mzone = foot->TClass->MZone;
		int const zone = Foot_Movement_Zone(foot);
		if (zone < 0) {
			return(false);
		}
		for (int y = -3; y <= 3; y++) {
			for (int x = -3; x <= 3; x++) {
				Cell spot(hole.X + x, hole.Y + y);
				if ((x != 0 || y != 0) && Map.In_Radar(spot) && Map.Get_Cell_Zone(spot, mzone, false) == zone) {
					return(true);
				}
			}
		}
		return(false);
	}

	struct VeinPick {
		UnitClass * Unit;
		AIVeinThreat::Pick Order;
	};

	/// In contact with a structure other than the War Factory it is leaving (there the order waits until it is out,
	/// UnitClass::Per_Cell_Process): under repair.
	bool Is_Docked(UnitClass const * unit)
	{
		BuildingClass const * contact = dynamic_cast<BuildingClass const *>(unit->Contact_With_Whom());
		return(contact != NULL && !contact->Class->IsWeaponsFactory);
	}

	/// A vehicle of an attack team that still gathers at home, with nothing else on its hands: it may be on its way to the
	/// rally point, but does not fight, dock, carry anybody or stand under an order of the tactics code.
	bool Is_Gathering(UnitClass const * unit)
	{
		return(unit->IsActive && !unit->IsInLimbo && unit->Strength > 0 && unit->Team != NULL && AIArmyControl::Gathers_Home(unit->Team)
			&& unit->TarCom == NULL && !unit->In_Radio_Contact() && !unit->Cargo.Is_Something_Attached()
			&& !AITacticsControl::Holds_Unit(unit->House, unit));
	}

	/// The house's vehicles free to go for the hole: idle (in no team, not held as an escort or after a retreat) or, with gathering set, those of the attack teams
	/// still gathering at home (all but the last ground unit of each team, so the team still leaves); not out defending, with a direct-fire weapon that
	/// hurts it and able to get there; like the attack teams, no deploy-to-fire artillery and nothing that deploys into a
	/// structure. Most damage against the hole first. Foot soldiers stay home: the hole's gas (warhead Gas, 200 % against
	/// no armour) kills them at its edge.
	void Vein_Picks(HouseClass * house, VeinholeMonsterClass * hole, bool gathering, std::vector<VeinPick> & picks)
	{
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass * unit = Units[index];
			if (unit == NULL || unit->House != house || unit->Class->IsToHarvest || unit->Class->IsToVeinHarvest || Rule->Is_Base_Unit(unit->Class)) {
				continue;
			}
			if (!AIVeinThreat::May_Go(unit->Class->IsDeployToFire, unit->Class->DeploysInto != NULL)) {
				continue;
			}
			if (!(gathering ? Is_Gathering(unit) : Is_Idle(unit) && unit->IsTeamRecruitable && !Is_Docked(unit)) || AIDefend::Is_Defending(unit)) {
				continue;
			}
			if (!AIVeinThreat::Is_Fit(unit->Strength, (int)unit->Class->MaxStrength, Rule->Tactics.RetreatHealthPct)) {
				continue;
			}
			int const damage = Hole_Damage(unit, hole);
			if (damage <= 0 || !Reaches_Hole(unit, hole->CellID)) {
				continue;
			}
			VeinPick pick;
			pick.Unit = unit;
			pick.Order.Damage = damage;
			pick.Order.Immune = (unit->Class->IsImmuneToVeins || unit->Has_Ability(ABILITY_VEIN_PROOF)) ? 1 : 0;
			pick.Order.Cells = Cell_Distance(unit->Center_Coord().As_Cell(), hole->CellID);
			pick.Order.Id = (int)unit->ID;
			picks.push_back(pick);
		}
		std::sort(picks.begin(), picks.end(), [](VeinPick const & a, VeinPick const & b) {
			return(AIVeinThreat::Goes_Before(a.Order, b.Order));
		});
		if (gathering) {
			std::vector<VeinPick> give;
			for (VeinPick const & pick : picks) {
				TeamClass const * team = pick.Unit->Team;
				int left = 0;
				for (FootClass const * foot = team->Member; foot != NULL; foot = foot->Member) {
					left += foot->IsActive && !foot->IsInLimbo && foot->Strength > 0 && foot->RTTI != RTTI_AIRCRAFT ? 1 : 0;
				}
				for (VeinPick const & given : give) {
					left -= given.Unit->Team == team ? 1 : 0;
				}
				if (left > 1) {
					give.push_back(pick);
				}
			}
			picks.swap(give);
		}
	}

	void Think_Veins(HouseClass * house, HouseStateType & state)
	{
		AIVeinThreat::Values const & values = Rule->AIOverhaul.Vein;

		/*
		**	A hole that is gone takes its record with it.
		*/
		for (int i = 0; i < MAX_HOLES; i++) {
			AIVeinThreat::Threat & threat = state.Veins[i];
			if (!AIVeinThreat::Is_Empty(threat) && Standing_Hole(threat) == NULL) {
				if (threat.Sent >= 0) {
					AI_Log(house, "VEINHOLE_GONE hole=%d,%d after=%d", threat.HoleX, threat.HoleY, (int)Frame - threat.Sent);
				}
				threat = AIVeinThreat::Threat();
			}
			threat.Reached = false;
		}

		/*
		**	Have the veins reached the base, or the ground the harvesters work?
		*/
		Cell const home = Home_Cell(house);
		if (home != Cell(0, 0) && values.BaseCells > 0) {
			for (int y = -values.BaseCells; y <= values.BaseCells; y++) {
				for (int x = -values.BaseCells; x <= values.BaseCells; x++) {
					Cell cell(home.X + x, home.Y + y);
					if (!Full_Veins(cell)) {
						continue;
					}
					VeinholeMonsterClass * hole = Hole_Owning(cell);
					AIVeinThreat::Threat * threat = (hole != NULL) ? Threat_Of(state, hole->CellID, true) : NULL;
					if (threat != NULL) {
						threat->Reached = true;
					}
				}
			}
		}
		if (values.RouteHits > 0) {
			bool hit[MAX_HOLES] = {};
			for (int index = 0; index < Units.Count(); index++) {
				UnitClass const * unit = Units[index];
				if (unit == NULL || unit->House != house || !unit->Class->IsToHarvest || unit->IsInLimbo || !unit->IsActive) {
					continue;
				}
				Cell const here = unit->Center_Coord().As_Cell();
				for (int y = -1; y <= 1; y++) {
					for (int x = -1; x <= 1; x++) {
						Cell cell(here.X + x, here.Y + y);
						if (!Full_Veins(cell)) {
							continue;
						}
						VeinholeMonsterClass * hole = Hole_Owning(cell);
						AIVeinThreat::Threat * threat = (hole != NULL) ? Threat_Of(state, hole->CellID, true) : NULL;
						if (threat != NULL) {
							hit[threat - state.Veins] = true;
						}
					}
				}
			}
			for (int i = 0; i < MAX_HOLES; i++) {
				if (hit[i]) {
					state.Veins[i].RouteHits++;
				}
			}
		}

		/*
		**	One answer a look: a force at the first hole that calls for one, never while the base is under attack.
		*/
		for (int i = 0; i < MAX_HOLES; i++) {
			AIVeinThreat::Threat & threat = state.Veins[i];
			if (AIVeinThreat::Rearm(threat, Frame, values)) {
				VeinholeMonsterClass const * standing = Standing_Hole(threat);
				AI_Log(house, "VEINHOLE_GIVEUP hole=%d,%d strength=%d", threat.HoleX, threat.HoleY, standing != NULL ? standing->Strength : 0);
				// The force's time is over: whoever has not got into range by now is free for other work.
				for (int index = 0; index < Units.Count(); index++) {
					UnitClass * unit = Units[index];
					if (unit != NULL && unit->House == house && unit->IsActive && !unit->IsInLimbo && AIOpportunity::On_Vein_Errand(unit)
						&& unit->TarCom == standing && !unit->In_Range(unit->TarCom, unit->What_Weapon_Should_I_Use(unit->TarCom))) {
						unit->Assign_Target(NULL);
						unit->Assign_Destination(NULL);
						unit->Enter_Idle_Mode();
					}
				}
			}
			if (!AIVeinThreat::Is_Threat(threat, values, (int)Frame)) {
				continue;
			}
			VeinholeMonsterClass * hole = Standing_Hole(threat);
			if (hole == NULL) {
				continue;
			}
			if (AIDefend::Incident_Open(house)) {
				if (AI_Log_Changed(house, CH_VEIN_WAIT, 1)) {
					AI_Log(house, "VEINHOLE_WAIT hole=%d,%d why=defence", threat.HoleX, threat.HoleY);
				}
				return;
			}
			std::vector<VeinPick> picks;
			Vein_Picks(house, hole, false, picks);
			int const idle = (int)picks.size();
			int gathering = 0;
			int drawn = 0;
			if (idle < values.ForceMin) {
				// Too few idle ones: the teams still gathering at home make up the least force, the best of theirs first.
				std::vector<VeinPick> held;
				Vein_Picks(house, hole, true, held);
				gathering = (int)held.size();
				int const draw = AIVeinThreat::Draw_Size(idle, gathering, values);
				for (int k = 0; k < draw; k++) {
					if (AIArmyControl::Release_Unit(held[k].Unit)) {
						picks.push_back(held[k]);
						drawn++;
					}
				}
			}
			int const able = (int)picks.size();
			int const send = AIVeinThreat::Force_Size(able, values);
			if (send <= 0) {
				if (AI_Log_Changed(house, CH_VEIN_WAIT, 2 + able + gathering * 100)) {
					AI_Log(house, "VEINHOLE_WAIT hole=%d,%d why=no_force able=%d gathering=%d need=%d tried=%d", threat.HoleX, threat.HoleY, able, gathering,
						values.ForceMin, threat.Tried ? 1 : 0);
				}
				continue;
			}
			char units[200] = "";
			int used = 0;
			for (int k = 0; k < send; k++) {
				picks[k].Unit->Assign_Mission(MISSION_ATTACK);
				picks[k].Unit->Assign_Target(hole);
				if (used < (int)sizeof(units) - 40) {
					used += std::snprintf(units + used, sizeof(units) - used, "%s%s#%d", k > 0 ? "," : "", picks[k].Unit->Class->Name(), picks[k].Order.Id);
				}
			}
			AI_Log_Changed(house, CH_VEIN_WAIT, 0);
			AI_Log(house, "VEINHOLE_SEND hole=%d,%d strength=%d damage=%d losses=%d route=%d base=%d tried=%d able=%d from_teams=%d sent=%d units=%s",
				threat.HoleX, threat.HoleY, hole->Strength, threat.Damage, threat.Losses, threat.RouteHits, threat.Reached ? 1 : 0,
				threat.Tried ? 1 : 0, able, drawn, send, units);
			AIVeinThreat::Mark_Sent(threat, Frame);
			return;
		}
	}

	/*
	**	---- Abilities ---------------------------------------------------------------------
	*/

	bool Is_Tech(BuildingTypeClass const * type)
	{
		if (!type->IsCaptureable || type->IsBridgeRepairHut) {
			return(false);
		}
		return((type->Tech_Name_Flags() & 0x7F) != 0 || type->IsHospital || type->ProduceCashAmount > 0 || type->GrantsVeterancy > 0);
	}

	bool Is_Neutral(BuildingClass const * building)
	{
		return(building->House != NULL && building->House->Class != NULL && building->House->Class->IsMultiplayPassive);
	}

	bool Building_Has_Active_Fire(BuildingClass const * b)
	{
		if (b == NULL) {
			return(false);
		}
		for (int i = 0; i < Anims.Count(); i++) {
			AnimClass const * anim = Anims[i];
			if (anim == NULL || !anim->IsActive || anim->IsInLimbo || anim->Class == NULL) {
				continue;
			}
			if (anim->Class->Damage <= 0.0) {
				continue;
			}
			if (anim->xObject == b || anim->BuildingOwner == b) {
				return(true);
			}
		}
		return(false);
	}

	bool Building_Is_Rail_Adjacent(BuildingClass const * b)
	{
		if (b == NULL || b->Class == NULL) {
			return(false);
		}
		Cell const origin = b->Get_Cell();
		int const bw = std::max(1, (int)b->Class->Width());
		int const bh = std::max(1, (int)b->Class->Height(false));
		for (int dy = -1; dy <= bh; dy++) {
			for (int dx = -1; dx <= bw; dx++) {
				Cell const c((short)(origin.X + dx), (short)(origin.Y + dy));
				if (!Map.In_Radar(c)) {
					continue;
				}
				CellClass const & cell = Map[c];
				if (cell.Land_Type() == LAND_RAILROAD || cell.Is_Overlay_Elevated_Rail() || cell.Is_Tile_Rail_Tunnel()) {
					return(true);
				}
				int const further = IsometricTileTypeClass::Further_Set(cell.ITType);
				if (HalfCliff::Is_ElevRail_Tunnel(further)
					|| further == HalfCliff::FURTHER_STONE_RAIL_TUNNELS
					|| further == HalfCliff::FURTHER_LIT_RAIL_TUNNELS) {
					return(true);
				}
			}
		}
		return(false);
	}

	/// A structure standing on one of the cells within the given reach of a soldier.
	template<typename Test>
	BuildingClass * Building_Within(InfantryClass const * soldier, int reach, Test test)
	{
		Cell here = soldier->Center_Coord().As_Cell();
		BuildingClass * best = NULL;
		int bestdist = INT_MAX;
		for (int y = -reach; y <= reach; y++) {
			for (int x = -reach; x <= reach; x++) {
				Cell cell(here.X + x, here.Y + y);
				if (!Map.In_Radar(cell)) {
					continue;
				}
				BuildingClass * building = Map[cell].Cell_Building();
				if (building == NULL || building == best || !building->IsActive || building->IsInLimbo || building->Strength <= 0) {
					continue;
				}
				int dist = std::max(std::abs(x), std::abs(y));
				if (dist < bestdist && test(building)) {
					bestdist = dist;
					best = building;
				}
			}
		}
		return(best);
	}
	bool Is_Default_State(HouseStateType const & state)
	{
		if (state.NextCliff != 0 || state.CliffCell != Cell(0, 0) || state.CliffStarted != 0 || state.NextVein != 0) {
			return(false);
		}
		for (int i = 0; i < MAX_HOLES; i++) {
			if (!AIVeinThreat::Is_Empty(state.Veins[i])) {
				return(false);
			}
		}
		return(true);
	}

	void Write_Oppo_Record(HouseClass const * house, AIBlock::Writer & out)
	{
		int const slot = (house != NULL) ? (int)house->HeapID : -1;
		HouseStateType const empty{};
		HouseStateType const & state = (slot >= 0 && slot < SLOTS) ? State[slot] : empty;
		out.Put_Int(state.NextCliff);
		out.Put_Int(state.CliffCell.X);
		out.Put_Int(state.CliffCell.Y);
		out.Put_Int(state.CliffStarted);
		out.Put_Int(state.NextVein);
		for (int i = 0; i < MAX_HOLES; i++) {
			AIVeinThreat::Threat const & v = state.Veins[i];
			out.Put_Int(v.HoleX);
			out.Put_Int(v.HoleY);
			out.Put_Int(v.Damage);
			out.Put_Int(v.Losses);
			out.Put_Int(v.RouteHits);
			out.Put_Int(v.Reached ? 1 : 0);
			out.Put_Int(v.Tried ? 1 : 0);
			out.Put_Int(v.RetryAt);
			out.Put_Int(v.Sent);
		}
	}

	void Read_Oppo_Record(HouseClass * house, AIBlock::Reader & in)
	{
		int const slot = (house != NULL) ? (int)house->HeapID : -1;
		if (slot < 0 || slot >= SLOTS) {
			return;
		}
		HouseStateType parsed{};
		int cx = 0, cy = 0;
		in.Get_Int(parsed.NextCliff);
		in.Get_Int(cx);
		in.Get_Int(cy);
		parsed.CliffCell = Cell(cx, cy);
		in.Get_Int(parsed.CliffStarted);
		in.Get_Int(parsed.NextVein);
		for (int i = 0; i < MAX_HOLES; i++) {
			AIVeinThreat::Threat & v = parsed.Veins[i];
			int reached = 0, tried = 0;
			in.Get_Int(v.HoleX);
			in.Get_Int(v.HoleY);
			in.Get_Int(v.Damage);
			in.Get_Int(v.Losses);
			in.Get_Int(v.RouteHits);
			in.Get_Int(reached);
			in.Get_Int(tried);
			in.Get_Int(v.RetryAt);
			in.Get_Int(v.Sent);
			v.Reached = (reached != 0);
			v.Tried = (tried != 0);
		}
		if (!in.Failed_()) {
			State[slot] = parsed;
			LastFrame = Frame;
		} else {
			State[slot] = HouseStateType();
		}
	}

	void Clear_Oppo_Record(HouseClass * house)
	{
		int const slot = (house != NULL) ? (int)house->HeapID : -1;
		if (slot >= 0 && slot < SLOTS) {
			State[slot] = HouseStateType();
		}
	}

	uint32_t Digest_Oppo_Record(HouseClass const * house)
	{
		int const slot = (house != NULL) ? (int)house->HeapID : -1;
		if (slot < 0 || slot >= SLOTS || Is_Default_State(State[slot])) {
			return(0);
		}
		HouseStateType const & state = State[slot];
		uint32_t hash = 2166136261u;
		auto mix = [&hash](int v) {
			hash ^= static_cast<uint32_t>(v);
			hash *= 16777619u;
		};
		mix(state.NextCliff);
		mix(state.CliffCell.X);
		mix(state.CliffCell.Y);
		mix(state.CliffStarted);
		mix(state.NextVein);
		for (int i = 0; i < MAX_HOLES; i++) {
			AIVeinThreat::Threat const & v = state.Veins[i];
			mix(v.HoleX);
			mix(v.HoleY);
			mix(v.Damage);
			mix(v.Losses);
			mix(v.RouteHits);
			mix(v.Reached ? 1 : 0);
			mix(v.Tried ? 1 : 0);
			mix(v.RetryAt);
			mix(v.Sent);
		}
		return(hash == 0 ? 1u : hash);
	}

	bool const OppoRegistered = AIMemory::Register({ AIBlock::Tag('O', 'P', 'P', 'O'), Write_Oppo_Record, Read_Oppo_Record, Clear_Oppo_Record, Digest_Oppo_Record });
}

void AIOpportunity::Update(HouseClass * house)

{
	if (Session.Type == GAME_NORMAL || !AIFix::Seize_Opportunities() || !AIVision::Governs(house) || house->IsDefeated) {
		return;
	}
	int slot = (int)house->HeapID;
	if (slot < 0 || slot >= SLOTS) {
		return;
	}
	if (Frame < LastFrame) {
		Reset_All();
	}
	LastFrame = Frame;

	HouseStateType & state = State[slot];
	if (state.NextCliff == 0) {
		// Stagger the houses and keep the opening minutes for building up.
		int stagger = slot * 37;
		state.NextCliff = Frame + TICKS_PER_MINUTE * 4 + stagger;
		return;
	}

	Cell home = Home_Cell(house);
	if (home == Cell(0, 0)) {
		return;
	}
	Cell enemy(0, 0);
	bool have_enemy = Enemy_Cell(house, home, enemy);

	if (Frame >= state.NextCliff) {
		state.NextCliff = Frame + CLIFF_PERIOD;
		if (have_enemy) {
			Think_Cliffs(house, state, home, enemy);
		}
	}

	// aifair-3602: a veinhole whose veins harm the house.
	if (state.NextVein == 0) {
		state.NextVein = state.NextCliff;	// not before the opening minutes, as the cliffs
	}
	if (Veins_Run(house) && Frame >= state.NextVein) {
		state.NextVein = Frame + VEIN_PERIOD;
		Think_Veins(house, state);
	}
}


void AIOpportunity::Vein_Harm(HouseClass * house, Cell const & cell, int damage, bool destroyed)
{
	if (!Veins_Run(house)) {
		return;
	}
	int slot = (int)house->HeapID;
	if (slot < 0 || slot >= SLOTS) {
		return;
	}
	VeinholeMonsterClass * hole = Hole_Owning(cell);
	if (hole == NULL) {
		return;
	}
	AIVeinThreat::Threat * threat = Threat_Of(State[slot], hole->CellID, true);
	if (threat != NULL) {
		AIVeinThreat::Note_Harm(*threat, damage, destroyed);
	}
}


bool AIOpportunity::On_Vein_Errand(FootClass const * foot)
{
	return(foot != NULL && foot->RTTI == RTTI_UNIT && foot->Team == NULL && foot->TarCom != NULL && foot->TarCom->RTTI == RTTI_VEINHOLEMONSTER
		&& Veins_Run(foot->House));
}


void AIOpportunity::Reset(void)
{
	Reset_All();
	LastFrame = 0;
}


bool AIOpportunity::Infantry_Ability(InfantryClass * soldier)
{
	if (soldier == NULL || Session.Type == GAME_NORMAL || !AIFix::Seize_Opportunities() || !AIVision::Governs(soldier->House)) {
		return(false);
	}
	if (soldier->IsInLimbo || soldier->MissionQueue != MISSION_NONE || soldier->Strength <= 0) {
		return(false);
	}

	/*
	**	Only now and then per soldier: the check is a small look around, but there is no
	**	need for it on every mission pass.
	*/
	if (((Frame >> 4) + (int)soldier->ID) % 4 != 0) {
		return(false);
	}

	HouseClass * house = soldier->House;
	InfantryTypeClass const * type = soldier->Class;

	/*
	**	An unteamed engineer with nothing to do that finds itself by a tech structure nobody
	**	holds takes it.
	*/
	if (type->IsEngineer) {
		if (soldier->Team != NULL || soldier->NavCom != NULL || soldier->TarCom != NULL) {
			return(false);
		}
		int zone = Foot_Movement_Zone(soldier);
		BuildingClass * tech = Building_Within(soldier, 8, [house, zone](BuildingClass * building) {
			return(Is_Tech(building->Class) && Is_Neutral(building) && !Cheats::Spares(building) && AIVision::Is_Known(building, house) &&
				Map.Get_Cell_Zone(building->Center_Coord().As_Cell(), MZONE_NORMAL, false) == zone);
		});
		if (tech == NULL) {
			return(false);
		}
		soldier->Assign_Mission(MISSION_CAPTURE);
		soldier->Assign_Target(tech);
		soldier->Assign_Destination(tech);
		return(true);
	}

	/*
	**	A soldier caught in a fight next to a garrisonable structure (including teamed combat/defense
	**	infantry in non-suicide teams that have already left the home rally):
	**	  - Assaulters (E2, GHOST) detach if teamed and breach nearby enemy-garrisoned buildings (Entry_Type == 2).
	**	  - Occupiers (E1, E2, E3; never Assaulter-only GHOST) may take selective cover in a healthy,
	**	    non-burning, non-rail-adjacent neutral or friendly structure (Entry_Type == 1) capped at Cargo < 3.
	**	It is a choice, not a rule: not every soldier, and not every time.
	*/
	if ((type->IsOccupier || type->IsAssaulter) && soldier->TarCom != NULL) {
		if (soldier->Team != NULL) {
			TeamClass const * team = soldier->Team;
			if (team->Class == NULL || team->Class->IsSuicide || AIArmyControl::Gathers_Home(team)
				|| AITacticsControl::Holds_Unit(house, soldier) || soldier->In_Radio_Contact()) {
				return(false);
			}
		}
		if (Random_Pick(0, 2) != 0) {
			return(false);
		}
		Cell const soldier_from = soldier->Destination_Coord().As_Cell();
		bool const soldier_bridge = soldier->Is_Moving_Onto_Bridge() && Map.In_Radar(soldier_from)
			&& AIBase::Is_Walkable_Bridge_For(Map[soldier_from].IsUnderBridge, Map[soldier_from].Is_Overlay_Elevated_Rail(), false);

		if (type->IsAssaulter) {
			BuildingClass * breach = Building_Within(soldier, 4, [&](BuildingClass * building) {
				if (Cheats::Spares(building) || !AIVision::Is_Known(building, house)) {
					return(false);
				}
				int const entry = building->Garrison_Entry_Type(soldier);
				if (AIBase::Garrison_Opportunity_Action(type->IsOccupier, type->IsAssaulter, entry, true, false, false) != 2) {
					return(false);
				}
				return(Map.Is_Same_Cell_Zone(soldier_from, building->Center_Coord().As_Cell(), type->MZone, soldier_bridge, false, false));
			});
			if (breach != NULL) {
				if (soldier->Team != NULL) {
					soldier->Team->Remove(soldier);
				}
				soldier->Assign_Target(NULL);
				soldier->Assign_Mission(MISSION_ENTER);
				soldier->Assign_Destination(breach);
				return(true);
			}
		}

		if (type->IsOccupier) {
			BuildingClass * cover = Building_Within(soldier, 3, [&](BuildingClass * building) {
				if (!(Is_Neutral(building) || building->House == house)) {
					return(false);
				}
				if (!AIBase::Cover_Garrison_Has_Room(building->Cargo.How_Many())) {
					return(false);
				}
				int const entry = building->Garrison_Entry_Type(soldier);
				bool const healthy = building->HealthRatio > Rule->ConditionYellow;
				if (AIBase::Garrison_Opportunity_Action(type->IsOccupier, type->IsAssaulter, entry, healthy,
					Building_Has_Active_Fire(building), Building_Is_Rail_Adjacent(building)) != 1) {
					return(false);
				}
				return(Map.Is_Same_Cell_Zone(soldier_from, building->Center_Coord().As_Cell(), type->MZone, soldier_bridge, false, false));
			});
			if (cover != NULL) {
				if (soldier->Team != NULL) {
					soldier->Team->Remove(soldier);
				}
				soldier->Assign_Target(NULL);
				soldier->Assign_Mission(MISSION_ENTER);
				soldier->Assign_Destination(cover);
				return(true);
			}
		}
	}

	return(false);
}
