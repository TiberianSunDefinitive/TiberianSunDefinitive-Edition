/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>


/*
 * What lets a structure be placed near the house's own: BuildPlan::Is_Near_Base, which the placement
 * cursor and the placement order both ask, and the copies in buildgrid.cpp, paveplan.cpp and the wall
 * plans of buildplan.cpp. In the original game a wall being
 * placed also counts every cell the house owns, and each wall section owns its cell, so walls creep:
 * every section lets the next go further out. With walls_not_base (the Definitive rules) no wall,
 * gate or fence post is base and owned cells do not count, so walls reach only as far as the
 * house's real structures do, and a wall plan cannot chain out from its own sections.
 */
namespace WallReach
{
	// A structure of the house standing in the cell counts as base for placing near it.
	inline bool Counts_As_Base(bool base_normal, bool occupiable, bool wall_kind, bool walls_not_base)
	{
		return(base_normal && !occupiable && !(wall_kind && walls_not_base));
	}


	// The cell lets the structure being placed pass the proximity check.
	inline bool Is_Source(bool placing_wall, bool owned_cell, bool base_there, bool walls_not_base)
	{
		return(base_there || (placing_wall && owned_cell && !walls_not_base));
	}


	// A planned wall cell out of the base's reach may still be accepted next to cells accepted earlier in the plan or queued.
	inline bool Plan_Chains(bool placing_wall, bool walls_not_base)
	{
		return(placing_wall && !walls_not_base);
	}


	// Asks the test for each cell within reach of the footprint that the map array holds, and tells whether one passed.
	// The footprint's own cells are asked only with inside_counts.
	template<class TEST>
	bool Any_Cell_In_Reach(int x, int y, int width, int height, int reach, bool inside_counts, int map_width, int map_height, TEST const & test)
	{
		for (int cx = std::max(0, x - reach); cx < std::min(map_width, x + width + reach); cx++) {
			for (int cy = std::max(0, y - reach); cy < std::min(map_height, y + height + reach); cy++) {
				bool const inside = cx >= x && cx < x + width && cy >= y && cy < y + height;
				if ((!inside || inside_counts) && test(cx, cy)) {
					return(true);
				}
			}
		}
		return(false);
	}
}
