/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class AbstractClass;
class TechnoClass;
class UnitClass;
class WarheadTypeClass;

namespace IdleAnim
{
	struct DrawPose;
}

/*
 * The look of a contact weapon at work (tertiary.h; the crusher rollers of the Devil's Tongue): the drums turn, sparks
 * come off metal and dust off masonry at the pinch line between them, and the nose shudders a little. Presentation
 * only: the simulation reports its bites here, nothing is saved, checksummed or read back, and no simulation random
 * number is drawn. The Classic view shows none of it. Sparks follow [Video] ImpactSparks; sparks, dust and glow follow
 * the Developer page's "Tracers and impacts".
 */
namespace RollerFX
{
	// The contact weapon of 'unit' is about to bite 'target', a techno or the cell of a wall.
	void Bite(TechnoClass const & unit, AbstractClass const * target);
	// Is this hit a contact weapon's? combat.cpp then leaves the per-hit flash, scorch and sparks out.
	bool Is_Bite(TechnoClass const * source, WarheadTypeClass const * warhead);

	// The drum variant (0 .. count - 1) to draw the unit with now; turns the drums on by the time since the last draw.
	int Drum_Variant(UnitClass const & unit, int count);
	// The same for its 3D model, whose drums are turned: radians, 0 .. a quarter of a turn.
	float Drum_Angle(UnitClass const & unit);
	// Adds the shudder of the nose to a voxel vehicle's idle pose.
	void Pose(UnitClass const & unit, IdleAnim::DrawPose & pose);

	// combatfx.cpp, once per rendered frame after HitSparks::Render. A benchmark run logs what bit and what was drawn ("BENCH rollers").
	void Render(void);
	// Scenario start and load.
	void Clear(void);
}
