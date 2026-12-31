/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "keepstate.h"

class Cell;
class InfantryClass;
class TechnoClass;

/*
 * The cliff jump (Definitive rules): a soldier beside a cliff whose own player clicks him down to about the same
 * spot below ten times in a row walks to the edge, jumps off and dies. The clicks are counted on that player's machine
 * only; the jump itself is an order like any other (EventClass::CLIFF_JUMP), so every machine carries it out alike.
 * The Developer page's Cliff jumping switch (DevOptionsType::CliffJump) stops the counting. The computer never does it.
 */
namespace CliffJump {

	inline constexpr int ORDERS = 10;			// Clicks until he jumps.
	inline constexpr int CLICK_RADIUS = 3;		// Cells a click may lie from the first one.
	inline constexpr int CLICK_GAP = 300;		// Frames between two clicks before the count starts over.
	inline constexpr int EDGE_REACH = 3;		// Cells from the soldier to the edge at the first click.
	inline constexpr int WALK_REACH = 8;		// The same at the last click: the earlier orders have moved him on.

	struct Tally
	{
		int Count = 0;
		int X = 0;
		int Y = 0;
		int Frame = 0;
	};

	// Counts one click. Returns the clicks so far: 1 when this one starts a new count.
	inline int Note_Click(Tally & tally, int x, int y, int frame)
	{
		int const dx = x - tally.X;
		int const dy = y - tally.Y;
		bool const near_first = dx * dx + dy * dy <= CLICK_RADIUS * CLICK_RADIUS;
		bool const in_time = frame >= tally.Frame && frame - tally.Frame <= CLICK_GAP;
		if (tally.Count <= 0 || !near_first || !in_time) {
			tally = Tally{1, x, y, frame};
		} else {
			tally.Count++;
			tally.Frame = frame;
		}
		return(tally.Count);
	}

	// Clears pending local click/walk state.
	void Clear(void);

	// The clicks and the walks to an edge as they are now (keepstate.h).
	std::function<void()> Keep(void);

	// The local player clicked this soldier to the cell. True when he takes the jump instead of the order.
	bool Click(InfantryClass * infantry, Cell const & cell);

	// Any order sent to this object calls off a jump he is walking to; one other than a move also ends the count.
	void Other_Order(TechnoClass const * techno, bool is_move);

	// Sends the jump order of each soldier who has reached his edge. Once per logic frame.
	void Update(void);

	// The order itself, on every machine: jumps the soldier off the edge he stands at. False when he cannot.
	bool Jump(InfantryClass * infantry, Cell const & landing);
}
