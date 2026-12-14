/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies the generator's live preview gate: the longest build per size is kept, cache hits are not
// counted, and a size not built yet is judged from its cell count.

#include "rmgspeed.h"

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
	Check(RMGSpeed::Local_Cells(0, 0, 2) == 50 * 50, "smallest 2-player map is 50 x 50");
	Check(RMGSpeed::Local_Cells(3, 3, 2) == 100 * 100, "largest 2-player map is 100 x 100");
	Check(RMGSpeed::Local_Cells(1, 2, 4) == 92 * 110, "Medium x Large at 4 players is 92 x 110");
	Check(RMGSpeed::Local_Cells(3, 3, 8) == 175 * 175, "8 players use the last row");

	{
		bool rising = true;
		for (int stage = 1; stage <= 100; stage++) {
			if (RMGSpeed::Ring_Percent(stage) < RMGSpeed::Ring_Percent(stage - 1)) rising = false;
		}
		Check(rising, "the ring never goes back as the stages advance");
		Check(RMGSpeed::Ring_Percent(0) == 0 && RMGSpeed::Ring_Percent(50) == 50, "setting up takes the first half");
		Check(RMGSpeed::Ring_Percent(75) == 57, "the terrain takes seven percent");
		Check(RMGSpeed::Ring_Percent(100) == RMGSpeed::RING_PREVIEW, "a built map leaves the ring at the preview mark");
		Check(RMGSpeed::Ring_Percent(-5) == 0 && RMGSpeed::Ring_Percent(140) == RMGSpeed::RING_PREVIEW, "stages out of range are held");
		Check(RMGSpeed::RING_PREVIEW < RMGSpeed::RING_FILES && RMGSpeed::RING_FILES < RMGSpeed::RING_DONE && RMGSpeed::RING_DONE == 100, "the last stretch ends at 100");
	}

	RMGSpeed::Gate gate;
	Check(gate.Estimate(1, 1, 2) == 0 && gate.Allowed(1, 1, 2), "nothing built yet: allowed");

	gate.Record(1, 1, 6000, false);
	Check(!gate.Allowed(1, 1, 2), "a 6 s build turns the size off");
	gate.Record(1, 1, 10, true);
	Check(!gate.Allowed(1, 1, 2), "a cache hit does not turn it back on");
	gate.Record(1, 1, 900, false);
	Check(gate.Estimate(1, 1, 2) == 6000, "the longest build is kept");

	RMGSpeed::Gate small;
	small.Record(0, 0, 1000, false);
	// 2 players: 50 x 50 measured; 100 x 100 is four times the cells.
	Check(small.Estimate(3, 3, 2) == 4000, "untried size scaled by its cells");
	Check(small.Allowed(3, 3, 2), "4 s estimate is allowed");
	small.Record(0, 0, 1500, false);
	Check(small.Estimate(3, 3, 2) == 6000 && !small.Allowed(3, 3, 2), "6 s estimate is not");
	Check(small.Estimate(0, 0, 2) == 1500, "measured size answers from its measure");

	RMGSpeed::Gate two;
	two.Record(0, 0, 500, false);
	two.Record(3, 0, 1500, false);
	// Of the two yardsticks the slower per cell decides: 1500 * (100*100) / (100*50) = 3000.
	Check(two.Estimate(3, 3, 2) == 3000, "the slowest measured size per cell decides");

	RMGSpeed::Gate odd;
	odd.Record(-1, 9, 700, false);
	Check(odd.Estimate(0, 3, 2) == 700, "out-of-range sizes are clamped");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
