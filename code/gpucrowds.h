/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "_rect.h"
#include "coord.h"

class WarheadTypeClass;

/// <summary>
/// Render-only reactive, blastable, and squishable urban pedestrian crowds for the
/// GPU world view. Extrapolates visual variety procedurally from the loaded civilian
/// infantry sprite set (CIV1..CIV3, CTECH, or theater-specific civilians) and layers
/// shader accessories (rain umbrellas, burn flames, squish stains) on top. Never
/// reads or writes simulation random numbers, saves no state, and never leaks
/// shrouded, fogged, or cloaked activity.
/// </summary>
namespace GpuCrowds {

	/// Forgets all active pedestrians, corpses, shelter memory, and cached urban layout.
	void Clear(void);

	/// Records a visible combat disturbance at `at`, heating nearby urban blocks and
	/// startling pedestrians to run for intact shelters.
	void Disturb(Coord const & at, float strength, float radius_cells = 8.0f);

	/// Records a visible weapon blast or explosion at `at`, killing or flinging
	/// pedestrians inside its lethal radius and panicking those in its outer radius.
	void Blast(Coord const & at, int damage, WarheadTypeClass const * warhead);

	/// Asks for the 3D models of the people that this map's crowds are made of. For the end of a map's loading.
	void Preload_Models(void);

	/// Advances urban crowds and submits their sprite bodies and boot shadows into
	/// the GPU sprite pass during LAYER_GROUND.
	void Draw_Sprites(Rect const & cliprect);

	/// Submits layered shader accessories (rain umbrellas, burning flames, squish
	/// and melt ground marks) into the GPU CFX pass for the current frame.
	void Render(void);

} // namespace GpuCrowds
