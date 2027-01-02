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

#include "aibasectl.h"

#include "_map.h"
#include "_rules.h"
#include "_warhead.h"
#include "aibase.h"
#include "aifix.h"
#include "aiknowctl.h"
#include "ailog.h"
#include "aimemory.h"
#include "aipersonality.h"
#include "aiseat.h"
#include "aivision.h"
#include "airctype.h"
#include "building.h"
#include "builtype.h"
#include "bullettype.h"
#include "cell.h"
#include "cheats.h"
#include "engineermulti.h"
#include "face.h"
#include "factory.h"
#include "foot.h"
#include "gamemode.h"
#include "globals.h"
#include "halfcliff.h"
#include "horde.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "inline.h"
#include "isotile.h"
#include "isotype.h"
#include "map.h"
#include "paveplan.h"
#include "roadtraffic.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"
#include "super.h"
#include "team.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"
#include "wallcost.h"
#include "warhead.h"
#include "weapon.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace
{
	constexpr int ENG_TICK = 5;
	constexpr int BASE_TICK = 15;
	constexpr int FIELD_PERIOD = 150;
	constexpr int ENEMY_SAFE_CELLS = 14;
	constexpr int DEPLOY_SCAN_RADIUS = 12;

	// Reserved log channels for lane base-2442 (code/ailog.h).
	constexpr int CH_HARV_QUOTA = 24;
	constexpr int CH_LOW_POWER = 25;
	constexpr int CH_LAYOUT = 26;
	constexpr int CH_CREEP = 27;

	struct HouseState
	{
		AIBase::Record Record;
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

	AIBase::Record & Edit(HouseState & state)
	{
		state.Dirty = true;
		return(state.Record);
	}

	void Write_Record(HouseClass const * house, AIBlock::Writer & out)
	{
		HouseState const * state = State_Of(house);
		AIBase::Write(state != NULL ? state->Record : AIBase::Record{}, out);
	}

	void Read_Record(HouseClass * house, AIBlock::Reader & in)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			AIBase::Read(state->Record, in);
			state->Dirty = true;
		}
	}

	void Clear_Record(HouseClass * house)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			state->Record = AIBase::Record{};
			state->Digest = 0;
			state->Dirty = false;
		}
	}

	uint32_t Digest_Record(HouseClass const * house)
	{
		HouseState * state = State_Of(house);
		if (state == NULL) {
			return(0);
		}
		if (state->Dirty) {
			state->Digest = AIBase::Digest(state->Record);
			state->Dirty = false;
		}
		return(state->Digest);
	}

	struct RegisterBaseMemory
	{
		RegisterBaseMemory(void)
		{
			AIMemory::RecordType record{};
			record.Tag = AIBase::TAG;
			record.Write = &Write_Record;
			record.Read = &Read_Record;
			record.Clear = &Clear_Record;
			record.Digest = &Digest_Record;
			AIMemory::Register(record);
		}
	} _RegisterBaseMemory;

	int Verses_Percent(WarheadTypeClass const * warhead, int armor)
	{
		if (warhead == NULL || armor < 0 || armor >= ARMOR_COUNT) {
			return(0);
		}
		return((int)std::lround(warhead->Armor_Modifier(static_cast<ArmorType>(armor)) * 100.0));
	}

	UnitClass * Find_Unit_By_ID(int id)
	{
		if (id < 0) {
			return(NULL);
		}
		for (int i = 0; i < Units.Count(); i++) {
			UnitClass * u = Units[i];
			if (u != NULL && u->IsActive && u->ID == id) {
				return(u);
			}
		}
		return(NULL);
	}

	BuildingClass * Find_Building_By_ID(int id)
	{
		if (id < 0) {
			return(NULL);
		}
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * b = Buildings[i];
			if (b != NULL && b->IsActive && b->ID == id) {
				return(b);
			}
		}
		return(NULL);
	}

	InfantryClass * Find_Infantry_By_ID(int id)
	{
		if (id < 0) {
			return(NULL);
		}
		for (int i = 0; i < Infantry.Count(); i++) {
			InfantryClass * inf = Infantry[i];
			if (inf != NULL && inf->IsActive && inf->ID == id) {
				return(inf);
			}
		}
		return(NULL);
	}

	void Release_Held_Unit(HouseClass const * house, UnitClass * unit)
	{
		if (unit != NULL && unit->IsActive && unit->House == house && unit->Team == NULL
			&& !unit->IsHoldingHill && !unit->IsALoaner && !SuperClass::Is_Support_Loaner(unit)) {
			unit->IsTeamRecruitable = true;
			unit->IsAutocreateRecruitable = true;
		}
	}

	bool Has_Living_Hill_Holder(HouseClass const * house)
	{
		for (int i = 0; i < Units.Count(); i++) {
			UnitClass const * u = Units[i];
			if (u != NULL && u->IsActive && !u->IsInLimbo && u->Strength > 0 && u->House == house && u->IsHoldingHill) {
				return(true);
			}
		}
		for (int i = 0; i < Infantry.Count(); i++) {
			InfantryClass const * inf = Infantry[i];
			if (inf != NULL && inf->IsActive && !inf->IsInLimbo && inf->Strength > 0 && inf->House == house && inf->IsHoldingHill) {
				return(true);
			}
		}
		return(false);
	}

	bool Is_Creep_Or_Expand_Type(BuildingTypeClass const * type, bool include_plug_upgrades)
	{
		if (type == NULL) {
			return(false);
		}
		if (!include_plug_upgrades && !type->PowersUpBuilding.empty()) {
			return(false);
		}
		return(type->IsRefinery || type->IsBaseDefense || type == Rule->WallTower);
	}

	// Strict seen-only check: the enemy unit must be in live line-of-sight right now, never cloaked or underground
	// without sensor coverage, and never an expired memory in shroud.
	bool Is_Enemy_Seen_Now(HouseClass const * house, TechnoClass const * obj)
	{
		int const slot = Slot_Of(house);
		if (slot < 0 || obj == NULL || !obj->IsActive || obj->IsInLimbo || obj->Strength <= 0 || obj->House == NULL) {
			return(false);
		}
		if (obj->House == house || house->Is_Ally(obj->House)
			|| (Session.Type != GAME_NORMAL && obj->House->Class != NULL && obj->House->Class->IsMultiplayPassive)) {
			return(false);
		}
		if (obj->Is_Stealth_Hidden_From(house)) {
			return(false);
		}
		Cell const cell = obj->Get_Coord().As_Cell();
		if (obj->In_Which_Layer() == LAYER_UNDERGROUND && (!Map.In_Radar(cell) || !Map[cell].Is_Sensed(house->HeapID))) {
			return(false);
		}
		if (!AIVision::Is_Known(obj, house)) {
			return(false);
		}
		int const mark = AIVision::Mark_Frame(obj, slot);
		int const window = std::max(6, Rule->Know.SeenNow);
		return(mark >= 0 && Frame - mark <= window);
	}

	bool Is_Active_Standing_Building(BuildingClass const * b, HouseClass const * house)
	{
		return(b != NULL && b->IsActive && !b->IsInLimbo && b->Strength > 0 && b->House == house
			&& b->Mission != MISSION_DECONSTRUCTION && b->MissionQueue != MISSION_DECONSTRUCTION && !b->IsGoingToBlow);
	}

	int Count_Active_ConYards(HouseClass const * house, BuildingClass ** first_out = NULL)
	{
		int count = 0;
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * b = Buildings[i];
			if (Is_Active_Standing_Building(b, house) && (b->Class->IsConstructionYard || b->Class->ToBuild == RTTI_BUILDINGTYPE)) {
				if (first_out != NULL && *first_out == NULL) {
					*first_out = b;
				}
				count++;
			}
		}
		return(count);
	}

	bool Has_MCV_Alive_Or_Building(HouseClass const * house)
	{
		for (int i = 0; i < Units.Count(); i++) {
			UnitClass const * u = Units[i];
			if (u != NULL && u->IsActive && !u->IsInLimbo && u->Strength > 0 && u->House == house && Rule->Is_Base_Unit(u->Class)) {
				return(true);
			}
		}
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass const * b = Buildings[i];
			if (!Is_Active_Standing_Building(b, house) || b->Factory == NULL) {
				continue;
			}
			TechnoClass const * obj = b->Factory->Get_Object();
			if (obj != NULL && Rule->Is_Base_Unit(obj->TClass)) {
				return(true);
			}
		}
		for (int i = 0; i < Factories.Count(); i++) {
			FactoryClass * f = Factories[i];
			if (f != NULL && f->Get_House() == house && f->Get_Object() != NULL && Rule->Is_Base_Unit(f->Get_Object()->TClass)) {
				return(true);
			}
		}
		return(false);
	}

	UnitTypeClass const * Side_MCV_Buildable(HouseClass * house)
	{
		if (house == NULL || house->Class == NULL) {
			return(NULL);
		}
		int const side = (house->ActLike != HOUSE_NONE) ? (int)house->ActLike : HouseTypes.ID(house->Class);
		UnitTypeClass const * mcv = Rule->Base_Unit_For(side);
		if (mcv == NULL || mcv->DeploysInto == NULL) {
			return(NULL);
		}
		if (house->Can_Build(mcv, false, false) <= 0) {
			return(NULL);
		}
		BuildingClass const * wf = mcv->Who_Can_Build_Me(true, true, true, house);
		if (wf == NULL || (wf->Class->IsTechBuilding && AIFix::Tech_Factories_Idle())) {
			return(NULL);
		}
		return(mcv);
	}

	bool Has_Viable_Combat_Production(HouseClass * house)
	{
		bool has_factory = false;
		int cheapest = INT32_MAX;
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass const * b = Buildings[i];
			if (!Is_Active_Standing_Building(b, house)) {
				continue;
			}
			if (b->Class->IsTechBuilding && AIFix::Tech_Factories_Idle()) {
				continue;
			}
			RTTIType const to_build = b->Class->ToBuild;
			if (to_build == RTTI_INFANTRYTYPE) {
				has_factory = true;
				for (int t = 0; t < InfantryTypes.Count(); t++) {
					InfantryTypeClass const * it = InfantryTypes[t];
					if (it != NULL && it->Cost_Of(house) > 0 && house->Can_Build(it, false, false) > 0 && it->Who_Can_Build_Me(true, true, true, house) != NULL) {
						cheapest = std::min(cheapest, it->Cost_Of(house));
					}
				}
			} else if (to_build == RTTI_UNITTYPE) {
				has_factory = true;
				for (int t = 0; t < UnitTypes.Count(); t++) {
					UnitTypeClass const * ut = UnitTypes[t];
					if (ut != NULL && !ut->IsToHarvest && ut->Cost_Of(house) > 0 && house->Can_Build(ut, false, false) > 0 && ut->Who_Can_Build_Me(true, true, true, house) != NULL) {
						cheapest = std::min(cheapest, ut->Cost_Of(house));
					}
				}
			} else if (to_build == RTTI_AIRCRAFTTYPE) {
				has_factory = true;
				for (int t = 0; t < AircraftTypes.Count(); t++) {
					AircraftTypeClass const * at = AircraftTypes[t];
					if (at != NULL && at->Cost_Of(house) > 0 && house->Can_Build(at, false, false) > 0 && at->Who_Can_Build_Me(true, true, true, house) != NULL) {
						cheapest = std::min(cheapest, at->Cost_Of(house));
					}
				}
			}
		}
		if (!has_factory || cheapest == INT32_MAX) {
			return(false);
		}
		return(house->Available_Money() >= cheapest || house->Can_Make_Money());
	}

	void Ensure_Home_Anchor(HouseClass const * house, HouseState & state)
	{
		if (state.Record.HomeX >= 0 && state.Record.HomeY >= 0) {
			return;
		}
		Cell anchor(0, 0);
		BuildingClass * yard = NULL;
		if (Count_Active_ConYards(house, &yard) > 0 && yard != NULL) {
			anchor = yard->PositionCell;
		} else if (house->Base.PlacementCenter != Cell(0, 0)) {
			anchor = house->Base.PlacementCenter;
		} else if (house->Center != COORD_NONE) {
			anchor = house->Center.As_Cell();
		}
		if (anchor != Cell(0, 0) && Map.In_Radar(anchor)) {
			AIBase::Record & rec = Edit(state);
			rec.HomeX = anchor.X;
			rec.HomeY = anchor.Y;
		}
	}

	// -------------------------------------------------------------------------
	// 1. Low-power interrupt
	// -------------------------------------------------------------------------

	BuildingTypeClass const * Choose_Power_Structure(HouseClass * house, int extra_refund)
	{
		if (house->ActLike == HOUSE_GOOD || stricmp(house->Class->IniName, "GDI") == 0) {
			if (Rule->GDIPowerTurbine != NULL && Rule->GDIPowerPlant != NULL && !house->Is_Upgrade_Queue_Full(Rule->GDIPowerTurbine)) {
				for (int i = 0; i < Buildings.Count(); i++) {
					BuildingClass const * b = Buildings[i];
					if (Is_Active_Standing_Building(b, house) && b->Class == Rule->GDIPowerPlant && b->UpgradeLevel < b->Class->Upgrades) {
						if (house->Available_Money() + extra_refund < Rule->GDIPowerPlant->Cost_Of(house)) {
							return(Rule->GDIPowerTurbine);
						}
						break;
					}
				}
			}
			if (Rule->GDIPowerPlant != NULL) {
				return(Rule->GDIPowerPlant);
			}
		} else {
			DynamicVectorClass<BuildingTypeClass const *> owned;
			for (int i = 0; i < Buildings.Count(); i++) {
				BuildingClass const * b = Buildings[i];
				if (Is_Active_Standing_Building(b, house)) {
					owned.Add(b->Class);
				}
			}
			if (Rule->NodAdvancedPower != NULL
				&& house->AI_Has_Prerequisites(Rule->NodAdvancedPower, owned, owned.Count())
				&& house->Available_Money() + extra_refund >= Rule->NodAdvancedPower->Cost_Of(house)) {
				return(Rule->NodAdvancedPower);
			}
			if (Rule->NodRegularPower != NULL) {
				return(Rule->NodRegularPower);
			}
		}
		return(house->Get_First_Ownable(Rule->BuildPower));
	}

	bool Is_Power_Building(BuildingTypeClass const * type)
	{
		return(type != NULL && type->Power > 0);
	}

	void Step_Low_Power(HouseClass * house, HouseState & state)
	{
		BuildingClass * yard = NULL;
		int const yards = Count_Active_ConYards(house, &yard);
		if (yards <= 0 || yard == NULL) {
			return;
		}

		bool already_power = false;
		if (house->BuildStructure != STRUCT_NONE && Is_Power_Building(BuildingTypes[house->BuildStructure])) {
			already_power = true;
		}

		BuildingClass * active_yard = NULL;
		BuildingTypeClass const * active_type = NULL;
		int completion = 0;
		int est_refund = 0;

		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * b = Buildings[i];
			if (!Is_Active_Standing_Building(b, house) || b->Class->ToBuild != RTTI_BUILDINGTYPE || b->Factory == NULL) {
				continue;
			}
			TechnoClass const * prod = b->Factory->Get_Object();
			if (prod == NULL || prod->RTTI != RTTI_BUILDING) {
				continue;
			}
			BuildingTypeClass const * btype = static_cast<BuildingClass const *>(prod)->Class;
			if (Is_Power_Building(btype) || btype->IsConstructionYard) {
				already_power = true;
				break;
			}
			if (active_yard == NULL) {
				active_yard = b;
				active_type = btype;
				completion = b->Factory->Completion();
				est_refund = btype->Cost_Of(house) * completion / FactoryClass::STEP_COUNT;
			}
		}

		BaseNodeClass * next_node = house->Base.Next_Buildable();
		if (active_yard == NULL && house->BuildStructure == STRUCT_NONE
			&& next_node != NULL && next_node->Type >= STRUCT_FIRST && Is_Power_Building(BuildingTypes[next_node->Type])) {
			already_power = true;
		}

		BuildingTypeClass const * power_choice = Choose_Power_Structure(house, est_refund);
		if (power_choice == NULL) {
			return;
		}

		int const active_id = active_type != NULL
			? (int)active_type->HeapID
			: (house->BuildStructure != STRUCT_NONE ? (int)house->BuildStructure : -1);

		if (!AIBase::Should_Interrupt_For_Power(
				Rule->Base,
				house->Power,
				house->Drain,
				true,
				already_power,
				active_id,
				completion,
				FactoryClass::STEP_COUNT,
				house->Available_Money(),
				est_refund,
				power_choice->Cost_Of(house),
				house->Can_Make_Money())) {
			return;
		}

		// Throttle repeated inserts if no yard has picked up the power node yet.
		if (state.Record.LowPowerFrame >= 0 && Frame - state.Record.LowPowerFrame < 45) {
			return;
		}

		char const * held_name = "none";
		int refund = 0;
		if (active_yard != NULL && active_yard->Factory != NULL) {
			held_name = active_type != NULL ? active_type->Name() : "building";
			int const before = house->Available_Money();
			active_yard->Factory->Abandon();
			delete active_yard->Factory;
			active_yard->Factory = NULL;
			refund = std::max(0, house->Available_Money() - before);
		} else if (house->BuildStructure != STRUCT_NONE) {
			held_name = BuildingTypes[house->BuildStructure]->Name();
		}

		int const next_idx = house->Base.Next_Buildable_Index();
		if (next_idx >= 0) {
			StructType const existing = house->Base.Nodes[next_idx].Type;
			if (existing < STRUCT_FIRST || !Is_Power_Building(BuildingTypes[existing])) {
				house->Base.Nodes.Insert_After(next_idx - 1, BaseNodeClass(power_choice->HeapID, Cell(0, 0)));
			}
		} else {
			house->Base.Nodes.Add(BaseNodeClass(power_choice->HeapID, Cell(0, 0)));
		}
		house->BuildStructure = power_choice->HeapID;

		AIBase::Record & rec = Edit(state);
		rec.HeldStructure = active_id;
		rec.LowPowerFrame = Frame;
		rec.LowPowerCount++;

		if (AI_Log_Due(house, CH_LOW_POWER, 30)) {
			AI_Log(house, "BASE_LOWPOWER power=%d drain=%d held=%s build=%s refund=%d count=%d",
				house->Power, house->Drain, held_name, power_choice->Name(), refund, rec.LowPowerCount);
		}
	}

	// -------------------------------------------------------------------------
	// 1b. Silos when storage runs short (the house is bound by storage, Bound_By_Storage)
	// -------------------------------------------------------------------------

	bool Is_Silo_Type(BuildingTypeClass const * type)
	{
		return(type != NULL && type->Capacity > 0 && !type->IsRefinery && !type->IsWeeder);
	}

	/// The storage building this house builds: the first silo type in heap order it may own and build now.
	BuildingTypeClass const * Choose_Silo(HouseClass * house)
	{
		for (int i = 0; i < BuildingTypes.Count(); i++) {
			BuildingTypeClass const * type = BuildingTypes[i];
			if (Is_Silo_Type(type) && (type->Get_Ownable() & (1 << house->ActLike)) != 0 && house->Can_Build(type, false, false) > 0) {
				return(type);
			}
		}
		return(NULL);
	}

	void Step_Silo(HouseClass * house)
	{
		BuildingClass * yard = NULL;
		if (Count_Active_ConYards(house, &yard) <= 0 || yard == NULL) {
			return;
		}
		BuildingTypeClass const * silo = Choose_Silo(house);
		if (silo == NULL) {
			return;
		}

		bool pending = house->BuildStructure == silo->HeapID;
		int silos = 0;
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass const * b = Buildings[i];
			if (!Is_Active_Standing_Building(b, house)) {
				continue;
			}
			if (Is_Silo_Type(b->Class)) {
				silos++;
			}
			if (b->Class->ToBuild == RTTI_BUILDINGTYPE && b->Factory != NULL) {
				TechnoClass const * prod = b->Factory->Get_Object();
				if (prod != NULL && prod->RTTI == RTTI_BUILDING && Is_Silo_Type(static_cast<BuildingClass const *>(prod)->Class)) {
					pending = true;
				}
			}
		}
		int const next_idx = house->Base.Next_Buildable_Index();
		if (next_idx >= 0 && house->Base.Nodes[next_idx].Type == silo->HeapID) {
			pending = true;
		}

		int load = 0;
		for (int i = 0; i < Rule->HarvesterUnit.Count(); i++) {
			if (Rule->HarvesterUnit[i] != NULL) {
				load = std::max(load, Rule->HarvesterUnit[i]->Capacity);
			}
		}
		int const stored = house->Tiberium.Get_Total_Amount();
		if (!AIBase::Wants_Silo(house->Capacity, stored, load, silos, pending)) {
			return;
		}

		// An unbuilt silo node further down the plan moves to the front; otherwise a new one goes there.
		int const later = house->Base.Next_Buildable_Index(silo->HeapID);
		if (later >= 0 && next_idx >= 0 && later > next_idx) {
			BaseNodeClass const node = house->Base.Nodes[later];
			house->Base.Nodes.Delete_Index(later);
			house->Base.Nodes.Insert_After(next_idx - 1, node);
		} else if (next_idx >= 0) {
			house->Base.Nodes.Insert_After(next_idx - 1, BaseNodeClass(silo->HeapID, Cell(0, 0)));
		} else {
			house->Base.Nodes.Add(BaseNodeClass(silo->HeapID, Cell(0, 0)));
		}
		AI_Log(house, "BASE_SILO capacity=%d stored=%d load=%d silos=%d build=%s", house->Capacity, stored, load, silos, silo->Name());
	}

	// -------------------------------------------------------------------------
	// 2. Selling a building a seen enemy engineer is about to capture
	// -------------------------------------------------------------------------

	bool Is_Sellable_Capturable_Structure(BuildingClass const * b, HouseClass const * house)
	{
		if (!Is_Active_Standing_Building(b, house)) {
			return(false);
		}
		BuildingTypeClass const * t = b->Class;
		if (t == NULL || t->IsIndestructible || t->IsTechBuilding || t->Is_Tech_Structure()
			|| t->IsWall || t->IsGate || t->IsLaserFence || t->IsLaserFencePost
			|| t->IsFirestormWall || t->ToTile != NULL || t->IsUnsellable || t->IsInvisibleInGame) {
			return(false);
		}
		if (b->Mission == MISSION_CONSTRUCTION || Horde::Keeps_Yard(b) || Cheats::Spares(b)) {
			return(false);
		}
		return(t->Is_Captureable_Here());
	}

	int Weapon_Anti_Inf_Damage(WeaponTypeClass const * weapon, ArmorType armor)
	{
		if (weapon == NULL || weapon->Attack <= 0 || weapon->WarheadPtr == NULL || weapon->Bullet == NULL) {
			return(0);
		}
		if (!weapon->Bullet->IsAntiGround) {
			return(0);
		}
		int const verses = Verses_Percent(weapon->WarheadPtr, (int)armor);
		return((int)((int64_t)weapon->Attack * std::max(0, verses) / 100));
	}

	void Assess_Defenders_Against_Engineer(
		HouseClass const * house,
		InfantryClass const * eng,
		int & ready_damage,
		bool & aimed_at_eng)
	{
		ready_damage = 0;
		aimed_at_eng = false;
		Coord const eng_coord = eng->Center_Coord();
		ArmorType const armor = eng->Class->Armor;

		auto accumulate = [&](TechnoClass const * def) {
			if (def == NULL || !def->IsActive || def->IsInLimbo || def->Strength <= 0 || def->House == NULL) {
				return;
			}
			if (def->House != house && !house->Is_Ally(def->House)) {
				return;
			}
			if (def->StunDuration > 0) {
				return;
			}
			if (def->RTTI == RTTI_BUILDING) {
				BuildingClass const * db = static_cast<BuildingClass const *>(def);
				if (db->Mission == MISSION_CONSTRUCTION || db->Mission == MISSION_DECONSTRUCTION) {
					return;
				}
				if (db->Class->IsPowered && !db->Is_Powered_On()) {
					return;
				}
			}
			WeaponDataStruct const * ws = def->Get_Class_Weapon_Data(0);
			WeaponTypeClass const * w = (ws != NULL) ? ws->Weapon : NULL;
			int dmg = Weapon_Anti_Inf_Damage(w, armor);
			if (dmg <= 0) {
				WeaponDataStruct const * ws2 = def->Get_Class_Weapon_Data(1);
				WeaponTypeClass const * w2 = (ws2 != NULL) ? ws2->Weapon : NULL;
				dmg = Weapon_Anti_Inf_Damage(w2, armor);
				if (dmg > 0) {
					w = w2;
				}
			}
			if (dmg <= 0 || w == NULL) {
				return;
			}
			int const dist_lep = ::Distance(def->Center_Coord(), eng_coord);
			int const reach_lep = (int)w->Range + CELL_LEPTON;
			if (dist_lep > reach_lep) {
				return;
			}
			bool const targeting_eng = (def->TarCom == (AbstractClass const *)eng);
			if (!targeting_eng && def->TarCom != NULL && def->In_Range(def->TarCom)) {
				// Busy shooting another target already in range.
				return;
			}
			ready_damage += dmg;
			if (targeting_eng) {
				aimed_at_eng = true;
			}
		};

		for (int i = 0; i < Buildings.Count(); i++) {
			accumulate(Buildings[i]);
		}
		for (int i = 0; i < Infantry.Count(); i++) {
			accumulate(Infantry[i]);
		}
		for (int i = 0; i < Units.Count(); i++) {
			accumulate(Units[i]);
		}
	}

	void Step_Engineer_Sell(HouseClass * house, HouseState & state)
	{
		int const level = AIPersonality::Level_Of(house);
		bool enabled = false;
		int const delay = AIBase::Engineer_Delay_For_Level(Rule->Base, level, enabled);
		if (!enabled) {
			if (!state.Record.Watches.empty()) {
				Edit(state).Watches.clear();
			}
			return;
		}

		int const sell_cells = std::max(1, Rule->Base.EngineerSellCells);

		// Prune stale watch entries first.
		if (!state.Record.Watches.empty()) {
			AIBase::Record copy = state.Record;
			if (AIBase::Prune_Engineer_Watches(copy, sell_cells + 1, [&](int bid, int eid, int keep_cells) {
				BuildingClass const * b = Find_Building_By_ID(bid);
				InfantryClass const * inf = Find_Infantry_By_ID(eid);
				if (b == NULL || inf == NULL || !Is_Sellable_Capturable_Structure(b, house)
					|| !Is_Enemy_Seen_Now(house, inf) || GameModes::Truce_Between(house, inf->House)) {
					return(false);
				}
				Cell const ic = inf->Get_Coord().As_Cell();
				Cell const bc = b->PositionCell;
				return(AIBase::Footprint_Distance(ic.X, ic.Y, bc.X, bc.Y, b->Class->Width(), b->Class->Height(false)) <= keep_cells);
			})) {
				Edit(state) = std::move(copy);
			}
		}

		// Collect currently seen enemy capture engineers once.
		std::vector<InfantryClass *> engineers;
		for (int i = 0; i < Infantry.Count(); i++) {
			InfantryClass * inf = Infantry[i];
			if (inf == NULL || inf->Class == NULL) {
				continue;
			}
			if (inf->Class->IsAgent || inf->Class->IsVehicleThief || (!inf->Class->IsEngineer && !inf->Class->IsCapture)) {
				continue;
			}
			if (!Is_Enemy_Seen_Now(house, inf) || GameModes::Truce_Between(house, inf->House)) {
				continue;
			}
			engineers.push_back(inf);
		}
		if (engineers.empty()) {
			return;
		}

		bool const multi_eng_rule = (Session.Type != GAME_NORMAL && Session.Options.CrapEngineers);

		for (int bi = 0; bi < Buildings.Count(); bi++) {
			BuildingClass * b = Buildings[bi];
			if (!Is_Sellable_Capturable_Structure(b, house)) {
				continue;
			}
			Cell const bc = b->PositionCell;
			int const bw = b->Class->Width();
			int const bh = b->Class->Height(false);

			int nearby_eng_count = 0;
			for (InfantryClass * inf : engineers) {
				Cell const ic = inf->Get_Coord().As_Cell();
				if (AIBase::Footprint_Distance(ic.X, ic.Y, bc.X, bc.Y, bw, bh) <= sell_cells + 1) {
					nearby_eng_count++;
				}
			}
			if (nearby_eng_count == 0) {
				continue;
			}

			bool const only_damages = AIBase::Engineers_Only_Damage(
				multi_eng_rule,
				b->Class->IsIndestructible,
				b->Strength,
				b->Class->MaxStrength,
				nearby_eng_count,
				Rule->EngineerCaptureLevel,
				Rule->EngineerDamage);

			for (InfantryClass * inf : engineers) {
				Cell const ic = inf->Get_Coord().As_Cell();
				int const dist = AIBase::Footprint_Distance(ic.X, ic.Y, bc.X, bc.Y, bw, bh);
				if (dist > sell_cells) {
					continue;
				}
				int ready_dmg = 0;
				bool aimed = false;
				Assess_Defenders_Against_Engineer(house, inf, ready_dmg, aimed);
				bool const poised = AIBase::Defender_Poised_To_Kill(inf->Strength, dist, ready_dmg, aimed);

				AIBase::Record & rec = Edit(state);
				bool const sell_now = AIBase::Check_Engineer_Sell(
					rec, Rule->Base, level, Frame, b->ID, inf->ID, dist, poised, only_damages);
				if (sell_now) {
					int const refund = b->Refund_Amount();
					b->Sell_Back(1);
					if (b->Mission == MISSION_DECONSTRUCTION || b->MissionQueue == MISSION_DECONSTRUCTION) {
						rec.EngSellCount++;
						AI_Log(house, "BASE_ENGSELL bldg=%s id=%d at=%d,%d eng=%s eng_id=%d dist=%d delay=%d refund=%d",
							b->Class->Name(), b->ID, bc.X, bc.Y, inf->Class->Name(), inf->ID, dist, delay, refund);
					}
					break;
				}
			}
		}
	}

	// -------------------------------------------------------------------------
	// Shared MCV deploy-cell finder (for yard_rebuild and second_base)
	// -------------------------------------------------------------------------

	bool Is_Safe_From_Known_Enemies(HouseClass const * house, Cell const & cell);

	// Temporarily lifts a live MCV off the map around Legal_Placement (matching UnitClass::Try_To_Deploy in unit.cpp:2155-2177),
	// so the MCV's own occupation bits never reject the 3x3 Construction Yard foundation centered on its cell.
	bool Deploy_Legal_At(UnitClass * live_mcv, UnitTypeClass const * mcv_type, Cell const & unit_cell)
	{
		if (mcv_type == NULL || mcv_type->DeploysInto == NULL || !Map.In_Local_Radar(unit_cell)) {
			return(false);
		}
		BuildingTypeClass const * yard_type = mcv_type->DeploysInto;
		Cell const top_left = yard_type->Is_Mobile_Deployer() ? unit_cell : Adjacent_Cell(unit_cell, FACING_NW);
		if (!Map.In_Local_Radar(top_left)) {
			return(false);
		}
		bool const lift = (live_mcv != NULL && live_mcv->IsActive && !live_mcv->IsInLimbo && live_mcv->IsDown);
		if (lift) {
			live_mcv->Mark(MARK_UP);
			live_mcv->Locomotion->Mark_All_Occupation_Bits(MARK_UP);
		}
		bool const legal = yard_type->Legal_Placement(top_left, NULL);
		if (lift) {
			live_mcv->Locomotion->Mark_All_Occupation_Bits(MARK_DOWN);
			live_mcv->Mark(MARK_DOWN);
		}
		return(legal);
	}

	bool Is_Urban_Corridor_Map(void)
	{
		return(!Session.IsWDT && ((Scen != NULL && Scen->Theater == THEATER_TOKYO) || RoadTraffic::Is_Active()));
	}

	bool Is_Rail_Or_Rail_Tunnel_Cell(CellClass const & c)
	{
		if (c.Land_Type() == LAND_RAILROAD || c.Is_Overlay_Elevated_Rail() || c.Is_Tile_Rail_Tunnel()) {
			return(true);
		}
		int const further = IsometricTileTypeClass::Further_Set(c.ITType);
		return(HalfCliff::Is_ElevRail_Tunnel(further)
			|| further == HalfCliff::FURTHER_STONE_RAIL_TUNNELS
			|| further == HalfCliff::FURTHER_LIT_RAIL_TUNNELS);
	}

	bool Footprint_Near_Rail_Or_Tunnel(Cell const & top_left, int w, int h)
	{
		for (int dy = -1; dy <= h; dy++) {
			for (int dx = -1; dx <= w; dx++) {
				Cell const c(top_left.X + dx, top_left.Y + dy);
				if (Map.In_Radar(c) && Is_Rail_Or_Rail_Tunnel_Cell(Map[c])) {
					return(true);
				}
			}
		}
		return(false);
	}

	bool Footprint_Overlaps_Road(Cell const & top_left, int w, int h)
	{
		for (int dy = 0; dy < h; dy++) {
			for (int dx = 0; dx < w; dx++) {
				Cell const c(top_left.X + dx, top_left.Y + dy);
				if (Map.In_Radar(c) && Map[c].Land_Type() == LAND_ROAD) {
					return(true);
				}
			}
		}
		return(false);
	}

	int Count_Clear_Buildable_Around(Cell const & center, Cell const & yard_tl, int yard_w, int yard_h, int base_h, bool avoid_road)
	{
		int const radius = AIBase::EXPAND_BUILDABLE_RADIUS;
		int clear_cells = 0;
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				Cell const c(center.X + dx, center.Y + dy);
				if (c.X >= yard_tl.X && c.X < yard_tl.X + yard_w && c.Y >= yard_tl.Y && c.Y < yard_tl.Y + yard_h) {
					continue;
				}
				if (!Map.In_Local_Radar(c)) {
					continue;
				}
				CellClass const & cell = Map[c];
				if (cell.Ramp != 0 || std::abs(cell.Height - base_h) >= 3) {
					continue;
				}
				if (cell.Cell_Building() != NULL || cell.Cell_Solid_Terrain() != NULL || cell.Overlay != OVERLAY_NONE) {
					continue;
				}
				if (cell.IsUnderBridge || cell.Is_Bridge_Here() || !cell.Can_Build_Here()) {
					continue;
				}
				LandType const land = cell.Land_Type();
				if (land == LAND_ROCK || land == LAND_WATER || land == LAND_ICE
					|| land == LAND_RAILROAD || land == LAND_TUNNEL || land == LAND_TIBERIUM) {
					continue;
				}
				if (avoid_road && land == LAND_ROAD) {
					continue;
				}
				clear_cells++;
			}
		}
		return(clear_cells);
	}

	bool Is_Deploy_Cell_Safe_And_Legal(
		HouseClass const * house,
		UnitClass * live_mcv,
		UnitTypeClass const * mcv_type,
		Cell const & unit_cell,
		int required_zone,
		bool avoid_tiberium,
		bool remote_expansion,
		bool avoid_road_rail = false)
	{
		if (mcv_type == NULL || mcv_type->DeploysInto == NULL || !Map.In_Local_Radar(unit_cell)) {
			return(false);
		}
		if (required_zone >= 0 && Map.Get_Cell_Zone(unit_cell, MZONE_NORMAL) != required_zone) {
			return(false);
		}
		if (remote_expansion) {
			int const slot = Slot_Of(house);
			int const sec = AIVision::Sector_At(unit_cell.X, unit_cell.Y);
			if (slot < 0 || sec < 0 || AIVision::Sector_Seen(slot, sec) < 0) {
				return(false);
			}
			if (!Is_Safe_From_Known_Enemies(house, unit_cell)) {
				return(false);
			}
		}
		if (!Deploy_Legal_At(live_mcv, mcv_type, unit_cell)) {
			return(false);
		}
		BuildingTypeClass const * yard_type = mcv_type->DeploysInto;
		Cell const top_left = yard_type->Is_Mobile_Deployer() ? unit_cell : Adjacent_Cell(unit_cell, FACING_NW);
		int const w = yard_type->Width();
		int const h = yard_type->Height(false);
		int const base_h = Map[top_left].Height;
		for (int dy = 0; dy < h; dy++) {
			for (int dx = 0; dx < w; dx++) {
				Cell const c(top_left.X + dx, top_left.Y + dy);
				if (!Map.In_Local_Radar(c) || Map[c].Ramp != 0 || Map[c].Height != base_h) {
					return(false);
				}
				LandType const land = Map[c].Land_Type();
				if (avoid_tiberium && land == LAND_TIBERIUM) {
					return(false);
				}
				if (avoid_road_rail && land == LAND_ROAD) {
					return(false);
				}
			}
		}
		if (remote_expansion) {
			if (avoid_road_rail && Footprint_Near_Rail_Or_Tunnel(top_left, w, h)) {
				return(false);
			}
			bool const urban_road_avoid = avoid_road_rail && Is_Urban_Corridor_Map();
			if (Count_Clear_Buildable_Around(unit_cell, top_left, w, h, base_h, urban_road_avoid) < AIBase::EXPAND_MIN_BUILDABLE_CELLS) {
				return(false);
			}
		}
		int danger = 0;
		if (AIKnowControl::Danger(house, unit_cell, danger) && danger > 0) {
			return(false);
		}
		return(true);
	}

	Cell Find_Deploy_Spot(
		HouseClass const * house,
		UnitClass * live_mcv,
		UnitTypeClass const * mcv_type,
		Cell const & near_cell,
		int required_zone,
		int min_radius,
		int max_radius,
		bool remote_expansion)
	{
		if (!Map.In_Radar(near_cell)) {
			return(CELL_NONE);
		}
		int const passes = remote_expansion ? 3 : 2;
		for (int pass = 0; pass < passes; pass++) {
			bool const avoid_tib = remote_expansion ? (pass < 2) : (pass == 0);
			bool const avoid_road_rail = (remote_expansion && pass == 0);
			for (int r = std::max(0, min_radius); r <= max_radius; r++) {
				for (int dy = -r; dy <= r; dy++) {
					for (int dx = -r; dx <= r; dx++) {
						if (std::max(std::abs(dx), std::abs(dy)) != r) {
							continue;
						}
						Cell const cand(near_cell.X + dx, near_cell.Y + dy);
						if (Is_Deploy_Cell_Safe_And_Legal(house, live_mcv, mcv_type, cand, required_zone, avoid_tib, remote_expansion, avoid_road_rail)) {
							return(cand);
						}
					}
				}
			}
		}
		return(CELL_NONE);
	}

	// -------------------------------------------------------------------------
	// 3. Yard rebuild & clean all-out
	// -------------------------------------------------------------------------

	void Drive_And_Deploy_MCV(
		HouseClass * house,
		UnitClass * mcv,
		int & target_x,
		int & target_y,
		int zone,
		bool remote_expansion)
	{
		if (mcv == NULL || mcv->In_Radio_Contact() || mcv->IsDeploying) {
			return;
		}
		Cell const now = mcv->PositionCell;
		Cell dest(target_x, target_y);
		if (target_x < 0 || target_y < 0 || !Map.In_Radar(dest)) {
			dest = Find_Deploy_Spot(house, mcv, mcv->Class, now, zone, 0, DEPLOY_SCAN_RADIUS, remote_expansion);
			if (dest != CELL_NONE) {
				target_x = dest.X;
				target_y = dest.Y;
			}
		}

		int const dist = (dest != CELL_NONE) ? AIBase::Tile_Distance(now.X, now.Y, dest.X, dest.Y) : 0;
		if (dist <= 2) {
			bool const reached_dest = (dest == CELL_NONE || now == dest);
			bool const can_early_deploy = reached_dest
				? Deploy_Legal_At(mcv, mcv->Class, now)
				: Is_Deploy_Cell_Safe_And_Legal(house, mcv, mcv->Class, now, zone, true, remote_expansion, remote_expansion);
			if (can_early_deploy) {
				mcv->Assign_Destination(NULL);
				if (mcv->Locomotion->Is_Moving()) {
					mcv->Stop_Driver();
				}
				if (!mcv->Locomotion->Is_Moving()) {
					mcv->Assign_Mission(MISSION_UNLOAD);
					mcv->Commence();
				}
				return;
			}
			// If we haven't reached the vetted destination yet and it is still legal, drive the last 1-2 cells onto it
			// rather than deploying early onto a Tokyo road/rail edge.
			if (!reached_dest && Deploy_Legal_At(mcv, mcv->Class, dest)) {
				if (mcv->Get_Mission() != MISSION_MOVE || mcv->NavCom != &Map[dest]) {
					mcv->Assign_Mission(MISSION_MOVE);
					mcv->Assign_Destination(&Map[dest]);
					mcv->ArchiveTarget = &Map[dest];
				}
				return;
			}
			Cell const clear = Find_Deploy_Spot(house, mcv, mcv->Class, dest != CELL_NONE ? dest : now, zone, 0, 8, remote_expansion);
			if (clear != CELL_NONE && clear != now) {
				target_x = clear.X;
				target_y = clear.Y;
				dest = clear;
			} else if (Deploy_Legal_At(mcv, mcv->Class, now)) {
				mcv->Assign_Destination(NULL);
				if (mcv->Locomotion->Is_Moving()) {
					mcv->Stop_Driver();
				}
				if (!mcv->Locomotion->Is_Moving()) {
					mcv->Assign_Mission(MISSION_UNLOAD);
					mcv->Commence();
				}
				return;
			}
		}

		if (dest != CELL_NONE && (mcv->Get_Mission() != MISSION_MOVE || mcv->NavCom != &Map[dest])) {
			mcv->Assign_Mission(MISSION_MOVE);
			mcv->Assign_Destination(&Map[dest]);
			mcv->ArchiveTarget = &Map[dest];
		}
	}

	void Step_Yard_Rebuild(HouseClass * house, HouseState & state)
	{
		if (Horde::Is_Active()) {
			return;
		}
		int const yards = Count_Active_ConYards(house);
		bool const mcv_out = Has_MCV_Alive_Or_Building(house);

		if (yards > 0 || mcv_out) {
			if (state.Record.YardHadAny == 0) {
				Edit(state).YardHadAny = 1;
			}
		}

		// Manage an in-flight rebuild MCV.
		if (state.Record.YardMcvState == AIBase::MCV_MOVING) {
			if (yards > 0) {
				BuildingClass * rebuilt = NULL;
				Count_Active_ConYards(house, &rebuilt);
				Cell const at = rebuilt != NULL ? rebuilt->PositionCell : Cell(state.Record.YardDeployX, state.Record.YardDeployY);
				AIBase::Record & rec = Edit(state);
				rec.YardMcvState = AIBase::MCV_NONE;
				rec.YardMcvId = -1;
				rec.YardMcvType = -1;
				AI_Log(house, "BASE_YARDREBUILD step=deploy at=%d,%d rebuilds=%d", at.X, at.Y, rec.YardRebuilds);
				return;
			}
			UnitClass * mcv = Find_Unit_By_ID(state.Record.YardMcvId);
			if (mcv == NULL || mcv->House != house || mcv->Strength <= 0) {
				AIBase::Record & rec = Edit(state);
				rec.YardMcvState = AIBase::MCV_NONE;
				rec.YardMcvId = -1;
				rec.YardMcvType = -1;
				AI_Log(house, "BASE_YARDREBUILD step=lost rebuilds=%d", rec.YardRebuilds);
			} else {
				int tx = state.Record.YardDeployX;
				int ty = state.Record.YardDeployY;
				Drive_And_Deploy_MCV(house, mcv, tx, ty, -1, false);
				if (tx != state.Record.YardDeployX || ty != state.Record.YardDeployY) {
					AIBase::Record & rec = Edit(state);
					rec.YardDeployX = tx;
					rec.YardDeployY = ty;
				}
				return;
			}
		}

		// Keep BuildUnit reserved for the ordered replacement MCV so harvesters/counters cannot hijack the queue;
		// cancel the stale order only if the War Factory was destroyed before starting the MCV.
		if (state.Record.YardMcvState == AIBase::MCV_ORDERED && !mcv_out) {
			if (Side_MCV_Buildable(house) == NULL) {
				AIBase::Record & rec = Edit(state);
				rec.YardMcvState = AIBase::MCV_NONE;
				rec.YardMcvType = -1;
			} else if (state.Record.YardMcvType >= 0 && house->BuildUnit != UNIT_NONE && house->BuildUnit != state.Record.YardMcvType) {
				house->BuildUnit = (UnitType)state.Record.YardMcvType;
			}
		}

		UnitTypeClass const * mcv_type = Side_MCV_Buildable(house);
		bool const can_build_mcv = (mcv_type != NULL);
		int const mcv_cost = (mcv_type != NULL) ? mcv_type->Cost_Of(house) : 2500;
		bool const can_fund_mcv = house->Available_Money() >= mcv_cost / 2 || house->Can_Make_Money();
		bool const viable_prod = Has_Viable_Combat_Production(house);

		AIBase::YardAction const action = AIBase::Decide_Yard_Action(
			state.Record, Rule->Base, yards > 0, mcv_out, can_build_mcv, can_fund_mcv, viable_prod);

		if (action == AIBase::YardAction::ORDER_MCV && mcv_type != NULL) {
			Cell anchor = house->Base.PlacementCenter;
			if (anchor == Cell(0, 0) && house->Center != COORD_NONE) {
				anchor = house->Center.As_Cell();
			}
			BuildingClass const * wf = mcv_type->Who_Can_Build_Me(true, true, true, house);
			int const wf_zone = (wf != NULL) ? Map.Get_Cell_Zone(wf->PositionCell, MZONE_NORMAL) : -1;
			if (anchor == Cell(0, 0) && wf != NULL) {
				anchor = wf->PositionCell;
			}
			Cell deploy = Find_Deploy_Spot(house, NULL, mcv_type, anchor, wf_zone, 2, DEPLOY_SCAN_RADIUS + 4, false);
			if (deploy == CELL_NONE && wf != NULL) {
				deploy = Find_Deploy_Spot(house, NULL, mcv_type, wf->PositionCell, wf_zone, 3, DEPLOY_SCAN_RADIUS + 6, false);
			}
			if (deploy != CELL_NONE) {
				// Reserve BuildUnit for the replacement MCV immediately so AI_Unit / Factory_AI starts it next.
				house->BuildUnit = mcv_type->HeapID;
				AIBase::Record & rec = Edit(state);
				rec.YardRebuilds++;
				rec.YardMcvState = AIBase::MCV_ORDERED;
				rec.YardMcvType = mcv_type->HeapID;
				rec.YardDeployX = deploy.X;
				rec.YardDeployY = deploy.Y;
				AI_Log(house, "BASE_YARDREBUILD step=order mcv=%s deploy=%d,%d credits=%d rebuilds=%d",
					mcv_type->Name(), deploy.X, deploy.Y, house->Available_Money(), rec.YardRebuilds);
				AIChatterControl::Notify(house, AIChatter::EV_REBUILD_YARD);
			}
		} else if (action == AIBase::YardAction::ALL_OUT) {
			if (GameModes::Is_Hill_Active() && !GameModes::Hill_Decided() && Has_Living_Hill_Holder(house)) {
				return;
			}
			AIBase::Record & rec = Edit(state);
			rec.AllOutDone = 1;
			AIChatterControl::Notify(house, AIChatter::EV_REBUILD_YARD);
			Release_Held_Unit(house, Find_Unit_By_ID(rec.YardMcvId));
			Release_Held_Unit(house, Find_Unit_By_ID(rec.ExpandMcvId));
			for (int i = 0; i < AIBase::MAX_ESCORTS; i++) {
				Release_Held_Unit(house, Find_Unit_By_ID(rec.EscortIds[i]));
				rec.EscortIds[i] = -1;
			}
			house->State = STATE_ENDGAME;
			house->Fire_Sale();
			house->All_To_Hunt();
			AI_Log(house, "BASE_ALLOUT rebuilds=%d units=%d infantry=%d buildings=%d credits=%d",
				rec.YardRebuilds, house->CurUnits, house->CurInfantry, house->CurBuildings, house->Available_Money());
		}
	}

	// -------------------------------------------------------------------------
	// Seen-only Tiberium field scanner (shared by harvesters, creep, second_base)
	// -------------------------------------------------------------------------

	bool Is_Safe_From_Known_Enemies(HouseClass const * house, Cell const & cell)
	{
		int danger = 0;
		if (AIKnowControl::Danger(house, cell, danger) && danger > 0) {
			return(false);
		}
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass const * b = Buildings[i];
			if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->House == NULL) {
				continue;
			}
			if (b->House == house || house->Is_Ally(b->House) || b->House->Class->IsMultiplayPassive) {
				continue;
			}
			if (!AIVision::Is_Known(b, house)) {
				continue;
			}
			Cell const bc = b->PositionCell;
			if (AIBase::Tile_Distance(cell.X, cell.Y, bc.X, bc.Y) <= ENEMY_SAFE_CELLS) {
				return(false);
			}
		}
		return(true);
	}

	int Home_Ground_Zone(HouseClass const * house, HouseState const & state)
	{
		if (state.Record.HomeX >= 0 && state.Record.HomeY >= 0) {
			Cell const hc(state.Record.HomeX, state.Record.HomeY);
			if (Map.In_Radar(hc)) {
				int const z = Map.Get_Cell_Zone(hc, MZONE_NORMAL);
				if (z >= 0) {
					return(z);
				}
			}
		}
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass const * b = Buildings[i];
			if (Is_Active_Standing_Building(b, house) && (b->Class->IsConstructionYard || b->Class->IsRefinery || b->Class->IsWeaponsFactory)) {
				int const z = Map.Get_Cell_Zone(b->PositionCell, MZONE_NORMAL);
				if (z >= 0) {
					return(z);
				}
			}
		}
		return(-1);
	}

	void Collect_Safe_Tiberium_Patches(
		HouseClass const * house,
		HouseState & state,
		std::vector<AIBase::TibPatch> & out_patches,
		int & out_local_cells)
	{
		out_patches.clear();
		out_local_cells = 0;
		int const slot = Slot_Of(house);
		if (slot < 0) {
			return;
		}
		Ensure_Home_Anchor(house, state);
		int const home_zone = Home_Ground_Zone(house, state);
		int const hx = state.Record.HomeX;
		int const hy = state.Record.HomeY;
		int const local_r = std::max(1, Rule->Base.CreepLocalCells);

		int const sec_size = std::max(1, AIVision::Sector_Size());
		int const min_x = Map.LocalRect.X;
		int const min_y = Map.LocalRect.Y;
		int const max_x = Map.LocalRect.X + Map.LocalRect.Width;
		int const max_y = Map.LocalRect.Y + Map.LocalRect.Height;

		for (int sy0 = (min_y / sec_size) * sec_size; sy0 < max_y; sy0 += sec_size) {
			for (int sx0 = (min_x / sec_size) * sec_size; sx0 < max_x; sx0 += sec_size) {
				int const cx_mid = sx0 + sec_size / 2;
				int const cy_mid = sy0 + sec_size / 2;
				int const sec = AIVision::Sector_At(cx_mid, cy_mid);
				if (sec < 0 || AIVision::Sector_Seen(slot, sec) < 0) {
					continue;
				}
				if (!Is_Safe_From_Known_Enemies(house, Cell(cx_mid, cy_mid))) {
					continue;
				}

				int count = 0;
				int sum_x = 0;
				int sum_y = 0;
				int const y_end = std::min(max_y, sy0 + sec_size);
				int const x_end = std::min(max_x, sx0 + sec_size);
				for (int y = std::max(min_y, sy0); y < y_end; y++) {
					for (int x = std::max(min_x, sx0); x < x_end; x++) {
						Cell const c(x, y);
						if (!Map.In_Local_Radar(c) || Map[c].Land_Type() != LAND_TIBERIUM) {
							continue;
						}
						if (home_zone >= 0 && Map.Get_Cell_Zone(c, MZONE_NORMAL) != home_zone) {
							continue;
						}
						count++;
						sum_x += x;
						sum_y += y;
						if (hx >= 0 && hy >= 0 && AIBase::Tile_Distance(hx, hy, x, y) <= local_r) {
							out_local_cells++;
						}
					}
				}
				if (count > 0) {
					AIBase::TibPatch patch;
					patch.CenterX = sum_x / count;
					patch.CenterY = sum_y / count;
					patch.Cells = count;
					out_patches.push_back(patch);
				}
			}
		}
	}

	void Refresh_Safe_Tiberium_Fields(HouseClass const * house, HouseState & state)
	{
		std::vector<AIBase::TibPatch> patches;
		int local_cells = 0;
		Collect_Safe_Tiberium_Patches(house, state, patches, local_cells);

		int const sec_size = std::max(1, AIVision::Sector_Size());
		int const hx = state.Record.HomeX;
		int const hy = state.Record.HomeY;

		// Merge neighbouring sector patches within sec_size + 1 cells so a field split across sector borders counts whole.
		std::vector<AIBase::TibPatch> merged = patches;
		for (size_t i = 0; i < merged.size(); i++) {
			int total = patches[i].Cells;
			for (size_t j = 0; j < patches.size(); j++) {
				if (i == j) {
					continue;
				}
				if (AIBase::Tile_Distance(
						patches[i].CenterX, patches[i].CenterY,
						patches[j].CenterX, patches[j].CenterY) <= sec_size + 1) {
					total += patches[j].Cells;
				}
			}
			merged[i].Cells = total;
		}

		AIBase::FieldAnalysis const analysis = AIBase::Classify_Tiberium_Patches(
			Rule->Base, hx, hy, local_cells, merged.data(), (int)merged.size());

		AIBase::Record & rec = Edit(state);
		rec.FieldScanFrame = Frame;
		rec.LocalTibCells = analysis.LocalCells;
		rec.CreepX = analysis.CreepX;
		rec.CreepY = analysis.CreepY;
		rec.ExpandFieldX = analysis.ExpandX;
		rec.ExpandFieldY = analysis.ExpandY;

		if (AIBase::Should_Creep_Toward_Field(rec, Rule->Base)) {
			int const creep_key = (rec.CreepX << 12) ^ rec.CreepY;
			if (AI_Log_Changed(house, CH_CREEP, creep_key)) {
				AI_Log(house, "BASE_CREEP step=target field=%d,%d local_tib=%d",
					rec.CreepX, rec.CreepY, rec.LocalTibCells);
			}
		}
	}

	// -------------------------------------------------------------------------
	// 5b. Paving against subterranean units
	// -------------------------------------------------------------------------

	BuildingTypeClass * Find_Paver_Type(HouseClass const * house)
	{
		int const side = (house->ActLike != HOUSE_NONE) ? (int)house->ActLike : HouseTypes.ID(house->Class);
		int const ownable = 1 << side;
		for (int i = 0; i < BuildingTypes.Count(); i++) {
			BuildingTypeClass * cand = BuildingTypes[i];
			if (cand == NULL || cand->ToTile == NULL || PavePlan::Is_Remove_Type(cand)) {
				continue;
			}
			if ((cand->Ownable & ownable) != 0) {
				return(cand);
			}
		}
		return(NULL);
	}

	void Detect_Seen_Subterranean_Enemies(HouseClass * house, HouseState & state)
	{
		if (state.Record.SubThreat > 0) {
			return;
		}
		for (int i = 0; i < Units.Count(); i++) {
			UnitClass const * u = Units[i];
			if (u == NULL || u->Class == NULL || !u->Class->IsSubterranean) {
				continue;
			}
			if (u->House == NULL || u->House == house || house->Is_Ally(u->House)) {
				continue;
			}
			if (Is_Enemy_Seen_Now(house, u) || AIKnowControl::Fired_Known(u, house)) {
				AIBase::Record & rec = Edit(state);
				rec.SubThreat = 1;
				AI_Log(house, "BASE_PAVE step=sub_seen unit=%s id=%d", u->Class->Name(), u->ID);
				return;
			}
		}
	}

	void Step_Pave(HouseClass * house, HouseState & state)
	{
		Detect_Seen_Subterranean_Enemies(house, state);

		if (Count_Active_ConYards(house) <= 0) {
			return;
		}
		BuildingTypeClass * paver = Find_Paver_Type(house);
		if (paver == NULL || paver->ToTile == NULL) {
			return;
		}
		if (paver->Level > house->Control.TechLevel || !house->Prerequisites_Met(paver)) {
			return;
		}

		bool const tile_blocks_burrow = !paver->ToTile->IsAllowBurrowing;
		bool const style_paves = AIPersonality::Of(house).PavesBase;
		if (!AIBase::Should_Pave_Now(state.Record, Rule->Base, Frame, house->Available_Money(), style_paves, tile_blocks_burrow)) {
			return;
		}

		int const radius = std::clamp(Rule->Base.PaveRadius, 1, 4);
		int const batch = std::clamp(Rule->Base.PaveBatch, 1, 16);
		int const raw_cost = paver->Purchase_Cost_Of(house);
		int const cell_cost = raw_cost > 0 ? WallCost::Cell_Price(raw_cost, paver->Cells_Per_Purchase()) : 0;
		int laid = 0;
		int spent = 0;
		Cell first_laid = CELL_NONE;

		// Priority pass 0: Construction Yards; pass 1: War Factories and Barracks.
		for (int prio = 0; prio < 2 && laid < batch; prio++) {
			for (int bi = 0; bi < Buildings.Count() && laid < batch; bi++) {
				BuildingClass const * b = Buildings[bi];
				if (!Is_Active_Standing_Building(b, house)) {
					continue;
				}
				bool const is_yard = b->Class->IsConstructionYard || b->Class->ToBuild == RTTI_BUILDINGTYPE;
				bool const is_fac = b->Class->IsWeaponsFactory || b->Class->ToBuild == RTTI_UNITTYPE || b->Class->ToBuild == RTTI_INFANTRYTYPE;
				if (prio == 0 ? !is_yard : !is_fac) {
					continue;
				}

				Cell const origin = b->PositionCell;
				int const w = b->Class->Width();
				int const h = b->Class->Height(false);
				int const level = Map[origin].Height;

				for (int dy = -radius; dy < h + radius && laid < batch; dy++) {
					for (int dx = -radius; dx < w + radius && laid < batch; dx++) {
						if (dx >= 0 && dx < w && dy >= 0 && dy < h) {
							continue;
						}
						if (house->Available_Money() < cell_cost) {
							break;
						}
						Cell const c(origin.X + dx, origin.Y + dy);
						if (!Map.In_Radar(c) || !Map.In_Local_Radar(c, false)) {
							continue;
						}
						CellClass * cptr = &Map[c];
						if (cptr->Ramp != 0 || cptr->Height != level || cptr->Smudge != SMUDGE_NONE) {
							continue;
						}
						if (cptr->ITType == paver->ToTile->HeapID || !cptr->Can_Burrow_Here()) {
							continue;
						}
						LandType const land = cptr->Land_Type();
						if (land == LAND_ROAD || land == LAND_TIBERIUM || land == LAND_RAILROAD || land == LAND_TUNNEL
							|| cptr->Is_Bridge_Here() || cptr->IsUnderBridge) {
							continue;
						}
						if (!cptr->Is_Clear_To_Build(paver->Speed, paver, house)) {
							continue;
						}
						IsometricTileClass * tile = static_cast<IsometricTileClass *>(paver->ToTile->Create_One_Of(house));
						if (tile != NULL && tile->Unlimbo(Coord(c))) {
							if (cell_cost > 0) {
								house->Spend_Money(cell_cost);
								spent += cell_cost;
							}
							if (laid == 0) {
								first_laid = c;
							}
							laid++;
							for (int ry = -1; ry <= 1; ry++) {
								for (int rx = -1; rx <= 1; rx++) {
									Cell const rc(c.X + rx, c.Y + ry);
									if (Map.In_Radar(rc)) {
										Map[rc].Register_For_Redraw();
									}
								}
							}
						} else if (tile != NULL) {
							delete tile;
						}
					}
				}
			}
		}

		AIBase::Record & rec = Edit(state);
		rec.NextPaveFrame = Frame + std::max(15, Rule->Base.PavePeriod);
		if (laid > 0) {
			rec.PavedCells += laid;
			AI_Log(house, "BASE_PAVE step=lay cells=%d cost=%d total=%d why=%s at=%d,%d",
				laid, spent, rec.PavedCells, style_paves && rec.SubThreat == 0 ? "style" : "sub",
				first_laid.X, first_laid.Y);
		}
	}

	// -------------------------------------------------------------------------
	// 6. Field creep & escorted second base
	// -------------------------------------------------------------------------

	bool Has_Unbuilt_Refinery_Node(HouseClass * house)
	{
		BuildingTypeClass const * ref = house->Get_First_Ownable(Rule->BuildRefinery);
		if (ref == NULL) {
			return(false);
		}
		if (house->BuildStructure == ref->HeapID) {
			return(true);
		}
		int const next_idx = house->Base.Next_Buildable_Index();
		if (next_idx < 0) {
			return(false);
		}
		for (int i = next_idx; i < house->Base.Nodes.Count(); i++) {
			if (!house->Base.Is_Built(i) && house->Base.Nodes[i].Type == ref->HeapID) {
				return(true);
			}
		}
		return(false);
	}

	void Queue_Expansion_Structures(HouseClass * house)
	{
		BuildingTypeClass const * ref = house->Get_First_Ownable(Rule->BuildRefinery);
		bool const is_gdi = (house->Class != NULL && (house->ActLike == HOUSE_GOOD || stricmp(house->Class->IniName, "GDI") == 0) && Rule->WallTower != NULL);
		int const next_idx = house->Base.Next_Buildable_Index();
		if (ref != NULL) {
			if (next_idx >= 0) {
				house->Base.Nodes.Insert_After(next_idx - 1, BaseNodeClass((StructType)-1, Cell(0, 0)));
				if (is_gdi) {
					house->Base.Nodes.Insert_After(next_idx - 1, BaseNodeClass(Rule->WallTower->HeapID, Cell(0, 0)));
				}
				house->Base.Nodes.Insert_After(next_idx - 1, BaseNodeClass(ref->HeapID, Cell(0, 0)));
			} else {
				house->Base.Nodes.Add(BaseNodeClass(ref->HeapID, Cell(0, 0)));
				if (is_gdi) {
					house->Base.Nodes.Add(BaseNodeClass(Rule->WallTower->HeapID, Cell(0, 0)));
				}
				house->Base.Nodes.Add(BaseNodeClass((StructType)-1, Cell(0, 0)));
			}
		}
	}

	int Assign_Expansion_Escorts(HouseClass * house, UnitClass const * mcv, int (&escort_ids)[AIBase::MAX_ESCORTS])
	{
		for (int i = 0; i < AIBase::MAX_ESCORTS; i++) {
			escort_ids[i] = -1;
		}
		int const min_esc = std::clamp(Rule->Base.SecondBaseEscortsMin, 0, AIBase::MAX_ESCORTS);
		int const max_esc = std::clamp(Rule->Base.SecondBaseEscortsMax, min_esc, AIBase::MAX_ESCORTS);
		if (max_esc <= 0) {
			return(0);
		}

		Cell const mcv_cell = mcv->PositionCell;
		struct Candidate
		{
			UnitClass * Unit;
			int Dist;
		};
		std::vector<Candidate> candidates;
		for (int i = 0; i < Units.Count(); i++) {
			UnitClass * u = Units[i];
			if (u == NULL || u == mcv || !u->IsActive || u->IsInLimbo || u->Strength <= 0 || u->House != house) {
				continue;
			}
			if (u->Team != NULL || !u->IsTeamRecruitable || !u->IsAutocreateRecruitable || !u->Is_Recruitable(house)
				|| u->IsHoldingHill || u->IsALoaner || u->In_Radio_Contact() || SuperClass::Is_Support_Loaner(u)) {
				continue;
			}
			if (!u->Is_Weapon_Equipped() || u->Class->IsToHarvest || u->Class->IsToVeinHarvest || Rule->Is_Base_Unit(u->Class)) {
				continue;
			}
			candidates.push_back(Candidate{ u, AIBase::Tile_Distance(mcv_cell.X, mcv_cell.Y, u->PositionCell.X, u->PositionCell.Y) });
		}

		std::sort(candidates.begin(), candidates.end(), [](Candidate const & a, Candidate const & b) {
			if (a.Dist != b.Dist) {
				return(a.Dist < b.Dist);
			}
			return(a.Unit->ID < b.Unit->ID);
		});

		int picked = 0;
		for (size_t i = 0; i < candidates.size() && picked < max_esc; i++) {
			UnitClass * esc = candidates[i].Unit;
			esc->IsTeamRecruitable = false;
			esc->IsAutocreateRecruitable = false;
			escort_ids[picked++] = esc->ID;
		}
		return(picked);
	}

	void Update_Expansion_Escorts(UnitClass const * mcv, int const (&escort_ids)[AIBase::MAX_ESCORTS], Cell const & dest)
	{
		// Keep escort guard offsets at radius >= 3 so escorts never stand inside the 3x3 Construction Yard foundation.
		static int const dx_off[AIBase::MAX_ESCORTS] = { 3, -3, 0, 0 };
		static int const dy_off[AIBase::MAX_ESCORTS] = { 0, 0, 3, -3 };
		bool const near_deploy = (mcv == NULL || mcv->IsInLimbo || (Map.In_Radar(dest) && AIBase::Tile_Distance(mcv->PositionCell.X, mcv->PositionCell.Y, dest.X, dest.Y) <= 4));
		Cell const anchor = near_deploy ? dest : mcv->PositionCell;
		if (!Map.In_Radar(anchor)) {
			return;
		}
		for (int i = 0; i < AIBase::MAX_ESCORTS; i++) {
			UnitClass * esc = Find_Unit_By_ID(escort_ids[i]);
			if (esc == NULL || esc->IsInLimbo || esc->Strength <= 0 || esc->In_Radio_Contact()) {
				continue;
			}
			if (esc->TarCom != NULL && esc->In_Range(esc->TarCom)) {
				continue;
			}
			Cell guard_cell(anchor.X + dx_off[i], anchor.Y + dy_off[i]);
			if (!Map.In_Local_Radar(guard_cell)) {
				guard_cell = anchor;
			}
			bool const blocks_pad = near_deploy && Map.In_Radar(dest)
				&& AIBase::Tile_Distance(esc->PositionCell.X, esc->PositionCell.Y, dest.X, dest.Y) <= 2;
			if (blocks_pad || AIBase::Tile_Distance(esc->PositionCell.X, esc->PositionCell.Y, guard_cell.X, guard_cell.Y) > 2) {
				esc->Assign_Mission(MISSION_GUARD_AREA);
				esc->ArchiveTarget = &Map[guard_cell];
				esc->Assign_Destination(&Map[guard_cell]);
			}
		}
	}

	void Release_Expansion_Escorts(HouseClass const * house, HouseState & state, Cell const & post)
	{
		AIBase::Record & rec = Edit(state);
		for (int i = 0; i < AIBase::MAX_ESCORTS; i++) {
			UnitClass * esc = Find_Unit_By_ID(rec.EscortIds[i]);
			if (esc != NULL && esc->House == house && esc->Strength > 0) {
				Release_Held_Unit(house, esc);
				if (!esc->IsHoldingHill && Map.In_Radar(post)) {
					esc->Assign_Mission(MISSION_GUARD_AREA);
					esc->ArchiveTarget = &Map[post];
				}
			}
			rec.EscortIds[i] = -1;
		}
	}

	BuildingClass * Find_Expansion_ConYard_Near(HouseClass const * house, Cell const & near_cell)
	{
		for (int i = 0; i < Buildings.Count(); i++) {
			BuildingClass * b = Buildings[i];
			if (Is_Active_Standing_Building(b, house) && b->Class->IsConstructionYard) {
				if (AIBase::Tile_Distance(b->PositionCell.X, b->PositionCell.Y, near_cell.X, near_cell.Y) <= 10) {
					return(b);
				}
			}
		}
		return(NULL);
	}

	void Step_Fields_And_Expand(HouseClass * house, HouseState & state)
	{
		if (Horde::Is_Active()) {
			return;
		}
		int const slot = Slot_Of(house);
		if (slot < 0) {
			return;
		}

		if (state.Record.FieldScanFrame < 0 || Frame - state.Record.FieldScanFrame >= FIELD_PERIOD) {
			Refresh_Safe_Tiberium_Fields(house, state);
		}

		// Queue one creep refinery + defence if local Tiberium thinned out and no unbuilt refinery remains in plan.
		if (AIBase::Should_Creep_Toward_Field(state.Record, Rule->Base)
			&& state.Record.CreepRefQueued == 0
			&& Count_Active_ConYards(house) > 0
			&& house->Available_Money() >= 2000
			&& !Has_Unbuilt_Refinery_Node(house)) {
			BuildingTypeClass const * ref = house->Get_First_Ownable(Rule->BuildRefinery);
			if (ref != NULL) {
				Queue_Expansion_Structures(house);
				Edit(state).CreepRefQueued = 1;
				AI_Log(house, "BASE_CREEP step=queue_ref field=%d,%d credits=%d",
					state.Record.CreepX, state.Record.CreepY, house->Available_Money());
			}
		}

		// Manage an in-flight expansion MCV & escorts.
		if (state.Record.ExpandState == AIBase::MCV_MOVING) {
			Cell const target(state.Record.ExpandDeployX, state.Record.ExpandDeployY);
			BuildingClass * new_yard = Find_Expansion_ConYard_Near(house, target);
			UnitClass * mcv = Find_Unit_By_ID(state.Record.ExpandMcvId);

			if (mcv == NULL && new_yard != NULL) {
				Cell const yc = new_yard->PositionCell;
				Release_Expansion_Escorts(house, state, yc);
				AIBase::Record & rec = Edit(state);
				rec.ExpandState = AIBase::MCV_DEPLOYED;
				rec.ExpandMcvId = -1;
				rec.ExpandMcvType = -1;
				rec.ExpandCenterX = yc.X;
				rec.ExpandCenterY = yc.Y;
				rec.ExpandBuildLeft = 2;
				Queue_Expansion_Structures(house);
				AI_Log(house, "BASE_EXPAND step=deploy at=%d,%d field=%d,%d",
					yc.X, yc.Y, rec.ExpandFieldX, rec.ExpandFieldY);
				return;
			}
			if (mcv == NULL || mcv->House != house || mcv->Strength <= 0) {
				Release_Expansion_Escorts(house, state, Cell(state.Record.HomeX, state.Record.HomeY));
				AIBase::Record & rec = Edit(state);
				rec.ExpandState = AIBase::MCV_NONE;
				rec.ExpandMcvId = -1;
				rec.ExpandMcvType = -1;
				AI_Log(house, "BASE_EXPAND step=lost");
				return;
			}

			int const home_zone = Home_Ground_Zone(house, state);
			int tx = state.Record.ExpandDeployX;
			int ty = state.Record.ExpandDeployY;
			Drive_And_Deploy_MCV(house, mcv, tx, ty, home_zone, true);
			Update_Expansion_Escorts(mcv, state.Record.EscortIds, Cell(tx, ty));
			if (tx != state.Record.ExpandDeployX || ty != state.Record.ExpandDeployY) {
				AIBase::Record & rec = Edit(state);
				rec.ExpandDeployX = tx;
				rec.ExpandDeployY = ty;
			}
			return;
		}

		if (state.Record.ExpandState == AIBase::MCV_ORDERED && Side_MCV_Buildable(house) == NULL && !Has_MCV_Alive_Or_Building(house)) {
			AIBase::Record & rec = Edit(state);
			rec.ExpandState = AIBase::MCV_NONE;
			rec.ExpandMcvType = -1;
		}

		bool const under_attack = (house->State == STATE_ATTACKED || (house->LATime > 0 && Frame - house->LATime < TICKS_PER_MINUTE));
		UnitTypeClass const * mcv_type = Side_MCV_Buildable(house);
		if (!AIBase::Should_Order_Second_Base(
				state.Record,
				Rule->Base,
				AIPersonality::Level_Of(house),
				house->Available_Money(),
				under_attack,
				Count_Active_ConYards(house) > 0,
				Has_MCV_Alive_Or_Building(house),
				mcv_type != NULL,
				(int)Frame)) {
			return;
		}

		int const home_zone = Home_Ground_Zone(house, state);
		Cell const field_cell(state.Record.ExpandFieldX, state.Record.ExpandFieldY);
		Cell const deploy = Find_Deploy_Spot(house, NULL, mcv_type, field_cell, home_zone, 4, DEPLOY_SCAN_RADIUS, true);
		if (deploy == CELL_NONE) {
			return;
		}

		house->BuildUnit = mcv_type->HeapID;
		AIBase::Record & rec = Edit(state);
		rec.SecondBases++;
		rec.ExpandState = AIBase::MCV_ORDERED;
		rec.ExpandMcvType = mcv_type->HeapID;
		rec.ExpandDeployX = deploy.X;
		rec.ExpandDeployY = deploy.Y;
		AI_Log(house, "BASE_EXPAND step=order mcv=%s field=%d,%d deploy=%d,%d credits=%d",
			mcv_type->Name(), rec.ExpandFieldX, rec.ExpandFieldY, deploy.X, deploy.Y, house->Available_Money());
	}

	AIBase::ExitKind Exit_Kind_Of(BuildingTypeClass const * type)
	{
		if (type == NULL) {
			return(AIBase::ExitKind::NONE);
		}
		if (type->IsWeaponsFactory || type->ToBuild == RTTI_UNITTYPE) {
			return(AIBase::ExitKind::WEAPONS_FACTORY);
		}
		if (type->IsGDIBarracks) {
			return(AIBase::ExitKind::GDI_BARRACKS);
		}
		if (type->IsNODBarracks) {
			return(AIBase::ExitKind::NOD_BARRACKS);
		}
		if (type->ToBuild == RTTI_INFANTRYTYPE) {
			return(AIBase::ExitKind::GENERIC_BARRACKS);
		}
		if (type->IsRefinery || type->IsWeeder) {
			return(AIBase::ExitKind::REFINERY);
		}
		return(AIBase::ExitKind::NONE);
	}
}


