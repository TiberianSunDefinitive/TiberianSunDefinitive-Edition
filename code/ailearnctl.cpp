/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "ailearnctl.h"

#include "_map.h"
#include "_rules.h"
#include "_warhead.h"
#include "aiarmy.h"
#include "aiattackctl.h"
#include "aibase.h"
#include "aidefend.h"
#include "aifix.h"
#include "ailearn.h"
#include "ailog.h"
#include "aimemory.h"
#include "aipersonality.h"	// ai-567
#include "aiscoutctl.h"
#include "aisearchctl.h"
#include "aitrig.h"
#include "aivision.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "cell.h"
#include "computerlevel.h"
#include "face.h"
#include "factory.h"
#include "foot.h"
#include "globals.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "isotype.h"
#include "map.h"
#include "narrowhigh.h"
#include "rules.h"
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
#include <cstring>
#include <vector>

/*
 * Simulation code. Whole numbers only (the armour modifiers are turned into whole percents once, as stage 2 does; the
 * quadrant of a tower is the base planner's own floating-point conversion of a fixed cell offset), no random numbers.
 * Units, Infantry, Buildings, UnitTypes, AITriggerTypes and the map's crossings are walked in array order. The step
 * runs every TICK frames per house (staggered by its heap id); the defenders' pass every SidePeriod frames.
 */
namespace
{
	constexpr int TICK = 15;

	struct HouseState
	{
		AILearn::Record Record;
		uint32_t Digest = 0;
		bool Dirty = false;
		// The house's last draw (Draw_Prepare): the triggers that could be drawn (indices in AITriggerTypes, ascending), their
		// factors and the weight learning moved to each. Set and used within one team pick of the frame (the TEAMPICK and
		// LEARNPICK lines read it afterwards); never saved: the next draw sets it again.
		std::vector<int> DrawIndex;
		std::vector<int> DrawFactor;
		std::vector<int> DrawDelta;
	};

	static_assert(AILearn::MAX_ROUTES == AIArmy::MAX_ROUTES, "Army_Left and Via_Reached copy the army's staging points");

	HouseState States[AIVision::HOUSE_SLOTS];

	// Each trigger's answer to each kind, by its index in AITriggerTypes; from the rules alone (never saved).
	struct TriggerAnswer
	{
		bool Done = false;
		int Answer[AILearn::KINDS] = {};
	};
	std::vector<TriggerAnswer> Answers;

	HouseState * State_Of(HouseClass const * house)
	{
		if (house == NULL) {
			return(NULL);
		}
		int const slot = (int)house->HeapID;
		return(slot >= 0 && slot < AIVision::HOUSE_SLOTS ? &States[slot] : NULL);
	}

	AILearn::Record & Edit(HouseState & state)
	{
		state.Dirty = true;
		return(state.Record);
	}

	AILearn::Values Values_Now(void)
	{
		AILearn::Values values = Rule->Learn;
		values.Full = std::max(1, values.Full);
		values.Gain = std::max(0, values.Gain);
		values.FactorMin = std::clamp(values.FactorMin, 1, 100);
		values.FactorMax = std::max(100, values.FactorMax);
		values.FadeEvents = std::max(1, values.FadeEvents);
		values.SideMin = std::max(1, values.SideMin);
		values.SideCells = std::max(0, values.SideCells);
		values.SidePeriod = std::max(TICK, values.SidePeriod);
		values.Towers = std::max(0, values.Towers);
		values.CrossFails = std::max(1, values.CrossFails);
		values.CrossNear = std::max(0, values.CrossNear);
		values.CrossDetour = std::max(100, values.CrossDetour);
		values.CrossTarget = std::max(0, values.CrossTarget);
		values.CrossWait = std::max(0, values.CrossWait);
		values.WeakRange = std::max(0, values.WeakRange);
		values.WeakRadius = std::max(0, values.WeakRadius);
		values.WhenAttacks = std::max(2, values.WhenAttacks);
		values.WhenWindow = std::max(0, values.WhenWindow);
		values.SensorReach = std::max(0, values.SensorReach);
		values.SensorRetry = std::max(TICK, values.SensorRetry);
		return(values);
	}

	int Level_Percent(HouseClass const * house, AILearn::Values const & values)
	{
		return(AILearn::Level_Percent((int)Computer_Level(house->Difficulty), values));
	}

	Cell Cell_Of(TechnoClass const * techno)
	{
		return(techno->Center_Coord().As_Cell());
	}

