/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace TeamWaypoint {

// What stands on the cell a team script's "attack waypoint" step aims at, as the step begins.
struct CellContentType
{
	bool Object = false;		// A unit, building, aircraft or tree.
	bool Overlay = false;		// A wall, a bridge piece, Tiberium or any other overlay.
	bool Bridge = false;		// Under a bridge, or a bridge or train bridge tile.
	bool Cliff = false;			// A cliff face that can be blasted down.
};

// Has the target of an attack-waypoint step gone before the step began? A ground team then has
// nothing to shoot at: the object the map placed there was destroyed earlier, and firing at the
// bare ground would never end the step. Aircraft may attack bare ground on purpose (a drop or a
// bombing run), and a bridge, wall or blastable cliff is a target in its own right. A terminal
// computer-owned step with no following mission stays active so scripts aimed at an empty staging
// waypoint (e.g. FSGDI07's GDIbase/Reaper 1 at WP26) wait and engage enemies entering it instead
// of aborting. Human-owned teams still end on a bare cell so player drop or reinforcement teams
// (e.g. GDI1A's Airborne Rangers, NOD8A) do not fire at empty ground.
inline bool Target_Gone(bool aircraft_team, CellContentType const & cell, bool has_following_step = true, bool is_human_player = false)
{
	return((is_human_player || has_following_step) && !aircraft_team && !cell.Object && !cell.Overlay && !cell.Bridge && !cell.Cliff);
}

}
