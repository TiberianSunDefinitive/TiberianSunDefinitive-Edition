/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// How a soldier that Tiberium hurts keeps clear of it: what a Tiberium cell costs the path finder and
// when and where an idle soldier steps off. The decisions read only synced state and carry no state
// of their own, so every machine reaches the same answer. Kept free of game types so it can be tested.
namespace TibAvoid
{
	// A soldier on a Tiberium cell is looked at once per this many frames, staggered by its ID.
	constexpr int CHECK_PERIOD = 16;

	// A step-off cell is searched for out to this many cells from the soldier.
	constexpr int SEARCH_RADIUS = 3;

	constexpr float DEFAULT_COST = 3.0f;
	constexpr float MAX_COST = 20.0f;


	// The cost of a step is multiplied by this when it enters a Tiberium cell; it never goes below one,
	// so a route is dearer but never closed.
	constexpr float Cost_Multiplier(bool active, bool hurt, bool tiberium_cell, float setting)
	{
		return((active && hurt && tiberium_cell) ? (setting < 1.0f ? 1.0f : (setting > MAX_COST ? MAX_COST : setting)) : 1.0f);
	}


	constexpr bool Is_Due(int frame, int id)
	{
		return(((frame + id * 3) % CHECK_PERIOD + CHECK_PERIOD) % CHECK_PERIOD == 0);
	}


	// What the step-off test needs to know about a soldier.
	struct Soldier
	{
		bool Active = true;				// The rule is on for this ruleset.
		bool Hurt = true;				// Tiberium hurts it (not proof, not a healer, alive).
		bool On_Tiberium = true;		// It stands on a damaging Tiberium cell.
		bool Has_Destination = false;	// A move order is still being carried out.
		bool Has_Target = false;		// It has a target (combat).
		bool In_Radio_Contact = false;	// Loading, garrisoning, being picked up, a repair or heal.
		bool Tethered = false;
		bool Uninterruptible = false;	// A death, fall or other animation that cannot be broken.
		bool In_Team = false;			// A script or AI team steers it.
		bool Holds_Ground = false;		// Stance Hold Ground: it never leaves its spot.
		bool Held_Prone = false;
		bool Order_Needs_Cell = false;	// Capture, sabotage, C4, enter, harvest and the like.
		bool Idle_Mission = true;		// Guard, area guard, stopped, or a finished move.
	};


	constexpr bool Should_Step_Off(Soldier const & s)
	{
		return(s.Active && s.Hurt && s.On_Tiberium && !s.Has_Destination && !s.Has_Target && !s.In_Radio_Contact && !s.Tethered &&
			!s.Uninterruptible && !s.In_Team && !s.Holds_Ground && !s.Held_Prone && !s.Order_Needs_Cell && s.Idle_Mission);
	}


	struct Spot
	{
		int X;
		int Y;
		bool Found;
	};


	// The nearest cell within SEARCH_RADIUS of (x, y) that the soldier may enter and that holds no
	// Tiberium, by squared distance, ties going to the first in a fixed scan order (top row first,
	// left to right). free_cell(x, y) says the cell is enterable and unoccupied; tiberium_cell(x, y)
	// says it is a damaging Tiberium cell. radius narrows the search (one for the cells adjacent).
	template<typename FreeFn, typename TiberiumFn>
	Spot Find_Step_Off(int x, int y, FreeFn free_cell, TiberiumFn tiberium_cell, int radius = SEARCH_RADIUS)
	{
		Spot best = {0, 0, false};
		int best_distance = 0;
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				if (dx == 0 && dy == 0) continue;
				int const distance = dx * dx + dy * dy;
				if (best.Found && distance >= best_distance) continue;
				if (!free_cell(x + dx, y + dy) || tiberium_cell(x + dx, y + dy)) continue;
				best = {x + dx, y + dy, true};
				best_distance = distance;
			}
		}
		return(best);
	}
}