	bool Breathing(TechnoClass const * techno)
	{
		return(techno != NULL && techno->IsActive && !techno->IsInLimbo && techno->Strength > 0);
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

	bool Home_Of(HouseClass const * house, Cell & home)
	{
		if (AISearchControl::Home_Cell(house, home)) {
			return(true);
		}
		home = house->Center.As_Cell();
		return(home.X > 0 || home.Y > 0);
	}

	// What killed a unit: by the killer's kind; -1 for none (a crate, the map).
	int Kind_Of(TechnoClass const * source)
	{
		switch (source->RTTI) {
			case RTTI_INFANTRY: return(AILearn::KIND_INFANTRY);
			case RTTI_UNIT: return(AILearn::KIND_VEHICLE);
			case RTTI_AIRCRAFT: return(AILearn::KIND_AIRCRAFT);
			case RTTI_BUILDING: return(AILearn::KIND_DEFENCE);
			default: return(-1);
		}
	}

	// A warhead's modifier against an armour as a whole percent (rounded once from the rules' value).
	int Verses(WarheadTypeClass const * warhead, int armor)
	{
		if (warhead == NULL || armor < 0 || armor >= ARMOR_COUNT) {
			return(0);
		}
		return((int)std::lround(warhead->Armor_Modifier(static_cast<ArmorType>(armor)) * 100.0));
	}

	// A member type's answer to each kind, whole percents: anti-air from its weapons' bullets; against infantry, vehicles
	// and defences what its ground weapons' warheads do to their armour (none; light and heavy; heavy and concrete).
	void Member_Answer(TechnoTypeClass const * type, std::vector<int> & out)
	{
		out.assign(AILearn::KINDS, 0);
		for (int slot = 0; slot < 2; slot++) {
			WeaponDataStruct const * data = type->Get_Weapon(slot);
			WeaponTypeClass const * weapon = data != NULL ? data->Weapon : NULL;
			if (weapon == NULL || weapon->Bullet == NULL || weapon->WarheadPtr == NULL) {
				continue;
			}
			if (weapon->Bullet->IsAntiAircraft) {
				out[AILearn::KIND_AIRCRAFT] = 100;
			}
			if (weapon->Bullet->IsAntiGround) {
				WarheadTypeClass const * warhead = weapon->WarheadPtr;
				out[AILearn::KIND_INFANTRY] = std::max(out[AILearn::KIND_INFANTRY], std::clamp(Verses(warhead, ARMOR_NONE), 0, 100));
				out[AILearn::KIND_VEHICLE] = std::max(out[AILearn::KIND_VEHICLE],
					std::clamp((Verses(warhead, ARMOR_ALUMINUM) + Verses(warhead, ARMOR_STEEL)) / 2, 0, 100));
				out[AILearn::KIND_DEFENCE] = std::max(out[AILearn::KIND_DEFENCE],
					std::clamp((Verses(warhead, ARMOR_STEEL) + Verses(warhead, ARMOR_CONCRETE)) / 2, 0, 100));
			}
		}
	}

	void Add_Team(TeamTypeClass const * team, std::vector<int> & costs, std::vector<std::vector<int>> & answers)
	{
		if (team == NULL || team->TaskForce == NULL) {
			return;
		}
		TaskForceClass const * force = team->TaskForce;
		for (int index = 0; index < force->ClassCount; index++) {
			TechnoTypeClass const * type = force->Members[index].Class;
			if (type == NULL) {
				continue;
			}
			std::vector<int> answer;
			Member_Answer(type, answer);
			costs.push_back(std::max(1, force->Members[index].Quantity) * std::max(1, type->Raw_Cost()));
			answers.push_back(answer);
		}
	}

	TriggerAnswer const & Answer_Of(int index)
	{
		if ((int)Answers.size() != AITriggerTypes.Count()) {
			Answers.assign(AITriggerTypes.Count(), TriggerAnswer{});
		}
		TriggerAnswer & entry = Answers[index];
		if (!entry.Done) {
			entry.Done = true;
			AITriggerTypeClass * trigger = AITriggerTypes[index];
			std::vector<int> costs;
			std::vector<std::vector<int>> answers;
			if (trigger != NULL) {
				Add_Team(trigger->Get_First_TeamType(), costs, answers);
				Add_Team(trigger->Get_Second_TeamType(), costs, answers);
			}
			AILearn::Team_Answer(costs, answers, entry.Answer);
		}
		return(entry);
	}

	// Where a trigger stands in the house's last draw, -1 when it was not in it.
	int Draw_Slot(HouseState const & state, int index)
	{
		auto const found = std::lower_bound(state.DrawIndex.begin(), state.DrawIndex.end(), index);
		return(found != state.DrawIndex.end() && *found == index ? (int)(found - state.DrawIndex.begin()) : -1);
	}

	// The fading after an event, with a line for each piece of evidence that halved.
	void Event(HouseClass const * house, HouseState & state, char const * what, AILearn::Values const & values)
	{
		AILearn::Record & record = Edit(state);
		int const halved = AILearn::Note_Event(record, values);
		if (halved == 0) {
			return;
		}
		char kinds[64] = "";
		for (int kind = 0; kind < AILearn::KINDS; kind++) {
			if ((halved >> kind) & 1) {
				std::snprintf(kinds + strlen(kinds), sizeof(kinds) - strlen(kinds), "%s%s=%d", kinds[0] != '\0' ? "," : "", AILearn::Kind_Name(kind),
					record.Evidence[kind]);
			}
		}
		char sides[96] = "";
		for (int side = 0; side < AILearn::SIDES; side++) {
			if ((halved >> (AILearn::KINDS + 1 + side)) & 1) {
				std::snprintf(sides + strlen(sides), sizeof(sides) - strlen(sides), "%s%s=%d", sides[0] != '\0' ? "," : "", AILearn::Side_Name(side),
					record.Side[side]);
			}
		}
		AI_Log(house, "LEARN_FADE event=%s events=%d kinds=%s cloak=%d sides=%s", what, record.Events, kinds[0] != '\0' ? kinds : "none",
			((halved >> AILearn::KINDS) & 1) != 0 ? record.Cloak : -1, sides[0] != '\0' ? sides : "none");
	}

	// A wave was sent: the fading of the evidence, and of the attack times by waves without an attack on its base.
	void Wave(HouseClass const * house, HouseState & state, AILearn::Values const & values)
	{
		Event(house, state, "wave", values);
		if (state.Record.Attacks.empty() && state.Record.WhenQuiet == 0) {
			return;
		}
		AILearn::Record & edit = Edit(state);
		int const attacks = (int)edit.Attacks.size();
		int const last = attacks > 0 ? edit.Attacks.back() : -1;
		if (AILearn::When_Wave(edit, values)) {
			AI_Log(house, "LEARN_FADE what=when attacks=%d last=%d waves=%d", attacks, last, values.FadeEvents);
		}
	}

	int Find_Foot_Index(FootClass * const * members, int count, int id)
	{
		for (int index = 0; index < count; index++) {
			if (members[index] != NULL && members[index]->ID == id) {
				return(index);
			}
		}
		return(-1);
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

	bool Is_Rail_Only_Cell(Cell const & cell)
	{
		if (!Map.In_Radar(cell)) {
			return(false);
		}
		CellClass const & c = Map[cell];
		int const further = IsometricTileTypeClass::Further_Set(c.ITType);
		NarrowHigh::SpanStruct span;
		bool const narrow_rail_span = NarrowHigh::Span_From(c, span) && span.IsRail;
		return(AIBase::Is_Rail_Only_Endpoint(
			c.Land_Type() == LAND_RAILROAD,
			c.Is_Overlay_Elevated_Rail(),
			c.Is_Overlay_Rail_Bridge(),
			HalfCliff::Is_ElevRail_Tunnel(further) || c.Is_Tile_Rail_Tunnel(),
			further == HalfCliff::FURTHER_STONE_RAIL_TUNNELS || further == HalfCliff::FURTHER_LIT_RAIL_TUNNELS,
			NarrowHigh::Is_Rail_Deck(c),
			narrow_rail_span,
			c.Is_Tile_Train_Bridge()));
	}

	bool Is_Rail_Only_Connection(ZoneConnectionClass const & connection)
	{
		bool const from_rail = Is_Rail_Only_Cell(connection.From);
		bool const to_rail = Is_Rail_Only_Cell(connection.To);
		bool deck_rail = false;
		if (!from_rail && !to_rail && connection.Type == 0) {
			int const dx = connection.To.X - connection.From.X;
			int const dy = connection.To.Y - connection.From.Y;
			if ((dx == 0 && std::abs(dy) >= 2) || (dy == 0 && std::abs(dx) >= 2)) {
				Cell const deck(
					(short)(connection.From.X + (dx > 0 ? 1 : (dx < 0 ? -1 : 0))),
					(short)(connection.From.Y + (dy > 0 ? 1 : (dy < 0 ? -1 : 0))));
				if (Map.In_Radar(deck)) {
					CellClass const & dc = Map[deck];
					deck_rail = NarrowHigh::Is_Rail_Deck(dc) || dc.Is_Overlay_Rail_Bridge() || dc.Is_Overlay_Elevated_Rail();
				}
			}
		}
		return(AIBase::Is_Rail_Only_Crossing(from_rail, to_rail, deck_rail));
	}

	int Foot_Movement_Zone(FootClass const * foot)
	{
		if (foot == NULL || foot->TClass == NULL) {
			return(-1);
		}
		bool const is_train = (foot->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(foot)->Class->IsTrain);
		Cell const dest = foot->Destination_Coord().As_Cell();
		if (Map.In_Radar(dest)) {
			bool const dest_bridge = foot->Is_Moving_Onto_Bridge()
				&& AIBase::Is_Walkable_Bridge_For(Map[dest].IsUnderBridge, Map[dest].Is_Overlay_Elevated_Rail(), is_train, foot->Uses_Water_Surface_Only());
			int const zone = Map.Get_Cell_Zone(dest, foot->TClass->MZone, dest_bridge);
			if (zone >= 0) {
				return(zone);
			}
		}
		Cell const here = Cell_Of(foot);
		if (!Map.In_Radar(here)) {
			return(-1);
		}
		bool const here_bridge = foot->IsOnBridge
			&& AIBase::Is_Walkable_Bridge_For(Map[here].IsUnderBridge, Map[here].Is_Overlay_Elevated_Rail(), is_train, foot->Uses_Water_Surface_Only());
		int const zone = Map.Get_Cell_Zone(here, foot->TClass->MZone, here_bridge);
		return(zone >= 0 ? zone : Map.Get_Cell_Zone(here, foot->TClass->MZone, false));
	}

	// The armed enemy objects the house knows within radius cells of (x,y), by worth.
	int Known_Defence(HouseClass const * house, int x, int y, int radius)
	{
		int total = 0;
		auto count = [&](TechnoClass const * techno, bool building) {
			if (!Breathing(techno) || techno->House == NULL
				|| !AIArmy::Enemy_Owner(house->Is_Ally(techno->House), techno->House->Class != NULL && techno->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL)
				|| !AIVision::Is_Known(techno, house)) {
				return;
			}
			bool const armed = building
				? AI_Building_Is_Armed(static_cast<BuildingClass const *>(techno))
				: techno->Is_Weapon_Equipped();
			if (!armed) {
				return;
			}
			Cell const cell = Cell_Of(techno);
			if (AILearn::Straight(cell.X, cell.Y, x, y) <= radius) {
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

	// The passable crossings of the map (road bridge spans and road tunnels), each with whether the house avoids it for a target.
	std::vector<AILearn::Way> Ways(AILearn::Record const & record, int tx, int ty, int needed, AILearn::Values const & values, bool & any_avoided)
	{
		std::vector<AILearn::Way> ways;
		any_avoided = false;
		for (int index = 0; index < Map.ZoneConnections.Count(); index++) {
			ZoneConnectionClass const & connection = Map.ZoneConnections[index];
			if (!connection.IsPassable || Is_Rail_Only_Connection(connection)) {
				continue;
			}
			AILearn::Way way;
			way.FromX = connection.From.X;
			way.FromY = connection.From.Y;
			way.ToX = connection.To.X;
			way.ToY = connection.To.Y;
			way.Avoid = AILearn::Avoided(record, way.FromX, way.FromY, tx, ty, needed, values);
			any_avoided = any_avoided || way.Avoid;
			ways.push_back(way);
		}
		return(ways);
	}

	// The spot whose sensor reach covers the yard and the factories: the middle of the house's construction yards and
	// factories.
	bool Home_Spot(HouseClass const * house, Cell & spot)
	{
		int64_t sx = 0;
		int64_t sy = 0;
		int count = 0;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building->House != house || !Breathing(building) || (!building->Class->IsConstructionYard && !building->Class->Is_Factory())) {
				continue;
			}
			Cell const cell = Cell_Of(building);
			sx += cell.X;
			sy += cell.Y;
			count++;
		}
		if (count == 0) {
			return(false);
		}
		spot = Cell((int)(sx / count), (int)(sy / count));
		return(true);
	}

	bool Has_Radar(HouseClass const * house)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building->House == house && Breathing(building) && building->Class->IsRadar) {
				return(true);
			}
		}
		return(false);
	}

