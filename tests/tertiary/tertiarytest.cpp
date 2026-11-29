/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The selection rule of the tertiary weapon (tertiary.h).

#include "tertiary.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	using namespace TertiaryWeapon;

	Check(Slot == 3, "the tertiary weapon is slot 3");
	Check(Weight(1.0, true) == 2000 && Weight(1.0, false) == 1000 && Weight(0.0, true) == 0, "weight doubles in range and is zero for no damage");

	// A gun that cannot damage the target never fires.
	Check(!Selected(0, 0, true, false) && !Selected(500, 0, false, false), "no damage means not selected");

	// In range it must beat the weapons already weighed.
	Check(Selected(Weight(0.5, true), Weight(1.0, true), true, true), "in range and stronger than both: selected");
	Check(!Selected(Weight(1.0, true), Weight(1.0, true), true, true), "a tie keeps the primary or secondary");
	Check(!Selected(Weight(1.0, true), Weight(0.5, true), true, true), "in range but weaker: not selected");
	Check(Selected(Weight(1.0, false), Weight(1.0, true), true, true), "in range while the others are out of range: selected");
	Check(Selected(0, Weight(1.0, true), true, true), "in range while the others rearm: selected");

	// Out of range it never beats a weapon that can hurt the target, even one that is rearming.
	Check(!Selected(Weight(0.1, false), Weight(1.0, false), false, true), "out of range does not pull the vehicle in after it");
	Check(!Selected(0, Weight(1.0, false), false, true), "out of range while the others rearm: not selected");
	Check(Selected(0, Weight(1.0, false), false, false), "out of range but nothing else can hurt the target: selected");

	// The independent turret: when it scans, what silences it, when it lets go of a target.
	Check(Scan_Due(false, 0) && !Scan_Due(true, 0) && !Scan_Due(false, 3), "a scan runs with no target and the timer out");
	Check(Scan_Delay(0) >= Scan_Interval && Scan_Delay(7) <= Scan_Interval + 3 && Scan_Delay(1) != Scan_Delay(2), "scan delays are staggered by unit");
	Check(Scan_Delay(5) == Scan_Delay(5), "the delay depends only on the unit id");

	Check(Better_Candidate(5, 4) && !Better_Candidate(4, 4) && Better_Candidate(1, -1), "a tie keeps the first, nearest candidate");

	Check(Operational(STANCE_GUARD, false) && Operational(STANCE_AGGRESSIVE, false) && Operational(STANCE_HOLD_GROUND, false), "guard, aggressive and hold ground let the turret fire");
	Check(!Operational(STANCE_HOLD_FIRE, false), "hold fire silences the turret");
	Check(!Operational(STANCE_GUARD, true), "a disabled unit fires nothing");

	Check(Keeps_Target(true, false, false, true, true), "a live enemy in range is kept");
	Check(!Keeps_Target(false, false, false, true, true), "a dead target is dropped");
	Check(!Keeps_Target(true, true, false, true, true), "a target that became an ally is dropped");
	Check(!Keeps_Target(true, false, true, true, true), "a target that cloaked is dropped");
	Check(!Keeps_Target(true, false, false, false, true), "a target out of range is dropped");
	Check(!Keeps_Target(true, false, false, true, false), "a target the projectile cannot hit is dropped");

	Check(In_Arc(0, 200, 360, false) && In_Arc(0, 128, 400, false), "an arc of 360 covers every bearing");
	Check(In_Arc(0, 128, 90, true), "omni fire covers every bearing");
	Check(In_Arc(0, 0, 90, false) && In_Arc(0, 32, 90, false) && In_Arc(0, 224, 90, false), "a quarter arc covers 45 degrees each side of the facing");
	Check(!In_Arc(0, 33, 90, false) && !In_Arc(0, 223, 90, false) && !In_Arc(0, 128, 90, false), "a quarter arc excludes the rest");
	Check(In_Arc(250, 10, 90, false) && !In_Arc(250, 60, 90, false), "the arc wraps around the top of the circle");
	Check(In_Arc(64, 64 + 64, 180, false) && !In_Arc(64, 64 + 65, 180, false), "a half arc covers 90 degrees each side");

	std::printf(Failures == 0 ? "all passed\n" : "%d failed\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
