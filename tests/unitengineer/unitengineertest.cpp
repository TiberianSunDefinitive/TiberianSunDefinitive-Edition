/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "unitengineer.h"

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

}

int main()
{
	using namespace UnitEngineer;

	BuildingCursorInput base{
		true,  // IsEngineer
		true,  // IsBuilding
		true,  // IsPlayerControl
		false, // ConsideredVehicle
		false, // IsMobileWar
		true,  // IsRepairable
		false, // IsBridgeRepairHut
		false, // CanRepairBridge
		false, // IsAlly
		false, // IsCapturableAlly
		false, // AtFullHealth
		true,  // IsCaptureableHere
		false, // SparedByCheats
		false, // MultiEngineerDamages
		true   // Reachable
	};

	Check(Building_Cursor(base) == CursorKind::Capture, "reachable enemy capturable building shows Capture");

	auto c = base;
	c.IsEngineer = false;
	Check(Building_Cursor(c) == CursorKind::Passthrough, "non-engineer passes through");

	c = base;
	c.IsBuilding = false;
	Check(Building_Cursor(c) == CursorKind::Passthrough, "non-building passes through");

	c = base;
	c.IsPlayerControl = false;
	Check(Building_Cursor(c) == CursorKind::Passthrough, "non-player passes through");

	c = base;
	c.ConsideredVehicle = true;
	c.IsMobileWar = false;
	Check(Building_Cursor(c) == CursorKind::Passthrough, "non-MobileWar vehicle building passes through");

	c = base;
	c.ConsideredVehicle = true;
	c.IsMobileWar = true;
	Check(Building_Cursor(c) == CursorKind::Capture, "MobileWar building accepts Capture");

	c = base;
	c.IsBridgeRepairHut = true;
	c.CanRepairBridge = true;
	Check(Building_Cursor(c) == CursorKind::GRepair, "repairable bridge hut shows GRepair");
	c.CanRepairBridge = false;
	Check(Building_Cursor(c) == CursorKind::NoGRepair, "intact bridge hut shows NoGRepair");

	c = base;
	c.IsAlly = true;
	c.AtFullHealth = false;
	Check(Building_Cursor(c) == CursorKind::GRepair, "damaged allied building shows GRepair");
	c.AtFullHealth = true;
	Check(Building_Cursor(c) == CursorKind::NoGRepair, "full health allied building shows NoGRepair");
	c.IsCapturableAlly = true;
	Check(Building_Cursor(c) == CursorKind::Capture, "capturable passive ally shows Capture");

	c = base;
	c.MultiEngineerDamages = true;
	Check(Building_Cursor(c) == CursorKind::Damage, "multi-engineer threshold shows Damage");

	c = base;
	c.Reachable = false;
	Check(Building_Cursor(c) == CursorKind::None, "unreachable capturable building shows None");

	c = base;
	c.SparedByCheats = true;
	Check(Building_Cursor(c) == CursorKind::Passthrough, "cheat-spared building passes through");

	Check(Fogged_Building_Cursor(false, true, true, false, false, true) == CursorKind::Passthrough, "fogged non-engineer passes through");
	Check(Fogged_Building_Cursor(true, true, true, true, true, false) == CursorKind::GRepair, "fogged repairable bridge hut shows GRepair");
	Check(Fogged_Building_Cursor(true, true, true, true, false, false) == CursorKind::NoGRepair, "fogged intact bridge hut shows NoGRepair");
	Check(Fogged_Building_Cursor(true, true, true, false, false, true) == CursorKind::Capture, "fogged repairable building shows Capture");

	Check(Maps_Click_To_Capture(true, true, false, false), "engineer maps GRepair click to capture");
	Check(Maps_Click_To_Capture(true, false, true, false), "engineer maps Damage click to capture");
	Check(Maps_Click_To_Capture(true, false, false, true), "engineer maps Capture click to capture");
	Check(!Maps_Click_To_Capture(false, true, true, true), "non-engineer never maps click to capture");

	Check(Allows_Enter_Target_Building(true, true, true, false, false), "passable target building allows entry");
	Check(!Allows_Enter_Target_Building(true, true, true, true, false), "water-only block denies entry");
	Check(!Allows_Enter_Target_Building(true, true, true, false, true), "land block denies entry");
	Check(!Allows_Enter_Target_Building(false, true, true, false, false), "non-engineer denies entry");

	auto p = Resolve_Entry(true, true, false, false, false, false);
	Check(p.RepairBridge && p.BuildingAction == EntryOutcome::Renovate && p.ConsumeUnit, "allied bridge hut repairs and renovates");
	p = Resolve_Entry(false, false, false, true, false, true);
	Check(!p.RepairBridge && p.BuildingAction == EntryOutcome::SparedAbort && !p.ConsumeUnit, "spared target aborts without consuming");
	p = Resolve_Entry(false, false, false, false, true, true);
	Check(p.BuildingAction == EntryOutcome::MultiEngineerDamage && p.ConsumeUnit, "multi-engineer damages and consumes");
	p = Resolve_Entry(false, false, false, false, false, true);
	Check(p.BuildingAction == EntryOutcome::Capture && p.ConsumeUnit, "capturable enemy captured and consumes");
	p = Resolve_Entry(false, false, false, false, false, false);
	Check(p.BuildingAction == EntryOutcome::ConsumeOnly && p.ConsumeUnit, "uncapturable enemy consumes only");

	Check(Should_AI_Hunt_When_Damaged(false, true, true), "damaged AI engineer on guard hunts");
	Check(!Should_AI_Hunt_When_Damaged(true, true, true), "human engineer stays on guard");
	Check(!Should_AI_Hunt_When_Damaged(false, false, true), "non-engineer AI vehicle stays put");
	Check(!Should_AI_Hunt_When_Damaged(false, true, false), "AI engineer on active mission stays on mission");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
