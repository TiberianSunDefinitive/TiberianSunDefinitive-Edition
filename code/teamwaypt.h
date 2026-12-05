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
// bombing run), and a bridge, wall or blastable cliff is a target in its own right.
inline bool Target_Gone(bool aircraft_team, CellContentType const & cell)
{
	return(!aircraft_team && !cell.Object && !cell.Overlay && !cell.Bridge && !cell.Cliff);
}

}
