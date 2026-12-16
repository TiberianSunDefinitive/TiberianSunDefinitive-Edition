/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Light post color presets, labels, and tint resolution (lamppost.h).

#include "lamppost.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Near(float a, float b)
{
	return(std::fabs(a - b) < 1e-4f);
}

int main()
{
	using namespace LampPost;

	Check(Is_Colorable_Post("GALITE", 20, false), "visible GALITE with light intensity is colorable");
	Check(Is_Colorable_Post("galite", 1, false), "INI name match is case-insensitive");
	Check(!Is_Colorable_Post("GALITE", 0, false), "unlit light post is not colorable");
	Check(!Is_Colorable_Post("GALITE", 20, true), "invisible light post is not colorable");
	Check(!Is_Colorable_Post("REDLAMP", 10, false), "colored map light REDLAMP is excluded");
	Check(!Is_Colorable_Post("GAPILE", 20, false), "non-light-post structures are excluded");
	Check(!Is_Colorable_Post(nullptr, 20, false), "null INI name is excluded");

	int cur = 0;
	for (int step = 1; step < CYCLIC_PRESET_COUNT; step++) {
		cur = Next_Color(cur);
		Check(cur == step && State_Word(cur) != nullptr, "Next_Color steps monotonically through all custom presets");
	}
	Check(Next_Color(cur) == 0 && State_Word(0) == nullptr, "Next_Color wraps cleanly back to Default (0)");
	Check(Next_Color(CYCLIC_PRESET_COUNT) == 0, "out-of-range preset resets to Default (0)");

	float r = 0.0f, g = 0.0f, b = 0.0f;
	Resolve_Tint(6, 1.0f, 1.0f, 1.0f, r, g, b);
	float pr = 0.0f, pg = 0.0f, pb = 0.0f;
	Preset_RGB(6, pr, pg, pb);
	Check(Near(r, pr) && Near(g, pg) && Near(b, pb), "a post's own color takes precedence over its rules tint");

	Resolve_Tint(0, 0.5f, 0.25f, 0.0f, r, g, b);
	Check(Near(r, 1.0f) && Near(g, 0.5f) && Near(b, 0.0f), "a post with no color of its own normalizes its rules tint");

	// Zero rules tint falls back cleanly to warm preset default.
	Resolve_Tint(0, 0.0f, 0.0f, 0.0f, r, g, b);
	Preset_RGB(0, pr, pg, pb);
	Check(Near(r, pr) && Near(g, pg) && Near(b, pb), "zero rules tint falls back to neutral warm default");

	// Light post pole exclusion radius stays inside the 1x1 cell (128 leptons half-width) while clear covers arm overhang.
	Check(PANEL_OWN_RADIUS > 40.0f && PANEL_OWN_RADIUS < 128.0f, "PANEL_OWN_RADIUS excludes post pole inside 1x1 cell without reaching neighbors");
	Check(Near(Panel_Clear_Radius(245.0f, 40.0f), 285.0f), "Panel_Clear_Radius adds positive overhang offset for back-side clearance");
	Check(Near(Panel_Clear_Radius(245.0f, 0.0f), 245.0f), "Panel_Clear_Radius preserves base clear distance when centered");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
