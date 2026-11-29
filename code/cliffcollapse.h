/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "cliffmath.h"

class CellClass;

/*
 * GPU world view cliff collapse (docs/gpu_damage_look.md, "Cliff collapse"). Presentation only: the simulation swaps the
 * cliff tile for slope tiles in one frame, exactly as before; from that frame this module keeps the old face on screen
 * as slabs that tremble, break loose and slide down the slope while the new ground shows beneath, and records the dust,
 * debris, shock, light, scree and rubble round it. Nothing here is saved, read by the simulation, or drawn from the
 * simulation's random numbers. Everything is off with the "Damage detail" option, and nothing is recorded unless the
 * GPU draws the world.
 */
namespace CliffFX {
	// One cell of the old face, drawn by the terrain pass at its old place and height with the slab offsets of this frame.
	struct GhostPiece
	{
		int CellX, CellY;
		int ITType, SubTile, Icon, Height;
		int Dx[CliffMath::Look::SLABS];
		int Dy[CliffMath::Look::SLABS];
		int Q[CliffMath::Look::SLABS];
	};

	// map.cpp, first thing in MapClass::Collapse_Cliff, before the tile is swapped: remembers the intact face.
	void Collapse_Begin(CellClass const * cell);
	// gputerrain.cpp, once per terrain pass: the old face's cells now. Returns the count written.
	int Ghost_Pieces(GhostPiece * out, int max);
	// combatfx.cpp, once per rendered frame after DamageFX::Render.
	void Render(void);
	// tactical.cpp, beside DamageFX::Add_Lights.
	void Add_Lights(void);
	// gscreen.cpp: the picture's shake in pixels from collapses in view (zero with the Screen shake accessibility option off).
	void Shake(int & dx, int & dy);
	// A new scenario or a load.
	void Clear(void);
}
