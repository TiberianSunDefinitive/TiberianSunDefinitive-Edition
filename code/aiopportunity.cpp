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
#include "aifix.h"
#include "aipersonality.h"
#include "aivision.h"
#include "building.h"
#include "ccrand.h"
#include "builtype.h"
#include "cell.h"
#include "cheats.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "map.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"

#include <algorithm>
#include <climits>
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

	struct HouseStateType {
		int NextCliff = 0;
		Cell CliffCell = Cell(0, 0);
		int CliffStarted = 0;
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
		Map.Reset_Iterator();
		for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			if (cptr->Is_Tile_Destroyable_Cliff() && Map.In_Local_Radar(cptr->CellID, false)) {
				Cliffs.push_back(cptr->CellID);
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
			if (Map.Get_Cell_Zone(unit->Center_Coord().As_Cell(), unit->Class->MZone, unit->IsOnBridge) != zone) {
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
			looked.push_back(cell);

			Cell low;
			Cell high;
			if (!Cliff_Sides(cell, low, high)) {
				continue;
			}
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
}


bool AIOpportunity::Infantry_Ability(InfantryClass * soldier)
{
	if (soldier == NULL || Session.Type == GAME_NORMAL || !AIFix::Seize_Opportunities() || !AIVision::Governs(soldier->House)) {
		return(false);
	}
	if (soldier->IsInLimbo || soldier->Team != NULL || soldier->MissionQueue != MISSION_NONE || soldier->Strength <= 0) {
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
	**	An engineer with nothing to do that finds itself by a tech structure nobody holds
	**	takes it.
	*/
	if (type->IsEngineer) {
		if (soldier->NavCom != NULL || soldier->TarCom != NULL) {
			return(false);
		}
		int zone = Map.Get_Cell_Zone(soldier->Center_Coord().As_Cell(), type->MZone, soldier->IsOnBridge);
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
	**	A soldier caught in a fight next to a structure it could occupy may take cover in it.
	**	It is a choice, not a rule: not every soldier, and not every time.
	*/
	if ((type->IsOccupier || type->IsAssaulter) && soldier->TarCom != NULL) {
		if (Random_Pick(0, 2) != 0) {
			return(false);
		}
		BuildingClass * cover = Building_Within(soldier, 3, [house](BuildingClass * building) {
			return(building->Class->CanBeOccupied && (Is_Neutral(building) || building->House == house) &&
				building->Cargo.How_Many() < building->Class->MaxNumberOccupants &&
				building->HealthRatio > Rule->ConditionYellow);
		});
		if (cover == NULL) {
			return(false);
		}
		soldier->Assign_Target(NULL);
		soldier->Assign_Mission(MISSION_ENTER);
		soldier->Assign_Destination(cover);
		return(true);
	}

	return(false);
}
