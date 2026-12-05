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
