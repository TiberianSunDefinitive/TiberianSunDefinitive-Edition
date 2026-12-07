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

	Check(Adjacent_Sensor_Blocks_Recloak(true, true, false, true, false),
		"adjacent non-allied IsScanner unit blocks recloak");
	Check(Adjacent_Sensor_Blocks_Recloak(true, true, false, false, true),
		"adjacent non-allied ABILITY_SENSORS unit blocks recloak");
	Check(!Adjacent_Sensor_Blocks_Recloak(true, true, true, true, true),
		"adjacent allied sensor does not block recloak");
	Check(!Adjacent_Sensor_Blocks_Recloak(true, true, false, false, false),
		"adjacent enemy without sensors does not block recloak");
	Check(!Adjacent_Sensor_Blocks_Recloak(false, false, false, true, true),
		"empty adjacent cell does not block recloak");
	Check(!Adjacent_Sensor_Blocks_Recloak(true, false, false, true, true),
		"null house techno is handled safely");

	return(Failures == 0 ? 0 : 1);
}
