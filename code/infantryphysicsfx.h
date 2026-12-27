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

class ConvertClass;
class InfantryClass;
class ShapeSet;
class TechnoClass;

// Render-only presentation for live knockback tumbling and flung/crushed infantry corpses.
// Runs solely in the GPU World View when Options.InfantryRagdolls is enabled, never draws
// simulation random numbers, and never writes simulation state.
namespace InfantryPhysicsFX
{
	struct CorpseSnap
	{
		int OwnerID = -1;
		ShapeSet const * Shape = nullptr;
		int ShapeNum = 0;
		int RestShapeNum = 0;
		int ShadowOffset = 0;
		ConvertClass * Converter = nullptr;
		Coord Pos{};
		int Brightness = 1000;
		bool IsOnBridge = false;
		bool IsDoggie = false;
		bool IsCyborg = false;
		bool Valid = false;
	};

	// Applies airborne tumble, ground skid, or nudge lean via GpuSprite_Set_Warp; returns true when caller must call GpuSprite_Clear_Warp().
	bool Apply_Live_Warp(TechnoClass const * techno, ShapeSet const * shapefile, int shapenum);

	// Captures drawing state before Take_Damage may delete the soldier.
	CorpseSnap Prepare_Corpse(InfantryClass const & inf);

	void Spawn_Corpse(InfantryClass const & inf, int vx_q8, int vy_q8, int vz_q8, bool under_hull, bool leave_body = true);
	void Spawn_Corpse(CorpseSnap const & snap, int vx_q8, int vy_q8, int vz_q8, bool under_hull, bool leave_body = true);

	// True while a render-only corpse is active for a soldier that remained alive in its death animation.
	bool Has_Active_Corpse_For(int object_id);

	void Draw(void);
	void Clear(void);
}
