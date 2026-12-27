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
#include "soilmath.h"
#include "softterrain.h"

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
		bool Soil;
		int CornerMask;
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

	/*
	 * Soil collapse and raise (docs/gpu_damage_look.md, "Soil collapse and raise"), on the same terms: the simulation
	 * changes the ground at once as before; lowered ground keeps its old surface on screen dropping into the hole with a
	 * dust ring and a low dust bank on the wind, raised or levelled ground heaves and settles with an earth and dust skirt.
	 */
	// smartdeform.cpp, around the write of one cell's height, ramp and tile. Read only; reads no random numbers.
	void Soil_Begin(CellClass const & cell);
	void Soil_End(CellClass const & cell);
	// gputerrain.cpp: active per-cell animated crater/raise slumps for the soft terrain mesh. Read only.
	int Active_Soil_Slumps(SoftTerrain::SlumpEntry * out, int max, float & out_now_s);

	// Labels the ground changes made while it lives with a SoilMath::CauseKind (the look and the debug log line).
	class SoilCause
	{
	public:
		explicit SoilCause(int cause);
		~SoilCause(void);
		SoilCause(SoilCause const &) = delete;
		SoilCause & operator=(SoilCause const &) = delete;

	private:
		int Previous;
	};
}
