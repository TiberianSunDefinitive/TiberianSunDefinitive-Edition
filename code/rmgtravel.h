/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "cell.h"

#include <vector>

// How far a tank drives on the map that is being made: for the passes of the random map generator that open ways or could
// close them. Distances count 5 for a cell and 7 for one across a corner.

namespace RMGTravel
{
	// What a tank finds on a cell.
	struct Footing
	{
		bool IsOpen = false;
		bool IsBridge = false;
		bool IsSteep = false;		// a slope across a corner, two levels high
		int Height = 0;
	};

	// A way underground from one cell to another, for the ground does not show it. It is driven in this direction only.
	struct Link
	{
		Cell From;
		Cell To;
		int Cost;
	};

	std::vector<Footing> Look_At_Footing(void);

	// Can a tank go from a cell to the next one?
	bool Is_Step(Footing const & from, Footing const & to);

	// How far a tank drives from a cell to every other one. -1 where it cannot go.
	std::vector<int> Distances_From(Cell const & start, std::vector<Footing> const & footing, std::vector<Link> const & links = std::vector<Link>());

	// The ways of the players on this map: how far it is from start to start, and which cells they reach.
	struct Travel
	{
		std::vector<Cell> Starts;
		std::vector<int> Far;
		std::vector<unsigned char> Reached;		// By how many players, for every cell.
		int Most = 0;							// The most players one and the same cell is reached by.

		// How much ground lies nearest to each start. Kept only when they are asked for.
		std::vector<int> Nearest;

		void Measure(void);
		void Measure(std::vector<Footing> const & footing, std::vector<Link> const & links, bool is_with_nearest);

		// Do all players reach this cell? Where some starts still lie apart from each other, as many as reach any cell.
		bool Is_Reached(Cell const & cell) const;

		int Between(int from, int to) const { return(Far[from * Starts.size() + to]); }
	};
}
