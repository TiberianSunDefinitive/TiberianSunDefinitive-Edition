/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The double click guard of super weapon aiming (superaim.h).

#include "superaim.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Stray(unsigned int pick, unsigned int press, unsigned int release)
{
	SuperAim::Guard guard;
	guard.Pick(pick);
	guard.Press(press);
	return(guard.Is_Stray(release, 500));
}

int main()
{
	Check(Stray(1000, 1120, 1200), "a double click does not fire");
	Check(Stray(1000, 1499, 1580), "a slow double click let go after the double click time does not fire");
	Check(!Stray(1000, 1500, 1560), "a click after the double click time fires");
	Check(!Stray(1000, 1120, 1120 + SuperAim::HOLD_MS), "an early click that is held fires");
	Check(Stray(1000, 1120, 1119 + SuperAim::HOLD_MS), "a hold a moment too short does not fire");
	Check(Stray(1000, 980, 1060), "a click stamped before a slow frame noted the pick does not fire");
	Check(Stray(0xFFFFFFF0u, 0x20u, 0x60u), "the guard holds across the clock's wrap");
	Check(!Stray(0xFFFFFFF0u, 0x300u, 0x340u), "and ends across it");

	SuperAim::Guard guard;
	guard.Press(10);
	Check(!guard.Is_Stray(20, 500), "a weapon picked with a key fires at once");
	guard.Pick(1000);
	Check(guard.Is_Stray(1100, 500), "a press from before the pick is not counted");
	guard.Pick(1300);
	Check(guard.Is_Stray(1600, 500), "picking again starts the time again");
	guard.Clear();
	Check(!guard.Is_Stray(1310, 500), "a cleared guard turns nothing away");
	return(Failures == 0 ? 0 : 1);
}