bool AIBaseControl::Runs(HouseClass const * house)
{
	if (house == NULL || Slot_Of(house) < 0 || !Rule->Base.Enabled || !AIFix::Active()) {
		return(false);
	}
	if (house->AISeat != AISeat::NEW || house->Is_Human_Player() || house->IsObserver || house->Class->IsMultiplayPassive) {
		return(false);
	}
	if (Session.Type == GAME_NORMAL || Horde::Is_Horde(house) || Horde::Is_Active()) {
		return(false);
	}
	if (GameModes::Is_Arena_Active() || GameModes::Is_Drop_Active() || GameModes::Active().SoleSurvivor) {
		return(false);
	}
	return(true);
}


bool AIBaseControl::Bound_By_Storage(HouseClass const * house)
{
	return(Runs(house) || (Rule->Base.Enabled && AIFix::Horde_Defender(house)));
}


void AIBaseControl::House_AI(HouseClass * house)
{
	if (!Runs(house)) {
		// Horde Defence: the stock base plan (HouseClass::AI_Building) builds there; only the silos are added to it.
		if (Bound_By_Storage(house) && !house->IsDefeated && (Frame + (int)house->HeapID) % BASE_TICK == 0) {
			Step_Silo(house);
		}
		return;
	}
	if (house->IsDefeated) {
		return;
	}
	HouseState * state = State_Of(house);
	if (state == NULL) {
		return;
	}
	int const slot = Slot_Of(house);

	if ((Frame + slot) % ENG_TICK == 0) {
		Step_Engineer_Sell(house, *state);
	}
	if ((Frame + slot) % BASE_TICK == 0) {
		Ensure_Home_Anchor(house, *state);
		Step_Low_Power(house, *state);
		Step_Silo(house);
		Step_Yard_Rebuild(house, *state);
		Step_Pave(house, *state);
		Step_Fields_And_Expand(house, *state);
	}
}


