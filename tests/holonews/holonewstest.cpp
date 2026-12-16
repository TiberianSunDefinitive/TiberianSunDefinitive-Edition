/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "holonews.h"

#include <cstdio>

static int Failures = 0;

#define CHECK(expr) \
	do { \
		if (!(expr)) { \
			std::printf("FAIL: %s at %s:%d\n", #expr, __FILE__, __LINE__); \
			Failures++; \
		} \
	} while (0)

int main()
{
	using namespace HoloNews;

	// The ambient lines of template.html:637.
	std::vector<ItemType> const ambient = Ambient();
	CHECK(ambient.size() == 5);
	CHECK(ambient[0].Key == "WEATHER");
	CHECK(ambient[2].Text == "Philadelphia station reports all sectors green");
	CHECK(ambient[4].Key == "RELIEF");

	CHECK(Reveal(0) == 0 && Reveal(.425) == .5 && Reveal(1) == 1);
	OrbitStatus orbit;
	orbit.Record("", true, true);
	CHECK(!orbit.Down);
	orbit.Record("2026-12-12 01:02:03", true, true);
	orbit.Record("2026-12-11 02:00:00", false, true);
	CHECK(orbit.Down && Ambient(orbit.Down)[2].Text.find("Philadelphia down") != std::string::npos);
	orbit.Record("2026-12-13 02:00:00", true, false);
	CHECK(!orbit.Down);
	orbit.Record("2026-12-14 02:00:00", false, true);
	CHECK(!orbit.Down);

	// Front line format (template.html:639).
	ItemType const f = Front_Line("NORTH AMERICA", "Great Plains", "GDI");
	CHECK(f.Key == "FRONT");
	CHECK(f.Text == "NORTH AMERICA \xC2\xB7 Great Plains contested by GDI");

	// Interleave: live and ambient in turns, the longer list running on (template.html:642).
	std::vector<ItemType> live = {{"A", "1"}, {"B", "2"}};
	std::vector<ItemType> out = Interleave(live, ambient);
	CHECK(out.size() == 7);
	CHECK(out[0].Key == "A");
	CHECK(out[1].Key == "WEATHER");
	CHECK(out[2].Key == "B");
	CHECK(out[3].Key == "TIBERIUM");
	CHECK(out[4].Key == "ORBIT");
	CHECK(out[6].Key == "RELIEF");
	for (int i = 0; i < 7; i++) live.push_back({"L", std::to_string(i)});
	out = Interleave(live, ambient);
	CHECK(out.size() == 14);
	CHECK(out[9].Key == "RELIEF");
	CHECK(out[10].Key == "L");
	CHECK(out[13].Key == "L");
	CHECK(Interleave({}, {}).empty());
	CHECK(Interleave({}, ambient).size() == 5);

	// Counter (template.html:649).
	CHECK(Counter(0, 8) == "01 / 08");
	CHECK(Counter(11, 12) == "12 / 12");

	// Ticker: item 0 on the first step, then one per 6.5 s; the fill runs 0..1.
	TickerType t;
	CHECK(t.Index(7) == -1);
	CHECK(t.Advance(1.0 / 60.0));
	CHECK(t.Index(7) == 0);
	CHECK(t.Fill() == 0.0);
	CHECK(!t.Advance(3.25));
	CHECK(t.Fill() > 0.49 && t.Fill() < 0.51);
	CHECK(!t.Advance(3.25));
	CHECK(t.Advance(0.01));
	CHECK(t.Index(7) == 1);
	for (int i = 0; i < 6; i++) t.Advance(6.6);
	CHECK(t.Index(7) == 0);
	CHECK(t.Index(0) == -1);

	if (Failures == 0) std::printf("holonews: all checks passed\n");
	return(Failures == 0 ? 0 : 1);
}
