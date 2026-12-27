/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "point.h"
#include "rect.h"

class AnimClass;
class BuildingClass;

/*
 * Presentation-only real-time GPU 3D building renderer (gpumesh.h, HD\Buildings\buildings.ini).
 * Supports health stages (100/75/50/25), winter variants, night window emission, 3D garrison
 * soldier overlays, 3D rubble meshes, 3D upgrade plugs, and articulated node animations.
 * Never alters simulation state, CRC, saves, or Classic F11 rendering.
 */
namespace Building3D
{
	bool Enabled(void);
	// True if this building is eligible for 3D rendering and has a manifest entry loaded.
	bool Stands_In(BuildingClass const & building);
	// True if Draw_It should skip 2D body/rubble drawing and hand over to Draw_Extras -> Draw.
	bool Takes_Over(BuildingClass const & building);
	// Adds the building (plus optional garrison overlay and upgrade plugs) to the frame.
	bool Draw(BuildingClass const & building, Point2D const & xy, Rect const & clip);
	// Adds 3D-node-anchored dynamic lights (GPU_LIGHT_WORLD) and effects (GPU_FX_WORLD + heat shimmer).
	void Add_Lights(void);
	void Draw_Effects(void);
	// Suppresses 2D building animations whose mechanisms are modeled in 3D.
	bool Hides_Building_Anim(AnimClass const & anim, BuildingClass const & owner);
	bool Hides_Bib(BuildingClass const & building);
	bool Hides_Door(BuildingClass const & building);
	bool Hides_Voxel_Turret(BuildingClass const & building);
	void Preload(void);
	void Clear(void);
}
