/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Where the v2 screens' hover tips go and when they show (shelltip.h).

#include "shelltip.h"

#include <cstdio>

using namespace ShellTip;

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
	float x = 0.0f;
	float y = 0.0f;

	Place(1000.0f, 500.0f, 400.0f, 100.0f, 3840.0f, 2160.0f, x, y);
	Check(x == 1000.0f + OFFSET_X && y == 500.0f + OFFSET_Y, "room to spare: below and right of the mouse");

	Place(3700.0f, 500.0f, 400.0f, 100.0f, 3840.0f, 2160.0f, x, y);
	Check(x + 400.0f <= 3700.0f && x + 400.0f <= 3840.0f - EDGE, "at the right edge it flips to the left of the mouse");

	Place(1000.0f, 2100.0f, 400.0f, 100.0f, 3840.0f, 2160.0f, x, y);
	Check(y + 100.0f <= 2100.0f, "at the bottom it flips above the mouse");

	Place(10.0f, 10.0f, 5000.0f, 3000.0f, 3840.0f, 2160.0f, x, y);
	Check(x >= EDGE && y >= EDGE, "a tip too big for the screen still starts inside its top left");

	Place(700.0f, 300.0f, 400.0f, 100.0f, 900.0f, 600.0f, x, y);
	Check(x + 400.0f <= 900.0f, "a dialog's box bounds the tip like the screen does");

	// Where every row has a tip: two columns, a narrow one of tabs, and the free part of the footer.
	Box const strip = {1088.0f, 1940.0f, 2592.0f, 112.0f};
	std::vector<Box> kept = {{160.0f, 340.0f, 600.0f, 1044.0f}, {800.0f, 340.0f, 1428.0f, 494.0f}, {800.0f, 874.0f, 1428.0f, 294.0f}, {2252.0f, 340.0f, 1428.0f, 1566.0f}};
	auto const clear = [&](float w, float h) {
		bool good = x >= 0.0f && y >= 0.0f && x + w <= strip.X + strip.W && y + h <= strip.Y + strip.H;
		for (Box const & box : kept) good = good && !Overlaps({x, y, w, h}, box);
		return(good);
	};
	Place_Clear({832.0f, 418.0f, 1364.0f, 100.0f}, 1040.0f, 104.0f, kept, strip, x, y);
	Check(x == 832.0f && y == 1168.0f + CLEAR_GAP && clear(1040.0f, 104.0f), "a short column: under its last group, at the row's left edge");
	Place_Clear({2284.0f, 418.0f, 1364.0f, 100.0f}, 1040.0f, 104.0f, kept, strip, x, y);
	Check(x == 2284.0f && y >= strip.Y && clear(1040.0f, 104.0f), "a full column: in the footer, at the row's left edge");
	kept[2].H = 930.0f;
	Place_Clear({832.0f, 418.0f, 1364.0f, 100.0f}, 400.0f, 66.0f, kept, strip, x, y);
	Check(y >= strip.Y, "a column with room for one line only: one line goes where two lines go");
	kept[2].H = 1032.0f;
	Place_Clear({832.0f, 418.0f, 1364.0f, 100.0f}, 1040.0f, 104.0f, kept, strip, x, y);
	Check(x == strip.X && y >= strip.Y && clear(1040.0f, 104.0f), "a full left column: in the footer, right of its buttons");
	Place_Clear({160.0f, 1252.0f, 600.0f, 120.0f}, 1040.0f, 104.0f, kept, strip, x, y);
	Check(clear(1040.0f, 104.0f), "a tab's wide tip keeps off the column beside it");
	Place_Clear({2900.0f, 418.0f, 700.0f, 64.0f}, 1040.0f, 104.0f, kept, strip, x, y);
	Check(clear(1040.0f, 104.0f), "a row near the right edge keeps its tip on the page");
	kept = {{990.0f, 520.0f, 1860.0f, 1120.0f}};
	Place_Clear({1030.0f, 700.0f, 1400.0f, 60.0f}, 340.0f, 66.0f, kept, strip, x, y);
	Check(x == 1030.0f && y == 1640.0f + CLEAR_GAP, "a window over the page: under the window");

	HoverState state;
	Check(!Step(state, "", 1000, 400, false) && !state.Shown, "nothing under the mouse shows nothing");
	Check(!Step(state, "Mode", 1000, 400, false) && !state.Shown, "coming onto a tip starts its wait");
	Check(!Step(state, "Mode", 1399, 400, false) && !state.Shown, "the tip waits its delay");
	Check(Step(state, "Mode", 1400, 400, false) && state.Shown, "after the delay it shows, and asks for a redraw");
	Check(!Step(state, "Mode", 2000, 400, false) && state.Shown, "resting on it keeps it, with no further redraws");
	Check(Step(state, "Cheat", 2016, 400, false) && !state.Shown, "moving to another tip hides the first at once");
	Check(Step(state, "Cheat", 2416, 400, false) && state.Shown, "and the new one shows after its own delay");
	Check(Step(state, "", 2432, 400, false) && !state.Shown && state.Text.empty(), "leaving every tip hides it");
	Step(state, "Mode", 3000, 400, false);
	Step(state, "Mode", 3400, 400, false);
	Check(Step(state, "Mode", 3410, 400, true) && !state.Shown, "a drag hides the tip");
	Check(!Step(state, "Mode", 3500, 400, true) && !state.Shown, "and keeps it hidden while it lasts");
	Check(!Step(state, "Mode", 3600, 400, false) && Step(state, "Mode", 3900, 400, false), "after the drag the wait starts over");

	std::printf("%s\n", Failures == 0 ? "All tests passed." : "Some tests FAILED.");
	return(Failures == 0 ? 0 : 1);
}
