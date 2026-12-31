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

#include "aitacticsctl.h"

#include "_map.h"
#include "_rules.h"
#include "aiarmy.h"
#include "aiarmyctl.h"
#include "aidefend.h"
#include "aifix.h"
#include "aiknowctl.h"
#include "ailog.h"
#include "aimemory.h"
#include "aipersonality.h"
#include "aircraft.h"
#include "airctype.h"
#include "aiscoutctl.h"
#include "aisearch.h"
#include "aisearchctl.h"
#include "aivision.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "bullettype.h"
#include "cell.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "map.h"
#include "rules.h"
#include "session.h"
#include "spawner.h"
#include "super.h"
#include "suprtype.h"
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
#include <cstdio>
#include <vector>

namespace
{
	constexpr int UPDATE_PERIOD = 15;
	constexpr int FIRESTORM_PERIOD = 5;

	struct HouseState
	{
		AITactics::Record Record;
		uint32_t Digest = 0;
		bool Dirty = false;
	};

	HouseState States[AIVision::HOUSE_SLOTS];

	int Slot_Of(HouseClass const * house)
	{
		if (house == NULL) {
			return(-1);
		}
		int const slot = (int)house->HeapID;
		return(slot >= 0 && slot < AIVision::HOUSE_SLOTS ? slot : -1);
	}

	HouseState * State_Of(HouseClass const * house)
	{
		int const slot = Slot_Of(house);
		return(slot >= 0 ? &States[slot] : NULL);
	}

	AITactics::Record & Edit(HouseState & state)
	{
		state.Dirty = true;
		return(state.Record);
	}

	AITactics::Values const & Values_Now(void)
	{
		return(Rule->Tactics);
	}

	Cell Cell_Of(TechnoClass const * techno)
	{
		return(techno->Center_Coord().As_Cell());
	}

	bool Breathing(TechnoClass const * techno)
	{
		return(techno != NULL && techno->IsActive && !techno->IsInLimbo && techno->Strength > 0);
	}

	bool Hidden(TechnoClass const * techno, HouseClass const * house)
	{
		return(techno->Cloak == CLOAKED && !techno->Is_Sensed_By_House(house));
	}

	bool Known_Enemy(HouseClass const * house, TechnoClass const * techno)
	{
		return(Breathing(techno) && techno->House != NULL && techno->House != house && !house->Is_Ally(techno->House)
			&& !techno->House->IsObserver && !techno->House->Class->IsMultiplayPassive && AIVision::Is_Known(techno, house)
			&& !Hidden(techno, house));
	}

	// Stage 5 honesty: mobile enemy positions use Last_Seen_Cell when stage 5 runs; buildings stand where seen.
	bool Enemy_Seen_Cell(HouseClass const * house, TechnoClass const * techno, Cell & cell)
	{
		if (!Known_Enemy(house, techno)) {
			return(false);
		}
		if (techno->RTTI != RTTI_BUILDING && AIKnowControl::Last_Seen_Cell(house, techno, cell)) {
			return(cell != CELL_NONE);
		}
		cell = Cell_Of(techno);
		return(true);
	}

	int Worth(TechnoClass const * techno)
	{
		if (techno == NULL || techno->TClass == NULL || techno->House == NULL) {
			return(0);
		}
		int const cost = std::max(0, techno->TClass->Cost_Of(techno->House));
		int const most = std::max(1, (int)techno->TClass->MaxStrength);
		return((int)((int64_t)cost * std::clamp((int)techno->Strength, 0, most) / most));
	}

	int Health_Pct(TechnoClass const * techno)
	{
		int const most = std::max(1, (int)techno->TClass->MaxStrength);
		return((int)((int64_t)std::clamp((int)techno->Strength, 0, most) * 100 / most));
	}

	bool Home_Of(HouseClass const * house, Cell & home)
	{
		if (AISearchControl::Home_Cell(house, home)) {
			return(true);
		}
		if (house->Center != COORD_NONE) {
			home = house->Center.As_Cell();
			return(Map.In_Local_Radar(home));
		}
		for (int index = 0; index < house->ConYards.Count(); index++) {
			BuildingClass const * yard = house->ConYards[index];
			if (Breathing(yard)) {
				home = Cell_Of(yard);
				return(true);
			}
		}
		return(false);
	}

	FootClass * Find_Foot(int id)
	{
		if (id < 0) {
			return(NULL);
		}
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

	BuildingClass * Find_Building(int id)
	{
		if (id < 0) {
			return(NULL);
		}
		for (int index = 0; index < Buildings.Count(); index++) {
			if (Buildings[index]->ID == id) {
				return(Buildings[index]);
			}
		}
		return(NULL);
	}

	bool Match_Allows_Power(SuperWeaponTypeClass const * type)
	{
		if (type == NULL) {
			return(false);
		}
		if (type->IsSupportPower) {
			return(Session.Type != GAME_NORMAL && Session.Options.SupportPowers);
		}
		return(Session.Type == GAME_NORMAL || Session.Options.AllowSuperweapons);
	}

	bool Is_Nod_House_Type(int house_index)
	{
		if (house_index < 0 || house_index >= HouseTypes.Count() || HouseTypes[house_index] == NULL) {
			return(false);
		}
		HouseTypeClass const * htype = HouseTypes[house_index];
		if (htype->Side == SIDE_NOD || htype->House == HOUSE_BAD) {
			return(true);
		}
		for (int index = 0; index < BuildingTypes.Count(); index++) {
			BuildingTypeClass const * btype = BuildingTypes[index];
			if (btype != NULL && btype->IsCloakGenerator && ((btype->Get_Ownable() >> house_index) & 1) != 0) {
				return(true);
			}
		}
		return(false);
	}

	bool Is_Nod_Object(TechnoClass const * object)
	{
		if (object == NULL || object->TClass == NULL) {
			return(false);
		}
		TechnoTypeClass const * type = object->TClass;
		if (type->IsSubterranean) {
			return(true);
		}
		if (object->RTTI == RTTI_BUILDING) {
			BuildingClass const * b = static_cast<BuildingClass const *>(object);
			if (b->ActLike == HOUSE_BAD || b->Class->IsCloakGenerator || b->Class->IsLaserFencePost || b->Class->IsTemple) {
				return(true);
			}
		}
		int const own = type->Get_Ownable();
		bool const nod = (own & (1 << HOUSE_BAD)) != 0;
		bool const gdi = (own & (1 << HOUSE_GOOD)) != 0;
		return(nod && !gdi);
	}

	/*
	 * Builds SetupNodMask once per match from synced public setup data without ever reading the rolled ActLike
	 * of a random computer seat or stale Session.Computers entries left over from an earlier skirmish:
	 * - On a loaded pre-TACT save (Frame > 0 with SetupKnown == 0), Session seat vectors are ignored completely
	 *   and SetupNodMask derives solely from saved match state (Forced_House_Type, human ActLike, SRCH CloakPossible).
	 * - On Frame 0 of a fresh match, human sides come from synced ActLike (human seats are never Random), while
	 *   Session.Computers is consulted only in modes that actually seat computers (Skirmish, Spawner, WDT);
	 *   any unseated or Random (Player.House < 0) computer seat is marked may_be_nod = true.
	 */
	uint32_t Compute_Public_Setup_Nod_Mask(HouseClass const * observer)
	{
		uint32_t mask = 0;
		int const forced = GameModes::Forced_House_Type();
		bool const fresh_match = (Frame == 0);
		bool const seated_computers = fresh_match
			&& (Session.Type == GAME_SKIRMISH || Spawner_Is_Active() || Session.IsWDT);
		int const seated_ai_limit = seated_computers
			? std::min(Session.Computers.Count(), std::max(0, Session.Options.AIPlayers))
			: 0;
		AISearch::Record const * search = (!fresh_match && observer != NULL) ? AISearchControl::Record_Of(observer) : NULL;

		for (int index = 0; index < Houses.Count() && index < AIVision::HOUSE_SLOTS; index++) {
			HouseClass const * other = Houses[index];
			if (other == NULL || other->IsObserver || other->Class->IsMultiplayPassive) {
				continue;
			}
			bool may_be_nod = false;
			if (forced >= 0) {
				may_be_nod = Is_Nod_House_Type(forced);
			} else if (other->Is_Human_Player()) {
				may_be_nod = Is_Nod_House_Type((int)other->ActLike);
			} else if (!fresh_match) {
				may_be_nod = (search == NULL || !search->Started || search->CloakPossible);
			} else {
				bool named = false;
				for (int s = 0; s < seated_ai_limit; s++) {
					NodeNameType const * node = Session.Computers[s];
					if (node != NULL && node->Player.ID == (int)other->HeapID) {
						named = true;
						may_be_nod = (node->Player.House < 0) || Is_Nod_House_Type(node->Player.House);
						break;
					}
				}
				if (!named) {
					may_be_nod = true;
				}
			}
			if (may_be_nod) {
				mask |= (1u << index);
			}
		}
		return(mask);
	}

	void Ensure_Setup_Mask(HouseClass const * house, HouseState & state)
	{
		if (state.Record.SetupKnown != 0) {
			return;
		}
		AITactics::Record & edit = Edit(state);
		edit.SetupKnown = 1;
		edit.SetupNodMask = Compute_Public_Setup_Nod_Mask(house);
	}

	// The Tiberium fields of the map as found on this frame. Every computer asks for them on the frame its match opens:
	// the first one looks the map over and the others take its answer.
	std::vector<AISearch::FieldPoint> FoundFields;
	int FoundFieldsFrame = -1;

	std::vector<AISearch::FieldPoint> const & Fields_Now(void)
	{
		if (FoundFieldsFrame == (int)Frame) {
			return(FoundFields);
		}
		std::vector<std::pair<int, int>> tib_cells;
		for (int y = 0; y < Map.Cell_Extent(); y++) {
			for (int x = 0; x < Map.Cell_Extent(); x++) {
				Cell const c((short)x, (short)y);
				CellClass const & cell = Map[c];
				// Bare ground, most of any map, is out at the first look.
				if (cell.Land_Type() != LAND_TIBERIUM && cell.Overlay == OVERLAY_NONE && cell.Cell_Occupier() == NULL) {
					continue;
				}
				if (Map.In_Local_Radar(c) && (cell.Land_Type() == LAND_TIBERIUM || cell.Tiberium_Type_Here() != TIBERIUM_NONE)) {
					tib_cells.emplace_back(x, y);
				}
			}
		}
		FoundFields = AISearch::Cluster_Fields(tib_cells, Rule->Tactics.SearchFieldRadius, 6, AITactics::MAX_FIELDS);
		FoundFieldsFrame = (int)Frame;
		return(FoundFields);
	}

	void Ensure_Fields_State(HouseState & state)
	{
		if (state.Record.FieldsKnown != 0) {
			return;
		}
		std::vector<AISearch::FieldPoint> const & clustered = Fields_Now();
		AITactics::Record & edit = Edit(state);
		edit.FieldsKnown = 1;
		edit.Fields.clear();
		for (AISearch::FieldPoint const & fp : clustered) {
			edit.Fields.push_back(AITactics::FieldCell{ fp.X, fp.Y });
		}
	}

	// Collects the house's active powered EMP cannons with their weapon range and warhead spread in cells.
	void Gather_Emp_Cannons(HouseClass const * house, std::vector<AITactics::EmpCannon> & cannons)
	{
		cannons.clear();
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * b = Buildings[index];
			if (!Breathing(b) || b->House != house || !b->Class->IsEMPulseCannon || !b->Is_Weapon_Powered_On(0)) {
				continue;
			}
			WeaponDataStruct const * data = b->Get_Class_Weapon_Data(0);
			WeaponTypeClass const * weapon = data != NULL ? data->Weapon : NULL;
			if (weapon == NULL || weapon->WarheadPtr == NULL) {
				continue;
			}
			int const range_cells = (int)weapon->Range / CELL_LEPTON;
			int const spread_cells = std::max(1, (int)weapon->WarheadPtr->SpreadFactor);
			if (range_cells <= 0) {
				continue;
			}
			Cell const pos = b->PositionCell;
			cannons.push_back(AITactics::EmpCannon{ b->ID, pos.X, pos.Y, range_cells, spread_cells });
		}
	}

