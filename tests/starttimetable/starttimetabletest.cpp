/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "starttimetable.h"

#include <algorithm>
#include <cstdio>
#include <set>
#include <vector>

using namespace StartTimetable;

static int Failures = 0;

static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}

int main()
{
	Timing const timing;
	Check(Seat_Frame(timing, 0) == 220 && Seat_Frame(timing, 9) == 310, "seats leave at a fixed gap");
	Check(Release_Frame(timing, 10) == 330, "orders open after the last seat of the fullest transport");
	Check(Release_Frame(timing, 0) == timing.TouchDown, "a match with nobody to deliver opens at touch down");

	int const release = Release_Frame(timing, 10);
	Check(!Opens(timing, release - 1, release, true), "orders never open before the last seat has settled");
	Check(Opens(timing, release, release, true), "orders open as soon as everybody is in place");
	Check(!Opens(timing, release + timing.GatherLimit - 1, release, false), "orders wait for a unit on its way");
	Check(Opens(timing, release + timing.GatherLimit, release, false), "a stuck unit holds the match up no longer than the limit");

	std::vector<Passenger> army = {
		{CLASS_INFANTRY, 120, 0, 0}, {CLASS_VEHICLE, 500, 3, 1}, {CLASS_BASE, 2500, 1, 2}, {CLASS_VEHICLE, 800, 9, 3}, {CLASS_INFANTRY, 120, 0, 4}
	};
	int const wanted[] = {2, 3, 1, 0, 4};
	std::sort(army.begin(), army.end(), Leaves_Before);
	bool same = true;
	for (int index = 0; index < 5; index++) {
		same = same && army[index].Made == wanted[index];
	}
	Check(same, "base unit, vehicles by price, infantry, then the order made");
	Check(!Leaves_Before(army[0], army[0]), "the order is strict");

	for (int seat = 0; seat < 12; seat++) {
		std::set<int> turns;
		for (int attempt = 0; attempt < 8; attempt++) {
			int const turn = Exit_Turn(seat, attempt);
			Check(turn >= 0 && turn < 8, "an exit is an eighth of a turn");
			turns.insert(turn);
		}
		Check(turns.size() == 8, "every seat tries all eight exits");
	}
	Check(Exit_Turn(0, 0) == 0, "the first seat leaves straight out of the hatch");
	return(Failures == 0 ? 0 : 1);
}
