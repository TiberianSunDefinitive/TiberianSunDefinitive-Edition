/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdlib>

/*
 * Deterministic exit-cell order and unload-facing selection for ground transports (unit.cpp).
 * Pure arithmetic on the 8-way facing grid (0 = N .. 7 = NW, clockwise) and 256-step compass,
 * with no engine or drawing state, so the simulation stays lockstep-safe and unit-tested.
 */
namespace TransportExit
{
	inline constexpr int FACING_STEPS = 8;

	// Adjacent-cell offsets from the bow facing: front first, then flanking neighbours round to the stern.
	inline constexpr int FRONT_ORDER[FACING_STEPS] = { 0, 1, 7, 2, 6, 3, 5, 4 };

	// Returns the step-th (0..7) adjacent facing to try when unloading a passenger.
	// Rear-door transports keep the stock clockwise sweep from stock_rear_facing8.
	// Front-ramp transports start straight ahead (hull_facing8) and fan out symmetrically round to the back.
	inline int Exit_Facing_At(int hull_facing8, int stock_rear_facing8, bool front_unload, int step)
	{
		int const k = step & 7;
		if (front_unload) {
			return((hull_facing8 + FRONT_ORDER[k]) & 7);
		}
		return((stock_rear_facing8 + k) & 7);
	}

	// Shortest circular distance on the 256-step compass (0..128).
	inline int Dir256_Delta(int a, int b)
	{
		int const d = static_cast<int>(static_cast<signed char>((a - b) & 0xFF));
		return(std::abs(d));
	}

	// Scores a candidate exit cell facing (0..7) for a front-unloading transport in Desired_Load_Dir:
	// passable cells start at +128 minus the circular turn cost from the current bow heading, so an open
	// front cell wins with zero turn and a blocked front picks the nearest clear neighbour.
	inline int Front_Load_Score(bool passable, int candidate_facing8, int bow_dir256)
	{
		return((passable ? 128 : -128) - Dir256_Delta((candidate_facing8 & 7) << 5, bow_dir256));
	}

	// Hull facing a transport should turn to before unloading into best_exit_facing8:
	// bow-ramp transports face the exit cell; rear-door transports turn their stern to it.
	inline int Unload_Hull_Facing(int best_exit_facing8, bool front_unload)
	{
		return(front_unload ? (best_exit_facing8 & 7) : ((best_exit_facing8 + 4) & 7));
	}
}
