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

class InfantryClass;
class ShapeSet;
class TechnoClass;

namespace InfantryPhysics
{
	struct KnockbackState;
}

// Render-only presentation for live knockback tumbling and flung/crushed infantry corpses.
// Bodies are thrown solely in the GPU World View when Options.InfantryRagdolls is enabled: on some computers of a match and
// not on others. So nothing here draws simulation random numbers or writes simulation state.
namespace InfantryPhysicsFX
{
	// Whether this computer shows the thrown bodies.
	bool Enabled(void);

	// Applies airborne tumble, ground skid, or nudge lean via GpuSprite_Set_Warp; returns true when caller must call GpuSprite_Clear_Warp().
	bool Apply_Live_Warp(TechnoClass const * techno, ShapeSet const * shapefile, int shapenum);

	// A blast has just killed this soldier; he may be deleted already. He flies unless he dies in an animation of his own.
	void Throw_Killed(InfantryClass const & soldier, int infantry_death, InfantryPhysics::KnockbackState const & blast);

	void Spawn_Corpse(InfantryClass const & inf, int vx_q8, int vy_q8, int vz_q8, bool under_hull, bool leave_body = true);

	// True for a dead soldier whose body was thrown: he is drawn here, not where the simulation has him.
	bool Has_Active_Corpse_For(int object_id);
	// He lives after all.
	void Forget(int object_id);

	// The simulation has left a body (Rule->DeadBodies) for this soldier, who fell where he stood or was run over; it is gone again.
	void Note_Stock_Body(InfantryClass const & soldier, int anim_id);
	void Note_Crushed(InfantryClass const & soldier, int vx_q8, int vy_q8, int anim_id);
	void Stock_Body_Gone(int anim_id);

	enum class StockBody {
		InPlace,
		Hidden,		// The soldier's own body is drawn, or he is still flying, went under water, or lies where the player cannot see.
		Moved,		// He lies at another place.
	};
	StockBody Stock_Body(int anim_id, Coord & lies);

	void Draw(void);
	void Clear(void);
}
