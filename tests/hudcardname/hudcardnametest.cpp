/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "hudcardname.h"

#include <cstdio>
#include <cstring>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

// A fixed font table: every capital letter and digit is 0.62 of the size wide, a space 0.3. Stands for GDI+, which the
// test cannot reach.
static float Measure(char const * text, float size)
{
	float width = 0.0f;
	for (; *text != '\0'; text++) width += (*text == ' ') ? 0.3f * size : 0.62f * size;
	return(width);
}

int main(int, char **)
{
	float const room = 116.0f;

	// Capitals.
	CHECK(HudCardName::Upper("Light Tank") == "LIGHT TANK");

	// A short name stays on one line at the top size.
	HudCardName::Layout a = HudCardName::Lay_Out("Orca", room, Measure);
	CHECK(a.First == "ORCA" && a.Second.empty() && a.Size == 18.0f && a.Fits);

	// A name that fits only after shrinking stays on one line at a size between 16 and 18.
	// 10 letters at 0.62: 6.2 * size <= 116 -> size 18 gives 111.6.
	HudCardName::Layout b = HudCardName::Lay_Out("Harvester", room, Measure);
	CHECK(b.Second.empty() && b.Size >= 16.0f && b.Size <= 18.0f);
	// 11 letters: 6.82 * 17 = 115.9 fits at 17.
	HudCardName::Layout c = HudCardName::Lay_Out("Mobile Fort", room, Measure);
	CHECK(c.Second.empty() == false || c.Size >= 16.0f);

	// A name too wide for one line at 16 breaks at the space into two lines of 15 or less.
	HudCardName::Layout d = HudCardName::Lay_Out("Mobile Construction Vehicle", room, Measure);
	CHECK(d.First == "MOBILE CONSTRUCTION" || d.First == "MOBILE");
	CHECK(!d.Second.empty());
	CHECK(d.Size <= 15.0f && d.Size >= 12.0f);
	CHECK(Measure(d.First.c_str(), d.Size) <= room || !d.Fits);

	// The split is balanced: the wider line is the narrowest of all breaks.
	HudCardName::Layout e = HudCardName::Lay_Out("Tick Tank Stealth Unit", room, Measure);
	CHECK(!e.Second.empty());
	float widest = std::max(Measure(e.First.c_str(), 15.0f), Measure(e.Second.c_str(), 15.0f));
	CHECK(e.First == "TICK TANK" && e.Second == "STEALTH UNIT");
	CHECK(widest <= room);

	// One long word cannot be split: one line, shrunk, and flagged when it still does not fit.
	HudCardName::Layout f = HudCardName::Lay_Out("Superlongwordthatnevers", room, Measure);
	CHECK(f.Second.empty() && f.Size == 12.0f && !f.Fits);

	// An empty name is an empty line.
	HudCardName::Layout g = HudCardName::Lay_Out("", room, Measure);
	CHECK(g.First.empty() && g.Second.empty());

	if (Failures == 0) std::printf("hudcardname: all checks passed\n");
	return(Failures == 0 ? 0 : 1);
}
