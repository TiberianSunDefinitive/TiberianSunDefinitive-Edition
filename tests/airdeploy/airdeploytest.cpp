/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "airdeploy.h"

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
	Check(!AirDeploy::Allows_Aircraft_Can_Deploy_Now(false, 0, 0), "non-transport non-carryall aircraft cannot deploy");
	Check(!AirDeploy::Allows_Aircraft_Can_Deploy_Now(false, 1, 0), "empty passenger aircraft cannot deploy");
	Check(AirDeploy::Allows_Aircraft_Can_Deploy_Now(false, 1, 1), "loaded passenger aircraft can deploy");
	Check(!AirDeploy::Allows_Aircraft_Can_Deploy_Now(true, 0, 0), "empty carryall cannot deploy");
	Check(AirDeploy::Allows_Aircraft_Can_Deploy_Now(true, 0, 1), "loaded carryall can deploy even without passenger slots");
	Check(AirDeploy::Allows_Aircraft_Can_Deploy_Now(true, 5, 2), "loaded carryall with passenger slots can deploy");
	Check(!AirDeploy::Allows_Aircraft_Can_Deploy_Now(false, -1, 1), "negative passenger count does not allow deploy");
	Check(!AirDeploy::Allows_Aircraft_Can_Deploy_Now(false, 5, 1, true, true), "loaded passenger aircraft landed on a structure cannot deploy");
	Check(AirDeploy::Allows_Aircraft_Can_Deploy_Now(false, 5, 1, false, true), "loaded passenger aircraft flying over a structure can deploy");
	Check(!AirDeploy::Allows_Aircraft_Can_Deploy_Now(true, 0, 1, true, true), "loaded carryall landed on a structure cannot deploy");
	Check(AirDeploy::Allows_Aircraft_Can_Deploy_Now(true, 0, 1, false, true), "loaded carryall flying over a structure can deploy");
	Check(!AirDeploy::Allows_Aircraft_Can_Deploy_Now(true, 0, 1, false, false, false), "loaded carryall over impassable cell (e.g. tank over water) cannot deploy");
	Check(AirDeploy::Allows_Aircraft_Can_Deploy_Now(true, 0, 1, false, false, true), "loaded carryall over passable water cell (e.g. APC/HVR) can deploy");
	Check(AirDeploy::Allows_Aircraft_Can_Deploy_Now(false, 5, 1, false, false, false), "passenger aircraft ignores carryall drop_cell_passable flag");

	Check(AirDeploy::Allows_Deploy_Event(false, false, false, 0), "non-aircraft bypasses aircraft deploy gate");
	Check(!AirDeploy::Allows_Deploy_Event(true, false, false, 0), "empty combat aircraft rejected");
	Check(!AirDeploy::Allows_Deploy_Event(true, false, false, 2), "non-transport non-carryall with cargo still rejected");
	Check(!AirDeploy::Allows_Deploy_Event(true, true, false, 0), "empty passenger aircraft rejected");
	Check(AirDeploy::Allows_Deploy_Event(true, true, false, 1), "loaded passenger aircraft allowed");
	Check(!AirDeploy::Allows_Deploy_Event(true, false, true, 0), "empty carryall rejected");
	Check(AirDeploy::Allows_Deploy_Event(true, false, true, 1), "loaded carryall allowed");
	Check(!AirDeploy::Allows_Deploy_Event(true, true, true, -1), "negative cargo count rejected");
	Check(!AirDeploy::Allows_Deploy_Event(true, true, false, 1, true, true), "deploy event rejects aircraft landed on a structure");
	Check(AirDeploy::Allows_Deploy_Event(true, true, false, 1, false, true), "deploy event accepts airborne aircraft over a structure");
	Check(!AirDeploy::Allows_Deploy_Event(true, false, true, 1, false, false, false), "deploy event rejects carryall over impassable cell");
	Check(AirDeploy::Allows_Deploy_Event(true, false, true, 1, false, false, true), "deploy event accepts carryall over passable water cell");
	Check(AirDeploy::Allows_Deploy_Event(false, false, true, 1, false, false, false), "non-aircraft bypasses drop_cell_passable gate");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
