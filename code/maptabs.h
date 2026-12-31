/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Skirmish map selection. Session indices are nonnegative, -1 means no map, and saved seeds start at -2.

#pragma once

#include <algorithm>
#include <string_view>

namespace MapTabs
{
	enum TabType {
		TAB_MAPS,
		TAB_CUSTOM,
		TAB_COUNT
	};

	// The generator, the one-click random action, then saved seeds and downloaded maps.
	enum FocusType {
		FOCUS_NONE = -1,
		FOCUS_GENERATOR,
		FOCUS_NEW_MAP,
		FOCUS_MAP
	};

	constexpr int Tab_Of(int map, int random, bool loose)
	{
		return(map >= 0 && (map == random || loose) ? TAB_CUSTOM : TAB_MAPS);
	}


	struct PlayerRange
	{
		int Low;
		int High;
	};


	constexpr PlayerRange Random_Players(int playing, int minimum, int limit, int map_limit)
	{
		int const high = map_limit > 0 ? std::min(limit, map_limit) : limit;
		return {std::max({2, playing, minimum}), high};
	}


	// The seat column already shows capacity. Only strip a trailing player range, never part of a title.
	constexpr std::string_view List_Title(std::string_view name)
	{
		auto const start = name.rfind(" (");
		if (start == name.npos || start == 0 || name.back() != ')') return(name);
		auto const range = name.substr(start + 2, name.size() - start - 3);
		auto const dash = range.find('-');
		if (dash == range.npos || dash < 1 || dash > 2 || range.size() <= dash + 1 || range.size() > dash + 3) return(name);
		if (range.substr(0, dash).find_first_not_of("0123456789") != range.npos
			|| range.substr(dash + 1).find_first_not_of("0123456789") != range.npos) return(name);
		return(name.substr(0, start));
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

	// Each tab remembers its own selection. Visiting Custom must never start a build.
	constexpr int Pick(int tab, int last_custom, int random, int last_official, int first)
	{
		if (tab == TAB_CUSTOM) return(last_custom >= 0 ? last_custom : random);
		return(last_official >= 0 ? last_official : first);
	}


	// Does the working file of the generator hold a map this setup can show? It does when the setup was left with the
	// random map picked, or when the file was built from the settings the setup remembers.
	constexpr bool Built(bool file, bool remembered, bool same_settings)
	{
		return(file && (remembered || same_settings));
	}

	// Up from the generator releases keyboard focus. Down stops at the last map.
	constexpr int Step_Focus(int focus, int step, int rows)
	{
		return(std::clamp(focus + step, (int)FOCUS_NONE, FOCUS_MAP + std::max(rows, 0) - 1));
	}

	// A seed out of the clock, 0 to 65535, that differs from the present one.
	constexpr int Fresh_Seed(unsigned ticks, int seed)
	{
		int const fresh = (int)((ticks * 2654435761u) >> 16) & 0xFFFF;
		return(fresh == seed ? (fresh + 1) & 0xFFFF : fresh);
	}
}