	// Does a sensor array of the house cover the cell (one at a time)?
	bool Covered(HouseClass const * house, Cell const & spot)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * building = Buildings[index];
			if (building->House == house && Breathing(building) && building->Class->IsSensorArray) {
				Cell const cell = Cell_Of(building);
				if (AILearn::Straight(cell.X, cell.Y, spot.X, spot.Y) <= std::max(1, (int)building->Class->CloakRadiusInCells)) {
					return(true);
				}
			}
		}
		return(false);
	}

	// The cost of the cheapest mobile sensor the house could order (whether or not it can pay for it now); -1 none.
	int Sensor_Cost(HouseClass * house)
	{
		int best = -1;
		for (int index = 0; index < UnitTypes.Count(); index++) {
			UnitTypeClass const * type = UnitTypes[index];
			if (type == NULL || type->IsToHarvest || AISearchControl::Sensor_Radius(type) <= 0 || !AIScoutControl::Can_Order(house, type, true)) {
				continue;
			}
			int const cost = type->Cost_Of(house);
			if (best < 0 || cost < best) {
				best = cost;
			}
		}
		return(best);
	}

	// The cost of the dearest armed base defence the house can build now (a learned tower must be worth less than what
	// came from its side); -1 none.
	int Tower_Cost(HouseClass * house)
	{
		int best = -1;
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypeClass const * type = BuildingTypes[index];
			if (type == NULL || !type->IsBaseDefense || type->IsWall || type->Get_Weapon(0) == NULL || type->Get_Weapon(0)->Weapon == NULL
				|| !house->AI_Can_Produce(type)) {
				continue;
			}
			best = std::max(best, type->Cost_Of(house));
		}
		return(best);
	}

	void Note_Adaptations(HouseClass const * house, HouseState & state, AILearn::Values const & values)
	{
		AILearn::Record const & record = state.Record;
		for (int kind = 0; kind < AILearn::KINDS; kind++) {
			int const pressure = AILearn::Pressure(record, kind, values);
			bool const noted = ((record.Noted >> kind) & 1) != 0;
			if (!noted && pressure >= 50) {
				AILearn::Record & edit = Edit(state);
				edit.Noted |= 1 << kind;
				AILearn::Add_Adapt(edit, Frame, AILearn::ADAPT_KIND, kind, edit.Losses[kind]);
				AI_Log(house, "LEARN_ADAPT what=kind kind=%s answer=%s losses=%d evidence=%d pressure=%d", AILearn::Kind_Name(kind), AILearn::Answer_Name(kind),
					edit.Losses[kind], edit.Evidence[kind], pressure);
			} else if (noted && pressure < 25) {
				AILearn::Record & edit = Edit(state);
				edit.Noted &= ~(1 << kind);
				AI_Log(house, "LEARN_FADE what=kind kind=%s evidence=%d pressure=%d", AILearn::Kind_Name(kind), edit.Evidence[kind], pressure);
			}
		}
	}

	// Idle defenders at home walk to the favoured side (every SidePeriod frames).
	void Watch_Pass(HouseClass const * house, HouseState & state, AILearn::Values const & values)
	{
		int const side = state.Record.Watch;
		Cell home;
		if (side < 0 || values.SideCells <= 0 || !Home_Of(house, home)) {
			return;
		}
		int vx = 0;
		int vy = 0;
		AILearn::Side_Vector(side, vx, vy);
		int const wx = std::clamp(home.X + vx * values.SideCells / 100, 1, Map.Table_Side() - 2);
		int const wy = std::clamp(home.Y + vy * values.SideCells / 100, 1, Map.Table_Side() - 2);
		int const leash = std::max(1, Rule->AIOverhaul.DefenceLeash);
		static int const spread_x[9] = { 0, 1, -1, 0, 0, 1, -1, 1, -1 };
		static int const spread_y[9] = { 0, 0, 0, 1, -1, 1, -1, -1, 1 };
		int moved = 0;
		auto move = [&](FootClass * foot) {
			if (!Breathing(foot) || foot->House != house || foot->Team != NULL || !foot->IsTeamRecruitable || !foot->Is_Weapon_Equipped()
				|| foot->TarCom != NULL || foot->NavCom != NULL || (foot->Locomotion != NULL && foot->Locomotion->Is_Moving()) || AIDefend::Is_Defending(foot)) {
				return;
			}
			MissionType const mission = foot->Get_Mission();
			if (mission != MISSION_GUARD && mission != MISSION_GUARD_AREA && mission != MISSION_SLEEP) {
				return;
			}
			if (foot->RTTI == RTTI_UNIT) {
				UnitTypeClass const * type = static_cast<UnitClass const *>(foot)->Class;
				if (type->IsToHarvest || type->IsToVeinHarvest || type->DeploysInto != NULL || type->IsDeployToFire) {
					return;
				}
			} else {
				InfantryTypeClass const * type = static_cast<InfantryClass const *>(foot)->Class;
				if (type->IsEngineer || type->IsAgent || type->IsThief || type->IsCapture) {
					return;
				}
			}
			Cell const here = Cell_Of(foot);
			if (AILearn::Straight(here.X, here.Y, home.X, home.Y) > leash || AILearn::Straight(here.X, here.Y, wx, wy) <= 3) {
				return;
			}
			Cell const want(std::clamp(wx + spread_x[moved % 9] * 2, 1, Map.Table_Side() - 2), std::clamp(wy + spread_y[moved % 9] * 2, 1, Map.Table_Side() - 2));
			int const zone = Foot_Movement_Zone(foot);
			Cell dest = Map.Nearby_Location(want, foot->TClass->Speed, zone, foot->TClass->MZone);
			if (dest == CELL_NONE) {
				return;
			}
			if (foot->RTTI == RTTI_INFANTRY) {
				dest = static_cast<InfantryClass *>(foot)->Clear_Of_Tiberium(dest);
			}
			foot->Assign_Target(NULL);
			foot->Assign_Mission(MISSION_GUARD_AREA);
			foot->ArchiveTarget = &Map[dest];
			foot->Assign_Destination(&Map[dest]);
			moved++;
		};
		for (int index = 0; index < Units.Count(); index++) {
			move(Units[index]);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			move(Infantry[index]);
		}
		if (moved > 0) {
			AILearn::Record & edit = Edit(state);
			edit.Watches++;
			edit.Moved += moved;
			AI_Log(house, "LEARN_WATCH side=%s at=%d,%d moved=%d", AILearn::Side_Name(side), wx, wy, moved);
		}
	}

	void Side_Step(HouseClass * house, HouseState & state, AILearn::Values const & values)
	{
		int const favoured = AILearn::Favoured_Side(state.Record, values);
		if (favoured != state.Record.Watch) {
			AILearn::Record & edit = Edit(state);
			int const before = edit.Watch;
			edit.Watch = favoured;
			AI_Log(house, "LEARN_SIDE from=%s to=%s value=%d", AILearn::Side_Name(before), AILearn::Side_Name(favoured),
				favoured >= 0 ? edit.Side[favoured] : 0);
			if (favoured >= 0) {
				AILearn::Add_Adapt(edit, Frame, AILearn::ADAPT_SIDE, favoured, edit.Side[favoured]);
			}
		}
		if (state.Record.Watch < 0) {
			return;
		}
		if ((((int)Frame + (int)house->HeapID) / TICK) % std::max(1, values.SidePeriod / TICK) == 0) {
			Watch_Pass(house, state, values);
		}
		// A tower toward that side, when what came from it was worth more than the tower.
		if (state.Record.TowerPending < 0 && state.Record.Towers < values.Towers && house->ConYards.Count() > 0) {
			int const cost = Tower_Cost(house);
			if (AILearn::Tower_Due(state.Record, state.Record.Watch, cost, values)) {
				int const next = house->Base.Next_Buildable_Index();
				BaseNodeClass const node((StructType)-1, Cell(0, 0));	// a base defence node: the planner picks its type and place
				if (next >= 0) {
					house->Base.Nodes.Insert_After(next - 1, node);
				} else {
					house->Base.Nodes.Add(node);
				}
				AILearn::Record & edit = Edit(state);
				edit.TowerPending = edit.Watch;
				AI_Log(house, "LEARN_TOWER then=queued side=%s value=%d tower=%d towers=%d node=%d", AILearn::Side_Name(edit.Watch), edit.Side[edit.Watch],
					cost, edit.Towers, next);
			}
		}
	}

	void Sensor_Step(HouseClass * house, HouseState & state, AILearn::Values const & values)
	{
		AILearn::Record const & record = state.Record;
		if (values.Sensor == 0 && record.SensorState == AILearn::SENSOR_NONE) {
			return;
		}
		bool const from_rules = AIPersonality::From_Rules(house);
		int const mode = from_rules ? AIPersonality::Home_Sensor(house) : AIStyles::SENSOR_AFTER_LOSSES;
		if (record.SensorState == AILearn::SENSOR_NONE && record.Cloak <= 0 && mode != AIStyles::SENSOR_PRECAUTION) {
			return;
		}
		Cell spot;
		bool const has_spot = Home_Spot(house, spot);
		bool const covered = has_spot && Covered(house, spot);
		int const cost = record.SensorState == AILearn::SENSOR_HELD ? 0 : Sensor_Cost(house);
		bool const radar = Has_Radar(house);
		int const loss_ready = (cost >= 0 && record.Cloak > cost) ? std::max(1, record.CloakLosses) : 0;
		bool const nod = (from_rules && mode == AIStyles::SENSOR_PRECAUTION && radar) ? AIPersonality::Enemy_May_Be_Nod(house) : false;
		bool const style_wants = from_rules
			? (radar && AIStyles::Home_Sensor_Wanted(mode, radar, nod, loss_ready))
			: (radar && loss_ready > 0);
		bool const due = record.SensorNext < 0 || Frame >= record.SensorNext;
		// tactics-2441: Turtle and Urbanist deploy one precaution sensor at home once they own radar and an enemy is or may
		// be Nod; Balanced and Steamroller deploy after losses to units that cloak; Rusher and Guerrilla never deploy one.
		if (values.Sensor != 0 && has_spot && !covered && cost >= 0 && radar && due && loss_ready > 0
			&& from_rules && mode < AIStyles::SENSOR_AFTER_LOSSES && record.SensorState == AILearn::SENSOR_NONE) {
			AILearn::Record & edit = Edit(state);
			edit.SensorNext = Frame + values.SensorRetry;
			AI_Log(house, "LEARN_SENSOR then=none why=style home_sensor=%d cloak=%d losses=%d retry=%d", mode, edit.Cloak,
				edit.CloakLosses, edit.SensorNext);
			return;
		}
		bool const want = values.Sensor != 0 && has_spot && !covered && cost >= 0 && style_wants && due;
		switch (record.SensorState) {
			case AILearn::SENSOR_NONE:
			{
				if (!want) {
					return;
				}
				int const id = AIScoutControl::Take_Sensor(house, -1);
				if (id >= 0) {
					AILearn::Record & edit = Edit(state);
					edit.SensorState = AILearn::SENSOR_HELD;
					edit.SensorId = id;
					AI_Log(house, "LEARN_SENSOR then=take id=%d how=idle spot=%d,%d cloak=%d losses=%d cost=%d", id, spot.X, spot.Y, edit.Cloak, edit.CloakLosses, cost);
					return;
				}
				int const type = AIScoutControl::Sensor_Type(house);
				if (type < 0) {
					return;	// none it can pay for now: the next step looks again
				}
				AILearn::Record & edit = Edit(state);
				edit.SensorState = AILearn::SENSOR_WANTED;
				edit.SensorType = type;
				edit.SensorOrders++;
				AI_Log(house, "LEARN_SENSOR then=order type=%s spot=%d,%d cloak=%d losses=%d cost=%d", UnitTypes[type]->Name(), spot.X, spot.Y, edit.Cloak,
					edit.CloakLosses, cost);
				return;
			}

			case AILearn::SENSOR_WANTED:
				if (!want) {
					AILearn::Record & edit = Edit(state);
					edit.SensorState = AILearn::SENSOR_NONE;
					edit.SensorType = -1;
					AI_Log(house, "LEARN_SENSOR then=cancel why=%s", covered ? "covered" : "evidence_faded");
				}
				return;

			case AILearn::SENSOR_BUILT:
			{
				int const id = AIScoutControl::Take_Sensor(house, record.SensorId);
				if (id == -2) {
					return;	// still leaving its factory
				}
				AILearn::Record & edit = Edit(state);
				if (id < 0) {
					edit.SensorState = AILearn::SENSOR_NONE;
					edit.SensorId = -1;
					AI_Log(house, "LEARN_SENSOR then=none why=built_unusable");
					return;
				}
				edit.SensorState = AILearn::SENSOR_HELD;
				AI_Log(house, "LEARN_SENSOR then=take id=%d how=built", id);
				return;
			}

			case AILearn::SENSOR_HELD:
			{
				FootClass * sensor = AIScoutControl::Sensor_Unit(house, record.SensorId);
				if (sensor == NULL) {
					AILearn::Record & edit = Edit(state);
					AI_Log(house, "LEARN_SENSOR then=lost id=%d", edit.SensorId);
					edit.SensorState = AILearn::SENSOR_NONE;
					edit.SensorId = -1;
					return;
				}
				if (!has_spot || covered) {
					AIScoutControl::Free_Sensor(house, record.SensorId, covered ? "home_covered" : "no_home");
					AILearn::Record & edit = Edit(state);
					edit.SensorState = AILearn::SENSOR_NONE;
					edit.SensorId = -1;
					return;
				}
				int const id = record.SensorId;
				int const done = AIScoutControl::Deploy_Sensor(house, id, spot.X, spot.Y, values.SensorReach);
				if (done == 0) {
					return;
				}
				AILearn::Record & edit = Edit(state);
				edit.SensorState = AILearn::SENSOR_NONE;
				edit.SensorId = -1;
				if (done > 0) {
					edit.SensorDeploys++;
					edit.SensorNext = Frame + values.SensorRetry;	// no second sensor ordered while this one unfolds
					AILearn::Add_Adapt(edit, Frame, AILearn::ADAPT_SENSOR, 0, edit.CloakLosses);
					Cell const here = Cell_Of(sensor);
					AI_Log(house, "LEARN_SENSOR then=deploy id=%d at=%d,%d spot=%d,%d cloak=%d losses=%d", id, here.X, here.Y, spot.X, spot.Y, edit.Cloak,
						edit.CloakLosses);
					AI_Log(house, "LEARN_ADAPT what=sensor losses=%d evidence=%d", edit.CloakLosses, edit.Cloak);
				} else {
					edit.SensorNext = Frame + values.SensorRetry;
					AI_Log(house, "LEARN_SENSOR then=free id=%d why=cannot_deploy retry=%d", id, edit.SensorNext);
				}
				return;
			}

			default:
				Edit(state).SensorState = AILearn::SENSOR_NONE;
				return;
		}
	}

	// The LERN record of the memory block.
	void Write_Record(HouseClass const * house, AIBlock::Writer & out)
	{
		HouseState const * state = State_Of(house);
		AILearn::Write(state != NULL ? state->Record : AILearn::Record{}, out);
	}

	void Read_Record(HouseClass * house, AIBlock::Reader & in)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			AILearn::Read(state->Record, in);
			state->Dirty = true;
			state->DrawIndex.clear();
			state->DrawFactor.clear();
			state->DrawDelta.clear();
		}
	}

	void Clear_Record(HouseClass * house)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			*state = HouseState{};
		}
		Answers.clear();	// the rules of the next scenario may differ
	}

	uint32_t Digest_Record(HouseClass const * house)
	{
		HouseState * state = State_Of(house);
		if (state == NULL) {
			return(0);
		}
		if (state->Dirty) {
			state->Digest = AILearn::Digest(state->Record);
			state->Dirty = false;
		}
		return(state->Digest);
	}

	bool const Registered = AIMemory::Register({ AIBlock::Tag('L', 'E', 'R', 'N'), Write_Record, Read_Record, Clear_Record, Digest_Record });
}


