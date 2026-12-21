/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"

class UnitClass;

namespace IdleAnim
{
	struct DrawPose;
}

/*
 * Smooth marine <-> land transition and orientation/face-affected splashing for
 * amphibious APCs (amphibfxmath.h). Presentation only: nothing here is saved,
 * checksummed, or read by the simulation, and no simulation random number is
 * consumed.
 */
namespace AmphibFX
{
	// True for amphibious surface vehicles (SpeedType=Amphibious).
	bool Is_Amphibious(UnitClass const & unit);

	// Applies smooth shoreline pitch, roll, deck-matched voxel Z shift, and
	// hysteresis-gated water hull selection (APC.VXL <-> APCW.VXL).
	void Pose(UnitClass const & unit, IdleAnim::DrawPose & pose, float & offset_z_vox, bool & use_water_hull);

	// Computes smooth waterline height, water-plane voxel clip height, and post-exit wet
	// hull sheen (0..1) for an amphibious unit.
	void Waterline_Params(
		UnitClass const & unit,
		Coord const & where,
		float fine_depth,
		float & out_line_px,
		float & out_clip_px,
		bool & out_clip_on,
		float & out_wet_sheen);

	// Smooth wake opacity factor 0..1 across shoreline entry and exit.
	float Wake_Factor(UnitClass const & unit);

	// True when the amphibious hull is wet enough that dry land dust should be suppressed.
	bool Suppress_Dry_Dust(UnitClass const & unit);

	// Updates and draws orientation- and face-affected GPU splash plumes, ballistic
	// droplet sprays, sea-spray mist, and oriented surface foam washes.
	void Draw_Splashes(float now);

	// Clears all render-side transition state and active splash pools (scenario reset/load).
	void Clear(void);
}
