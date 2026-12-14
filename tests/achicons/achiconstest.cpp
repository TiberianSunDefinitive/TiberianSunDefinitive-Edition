/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "achicons.h"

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

static AchIconEntry const * Find(char const * name)
{
	for (AchIconEntry const & entry : AchIcons) {
		if (std::strcmp(entry.Name, name) == 0) return(&entry);
	}
	return(nullptr);
}

static int Cuts(AchIconEntry const * entry)
{
	int cuts = 0;
	for (int index = 0; index < entry->Count; index++) cuts += AchIconElements[entry->First + index].Cut;
	return(cuts);
}

int main(int, char **)
{
	// Every Glyph= name of ACHIEVEMENTS.INI, and the lock of a sealed entry.
	static char const * const names[] = {
		"STAR", "MEDAL", "CHEVRON", "TARGET", "SHIELD", "BOLT", "GLOBE", "RADAR", "SKULL", "BIOHAZARD", "TANK", "FACTORY",
		"HELMET", "TACITUS", "FLAME", "CRATE", "EMP", "LOCK",
	};
	CHECK(ACH_ICON_COUNT == (int)(sizeof(names) / sizeof(names[0])));
	CHECK(ACH_PLATE_CHAMFER > 0.34f && ACH_PLATE_CHAMFER < 0.36f);

	int next = 0;
	int cuts = 0;
	for (int icon = 0; icon < ACH_ICON_COUNT; icon++) {
		AchIconEntry const & entry = AchIcons[icon];
		CHECK(std::strcmp(entry.Name, names[icon]) == 0);
		// Elements follow one another with no gap or overlap, and every glyph starts with a solid.
		CHECK(entry.First == next);
		CHECK(entry.Count > 0 && entry.Count <= 12);
		next = entry.First + entry.Count;
		CHECK(AchIconElements[entry.First].Cut == 0);
		for (int index = 0; index < entry.Count; index++) {
			AchIconElement const & element = AchIconElements[entry.First + index];
			CHECK(element.Start + element.Count <= ACH_ICON_POINTS);
			if (element.Cut) cuts++;
			float const * at = AchIconPoints + element.Start * 2;
			if (element.Kind == ACH_ICON_ELLIPSE) {
				CHECK(element.Count == 2);
				CHECK(at[2] > 0.0f && at[3] > 0.0f);
				CHECK(at[0] - at[2] >= 0.0f && at[0] + at[2] <= 48.0f);
				CHECK(at[1] - at[3] >= 0.0f && at[1] + at[3] <= 48.0f);
			} else {
				CHECK(element.Kind == ACH_ICON_POLYGON);
				// Draw_Glyph places a polygon in a buffer of ACH_ICON_MOST_POINTS points.
				CHECK(element.Count >= 3 && element.Count <= ACH_ICON_MOST_POINTS);
				for (int point = 0; point < element.Count * 2; point++) {
					CHECK(at[point] >= 0.0f && at[point] <= 48.0f);
				}
			}
		}
	}
	CHECK(next == ACH_ICON_ELEMENTS);
	CHECK(cuts > 0);

	// MEDAL, which the disc badges never drew, is in the set; FACTORY is the saw-tooth hall with a door and two windows
	// cut out; the lock's shackle opening and keyhole are cut-outs.
	CHECK(Find("MEDAL") != nullptr && Find("MEDAL")->Count == 3);
	CHECK(Find("FACTORY") != nullptr && Find("FACTORY")->Count == 4 && Cuts(Find("FACTORY")) == 3);
	CHECK(Find("LOCK") != nullptr && Cuts(Find("LOCK")) == 3);
	CHECK(Find("BOLT") != nullptr && Cuts(Find("BOLT")) == 0);
	CHECK(Find("DISC") == nullptr);

	// The flattened arcs keep their reach: FLAME's body (a 14-unit arc round (24, 27.5)) comes down to y 41.5.
	{
		AchIconElement const & body = AchIconElements[Find("FLAME")->First];
		float bottom = 0.0f;
		for (int point = 0; point < body.Count; point++) {
			float const y = AchIconPoints[(body.Start + point) * 2 + 1];
			if (y > bottom) bottom = y;
		}
		CHECK(bottom > 41.4f && bottom <= 41.5f);
	}

	if (Failures == 0) {
		std::printf("achicons: all checks passed\n");
		return(0);
	}
	std::printf("achicons: %d failure(s)\n", Failures);
	return(1);
}
