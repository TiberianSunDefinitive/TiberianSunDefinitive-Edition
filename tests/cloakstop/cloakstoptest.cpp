/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "cloakrules.h"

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

} // namespace


int main()
{
	using namespace CloakRules;

	// Foot_Allowed_To_Recloak uses Locomotion->Is_Moving() rather than Is_Moving_Now().
	Check(Foot_Allowed_To_Recloak(true, false, true), "without CloakStop, moving unit may recloak");
	Check(!Foot_Allowed_To_Recloak(true, true, true), "with CloakStop, moving unit cannot recloak even between cells");
	Check(Foot_Allowed_To_Recloak(true, true, false), "with CloakStop, stopped unit may recloak");
	Check(!Foot_Allowed_To_Recloak(false, true, false), "base recloak denial blocks stopped unit too");

	// Should_Uncloak applies consistently without a Rulesets::Is_Definitive gate.
	Check(Techno_Should_Uncloak(false, false, false, false), "moving CloakStop unit uncloaks outside cloak field");
	Check(!Techno_Should_Uncloak(false, false, false, true), "unit inside cloak generator field stays cloaked");
	Check(!Techno_Should_Uncloak(false, false, true, false), "veterancy ABILITY_CLOAK keeps cloak");
	Check(Techno_Should_Uncloak(true, true, false, false), "immobilized unit uncloaks outside cloak field");
	Check(!Techno_Should_Uncloak(true, false, false, false), "allowed, mobile unit stays cloaked");

	return(Failures == 0 ? 0 : 1);
}