bool AIBaseControl::Unit_Request(HouseClass * house, int & unit_type)
{
	if (!Runs(house)) {
		return(false);
	}
	HouseState const * state = State_Of(house);
	if (state == NULL) {
		return(false);
	}

	auto can_start_now = [&](int wanted_id) -> bool {
		if (wanted_id < 0 || wanted_id >= UnitTypes.Count()) {
			return(false);
		}
		UnitTypeClass const * ut = UnitTypes[wanted_id];
		if (ut == NULL || house->Can_Build(ut, false, false) <= 0 || ut->Who_Can_Build_Me(true, true, true, house) == NULL) {
			return(false);
		}
		if (Has_MCV_Alive_Or_Building(house)) {
			return(false);
		}
		return(house->Available_Money() > 10 || house->Can_Make_Money());
	};

	if (state->Record.YardMcvState == AIBase::MCV_ORDERED && can_start_now(state->Record.YardMcvType)) {
		unit_type = state->Record.YardMcvType;
		return(true);
	}
	if (state->Record.ExpandState == AIBase::MCV_ORDERED && can_start_now(state->Record.ExpandMcvType)) {
		unit_type = state->Record.ExpandMcvType;
		return(true);
	}
	return(false);
}


bool AIBaseControl::Harvester_Quota(HouseClass * house, int active_refineries, int current_harvesters, int & wanted_harvesters)
{
	if (!Runs(house) || !Rule->Base.HarvestersByDistance) {
		return(false);
	}
	HouseState * state = State_Of(house);
	if (state == NULL) {
		return(false);
	}
	if (active_refineries <= 0) {
		wanted_harvesters = 0;
		return(true);
	}

	std::vector<AIBase::TibPatch> safe_patches;
	int local_cells = 0;
	Collect_Safe_Tiberium_Patches(house, *state, safe_patches, local_cells);

	std::vector<int> distances;
	distances.reserve(active_refineries);
	int min_d = INT32_MAX;
	int max_d = -1;

	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (!Is_Active_Standing_Building(b, house) || !b->Class->IsRefinery) {
			continue;
		}
		Cell const rc = b->Center_Coord().As_Cell();
		int best = -1;
		for (AIBase::TibPatch const & p : safe_patches) {
			int const d = AIBase::Tile_Distance(rc.X, rc.Y, p.CenterX, p.CenterY);
			if (best < 0 || d < best) {
				best = d;
			}
		}
		distances.push_back(best);
		if (best >= 0) {
			min_d = std::min(min_d, best);
			max_d = std::max(max_d, best);
		}
	}

	while ((int)distances.size() < active_refineries) {
		distances.push_back(max_d);
	}

	bool const under_attack = (house->State == STATE_ATTACKED);
	int const wanted = AIBase::Wanted_Harvesters(
		Rule->Base,
		AIPersonality::Level_Of(house),
		distances.data(),
		active_refineries,
		current_harvesters,
		under_attack);

	wanted_harvesters = wanted;
	if (state->Record.LastHarvQuota != wanted) {
		Edit(*state).LastHarvQuota = wanted;
	}
	if (AI_Log_Changed(house, CH_HARV_QUOTA, (active_refineries << 8) | wanted)) {
		AI_Log(house, "BASE_HARVQUOTA refs=%d have=%d want=%d min_dist=%d max_dist=%d",
			active_refineries, current_harvesters, wanted, min_d == INT32_MAX ? -1 : min_d, max_d);
	}
	return(true);
}


