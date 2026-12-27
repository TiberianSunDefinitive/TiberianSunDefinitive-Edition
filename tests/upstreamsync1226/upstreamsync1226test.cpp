/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "airlook.h"
#include "airepairrules.h"
#include "airsalvo.h"
#include "attackctrl.hh"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

void Test_Attack_Controller(void)
{
	Check(AttackCtrl::Parse_Name("Auto", ATTACKCTRL_STRAFE) == ATTACKCTRL_AUTO, "parses Auto case-insensitively");
	Check(AttackCtrl::Parse_Name("hOvEr", ATTACKCTRL_AUTO) == ATTACKCTRL_HOVER, "parses Hover case-insensitively");
	Check(AttackCtrl::Parse_Name("SHUFFLE", ATTACKCTRL_AUTO) == ATTACKCTRL_SHUFFLE, "parses Shuffle case-insensitively");
	Check(AttackCtrl::Parse_Name("strafe", ATTACKCTRL_AUTO) == ATTACKCTRL_STRAFE, "parses Strafe case-insensitively");
	Check(AttackCtrl::Parse_Name("Bogus", ATTACKCTRL_HOVER) == ATTACKCTRL_HOVER, "unknown value returns default");
	Check(!AttackCtrl::Is_Valid_Name("Bogus") && !AttackCtrl::Is_Valid_Name("") && AttackCtrl::Is_Valid_Name("Strafe"), "Is_Valid_Name matches enum names only");

	Check(!AttackCtrl::Resolve_Strafe(ATTACKCTRL_STRAFE, false, true, false), "unarmed aircraft never strafe");
	Check(!AttackCtrl::Resolve_Strafe(ATTACKCTRL_STRAFE, false, true, true), "unarmed HTOL aircraft never strafe");

	Check(AttackCtrl::Resolve_Strafe(ATTACKCTRL_AUTO, true, true, false), "Auto strafes when projectile strafes");
	Check(!AttackCtrl::Resolve_Strafe(ATTACKCTRL_AUTO, true, false, false), "Auto hovers when projectile does not strafe");
	Check(AttackCtrl::Resolve_Strafe(ATTACKCTRL_STRAFE, true, false, false), "Strafe forces strafing on guided or invisible weapon");
	Check(!AttackCtrl::Resolve_Strafe(ATTACKCTRL_HOVER, true, true, false), "Hover disables strafing on unguided weapon");
	Check(!AttackCtrl::Resolve_Strafe(ATTACKCTRL_SHUFFLE, true, true, false), "Shuffle disables strafing on unguided weapon");

	Check(AttackCtrl::Resolve_Strafe(ATTACKCTRL_STRAFE, true, false, true), "HTOL allows Strafe override");
	Check(AttackCtrl::Resolve_Strafe(ATTACKCTRL_HOVER, true, true, true), "HTOL ignores Hover when projectile strafes");
	Check(AttackCtrl::Resolve_Strafe(ATTACKCTRL_SHUFFLE, true, true, true), "HTOL ignores Shuffle when projectile strafes");
	Check(!AttackCtrl::Resolve_Strafe(ATTACKCTRL_HOVER, true, false, true), "HTOL keeps projectile_strafes=false under Hover");

	Check(AttackCtrl::Resolve_Shuffle(ATTACKCTRL_SHUFFLE, 0, false), "Shuffle overrides CurleyShuffle=no");
	Check(!AttackCtrl::Resolve_Shuffle(ATTACKCTRL_HOVER, 1, true), "Hover overrides CurleyShuffle=yes");
	Check(!AttackCtrl::Resolve_Shuffle(ATTACKCTRL_STRAFE, 1, true), "Strafe reports false for shuffle");
	Check(!AttackCtrl::Resolve_Shuffle(ATTACKCTRL_AUTO, 0, true), "Auto honors per-type CurleyShuffle=no over global yes");
	Check(AttackCtrl::Resolve_Shuffle(ATTACKCTRL_AUTO, 1, false), "Auto honors per-type CurleyShuffle=yes over global no");
	Check(!AttackCtrl::Resolve_Shuffle(ATTACKCTRL_AUTO, -1, false), "Auto falls back to [General] CurleyShuffle=no when unset");
	Check(AttackCtrl::Resolve_Shuffle(ATTACKCTRL_AUTO, -1, true), "Auto falls back to [General] CurleyShuffle=yes when unset");
}

