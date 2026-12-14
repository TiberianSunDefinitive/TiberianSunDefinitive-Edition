/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Harvester standby vs active collection/unloading predicates and engine idle fade timing (unitactivity.h).

#include "unitactivity.h"

#include <cmath>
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
	using UnitActivity::FADE;
	using UnitActivity::GRACE;
	using UnitActivity::Harvester_Actively_Harvesting;
	using UnitActivity::Harvester_Actively_Unloading;
	using UnitActivity::Level;

	// Actively harvesting requires every condition simultaneously.
	Check(Harvester_Actively_Harvesting(true, MISSION_HARVEST, true, false, 0, false, true, true),
		"stationary harvester with IsHarvesting on resource cell is active");

	Check(!Harvester_Actively_Harvesting(false, MISSION_HARVEST, true, false, 0, false, true, true),
		"non-harvester unit is never actively harvesting");
	Check(!Harvester_Actively_Harvesting(true, MISSION_GUARD, true, false, 0, false, true, true),
		"harvester on guard is not actively harvesting");
	Check(!Harvester_Actively_Harvesting(true, MISSION_ENTER, true, false, 0, false, true, true),
		"harvester entering refinery is not actively harvesting");
	Check(!Harvester_Actively_Harvesting(true, MISSION_UNLOAD, true, false, 0, false, true, true),
		"harvester unloading is not actively harvesting");

	// Standby states inside MISSION_HARVEST: queued in HarvWait, silos full, auto-seek idle, blocked/resting.
	Check(!Harvester_Actively_Harvesting(true, MISSION_HARVEST, false, false, 0, false, true, true),
		"harvester on standby (IsHarvesting false) is silent even on resource");
	Check(!Harvester_Actively_Harvesting(true, MISSION_HARVEST, false, false, 0, false, false, false),
		"harvester queued outside refinery in HarvWait is silent");
	Check(!Harvester_Actively_Harvesting(true, MISSION_HARVEST, false, false, 0, false, true, false),
		"harvester parked with all Tiberium exhausted is silent");

	// Moving between patches even if IsHarvesting stayed true (unit.cpp patch transition).
	Check(!Harvester_Actively_Harvesting(true, MISSION_HARVEST, true, true, 0, false, true, true),
		"harvester with NavCom assigned is not actively harvesting");
	Check(!Harvester_Actively_Harvesting(true, MISSION_HARVEST, true, false, 12, false, true, true),
		"harvester with nonzero speed is not actively harvesting");
	Check(!Harvester_Actively_Harvesting(true, MISSION_HARVEST, true, false, 0, true, true, true),
		"harvester with moving locomotor is not actively harvesting");

	// Full load or empty/non-resource cell stops active harvesting.
	Check(!Harvester_Actively_Harvesting(true, MISSION_HARVEST, true, false, 0, false, false, true),
		"full harvester is not actively harvesting");
	Check(!Harvester_Actively_Harvesting(true, MISSION_HARVEST, true, false, 0, false, true, false),
		"harvester on non-resource or unsolid vein cell is not actively harvesting");

	// Actively unloading requires harvester + MISSION_UNLOAD + IsDumping.
	Check(Harvester_Actively_Unloading(true, MISSION_UNLOAD, true),
		"dumping harvester in MISSION_UNLOAD is actively unloading");
	Check(!Harvester_Actively_Unloading(false, MISSION_UNLOAD, true),
		"non-harvester unloading (e.g. APC) is not harvester unloading");
	Check(!Harvester_Actively_Unloading(true, MISSION_HARVEST, true),
		"harvester outside MISSION_UNLOAD is not actively unloading");
	Check(!Harvester_Actively_Unloading(true, MISSION_UNLOAD, false),
		"harvester turning on dock before IsDumping is not actively unloading");

	// Grace and fade timing for engine idle / headlight level.
	Check(GRACE == TICKS_PER_SECOND * 4 && FADE == TICKS_PER_SECOND,
		"grace is 4 seconds and fade is 1 second");
	Check(Level(-1) == 0.0f, "negative idle reports 0");
	Check(Level(0) == 1.0f && Level(GRACE - 1) == 1.0f && Level(GRACE) == 1.0f,
		"level stays at 1.0 through the grace period");
	float const mid = Level(GRACE + FADE / 2);
	Check(mid > 0.0f && mid < 1.0f, "level eases down during the fade window");
	Check(std::fabs(Level(GRACE + FADE) - 0.0f) < 1e-6f && Level(GRACE + FADE + 30) == 0.0f,
		"level reaches 0.0 once grace plus fade has elapsed");

	bool monotonic = true;
	float prev = Level(0);
	for (long t = 1; t <= GRACE + FADE + 10; t++) {
		float const cur = Level(t);
		if (cur > prev) {
			monotonic = false;
			break;
		}
		prev = cur;
	}
	Check(monotonic, "level never rises while idle increases");

	// Aircraft lights: a landed idle aircraft parks them; any flight, motion, pending move or unload keeps them on.
	using UnitActivity::Aircraft_Lights_Needed;
	Check(!Aircraft_Lights_Needed(false, false, false, false), "landed idle aircraft turns its lights off");
	Check(Aircraft_Lights_Needed(true, false, false, false), "hovering aircraft keeps its lights on");
	Check(Aircraft_Lights_Needed(false, true, false, false), "aircraft taking off or taxiing keeps its lights on");
	Check(Aircraft_Lights_Needed(false, false, true, false), "landed aircraft with a pending move keeps its lights on");
	Check(Aircraft_Lights_Needed(false, false, false, true), "landed transport unloading keeps its lights on");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
