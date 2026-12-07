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
	Check(Next_Color(OPTION_FACTION) == 0, "out-of-range preset resets to Default (0)");

	bool names_ok = Equals_Ignore_Case(Option_Name(0), "Default")
		&& Equals_Ignore_Case(Option_Name(OPTION_FACTION), "Faction")
		&& Equals_Ignore_Case(Option_Name(99), "Default");
	for (int opt = 0; opt < OPTION_COUNT; opt++) {
		names_ok = names_ok && Option_Name(opt) != nullptr && Option_Name(opt)[0] != '\0';
	}
	Check(names_ok, "every option 0..8 has a non-empty Option_Name");

	float r = 0.0f, g = 0.0f, b = 0.0f;
	// Per-post custom preset (e.g. 6 = Cyan) overrides Faction & global option.
	Resolve_Tint(6, OPTION_FACTION, 1.0f, 1.0f, 1.0f, 255, 0, 0, r, g, b);
	float pr = 0.0f, pg = 0.0f, pb = 0.0f;
	Preset_RGB(6, pr, pg, pb);
	Check(Near(r, pr) && Near(g, pg) && Near(b, pb), "per-post custom color takes precedence over global option and faction");

	// Building default (0) with Faction global option normalizes house color.
	Resolve_Tint(0, OPTION_FACTION, 1.0f, 0.9f, 0.7f, 255, 128, 0, r, g, b);
	Check(Near(r, 1.0f) && Near(g, 128.0f / 255.0f) && Near(b, 0.0f), "Default post + Faction option uses normalized house remap color");

	// Building default (0) with global preset (e.g. 3 = Red) uses preset.
	Resolve_Tint(0, 3, 1.0f, 1.0f, 1.0f, 0, 0, 255, r, g, b);
	Preset_RGB(3, pr, pg, pb);
	Check(Near(r, pr) && Near(g, pg) && Near(b, pb), "Default post + global preset applies global preset");

	// Building default (0) + Default global option uses normalized rules tint.
	Resolve_Tint(0, 0, 0.5f, 0.25f, 0.0f, 255, 0, 0, r, g, b);
	Check(Near(r, 1.0f) && Near(g, 0.5f) && Near(b, 0.0f), "Default post + Default option normalizes rules tint");

	// Missing house color on Faction option falls back to rules tint safely.
	Resolve_Tint(0, OPTION_FACTION, 0.0f, 1.0f, 0.5f, 0, 0, 0, r, g, b);
	Check(Near(r, 0.0f) && Near(g, 1.0f) && Near(b, 0.5f), "Faction option with zero house color falls back to rules tint");

	// Zero rules tint falls back cleanly to warm preset default.
	Resolve_Tint(0, 0, 0.0f, 0.0f, 0.0f, 0, 0, 0, r, g, b);
	Preset_RGB(0, pr, pg, pb);
	Check(Near(r, pr) && Near(g, pg) && Near(b, pb), "zero rules tint falls back to neutral warm default");

	// Light post pole exclusion radius stays inside the 1x1 cell (128 leptons half-width) while clear covers arm overhang.
	Check(PANEL_OWN_RADIUS > 40.0f && PANEL_OWN_RADIUS < 128.0f, "PANEL_OWN_RADIUS excludes post pole inside 1x1 cell without reaching neighbors");
	Check(Near(Panel_Clear_Radius(245.0f, 40.0f), 285.0f), "Panel_Clear_Radius adds positive overhang offset for back-side clearance");
	Check(Near(Panel_Clear_Radius(245.0f, 0.0f), 245.0f), "Panel_Clear_Radius preserves base clear distance when centered");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