bool AILearnControl::Runs(HouseClass const * house)
{
	return(Registered && State_Of(house) != NULL && AIFix::New_Learn(house));
}


void AILearnControl::House_AI(HouseClass * house)
{
	if (house == NULL || house->IsDefeated || !Runs(house) || ((int)Frame + (int)house->HeapID) % TICK != 0) {
		return;
	}
	HouseState & state = *State_Of(house);
	AILearn::Values const values = Values_Now();
	Note_Adaptations(house, state, values);
	Side_Step(house, state, values);
	Sensor_Step(house, state, values);
}


void AILearnControl::Note_Kill(TechnoClass const * victim, TechnoClass const * source)
{
	if (victim == NULL || source == NULL || victim->House == NULL || source->House == NULL || victim->TClass == NULL || !Runs(victim->House)
		|| !AIBase::Active_Enemy_Owner(victim->House->Is_Ally(source->House), source->House->Class != NULL && source->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL)) {
		return;
	}
	HouseClass const * house = victim->House;
	HouseState & state = *State_Of(house);
	AILearn::Values const values = Values_Now();
	int const percent = Level_Percent(house, values);
	int const value = victim->TClass->Cost_Of(victim->House);
	if (value <= 0 || percent <= 0) {
		return;
	}
	// What cloaks: a type that cloaks on its own (the Stealth Tank), or a killer hidden by a cloak when it fired.
	if (source->IsCloakable || source->TClass->IsCloakable || source->Cloak == CLOAKED) {
		AILearn::Record & edit = Edit(state);
		AILearn::Note_Cloak_Loss(edit, value, percent);
		AI_Log(house, "LEARN_LOSS kind=cloak victim=%s by=%s value=%d evidence=%d losses=%d", victim->TClass->Name(), source->TClass->Name(), value, edit.Cloak,
			edit.CloakLosses);
	}
	if (!victim->Is_Foot()) {
		return;	// What killed its units, by kind; a lost building teaches the side (Base_Attacker) and the sensor only.
	}
	int const kind = Kind_Of(source);
	if (kind < 0) {
		return;
	}
	AILearn::Record & edit = Edit(state);
	AILearn::Note_Loss(edit, kind, value, percent);
	AI_Log(house, "LEARN_LOSS kind=%s victim=%s by=%s value=%d evidence=%d losses=%d pressure=%d", AILearn::Kind_Name(kind), victim->TClass->Name(),
		source->TClass->Name(), value, edit.Evidence[kind], edit.Losses[kind], AILearn::Pressure(edit, kind, values));
}


