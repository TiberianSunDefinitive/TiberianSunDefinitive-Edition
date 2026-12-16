/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The two tabs above the match setup's map list: the ready-made maps, and the random map with the saved ones. What a
// switch selects, where the keys go and which seed a new map takes. Map numbers are places in the session's list, -1 for
// none. Pure: no engine state.

#pragma once

#include <algorithm>

namespace MapTabs
{
	enum TabType {
		TAB_MAPS,
		TAB_RANDOM,
		TAB_COUNT
	};

	// What the keyboard can be on in the random map tab, above its saved maps: FOCUS_SAVED is the first of those.
	enum FocusType {
		FOCUS_NONE = -1,
		FOCUS_SETTINGS,
		FOCUS_NEW_MAP,
		FOCUS_SAVED
	};

	// The tab a selected map stands on. random is the generated map's number.
	constexpr int Tab_Of(int map, int random)
	{
		return(map >= 0 && map == random ? TAB_RANDOM : TAB_MAPS);
	}

	// Does the mode take this map? offered: it is on the mode's own list, or the mode has none. largest is the mode's limit
	// on a map's players, 0 for none.
	constexpr bool Takes(bool offered, int largest, int players)
	{
		return(offered && (largest <= 0 || players <= largest));
	}

	// The map to fall back on: the first one the list shows, or the first one the mode takes when the player's filters hide
	// them all.
	constexpr int Fallback(int listed, int taken)
	{
		return(listed >= 0 ? listed : taken);
	}

	// What opening a tab selects. random is the generated map, -1 when none is built or the mode refuses it; last is the map
	// last chosen on the maps tab, first the first one listed there. The random map tab without a map selects nothing.
	constexpr int Pick(int tab, int selected, int random, int last, int first)
	{
		if (tab == TAB_RANDOM) {
			return(random);
		}
		if (selected >= 0 && selected != random) {
			return(selected);
		}
		return(last >= 0 && last != random ? last : first);
	}

	// Does the working file of the generator hold a map this setup can show? It does when the setup was left with the
	// random map picked, or when the file was built from the settings the setup remembers.
	constexpr bool Built(bool file, bool remembered, bool same_settings)
	{
		return(file && (remembered || same_settings));
	}

	// One step up or down from focus, past SETTINGS to nothing and no further than the last saved map.
	constexpr int Step_Focus(int focus, int step, int saved)
	{
		return(std::clamp(focus + step, (int)FOCUS_NONE, FOCUS_SAVED + std::max(saved, 0) - 1));
	}

	// A seed out of the clock, 0 to 65535, that differs from the present one.
	constexpr int Fresh_Seed(unsigned ticks, int seed)
	{
		int const fresh = (int)((ticks * 2654435761u) >> 16) & 0xFFFF;
		return(fresh == seed ? (fresh + 1) & 0xFFFF : fresh);
	}
}