	bool Emp_Hits_Object(TechnoClass const * techno)
	{
		if (!Breathing(techno) || techno->TClass == NULL || techno->TClass->Is_Immune_To_EMP()) {
			return(false);
		}
		switch (techno->RTTI) {
			case RTTI_UNIT:
			{
				UnitClass const * u = static_cast<UnitClass const *>(techno);
				return(!u->Class->IsLargeVisceroid && !u->Class->IsSmallVisceroid);
			}
			case RTTI_INFANTRY:
				return(static_cast<InfantryClass const *>(techno)->Class->IsCyborg);
			case RTTI_AIRCRAFT:
				return(!techno->In_Air());
			case RTTI_BUILDING:
			{
				BuildingClass const * b = static_cast<BuildingClass const *>(techno);
				if (b->Class->IsInvisibleInGame || b->Class->IsWall) {
					return(false);
				}
				return(b->Is_Weapon_Equipped() || b->Class->IsCloakGenerator || b->Class->IsSensorArray
					|| b->Class->IsEMPulseCannon || b->Class->ToBuild != RTTI_NONE);
			}
			default:
				return(false);
		}
	}

	void Gather_Emp_Objects(HouseClass const * house, std::vector<AITactics::EmpObject> & objects)
	{
		objects.clear();
		auto add = [&](TechnoClass const * techno) {
			if (!Emp_Hits_Object(techno) || techno->House == NULL) {
				return;
			}
			bool const ally = techno->House == house || house->Is_Ally(techno->House);
			if (ally) {
				Cell const c = Cell_Of(techno);
				objects.push_back(AITactics::EmpObject{ c.X, c.Y, Worth(techno), false });
				return;
			}
			if (techno->StunDuration > 30) {
				return;
			}
			Cell c;
			if (!Enemy_Seen_Cell(house, techno, c)) {
				return;
			}
			int worth = Worth(techno);
			if (techno->RTTI == RTTI_BUILDING && !techno->Is_Weapon_Equipped() && !static_cast<BuildingClass const *>(techno)->Class->IsCloakGenerator) {
				worth /= 2;
			}
			if (worth > 0) {
				objects.push_back(AITactics::EmpObject{ c.X, c.Y, worth, true });
			}
		};
		for (int index = 0; index < Buildings.Count(); index++) {
			add(Buildings[index]);
		}
		for (int index = 0; index < Units.Count(); index++) {
			add(Units[index]);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			add(Infantry[index]);
		}
		for (int index = 0; index < Aircraft.Count(); index++) {
			add(Aircraft[index]);
		}
	}

	SuperClass * Find_Super(HouseClass * house, SuperWeaponType kind, int * out_slot = NULL)
	{
		for (int index = 0; index < house->SuperWeapon.Count(); index++) {
			SuperClass * super = house->SuperWeapon[index];
			if (super != NULL && super->Is_Present() && super->Class != NULL && super->Class->Type == kind
				&& Match_Allows_Power(super->Class)) {
				if (out_slot != NULL) {
					*out_slot = index;
				}
				return(super);
			}
		}
		return(NULL);
	}

	// --- 1a. EMP firing ---

	void Emp_Step(HouseClass * house, HouseState & state, AITactics::Values const & values)
	{
		if (GameModes::Truce_Active()) {
			return;
		}
		int slot = -1;
		SuperClass * super = Find_Super(house, SUPER_EM_PULSE, &slot);
		if (super == NULL || !super->Can_Place() || super->Is_Unaffordable()) {
			return;
		}
		if (AITacticsControl::Super_Reserved(house, super)) {
			return;
		}
		std::vector<AITactics::EmpCannon> cannons;
		Gather_Emp_Cannons(house, cannons);
		if (cannons.empty()) {
			return;
		}
		std::vector<AITactics::EmpObject> objects;
		Gather_Emp_Objects(house, objects);
		AITactics::EmpPick const pick = AITactics::Pick_EMP_Target(cannons, objects, values.EMPMinWorth);
		if (!pick.Valid) {
			return;
		}
		Cell const aim((short)pick.X, (short)pick.Y);
		house->Place_Special_Blast((SuperWeaponType)slot, aim);
		if (!super->Is_Ready()) {
			Edit(state).EmpShots++;
			AI_Log(house, "TACT_EMP at=%d,%d enemy_worth=%d own_worth=%d count=%d cannon=%d", pick.X, pick.Y, pick.EnemyWorth,
				pick.OwnWorth, pick.Count, pick.CannonId);
			AIChatterControl::Notify(house, AIChatter::EV_SPECIAL_WEAPON);
		}
	}

	// --- 1b. Firestorm Defense ---

	void Firestorm_Step(HouseClass * house, HouseState & state, AITactics::Values const & values)
	{
		int slot = -1;
		SuperClass * super = Find_Super(house, SUPER_FIRESTORM, &slot);
		if (super == NULL && !house->FirestormDefenseActivated) {
			return;
		}
		std::vector<AITactics::WallPoint> walls;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * b = Buildings[index];
			if (Breathing(b) && b->House == house && b->Class->IsFirestormWall
				&& b->Mission != MISSION_CONSTRUCTION && b->Mission != MISSION_DECONSTRUCTION) {
				Cell const c = Cell_Of(b);
				walls.push_back(AITactics::WallPoint{ c.X, c.Y });
			}
		}
		bool const has_walls = !walls.empty();
		int const detect_reach = std::max(1, values.FirestormTriggerCells) + 18;
		std::vector<AITactics::IncomingThreat> threats;
		if (has_walls) {
			auto add_enemy = [&](TechnoClass const * techno) {
				if (!Breathing(techno)) {
					return;
				}
				bool const engineer = techno->RTTI == RTTI_INFANTRY && static_cast<InfantryClass const *>(techno)->Class->IsEngineer;
				if (!techno->Is_Weapon_Equipped() && !engineer) {
					return;
				}
				Cell c;
				if (!Enemy_Seen_Cell(house, techno, c)) {
					return;
				}
				threats.push_back(AITactics::IncomingThreat{ c.X, c.Y, c.X, c.Y, false });
			};
			for (int index = 0; index < Units.Count(); index++) {
				add_enemy(Units[index]);
			}
			for (int index = 0; index < Infantry.Count(); index++) {
				add_enemy(Infantry[index]);
			}
			for (int index = 0; index < Aircraft.Count(); index++) {
				add_enemy(Aircraft[index]);
			}
			for (int index = 0; index < Bullets.Count(); index++) {
				BulletClass const * bullet = Bullets[index];
				if (bullet == NULL || !bullet->IsActive || bullet->IsInLimbo || bullet->TarCom == NULL) {
					continue;
				}
				HouseClass const * shooter_house = NULL;
				if (bullet->Get_Payback() != NULL) {
					shooter_house = bullet->Get_Payback()->House;
				} else if (bullet->Get_Payback_House() >= 0 && bullet->Get_Payback_House() < Houses.Count()) {
					shooter_house = Houses[bullet->Get_Payback_House()];
				}
				if (shooter_house == NULL || shooter_house == house || house->Is_Ally(shooter_house)) {
					continue;
				}
				Cell const from = bullet->Center_Coord().As_Cell();
				Cell const to = bullet->TarCom->Center_Coord().As_Cell();
				int min_wall_from = INT_MAX;
				int min_wall_to = INT_MAX;
				for (AITactics::WallPoint const & wall : walls) {
					min_wall_from = std::min(min_wall_from, AITactics::Cell_Distance(from.X, from.Y, wall.X, wall.Y));
					min_wall_to = std::min(min_wall_to, AITactics::Cell_Distance(to.X, to.Y, wall.X, wall.Y));
				}
				if (min_wall_from > detect_reach) {
					continue;
				}
				bool aimed_at_us = false;
				if (bullet->TarCom->Is_Techno()) {
					TechnoClass const * victim = static_cast<TechnoClass const *>(bullet->TarCom);
					aimed_at_us = victim->House != NULL && (victim->House == house || house->Is_Ally(victim->House));
				} else if (bullet->Strength >= 80 && bullet->Class != NULL
					&& (bullet->Class->IsArcing || bullet->Class->IsHigh || bullet->Class->IsDropping)) {
					if (min_wall_to < min_wall_from) {
						aimed_at_us = true;
					} else {
						Cell home;
						if (Home_Of(house, home) && AITactics::Cell_Distance(to.X, to.Y, home.X, home.Y) <= 22
							&& AITactics::Cell_Distance(from.X, from.Y, home.X, home.Y) > AITactics::Cell_Distance(to.X, to.Y, home.X, home.Y)) {
							aimed_at_us = true;
						}
					}
				}
				if (aimed_at_us) {
					threats.push_back(AITactics::IncomingThreat{ from.X, from.Y, to.X, to.Y, true });
				}
			}
		}

