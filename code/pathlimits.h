/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// How much one path search may use, from the map's width and height. Pure: no engine types.

#include "mapbounds.h"

#include <algorithm>


namespace PathLimits
{
	// The longest corridor any map may ask for. A path has at most 2000 steps, and a fine subzone is two cells wide.
	int const CORRIDOR_MAX = 2048;

	struct Limits
	{
		int Corridor;			// Subzones in the corridor that the cell search is confined to.
		int CorridorNodes;		// Subzones the search for the corridor may reach at one level.
		int Nodes;				// Cells the cell search may reach.
		int OpenNodes;			// Of those, the ones that may enter its queue.
		int MaxLoops;			// Cells it may expand when the caller sets no limit.
		bool IsRouteLost;		// The original drops a route found with the 10,000th expansion.

		bool operator==(Limits const & other) const = default;
	};


	// The original's limits decide which routes are found, so they stand on every map that they were made for. On a larger
	// map they fall short of its cells: there every cell fits, with an eighth more for cells reached under and on a bridge.
	inline Limits For_Map(int width, int height)
	{
		if (width + height <= MapBounds::SMALL_SUM_MAX) {
			return{500, 10000, 131072, 65536, 65527, true};
		}
		int const cells = height * (2 * width - 1);
		int const nodes = std::max(cells + cells / 8, 65536);
		return{CORRIDOR_MAX, 65536, nodes, nodes, nodes - 9, false};
	}


	// Is this subzone the one after the corridor's entry at index? Past the count the list still holds entries of earlier
	// searches, an earlier match's among them, which differ from machine to machine.
	inline bool Is_Next_In_Corridor(int const * corridor, int count, int index, int subzone)
	{
		return(index + 1 < count && corridor[index + 1] == subzone);
	}
}
