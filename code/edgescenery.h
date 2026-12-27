/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Land beyond the playable edge. On a map with [Map] EdgeScenery=yes the view runs some way past the playable area and
// shows the mountains, sea and forest of the map's margin in place of the black border (mapbounds.h has the distances).
// The margin is ordinary map: its cells are drawn as any other, and nothing can go there, because orders, building and
// movement end at MapClass::LocalRect. A side of the playable area that a trigger of the map can still move outward
// keeps the black border, so nothing of the locked land shows. [Video] EdgeScenery=no gives the black border back.
//
// Presentation only: nothing the simulation acts on may ask here.

#include "coord.h"


namespace EdgeScenery
{
	// Works out which sides are open. Called for every drawn frame, before anything asks, and when the playable area changes.
	void Refresh(void);

	// The player switched [Video] EdgeScenery: takes it over at once and brings the view back inside its limits.
	void Option_Changed(void);

	// The sides the land goes on beyond, as MapBounds::Side_Bit; 0 on an ordinary map and with the option off.
	unsigned Open_Sides(void);

	// Is this cell of the map drawn as land with the scenery on: the playable area and all that lies beyond its open sides?
	// Always false when no side is open.
	bool Shows(Cell const & cell);

	// Moves a cell beyond the open sides to the cell at the rim whose explored state it shares. False, with the cell left
	// alone, for every other one.
	bool To_Rim(int & x, int & y);
	Cell Rim_Of(Cell const & cell);

	// Is the ground of this cell uncovered, as drawn: on the playable map and explored, or beyond an open side of an explored rim?
	// The answer for drawing code that would else read CellClass::IsMapped itself.
	bool Is_Uncovered(Cell const & cell);
}
