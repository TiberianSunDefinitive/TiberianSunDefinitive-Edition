/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A vehicle chasing a moving target keeps its speed (chasemomentum.h).

#include "chasemomentum.h"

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
	using namespace ChaseMomentum;

	Check(Keeps_Speed(true, false), "a chaser after a moving target out of range does not brake for its spot");
	Check(!Keeps_Speed(true, true), "once the target is in range it brakes and stops to fire");
	Check(!Keeps_Speed(false, false), "a target that stands still: it brakes for its spot as before");

	Check(Replan_Near_Spot(true, 1, 400, 500, true), "near its spot with the target gone on: a fresh spot now");
	Check(!Replan_Near_Spot(true, 0, 400, 500, true), "the target still in the same cell: the spot stands");
	Check(!Replan_Near_Spot(true, 3, 500, 500, true) && !Replan_Near_Spot(true, 3, 900, 500, true), "far from the spot: no early replan");
	Check(!Replan_Near_Spot(true, 3, 100, 500, false), "a target that stopped: the spot stands");
	Check(!Replan_Near_Spot(false, 1, 400, 500, true), "infantry or an aircraft keeps the throttled replan only");

	Check(Resume_Speed(0.3, false) == 1.0, "a new destination after a stop order lifts the crawl to full speed");
	Check(Resume_Speed(0.3, true) == 0.75, "a damaged vehicle resumes at its three-quarter speed");
	Check(Resume_Speed(1.0, false) == 1.0 && Resume_Speed(1.2, false) == 1.2, "a speed already at cruise is kept");

	return(Failures == 0 ? 0 : 1);
}
