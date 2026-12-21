/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Auto-target retention legality checks for non-player-forced targets.

#pragma once

namespace AutoTarget {

struct SlotState {
	bool Equipped = false;
	bool AntiAir = false;
	bool AntiGround = false;
	bool IonSensitive = false;
	bool InRange = false;
};

struct TargetContext {
	bool KeepsPlayerAttack = false;
	bool HasTarget = false;
	bool Truce = false;
	bool UnsensedCloak = false;
	bool HealedFriendly = false;
	bool TargetInAir = false;
	bool TargetOnGround = false;
	bool IonStormActive = false;
	bool RequireRange = false;
	SlotState Primary;
	SlotState Secondary;
	bool CheckTertiary = false;
	SlotState Tertiary;
};


/// <summary>
/// Reports whether a weapon slot meets lasting fire legality and optional range for an auto-target.
/// Temporary blockers (reloading, turning, moving) are ignored so units hold lock until fire completes.
/// </summary>
inline bool Can_Weapon_Engage(SlotState const & slot, TargetContext const & ctx)
{
	if (!slot.Equipped) {
		return false;
	}
	if (ctx.IonStormActive && slot.IonSensitive) {
		return false;
	}
	if (ctx.TargetInAir && !slot.AntiAir) {
		return false;
	}
	if (ctx.TargetOnGround && !slot.AntiGround) {
		return false;
	}
	if (ctx.RequireRange && !slot.InRange) {
		return false;
	}
	return true;
}


/// <summary>
/// Reports whether an auto-acquired target may remain assigned, dropping targets that fail lasting
/// fire legality across all usable weapon slots while keeping player-assigned targets untouched.
/// </summary>
inline bool Can_Retain_Auto_Target(TargetContext const & ctx)
{
	if (!ctx.HasTarget) {
		return false;
	}
	if (ctx.KeepsPlayerAttack) {
		return true;
	}
	if (ctx.Truce || ctx.UnsensedCloak || ctx.HealedFriendly) {
		return false;
	}
	if (Can_Weapon_Engage(ctx.Primary, ctx) || Can_Weapon_Engage(ctx.Secondary, ctx)) {
		return true;
	}
	if (ctx.CheckTertiary && Can_Weapon_Engage(ctx.Tertiary, ctx)) {
		return true;
	}
	return false;
}

inline constexpr unsigned PERIODIC_RECHECK_INTERVAL = 15u;

inline bool Is_Exempt_Mission(bool is_capture, bool is_sabotage, bool is_unload)
{
	return is_capture || is_sabotage || is_unload;
}

inline bool Should_Run_Periodic_Recheck(
	unsigned frame,
	int object_id,
	bool has_target,
	bool keeps_player_attack,
	bool is_exempt_mission)
{
	if (!has_target || keeps_player_attack || is_exempt_mission) {
		return false;
	}
	unsigned const offset = (object_id >= 0) ? static_cast<unsigned>(object_id) : 0u;
	return ((frame + offset) % PERIODIC_RECHECK_INTERVAL) == 0u;
}

}
