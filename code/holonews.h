/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The holotable menu's W3N bar, the pure part: the feed pool (live lines interleaved with the
// ambient ones, template.html:637-642), the "nn / NN" counter and the 6.5 s dwell with its
// progress fill (template.html:648-651). Presentation only. Strings are UTF-8.

#pragma once

#include <algorithm>
#include <cstdio>
#include <string>
#include <vector>

namespace HoloNews {

#define HOLONEWS_DOT "\xC2\xB7"

struct ItemType {
	std::string Key;		// FRONT, TOUR, a row label, or an ambient key.
	std::string Text;
};

inline double Reveal(double seconds)
{
	return std::clamp(seconds / 0.85, 0.0, 1.0);
}

struct OrbitStatus {
	std::string Last;
	bool Down = false;

	void Record(std::string const & date, bool firestorm, bool in_progress)
	{
		if (date > Last) {
			Last = date;
			Down = firestorm && in_progress;
		}
	}
};

inline std::vector<ItemType> Ambient(bool down = false)
{
	return(std::vector<ItemType>{
		{"WEATHER", "Ion storm warning over the North Atlantic corridor " HOLONEWS_DOT " flights grounded"},
		{"TIBERIUM", "Surface coverage survey revised upward " HOLONEWS_DOT " blue zones holding"},
		{"ORBIT", down ? "Link with Philadelphia down " HOLONEWS_DOT " ion storms over all sectors" : "Philadelphia station reports all sectors green"},
		{"SIGNAL", "Brotherhood broadcast intercepted " HOLONEWS_DOT " source untraced"},
		{"RELIEF", "Evacuation convoys clear the yellow zone ahead of the storm"},
	});
}

// "<THEATRE> · <name> contested by <side>" (template.html:639).
inline ItemType Front_Line(std::string const & theatre, std::string const & name, std::string const & side)
{
	return(ItemType{"FRONT", theatre + " " HOLONEWS_DOT " " + name + " contested by " + side});
}

// Live first, then ambient, taken in turns: live 0, ambient 0, live 1, ambient 1, ... with the
// longer list running on alone (template.html:642).
inline std::vector<ItemType> Interleave(std::vector<ItemType> const & live, std::vector<ItemType> const & ambient)
{
	std::vector<ItemType> out;
	size_t const n = std::max(live.size(), ambient.size());
	for (size_t i = 0; i < n; i++) {
		if (i < live.size()) out.push_back(live[i]);
		if (i < ambient.size()) out.push_back(ambient[i]);
	}
	return(out);
}

// "03 / 08".
inline std::string Counter(int index, int total)
{
	char buffer[32];
	std::snprintf(buffer, sizeof(buffer), "%02d / %02d", index + 1, total);
	return(buffer);
}

// The rotation. The first step shows item 0 at once (the preview starts its timer at 99).
struct TickerType {
	int Step = -1;			// Items shown so far, minus one.
	double Time = 99.0;		// Seconds into the current item.
	double Dwell = 6.5;

	// Advances by dt; true when the next item is due.
	bool Advance(double dt)
	{
		Time += dt;
		if (Time > Dwell) {
			Time = 0.0;
			Step++;
			return(true);
		}
		return(false);
	}

	// The item of a pool of the given size the bar shows, -1 for an empty pool.
	int Index(int pool) const
	{
		if (pool <= 0 || Step < 0) return(-1);
		return(Step % pool);
	}

	// The amber progress bar under the box, 0..1.
	double Fill(void) const
	{
		return(std::clamp(Time / Dwell, 0.0, 1.0));
	}
};

}
