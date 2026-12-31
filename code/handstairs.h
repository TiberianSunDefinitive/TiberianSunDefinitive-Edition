/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class BuildingClass;
class InfantryClass;
class TechnoClass;

/*
 * Soldiers who leave a Hand of Nod come up the stairs of its model. In the game they appear on the ground before the door and walk away; only
 * where they are drawn changes, and only while that model stands there. Nothing here is saved or read by the game.
 */
namespace HandStairs
{
	// How a soldier is drawn, from where he is.
	struct Shift
	{
		float X = 0.0f, Y = 0.0f;	// Tactical pixels.
		int ZAdjust = 0;			// He is under the ground, so farther back than his feet look.
		float Turn = 0.0f;			// Radians counter-clockwise.
	};

	// He has just been put before the door and will walk to the cell south of it.
	void Note(BuildingClass const & hand, TechnoClass const & soldier);

	// False when he is drawn where he is.
	bool Climbs(InfantryClass const & soldier, Shift & shift);

	void Clear(void);
}
