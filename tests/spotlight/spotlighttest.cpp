/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The Light Tower modes a player steps through (spotlight.h): 360 (circle), four cardinal sweeps, stop (hold).

#include "spotlight.h"

#include <cstdio>
#include <cstring>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-68s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool Same_Word(char const * actual, char const * expected)
{
	if (expected == nullptr) {
		return(actual == nullptr);
	}
	return(actual != nullptr && std::strcmp(actual, expected) == 0);
}

}


int main()
{
	// 6-mode player cycle: circle -> sweep north -> sweep east -> sweep south -> sweep west -> stop -> circle.
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_CIRCLE) == LIGHT_BEHAVIOR_SWEEP_NORTH, "circle steps to sweep north");
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_SWEEP_NORTH) == LIGHT_BEHAVIOR_SWEEP_EAST, "sweep north steps to sweep east");
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_SWEEP_EAST) == LIGHT_BEHAVIOR_SWEEP_SOUTH, "sweep east steps to sweep south");
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_SWEEP_SOUTH) == LIGHT_BEHAVIOR_SWEEP_WEST, "sweep south steps to sweep west");
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_SWEEP_WEST) == LIGHT_BEHAVIOR_HOLD, "sweep west steps to stop (hold)");
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_HOLD) == LIGHT_BEHAVIOR_CIRCLE, "stop (hold) steps back to circle");

	// Legacy sweep steps cleanly into the new cycle.
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_SWEEP) == LIGHT_BEHAVIOR_SWEEP_NORTH, "legacy sweep steps into sweep north");

	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_NONE) < 0, "a light its scenario switched off cannot be changed");
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_FOLLOW) < 0, "follow is never an idle mode to step from");
	Check(Spotlight::Next_Mode(99) < 0 && Spotlight::Next_Mode(-1) < 0, "an unknown behaviour cannot be changed");

	int mode = LIGHT_BEHAVIOR_CIRCLE;
	for (int i = 0; i < 6; i++) {
		mode = Spotlight::Next_Mode(mode);
	}
	Check(mode == LIGHT_BEHAVIOR_CIRCLE, "six clicks come back to the default circle");

	Check(Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_CIRCLE), "circle is a player mode");
	Check(Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_SWEEP_NORTH), "sweep north is a player mode");
	Check(Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_SWEEP_EAST), "sweep east is a player mode");
	Check(Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_SWEEP_SOUTH), "sweep south is a player mode");
	Check(Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_SWEEP_WEST), "sweep west is a player mode");
	Check(Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_HOLD), "hold (stop) is a player mode");
	Check(!Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_SWEEP), "legacy sweep is not a direct player mode");
	Check(!Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_FOLLOW), "follow is not (the light chases by itself)");
	Check(!Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_NONE), "none is not (a player cannot hide the beam)");
	Check(!Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_COUNT) && !Spotlight::Is_Player_Mode(-1), "out-of-range values are not player modes");

	Check(Spotlight::Can_Step_From(LIGHT_BEHAVIOR_CIRCLE)
		&& Spotlight::Can_Step_From(LIGHT_BEHAVIOR_SWEEP_NORTH)
		&& Spotlight::Can_Step_From(LIGHT_BEHAVIOR_SWEEP_EAST)
		&& Spotlight::Can_Step_From(LIGHT_BEHAVIOR_SWEEP_SOUTH)
		&& Spotlight::Can_Step_From(LIGHT_BEHAVIOR_SWEEP_WEST)
		&& Spotlight::Can_Step_From(LIGHT_BEHAVIOR_HOLD)
		&& Spotlight::Can_Step_From(LIGHT_BEHAVIOR_SWEEP), "all six player modes plus legacy sweep can step");
	Check(!Spotlight::Can_Step_From(LIGHT_BEHAVIOR_NONE)
		&& !Spotlight::Can_Step_From(LIGHT_BEHAVIOR_FOLLOW)
		&& !Spotlight::Can_Step_From(LIGHT_BEHAVIOR_COUNT), "none, follow and out-of-range cannot step");

	Check(Spotlight::Is_Sweep(LIGHT_BEHAVIOR_SWEEP)
		&& Spotlight::Is_Sweep(LIGHT_BEHAVIOR_SWEEP_NORTH)
		&& Spotlight::Is_Sweep(LIGHT_BEHAVIOR_SWEEP_EAST)
		&& Spotlight::Is_Sweep(LIGHT_BEHAVIOR_SWEEP_SOUTH)
		&& Spotlight::Is_Sweep(LIGHT_BEHAVIOR_SWEEP_WEST), "Is_Sweep matches legacy sweep and all four cardinals");
	Check(!Spotlight::Is_Sweep(LIGHT_BEHAVIOR_NONE)
		&& !Spotlight::Is_Sweep(LIGHT_BEHAVIOR_CIRCLE)
		&& !Spotlight::Is_Sweep(LIGHT_BEHAVIOR_FOLLOW)
		&& !Spotlight::Is_Sweep(LIGHT_BEHAVIOR_HOLD)
		&& !Spotlight::Is_Sweep(LIGHT_BEHAVIOR_COUNT), "Is_Sweep rejects non-sweep behaviours");

	Check(Spotlight::Sweep_Dir256(LIGHT_BEHAVIOR_SWEEP_NORTH) == 224, "sweep north aims screen up (DIR_NW = 224)");
	Check(Spotlight::Sweep_Dir256(LIGHT_BEHAVIOR_SWEEP_EAST) == 32, "sweep east aims screen right (DIR_NE = 32)");
	Check(Spotlight::Sweep_Dir256(LIGHT_BEHAVIOR_SWEEP_SOUTH) == 96, "sweep south aims screen down (DIR_SE = 96)");
	Check(Spotlight::Sweep_Dir256(LIGHT_BEHAVIOR_SWEEP_WEST) == 160, "sweep west aims screen left (DIR_SW = 160)");
	Check(Spotlight::Sweep_Dir256(LIGHT_BEHAVIOR_SWEEP) == -1
		&& Spotlight::Sweep_Dir256(LIGHT_BEHAVIOR_CIRCLE) == -1
		&& Spotlight::Sweep_Dir256(LIGHT_BEHAVIOR_HOLD) == -1
		&& Spotlight::Sweep_Dir256(LIGHT_BEHAVIOR_COUNT) == -1, "non-cardinal modes return -1 direction");

	Check(Same_Word(Spotlight::State_Word(LIGHT_BEHAVIOR_CIRCLE), nullptr), "the default mode adds no word to the label");
	Check(Same_Word(Spotlight::State_Word(LIGHT_BEHAVIOR_SWEEP), "sweep"), "legacy sweep reads as (sweep)");
	Check(Same_Word(Spotlight::State_Word(LIGHT_BEHAVIOR_SWEEP_NORTH), "sweep north"), "sweep north reads as (sweep north)");
	Check(Same_Word(Spotlight::State_Word(LIGHT_BEHAVIOR_SWEEP_EAST), "sweep east"), "sweep east reads as (sweep east)");
	Check(Same_Word(Spotlight::State_Word(LIGHT_BEHAVIOR_SWEEP_SOUTH), "sweep south"), "sweep south reads as (sweep south)");
	Check(Same_Word(Spotlight::State_Word(LIGHT_BEHAVIOR_SWEEP_WEST), "sweep west"), "sweep west reads as (sweep west)");
	Check(Same_Word(Spotlight::State_Word(LIGHT_BEHAVIOR_HOLD), "stop"), "hold reads as (stop)");
	Check(Same_Word(Spotlight::State_Word(LIGHT_BEHAVIOR_NONE), nullptr)
		&& Same_Word(Spotlight::State_Word(LIGHT_BEHAVIOR_FOLLOW), nullptr), "none and follow add no word");

	// The behaviour values travel in saves and in the LIGHT_MODE order: 0..4 keep their numbers and 5..8 follow.
	Check(LIGHT_BEHAVIOR_NONE == 0 && LIGHT_BEHAVIOR_SWEEP == 1 && LIGHT_BEHAVIOR_CIRCLE == 2
		&& LIGHT_BEHAVIOR_FOLLOW == 3 && LIGHT_BEHAVIOR_HOLD == 4, "behaviours 0..4 keep their numbers");
	Check(LIGHT_BEHAVIOR_SWEEP_NORTH == 5 && LIGHT_BEHAVIOR_SWEEP_EAST == 6
		&& LIGHT_BEHAVIOR_SWEEP_SOUTH == 7 && LIGHT_BEHAVIOR_SWEEP_WEST == 8
		&& LIGHT_BEHAVIOR_COUNT == 9, "cardinal sweeps are 5..8 and count is 9");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
