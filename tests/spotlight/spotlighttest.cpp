/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The Light Tower modes a player steps through (spotlight.h): circle, sweep, hold.

#include "spotlight.h"

#include <cstdio>
#include <cstring>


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
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_CIRCLE) == LIGHT_BEHAVIOR_SWEEP, "circle steps to sweep");
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_SWEEP) == LIGHT_BEHAVIOR_HOLD, "sweep steps to hold");
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_HOLD) == LIGHT_BEHAVIOR_CIRCLE, "hold steps back to circle");
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_NONE) < 0, "a light its scenario switched off cannot be changed");
	Check(Spotlight::Next_Mode(LIGHT_BEHAVIOR_FOLLOW) < 0, "follow is never an idle mode to step from");
	Check(Spotlight::Next_Mode(99) < 0, "an unknown behaviour cannot be changed");

	int mode = LIGHT_BEHAVIOR_CIRCLE;
	for (int i = 0; i < 3; i++) {
		mode = Spotlight::Next_Mode(mode);
	}
	Check(mode == LIGHT_BEHAVIOR_CIRCLE, "three clicks come back to the default");

	Check(Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_CIRCLE), "circle is a player mode");
	Check(Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_SWEEP), "sweep is a player mode");
	Check(Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_HOLD), "hold is a player mode");
	Check(!Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_FOLLOW), "follow is not (the light chases by itself)");
	Check(!Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_NONE), "none is not (a player cannot hide the beam)");
	Check(!Spotlight::Is_Player_Mode(LIGHT_BEHAVIOR_COUNT), "an out-of-range value from the network is not");

	Check(Spotlight::State_Word(LIGHT_BEHAVIOR_CIRCLE) == nullptr, "the default mode adds no word to the label");
	Check(Spotlight::State_Word(LIGHT_BEHAVIOR_SWEEP) != nullptr && std::strcmp(Spotlight::State_Word(LIGHT_BEHAVIOR_SWEEP), "sweep") == 0, "sweep reads as (sweep)");
	Check(Spotlight::State_Word(LIGHT_BEHAVIOR_HOLD) != nullptr && std::strcmp(Spotlight::State_Word(LIGHT_BEHAVIOR_HOLD), "hold") == 0, "hold reads as (hold)");

	// The behaviour values travel in saves and in the LIGHT_MODE order: the old ones keep their numbers.
	Check(LIGHT_BEHAVIOR_NONE == 0 && LIGHT_BEHAVIOR_SWEEP == 1 && LIGHT_BEHAVIOR_CIRCLE == 2 && LIGHT_BEHAVIOR_FOLLOW == 3, "the old behaviours keep their numbers");
	Check(LIGHT_BEHAVIOR_HOLD == 4 && LIGHT_BEHAVIOR_COUNT == 5, "hold is added after them");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