void AIBaseControl::Just_Built(HouseClass * house, TechnoClass * product)
{
	if (!Runs(house) || product == NULL) {
		return;
	}
	HouseState * state = State_Of(house);
	if (state == NULL) {
		return;
	}

	if (product->RTTI == RTTI_UNIT) {
		UnitClass * unit = static_cast<UnitClass *>(product);
		if (!Rule->Is_Base_Unit(unit->Class)) {
			return;
		}
		if (state->Record.YardMcvState == AIBase::MCV_ORDERED) {
			unit->IsTeamRecruitable = false;
			unit->IsAutocreateRecruitable = false;
			AIBase::Record & rec = Edit(*state);
			rec.YardMcvState = AIBase::MCV_MOVING;
			rec.YardMcvId = unit->ID;
			AI_Log(house, "BASE_YARDREBUILD step=built id=%d to=%d,%d", unit->ID, rec.YardDeployX, rec.YardDeployY);
			return;
		}
		if (state->Record.ExpandState == AIBase::MCV_ORDERED) {
			unit->IsTeamRecruitable = false;
			unit->IsAutocreateRecruitable = false;
			AIBase::Record & rec = Edit(*state);
			rec.ExpandState = AIBase::MCV_MOVING;
			rec.ExpandMcvId = unit->ID;
			int const escorts = Assign_Expansion_Escorts(house, unit, rec.EscortIds);
			AI_Log(house, "BASE_EXPAND step=march id=%d escorts=%d to=%d,%d",
				unit->ID, escorts, rec.ExpandDeployX, rec.ExpandDeployY);
			return;
		}
	} else if (product->RTTI == RTTI_BUILDING) {
		BuildingClass const * b = static_cast<BuildingClass const *>(product);
		if (!Is_Creep_Or_Expand_Type(b->Class, false)) {
			return;
		}
		Cell const at = b->PositionCell;
		if (state->Record.ExpandBuildLeft > 0 && state->Record.ExpandCenterX >= 0) {
			Edit(*state).ExpandBuildLeft--;
			AI_Log(house, "BASE_EXPAND step=build type=%s at=%d,%d left=%d",
				b->Class->Name(), at.X, at.Y, state->Record.ExpandBuildLeft);
		} else if (AIBase::Should_Creep_Toward_Field(state->Record, Rule->Base)) {
			Edit(*state).CreepPlacements++;
			AI_Log(house, "BASE_CREEP step=place type=%s at=%d,%d field=%d,%d count=%d",
				b->Class->Name(), at.X, at.Y, state->Record.CreepX, state->Record.CreepY, state->Record.CreepPlacements);
		}
	}
}


