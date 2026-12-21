/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace UnitEngineer {

enum class CursorKind {
	Passthrough,
	GRepair,
	NoGRepair,
	Capture,
	Damage,
	None
};

struct BuildingCursorInput {
	bool IsEngineer;
	bool IsBuilding;
	bool IsPlayerControl;
	bool ConsideredVehicle;
	bool IsMobileWar;
	bool IsRepairable;
	bool IsBridgeRepairHut;
	bool CanRepairBridge;
	bool IsAlly;
	bool IsCapturableAlly;
	bool AtFullHealth;
	bool IsCaptureableHere;
	bool SparedByCheats;
	bool MultiEngineerDamages;
	bool Reachable;
};

constexpr CursorKind Building_Cursor(BuildingCursorInput const & in)
{
	if (!in.IsEngineer || !in.IsBuilding || !in.IsPlayerControl) {
		return(CursorKind::Passthrough);
	}
	if (in.ConsideredVehicle && !in.IsMobileWar) {
		return(CursorKind::Passthrough);
	}
	if (!in.IsRepairable && !in.IsMobileWar && !in.IsCapturableAlly) {
		return(CursorKind::Passthrough);
	}
	if (in.IsBridgeRepairHut) {
		return(in.CanRepairBridge ? CursorKind::GRepair : CursorKind::NoGRepair);
	}
	if (in.IsAlly && !in.IsCapturableAlly) {
		return(in.AtFullHealth ? CursorKind::NoGRepair : CursorKind::GRepair);
	}
	if (in.IsCaptureableHere && !in.SparedByCheats) {
		if (in.MultiEngineerDamages) {
			return(CursorKind::Damage);
		}
		return(in.Reachable ? CursorKind::Capture : CursorKind::None);
	}
	return(CursorKind::Passthrough);
}

constexpr CursorKind Fogged_Building_Cursor(
	bool is_engineer,
	bool has_fogged_building,
	bool is_player_control,
	bool is_bridge_hut,
	bool can_repair_bridge,
	bool is_repairable)
{
	if (!is_engineer || !has_fogged_building || !is_player_control) {
		return(CursorKind::Passthrough);
	}
	if (is_bridge_hut) {
		return(can_repair_bridge ? CursorKind::GRepair : CursorKind::NoGRepair);
	}
	if (is_repairable) {
		return(CursorKind::Capture);
	}
	return(CursorKind::Passthrough);
}

constexpr bool Maps_Click_To_Capture(bool is_engineer, bool is_grepair, bool is_damage, bool is_capture)
{
	return(is_engineer && (is_grepair || is_damage || is_capture));
}

constexpr bool Allows_Enter_Target_Building(
	bool is_engineer,
	bool mission_allows,
	bool is_target_building,
	bool water_only_blocked,
	bool land_blocked)
{
	return(is_engineer && mission_allows && is_target_building && !water_only_blocked && !land_blocked);
}

enum class EntryOutcome {
	None,
	Renovate,
	SparedAbort,
	MultiEngineerDamage,
	Capture,
	ConsumeOnly
};

struct EntryPlan {
	bool RepairBridge;
	EntryOutcome BuildingAction;
	bool ConsumeUnit;
};

constexpr EntryPlan Resolve_Entry(
	bool is_bridge_hut,
	bool is_ally,
	bool is_capturable_ally,
	bool spared_by_cheats,
	bool multi_engineer_damages,
	bool is_captureable_here)
{
	EntryPlan plan{is_bridge_hut, EntryOutcome::None, true};
	if (is_ally && !is_capturable_ally) {
		plan.BuildingAction = EntryOutcome::Renovate;
		plan.ConsumeUnit = true;
	} else if (spared_by_cheats) {
		plan.BuildingAction = EntryOutcome::SparedAbort;
		plan.ConsumeUnit = false;
	} else if (multi_engineer_damages) {
		plan.BuildingAction = EntryOutcome::MultiEngineerDamage;
		plan.ConsumeUnit = true;
	} else if (is_captureable_here) {
		plan.BuildingAction = EntryOutcome::Capture;
		plan.ConsumeUnit = true;
	} else {
		plan.BuildingAction = EntryOutcome::ConsumeOnly;
		plan.ConsumeUnit = true;
	}
	return(plan);
}

constexpr bool Should_AI_Hunt_When_Damaged(bool is_human, bool is_engineer, bool is_guard_or_guard_area)
{
	return(!is_human && is_engineer && is_guard_or_guard_area);
}

}