void AILearnControl::Draw_Prepare(HouseClass const * house, std::vector<int> const & drawable)
{
	if (!Runs(house)) {
		return;
	}
	HouseState & state = *State_Of(house);
	state.DrawIndex.clear();
	state.DrawFactor.clear();
	state.DrawDelta.clear();
	AILearn::Values const values = Values_Now();
	int pressure[AILearn::KINDS] = {};
	bool any = false;
	for (int kind = 0; kind < AILearn::KINDS; kind++) {
		pressure[kind] = AILearn::Pressure(state.Record, kind, values);
		any = any || pressure[kind] > 0;
	}
	if (!any) {
		return;	// no evidence: every trigger keeps its own weight
	}
	std::vector<AILearn::Drawable> draws;
	for (int index : drawable) {
		if (index < 0 || index >= AITriggerTypes.Count() || AITriggerTypes[index] == NULL
			|| (!state.DrawIndex.empty() && index <= state.DrawIndex.back())) {
			continue;
		}
		AITriggerTypeClass * trigger = AITriggerTypes[index];
		AILearn::Drawable draw;
		draw.Start = trigger->Get_Start_Weight();
		draw.Own = AIAttackControl::Own_Weight(house, trigger, index);
		draw.Defence = trigger->Is_Base_Defense_Pick();
		TriggerAnswer const & answer = Answer_Of(index);
		std::copy(answer.Answer, answer.Answer + AILearn::KINDS, draw.Answer);
		draws.push_back(draw);
		state.DrawIndex.push_back(index);
	}
	AILearn::Draw_Factors(draws, pressure, values, state.DrawFactor, state.DrawDelta);
}