bool AIBaseControl::Where_To_Go(HouseClass const * house, FootClass const * object, Cell & dest)
{
	if (!Runs(house) || object == NULL || object->RTTI != RTTI_UNIT) {
		return(false);
	}
	HouseState const * state = State_Of(house);
	if (state == NULL) {
		return(false);
	}
	if (state->Record.YardMcvState == AIBase::MCV_MOVING && object->ID == state->Record.YardMcvId) {
		Cell const target(state->Record.YardDeployX, state->Record.YardDeployY);
		if (Map.In_Radar(target)) {
			dest = target;
			return(true);
		}
	}
	if (state->Record.ExpandState == AIBase::MCV_MOVING && object->ID == state->Record.ExpandMcvId) {
		Cell const target(state->Record.ExpandDeployX, state->Record.ExpandDeployY);
		if (Map.In_Radar(target)) {
			dest = target;
			return(true);
		}
	}
	return(false);
}


bool AIBaseControl::Keep_Primary_Base_Center(HouseClass const * house, Cell const & deployed_center)
{
	if (!Runs(house) || house->Base.PlacementCenter == Cell(0, 0) || house->Base.PlacementCenter == deployed_center) {
		return(false);
	}
	// If another active Construction Yard of this house already stands at the primary base, keep PlacementCenter there.
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (Is_Active_Standing_Building(b, house) && b->Class->IsConstructionYard && b->PositionCell != deployed_center) {
			return(true);
		}
	}
	return(false);
}