		bool const threatened = AITactics::Threatens_Firestorm_Walls(walls, threats, values.FirestormTriggerCells);
		if (threatened && state.Record.FirestormThreatAt != (int)Frame) {
			Edit(state).FirestormThreatAt = (int)Frame;
		}
		bool const active_now = house->FirestormDefenseActivated;
		bool const is_ready = super != NULL && super->Can_Place() && !super->Is_Storm_Bound() && !super->Is_Unaffordable();
		int const charge_pct = super != NULL
			? AITactics::Firestorm_Charge_Pct(super->Is_Charge_Draining(), super->Is_Ready(), super->Control.Value(),
				super->Class->RechargeTime, Rule->ChargeToDrainRatio)
			: 0;
		int const action = AITactics::Firestorm_Decide(active_now, is_ready, has_walls, threatened, charge_pct, (int)Frame,
			state.Record.FirestormOnAt, state.Record.FirestormThreatAt, values);
		if (action == AITactics::FS_ACTIVATE && super != NULL) {
			Cell const wall_cell((short)walls[0].X, (short)walls[0].Y);
			house->Place_Special_Blast((SuperWeaponType)slot, wall_cell);
			if (house->FirestormDefenseActivated) {
				AITactics::Record & edit = Edit(state);
				edit.FirestormOnAt = (int)Frame;
				edit.FirestormThreatAt = (int)Frame;
				edit.FirestormOns++;
				AI_Log(house, "TACT_FIRESTORM state=on charge=%d walls=%d threats=%d", charge_pct, (int)walls.size(), (int)threats.size());
				AIChatterControl::Notify(house, AIChatter::EV_SPECIAL_WEAPON);
			}
		} else if (action == AITactics::FS_DEACTIVATE && super != NULL && super->Can_Place()) {
			house->Place_Special_Blast((SuperWeaponType)slot, Cell(0, 0));
			if (!house->FirestormDefenseActivated) {
				AITactics::Record & edit = Edit(state);
				edit.FirestormOffs++;
				AI_Log(house, "TACT_FIRESTORM state=off charge=%d why=%s", charge_pct, has_walls ? "quiet" : "no_walls");
			}
		}
	}

	// --- 1c. Radar Scan ---

	void Radar_Scan_Step(HouseClass * house, HouseState & state, AITactics::Values const & values)
	{
		int slot = -1;
		SuperClass * super = Find_Super(house, SUPER_RADAR_SCAN, &slot);
		if (super == NULL || !super->Can_Place() || super->Is_Unaffordable()) {
			return;
		}
		Cell home(0, 0);
		Home_Of(house, home);
		int const house_slot = Slot_Of(house);
		std::vector<AITactics::ScanCandidate> candidates;
		AISearch::Record const * search = AISearchControl::Record_Of(house);
		if (search != NULL && search->Started) {
			for (AISearch::Start const & start : search->Starts) {
				if (AISearch::Base_Near(*search, start, Rule->AISearch.StartReach)) {
					continue;
				}
				int const dist = AITactics::Cell_Distance(home.X, home.Y, start.X, start.Y);
				if ((start.State == AISearch::START_PROBABLY || start.State == AISearch::START_UNCONFIRMED)
					&& (start.Need & AISearch::NEED_OVER_WALLS) != 0) {
					candidates.push_back(AITactics::ScanCandidate{ AITactics::SCAN_WALL_START, start.X, start.Y, (int)Frame, dist });
				} else if (start.State == AISearch::START_UNKNOWN) {
					bool scout_close = false;
					for (AISearch::Scout const & sc : search->Scouts) {
						if (sc.Target == start.Spot && (int)Frame - sc.Sent < 450) {
							scout_close = true;
							break;
						}
					}
					if (!scout_close) {
						candidates.push_back(AITactics::ScanCandidate{ AITactics::SCAN_UNKNOWN_START, start.X, start.Y, (int)Frame, dist });
					}
				}
			}
			int const sec_size = std::max(1, AIVision::Sector_Size());
			int const reach = Rule->AISearch.BaseReach;
			for (AISearch::Base const & base : search->Bases) {
				if (base.State == AISearch::BASE_GONE) {
					continue;
				}
				if (base.State == AISearch::BASE_CLOAKED) {
					int const age = base.LastSeen >= 0 ? (int)Frame - base.LastSeen : (int)Frame;
					candidates.push_back(AITactics::ScanCandidate{ AITactics::SCAN_CLOAK_BASE, base.X, base.Y, age,
						AITactics::Cell_Distance(home.X, home.Y, base.X, base.Y) });
					continue;
				}
				// Find the oldest-seen sector inside this known base's footprint.
				int best_age = -1;
				int best_x = base.X;
				int best_y = base.Y;
				for (int sy = std::max(0, (base.Y - reach) / sec_size); sy <= (base.Y + reach) / sec_size; sy++) {
					for (int sx = std::max(0, (base.X - reach) / sec_size); sx <= (base.X + reach) / sec_size; sx++) {
						int const cx = sx * sec_size + sec_size / 2;
						int const cy = sy * sec_size + sec_size / 2;
						int const sec = AIVision::Sector_At(cx, cy);
						if (sec < 0 || !Map.In_Local_Radar(Cell((short)cx, (short)cy))
							|| AITactics::Cell_Distance(cx, cy, base.X, base.Y) > reach) {
							continue;
						}
						int const seen = AIVision::Sector_Seen(house_slot, sec);
						int const age = seen < 0 ? (int)Frame + 9000 : (int)Frame - seen;
						if (age > best_age) {
							best_age = age;
							best_x = cx;
							best_y = cy;
						}
					}
				}
				if (best_age >= 0) {
					candidates.push_back(AITactics::ScanCandidate{ AITactics::SCAN_STALE_BASE, best_x, best_y, best_age,
						AITactics::Cell_Distance(home.X, home.Y, best_x, best_y) });
				}
			}
			if (AISearchControl::Enemy_Unfound(house)) {
				int const fields = AITacticsControl::Field_Count(house);
				for (int f = 0; f < fields; f++) {
					Cell fc;
					if (!AITacticsControl::Field_At(house, f, fc)) {
						continue;
					}
					int const dist = AITactics::Cell_Distance(home.X, home.Y, fc.X, fc.Y);
					if (dist <= Rule->AISearch.BaseReach) {
						continue;
					}
					int const sec = AIVision::Sector_At(fc.X, fc.Y);
					int const seen = sec >= 0 ? AIVision::Sector_Seen(house_slot, sec) : -1;
					if (seen < 0) {
						candidates.push_back(AITactics::ScanCandidate{ AITactics::SCAN_UNSEEN_FIELD, fc.X, fc.Y, (int)Frame + 9000, dist });
					}
				}
			}
		}

		int const pick = AITactics::Pick_Radar_Scan(candidates, values.ScanStaleFrames);
		if (pick < 0) {
			return;
		}
		AITactics::ScanCandidate const & chosen = candidates[pick];
		Cell const aim((short)chosen.X, (short)chosen.Y);
		int const reveal = std::max(1, super->Class->Area_Radius(house));
		house->Place_Special_Blast((SuperWeaponType)slot, aim);
		if (!super->Is_Ready()) {
			Coord scan_coord = COORD_NONE;
			int scan_rad = 0;
			int scan_elapsed = 0;
			int wave_frames = 0;
			super->Scan_Wave(scan_coord, scan_rad, scan_elapsed, wave_frames);
			AITactics::Record & edit = Edit(state);
			edit.ScanX = chosen.X;
			edit.ScanY = chosen.Y;
			edit.ScanRadius = reveal;
			edit.ScanUntil = (int)Frame + std::max(18, wave_frames + 6);
			edit.RadarScans++;
			AI_Log(house, "TACT_SCAN at=%d,%d radius=%d why=%s age=%d", chosen.X, chosen.Y, reveal,
				AITactics::Scan_Why_Name(chosen.Kind), chosen.Age);
			AIChatterControl::Notify(house, AIChatter::EV_SPECIAL_WEAPON);
		}
	}

	// --- 2. Superweapon-timed wave helpers ---

	int Offensive_Super_Kind(SuperWeaponType type)
	{
		switch (type) {
			case SUPER_ION_CANNON: return(AITactics::SW_KIND_ION);
			case SUPER_MULTI_MISSILE: return(AITactics::SW_KIND_MULTI);
			case SUPER_CHEM_MISSILE: return(AITactics::SW_KIND_CHEM);
			case SUPER_EM_PULSE: return(AITactics::SW_KIND_EMP);
			default: return(AITactics::SW_KIND_NONE);
		}
	}

	// Best seen enemy defence / structure / vehicle cluster within 14 cells of the wave's target (tx,ty).
	// For SW_KIND_EMP, returns false unless a valid cluster lies strictly within powered EMP cannon Euclidean range.
	bool Wave_Super_Target_Cell(HouseClass const * house, int super_kind, int tx, int ty, Cell & out_aim)
	{
		if (tx < 0 || ty < 0) {
			return(false);
		}
		if (super_kind == AITactics::SW_KIND_EMP) {
			std::vector<AITactics::EmpCannon> cannons;
			Gather_Emp_Cannons(house, cannons);
			if (cannons.empty()) {
				return(false);
			}
			std::vector<AITactics::EmpObject> all_objs;
			Gather_Emp_Objects(house, all_objs);
			std::vector<AITactics::EmpObject> near_objs;
			for (AITactics::EmpObject const & obj : all_objs) {
				if (!obj.Enemy || AITactics::Cell_Distance(obj.X, obj.Y, tx, ty) <= 16) {
					near_objs.push_back(obj);
				}
			}
			AITactics::EmpPick const pick = AITactics::Pick_EMP_Target(cannons, near_objs, 300);
			if (!pick.Valid) {
				return(false);
			}
			out_aim = Cell((short)pick.X, (short)pick.Y);
			return(true);
		}
		Cell best((short)tx, (short)ty);
		int best_score = -1;
		auto consider = [&](TechnoClass const * techno, int bonus) {
			Cell c;
			if (!Enemy_Seen_Cell(house, techno, c) || AITactics::Cell_Distance(c.X, c.Y, tx, ty) > 14) {
				return;
			}
			int score = Worth(techno) + bonus;
			// Cluster density within 4 cells.
			for (int index = 0; index < Buildings.Count(); index++) {
				BuildingClass const * b = Buildings[index];
				if (b != techno && Known_Enemy(house, b) && !b->Class->IsWall) {
					Cell const bc = Cell_Of(b);
					if (AITactics::Cell_Distance(c.X, c.Y, bc.X, bc.Y) <= 4) {
						score += Worth(b) / 2;
					}
				}
			}
			if (score > best_score) {
				best_score = score;
				best = c;
			}
		};
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * b = Buildings[index];
			if (b != NULL && !b->Class->IsWall && !b->Class->IsIndestructible) {
				int const bonus = b->Is_Weapon_Equipped() ? 800 : (b->Class->ToBuild != RTTI_NONE ? 500 : 200);
				consider(b, bonus);
			}
		}
		for (int index = 0; index < Units.Count(); index++) {
			consider(Units[index], 300);
		}
		out_aim = best;
		return(true);
	}

	void Gather_Wave_Supers(HouseClass * house, int tx, int ty, std::vector<AITactics::SuperCandidate> & out)
	{
		out.clear();
		if (GameModes::Truce_Active() || tx < 0 || ty < 0) {
			return;
		}
		for (int slot = 0; slot < house->SuperWeapon.Count(); slot++) {
			SuperClass * super = house->SuperWeapon[slot];
			if (super == NULL || !super->Is_Present() || super->Class == NULL || super->Is_Storm_Bound()
				|| super->Is_Unaffordable() || !Match_Allows_Power(super->Class)) {
				continue;
			}
			int const kind = Offensive_Super_Kind(super->Class->Type);
			if (kind == AITactics::SW_KIND_NONE) {
				continue;
			}
			int left = -1;
			if (super->Can_Place()) {
				left = 0;
			} else if (!super->Is_Ready() && super->Control.Is_Active()) {
				left = std::max(1, super->Control.Value());
			} else {
				continue;
			}
			bool in_range = true;
			if (kind == AITactics::SW_KIND_EMP) {
				Cell emp_aim = CELL_NONE;
				in_range = Wave_Super_Target_Cell(house, AITactics::SW_KIND_EMP, tx, ty, emp_aim);
			}
			out.push_back(AITactics::SuperCandidate{ slot, kind, left, in_range });
		}
	}

	// --- 3. Retreat & Fallback ---

	bool Is_All_Out(HouseClass const * house)
	{
		if (house->State == STATE_ENDGAME || house->CurBuildings <= 0) {
			return(true);
		}
		bool has_yard = false;
		for (int index = 0; index < house->ConYards.Count(); index++) {
			if (Breathing(house->ConYards[index])) {
				has_yard = true;
				break;
			}
		}
		return(!has_yard && house->UnitFactories <= 0 && house->InfantryFactories <= 0);
	}

	void Restore_Unit_Recruitable(HouseClass const * house, AITactics::Record const & record, int id)
	{
		if (id < 0) {
			return;
		}
		if (record.SubState != AITactics::SUB_NONE) {
			if (id == record.SubApcId) {
				return;
			}
			if (std::find(record.SubPassengers.begin(), record.SubPassengers.end(), id) != record.SubPassengers.end()) {
				return;
			}
		}
		FootClass * foot = Find_Foot(id);
		if (foot != NULL && foot->House == house && !AIScoutControl::Is_Scout_Team(foot->Team)) {
			foot->IsTeamRecruitable = true;
			foot->IsAutocreateRecruitable = true;
		}
	}

	void Apply_Cooldown(HouseClass const * house, HouseState & state, int id, int kind, int until)
	{
		int const evicted = AITactics::Set_Cooldown(Edit(state), id, kind, until);
		if (evicted >= 0 && evicted != id) {
			Restore_Unit_Recruitable(house, state.Record, evicted);
		}
	}

	BuildingClass * Find_Hospital_For(HouseClass const * house)
	{
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * b = Buildings[index];
			if (Breathing(b) && b->House == house && b->Class->IsHospital && b->Is_Powered_On()
				&& b->Mission != MISSION_CONSTRUCTION && b->Mission != MISSION_DECONSTRUCTION) {
				return(b);
			}
		}
		return(NULL);
	}

	bool House_Can_Repair_Unit(HouseClass const * house, FootClass const * foot)
	{
		if (house == NULL || foot == NULL) {
			return(false);
		}
		if (foot->RTTI == RTTI_INFANTRY) {
			return(Find_Hospital_For(house) != NULL);
		}
		if (Rule->RepairBay == NULL || const_cast<HouseClass *>(house)->Available_Money() < 100) {
			return(false);
		}
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * b = Buildings[index];
			if (Breathing(b) && (b->House == house || (house->Is_Ally(b->House) && b->House->Is_Ally(house)))
				&& b->Class->IsCanUnitRepair && b->IsOn && b->StunDuration <= 0
				&& b->Mission != MISSION_CONSTRUCTION && b->Mission != MISSION_DECONSTRUCTION) {
				return(true);
			}
		}
		return(false);
	}

	bool Aircraft_Can_Rearm(HouseClass const * house, AircraftClass const * air)
	{
		if (house == NULL || air == NULL || air->Class == NULL || air->Class->Dock.Count() <= 0) {
			return(false);
		}
		for (int d = 0; d < air->Class->Dock.Count(); d++) {
			BuildingTypeClass const * dock_type = air->Class->Dock[d];
			if (dock_type == NULL) {
				continue;
			}
			for (int index = 0; index < Buildings.Count(); index++) {
				BuildingClass const * b = Buildings[index];
				if (Breathing(b) && b->House == house && b->Class == dock_type
					&& b->Mission != MISSION_CONSTRUCTION && b->Mission != MISSION_DECONSTRUCTION) {
					return(true);
				}
			}
		}
		return(false);
	}

	void Prune_House_Cooldowns(HouseClass * house, HouseState & state, AITactics::Values const & values)
	{
		int const retreat_hp = std::clamp(values.RetreatHealthPct, 1, 99);
		if (!state.Record.UnhealedRetreats.empty()) {
			AITactics::Record probe = state.Record;
			bool changed = false;
			for (size_t i = probe.UnhealedRetreats.size(); i-- > 0; ) {
				FootClass const * foot = Find_Foot(probe.UnhealedRetreats[i]);
				if (foot == NULL || !foot->IsActive || foot->Strength <= 0 || foot->House != house
					|| Health_Pct(foot) >= retreat_hp) {
					probe.UnhealedRetreats.erase(probe.UnhealedRetreats.begin() + i);
					changed = true;
				}
			}
			if (changed) {
				Edit(state) = probe;
			}
		}
		if (state.Record.Cooldowns.empty()) {
			return;
		}
		AITactics::Record probe = state.Record;
		bool extended = false;
		for (AITactics::CooldownEntry & entry : probe.Cooldowns) {
			if (entry.Kind != AITactics::COOLDOWN_RETREAT || (int)Frame + UPDATE_PERIOD < entry.Until) {
				continue;
			}
			FootClass const * foot = Find_Foot(entry.Id);
			bool const queued_depot = foot != NULL && foot->NearbyObject != NULL && foot->NearbyObject->Fetch_RTTI() == RTTI_BUILDING
				&& static_cast<BuildingClass const *>(foot->NearbyObject)->Class->IsCanUnitRepair;
			if (foot != NULL && Breathing(foot) && foot->House == house
				&& (queued_depot || ((foot->Get_Mission() == MISSION_REPAIR || foot->Get_Mission() == MISSION_ENTER) && foot->In_Radio_Contact()))
				&& Health_Pct(foot) < retreat_hp
				&& House_Can_Repair_Unit(house, foot)) {
				entry.Until = (int)Frame + UPDATE_PERIOD * 3;
				extended = true;
			}
		}
		std::vector<int> expired;
		bool const pruned = AITactics::Prune_Cooldowns(probe, (int)Frame, &expired);
		if (extended || pruned) {
			Edit(state) = probe;
			for (int id : expired) {
				Restore_Unit_Recruitable(house, state.Record, id);
			}
		}
	}

	void Send_Unit_Home_Or_Repair(HouseClass * house, FootClass * foot, bool aircraft, bool for_repair)
	{
		foot->Assign_Target(NULL);
		if (aircraft) {
			AircraftClass * air = static_cast<AircraftClass *>(foot);
			BuildingClass * dock = NULL;
			if (for_repair && Rule->RepairBay != NULL && house->Available_Money() >= 100) {
				dock = air->Find_Docking_Bay(Rule->RepairBay, true);
			}
			if (dock == NULL && !for_repair) {
				for (int index = 0; index < air->Class->Dock.Count() && dock == NULL; index++) {
					dock = air->Find_Docking_Bay(air->Class->Dock[index], false);
				}
			}
			if (dock == NULL && Rule->RepairBay != NULL && house->Available_Money() >= 100) {
				dock = air->Find_Docking_Bay(Rule->RepairBay, true);
			}
			if (dock != NULL) {
				air->Assign_Mission(MISSION_ENTER);
				air->Assign_Destination(dock);
				if (air->Ready_To_Commence()) {
					air->Commence();
				}
				return;
			}
		} else if (for_repair && foot->RTTI == RTTI_UNIT && Rule->RepairBay != NULL && house->Available_Money() >= 100) {
			BuildingClass * depot = foot->Find_Docking_Bay(Rule->RepairBay, true);
			if (depot != NULL) {
				foot->Assign_Mission(MISSION_REPAIR);
				foot->Assign_Destination(depot);
				if (foot->Ready_To_Commence()) {
					foot->Commence();
				}
				return;
			}
			// Queue at an operational allied depot with fewer than 3 waiting vehicles.
			BuildingClass * queued = NULL;
			int best_dist = 0;
			Cell const here = Cell_Of(foot);
			for (int index = 0; index < Buildings.Count(); index++) {
				BuildingClass * b = Buildings[index];
				if (!Breathing(b) || b->Class != Rule->RepairBay || !b->IsOn || b->StunDuration > 0
					|| b->Mission == MISSION_CONSTRUCTION || b->Mission == MISSION_DECONSTRUCTION
					|| !house->Is_Ally(b->House) || !b->House->Is_Ally(house)) {
					continue;
				}
				if (!Map.Is_Same_Cell_Zone(here, b->Center_Coord().As_Cell(), foot->TClass->MZone, foot->IsOnBridge, false, false)) {
					continue;
				}
				int waiters = 0;
				for (int u = 0; u < Units.Count(); u++) {
					UnitClass const * other = Units[u];
					if (other != NULL && other->IsActive && !other->IsInLimbo && other->NearbyObject == b) {
						waiters++;
					}
				}
				if (waiters >= 3) {
					continue;
				}
				int const dist = ::Distance(foot->Center_Coord(), b->Center_Coord());
				if (queued == NULL || dist < best_dist) {
					queued = b;
					best_dist = dist;
				}
			}
			if (queued != NULL) {
				foot->Assign_Mission(MISSION_ENTER);
				foot->Assign_Destination(queued);
				if (foot->Ready_To_Commence()) {
					foot->Commence();
				}
				return;
			}
		} else if (for_repair && foot->RTTI == RTTI_INFANTRY) {
			BuildingClass * hosp = Find_Hospital_For(house);
			if (hosp != NULL) {
				foot->Assign_Mission(MISSION_ENTER);
				foot->Assign_Destination(hosp);
				if (foot->Ready_To_Commence()) {
					foot->Commence();
				}
				return;
			}
		}
		Cell home;
		if (!Home_Of(house, home)) {
			return;
		}
		Cell dest = aircraft ? home : Map.Nearby_Location(home, foot->TClass->Speed,
			Map.Get_Cell_Zone(Cell_Of(foot), foot->TClass->MZone, foot->IsOnBridge), foot->TClass->MZone);
		if (dest == CELL_NONE) {
			dest = home;
		}
		foot->Assign_Mission(MISSION_MOVE);
		foot->Assign_Destination(&Map[dest]);
		if (foot->Ready_To_Commence()) {
			foot->Commence();
		}
	}

	void Retreat_Step(HouseClass * house, HouseState & state, AITactics::Values const & values)
	{
		Cell home(0, 0);
		bool const has_home = Home_Of(house, home);
		bool const all_out = Is_All_Out(house);
		int const raid_size = std::max(1, Rule->Army.RaidSize);

		// Friendly active armed base defences for slow ground fallback.
		std::vector<BuildingClass const *> defences;
		if (!all_out) {
			for (int index = 0; index < Buildings.Count(); index++) {
				BuildingClass const * b = Buildings[index];
				if (Breathing(b) && b->House == house && b->Is_Weapon_Equipped() && b->Is_Powered_On()) {
					defences.push_back(b);
				}
			}
		}

		auto evaluate = [&](FootClass * foot) {
			if (!Breathing(foot) || foot->House != house || foot->IsHoldingHill) {
				return;
			}
			if (AIScoutControl::Is_Scout_Team(foot->Team) || AITacticsControl::Holds_Unit(house, foot)) {
				return;
			}
			Cell const here = Cell_Of(foot);
			bool const is_air = foot->RTTI == RTTI_AIRCRAFT;
			if (is_air && foot->HeightAGL == 0 && (foot->In_Radio_Contact() || (has_home && AITactics::Cell_Distance(here.X, here.Y, home.X, home.Y) <= 10))) {
				return;	// already landed at base/pad
			}
			if (!is_air && (foot->Get_Mission() == MISSION_REPAIR || foot->Get_Mission() == MISSION_ENTER) && foot->In_Radio_Contact()) {
				return;	// already docking at repair bay
			}

			AITactics::UnitFacts facts;
			facts.Armed = foot->Is_Weapon_Equipped();
			facts.IsAircraft = is_air;
			facts.IsHarvester = foot->RTTI == RTTI_UNIT && static_cast<UnitClass const *>(foot)->Class->IsToHarvest;
			facts.IsDeployer = foot->TClass->DeploysInto != NULL;
			facts.IsEngineer = foot->RTTI == RTTI_INFANTRY && static_cast<InfantryClass const *>(foot)->Class->IsEngineer;
			facts.IsLoaner = foot->IsALoaner || SuperClass::Is_Support_Loaner(foot);
			facts.HasCargo = foot->Cargo.Is_Something_Attached();
			facts.AllOut = all_out;
			facts.Speed = (int)foot->TClass->MaxSpeed;
			facts.HealthPct = Health_Pct(foot);
			facts.Ammo = foot->Ammo;
			facts.MaxAmmo = foot->TClass->MaxAmmo;
			TeamClass * team = foot->Team;
			bool const in_army = team != NULL && AIArmyControl::Gathers(team);
			facts.InRaidOrSmallTeam = !in_army && (team == NULL || (!team->Class->IsBaseDefense && team->Total <= raid_size));
			facts.CanRepair = House_Can_Repair_Unit(house, foot);
			facts.CanRearm = is_air ? Aircraft_Can_Rearm(house, static_cast<AircraftClass const *>(foot)) : false;
			facts.RetreatedUnhealed = AITactics::Has_Unhealed_Retreat(state.Record, foot->ID);

			BuildingClass const * nearest_def = NULL;
			int nearest_def_dist = values.FallbackRange + 1;
			if (!is_air && !facts.InRaidOrSmallTeam && !defences.empty()) {
				for (BuildingClass const * def : defences) {
					Cell const dc = Cell_Of(def);
					int const d = AITactics::Cell_Distance(here.X, here.Y, dc.X, dc.Y);
					if (d <= std::max(1, values.FallbackRange) && d < nearest_def_dist) {
						nearest_def = def;
						nearest_def_dist = d;
					}
				}
			}

			bool outnumbered = false;
			Cell threat_cell = here;
			if (nearest_def != NULL && facts.HealthPct <= std::clamp(values.FallbackHealthPct, 1, 99)) {
				int enemy_worth = 0;
				int own_worth = 0;
				bool found_threat = false;
				auto scan_local = [&](TechnoClass const * other) {
					if (!Breathing(other) || !other->Is_Weapon_Equipped() || other->House == NULL) {
						return;
					}
					if (other->House == house || house->Is_Ally(other->House)) {
						if (other->RTTI != RTTI_BUILDING && AITactics::Cell_Distance(here.X, here.Y, Cell_Of(other).X, Cell_Of(other).Y) <= 8) {
							own_worth += Worth(other);
						}
						return;
					}
					Cell ec;
					if (Enemy_Seen_Cell(house, other, ec) && AITactics::Cell_Distance(here.X, here.Y, ec.X, ec.Y) <= 10) {
						enemy_worth += Worth(other);
						if (!found_threat) {
							threat_cell = ec;
							found_threat = true;
						}
					}
				};
				for (int i = 0; i < Units.Count(); i++) {
					scan_local(Units[i]);
				}
				for (int i = 0; i < Infantry.Count(); i++) {
					scan_local(Infantry[i]);
				}
				outnumbered = enemy_worth > 0 && enemy_worth > own_worth;
				if (!found_threat && enemy_worth == 0) {
					nearest_def = NULL;	// no local threat to fall back from
				}
			}

			int const decision = AITactics::Decide_Retreat(facts, nearest_def != NULL, outnumbered, values);
			if (decision == AITactics::TACTIC_STAY) {
				return;
			}

			if (decision == AITactics::TACTIC_RETREAT_REARM || decision == AITactics::TACTIC_RETREAT_HURT) {
				bool const for_repair = (decision == AITactics::TACTIC_RETREAT_HURT);
				if (team != NULL) {
					team->Remove(foot);
				}
				foot->IsTeamRecruitable = false;
				foot->IsAutocreateRecruitable = false;
				int const until = (int)Frame + std::max(60, values.RetreatCooldown);
				Apply_Cooldown(house, state, foot->ID, AITactics::COOLDOWN_RETREAT, until);
				AITactics::Record & edit = Edit(state);
				if (for_repair) {
					AITactics::Mark_Unhealed_Retreat(edit, foot->ID);
				}
				edit.Retreats++;
				Send_Unit_Home_Or_Repair(house, foot, is_air, for_repair);
				AI_Log(house, "TACT_RETREAT unit=%s id=%d kind=%s hp_pct=%d ammo=%d why=%s until=%d", foot->TClass->Name(), foot->ID,
					is_air ? "aircraft" : "raider", facts.HealthPct, facts.Ammo,
					for_repair ? "hurt" : "ammo", until);
				return;
			}

			if (decision == AITactics::TACTIC_FALLBACK && nearest_def != NULL) {
				Cell const dc = Cell_Of(nearest_def);
				int fx = dc.X;
				int fy = dc.Y;
				AITactics::Fallback_Point(threat_cell.X, threat_cell.Y, dc.X, dc.Y, has_home ? home.X : dc.X,
					has_home ? home.Y : dc.Y, 3, fx, fy);
				fx = std::clamp(fx, 1, Map.Table_Side() - 2);
				fy = std::clamp(fy, 1, Map.Table_Side() - 2);
				int const zone = Map.Get_Cell_Zone(here, foot->TClass->MZone, foot->IsOnBridge);
				Cell dest = Map.Nearby_Location(Cell((short)fx, (short)fy), foot->TClass->Speed, zone, foot->TClass->MZone);
				if (dest == CELL_NONE) {
					dest = Cell((short)fx, (short)fy);
				}
				if (foot->RTTI == RTTI_INFANTRY) {
					dest = static_cast<InfantryClass *>(foot)->Clear_Of_Tiberium(dest);
				}
				if (AITactics::Cell_Distance(here.X, here.Y, dest.X, dest.Y) <= 1) {
					return;
				}
				int const until = (int)Frame + 180;
				Apply_Cooldown(house, state, foot->ID, AITactics::COOLDOWN_FALLBACK, until);
				Edit(state).Fallbacks++;
				foot->Assign_Target(NULL);
				foot->Assign_Mission(MISSION_MOVE);
				foot->Assign_Destination(&Map[dest]);
				if (foot->Ready_To_Commence()) {
					foot->Commence();
				}
				AI_Log(house, "TACT_FALLBACK unit=%s id=%d hp_pct=%d from=%d,%d defence=%s to=%d,%d", foot->TClass->Name(),
					foot->ID, facts.HealthPct, here.X, here.Y, nearest_def->Class->Name(), dest.X, dest.Y);
			}
		};

		for (int index = 0; index < Aircraft.Count(); index++) {
			evaluate(Aircraft[index]);
		}
		for (int index = 0; index < Units.Count(); index++) {
			evaluate(Units[index]);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			evaluate(Infantry[index]);
		}
	}

	// --- 4a. Subterranean APC drops ---

	int Seen_Guard_Worth(HouseClass const * house, int x, int y, int radius)
	{
		int total = 0;
		auto add = [&](TechnoClass const * techno) {
			if (!Breathing(techno) || !techno->Is_Weapon_Equipped()) {
				return;
			}
			Cell c;
			if (Enemy_Seen_Cell(house, techno, c) && AITactics::Cell_Distance(c.X, c.Y, x, y) <= radius) {
				total += Worth(techno);
			}
		};
		for (int index = 0; index < Buildings.Count(); index++) {
			add(Buildings[index]);
		}
		for (int index = 0; index < Units.Count(); index++) {
			add(Units[index]);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			add(Infantry[index]);
		}
		return(total);
	}

	int Subdrop_Building_Priority(BuildingClass const * b, bool has_engineer)
	{
		BuildingTypeClass const * t = b->Class;
		if (t->IsWall || t->IsGate || t->IsInvisibleInGame || t->IsIndestructible) {
			return(0);
		}
		int prio = 80;
		if (t->IsConstructionYard) {
			prio = has_engineer ? 300 : 220;
		} else if (t->IsTemple || t->IsNukeSilo || t->IsEMPulseCannon || t->IsPlug || t->Upgrades > 0
			|| t->SuperWeapon != SUPER_NONE || t->SuperWeapon2 != SUPER_NONE || t->SuperWeapon3 != SUPER_NONE) {
			prio = 260;
		} else if (t->ToBuild != RTTI_NONE) {
			prio = has_engineer ? 240 : 200;
		} else if (t->IsRefinery || t->IsRadar || t->IsCloakGenerator) {
			prio = 180;
		} else if (t->Power > t->Drain) {
			prio = 150;
		}
		return(prio);
	}

	bool Is_Aboard_Transport(FootClass const * apc, FootClass const * passenger)
	{
		if (apc == NULL || passenger == NULL) {
			return(false);
		}
		for (ObjectClass * cur = apc->Cargo.Attached_Object(); cur != NULL; cur = cur->Next) {
			if (cur == passenger) {
				return(true);
			}
			if (!cur->Is_Foot()) {
				break;
			}
		}
		return(false);
	}

	bool Seen_Burrow_Cell_Ok(HouseClass const * house, Cell const & c)
	{
		if (!Map.In_Local_Radar(c)) {
			return(false);
		}
		int const slot = Slot_Of(house);
		int const sec = AIVision::Sector_At(c.X, c.Y);
		if (slot < 0 || sec < 0 || AIVision::Sector_Seen(slot, sec) < 0) {
			return(false);
		}
		CellClass const & here = Map[c];
		return(here.Can_Burrow_Here() && here.Cell_Solid_Occupier() == NULL && here.Is_Clear_To_Move(SPEED_TRACK, true, true));
	}

	bool Find_Burrow_Cell_Near(HouseClass const * house, Cell const & around, int min_ring, int max_ring, Cell & out)
	{
		for (int ring = min_ring; ring <= max_ring; ring++) {
			for (int dy = -ring; dy <= ring; dy++) {
				for (int dx = -ring; dx <= ring; dx++) {
					if (std::max(std::abs(dx), std::abs(dy)) != ring) {
						continue;
					}
					Cell const c((short)(around.X + dx), (short)(around.Y + dy));
					if (Seen_Burrow_Cell_Ok(house, c)) {
						out = c;
						return(true);
					}
				}
			}
		}
		return(false);
	}

	void Release_Subdrop(HouseClass * house, HouseState & state)
	{
		AITactics::Record & edit = Edit(state);
		FootClass * apc = Find_Foot(edit.SubApcId);
		if (apc != NULL && apc->House == house && !AITactics::Is_On_Cooldown(edit, apc->ID, (int)Frame)) {
			apc->IsTeamRecruitable = true;
			apc->IsAutocreateRecruitable = true;
		}
		if (apc != NULL) {
			for (ObjectClass * cur = apc->Cargo.Attached_Object(); cur != NULL; cur = cur->Next) {
				if (!cur->Is_Foot()) {
					break;
				}
				FootClass * cargo = static_cast<FootClass *>(cur);
				if (cargo->House == house) {
					cargo->IsTeamRecruitable = true;
					cargo->IsAutocreateRecruitable = true;
				}
			}
		}
		for (int pid : edit.SubPassengers) {
			FootClass * p = Find_Foot(pid);
			if (p != NULL && p->House == house && !p->IsInLimbo && !p->IsInTransport) {
				p->IsTeamRecruitable = true;
				p->IsAutocreateRecruitable = true;
			}
		}
		edit.SubState = AITactics::SUB_NONE;
		edit.SubApcId = -1;
		edit.SubTargetId = -1;
		edit.SubTargetX = -1;
		edit.SubTargetY = -1;
		edit.SubPassengers.clear();
		edit.SubNextAt = (int)Frame + std::max(150, Values_Now().SubDropCooldown);
	}

	void Subdrop_Step(HouseClass * house, HouseState & state, AITactics::Values const & values)
	{
		if (GameModes::Truce_Active()) {
			return;
		}
		AITactics::Record const & record = state.Record;
		if (record.SubState != AITactics::SUB_NONE) {
			FootClass * apc = Find_Foot(record.SubApcId);
			if (apc == NULL || !apc->IsActive || apc->Strength <= 0 || apc->House != house) {
				AI_Log(house, "TACT_SUBDROP apc=%d step=lost", record.SubApcId);
				Release_Subdrop(house, state);
				return;
			}
			if (record.SubState == AITactics::SUB_LOADING) {
				int waiting = 0;
				for (int pid : record.SubPassengers) {
					FootClass * p = Find_Foot(pid);
					if (p == NULL || !p->IsActive || p->Strength <= 0 || p->House != house) {
						continue;
					}
					if (Is_Aboard_Transport(apc, p) || p->IsInLimbo || p->IsInTransport) {
						continue;
					}
					waiting++;
					if (p->Get_Mission() != MISSION_ENTER || p->NavCom != apc) {
						p->Assign_Target(NULL);
						p->Assign_Mission(MISSION_ENTER);
						p->Assign_Destination(apc);
						if (p->Ready_To_Commence()) {
							p->Commence();
						}
					}
				}
				int const aboard = apc->Cargo.How_Many();
				bool const timed_out = (int)Frame - record.SubStartedAt >= 360;
				if (waiting > 0 && !timed_out && aboard < apc->TClass->Max_Passengers()) {
					return;
				}
				// Release any stragglers outside the APC that never boarded (never touch limboed passengers aboard apc->Cargo).
				for (int pid : record.SubPassengers) {
					FootClass * p = Find_Foot(pid);
					if (p != NULL && p->House == house && !Is_Aboard_Transport(apc, p) && !p->IsInLimbo && !p->IsInTransport) {
						p->IsTeamRecruitable = true;
						p->IsAutocreateRecruitable = true;
						p->Enter_Idle_Mode();
					}
				}
				if (aboard <= 0) {
					AI_Log(house, "TACT_SUBDROP apc=%d step=abort_empty", apc->ID);
					Release_Subdrop(house, state);
					return;
				}
				// Sync SubPassengers to the exact passengers riding inside apc->Cargo.
				{
					AITactics::Record & edit = Edit(state);
					edit.SubPassengers.clear();
					for (ObjectClass * cur = apc->Cargo.Attached_Object(); cur != NULL && (int)edit.SubPassengers.size() < AITactics::MAX_PASSENGERS; cur = cur->Next) {
						if (!cur->Is_Foot()) {
							break;
						}
						edit.SubPassengers.push_back(cur->ID);
					}
				}
				Cell dest((short)record.SubTargetX, (short)record.SubTargetY);
				if (!Seen_Burrow_Cell_Ok(house, dest)) {
					if (!Find_Burrow_Cell_Near(house, dest, 1, 5, dest)) {
						AI_Log(house, "TACT_SUBDROP apc=%d step=abort_paved at=%d,%d", apc->ID, record.SubTargetX, record.SubTargetY);
						AITactics::Record & edit = Edit(state);
						edit.SubState = AITactics::SUB_UNLOADING;
						edit.SubTargetId = -1;
						edit.SubStartedAt = (int)Frame;
						apc->Assign_Destination(NULL);
						apc->Assign_Target(NULL);
						apc->Assign_Mission(MISSION_UNLOAD);
						if (apc->Ready_To_Commence()) {
							apc->Commence();
						}
						return;
					}
					Edit(state).SubTargetX = dest.X;
					Edit(state).SubTargetY = dest.Y;
				}
				Edit(state).SubState = AITactics::SUB_MOVING;
				Edit(state).SubStartedAt = (int)Frame;
				apc->Assign_Target(NULL);
				apc->Assign_Mission(MISSION_MOVE);
				apc->Assign_Destination(&Map[dest]);
				if (apc->Ready_To_Commence()) {
					apc->Commence();
				}
				AI_Log(house, "TACT_SUBDROP apc=%d aboard=%d at=%d,%d step=burrow", apc->ID, aboard, dest.X, dest.Y);
				return;
			}

			if (record.SubState == AITactics::SUB_MOVING) {
				Cell dest((short)record.SubTargetX, (short)record.SubTargetY);
				Cell const here = Cell_Of(apc);
				int const slot = Slot_Of(house);
				int const dest_sec = AIVision::Sector_At(dest.X, dest.Y);
				int const dest_seen = (slot >= 0 && dest_sec >= 0) ? AIVision::Sector_Seen(slot, dest_sec) : -1;
				bool const near_or_live_seen = AITactics::Cell_Distance(here.X, here.Y, dest.X, dest.Y) <= 8
					|| (dest_seen >= 0 && (int)Frame - dest_seen <= std::max(12, Rule->Know.SeenNow));
				if (near_or_live_seen && !Seen_Burrow_Cell_Ok(house, dest)) {
					if (Find_Burrow_Cell_Near(house, dest, 1, 5, dest)) {
						Edit(state).SubTargetX = dest.X;
						Edit(state).SubTargetY = dest.Y;
						apc->Assign_Destination(&Map[dest]);
						apc->Locomotion->Move_To(dest.As_Coord());
					} else if (record.SubTargetId >= 0) {
						AI_Log(house, "TACT_SUBDROP apc=%d step=abort_paved at=%d,%d", apc->ID, dest.X, dest.Y);
						Cell home_cell;
						if (Home_Of(house, home_cell)) {
							AITactics::Record & edit = Edit(state);
							edit.SubTargetId = -1;
							edit.SubTargetX = home_cell.X;
							edit.SubTargetY = home_cell.Y;
							edit.SubStartedAt = (int)Frame - 1800;
							apc->Assign_Destination(&Map[home_cell]);
							apc->Locomotion->Move_To(home_cell.As_Coord());
							return;
						}
					}
				}
				bool const surfaced = apc->HeightAGL >= 0 && !apc->Locomotion->Is_Moving();
				if (surfaced && AITactics::Cell_Distance(here.X, here.Y, dest.X, dest.Y) <= 3) {
					Edit(state).SubState = AITactics::SUB_UNLOADING;
					Edit(state).SubStartedAt = (int)Frame;
					apc->Assign_Destination(NULL);
					apc->Assign_Target(NULL);
					apc->Assign_Mission(MISSION_UNLOAD);
					if (apc->Ready_To_Commence()) {
						apc->Commence();
					}
					return;
				}
				if ((int)Frame - record.SubStartedAt >= 2400) {
					AI_Log(house, "TACT_SUBDROP apc=%d step=timeout", apc->ID);
					if (apc->Cargo.Is_Something_Attached()) {
						if (apc->HeightAGL >= 0) {
							AITactics::Record & edit = Edit(state);
							edit.SubState = AITactics::SUB_UNLOADING;
							edit.SubTargetId = -1;
							edit.SubStartedAt = (int)Frame;
							apc->Assign_Destination(NULL);
							apc->Assign_Target(NULL);
							apc->Assign_Mission(MISSION_UNLOAD);
							if (apc->Ready_To_Commence()) {
								apc->Commence();
							}
							return;
						}
						Cell home_cell;
						if (record.SubTargetId >= 0 && Home_Of(house, home_cell)) {
							AITactics::Record & edit = Edit(state);
							edit.SubTargetId = -1;
							edit.SubTargetX = home_cell.X;
							edit.SubTargetY = home_cell.Y;
							edit.SubStartedAt = (int)Frame - 1800;
							Send_Unit_Home_Or_Repair(house, apc, false, false);
							return;
						}
					}
					Send_Unit_Home_Or_Repair(house, apc, false, false);
					Release_Subdrop(house, state);
					return;
				}
				if (!apc->Locomotion->Is_Moving() && apc->NavCom == NULL) {
					apc->Assign_Mission(MISSION_MOVE);
					apc->Assign_Destination(&Map[dest]);
					if (apc->Ready_To_Commence()) {
						apc->Commence();
					}
				}
				return;
			}

			if (record.SubState == AITactics::SUB_UNLOADING) {
				if (apc->Cargo.Is_Something_Attached() && (int)Frame - record.SubStartedAt < 240) {
					if (apc->Get_Mission() != MISSION_UNLOAD) {
						apc->Assign_Destination(NULL);
						apc->Assign_Target(NULL);
						apc->Assign_Mission(MISSION_UNLOAD);
					}
					return;
				}
				bool const aborted_drop = record.SubTargetId < 0;
				BuildingClass * target = !aborted_drop ? Find_Building(record.SubTargetId) : NULL;
				if (target != NULL && !Known_Enemy(house, target)) {
					target = NULL;
				}
				std::vector<int> const dropped = record.SubPassengers;
				int const apc_id = apc->ID;
				Cell const drop_cell = Cell_Of(apc);
				Release_Subdrop(house, state);
				for (int pid : dropped) {
					FootClass * p = Find_Foot(pid);
					if (!Breathing(p) || p->House != house) {
						continue;
					}
					p->IsTeamRecruitable = true;
					p->IsAutocreateRecruitable = true;
					if (aborted_drop) {
						p->Enter_Idle_Mode();
						continue;
					}
					bool const eng = p->RTTI == RTTI_INFANTRY && static_cast<InfantryClass const *>(p)->Class->IsEngineer;
					if (target != NULL) {
						if (eng) {
							p->Assign_Target(NULL);
							p->Assign_Mission(MISSION_ENTER);
							p->Assign_Destination(target);
						} else if (p->Is_Weapon_Equipped()) {
							p->Assign_Mission(MISSION_ATTACK);
							p->Assign_Target(target);
						}
					} else {
						p->Assign_Mission(MISSION_HUNT);
					}
					if (p->Ready_To_Commence()) {
						p->Commence();
					}
				}
				// Withdraw the empty subterranean APC underground back home so it can be reused.
				Apply_Cooldown(house, state, apc_id, AITactics::COOLDOWN_RETREAT, (int)Frame + std::max(180, values.RetreatCooldown));
				apc->IsTeamRecruitable = false;
				apc->IsAutocreateRecruitable = false;
				Send_Unit_Home_Or_Repair(house, apc, false, false);
				AI_Log(house, "TACT_SUBDROP apc=%d at=%d,%d step=unloaded", apc_id, drop_cell.X, drop_cell.Y);
				return;
			}
		}

		if (record.SubNextAt >= 0 && (int)Frame < record.SubNextAt) {
			return;
		}
		Cell home;
		if (!Home_Of(house, home)) {
			return;
		}

		// Find an idle/recruitable subterranean transport near home.
		UnitClass * apc = NULL;
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass * u = Units[index];
			if (!Breathing(u) || u->House != house || u->IsALoaner || u->Team != NULL || u->In_Radio_Contact()
				|| !u->Is_Recruitable(house) || !u->IsAutocreateRecruitable || Health_Pct(u) < 60) {
				continue;
			}
			if (!AITactics::Is_Subterranean_Transport(u->Class->IsSubterranean, u->Class->Max_Passengers(),
				u->Class->IsToHarvest, u->Class->DeploysInto != NULL)) {
				continue;
			}
			if (AITactics::Is_On_Cooldown(record, u->ID, (int)Frame)) {
				continue;
			}
			Cell const uc = Cell_Of(u);
			if (AITactics::Cell_Distance(uc.X, uc.Y, home.X, home.Y) <= 25) {
				apc = u;
				break;
			}
		}
		if (apc == NULL) {
			return;
		}

		int const cap = std::min(AITactics::MAX_PASSENGERS, apc->Class->Max_Passengers());
		int const already = apc->Cargo.How_Many();
		Cell const apc_cell = Cell_Of(apc);
		std::vector<InfantryClass *> passengers;
		bool has_engineer = false;
		// Engineers first (high value capture), then strongest/costliest armed infantry & cyborgs near the APC.
		for (int pass = 0; pass < 2 && (int)passengers.size() + already < cap; pass++) {
			for (int index = 0; index < Infantry.Count() && (int)passengers.size() + already < cap; index++) {
				InfantryClass * inf = Infantry[index];
				if (!Breathing(inf) || inf->House != house || inf->Team != NULL || inf->IsHoldingHill || inf->In_Radio_Contact()
					|| !inf->Is_Recruitable(house) || !inf->IsAutocreateRecruitable
					|| AITactics::Is_On_Cooldown(record, inf->ID, (int)Frame) || AIDefend::Is_Defending(inf)) {
					continue;
				}
				bool const eng = inf->Class->IsEngineer;
				if (pass == 0 ? !eng : (eng || !inf->Is_Weapon_Equipped())) {
					continue;
				}
				if (pass == 0 && has_engineer) {
					continue;	// 1 engineer + armed escorts
				}
				Cell const ic = Cell_Of(inf);
				if (AITactics::Cell_Distance(ic.X, ic.Y, apc_cell.X, apc_cell.Y) > 18) {
					continue;
				}
				passengers.push_back(inf);
				has_engineer = has_engineer || eng;
			}
		}
		int const total_squad = already + (int)passengers.size();
		if (total_squad < (has_engineer ? 1 : 2)) {
			return;
		}

		// Score seen enemy structures that have a burrowing-allowed surface cell nearby.
		std::vector<AITactics::SubdropCandidate> candidates;
		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass const * b = Buildings[index];
			if (!Known_Enemy(house, b)) {
				continue;
			}
			int const prio = Subdrop_Building_Priority(b, has_engineer);
			if (prio <= 0) {
				continue;
			}
			Cell const bc = Cell_Of(b);
			Cell surface;
			bool const can_burrow = Find_Burrow_Cell_Near(house, bc, 2, 5, surface);
			if (!can_burrow) {
				continue;
			}
			int const guard = Seen_Guard_Worth(house, surface.X, surface.Y, 8);
			int const dist = AITactics::Cell_Distance(apc_cell.X, apc_cell.Y, surface.X, surface.Y);
			candidates.push_back(AITactics::SubdropCandidate{ b->ID, surface.X, surface.Y, prio, guard, dist, true });
		}
		int const pick = AITactics::Pick_Subdrop_Target(candidates, values.SubDropMaxGuard);
		if (pick < 0) {
			return;
		}
		AITactics::SubdropCandidate const & chosen = candidates[pick];
		BuildingClass const * target_b = Find_Building(chosen.BuildingId);

		AITactics::Record & edit = Edit(state);
		edit.SubState = passengers.empty() ? AITactics::SUB_MOVING : AITactics::SUB_LOADING;
		edit.SubApcId = apc->ID;
		edit.SubTargetId = chosen.BuildingId;
		edit.SubTargetX = chosen.SurfaceX;
		edit.SubTargetY = chosen.SurfaceY;
		edit.SubStartedAt = (int)Frame;
		edit.SubPassengers.clear();
		edit.SubDrops++;

		apc->IsTeamRecruitable = false;
		apc->IsAutocreateRecruitable = false;
		for (InfantryClass * inf : passengers) {
			inf->IsTeamRecruitable = false;
			inf->IsAutocreateRecruitable = false;
			edit.SubPassengers.push_back(inf->ID);
			inf->Assign_Target(NULL);
			inf->Assign_Mission(MISSION_ENTER);
			inf->Assign_Destination(apc);
			if (inf->Ready_To_Commence()) {
				inf->Commence();
			}
		}
		for (ObjectClass * cur = apc->Cargo.Attached_Object(); cur != NULL && (int)edit.SubPassengers.size() < AITactics::MAX_PASSENGERS; cur = cur->Next) {
			if (!cur->Is_Foot()) {
				break;
			}
			if (std::find(edit.SubPassengers.begin(), edit.SubPassengers.end(), cur->ID) == edit.SubPassengers.end()) {
				edit.SubPassengers.push_back(cur->ID);
			}
		}
		if (edit.SubState == AITactics::SUB_MOVING) {
			Cell const dest((short)chosen.SurfaceX, (short)chosen.SurfaceY);
			apc->Assign_Target(NULL);
			apc->Assign_Mission(MISSION_MOVE);
			apc->Assign_Destination(&Map[dest]);
			if (apc->Ready_To_Commence()) {
				apc->Commence();
			}
		}
		AI_Log(house, "TACT_SUBDROP apc=%d passengers=%d target=%s id=%d at=%d,%d guard=%d step=start", apc->ID,
			total_squad, target_b != NULL ? target_b->Class->Name() : "?", chosen.BuildingId,
			chosen.SurfaceX, chosen.SurfaceY, chosen.GuardWorth);
	}

	// --- 4b. Aircraft strike leader ---

	bool Has_Anti_Air_Weapon(TechnoClass const * techno)
	{
		if (techno == NULL || techno->TClass == NULL) {
			return(false);
		}
		for (int slot = 0; slot < 2; slot++) {
			WeaponDataStruct const * data = techno->Get_Class_Weapon_Data(slot);
			WeaponTypeClass const * weapon = data != NULL ? data->Weapon : NULL;
			if (weapon != NULL && weapon->Bullet != NULL && weapon->Bullet->IsAntiAircraft) {
				return(true);
			}
		}
		return(false);
	}

	int Seen_Local_AA(HouseClass const * house, int x, int y, int radius)
	{
		int total = 0;
		auto add = [&](TechnoClass const * techno) {
			if (!Breathing(techno) || !Has_Anti_Air_Weapon(techno)) {
				return;
			}
			Cell c;
			if (Enemy_Seen_Cell(house, techno, c) && AITactics::Cell_Distance(c.X, c.Y, x, y) <= radius) {
				total += Worth(techno);
			}
		};
		for (int index = 0; index < Buildings.Count(); index++) {
			add(Buildings[index]);
		}
		for (int index = 0; index < Units.Count(); index++) {
			add(Units[index]);
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			add(Infantry[index]);
		}
		return(total);
	}

	bool Ready_Strike_Aircraft(HouseClass const * house, AITactics::Record const & record, AITactics::Values const & values,
		AircraftClass const * air)
	{
		if (!Breathing(air) || air->House != house || AIScoutControl::Is_Scout_Team(air->Team)) {
			return(false);
		}
		if (!AITactics::Is_Strike_Aircraft(true, air->Is_Weapon_Equipped(), air->Class->IsDropship, air->Class->IsCarryall,
			air->Class->Max_Passengers(), air->IsALoaner || SuperClass::Is_Support_Loaner(air))) {
			return(false);
		}
		if (AITactics::Is_On_Cooldown(record, air->ID, (int)Frame) || Health_Pct(air) <= values.RetreatHealthPct) {
			return(false);
		}
		if (air->Class->MaxAmmo > 0 && air->Ammo < air->Class->MaxAmmo) {
			return(false);
		}
		// Only group aircraft sitting ready at base / unlaunched team, never ones already mid-strike or flying to a destination.
		if (air->TarCom != NULL || air->NavCom != NULL || (air->Team != NULL && air->Team->IsMoving)) {
			return(false);
		}
		return(true);
	}

	int Owned_Strike_Aircraft_Count(HouseClass const * house)
	{
		int count = 0;
		for (int index = 0; index < Aircraft.Count(); index++) {
			AircraftClass const * air = Aircraft[index];
			if (Breathing(air) && air->House == house && !AIScoutControl::Is_Scout_Team(air->Team)
				&& AITactics::Is_Strike_Aircraft(true, air->Is_Weapon_Equipped(), air->Class->IsDropship, air->Class->IsCarryall,
					air->Class->Max_Passengers(), air->IsALoaner || SuperClass::Is_Support_Loaner(air))) {
				count++;
			}
		}
		return(count);
	}

	void Air_Leader_Step(HouseClass * house, HouseState & state, AITactics::Values const & values)
	{
		if (GameModes::Truce_Active()) {
			return;
		}
		AITactics::Record const & record = state.Record;
		if (record.AirNextAt >= 0 && (int)Frame < record.AirNextAt) {
			return;
		}
		int const min_group = std::max(2, values.AirStrikeMin);
		std::vector<AircraftClass *> ready;
		int strike_worth = 0;
		for (int index = 0; index < Aircraft.Count(); index++) {
			AircraftClass * air = Aircraft[index];
			if (Ready_Strike_Aircraft(house, record, values, air)) {
				ready.push_back(air);
				strike_worth += Worth(air);
			}
		}
		if ((int)ready.size() < min_group) {
			return;
		}

		Cell home(0, 0);
		Home_Of(house, home);
		std::vector<AITactics::AirTargetCandidate> candidates;
		std::vector<TechnoClass *> target_ptrs;
		auto add_target = [&](TechnoClass * techno, int base_val) {
			Cell c;
			if (!Enemy_Seen_Cell(house, techno, c)) {
				return;
			}
			int const aa = Seen_Local_AA(house, c.X, c.Y, values.AirThreatRadius);
			int const dist = AITactics::Cell_Distance(home.X, home.Y, c.X, c.Y);
			candidates.push_back(AITactics::AirTargetCandidate{ techno->ID, c.X, c.Y, base_val, aa, dist });
			target_ptrs.push_back(techno);
		};

		for (int index = 0; index < Buildings.Count(); index++) {
			BuildingClass * b = Buildings[index];
			if (!Known_Enemy(house, b) || b->Class->IsWall || b->Class->IsGate || b->Class->IsInvisibleInGame
				|| b->Class->IsIndestructible) {
				continue;
			}
			BuildingTypeClass const * t = b->Class;
			int val = Worth(b);
			if (t->IsTemple || t->IsNukeSilo || t->IsEMPulseCannon || t->IsPlug || t->Upgrades > 0
				|| t->SuperWeapon != SUPER_NONE || t->SuperWeapon2 != SUPER_NONE || t->SuperWeapon3 != SUPER_NONE) {
				val += 1800;
			} else if (t->ToBuild == RTTI_UNITTYPE || t->IsConstructionYard) {
				val += 1400;
			} else if (t->IsRefinery || t->IsHelipad || t->IsRadar) {
				val += 1000;
			} else if (t->Power > t->Drain) {
				val += 800;
			}
			add_target(b, val);
		}
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass * u = Units[index];
			if (!Known_Enemy(house, u)) {
				continue;
			}
			if (u->Class->IsToHarvest || Worth(u) >= 800) {
				add_target(u, Worth(u) + (u->Class->IsToHarvest ? 900 : 400));
			}
		}

		int const pick = AITactics::Pick_Air_Strike_Target(candidates, strike_worth, values.AirMaxThreatPct);
		if (pick < 0) {
			return;
		}
		AITactics::AirTargetCandidate const & chosen = candidates[pick];
		TechnoClass * target = target_ptrs[pick];
		bool fly_to_last_seen = false;
		if (target->RTTI != RTTI_BUILDING) {
			int const mark = AIVision::Mark_Frame(target, (int)house->HeapID);
			fly_to_last_seen = mark < 0 || (int)Frame - mark > Rule->Know.SeenNow;
		}
		Cell const last_seen_cell((short)chosen.X, (short)chosen.Y);

		for (AircraftClass * air : ready) {
			if (air->Team != NULL) {
				air->Team->Remove(air);
			}
			if (air->In_Radio_Contact()) {
				air->Transmit_Message(RADIO_OVER_OUT);
			}
			if (fly_to_last_seen) {
				air->Assign_Target(NULL);
				air->Assign_Mission(MISSION_MOVE);
				air->Assign_Destination(&Map[last_seen_cell]);
			} else {
				air->Assign_Mission(MISSION_ATTACK);
				air->Assign_Target(target);
			}
			if (air->Ready_To_Commence()) {
				air->Commence();
			}
		}
		AITactics::Record & edit = Edit(state);
		edit.AirStrikes++;
		edit.AirWaitSince = -1;
		edit.AirNextAt = (int)Frame + 150;
		AI_Log_First_Attack(house);
		AI_Log(house, "TACT_AIRLEAD count=%d target=%s id=%d at=%d,%d value=%d aa=%d", (int)ready.size(),
			target->TClass->Name(), chosen.TargetId, chosen.X, chosen.Y, chosen.Value, chosen.LocalAA);
	}

	// --- AIMemory registration (tag TACT) ---

	void Write_Record(HouseClass const * house, AIBlock::Writer & out)
	{
		HouseState const * state = State_Of(house);
		AITactics::Write(state != NULL ? state->Record : AITactics::Record{}, out);
	}

	void Read_Record(HouseClass * house, AIBlock::Reader & in)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			AITactics::Read(state->Record, in);
			state->Dirty = true;
		}
		FoundFieldsFrame = -1;
	}

	void Clear_Record(HouseClass * house)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			*state = HouseState{};
		}
		FoundFieldsFrame = -1;
	}

	uint32_t Digest_Record(HouseClass const * house)
	{
		HouseState * state = State_Of(house);
		if (state == NULL) {
			return(0);
		}
		if (state->Dirty) {
			state->Digest = AITactics::Digest(state->Record);
			state->Dirty = false;
		}
		return(state->Digest);
	}

	bool const Registered = AIMemory::Register({ AIBlock::Tag('T', 'A', 'C', 'T'), Write_Record, Read_Record, Clear_Record, Digest_Record });
}


