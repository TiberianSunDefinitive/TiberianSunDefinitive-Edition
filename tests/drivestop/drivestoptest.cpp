/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// A vehicle told to stop mid-track must glide to its head-to cell, never jump there.

#include "drivestop.h"

#include <cstdio>


namespace {

int Failures = 0;

constexpr int CELL_LEPTONS = 256;
constexpr int MAX_SPEED = 30;			// Leptons a tick at full speed.
constexpr double DEACCEL = 0.15;		// Fraction of full speed held while slowing to a stop.


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


struct Result
{
	int MaxStep = 0;
	int Final = 0;
	int Ticks = 0;
};


/*
**	A unit on one track from 0 to the head-to cell is told to stop part way. It keeps moving at
**	the target speed the stop leaves it, never further than the head-to cell in a tick.
*/
Result Stop_At(bool rule, int tracknum, int stopped_at)
{
	Result result;
	double target = DriveStop::Target_Speed(rule, tracknum, 1.0, DEACCEL);
	int position = stopped_at;
	while (position < CELL_LEPTONS && result.Ticks < 1000) {
		int step = static_cast<int>(MAX_SPEED * target);
		if (step < 1) step = 1;
		int next = position + step;
		if (next > CELL_LEPTONS) next = CELL_LEPTONS;
		if (next - position > result.MaxStep) result.MaxStep = next - position;
		position = next;
		result.Ticks++;
	}
	result.Final = position;
	return(result);
}

}	// namespace


int main(void)
{
	Check(DriveStop::Is_Straight_Track(1) && DriveStop::Is_Straight_Track(2), "tracks 1 and 2 are the straight ones");
	Check(!DriveStop::Is_Straight_Track(0) && !DriveStop::Is_Straight_Track(3), "no track and a curve are not straight");

	Check(DriveStop::Target_Speed(false, 1, 1.0, DEACCEL) == DEACCEL, "stock slows a straight track to a crawl");
	Check(DriveStop::Target_Speed(true, 5, 1.0, DEACCEL) == DEACCEL, "a curve still slows to a crawl");
	Check(DriveStop::Target_Speed(true, 0, 1.0, DEACCEL) == DEACCEL, "a unit off any track slows to a crawl");
	Check(DriveStop::Target_Speed(true, 1, 0.1, DEACCEL) == 0.1, "a slower unit is never sped up");
	Check(DriveStop::Target_Speed(false, 1, 0.1, DEACCEL) == 0.1, "a crawl is never sped up");
	Check(DriveStop::Target_Speed(true, 2, 1.0, DEACCEL) > 0.0, "an instant straight stop keeps rolling to the cell");

	/*
	**	A stop or deploy given just after leaving a cell is the worst case: a jump there would be
	**	a whole cell in one tick.
	*/
	for (int rule = 0; rule < 2; rule++) {
		for (int tracknum = 0; tracknum <= 3; tracknum++) {
			for (int at = 0; at < CELL_LEPTONS; at += 37) {
				Result r = Stop_At(rule != 0, tracknum, at);
				if (r.MaxStep > MAX_SPEED || r.Final != CELL_LEPTONS) {
					std::printf("  rule %d track %d stop at %d: max step %d, came to rest at %d\n", rule, tracknum, at, r.MaxStep, r.Final);
					Check(false, "a stopping unit glides to its head-to cell");
				}
			}
		}
	}
	Check(Stop_At(true, 1, 0).Ticks > 1, "a stop just after leaving a cell takes more than one tick");
	Check(Stop_At(true, 1, 0).Ticks < Stop_At(false, 1, 0).Ticks, "an instant straight stop does not crawl");

	// Track end speed zeroing: only when arrived or DestinationCoord == COORD_NONE.
	Check(DriveStop::Should_Zero_Speed_On_Track_End(true, 1, true, false), "straight track zeroes speed on arrival");
	Check(DriveStop::Should_Zero_Speed_On_Track_End(true, 2, false, true), "straight diagonal track zeroes speed when destination cleared");
	Check(!DriveStop::Should_Zero_Speed_On_Track_End(true, 1, false, false), "straight track keeps speed mid-route even after re-click");
	Check(!DriveStop::Should_Zero_Speed_On_Track_End(true, 5, true, true), "curved track uses normal speed control");
	Check(!DriveStop::Should_Zero_Speed_On_Track_End(false, 1, true, true), "instant straight stop disabled leaves speed unchanged");

	// Convoy heading cone: same or +/- 45 deg only, rejecting cross or opposing facings.
	Check(DriveStop::Is_Same_Heading_Facing(0, 0) && DriveStop::Is_Same_Heading_Facing(0, 1) && DriveStop::Is_Same_Heading_Facing(0, 7), "same heading allows wraparound +/- 45 deg");
	Check(!DriveStop::Is_Same_Heading_Facing(0, 2) && !DriveStop::Is_Same_Heading_Facing(0, 4) && !DriveStop::Is_Same_Heading_Facing(0, 6), "same heading rejects perpendicular and head-on blockers");
	Check(!DriveStop::Is_Same_Heading_Facing(-1, 0) && !DriveStop::Is_Same_Heading_Facing(8, 0), "invalid facings never match convoy cone");

	std::printf("\n%s\n", Failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return(Failures == 0 ? 0 : 1);
}
