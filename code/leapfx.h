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

namespace LeapFXMath
{
	struct Legs;
}

/*
 * The look of a cliff leap (leap.cpp): the crash of a vehicle that only drops, and the spring of one that leaps both
 * ways. Presentation only: the leap reports its progress here, nothing is saved, checksummed or read back, and no
 * simulation random number is drawn.
 */
namespace LeapFX
{
	// The leap's timeline this tick: ticks done, lead ticks on the ground (run-up or crouch) and ticks in the air.
	void Progress(UnitClass const & unit, bool spring, int tick, int lead, int air);
	// The vehicle leaves the ground at 'at'.
	void Takeoff(UnitClass const & unit, bool spring, Coord const & at);
	// It comes down at 'at' after falling fall_leptons from the top of its arc.
	void Landed(UnitClass const & unit, bool spring, Coord const & at, int fall_leptons);

	// Adds the leap's body motion to a voxel vehicle's idle pose.
	void Pose(UnitClass const & unit, IdleAnim::DrawPose & pose);
	// Height to draw a sprite body at, about its feet; 1 when no leap moves it.
	float Sprite_Height(UnitClass const & unit);
	// Share of a cliff's shade on the ground below that reaches the unit; 1 when it is not leaping.
	float Ground_Shade(UnitClass const & unit);
	// Walk frame a sprite body holds while it leaps: -1 for none, -2 for its standing frame.
	int Sprite_Walk_Frame(UnitClass const & unit, int walk_frames);
	// The same for a body with legs that move by themselves: its crouch, its feet in the air and its landing. As it stands when no spring leap moves it.
	LeapFXMath::Legs Legs_Of(UnitClass const & unit);

	void Clear(void);
}