int AILearnControl::Weight(HouseClass const * house, AITriggerTypeClass * trigger, int index, int own)
{
	if (trigger == NULL || !Runs(house)) {
		return(own);
	}
	HouseState const & state = *State_Of(house);
	int const slot = Draw_Slot(state, index);
	if (slot < 0 || slot >= (int)state.DrawDelta.size() || state.DrawDelta[slot] == 0) {
		return(own);
	}
	return(AILearn::Learned_Weight(own, state.DrawDelta[slot]));
}


void AILearnControl::Pick_Made(HouseClass const * house, int trigger)
{
	if (trigger < 0 || trigger >= AITriggerTypes.Count() || AITriggerTypes[trigger] == NULL || !Runs(house)) {
		return;
	}
	HouseState & state = *State_Of(house);
	int const slot = Draw_Slot(state, trigger);
	if (slot < 0 || slot >= (int)state.DrawFactor.size() || state.DrawFactor[slot] == 100) {
		return;
	}
	AILearn::Values const values = Values_Now();
	AITriggerTypeClass * type = AITriggerTypes[trigger];
	TriggerAnswer const & answer = Answer_Of(trigger);
	AI_Log(house, "LEARNPICK trigger=%s factor=%d delta=%d start=%d answer=%d,%d,%d,%d pressure=%d,%d,%d,%d group=%s", type->Name(), state.DrawFactor[slot],
		state.DrawDelta[slot], type->Get_Start_Weight(), answer.Answer[0], answer.Answer[1], answer.Answer[2], answer.Answer[3],
		AILearn::Pressure(state.Record, 0, values), AILearn::Pressure(state.Record, 1, values), AILearn::Pressure(state.Record, 2, values),
		AILearn::Pressure(state.Record, 3, values), type->Is_Base_Defense_Pick() ? "defence" : "attack");
}


void AILearnControl::Wave_Sent(HouseClass const * house)
{
	if (!Runs(house)) {
		return;
	}
	Wave(house, *State_Of(house), Values_Now());
}


void AILearnControl::Base_Attack(HouseClass const * house)
{
	if (!Runs(house)) {
		return;
	}
	HouseState & state = *State_Of(house);
	AILearn::Values const values = Values_Now();
	AILearn::Note_Attack(Edit(state), Frame);
	Event(house, state, "attack", values);
}


void AILearnControl::Base_Attacker(HouseClass const * house, TechnoClass const * enemy)
{
	if (enemy == NULL || enemy->House == NULL || !Runs(house)
		|| !AIBase::Active_Enemy_Owner(house->Is_Ally(enemy->House), enemy->House->Class != NULL && enemy->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL)) {
		return;
	}
	Cell home;
	if (!Home_Of(house, home)) {
		return;
	}
	HouseState & state = *State_Of(house);
	AILearn::Values const values = Values_Now();
	Cell const at = Cell_Of(enemy);
	int const side = AILearn::Side_Of(at.X - home.X, at.Y - home.Y);
	int const value = Worth(enemy);
	if (side < 0 || value <= 0) {
		return;
	}
	AILearn::Record & edit = Edit(state);
	AILearn::Note_Side(edit, side, value, Level_Percent(house, values));
	AI_Log(house, "LEARN_BASEHIT side=%s by=%s at=%d,%d value=%d evidence=%d", AILearn::Side_Name(side), enemy->TClass->Name(), at.X, at.Y, value,
		edit.Side[side]);
}


void AILearnControl::Weak_Target(HouseClass const * house, int & x, int & y)
{
	if (!Runs(house) || x < 0 || y < 0) {
		return;
	}
	AILearn::Values const values = Values_Now();
	if (Level_Percent(house, values) <= 0 || values.WeakRange <= 0) {
		return;
	}
	int const centre = Known_Defence(house, x, y, values.WeakRadius);
	if (centre <= 0) {
		return;
	}
	Cell home;
	bool const has_home = Home_Of(house, home);
	int best = -1;
	int best_defence = 0;
	int best_distance = 0;
	Cell best_cell;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (!Breathing(building) || building->House == NULL
			|| !AIArmy::Enemy_Owner(house->Is_Ally(building->House), building->House->Class != NULL && building->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL)
			|| !AIVision::Is_Known(building, house) || building->Class->IsWall || building->Class->IsBaseDefense || AI_Building_Is_Armed(building)) {
			continue;
		}
		Cell const cell = Cell_Of(building);
		if (AILearn::Straight(cell.X, cell.Y, x, y) > values.WeakRange) {
			continue;
		}
		int const defence = Known_Defence(house, cell.X, cell.Y, values.WeakRadius);
		int const distance = has_home ? AILearn::Straight(home.X, home.Y, cell.X, cell.Y) : 0;
		if (best < 0 || defence < best_defence || (defence == best_defence && distance < best_distance)) {
			best = index;
			best_defence = defence;
			best_distance = distance;
			best_cell = cell;
		}
	}
	if (best < 0 || !AILearn::Weaker(best_defence, centre, values)) {
		return;
	}
	HouseState & state = *State_Of(house);
	Edit(state).Weak++;
	AI_Log(house, "LEARN_WEAK from=%d,%d to=%d,%d building=%s defence=%d centre=%d", x, y, best_cell.X, best_cell.Y, Buildings[best]->Class->Name(), best_defence,
		centre);
	x = best_cell.X;
	y = best_cell.Y;
}


