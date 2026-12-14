/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Which veinhole's patch a vein cell is drawn as part of (render side only; the simulation is only read).
//
// The simulation claims a cell for a monster (its GrowthState) only inside the local map and across a height step of
// less than two, but CellClass::Place_Veins turns all four neighbours of every new solid vein cell into thin veins with
// no such check. Those thin fringe cells belong to the patch on screen (their frames join only toward their solid,
// claimed neighbours), so an unclaimed vein cell takes the owner of a claimed cardinal neighbour. Only a vein cell with
// no claimed neighbour at all is an orphan.

#pragma once

namespace VeinOwnerRule {

// The four cardinal neighbour offsets, in the order they are tried.
inline constexpr int NEIGHBOUR_DX[4] = { 1, -1, 0, 0 };
inline constexpr int NEIGHBOUR_DY[4] = { 0, 0, 1, -1 };

/*
 * own: the monster that claims the cell itself (a living one preferred), or null.
 * claim(dx, dy): the monster that claims the neighbour at that offset (a living one preferred), or null.
 * is_dead(m): whether that monster is dead.
 * Returns own when there is one; else, for a vein cell, the first living owner of a cardinal neighbour, else the first
 * dead one; else null (an orphan).
 */
template <class T, class Claim, class IsDead>
T const * Pick(T const * own, bool is_vein, Claim claim, IsDead is_dead)
{
	if (own != nullptr || !is_vein) {
		return own;
	}
	T const * dead_match = nullptr;
	for (int i = 0; i < 4; ++i) {
		T const * n = claim(NEIGHBOUR_DX[i], NEIGHBOUR_DY[i]);
		if (n == nullptr) {
			continue;
		}
		if (!is_dead(n)) {
			return n;
		}
		if (dead_match == nullptr) {
			dead_match = n;
		}
	}
	return dead_match;
}

}
