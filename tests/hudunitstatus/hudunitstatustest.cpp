/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#include "hudunitstatus.h"

#include <cstdio>
#include <string>

namespace {

int _Failures = 0;

void Check(bool cond, char const * msg)
{
	if (!cond) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++_Failures;
	}
}

void Test_Idle_And_Building_Excluded(void)
{
	HudUnitStatus::UnitFacts bldg;
	bldg.Mission = MISSION_ATTACK;
	bldg.HasTarCom = true;
	Check(HudUnitStatus::Classify(bldg) == HudUnitStatus::BIT_NONE, "building must not emit unit status badges");

	HudUnitStatus::UnitFacts idle_inf;
	idle_inf.IsInfantry = true;
	idle_inf.Mission = MISSION_GUARD;
	Check(HudUnitStatus::Classify(idle_inf) == HudUnitStatus::BIT_NONE, "idle infantry emits BIT_NONE");

	HudUnitStatus::UnitFacts idle_veh;
	idle_veh.IsVehicle = true;
	idle_veh.Mission = MISSION_GUARD_AREA;
	Check(HudUnitStatus::Classify(idle_veh) == HudUnitStatus::BIT_NONE, "idle vehicle emits BIT_NONE");
}

void Test_Single_States(void)
{
	using namespace HudUnitStatus;

	// Attacking
	UnitFacts atk;
	atk.IsVehicle = true;
	atk.Mission = MISSION_ATTACK;
	atk.HasTarCom = true;
	atk.HasNavCom = true; // chasing target on MISSION_ATTACK should stay clean [Attacking]
	uint8_t const m_atk = Classify(atk);
	Check(m_atk == BIT_ATTACKING, "attack mission chasing enemy emits clean Attacking");

	// Prone infantry
	UnitFacts prone;
	prone.IsInfantry = true;
	prone.Mission = MISSION_GUARD;
	prone.IsProne = true;
	Check(Classify(prone) == BIT_PRONE, "prone infantry emits Prone");

	// Vehicle cannot be prone
	UnitFacts veh_prone;
	veh_prone.IsVehicle = true;
	veh_prone.IsProne = true;
	Check(Classify(veh_prone) == BIT_NONE, "vehicle ignores IsProne");

	// Moving
	UnitFacts mov;
	mov.IsVehicle = true;
	mov.Mission = MISSION_MOVE;
	mov.HasNavCom = true;
	mov.LocoMoving = true;
	Check(Classify(mov) == BIT_MOVING, "moving vehicle emits Moving");

	// Holding ground
	UnitFacts hold;
	hold.IsInfantry = true;
	hold.Mission = MISSION_GUARD;
	hold.IsHoldingGround = true;
	Check(Classify(hold) == BIT_HOLDING_GROUND, "holding ground emits Holding ground");

	// Healing: Medic healing an allied soldier must emit Healing, NOT Attacking
	UnitFacts medic;
	medic.IsInfantry = true;
	medic.IsHealer = true;
	medic.Mission = MISSION_ATTACK;
	medic.HasTarCom = true;
	medic.TarComIsAlly = true;
	Check(Classify(medic) == BIT_HEALING, "medic targeting ally emits Healing (not Attacking)");

	// Healing: wounded unit with Tech Hospital / Mech Bay
	UnitFacts hosp;
	hosp.IsInfantry = true;
	hosp.Mission = MISSION_GUARD;
	hosp.IsDamaged = true;
	hosp.TechHealIndicator = 1;
	Check(Classify(hosp) == BIT_HEALING, "wounded infantry with Tech Hospital emits Healing");

	// Healing: vehicle repairing on Service Depot
	UnitFacts depot;
	depot.IsVehicle = true;
	depot.Mission = MISSION_ENTER;
	depot.IsDamaged = true;
	depot.DockedAtRepairBay = true;
	Check(Classify(depot) == BIT_HEALING, "damaged vehicle docked at Service Depot emits Healing (not Moving)");

	// Healing: elite self-healing in yellow health
	UnitFacts self_heal;
	self_heal.IsVehicle = true;
	self_heal.Mission = MISSION_GUARD;
	self_heal.IsDamaged = true;
	self_heal.IsYellowOrWorse = true;
	self_heal.SelfHealing = true;
	Check(Classify(self_heal) == BIT_HEALING, "yellow-HP self-healing vehicle emits Healing");

	// Healing: Tiberium-healing mutant standing on Tiberium
	UnitFacts tib_heal;
	tib_heal.IsInfantry = true;
	tib_heal.Mission = MISSION_GUARD;
	tib_heal.IsDamaged = true;
	tib_heal.TiberiumHealing = true;
	Check(Classify(tib_heal) == BIT_HEALING, "damaged mutant on Tiberium emits Healing");

	// Harvesting: active harvest loop suppresses redundant Moving
	UnitFacts harv;
	harv.IsVehicle = true;
	harv.IsHarvester = true;
	harv.Mission = MISSION_HARVEST;
	harv.HasNavCom = true;
	harv.LocoMoving = true;
	Check(Classify(harv) == BIT_HARVESTING, "harvester on MISSION_HARVEST emits clean Harvesting");

	// Harvesting: dumping at refinery
	UnitFacts dump;
	dump.IsVehicle = true;
	dump.IsHarvester = true;
	dump.Mission = MISSION_UNLOAD;
	dump.IsDumping = true;
	Check(Classify(dump) == BIT_HARVESTING, "harvester dumping emits Harvesting");

	// Harvester manually moved away switches cleanly to Moving
	UnitFacts harv_move;
	harv_move.IsVehicle = true;
	harv_move.IsHarvester = true;
	harv_move.Mission = MISSION_MOVE;
	harv_move.HasNavCom = true;
	Check(Classify(harv_move) == BIT_MOVING, "manually moved harvester emits Moving");
}