bool AITacticsControl::Runs_Powers(HouseClass const * house)
{
	return(Registered && State_Of(house) != NULL && AIFix::New_Powers(house));
}


bool AITacticsControl::Runs_Retreat(HouseClass const * house)
{
	return(Registered && State_Of(house) != NULL && AIFix::New_Retreat(house));
}


bool AITacticsControl::Runs_Faction(HouseClass const * house)
{
	return(Registered && State_Of(house) != NULL && AIFix::New_Faction_Tools(house));
}


void AITacticsControl::House_AI(HouseClass * house)
{
	if (house == NULL || house->IsDefeated) {
		return;
	}
	HouseState * state = State_Of(house);
	if (state == NULL) {
		return;
	}
	bool const powers = AIFix::New_Powers(house);
	bool const retreat = AIFix::New_Retreat(house);
	bool const faction = AIFix::New_Faction_Tools(house);
	bool const styles = AIFix::New_Styles(house);
	bool const search_fields = AISearchControl::Runs(house) && Rule->Tactics.SearchFields;
	if (!powers && !retreat && !faction && !styles && !search_fields) {
		return;
	}
	if (styles || powers || retreat || faction) {
		Ensure_Setup_Mask(house, *state);
	}
	if (search_fields) {
		Ensure_Fields_State(*state);
	}
	if (!powers && !retreat && !faction && state->Record.Cooldowns.empty() && state->Record.UnhealedRetreats.empty()) {
		return;
	}
	AITactics::Values const & values = Values_Now();

	if (powers && ((int)Frame + (int)house->HeapID) % FIRESTORM_PERIOD == 0) {
		Firestorm_Step(house, *state, values);
	}
	if (((int)Frame + (int)house->HeapID) % UPDATE_PERIOD != 0) {
		return;
	}
	Prune_House_Cooldowns(house, *state, values);
	if (powers) {
		Emp_Step(house, *state, values);
		Radar_Scan_Step(house, *state, values);
	}
	if (retreat) {
		Retreat_Step(house, *state, values);
	}
	if (faction) {
		Subdrop_Step(house, *state, values);
		Air_Leader_Step(house, *state, values);
	}
}


