/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies the generator's size steps: which of them a cell grid holds, how a setting is clamped, and
// that content counts grow with the area past the first four steps and stay as they were up to there.

#include "rmgsize.h"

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


int Size_Sum(int setting)
{
	return(2 * RMGSize::Fixed_Side(setting) + RMGSize::FRAME_WIDTH + RMGSize::FRAME_HEIGHT);
}

}


int main()
{
	Check(RMGSize::STEPS == 7 && !RMGSize::Is_Fixed(3) && RMGSize::Is_Fixed(4), "seven steps, fixed sides from the fifth on");
	Check(RMGSize::Fixed_Side(4) == 230 && RMGSize::Fixed_Side(5) == 350 && RMGSize::Fixed_Side(6) == 480, "Huge 230, Gigantic 350, Colossal 480");
	Check(RMGSize::Fixed_Side(-1) == 230 && RMGSize::Fixed_Side(99) == 480, "a step out of range takes the nearest side");

	Check(RMGSize::Fitting_Steps(512) == 5, "a 512 grid holds Huge and no more");
	Check(RMGSize::Fitting_Steps(1024) == 7, "a 1024 grid holds every step");
	Check(RMGSize::Fitting_Steps(768) == 6, "a 768 grid holds Gigantic and not Colossal");
	Check(RMGSize::Fitting_Steps(256) == 4 && RMGSize::Fitting_Steps(0) == 4, "the first four steps are always there");
	Check(RMGSize::Fitting_Steps(477) == 5 && RMGSize::Fitting_Steps(476) == 4, "Huge needs one row more than its width plus height");
	Check(Size_Sum(6) <= RMGSize::SIZE_SUM_MAX, "the largest step stays within the numbers a map file writes");
	for (int grid = 128; grid <= 4096; grid += 16) {
		int const steps = RMGSize::Fitting_Steps(grid);
		if (steps > RMGSize::CLASSIC_STEPS && Size_Sum(steps - 1) >= grid) {
			Check(false, "an offered step fits the grid");
		}
	}

	Check(RMGSize::Clamp_Step(6, 5) == 4 && RMGSize::Clamp_Step(6, 7) == 6, "a step not offered becomes the largest offered");
	Check(RMGSize::Clamp_Step(4, 4) == 3 && RMGSize::Clamp_Step(-2, 7) == 0, "the tour's four steps, and settings below zero");

	bool classic = true;
	for (int width = 0; width < RMGSize::CLASSIC_STEPS; width++) {
		for (int height = 0; height < RMGSize::CLASSIC_STEPS; height++) {
			classic = classic && RMGSize::Mended(width, height) == RMGSize::MEND_CLASSIC_STEPS;
		}
	}
	Check(classic, "one constant decides whether the first four steps get the fixes");
	Check(RMGSize::Mended(4, 0) && RMGSize::Mended(0, 4) && RMGSize::Mended(6, 6), "a map with a side of a new step always gets them");

	bool same = true;
	for (int count = 0; count <= 40000; count += 7) {
		same = same && RMGSize::Scaled(count, 175 * 175) == count && RMGSize::Scaled(count, 50 * 50) == count;
	}
	Check(same, "no count changes on a map of the first four steps");
	Check(RMGSize::Scaled(5, 230 * 230) == 9 && RMGSize::Scaled(5, 350 * 350) == 20 && RMGSize::Scaled(5, 480 * 480) == 38, "five veinholes grow to 9, 20 and 38");
	Check(RMGSize::Scaled(0, 480 * 480) == 0, "none stays none");
	Check(RMGSize::Scaled(230 * 60, 230 * 60) == 230 * 60, "a long narrow map of a new step is no larger than Extra large");
	Check(RMGSize::Scaled(8 * 5500, 480 * 480) == 331024, "the largest tiberium total stays exact");
	Check(RMGSize::Extra_Field_Starts(2) == 3 && RMGSize::Extra_Field_Starts(4) == 2 && RMGSize::Extra_Field_Starts(8) == 0 && RMGSize::Extra_Field_Starts(9) == 0,
		"the fewer the players of a large map, the more neutral fields");
	Check(RMGSize::Rivers(175, 175) == 1 && RMGSize::Rivers(230, 230) == 2 && RMGSize::Rivers(350, 350) == 3 && RMGSize::Rivers(480, 480) == 4, "one river, then 2, 3 and 4");
	Check(RMGSize::Lakes(175, 175) == 1 && RMGSize::Lakes(230, 230) == 2 && RMGSize::Lakes(350, 350) == 4 && RMGSize::Lakes(480, 480) == 8, "one lake, then 2, 4 and 8");
	Check(RMGSize::River_Stretch(175, 60) == 1.0 && RMGSize::River_Stretch(350, 60) == 2.0, "a river runs as far across a map of any length");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