bool AIBaseControl::Wants_Custom_Placement(HouseClass const * house, BuildingTypeClass const * type)
{
	if (!Runs(house) || !Is_Creep_Or_Expand_Type(type, true)) {
		return(false);
	}
	HouseState const * state = State_Of(house);
	if (state == NULL) {
		return(false);
	}
	if (state->Record.ExpandBuildLeft > 0 && state->Record.ExpandCenterX >= 0 && state->Record.ExpandCenterY >= 0) {
		return(true);
	}
	return(AIBase::Should_Creep_Toward_Field(state->Record, Rule->Base));
}


Cell AIBaseControl::Placement_Anchor(HouseClass const * house, BuildingTypeClass const * type, Cell const & default_center)
{
	if (!Runs(house) || !Is_Creep_Or_Expand_Type(type, true)) {
		return(default_center);
	}
	HouseState const * state = State_Of(house);
	if (state != NULL && state->Record.ExpandBuildLeft > 0 && state->Record.ExpandCenterX >= 0 && state->Record.ExpandCenterY >= 0) {
		Cell const exp_center(state->Record.ExpandCenterX, state->Record.ExpandCenterY);
		if (Map.In_Radar(exp_center)) {
			return(exp_center);
		}
	}
	return(default_center);
}


bool AIBaseControl::Placement_Height_Allowed(
	HouseClass const * house,
	BuildingTypeClass const * type,
	Cell const & base_cell,
	Cell const & pos,
	int primary_base_height)
{
	int const pos_h = Map[pos].Height;
	if (std::abs(primary_base_height - pos_h) < 3) {
		return(true);
	}
	if (!Runs(house)) {
		return(false);
	}
	if (Wants_Custom_Placement(house, type) && Map.In_Radar(base_cell) && std::abs(Map[base_cell].Height - pos_h) < 3) {
		return(true);
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (Is_Active_Standing_Building(b, house) && (b->Class->IsConstructionYard || b->Class->ToBuild == RTTI_BUILDINGTYPE)) {
			if (std::abs(Map[b->PositionCell].Height - pos_h) < 3) {
				return(true);
			}
		}
	}
	return(false);
}