void AITacticsControl::Ensure_Fields(HouseClass const * house)
{
	HouseState * state = State_Of(house);
	if (state == NULL || (!AISearchControl::Runs(house) && !Runs_Powers(house))) {
		return;
	}
	Ensure_Fields_State(*state);
}


int AITacticsControl::Field_Count(HouseClass const * house)
{
	HouseState * state = State_Of(house);
	if (state == NULL || (!AISearchControl::Runs(house) && !Runs_Powers(house))) {
		return(0);
	}
	Ensure_Fields_State(*state);
	return((int)state->Record.Fields.size());
}


bool AITacticsControl::Field_At(HouseClass const * house, int index, Cell & cell)
{
	HouseState * state = State_Of(house);
	if (state == NULL || (!AISearchControl::Runs(house) && !Runs_Powers(house))) {
		return(false);
	}
	Ensure_Fields_State(*state);
	if (index < 0 || index >= (int)state->Record.Fields.size()) {
		return(false);
	}
	AITactics::FieldCell const & fc = state->Record.Fields[index];
	cell = Cell((short)fc.X, (short)fc.Y);
	return(true);
}


bool AITacticsControl::Active_Scan_Looker(HouseClass const * house, int & x, int & y, int & radius)
{
	if (!Runs_Powers(house)) {
		return(false);
	}
	AITactics::Record const & record = State_Of(house)->Record;
	if (record.ScanUntil < (int)Frame || record.ScanRadius <= 0 || record.ScanX < 0 || record.ScanY < 0) {
		return(false);
	}
	x = record.ScanX;
	y = record.ScanY;
	radius = record.ScanRadius;
	return(true);
}


