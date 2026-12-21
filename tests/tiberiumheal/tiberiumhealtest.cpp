/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tiberiumheal.h"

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
	using namespace TiberiumHeal;

	Check(Sanitize_Heal_Amount(-1) == USE_DEFAULT_STEP, "-1 maps to default step");
	Check(Sanitize_Heal_Amount(-9) == USE_DEFAULT_STEP, "negative maps to default step");
	Check(Sanitize_Heal_Amount(0) == 0, "zero disables healing");
	Check(Sanitize_Heal_Amount(12) == 12, "positive amount preserved");

	Check(Effective_Heal_Step(false, 20, 5) == 0, "TiberiumHeal=no blocks healing even with HealAmount");
	Check(Effective_Heal_Step(false, USE_DEFAULT_STEP, 5) == 0, "TiberiumHeal=no blocks default healing");
	Check(Effective_Heal_Step(true, 0, 5) == 0, "HealAmount=0 blocks healing");
	Check(Effective_Heal_Step(true, 12, 5) == 12, "positive HealAmount overrides unit Repair_Step");
	Check(Effective_Heal_Step(true, USE_DEFAULT_STEP, 5) == 5, "default step uses unit Repair_Step");
	Check(Effective_Heal_Step(true, USE_DEFAULT_STEP, 0) == 1, "default step enforces minimum of 1");

	Check(!Is_Heal_Tick(0, 0), "zero interval never triggers divide by zero");
	Check(!Is_Heal_Tick(10, -5), "negative interval never triggers");
	Check(Is_Heal_Tick(0, 15), "frame 0 triggers positive interval");
	Check(!Is_Heal_Tick(14, 15), "non-multiple frame does not trigger");
	Check(Is_Heal_Tick(30, 15), "multiple frame triggers");

	Check(Apply_Heal_Step(0, 100, 10) == 0, "dead object does not heal");
	Check(Apply_Heal_Step(100, 100, 10) == 100, "full health object stays at max");
	Check(Apply_Heal_Step(95, 100, 10) == 100, "healing clamps to max strength");
	Check(Apply_Heal_Step(40, 100, 12) == 52, "normal heal step adds HealAmount");
	Check(Apply_Heal_Step(40, 100, 0) == 40, "zero step leaves strength unchanged");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
