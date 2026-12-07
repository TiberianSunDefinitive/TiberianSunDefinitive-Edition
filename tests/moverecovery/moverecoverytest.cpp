/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "moverecovery.h"

#include <cstdio>

namespace
{
	int Failures = 0;

	void Check(bool condition, char const * what)
	{
		std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
		if (!condition) {
			Failures++;
		}
	}

	MoveRecovery::StunResumeInput Base_Stun_Input()
	{
		MoveRecovery::StunResumeInput in;
		in.ActiveAndAlive = true;
		in.Immobilized = false;
		in.HasNavCom = true;
		in.IsPowered = true;
		in.IonBlocked = false;
		in.MissionAllowsMove = true;
		in.IsJumpjet = false;
		in.IsTunnel = false;
		in.LocoIsMoving = false;
		in.DestIsNone = true;
		in.NavDiffersFromDest = true;
		return in;
	}
}

int main()
{
	using MoveRecovery::Decide_Retry_Action;
	using MoveRecovery::RetryAction;
	using MoveRecovery::Should_Clear_Order_On_Stop;
	using MoveRecovery::Should_Preserve_Order_On_Path_Failure;
	using MoveRecovery::Should_Resume_After_Stun;
	using MoveRecovery::StunResumeInput;
	using MoveRecovery::Was_Rerouted_On_Path_Failure;

	// Transient path failures must preserve DestinationCoord and Basic_Path order while retries remain.
	Check(Should_Preserve_Order_On_Path_Failure(10, true, false),
		"Basic_Path preserves order while retries remain in same zone");
	Check(!Should_Preserve_Order_On_Path_Failure(0, true, false),
		"Basic_Path aborts order once retries reach zero");
	Check(!Should_Preserve_Order_On_Path_Failure(10, false, false),
		"Basic_Path aborts order across disconnected zones");
	Check(!Should_Preserve_Order_On_Path_Failure(10, true, true),
		"Basic_Path lets harvester reroute immediately instead of waiting");
	Check(Was_Rerouted_On_Path_Failure(true, true, true),
		"locomotors preserve replacement order assigned inside Basic_Path");
	Check(!Was_Rerouted_On_Path_Failure(true, false, true),
		"adjacent stop clearing DestinationCoord is not treated as a reroute");
	Check(!Was_Rerouted_On_Path_Failure(false, true, true),
		"cleared NavCom is not treated as a live reroute");
	Check(!Was_Rerouted_On_Path_Failure(true, true, false),
		"unchanged NavCom and DestinationCoord stays on normal retry path");
	Check(!Should_Clear_Order_On_Stop(false, true),
		"mid-step EMP stun keeps NavCom when DestinationCoord was cleared");
	Check(Should_Clear_Order_On_Stop(false, false),
		"normal non-stunned stop with cleared DestinationCoord clears NavCom");
	Check(Should_Clear_Order_On_Stop(true, false),
		"normal arrival with active DestinationCoord advances/clears NavCom");

	Check(Decide_Retry_Action(10, false, true, false) == RetryAction::RetryLater,
		"blocked path with retries remaining chooses RetryLater");
	Check(Decide_Retry_Action(1, false, true, false) == RetryAction::RetryLater,
		"last retry remaining chooses RetryLater");
	Check(Decide_Retry_Action(0, false, true, false) == RetryAction::GiveUp,
		"zero retries remaining chooses GiveUp");
	Check(Decide_Retry_Action(5, true, true, false) == RetryAction::CloseEnough,
		"within close-enough distance on allowed mission chooses CloseEnough");
	Check(Decide_Retry_Action(5, true, false, false) == RetryAction::RetryLater,
		"close-enough disallowed on priority mission keeps retrying");
	Check(Decide_Retry_Action(5, true, true, true) == RetryAction::RetryLater,
		"tethered unit ignores close-enough and retries");
	Check(Decide_Retry_Action(0, true, true, true) == RetryAction::GiveUp,
		"tethered unit with zero retries gives up");

	// EMP stun expiry recovery decisions.
	{
		StunResumeInput in = Base_Stun_Input();
		Check(Should_Resume_After_Stun(in), "idle unstunned unit with NavCom resumes");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.LocoIsMoving = true;
		in.DestIsNone = true;
		Check(Should_Resume_After_Stun(in),
			"mid-step unit whose DestinationCoord was cleared by Stop_Moving resumes");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.LocoIsMoving = true;
		in.DestIsNone = false;
		Check(!Should_Resume_After_Stun(in),
			"unit that already holds a destination does not re-issue Move_To");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.HasNavCom = false;
		Check(!Should_Resume_After_Stun(in), "unit without NavCom stays idle");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.Immobilized = true;
		Check(!Should_Resume_After_Stun(in), "still-immobilized unit does not resume");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.IonBlocked = true;
		Check(!Should_Resume_After_Stun(in), "ion-sensitive unit during ion storm waits");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.IsPowered = false;
		Check(!Should_Resume_After_Stun(in), "unpowered locomotor does not resume");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.MissionAllowsMove = false;
		Check(!Should_Resume_After_Stun(in), "guard/sleep/unload mission stays put");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.IsJumpjet = true;
		in.LocoIsMoving = true;
		Check(!Should_Resume_After_Stun(in), "airborne jumpjet does not re-pick nearby cell");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.IsJumpjet = true;
		in.LocoIsMoving = false;
		Check(Should_Resume_After_Stun(in), "grounded jumpjet with NavCom takes off");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.IsTunnel = true;
		in.LocoIsMoving = true;
		in.DestIsNone = false;
		in.NavDiffersFromDest = true;
		Check(Should_Resume_After_Stun(in),
			"subterranean unit forced to nearby surface cell by Stop_Moving retargets NavCom");
	}
	{
		StunResumeInput in = Base_Stun_Input();
		in.IsTunnel = true;
		in.LocoIsMoving = true;
		in.DestIsNone = false;
		in.NavDiffersFromDest = false;
		Check(!Should_Resume_After_Stun(in),
			"subterranean unit already heading to NavCom cell does not restart dig");
	}

	std::printf("Failures: %d\n", Failures);
	return Failures == 0 ? 0 : 1;
}
