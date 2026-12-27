/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The skirmish generator's live preview gate: is building the map again on every settings change quick
// enough? Each width and height keeps the longest build seen for it (a cache hit is no build and is not
// recorded). A size not built yet is judged from its cell count against the sizes that were.

#pragma once

#include "rmgsize.h"

#include <algorithm>

namespace RMGSpeed {

int const SIZES = RMGSize::STEPS;	// MAPSIZE_COUNT
int const LIMIT_MS = 5000;		// A build at least this slow leaves the preview to the GENERATE button.


// Cells of the playfield the generator makes for a width and height setting and a player count,
// from the size tables of MapGeneratorClass::Init_Map and the fixed sides of rmgsize.h. Only an estimate's yardstick.
inline long long Local_Cells(int width, int height, int players)
{
	static int const low[] = {50, 65, 75, 85, 100, 120, 135};
	static int const high[] = {100, 115, 128, 140, 160, 170, 175};
	int const row = std::clamp(players - 2, 0, (int)(sizeof(low) / sizeof(low[0])) - 1);
	auto side = [row](int setting) {
		if (RMGSize::Is_Fixed(setting)) {
			return((long long)RMGSize::Fixed_Side(setting));
		}
		double const fraction = std::max(setting, 0) / 3.0;
		return((long long)(low[row] + (high[row] - low[row]) * fraction));
	};
	return(side(width) * side(height));
}


// The progress ring. The generator's own stages (Update_Progress, 0 - 100) take the ring up to
// RING_PREVIEW, each part in proportion to the time it took in the bench of 26.12.12: setting up (rules,
// houses, theater; the generator's 0 - 50) about half a build, the terrain (50 - 75) a twentieth, the
// starts and the dressing (75 - 100) an eighth. Drawing the preview and writing the files take the rest.
int const RING_PREVIEW = 70;	// The map is built; the preview is drawn next.
int const RING_FILES = 90;		// The preview is drawn; the files are written next.
int const RING_DONE = 100;

inline int Ring_Percent(int stage)
{
	stage = std::clamp(stage, 0, 100);
	if (stage <= 50) {
		return(stage);
	}
	if (stage <= 75) {
		return(50 + (stage - 50) * 7 / 25);
	}
	return(57 + (stage - 75) * (RING_PREVIEW - 57) / 25);
}


struct Gate
{
	int Millis[SIZES][SIZES] = {};

	void Record(int width, int height, int millis, bool cache_hit)
	{
		if (cache_hit || millis <= 0) {
			return;
		}
		int & slot = Millis[std::clamp(width, 0, SIZES - 1)][std::clamp(height, 0, SIZES - 1)];
		slot = std::max(slot, millis);
	}

	// The expected build time in milliseconds, or 0 when nothing has been built yet to judge by.
	int Estimate(int width, int height, int players) const
	{
		int const w = std::clamp(width, 0, SIZES - 1);
		int const h = std::clamp(height, 0, SIZES - 1);
		if (Millis[w][h] > 0) {
			return(Millis[w][h]);
		}
		long long const cells = Local_Cells(w, h, players);
		long long worst = 0;
		for (int mw = 0; mw < SIZES; mw++) {
			for (int mh = 0; mh < SIZES; mh++) {
				if (Millis[mw][mh] <= 0) continue;
				long long const measured = std::max(1LL, Local_Cells(mw, mh, players));
				worst = std::max(worst, (Millis[mw][mh] * cells + measured - 1) / measured);
			}
		}
		return((int)std::min(worst, 1LL << 30));
	}

	bool Allowed(int width, int height, int players) const
	{
		int const estimate = Estimate(width, height, players);
		return(estimate == 0 || estimate < LIMIT_MS);
	}
};

}