void AILearnControl::Army_Left(HouseClass const * house, AIArmy::Army & army)
{
	if (!Runs(house)) {
		return;
	}
	HouseState & state = *State_Of(house);
	AILearn::Values const values = Values_Now();
	Wave(house, state, values);
	AILearn::Record & record = Edit(state);
	record.ArmyId = army.Id;
	record.ArmyCrossX = -1;
	record.ArmyCrossY = -1;
	record.Nears = 0;
	std::fill(record.NearX, record.NearX + AILearn::MAX_NEAR, 0);
	std::fill(record.NearY, record.NearY + AILearn::MAX_NEAR, 0);
	record.ArmyTargetX = army.TargetX;
	record.ArmyTargetY = army.TargetY;
	record.ViaArmy = -1;
	int const needed = AILearn::Needed(values.CrossFails, Level_Percent(house, values));
	bool any_avoided = false;
	std::vector<AILearn::Way> const ways = Ways(record, army.TargetX, army.TargetY, needed, values, any_avoided);
	if (!any_avoided) {
		return;
	}
	int nx = 0;
	int ny = 0;
	int const way = AILearn::Pick_Way(ways, army.HomeX, army.HomeY, army.TargetX, army.TargetY, values.CrossDetour, nx, ny);
	if (way < 0) {
		return;	// none: Home_Wait made it leave later
	}
	for (int route = 0; route < AILearn::MAX_ROUTES; route++) {
		record.StageX[route] = army.StageX[route];
		record.StageY[route] = army.StageY[route];
		if (route < army.Routes) {
			army.StageX[route] = nx;
			army.StageY[route] = ny;
		}
	}
	record.ViaArmy = army.Id;
	record.ViaX = nx;
	record.ViaY = ny;
	record.Vias++;
	int fails = 0;
	for (AILearn::Crossing const & crossing : record.Crossings) {
		if (AILearn::Straight(crossing.TargetX, crossing.TargetY, army.TargetX, army.TargetY) <= values.CrossTarget) {
			fails = std::max(fails, crossing.Fails);
		}
	}
	AILearn::Add_Adapt(record, Frame, AILearn::ADAPT_CROSS, 0, fails);
	AI_Log(house, "LEARN_CROSS army=%d then=via at=%d,%d crossing=%d,%d target=%d,%d fails=%d", army.Id, nx, ny, ways[way].FromX, ways[way].FromY, army.TargetX,
		army.TargetY, fails);
}


int AILearnControl::Home_Wait(HouseClass const * house, AIArmy::Army const & army)
{
	if (!Runs(house) || army.GoNow != 0) {
		return(0);
	}
	HouseState & state = *State_Of(house);
	AILearn::Values const values = Values_Now();
	int const percent = Level_Percent(house, values);
	int wait = AILearn::When_Wait(state.Record, Frame, AILearn::Needed(values.WhenAttacks, percent), values);
	if (wait > 0) {
		AILearn::Record & edit = Edit(state);
		edit.Holds++;
		if (edit.Holds == 1) {
			AILearn::Add_Adapt(edit, Frame, AILearn::ADAPT_WHEN, 0, (int)edit.Attacks.size());
		}
		AI_Log(house, "LEARN_WHEN army=%d then=hold wait=%d last_attack=%d interval=%d", army.Id, wait, edit.Attacks.back(),
			AILearn::Attack_Interval(edit, AILearn::Needed(values.WhenAttacks, percent)));
	}
	if (state.Record.WaitArmy != army.Id && army.TargetX >= 0) {
		bool any_avoided = false;
		int const needed = AILearn::Needed(values.CrossFails, percent);
		std::vector<AILearn::Way> const ways = Ways(state.Record, army.TargetX, army.TargetY, needed, values, any_avoided);
		int nx = 0;
		int ny = 0;
		if (any_avoided && AILearn::Pick_Way(ways, army.HomeX, army.HomeY, army.TargetX, army.TargetY, values.CrossDetour, nx, ny) < 0 && values.CrossWait > 0) {
			AILearn::Record & edit = Edit(state);
			edit.WaitArmy = army.Id;
			edit.CrossWaits++;
			wait += values.CrossWait;
			AI_Log(house, "LEARN_CROSS army=%d then=wait wait=%d target=%d,%d why=no_other_crossing", army.Id, values.CrossWait, army.TargetX, army.TargetY);
		}
	}
	return(wait);
}


void AILearnControl::Army_Step(HouseClass const * house, AIArmy::Army const & army, FootClass * const * members, int count)
{
	if (!Runs(house) || members == NULL || count <= 0) {
		return;
	}
	HouseState & state = *State_Of(house);
	AILearn::Record const & record = state.Record;
	if (record.ArmyId != army.Id || record.ArmyCrossX >= 0
		|| (army.Phase != AIArmy::PHASE_MARCH && army.Phase != AIArmy::PHASE_WAIT && army.Phase != AIArmy::PHASE_HOP)) {
		return;
	}
	AILearn::Values const values = Values_Now();
	// Its ground members' cells (an aircraft passing over a crossing takes none).
	std::vector<AILearn::Spot> cells;
	for (int at = 0; at < count; at++) {
		FootClass const * foot = members[at];
		if (!Breathing(foot) || foot->RTTI == RTTI_AIRCRAFT) {
			continue;
		}
		Cell const here = Cell_Of(foot);
		cells.push_back({ here.X, here.Y });
	}
	if (cells.empty()) {
		return;
	}
	bool any_avoided = false;
	std::vector<AILearn::Way> const ways = Ways(record, -1, -1, INT_MAX, values, any_avoided);
	AILearn::Record probe = record;
	bool changed = false;
	int const taken = AILearn::Cross_Step(probe, ways, cells, values.CrossNear, changed);
	if (!changed) {
		return;
	}
	AILearn::Record & edit = Edit(state);
	edit.Nears = probe.Nears;
	std::copy(probe.NearX, probe.NearX + AILearn::MAX_NEAR, edit.NearX);
	std::copy(probe.NearY, probe.NearY + AILearn::MAX_NEAR, edit.NearY);
	if (taken >= 0) {
		AILearn::Way const & way = ways[taken];
		edit.ArmyCrossX = way.FromX;
		edit.ArmyCrossY = way.FromY;
		AI_Log(house, "LEARN_CROSSING army=%d crossing=%d,%d to=%d,%d reach=%d phase=%d", army.Id, way.FromX, way.FromY, way.ToX, way.ToY,
			AILearn::End_Reach(way, values.CrossNear), army.Phase);
	}
}


bool AILearnControl::Via_Reached(HouseClass const * house, AIArmy::Army & army)
{
	if (!Runs(house)) {
		return(false);
	}
	HouseState & state = *State_Of(house);
	if (state.Record.ViaArmy != army.Id || army.Phase != AIArmy::PHASE_MARCH) {
		return(false);
	}
	AILearn::Record & record = Edit(state);
	for (int route = 0; route < AILearn::MAX_ROUTES; route++) {
		army.StageX[route] = record.StageX[route];
		army.StageY[route] = record.StageY[route];
		record.StageX[route] = 0;
		record.StageY[route] = 0;
	}
	record.ViaArmy = -1;
	army.Shot = AIArmy::SHOT_NONE;
	AI_Log(house, "LEARN_VIA army=%d then=march_on at=%d,%d arrived=%d of=%d stage=%d,%d", army.Id, record.ViaX, record.ViaY, AIArmy::Arrived_Count(army.Units),
		(int)army.Units.size(), army.StageX[0], army.StageY[0]);
	return(true);
}