void Test_Simultaneous_Combinations_And_Priority(void)
{
	using namespace HudUnitStatus;

	// Attacking + Prone
	UnitFacts ap;
	ap.IsInfantry = true;
	ap.Mission = MISSION_ATTACK;
	ap.HasTarCom = true;
	ap.IsProne = true;
	uint8_t const m_ap = Classify(ap);
	Check(m_ap == (BIT_ATTACKING | BIT_PRONE), "prone firing soldier emits Attacking|Prone");
	BadgeList const b_ap = Pick_Badges(m_ap);
	Check(b_ap.Count == 2 && b_ap.Kinds[0] == STATUS_ATTACKING && b_ap.Kinds[1] == STATUS_PRONE,
		"Attacking anchors primary (0), Prone secondary (1)");
	Check(Format_Labels(m_ap) == "Attacking, Prone", "tooltip label formats Attacking, Prone");

	// Attacking + Holding ground + Prone -> caps at 2 badges (Attacking, Holding ground)
	UnitFacts ahp = ap;
	ahp.IsHoldingGround = true;
	uint8_t const m_ahp = Classify(ahp);
	BadgeList const b_ahp = Pick_Badges(m_ahp);
	Check(b_ahp.Count == 2 && b_ahp.Kinds[0] == STATUS_ATTACKING && b_ahp.Kinds[1] == STATUS_HOLDING_GROUND,
		"3 simultaneous statuses cap cleanly at 2 in priority order");

	// Holding ground + Prone (idle entrenched soldier)
	UnitFacts hp;
	hp.IsInfantry = true;
	hp.Mission = MISSION_GUARD;
	hp.IsHoldingGround = true;
	hp.IsHoldingProne = true;
	BadgeList const b_hp = Pick_Badges(Classify(hp));
	Check(b_hp.Count == 2 && b_hp.Kinds[0] == STATUS_HOLDING_GROUND && b_hp.Kinds[1] == STATUS_PRONE,
		"entrenched prone soldier shows Hold Ground + Prone");

	// Attack-move firing on the move
	UnitFacts am;
	am.IsVehicle = true;
	am.Mission = MISSION_MOVE;
	am.HasNavCom = true;
	am.HasTarCom = true;
	BadgeList const b_am = Pick_Badges(Classify(am));
	Check(b_am.Count == 2 && b_am.Kinds[0] == STATUS_ATTACKING && b_am.Kinds[1] == STATUS_MOVING,
		"firing while moving emits Attacking + Moving");
}

