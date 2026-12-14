/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The edge piece a solid vein cell draws at its field's edge (veinramp.h Edge_Frame), and the ramp frames it hands on.

#include "veinramp.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	using namespace VeinRampLook;

	Check(Edge_Frame(48, 15, 3, 4) == 48, "solid cell veined on every side keeps its frame");
	Check(Edge_Frame(57, 15, 3, 4) == 57, "ramp cell veined on every side keeps its ramp frame");
	Check(Edge_Frame(49, 0, 3, 4) == 49, "solid cell with no veined side keeps its frame");
	Check(Edge_Frame(20, 5, 3, 4) == 20, "an edge piece of the simulation is never changed");
	bool pieces = true;
	for (int sides = 1; sides < 15; ++sides) {
		for (int data = FIRST_SOLID; data <= LAST_RAMP; ++data) {
			int const f = Edge_Frame(data, sides, 10, 7);
			pieces = pieces && f >= 3 * sides && f < 3 * sides + 3 && f < FIRST_SOLID;
		}
	}
	Check(pieces, "an open side turns any solid or ramp frame into the edge piece of its sides");
	Check(Edge_Frame(50, 6, 10, 7) == Edge_Frame(58, 6, 10, 7), "the variant comes from the cell, not the frame");
	Check(Edge_Frame(50, 6, 10, 7) == 3 * 6 + int((10u * 7u + 7u * 13u) % 3u), "variant matches the solid frame pick of Draw_Frame");
	Check(Draw_Frame(3, Edge_Frame(57, 6, 10, 7), 10, 7) == Edge_Frame(57, 6, 10, 7), "a warped ramp keeps the edge piece");
	Check(Draw_Frame(3, Edge_Frame(57, 15, 10, 7), 10, 7) >= FIRST_SOLID, "a warped ramp veined all round still draws solid");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
