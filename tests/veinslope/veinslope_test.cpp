/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How veins grow on sloped cells (veinslope.h): with the rule off every answer is the original game's, with it on the ramps
// veins may stand on follow flat ground. A small strip model then plays the growth and a harvest across a slope.

#include "veinslope.h"

#include <cstdio>
#include <initializer_list>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// One row of cells across a slope: ramp type per cell, and the veins on it (0 none, 1 edge piece, 2 full).
struct Strip {
	static constexpr int N = 7;
	int Ramp[N];
	int Veins[N];
};

// CellClass::Place_Veins on cell i of the row: the cell gets full veins; when it hands them on, a flat neighbour without full
// veins gets an edge piece and a ramp neighbour full veins.
void Place(Strip & s, int i, bool slopes)
{
	s.Veins[i] = 2;
	if (!VeinSlope::Passes_On(s.Ramp[i], slopes)) {
		return;
	}
	for (int j : {i - 1, i + 1}) {
		if (j < 0 || j >= Strip::N || s.Veins[j] == 2) {
			continue;
		}
		s.Veins[j] = (s.Ramp[j] == VeinSlope::RAMP_FLAT) ? 1 : 2;
	}
}

// CellClass::Redraw_Veins after a harvest of cell i: it keeps an edge piece if it may and a neighbour still has full veins.
void Harvest(Strip & s, int i, bool slopes)
{
	bool const joined = (i > 0 && s.Veins[i - 1] == 2) || (i + 1 < Strip::N && s.Veins[i + 1] == 2);
	s.Veins[i] = (joined && VeinSlope::Keeps_Edge(s.Ramp[i], slopes)) ? 1 : 0;
}

}

int main()
{
	using namespace VeinSlope;

	bool original = true;
	for (int ramp = 0; ramp <= 20; ++ramp) {
		original = original && Passes_On(ramp, false) == (ramp == 0 || ramp > 4);
		original = original && Keeps_Edge(ramp, false) == (ramp == 0);
		original = original && Attacks(ramp, false) == (ramp == 0);
	}
	Check(original, "rule off: every ramp type answers as the original code (0-20)");

	bool on = true;
	for (int ramp = 0; ramp <= 16; ++ramp) {
		on = on && Passes_On(ramp, true) && Keeps_Edge(ramp, true) && Attacks(ramp, true);
	}
	Check(on, "rule on: flat and ramps 1-16 hand on, keep an edge piece and attack");
	bool doubles = true;
	for (int ramp = 17; ramp <= 20; ++ramp) {
		doubles = doubles && !Keeps_Edge(ramp, true) && !Attacks(ramp, true);
	}
	Check(doubles, "rule on: double ramps (17-20) still hold no veins");
	Check(Takes_Ramp_Frame(1) && Takes_Ramp_Frame(4) && !Takes_Ramp_Frame(0) && !Takes_Ramp_Frame(5), "only straight ramps take the ramp frames");

	// Flat | straight ramp | straight ramp | flat, veins arriving from the left.
	for (int pass = 0; pass < 2; ++pass) {
		bool const slopes = (pass == 1);
		Strip s = {{0, 0, 3, 3, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0}};
		Place(s, 1, slopes);			// flat cell beside the slope: the first ramp gets full veins at once
		Place(s, 2, slopes);			// the queue reaches the first ramp
		if (!slopes) {
			Check(s.Veins[3] == 0, "rule off: a straight ramp hands nothing on to the next ramp");
		} else {
			Check(s.Veins[3] == 2, "rule on: a straight ramp hands full veins on to the next ramp");
		}
		Place(s, 3, slopes);
		if (!slopes) {
			Check(s.Veins[4] == 0, "rule off: no edge piece below the slope until the queue gets there");
		} else {
			Check(s.Veins[4] == 1, "rule on: the flat cell below the slope gets an edge piece at once");
		}
		Harvest(s, 1, slopes);
		Check(s.Veins[1] == 1, "a harvested flat cell beside full veins keeps an edge piece either way");
		Harvest(s, 2, slopes);
		if (!slopes) {
			Check(s.Veins[2] == 0, "rule off: a harvested ramp goes bare (nothing queues it again)");
		} else {
			Check(s.Veins[2] == 1, "rule on: a harvested ramp keeps an edge piece and is queued to grow back");
		}
	}

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "SOME FAILED");
	return Failures == 0 ? 0 : 1;
}