void AIBaseControl::Adjust_Cell_Score(
	HouseClass * house,
	BuildingTypeClass const * type,
	Cell const & cell,
	int tie_breaker,
	int & score)
{
	if (!Runs(house) || !Is_Creep_Or_Expand_Type(type, true)) {
		return;
	}
	HouseState const * state = State_Of(house);
	if (state == NULL) {
		return;
	}

	Cell const base_c = house->Base.PlacementCenter;
	if (state->Record.ExpandBuildLeft > 0 && state->Record.ExpandCenterX >= 0 && state->Record.ExpandCenterY >= 0) {
		score = AIBase::Creep_Cell_Weight(
			state->Record.ExpandCenterX, state->Record.ExpandCenterY,
			state->Record.ExpandCenterX, state->Record.ExpandCenterY,
			cell.X, cell.Y, tie_breaker);
		return;
	}
	if (AIBase::Should_Creep_Toward_Field(state->Record, Rule->Base)) {
		score = AIBase::Creep_Cell_Weight(
			base_c.X, base_c.Y,
			state->Record.CreepX, state->Record.CreepY,
			cell.X, cell.Y, tie_breaker);
	}
}


AIBase::LayoutReject AIBaseControl::Layout_Reject_Kind(HouseClass const * house, BuildingTypeClass const * type, Cell const & pos)
{
	if (!Runs(house) || !Rule->Base.BaseLayoutCare || type == NULL) {
		return(AIBase::LayoutReject::NONE);
	}
	int const lane_len = std::clamp(Rule->Base.ExitLaneCells, 1, AIBase::MAX_LANE_LEN);
	int const cand_w = type->Width();
	int const cand_h = type->Height(false);

	// 1. Hard-reject if this footprint overlaps any friendly or allied War Factory / Barracks / Refinery exit lane.
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (b == NULL || !b->IsActive || b->IsInLimbo || b->Strength <= 0 || b->House == NULL) {
			continue;
		}
		if (b->House != house && !house->Is_Ally(b->House)) {
			continue;
		}
		if (b->Mission == MISSION_DECONSTRUCTION || b->MissionQueue == MISSION_DECONSTRUCTION) {
			continue;
		}
		AIBase::ExitKind const kind = Exit_Kind_Of(b->Class);
		if (kind == AIBase::ExitKind::NONE) {
			continue;
		}
		if (AIBase::Footprint_Blocks_Exit_Lane(
				pos.X, pos.Y, cand_w, cand_h,
				kind, b->PositionCell.X, b->PositionCell.Y, b->Class->Width(), b->Class->Height(false), lane_len)) {
			return(AIBase::LayoutReject::EXIT_HARD);
		}
	}

	// 2. If the candidate structure is itself a War Factory, Barracks, or Refinery, hard-reject spots whose own exit
	// lane is blocked by buildings, solid terrain, cliffs, rail/tunnel/viaduct cells, or a 1-cell NRD1 alley pinch.
	AIBase::ExitKind const own_kind = Exit_Kind_Of(type);
	if (own_kind != AIBase::ExitKind::NONE) {
		int lx[AIBase::MAX_LANE_CELLS];
		int ly[AIBase::MAX_LANE_CELLS];
		int const count = AIBase::Exit_Lane_Cells(own_kind, pos.X, pos.Y, cand_w, cand_h, lane_len, lx, ly, AIBase::MAX_LANE_CELLS);
		int const base_h = Map.In_Radar(pos) ? Map[pos].Height : 0;
		SpeedType const exit_speed = (own_kind == AIBase::ExitKind::WEAPONS_FACTORY || own_kind == AIBase::ExitKind::REFINERY)
			? SPEED_TRACK : SPEED_FOOT;
		auto exit_cell_clear = [&](Cell const & c, int ref_h) -> bool {
			if (!Map.In_Local_Radar(c)) {
				return(false);
			}
			CellClass const & cell = Map[c];
			if (cell.Cell_Building() != NULL || cell.Cell_Solid_Terrain() != NULL) {
				return(false);
			}
			LandType const land = cell.Land_Type();
			if (land == LAND_RAILROAD || land == LAND_TUNNEL || cell.IsUnderBridge || cell.Is_Bridge_Here() || cell.Is_Overlay_Elevated_Rail()) {
				return(false);
			}
			return(cell.Is_Clear_To_Move(exit_speed, true, true, -1, MZONE_NORMAL, ref_h));
		};
		for (int i = 0; i < count; i++) {
			if (!exit_cell_clear(Cell(lx[i], ly[i]), base_h)) {
				return(AIBase::LayoutReject::EXIT_HARD);
			}
		}

		// Reject a 1-cell NRD1 alley pinch (< 2 passable orthogonal exits from the lane tip).
		int ex[8];
		int ey[8];
		int const exit_count = AIBase::Exit_Lane_Tip_Exits(own_kind, pos.X, pos.Y, cand_w, cand_h, lane_len, ex, ey, 8);
		if (exit_count > 0) {
			int const tip_h = (count > 0 && Map.In_Radar(Cell(lx[count - 1], ly[count - 1])))
				? Map[Cell(lx[count - 1], ly[count - 1])].Height : base_h;
			int passable_exits = 0;
			for (int i = 0; i < exit_count; i++) {
				if (exit_cell_clear(Cell(ex[i], ey[i]), tip_h)) {
					passable_exits++;
				}
			}
			if (AIBase::Exit_Lane_Tip_Pinched(passable_exits)) {
				return(AIBase::LayoutReject::EXIT_HARD);
			}
		}
	}

	// 3. On Tokyo (or active urban road traffic), soft-reject footprints overlapping LAND_ROAD or within 1 cell of
	// LAND_RAILROAD / rail tunnel mouths (two-tier fallback prefers URBAN_SOFT over EXIT_HARD if the park is full).
	if (Is_Urban_Corridor_Map()) {
		if (Footprint_Overlaps_Road(pos, cand_w, cand_h) || Footprint_Near_Rail_Or_Tunnel(pos, cand_w, cand_h)) {
			return(AIBase::LayoutReject::URBAN_SOFT);
		}
	}

	return(AIBase::LayoutReject::NONE);
}


