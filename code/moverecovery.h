/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace MoveRecovery
{
	enum class RetryAction
	{
		CloseEnough,
		RetryLater,
		GiveUp
	};

	struct StunResumeInput
	{
		bool ActiveAndAlive = false;
		bool Immobilized = false;
		bool HasNavCom = false;
		bool IsPowered = false;
		bool IonBlocked = false;
		bool MissionAllowsMove = false;
		bool IsJumpjet = false;
		bool IsTunnel = false;
		bool LocoIsMoving = false;
		bool DestIsNone = true;
		bool NavDiffersFromDest = false;
	};

	/// <summary>
	/// Chooses how a blocked foot locomotor handles a failed Basic_Path within the same zone.
	/// RetryLater must preserve DestinationCoord so PathDelay expiry retries instead of abandoning the order.
	/// </summary>
	constexpr RetryAction Decide_Retry_Action(
		int try_remaining,
		bool within_close_enough,
		bool allow_close_enough,
		bool tethered)
	{
		if (within_close_enough && allow_close_enough && !tethered) {
			return RetryAction::CloseEnough;
		}
		if (try_remaining > 0) {
			return RetryAction::RetryLater;
		}
		return RetryAction::GiveUp;
	}

	/// <summary>
	/// Reports whether Basic_Path failure within the same zone should leave NavCom,
	/// DestinationCoord, and mission intact so PathDelay retries can run.
	/// </summary>
	constexpr bool Should_Preserve_Order_On_Path_Failure(
		int try_remaining,
		bool same_zone,
		bool harvester_reroute)
	{
		return try_remaining > 0 && same_zone && !harvester_reroute;
	}

	/// <summary>
	/// Reports whether Basic_Path failure already reassigned the object to a live replacement
	/// order (such as AI Where_To_Go or harvester fallback), which callers must preserve.
	/// </summary>
	constexpr bool Was_Rerouted_On_Path_Failure(bool has_nav_com, bool dest_is_valid, bool order_changed)
	{
		return has_nav_com && dest_is_valid && order_changed;
	}

	/// <summary>
	/// Reports whether reaching a cell boundary with a cleared destination may clear NavCom,
	/// vs keeping NavCom intact when EMP stun or unpowered state paused movement mid-step.
	/// </summary>
	constexpr bool Should_Clear_Order_On_Stop(bool has_dest_coord, bool stunned_or_unpowered)
	{
		return has_dest_coord || !stunned_or_unpowered;
	}

	/// <summary>
	/// Reports whether a unit coming out of EMP stun still has an active NavCom order that its
	/// locomotor dropped or ignored while StunDuration > 0.
	/// </summary>
	constexpr bool Should_Resume_After_Stun(StunResumeInput const & in)
	{
		if (!in.ActiveAndAlive || in.Immobilized || !in.HasNavCom || !in.IsPowered || in.IonBlocked) {
			return false;
		}
		if (!in.MissionAllowsMove) {
			return false;
		}
		if (in.IsJumpjet) {
			return !in.LocoIsMoving;
		}
		if (in.IsTunnel) {
			return !in.LocoIsMoving || in.DestIsNone || in.NavDiffersFromDest;
		}
		return !in.LocoIsMoving || in.DestIsNone;
	}
}
