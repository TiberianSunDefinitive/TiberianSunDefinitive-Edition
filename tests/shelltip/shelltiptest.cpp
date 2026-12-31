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
	MapLabels map;
	map.Markers = {{400, 300, 64}, {530, 300, 64}, {270, 300, 64}};
	Box first, second;
	Check(map.Place({0, 0, 800, 600}, 400, 300, 68, 180, 80, first), "blocked sides choose a clear vertical anchor");
	Check(first.Y + first.H < 236, "active name clears the marker above");
	Check(map.Place({0, 0, 800, 600}, 400, 300, 68, 180, 80, second) && !Overlaps(first, second), "following tags avoid earlier labels");
	for (auto const & dot : map.Markers) Check(!Touches(first, dot) && !Touches(second, dot), "both labels clear every selectable marker");
	MapLabels crowded;
	crowded.Markers.push_back({400, 300, 180});
	Box tip;
	Check(crowded.Place({0, 0, 800, 600}, 400, 300, 44, 200, 90, tip) && !Touches(tip, crowded.Markers[0]), "a dense globe puts the label clear of the marker");
	Check(!crowded.Place({350, 250, 100, 100}, 400, 300, 44, 80, 40, tip), "no obstructed fallback when all candidates fail");
	Check(Touches({0, 0, 10, 10}, {13, 14, 5}), "circle tangent to box corner is rejected");

	// The plate at the mouse, with land to choose on its right.
	MapLabels globe;
	auto const land = [](Box const & box) {return(Overlaps(box, {420.0f, 200.0f, 200.0f, 200.0f}));};
	auto const nothing = [](Box const &) {return(false);};
	auto const all = [](Box const &) {return(true);};
	Check(globe.Place_Tip({0, 0, 800, 600}, 400, 300, 44, 200, 90, nothing, tip) && tip.X == 444 && tip.Y == 255, "an empty globe: the plate is right of the mouse");
	Check(globe.Place_Tip({0, 0, 800, 600}, 400, 300, 44, 200, 90, land, tip) && !land(tip) && tip.X + 200 <= 400, "land to choose on the right: the plate goes left");
	Check(!globe.Place_Tip({0, 0, 800, 600}, 400, 300, 44, 200, 90, all, tip), "land to choose all round: no plate at the mouse");
	Check(globe.Labels.empty(), "the plate at the mouse is no obstacle for the next one");

	// The briefing card: the lowest strip, then a half at either end.
	MapLabels chart;
	Check(chart.Place_Card({0, 0, 800, 600}, 800, 100, tip) && tip.X == 0 && tip.Y == 500, "an empty map: the card lies on the bottom rail");
	chart.Markers = {{100, 80, 60}, {120, 220, 60}, {100, 360, 60}, {120, 500, 60}};
	Check(!chart.Place_Card({0, 0, 800, 600}, 800, 100, tip), "choices all the way down: no room for the whole width");
	Check(chart.Place_Card({0, 0, 800, 600}, 400, 100, tip) && tip.X == 400 && tip.Y == 500, "but for half of it at the other end");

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