void AITacticsControl::Note_Seen_Enemy(HouseClass const * house, TechnoClass const * object)
{
	HouseState * state = State_Of(house);
	if (state == NULL || object == NULL || object->House == NULL || !AIFix::New_Styles(house)) {
		return;
	}
	int const owner = Slot_Of(object->House);
	if (owner < 0 || ((state->Record.SeenNodMask >> owner) & 1u) != 0) {
		return;
	}
	if (Is_Nod_Object(object)) {
		Ensure_Setup_Mask(house, *state);
		Edit(*state).SeenNodMask |= (1u << owner);
	}
}


bool AITacticsControl::Enemy_May_Be_Nod(HouseClass const * house)
{
	HouseState * state = State_Of(house);
	if (state == NULL || house == NULL || !AIFix::New_Styles(house)) {
		return(false);
	}
	Ensure_Setup_Mask(house, *state);
	uint32_t const mask = state->Record.SetupNodMask | state->Record.SeenNodMask;
	for (int index = 0; index < Houses.Count() && index < AIVision::HOUSE_SLOTS; index++) {
		HouseClass const * other = Houses[index];
		if (other == NULL || other == house || other->IsDefeated || other->IsObserver
			|| other->Class->IsMultiplayPassive || house->Is_Ally(other)) {
			continue;
		}
		if (((mask >> index) & 1u) != 0) {
			return(true);
		}
	}
	return(false);
}


