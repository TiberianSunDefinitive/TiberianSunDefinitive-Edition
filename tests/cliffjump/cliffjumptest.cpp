/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The click count of the cliff jump (cliffjump.h).

#include "cliffjump.h"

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
	using namespace CliffJump;

	Tally tally;
	int count = 0;
	for (int click = 0; click < ORDERS; click++) {
		count = Note_Click(tally, 50 + click % 3, 60, 100 + click * 10);
	}
	Check(count == ORDERS, "ten clicks round one spot count to ten");

	Check(Note_Click(tally, 50 + CLICK_RADIUS, 60, 300) == ORDERS + 1, "a click on the rim of the radius still counts");
	Check(Note_Click(tally, 50 + CLICK_RADIUS + 1, 60, 310) == 1, "a click past the radius starts over");
	Check(tally.X == 50 + CLICK_RADIUS + 1, "and the new spot is the one measured from");

	tally = Tally();
	for (int click = 0; click < 6; click++) {
		Note_Click(tally, 10 + click, 10, click);
	}
	Check(tally.Count == 2, "a spot that creeps along is measured from its first click");

	tally = Tally();
	Note_Click(tally, 5, 5, 1000);
	Check(Note_Click(tally, 5, 5, 1000 + CLICK_GAP) == 2, "a click at the end of the gap counts");
	Check(Note_Click(tally, 5, 5, 1001 + CLICK_GAP * 2) == 1, "a click after the gap starts over");
	Check(Note_Click(tally, 5, 5, 3) == 1, "a new game's earlier frame starts over");

	return(Failures == 0 ? 0 : 1);
}