bool AIBaseControl::Layout_Rejects_Placement(HouseClass const * house, BuildingTypeClass const * type, Cell const & pos)
{
	return(Layout_Reject_Kind(house, type, pos) != AIBase::LayoutReject::NONE);
}


void AIBaseControl::Note_Layout_Skip(HouseClass * house, BuildingTypeClass const * type, Cell const & chosen)
{
	if (!Runs(house) || type == NULL) {
		return;
	}
	HouseState * state = State_Of(house);
	if (state == NULL) {
		return;
	}
	AIBase::Record & rec = Edit(*state);
	rec.LayoutLaneSkips++;
	if (AI_Log_Due(house, CH_LAYOUT, 15)) {
		AI_Log(house, "BASE_LAYOUT kind=exit_lane type=%s placed=%d,%d skips=%d",
			type->Name(), chosen.X, chosen.Y, rec.LayoutLaneSkips);
	}
}


int AIBaseControl::Pick_AA_Quadrant(
	HouseClass * house,
	BuildingTypeClass const * choice,
	int const (&aa_values)[4],
	int allowed_mask,
	int current_quadrant)
{
	if (!Runs(house) || !Rule->Base.BaseLayoutCare || choice == NULL) {
		return(current_quadrant);
	}
	if (choice->AntiAirValue <= 0 || (choice->AntiAirValue < choice->AntiArmorValue || choice->AntiAirValue < choice->AntiInfantryValue)) {
		return(current_quadrant);
	}
	HouseState * state = State_Of(house);
	if (state == NULL) {
		return(current_quadrant);
	}

	int aa_count[AIBase::QUADRANTS] = { 0, 0, 0, 0 };
	Cell const center = house->Base.PlacementCenter;
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass * b = Buildings[i];
		if (!Is_Active_Standing_Building(b, house)) {
			continue;
		}
		if (b->Anti_Air_Defense_Value() <= 0) {
			continue;
		}
		Cell const offset = b->PositionCell - center;
		if (offset.X == 0 && offset.Y == 0) {
			continue;
		}
		DirType const dir(std::atan2((double)-offset.Y, (double)offset.X));
		int const q = dir.As_Dir4();
		if (q >= 0 && q < AIBase::QUADRANTS) {
			aa_count[q]++;
		}
	}

	int const picked = AIBase::Pick_AA_Quadrant(aa_count, aa_values, allowed_mask, current_quadrant);
	if (picked != current_quadrant) {
		AIBase::Record & rec = Edit(*state);
		rec.LayoutAASpreads++;
		AI_Log(house, "BASE_LAYOUT kind=aa_spread type=%s from_q=%d to_q=%d aa_in_q=%d count=%d",
			choice->Name(), current_quadrant, picked, aa_count[picked], rec.LayoutAASpreads);
	}
	return(picked);
}


void AIBaseControl::Note_Damaged(BuildingClass const * victim, TechnoClass const * source)
{
	if (victim == NULL || source == NULL || source->TClass == NULL || !source->TClass->IsSubterranean) {
		return;
	}
	HouseClass * house = victim->House;
	if (!Runs(house) || source->House == house || house->Is_Ally(source->House)) {
		return;
	}
	HouseState * state = State_Of(house);
	if (state == NULL) {
		return;
	}
	AIBase::Record & rec = Edit(*state);
	bool const first = (rec.SubThreat == 0);
	rec.SubThreat = std::min(1000, rec.SubThreat + 1);
	if (first) {
		AI_Log(house, "BASE_PAVE step=sub_hit bldg=%s by=%s", victim->Class->Name(), source->TClass->Name());
	}
}


void AIBaseControl::Log_Match_End(HouseClass const * house)
{
	if (!Runs(house)) {
		return;
	}
	HouseState const * state = State_Of(house);
	if (state == NULL) {
		return;
	}
	AIBase::Record const & r = state->Record;
	AI_Log(house, "BASESUM lowpower=%d engsell=%d yard_rebuilds=%d allout=%d harv_quota=%d lane_skips=%d aa_spreads=%d paved=%d sub_threat=%d creep=%d second_bases=%d",
		r.LowPowerCount, r.EngSellCount, r.YardRebuilds, r.AllOutDone, r.LastHarvQuota,
		r.LayoutLaneSkips, r.LayoutAASpreads, r.PavedCells, r.SubThreat, r.CreepPlacements, r.SecondBases);
}