bool AITacticsControl::Super_Reserved(HouseClass const * house, SuperClass const * super)
{
	if (house == NULL || super == NULL || super->Class == NULL || !super->Can_Place() || !AIArmyControl::Runs(house)) {
		return(false);
	}
	HouseState const * state = State_Of(house);
	if (state == NULL || !AITactics::Level_Allows_Super_Wave(Values_Now(), AIPersonality::Level_Of(house))) {
		return(false);
	}
	int const kind = Offensive_Super_Kind(super->Class->Type);
	if (kind == AITactics::SW_KIND_NONE) {
		return(false);
	}
	AITactics::Record const & record = state->Record;
	int army_id = -1;
	int tx = -1;
	int ty = -1;
	bool const near_commit = AIArmyControl::Wave_Near_Commit(house, Values_Now().SuperWaveHold, army_id, tx, ty);
	if (army_id < 0 || record.SwFiredArmy == army_id) {
		return(false);
	}
	int const slot = house->SuperWeapon.ID(const_cast<SuperClass *>(super));
	if (record.SwHoldArmy == army_id && record.SwSuperSlot == slot && (int)Frame <= record.SwHoldUntil + UPDATE_PERIOD * 2) {
		if (kind == AITactics::SW_KIND_EMP) {
			Cell aim = CELL_NONE;
			return(Wave_Super_Target_Cell(house, AITactics::SW_KIND_EMP, tx, ty, aim));
		}
		return(true);
	}
	if (!near_commit || tx < 0 || ty < 0) {
		return(false);
	}
	if (kind == AITactics::SW_KIND_EMP) {
		Cell aim = CELL_NONE;
		return(Wave_Super_Target_Cell(house, AITactics::SW_KIND_EMP, tx, ty, aim));
	}
	return(true);
}


