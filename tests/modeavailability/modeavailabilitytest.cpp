/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which modes are offered, and where a stale mode index lands.

#include "modeavailability.h"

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
	Check(ModeAvailability::Is_Offered(false, false), "an ordinary mode is offered with the switch off");
	Check(ModeAvailability::Is_Offered(false, true), "an ordinary mode is offered with the switch on");
	Check(!ModeAvailability::Is_Offered(true, false), "Tacitus Fragments is hidden while disabled");
	Check(ModeAvailability::Is_Offered(true, true), "Tacitus Fragments is offered when enabled");

	Check(ModeAvailability::Valid_Index(5, 17) == 5, "an index in range is kept");
	Check(ModeAvailability::Valid_Index(0, 17) == 0, "the standard game is kept");
	Check(ModeAvailability::Valid_Index(17, 17) == 0, "an index past the list falls back to the standard game");
	Check(ModeAvailability::Valid_Index(18, 17) == 0, "a retired Sniper Arena index falls back");
	Check(ModeAvailability::Valid_Index(-1, 17) == 0, "a missing mode (-1) falls back");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
