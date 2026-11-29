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
 * Walls that rise out of the ground (RuleGate::Walls_Rise). A new overlay wall section is a full
 * wall on the tick it is laid; this only draws it sliding up from behind its own foot, shaking,
 * with dust and the stock gate grind. Local presentation only: the simulation calls Start and never reads
 * anything back, nothing here is saved, and the timing is real time, not game frames.
 */

#include "always.h"
#include "coord.h"
#include "point.h"
#include "rect.h"

class CellClass;
class ConvertClass;
class ShapeSet;


namespace WallRise
{
	// A wall section was laid at the cell; upright false for a Firestorm section (a light puff only).
	void Start(Cell const & cell, bool upright);

	// The cell's wall is rising and seen by the local player: pixels it still sits low and its sideways shake.
	bool State(Cell const & cell, int & sink, int & dx);

	// The rising wall's shadow is not drawn yet (under half height).
	bool Hides_Shadow(Cell const & cell);

	// Draws the frame sunk and clipped at its own foot, column run by column run; point and cliprect as for the standing Draw_Shape.
	void Draw(CellClass const & cell, ShapeSet const * shape, int frame, ConvertClass & convert, Point2D const & point, Rect const & cliprect, int flags, int height_offset, int brightness, int sink, int dx);

	// Once a render: drops finished or removed sections, sends the half-way puff, dirties the rising cells, plays the final slam.
	void Frame_Begin(void);

	void Clear(void);
}
