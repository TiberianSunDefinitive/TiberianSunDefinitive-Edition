/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "halfcliff.h"

// The pieces of a creek and what runs like one: the creek under a small bridge. What is seen and heard asks here whether a
// cell holds running water; the tile numbers are those of the further sets (halfcliff.h).

namespace CreekSet
{
	constexpr int FIRST_TILE = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CREEKS].FirstTile;
	constexpr int TILES = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CREEKS].Room;
	constexpr int FIRST_FALL = FIRST_TILE + 36;		// two pieces fall over a cliff
	constexpr int FALLS = 2;

	constexpr bool Is_Piece(int tile) { return(tile >= FIRST_TILE && tile < FIRST_TILE + TILES); }
	constexpr bool Is_Fall(int tile) { return(tile >= FIRST_FALL && tile < FIRST_FALL + FALLS); }

	// Does a creek run over this cell of a tile, in the open or under a small bridge?
	constexpr bool Is_Running(int tile, int subtile)
	{
		constexpr int FIRST_BRIDGE = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SMALL_BRIDGES].FirstTile;
		return(Is_Piece(tile) || (tile >= FIRST_BRIDGE && tile < FIRST_BRIDGE + HalfCliff::SMALL_BRIDGE_COUNT && HalfCliff::Is_Over_Creek(tile - FIRST_BRIDGE, subtile)));
	}
}
