/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The goal picker, the splitting rule, the stuck rule and the pacing of the Scout order.

#include "scoutpick.h"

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


// A 16 x 16 patch map with every patch known.
ScoutPick::Grid Known_Grid(void)
{
	ScoutPick::Grid grid;
	grid.Resize(16, 16);
	for (unsigned char & type : grid.Type) {
		type = ScoutPick::PATCH_KNOWN;
	}
	return(grid);
}


int Patch(ScoutPick::Grid const & grid, int x, int y)
{
	return(y * grid.Width + x);
}

}	// namespace


int main(void)
{
	using namespace ScoutPick;

	Check(Classify(0, 0) == PATCH_OFF && Classify(16, 8) == PATCH_HIDDEN && Classify(16, 7) == PATCH_KNOWN, "a patch is hidden while at least half of it is under the shroud");
	Check(Distance(10, 0) == 10 && Distance(0, -10) == 10 && Distance(10, 10) == 15 && Distance(-6, 3) == 7, "distance is octile in cells");

	// The picker.
	Grid grid = Known_Grid();
	std::vector<unsigned char> crowd;
	std::vector<Blocked> blocked;
	Stamp_Crowd(grid, {}, crowd);
	Check(Pick_Hidden(grid, crowd, blocked, 0, 4, 4) == -1, "with nothing hidden there is no hidden goal");
	grid.Type[Patch(grid, 2, 2)] = PATCH_HIDDEN;
	grid.Type[Patch(grid, 12, 12)] = PATCH_HIDDEN;
	Check(Pick_Hidden(grid, crowd, blocked, 0, 4, 4) == Patch(grid, 2, 2), "a scout takes the nearest hidden patch");
	Check(Pick_Hidden(grid, crowd, blocked, 0, 120, 120) == Patch(grid, 12, 12), "a scout elsewhere takes the one nearest it");
	grid.Type[Patch(grid, 5, 5)] = PATCH_OFF;
	Check(Pick_Hidden(grid, crowd, blocked, 0, 44, 44) == Patch(grid, 2, 2), "ground off the map is never a goal");

	// The splitting rule.
	Stamp_Crowd(grid, {Patch(grid, 2, 2)}, crowd);
	Check(Is_Taken(crowd, Patch(grid, 2, 2)) && !Is_Taken(crowd, Patch(grid, 3, 2)), "a goal another scout holds is taken, its neighbours are not");
	Check(Pick_Hidden(grid, crowd, blocked, 0, 4, 4) == Patch(grid, 12, 12), "a second scout leaves the taken patch for a free one");
	grid.Type[Patch(grid, 12, 12)] = PATCH_KNOWN;
	Check(Pick_Hidden(grid, crowd, blocked, 0, 4, 4) == Patch(grid, 2, 2), "with no free patch left it shares the taken one rather than idle");
	grid.Type[Patch(grid, 12, 12)] = PATCH_HIDDEN;
	grid.Type[Patch(grid, 3, 3)] = PATCH_HIDDEN;
	grid.Type[Patch(grid, 6, 3)] = PATCH_HIDDEN;
	Stamp_Crowd(grid, {Patch(grid, 2, 2)}, crowd);
	Check(Pick_Hidden(grid, crowd, blocked, 0, 28, 28) == Patch(grid, 6, 3), "a patch next to another scout's goal costs more than a farther free one");
	Stamp_Crowd(grid, {}, crowd);
	Check(Pick_Hidden(grid, crowd, blocked, 0, 28, 28) == Patch(grid, 3, 3), "without the other scout the nearer patch wins");
	bool split = true;
	{
		Grid many = Known_Grid();
		for (int y = 0; y < 16; y += 4) {
			for (int x = 0; x < 16; x += 4) {
				many.Type[Patch(many, x, y)] = PATCH_HIDDEN;
			}
		}
		std::vector<int> claimed;
		for (int scout = 0; scout < 16; scout++) {
			Stamp_Crowd(many, claimed, crowd);
			int const pick = Pick_Hidden(many, crowd, blocked, 0, 64, 64);
			for (int other : claimed) {
				split = split && other != pick;
			}
			claimed.push_back(pick);
		}
	}
	Check(split, "sixteen scouts started together take sixteen different patches");

	// The stuck rule and given-up goals.
	Stamp_Crowd(grid, {}, crowd);
	Block(blocked, Patch(grid, 3, 3), 100);
	Check(Is_Blocked(blocked, Patch(grid, 3, 3), 100 + BLOCK_FRAMES - 1) && !Is_Blocked(blocked, Patch(grid, 3, 3), 100 + BLOCK_FRAMES), "a dropped goal is left alone for BLOCK_FRAMES");
	Check(Pick_Hidden(grid, crowd, blocked, 200, 28, 28) == Patch(grid, 2, 2), "a scout passes over a goal it has given up");
	Check(Pick_Hidden(grid, crowd, blocked, 100 + BLOCK_FRAMES, 28, 28) == Patch(grid, 3, 3), "and comes back to it once the time is over");
	Block(blocked, Patch(grid, 2, 2), 100 + BLOCK_FRAMES * 2);
	Check(blocked.size() == 1, "expired entries are forgotten when another goal is dropped");
	Block(blocked, Patch(grid, 2, 2), 100 + BLOCK_FRAMES * 3);
	Check(blocked.size() == 1 && Is_Blocked(blocked, Patch(grid, 2, 2), 100 + BLOCK_FRAMES * 4 - 1), "dropping a goal again extends its time rather than adding an entry");

	Progress progress;
	progress.Begin(100, 0);
	Check(!progress.Is_Stuck(90, 10) && !progress.Is_Stuck(89, 10 + STUCK_FRAMES - 1), "a scout closing in is not stuck");
	Check(!progress.Is_Stuck(89, 10 + STUCK_FRAMES - 1) && progress.Is_Stuck(89, 10 + STUCK_FRAMES), "a scout that makes no progress for STUCK_FRAMES is stuck");
	progress.Begin(100, 0);
	bool creeping = false;
	for (int frame = 0; frame <= STUCK_FRAMES; frame += 10) {
		creeping = progress.Is_Stuck(100 - frame / 100, frame);
	}
	Check(creeping, "creeping by less than PROGRESS_CELLS does not count as progress");

	// Under fog: the patch unseen longest, weighed against distance.
	Grid fog = Known_Grid();
	for (int & seen : fog.SeenFrame) {
		seen = 10000;
	}
	Stamp_Crowd(fog, {}, crowd);
	blocked.clear();
	Check(Pick_Stale(fog, crowd, blocked, 10000 + STALE_MIN_FRAMES - 1, 4, 4) == -1, "nothing seen within STALE_MIN_FRAMES is worth a visit");
	fog.SeenFrame[Patch(fog, 15, 15)] = 0;
	Check(Pick_Stale(fog, crowd, blocked, 10000 + STALE_MIN_FRAMES, 4, 4) == Patch(fog, 15, 15), "the patch unseen longest wins over nearer ones seen lately");
	Check(Pick_Stale(fog, crowd, blocked, 10000 + STALE_MIN_FRAMES, Center(15), Center(15)) != Patch(fog, 15, 15), "the patch a scout stands in is not its next goal");

	// The tour.
	std::vector<Point> stops = {{10, 10}, {100, 10}, {100, 100}, {10, 100}};
	Check(Tour_Pick(stops, 95, 95, -1, {}) == 2, "a scout joins the tour at the nearest stop");
	Check(Tour_Pick(stops, 95, 95, -1, {2}) != 2, "but not at a stop another scout is heading for");
	Check(Tour_Pick(stops, 95, 95, 2, {}) == 3 && Tour_Pick(stops, 10, 100, 3, {}) == 0, "it then goes round the stops in a loop");
	Check(Tour_Pick(stops, 95, 95, 2, {3}) == 0, "stepping over a stop another scout is heading for");
	Check(Tour_Pick({}, 0, 0, -1, {}) == -1 && Tour_Pick({{5, 5}}, 0, 0, 0, {}) == 0, "an empty tour has no stop; a single stop is its own next");

	// Pacing.
	Pacer pacer;
	pacer.Refill(0);
	int sent = 0;
	while (pacer.Take()) {
		sent++;
	}
	Check(sent == ORDER_BURST, "a player starts with ORDER_BURST orders in hand");
	int over_a_minute = 0;
	for (int frame = 1; frame <= 900; frame++) {
		pacer.Refill(frame);
		while (pacer.Take()) {
			over_a_minute++;
		}
	}
	Check(over_a_minute == 900 / ORDER_FRAMES, "then one more each ORDER_FRAMES game frames");
	pacer.Refill(5000);
	Check(pacer.Tokens == ORDER_BURST, "orders not used pile up only to ORDER_BURST");
	pacer.Take();
	pacer.Refill(10);
	Check(pacer.Tokens == ORDER_BURST, "a clock that runs backwards (a new match) starts the allowance full");
	Check(Reaim_Due(-1, 0) && !Reaim_Due(100, 100 + REAIM_FRAMES - 1) && Reaim_Due(100, 100 + REAIM_FRAMES), "one scout is re-aimed at most once every REAIM_FRAMES");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
