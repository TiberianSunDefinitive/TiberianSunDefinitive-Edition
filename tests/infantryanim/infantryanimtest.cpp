/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// An airborne jumpjet soldier must show the hover or fly sequence, never a ground pose.

#include "infantryanim.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}


int main()
{
	using namespace InfantryAnim;

	Check(Airborne_Pose(DO_STAND_READY, true, false, 0.0) == DO_HOVER, "hovering soldier standing -> hover");
	Check(Airborne_Pose(DO_WALK, true, false, 1.0) == DO_FLY, "fast soldier walking -> fly");
	Check(Airborne_Pose(DO_IDLE1, true, false, 0.0) == DO_HOVER, "idle animation in the air -> hover");
	Check(Airborne_Pose(DO_HOVER, true, false, 0.0) == DO_NOTHING, "already hovering is left alone");
	Check(Airborne_Pose(DO_HOVER, true, false, 1.0) == DO_FLY, "hover speeds up to fly");
	Check(Airborne_Pose(DO_STAND_READY, false, false, 0.0) == DO_NOTHING, "grounded soldier is left alone");
	Check(Airborne_Pose(DO_STAND_READY, true, true, 0.0) == DO_NOTHING, "firing soldier is left alone");
	Check(Airborne_Pose(DO_FIREFLY, true, false, 0.0) == DO_NOTHING, "fire sequence is not interrupted");
	Check(Airborne_Pose(DO_GET_UP, true, false, 0.0) == DO_NOTHING, "takeoff brace is not interrupted");
	Check(Airborne_Pose(DO_LIE_DOWN, true, false, 0.0) == DO_NOTHING, "landing brace is not interrupted");
	Check(Airborne_Pose(DO_TUMBLE, true, false, 0.0) == DO_NOTHING, "tumbling death is not interrupted");
	Check(Airborne_Pose(DO_GUN_DEATH, true, false, 0.0) == DO_NOTHING, "death is not interrupted");
	Check(Airborne_Pose(DO_NOTHING, true, false, 0.0) == DO_HOVER, "no sequence in the air -> hover");

	Check(Sequence_End_Pose(false, true, true, 1.0, false) == DO_STAND_READY, "webbed soldier rests instead of walking");
	Check(Sequence_End_Pose(false, true, false, 0.0, true) == DO_PRONE, "webbed prone soldier stays prone");
	Check(Sequence_End_Pose(false, false, true, 1.0, false) == DO_WALK, "moving soldier walks on");
	Check(Sequence_End_Pose(false, false, true, 1.0, true) == DO_CRAWL, "moving prone soldier crawls on");
	Check(Sequence_End_Pose(true, false, false, 0.0, false) == DO_HOVER, "airborne soldier hovers");

	Check(Fire_Pose(true, false) == DO_FIREFLY, "airborne jumpjet fires with firefly");
	Check(Fire_Pose(true, true) == DO_FIREFLY, "airborne jumpjet stays firefly regardless of prone flag");
	Check(Fire_Pose(false, false) == DO_FIRE_WEAPON, "grounded jumpjet fires standing pose");
	Check(Fire_Pose(false, true) == DO_FIRE_PRONE, "grounded prone soldier fires prone pose");

	Check(Ready_Pose(true, false) == DO_HOVER, "airborne jumpjet returns to hover");
	Check(Ready_Pose(true, true) == DO_HOVER, "airborne jumpjet does not drop to prone");
	Check(Ready_Pose(false, false) == DO_STAND_READY, "grounded soldier returns to stand ready");
	Check(Ready_Pose(false, true) == DO_PRONE, "grounded prone soldier returns to prone");

	Check(!Jumpjet_Faces_Target(true, true, false), "a travelling jumpjet with a target behind it is drawn along its flight");
	Check(Jumpjet_Faces_Target(true, true, true), "a travelling jumpjet that fires faces its target");
	Check(Jumpjet_Faces_Target(true, false, false), "a hovering jumpjet faces its target");
	Check(!Jumpjet_Faces_Target(false, false, false), "a jumpjet without a target uses its own facing");

	Watch w;
	Check(!Step(w, DO_FIRE_WEAPON, false, false, 100, 300), "a new sequence starts the clock");
	Check(!Step(w, DO_FIRE_WEAPON, false, false, 399, 300), "not reported before the limit");
	Check(Step(w, DO_FIRE_WEAPON, false, false, 400, 300), "reported at the limit");
	Check(!Step(w, DO_FIRE_WEAPON, false, false, 900, 300), "reported only once");
	Check(!Step(w, DO_STAND_READY, false, false, 901, 300), "a rest pose clears the watch");
	Check(!Step(w, DO_WALK, true, false, 5000, 300) && !Step(w, DO_WALK, true, false, 9000, 300), "a long walk is not stuck");
	Check(!Step(w, DO_STRUGGLE, false, true, 5000, 300) && !Step(w, DO_STRUGGLE, false, true, 9000, 300), "a web struggle is not stuck");
	Check(!Step(w, DO_WALK, false, false, 10000, 300) && Step(w, DO_WALK, false, false, 10300, 300), "walking in place is stuck");

	return Failures == 0 ? 0 : 1;
}
