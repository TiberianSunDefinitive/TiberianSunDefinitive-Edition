/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the table of shore pieces: that the pieces agree within themselves, and that cuts are found where the shore pass
// leaves them and nowhere else.

#include "rmgshorefit.h"

#include <algorithm>
#include <cstdio>
#include <map>
#include <utility>

using namespace RMGShoreFit;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}


void Test_All(void)
{
	bool is_whole = true;
	int widest = 0;
	for (Piece const & piece : SHORES) {
		for (int cell = 0; cell < piece.Width * piece.Height; cell++) {
			for (int side = 0; side < SIDES; side++) {
				is_whole = is_whole && piece.Edges[cell] != nullptr && piece.Edges[cell][side] >= '0' && piece.Edges[cell][side] <= '0' + WATER;
			}
			is_whole = is_whole && piece.Edges[cell][SIDES] == '\0';
		}
	}
	Check(is_whole, "every cell of every piece has its four edges");
	for (int i = 0; i < PIECES; i++) {
		for (int cell = 0; cell < SHORES[i].Width * SHORES[i].Height; cell++) {
			Spot const spot = {(signed char)i, (signed char)cell};
			if (cell % SHORES[i].Width + 1 < SHORES[i].Width) widest = std::max(widest, Gap(spot, {(signed char)i, (signed char)(cell + 1)}, EAST));
			if (cell + SHORES[i].Width < SHORES[i].Width * SHORES[i].Height) {
				widest = std::max(widest, Gap(spot, {(signed char)i, (signed char)(cell + SHORES[i].Width)}, SOUTH));
			}
		}
	}
	Check(widest < CUT, "no cut runs through a piece");
	Check(Gap({OPEN_LAND, 0}, {OPEN_WATER, 0}, EAST) == WATER, "bare water beside bare land is a cut");
	Check(Gap({OTHER, 0}, {OPEN_WATER, 0}, EAST) == 0, "what is no shore is not judged");
	Check(Gap({40, 0}, {OPEN_WATER, 0}, EAST) == 0 && Gap({0, 7}, {OPEN_WATER, 0}, EAST) == 0, "nor are the heads of rivers and cells a piece does not have");

	// Straight shores: water to the south of piece 0, and the same with a cell of land set into the water.
	std::map<std::pair<int, int>, Spot> ground;
	auto look = [&ground](int x, int y) {
		auto const at = ground.find({x, y});
		return(at != ground.end() ? at->second : y < 4 ? Spot{OPEN_LAND, 0} : Spot{OPEN_WATER, 0});
	};
	for (int x = 0; x < 13; x++) {
		ground[{x, 2}] = {0, (signed char)(x % 2)};
		ground[{x, 3}] = {0, (signed char)(2 + x % 2)};
	}
	Check(Cuts_In(0, 0, 12, 8, look).empty(), "a straight shore has no cut");
	ground[{5, 6}] = {OPEN_LAND, 0};
	Check(Cuts_In(0, 0, 12, 8, look).size() == 4, "a bare cell of land in the water has four");
}

}


int main(void)
{
	Test_All();
	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILED");
	return Failures == 0 ? 0 : 1;
}
