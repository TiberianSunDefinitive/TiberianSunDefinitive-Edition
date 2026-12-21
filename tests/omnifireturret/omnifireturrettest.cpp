/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "omnifireturret.h"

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
	Check(OmniFireTurret::Should_Rotate_For_Target(false), "regular weapon rotates toward target");
	Check(!OmniFireTurret::Should_Rotate_For_Target(true), "omnifire weapon does not rotate toward target");

	Check(!OmniFireTurret::Should_Hold_Turret_On_Target(false, false), "no target does not hold turret for regular weapon");
	Check(!OmniFireTurret::Should_Hold_Turret_On_Target(false, true), "no target does not hold turret for omnifire weapon");
	Check(OmniFireTurret::Should_Hold_Turret_On_Target(true, false), "regular weapon holds turret on target");
	Check(!OmniFireTurret::Should_Hold_Turret_On_Target(true, true), "omnifire weapon releases turret to hull/nav facing");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