void Test_Selection_Aggregation_And_Slots(void)
{
	using namespace HudUnitStatus;

	// Mixed squad: 5 moving, 1 attacking, 1 prone -> top-2 by count are Moving & Attacking, ordered Attacking primary + Moving secondary
	int counts[STATUS_COUNT] = {};
	counts[STATUS_MOVING] = 5;
	counts[STATUS_ATTACKING] = 1;
	counts[STATUS_PRONE] = 1;
	BadgeList const agg = Aggregate_Selection(counts);
	Check(agg.Count == 2 && agg.Kinds[0] == STATUS_ATTACKING && agg.Kinds[1] == STATUS_MOVING,
		"selection aggregation picks top prevalent statuses and orders higher urgency rightmost");

	// Pack_Key distinguishes every ordering
	BadgeList b1;
	b1.Count = 1; b1.Kinds[0] = STATUS_ATTACKING;
	BadgeList b2;
	b2.Count = 2; b2.Kinds[0] = STATUS_ATTACKING; b2.Kinds[1] = STATUS_PRONE;
	Check(b1.Pack_Key() != b2.Pack_Key() && b1.Pack_Key() != 0u, "Pack_Key distinguishes badge lists");

	// Atlas slot indices map cleanly to slots 42..47
	Check(Studio_Slot(STATUS_ATTACKING) == 42, "Attacking slot 42");
	Check(Studio_Slot(STATUS_PRONE) == 43, "Prone slot 43");
	Check(Studio_Slot(STATUS_MOVING) == 44, "Moving slot 44");
	Check(Studio_Slot(STATUS_HOLDING_GROUND) == 45, "Holding ground slot 45");
	Check(Studio_Slot(STATUS_HEALING) == 46, "Healing slot 46");
	Check(Studio_Slot(STATUS_HARVESTING) == 47, "Harvesting slot 47");

	// State-swapping cameo candidate ordering
	auto const c_prone_atk = Candidate_Cameo_Stems("E1ICON", b2);
	Check(c_prone_atk.size() == 4
		&& c_prone_atk[0] == "E1ICON_PRONE_ATK"
		&& c_prone_atk[1] == "E1ICON_ATK"
		&& c_prone_atk[2] == "E1ICON_PRONE"
		&& c_prone_atk[3] == "E1ICON",
		"Prone+Attacking candidates order _PRONE_ATK -> _ATK -> _PRONE -> base");

	BadgeList b_harv;
	b_harv.Count = 1; b_harv.Kinds[0] = STATUS_HARVESTING;
	auto const c_harv = Candidate_Cameo_Stems("HARVICON", b_harv);
	Check(c_harv.size() == 2 && c_harv[0] == "HARVICON_HARV" && c_harv[1] == "HARVICON",
		"Harvesting candidates order _HARV -> base");

	BadgeList b_idle;
	auto const c_idle = Candidate_Cameo_Stems("MMCHICON", b_idle);
	Check(c_idle.size() == 1 && c_idle[0] == "MMCHICON", "Idle unit uses base cameo only");
}

}	// namespace

int main(void)
{
	Test_Idle_And_Building_Excluded();
	Test_Single_States();
	Test_Simultaneous_Combinations_And_Priority();
	Test_Selection_Aggregation_And_Slots();

	if (_Failures > 0) {
		std::fprintf(stderr, "HudUnitStatusTest: %d failure(s)\n", _Failures);
		return 1;
	}
	std::printf("HudUnitStatusTest: ALL PASSED\n");
	return 0;
}
