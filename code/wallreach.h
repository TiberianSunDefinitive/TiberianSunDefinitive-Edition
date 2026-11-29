/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once


/*
 * What lets a structure be placed near the house's own: DisplayClass::Passes_Proximity_Check and
 * its copies in buildgrid.cpp, buildplan.cpp and paveplan.cpp. In the original game a wall being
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
}