bool AITacticsControl::Wave_Hold(HouseClass * house, int army_id, int phase, int tx, int ty, bool under_fire)
{
	if (house == NULL || !AIArmyControl::Runs(house)) {
		return(false);
	}
	HouseState * state = State_Of(house);
	AITactics::Values const & values = Values_Now();
	if (state == NULL || !AITactics::Level_Allows_Super_Wave(values, AIPersonality::Level_Of(house))) {
		return(false);
	}
	std::vector<AITactics::SuperCandidate> supers;
	Gather_Wave_Supers(house, tx, ty, supers);
	int const pick = AITactics::Pick_Wave_Super(supers, values.SuperWaveHold);
	AITactics::SuperCandidate const * best = pick >= 0 ? &supers[pick] : nullptr;

	AITactics::Record probe = state->Record;
	int const action = AITactics::Wave_Super_Step(probe, army_id, phase, (int)Frame, under_fire, best, values.SuperWaveHold);

	if (action == AITactics::SWHOLD_WAIT && best != nullptr) {
		if (!(probe == state->Record)) {
			Edit(*state) = probe;
		}
		SuperClass const * super = house->SuperWeapon[best->Slot];
		if (AI_Log_Changed(house, 20, army_id * 16 + phase)) {
			AI_Log(house, "TACT_SWWAVE army=%d phase=%d super=%s action=hold left=%d target=%d,%d", army_id, phase,
				super != NULL && super->Class != NULL ? super->Class->Name() : "?", best->FramesLeft, tx, ty);
		}
		return(true);
	}
	if (action == AITactics::SWHOLD_FIRE_AND_GO && best != nullptr) {
		SuperClass * super = house->SuperWeapon[best->Slot];
		Cell aim = CELL_NONE;
		bool fired = false;
		if (super != NULL && super->Can_Place() && Wave_Super_Target_Cell(house, best->Kind, tx, ty, aim)) {
			house->Place_Special_Blast((SuperWeaponType)best->Slot, aim);
			fired = !super->Is_Ready();
		}
		if (!fired) {
			probe.SuperWaveFires = state->Record.SuperWaveFires;
		}
		if (!(probe == state->Record)) {
			Edit(*state) = probe;
		}
		if (fired) {
			AI_Log(house, "TACT_SWWAVE army=%d phase=%d super=%s action=fire at=%d,%d target=%d,%d", army_id, phase,
				super != NULL && super->Class != NULL ? super->Class->Name() : "?", aim.X, aim.Y, tx, ty);
			AIChatterControl::Notify(house, AIChatter::EV_SPECIAL_WEAPON);
		}
		return(false);
	}
	if (!(probe == state->Record)) {
		Edit(*state) = probe;
	}
	return(false);
}


bool AITacticsControl::Holds_Unit(HouseClass const * house, FootClass const * foot)
{
	if (house == NULL || foot == NULL) {
		return(false);
	}
	HouseState const * state = State_Of(house);
	if (state == NULL) {
		return(false);
	}
	AITactics::Record const & record = state->Record;
	if (record.SubState != AITactics::SUB_NONE) {
		if (record.SubApcId == foot->ID) {
			return(true);
		}
		if (std::find(record.SubPassengers.begin(), record.SubPassengers.end(), foot->ID) != record.SubPassengers.end()) {
			return(true);
		}
	}
	return(AITactics::Is_On_Cooldown(record, foot->ID, (int)Frame));
}


bool AITacticsControl::Hold_Single_Air_Team(TeamClass * team)
{
	if (team == NULL || team->House == NULL || team->Class == NULL || team->Class->IsBaseDefense || !Runs_Faction(team->House)) {
		return(false);
	}
	if (AIScoutControl::Is_Scout_Team(team) || team->Total != 1 || team->Member == NULL || team->Member->RTTI != RTTI_AIRCRAFT) {
		return(false);
	}
	HouseClass * house = team->House;
	AircraftClass * air = static_cast<AircraftClass *>(team->Member);
	if (!AITactics::Is_Strike_Aircraft(true, air->Is_Weapon_Equipped(), air->Class->IsDropship, air->Class->IsCarryall,
		air->Class->Max_Passengers(), air->IsALoaner || SuperClass::Is_Support_Loaner(air))) {
		return(false);
	}
	AITactics::Values const & values = Values_Now();
	int const min_group = std::max(2, values.AirStrikeMin);
	if (Owned_Strike_Aircraft_Count(house) < min_group) {
		return(false);
	}
	HouseState & state = *State_Of(house);
	int const wait = std::max(0, values.AirGroupWait);
	if (state.Record.AirWaitSince >= 0 && (int)Frame - state.Record.AirWaitSince > wait + UPDATE_PERIOD) {
		Edit(state).AirWaitSince = -1;
	}
	if (state.Record.AirWaitSince < 0) {
		Edit(state).AirWaitSince = (int)Frame;
	}
	if ((int)Frame - state.Record.AirWaitSince >= wait) {
		return(false);
	}
	if (AI_Log_Due(house, 21, 180)) {
		AI_Log(house, "TACT_AIRLEAD count=1 unit=%s id=%d action=wait_wingman", air->Class->Name(), air->ID);
	}
	return(true);
}


void AITacticsControl::Summary(HouseClass const * house, char * buffer, int size)
{
	if (buffer == NULL || size <= 0) {
		return;
	}
	buffer[0] = '\0';
	HouseState const * state = State_Of(house);
	if (state == NULL || (!AIFix::New_Powers(house) && !AIFix::New_Retreat(house) && !AIFix::New_Faction_Tools(house))) {
		return;
	}
	AITactics::Record const & r = state->Record;
	std::snprintf(buffer, (size_t)size,
		"emp=%d firestorm_on=%d firestorm_off=%d scans=%d sw_holds=%d sw_fires=%d retreats=%d fallbacks=%d subdrops=%d airstrikes=%d",
		r.EmpShots, r.FirestormOns, r.FirestormOffs, r.RadarScans, r.SuperWaveHolds, r.SuperWaveFires,
		r.Retreats, r.Fallbacks, r.SubDrops, r.AirStrikes);
}
