/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>

// Node array sizes for the random map generator's spreads: a spread writes a node for every
// neighbour it queues, and the array it writes them into never grows.

namespace RMGSpread
{
	// Most nodes a spread can write: its seeds, and one per direction for every cell it takes.
	constexpr int Node_Bound(int cells_taken, int directions, int seeds = 1)
	{
		return(seeds + directions * std::max(0, cells_taken));
	}

	// Seed_Lake takes at most max(76, spread_limit) cells, and a swamp grown in the lake reuses the array for up to 200.
	constexpr int Lake_Nodes(int spread_limit)
	{
		return(Node_Bound(std::max(std::max(76, spread_limit), 200), 4));
	}

	// Seed_Arctic_Lake takes at most max(76, spread_limit) cells.
	constexpr int Arctic_Lake_Nodes(int spread_limit)
	{
		return(Node_Bound(std::max(76, spread_limit), 4));
	}
}
