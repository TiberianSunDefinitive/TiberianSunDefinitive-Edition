/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks when the picture sequence of an animated terrain type starts again.

#include "terrainanim.h"

#include <cstdio>

using namespace TerrainAnim;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}


/// <summary>
/// Runs a sequence the way the terrain object does, one step at a time.
/// </summary>
/// <returns>The highest frame that was drawn.</returns>
int Highest_Frame(int stage, int frames, int steps)
{
	int highest = 0;
	for (int step = 0; step < steps; step++) {
		stage++;
		if (Is_Cycle_Over(stage, frames)) stage = 0;
		if (stage > highest) highest = stage;
	}
	return(highest);
}

}


int main()
{
	Check(!Is_Cycle_Over(0, 32) && !Is_Cycle_Over(15, 32), "every picture of the first half is shown");
	Check(Is_Cycle_Over(16, 32), "the shadows of the second half are no pictures");
	Check(Is_Cycle_Over(4000, 32), "a sequence that ran out long ago starts again");
	Check(Highest_Frame(0, 32, 1000) == 15, "a vent of 32 frames shows its sixteen pictures over and over");
	Check(Highest_Frame(4000, 32, 1000) == 15, "so does one from a game saved after it had run out");
	Check(!Is_Cycle_Over(0, 1) && Is_Cycle_Over(1, 1), "a file with one frame shows that one");
	Check(!Is_Cycle_Over(0, 0) && Is_Cycle_Over(1, 0), "an empty file never counts on");
	Check(!Is_Cycle_Over(2, 7) && Is_Cycle_Over(3, 7), "an odd frame is left to the shadows");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
