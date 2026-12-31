/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "handstairs.h"
#include "point.h"
#include "rect.h"

class InfantryClass;
class UnitClass;

/*
 * Soldiers who board or leave a carrier whose model has a rear ramp walk over it as their own models. In the game they are aboard from one
 * moment to the next; only where they are drawn changes. Nothing here is saved or read by the game.
 */
namespace CarrierWalk
{
	struct Step
	{
		HandStairs::Shift Shift;	// From where he is, or from the draw point of the carrier once he is aboard.
		bool Aboard = false;
		int ZAdjust = 0;			// The carrier's, for one who is aboard.
		float Shows = 1.0f;
		float Over = 0.0f;			// Pixels above his draw point from which on the hull hides him. 0: nowhere.
		bool Moves = false;
		float Clip = 0.0f;			// Turns of the walking clip.
	};

	// The game has just taken him aboard, or put him on the ground. False when no such walk can be shown.
	bool Board(UnitClass const & carrier, InfantryClass const & soldier);
	bool Leave(UnitClass const & carrier, InfantryClass const & soldier);

	// False when he is drawn where he is. Also begins the walk of one who takes the last step to his carrier.
	bool Walks(InfantryClass const & soldier, Step & step);

	// Those who are aboard in the game and still on their way: with the carrier, which was drawn like this.
	void Draw_Aboard(UnitClass const & carrier, Point2D const & point, Rect const & clip, int brightness);

	void Clear(void);
}