void Test_Air_Salvo(void)
{
	Check(AirSalvo::Effective_Shots(-1, false) == 2 && AirSalvo::Effective_Shots(0, false) == 2, "unset or zero Salvo defaults to 2 shots when hovering");
	Check(AirSalvo::Effective_Shots(-1, true) == 5 && AirSalvo::Effective_Shots(0, true) == 5, "unset or zero Salvo defaults to 5 attempts when strafing");
	Check(AirSalvo::Effective_Shots(1, false) == 1 && AirSalvo::Effective_Shots(4, false) == 4, "positive Salvo overrides hover shot count");
	Check(AirSalvo::Effective_Shots(1, true) == 1 && AirSalvo::Effective_Shots(7, true) == 7, "positive Salvo overrides strafe attempt count");

	Check(AirSalvo::Remaining_After_First_Shot(-1, false) == 1, "default hover leaves 1 shot after opening shot");
	Check(AirSalvo::Remaining_After_First_Shot(-1, true) == 4, "default strafe leaves 4 attempts after opening shot");
	Check(AirSalvo::Remaining_After_First_Shot(1, false) == 0 && AirSalvo::Remaining_After_First_Shot(1, true) == 0, "Salvo=1 finishes immediately after opening shot");
	Check(AirSalvo::Remaining_After_First_Shot(3, false) == 2, "Salvo=3 leaves 2 shots after opening shot");

	// Simulates two hover salvos with CurleyShuffle=no / AttackController=Hover depleting 2 rounds to 0.
	int ammo = 2;
	bool pending = true;
	AirSalvo::Spend_Pending_Ammo(pending, ammo);
	Check(!pending && ammo == 1, "first completed hover salvo spends 1 round without shuffling");
	pending = true;
	AirSalvo::Spend_Pending_Ammo(pending, ammo);
	Check(!pending && ammo == 0, "second completed hover salvo depletes remaining round to 0");
	AirSalvo::Spend_Pending_Ammo(pending, ammo);
	Check(!pending && ammo == 0, "Spend_Pending_Ammo is a no-op when no salvo is pending");

	int unlimited_ammo = -1;
	pending = true;
	AirSalvo::Spend_Pending_Ammo(pending, unlimited_ammo);
	Check(!pending && unlimited_ammo == -1, "negative unlimited ammunition is preserved");
}

void Test_AI_Repair_Rules(void)
{
	Check(!AIRepairRules::Should_Enable_AI_Repair(true, false, false, false, true), "human buildings never auto-enable AI repair");
	Check(!AIRepairRules::Should_Enable_AI_Repair(true, true, false, false, true), "human campaign buildings never auto-enable AI repair");
	Check(AIRepairRules::Should_Enable_AI_Repair(false, false, false, false, false), "skirmish/MP AI non-passive always auto-repairs");
	Check(!AIRepairRules::Should_Enable_AI_Repair(false, false, true, false, true), "skirmish/MP passive house does not auto-repair");
	Check(!AIRepairRules::Should_Enable_AI_Repair(false, true, false, true, true), "campaign ScenarioInit placement does not auto-repair");
	Check(!AIRepairRules::Should_Enable_AI_Repair(false, true, false, false, false), "campaign built structure stays off when AIRepairBaseNodes=no");
	Check(AIRepairRules::Should_Enable_AI_Repair(false, true, false, false, true), "campaign built structure auto-repairs when AIRepairBaseNodes=yes");
}

void Test_Air_Look(void)
{
	Check(AirLook::Should_Look_From_Air_Layer(false, false), "airborne jumpjets always look under default AircraftLookPerCell=no");
	Check(AirLook::Should_Look_From_Air_Layer(false, true), "airborne jumpjets look under AircraftLookPerCell=yes");
	Check(!AirLook::Should_Look_From_Air_Layer(true, false), "aircraft keep AircraftLookPerCell=no contract");
	Check(AirLook::Should_Look_From_Air_Layer(true, true), "aircraft look under AircraftLookPerCell=yes");
}

}

int main(void)
{
	Test_Attack_Controller();
	Test_Air_Salvo();
	Test_AI_Repair_Rules();
	Test_Air_Look();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
