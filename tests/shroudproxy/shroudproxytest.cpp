/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The apparent shroud lookup may differ from the simulation's lookup only on the raised cells
// near the top of the map that the reveal code never maps.

#include "shroudproxy.h"

#include <cstdio>


namespace {

int Failures = 0;

constexpr int W = 64;
constexpr int H = 64;
constexpr int RAISED_CORNER = 10;		// Cells with x + y below this lie outside the height-aware rectangle.


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool In_Local(int x, int y, bool height_aware)
{
	if (x < 0 || y < 0 || x >= W || y >= H) {
		return(false);
	}
	return(!height_aware || x + y >= RAISED_CORNER);
}


// Only cells the reveal code can reach are ever mapped, and only some of those.
bool Mapped(int x, int y)
{
	if (!In_Local(x, y, true)) {
		return(false);
	}
	return(((x * 7 + y * 13) % 5) != 0);
}


bool Own_Flag(int x, int y)
{
	return(Mapped(x, y));
}


bool Stand_In_Flag(int x, int y)
{
	ShroudProxy::Stand_In(x, y, In_Local);
	return(Mapped(x, y));
}


// The lookup as the original engine wrote it, the second cell taken with Adjacent_Cell(FACING_SE).
bool Original_Hidden(int cx, int cy, int level_height)
{
	if ((level_height & 1) != 0) {
		int offset = level_height / 2 + 1;
		if (Mapped(cx - offset, cy - offset)) {
			return(false);
		}
		if (!Mapped(cx - offset + 1, cy - offset + 1)) {
			return(true);
		}
	} else {
		int offset = level_height / 2;
		if (!Mapped(cx - offset, cy - offset)) {
			return(true);
		}
	}
	return(false);
}


bool Stands_For_Itself(int x, int y)
{
	int sx = x;
	int sy = y;
	ShroudProxy::Stand_In(sx, sy, In_Local);
	return(sx == x && sy == y);
}

}


int main()
{
	int x = 20;
	int y = 20;
	ShroudProxy::Stand_In(x, y, In_Local);
	Check(x == 20 && y == 20, "a cell the reveal code reaches stands for itself");

	x = -3;
	y = 5;
	ShroudProxy::Stand_In(x, y, In_Local);
	Check(x == -3 && y == 5, "a cell off the map stands for itself");

	x = 2;
	y = 3;
	ShroudProxy::Stand_In(x, y, In_Local);
	Check(x == 5 && y == 6, "a raised top cell takes the first reachable cell down the diagonal");

	x = 0;
	y = 0;
	ShroudProxy::Stand_In(x, y, In_Local);
	Check(x == 5 && y == 5, "the top corner cell walks five steps");

	bool original_matches = true;
	bool differs_only_on_raised = true;
	bool differs_somewhere = false;
	for (int level = 0; level <= 8; level++) {
		for (int cy = 0; cy < H; cy++) {
			for (int cx = 0; cx < W; cx++) {
				bool const classic = ShroudProxy::Is_Hidden(cx, cy, level, Own_Flag);
				bool const apparent = ShroudProxy::Is_Hidden(cx, cy, level, Stand_In_Flag);
				if (classic != Original_Hidden(cx, cy, level)) {
					original_matches = false;
				}
				if (classic != apparent) {
					differs_somewhere = true;
					int const offset = (level & 1) != 0 ? level / 2 + 1 : level / 2;
					int const ax = cx - offset;
					int const ay = cy - offset;
					bool const own = Stands_For_Itself(ax, ay) && ((level & 1) == 0 || Stands_For_Itself(ax + 1, ay + 1));
					if (own) {
						differs_only_on_raised = false;
					}
				}
			}
		}
	}
	Check(original_matches, "the shared lookup with own flags is the original lookup");
	Check(differs_only_on_raised, "apparent and simulation answers differ only on raised top cells");
	Check(differs_somewhere, "the apparent answer does differ near the top edge");

	bool inside_shown = true;
	bool outside_hidden = true;
	bool raised_top_shown = true;
	for (int level = 0; level <= 8; level++) {
		for (int cy = -4; cy < H + 4; cy++) {
			for (int cx = -4; cx < W + 4; cx++) {
				bool const off = ShroudProxy::Is_Off_Map(cx, cy, level, In_Local);
				bool const flat_inside = In_Local(cx, cy, false);
				if (level == 0 && flat_inside && off) {
					if (cx + cy >= RAISED_CORNER) {
						inside_shown = false;
					} else {
						raised_top_shown = false;
					}
				}
				if (level == 0 && !flat_inside && !off) {
					outside_hidden = false;
				}
			}
		}
	}
	Check(inside_shown, "an observer is shown every cell of the playable map");
	Check(raised_top_shown, "an observer is shown raised top cells through their stand-in");
	Check(outside_hidden, "an observer is shown nothing past the edge of the map");

	std::printf("\n%s\n", Failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return(Failures == 0 ? 0 : 1);
}
