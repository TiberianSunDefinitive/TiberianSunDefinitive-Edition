/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

/*
 * The walls and terraces between high and low ground as models: a small kit of parts (HD\Terrain\<region>\Cliffs) laid along the borders of the
 * cells (cliffkit.h), instead of a picture for each tile. The tile only says that a wall belongs here and of which style. A cell the kit
 * cannot serve, and every cell until its models are loaded, keeps its picture. [Video] Cliffs3D, off as shipped.
 * Nothing here reaches the simulation, a save or a checksum.
 */

#ifndef CLIFF3D_H
#define CLIFF3D_H

#include "cell.h"

#include <functional>

struct GpuMeshInstance;

namespace Cliff3D {

	// Forgets the walls of the map before. At the end of a map's load and after a stroke of the editor.
	void Read_Map(void);

	// Once a picture, before the ground is walked: follows the cells that have changed and settles which walls are drawn from models.
	void Update(void);

	// Do models stand for the walls of this cell? Its picture is then left out. Only reads, for the workers that walk the ground.
	bool Covers(CellClass const & cell);

	// The ground to continue under a wall and the height to draw it at.
	bool Ground(CellClass const & cell, Cell & from, int & height);

	bool Replaces_Tunnel_Return(Cell const & at);
	bool Draw_Joined_Tunnel(Cell const & anchor, bool east, bool roof, GpuMeshInstance const & mouth);

	// Leave the water diamond and its surface effects to terrain.
	bool Water_Face(CellClass const & cell);

	// The walls in the view. shows tells whether the ground of a cell is drawn.
	void Draw(Rect const & cliprect, std::function<bool(Cell const &)> const & shows);
}

#endif