void AILearnControl::Army_End(HouseClass const * house, AIArmy::Army const & army, int members)
{
	if (!Runs(house)) {
		return;
	}
	HouseState & state = *State_Of(house);
	AILearn::Record const & record = state.Record;
	if (record.ArmyId != army.Id) {
		return;
	}
	AILearn::Values const values = Values_Now();
	AILearn::Record & edit = Edit(state);
	bool const reached = army.FightAt >= 0;
	bool const lost = !reached && members <= 0;
	if (edit.ArmyCrossX >= 0 && (reached || lost)) {
		AILearn::Note_Crossing(edit, edit.ArmyCrossX, edit.ArmyCrossY, edit.ArmyTargetX, edit.ArmyTargetY, reached, values);
		int const at = AILearn::Find_Crossing(edit, edit.ArmyCrossX, edit.ArmyCrossY, edit.ArmyTargetX, edit.ArmyTargetY, values);
		int const needed = AILearn::Needed(values.CrossFails, Level_Percent(house, values));
		AI_Log(house, "LEARN_CROSSRESULT army=%d crossing=%d,%d target=%d,%d result=%s fails=%d needed=%d avoided=%d", army.Id, edit.ArmyCrossX, edit.ArmyCrossY,
			edit.ArmyTargetX, edit.ArmyTargetY, reached ? "reached" : "lost", at >= 0 ? edit.Crossings[at].Fails : 0, needed,
			at >= 0 && edit.Crossings[at].Fails >= needed ? 1 : 0);
	}
	edit.ArmyId = -1;
	edit.ArmyCrossX = -1;
	edit.ArmyCrossY = -1;
	edit.ArmyTargetX = -1;
	edit.ArmyTargetY = -1;
	edit.Nears = 0;
	std::fill(edit.NearX, edit.NearX + AILearn::MAX_NEAR, 0);
	std::fill(edit.NearY, edit.NearY + AILearn::MAX_NEAR, 0);
	if (edit.ViaArmy == army.Id) {
		edit.ViaArmy = -1;
	}
}


int AILearnControl::Tower_Quadrant(HouseClass * house, int quadrant, int allowed)
{
	if (!Runs(house)) {
		return(quadrant);
	}
	HouseState & state = *State_Of(house);
	int const side = state.Record.TowerPending;
	if (side < 0 || side >= AILearn::SIDES) {
		return(quadrant);
	}
	int dx = 0;
	int dy = 0;
	AILearn::Side_Vector(side, dx, dy);
	// The base planner's own quadrant of a cell offset (HouseClass::AI_Build_Defense).
	int const mine = std::clamp(DirType(std::atan2((double)-dy, (double)dx)).As_Dir4(), 0, 3);
	AILearn::Record & edit = Edit(state);
	edit.TowerPending = -1;
	if (((allowed >> mine) & 1) == 0) {
		AI_Log(house, "LEARN_TOWER then=planner side=%s quadrant=%d planner=%d why=no_cells_there", AILearn::Side_Name(side), mine, quadrant);
		return(quadrant);
	}
	edit.Towers++;
	AILearn::Add_Adapt(edit, Frame, AILearn::ADAPT_TOWER, side, edit.Side[side]);
	AI_Log(house, "LEARN_TOWER then=placed side=%s quadrant=%d planner=%d towers=%d value=%d", AILearn::Side_Name(side), mine, quadrant, edit.Towers,
		edit.Side[side]);
	return(mine);
}


bool AILearnControl::Sensor_Request(HouseClass * house, int & type)
{
	if (house == NULL || !Runs(house)) {
		return(false);
	}
	AILearn::Record const & record = State_Of(house)->Record;
	if (record.SensorState != AILearn::SENSOR_WANTED || record.SensorType < 0 || record.SensorType >= UnitTypes.Count()) {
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


bool AILearnControl::Sensor_Built(HouseClass * house, TechnoClass * product)
{
	if (house == NULL || product == NULL || product->RTTI != RTTI_UNIT || !Runs(house)) {
		return(false);
	}
	HouseState & state = *State_Of(house);
	if (state.Record.SensorState != AILearn::SENSOR_WANTED || product->TClass->Fetch_Heap_ID() != state.Record.SensorType) {
		return(false);
	}
	FootClass * foot = (FootClass *)product;
	foot->IsTeamRecruitable = false;
	foot->IsAutocreateRecruitable = false;
	AILearn::Record & edit = Edit(state);
	edit.SensorState = AILearn::SENSOR_BUILT;
	edit.SensorId = product->ID;
	edit.SensorType = -1;
	AI_Log(house, "LEARN_SENSOR then=built id=%d unit=%s", product->ID, product->TClass->Name());
	return(true);
}


void AILearnControl::Summary(HouseClass const * house, char * buffer, int size)
{
	if (buffer == NULL || size <= 0) {
		return;
	}
	buffer[0] = '\0';
	if (!Runs(house)) {
		return;
	}
	AILearn::Record const & record = State_Of(house)->Record;
	AILearn::Values const values = Values_Now();
	std::snprintf(buffer, (size_t)size,
		"evidence=%d,%d,%d,%d losses=%d,%d,%d,%d pressure=%d,%d,%d,%d cloak=%d cloak_losses=%d watch=%s watches=%d moved=%d towers=%d vias=%d cross_waits=%d crossings=%d holds=%d attacks=%d weak=%d sensor_orders=%d sensor_deploys=%d adapts=%d events=%d level=%d",
		record.Evidence[0], record.Evidence[1], record.Evidence[2], record.Evidence[3], record.Losses[0], record.Losses[1], record.Losses[2], record.Losses[3],
		AILearn::Pressure(record, 0, values), AILearn::Pressure(record, 1, values), AILearn::Pressure(record, 2, values), AILearn::Pressure(record, 3, values),
		record.Cloak, record.CloakLosses, AILearn::Side_Name(record.Watch), record.Watches, record.Moved, record.Towers, record.Vias, record.CrossWaits,
		(int)record.Crossings.size(), record.Holds, (int)record.Attacks.size(), record.Weak, record.SensorOrders, record.SensorDeploys, (int)record.Adapts.size(),
		record.Events, Level_Percent(house, values));
}


int AILearnControl::Adapt_Count(HouseClass const * house)
{
	if (!Runs(house)) {
		return(0);
	}
	return((int)State_Of(house)->Record.Adapts.size());
}


bool AILearnControl::Adapt_Text(HouseClass const * house, int index, char * buffer, int size)
{
	if (buffer == NULL || size <= 0 || !Runs(house)) {
		return(false);
	}
	AILearn::Record const & record = State_Of(house)->Record;
	if (index < 0 || index >= (int)record.Adapts.size()) {
		return(false);
	}
	AILearn::Adapt_Text(record.Adapts[index], buffer, size);
	return(true);
}
