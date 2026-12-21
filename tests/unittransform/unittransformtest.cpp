/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "unittransform.h"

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
	using namespace UnitTransform;

	Check(!Uses_Transform(false, false), "no deploy or transform skips transform");
	Check(!Uses_Transform(true, true), "DeploysInto takes priority over TransformsInto");
	Check(Uses_Transform(false, true), "TransformsInto without DeploysInto uses transform");

	Check(Has_Enough_Charge(false, 0, 100), "unrequired charge allows zero");
	Check(!Has_Enough_Charge(true, 99, 100), "required charge refuses partial charge");
	Check(Has_Enough_Charge(true, 100, 100), "required charge accepts exact full charge");
	Check(Has_Enough_Charge(true, 120, 100), "required charge accepts above full charge");
	Check(Has_Enough_Charge(true, 0, 0), "required charge with zero max allows zero");

	Check(Can_Transform_Now(false, true, true, 100, 100, false, false), "charged unblocked unit can transform");
	Check(!Can_Transform_Now(false, true, true, 50, 100, false, false), "undercharged unit cannot transform");
	Check(!Can_Transform_Now(false, true, false, 100, 100, true, false), "immobilized unit cannot transform");
	Check(!Can_Transform_Now(false, true, false, 100, 100, false, true), "unit in tube cannot transform");
	Check(!Can_Transform_Now(true, true, false, 100, 100, false, false), "DeploysInto blocks transform path");

	Check(Self_Action(false, false, false, 0, 0, false) == CursorResult::None, "non-transform cursor is None");
	Check(Self_Action(true, true, false, 0, 0, false) == CursorResult::None, "DeploysInto skips transform cursor");
	Check(Self_Action(false, true, true, 50, 100, false) == CursorResult::NoDeploy, "undercharged cursor is NoDeploy");
	Check(Self_Action(false, true, false, 100, 100, true) == CursorResult::NoDeploy, "immobilized cursor is NoDeploy");
	Check(Self_Action(false, true, true, 100, 100, false) == CursorResult::Deploy, "ready transform cursor is Deploy");

	Check(Transferred_Strength(0.5, 400) == 200, "strength scales by health ratio");
	Check(Transferred_Strength(0.0, 400) == 1, "strength clamps minimum to 1");
	Check(Transferred_Strength(1.5, 400) == 400, "strength clamps maximum to new max");
	Check(Transferred_Strength(0.5, 0) == 1, "zero max strength clamps safely to 1");

	Check(Transferred_Ammo(5, -1) == -1, "unlimited target ammo returns -1");
	Check(Transferred_Ammo(5, 3) == 3, "ammo clamps down to new max");
	Check(Transferred_Ammo(2, 6) == 2, "ammo keeps value within range");
	Check(Transferred_Ammo(-2, 6) == 0, "negative ammo clamps to 0");

	Check(Effective_Build_Count(2, true, 3, true, false, 5) == 5, "DeploysInto counts building, not TransformsInto");
	Check(Effective_Build_Count(2, false, 0, true, false, 4) == 6, "TransformsInto adds transformed unit count");
	Check(Effective_Build_Count(2, false, 0, true, true, 2) == 2, "self-transform does not double count");
	Check(Effective_Build_Count(2, false, 0, false, false, 9) == 2, "plain unit uses base count");

	Check(Should_Carry_Target(true, true, false, true, true), "valid active target transfers");
	Check(!Should_Carry_Target(false, true, false, true, true), "missing target does not transfer");
	Check(!Should_Carry_Target(true, false, false, true, true), "inactive target does not transfer");
	Check(!Should_Carry_Target(true, true, true, true, true), "limbo target does not transfer");
	Check(!Should_Carry_Target(true, true, false, false, true), "unarmed target form drops target");
	Check(!Should_Carry_Target(true, true, false, true, false), "illegal target for new form drops target");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
