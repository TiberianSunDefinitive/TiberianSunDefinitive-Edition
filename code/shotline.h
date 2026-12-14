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
#include <cmath>

/// <summary>
/// When the ground between a shooter and its target stops a straight shot: a railgun beam, or a homing projectile on
/// its direct leg. A straight line from a cliff top to a target below dips under the plateau it crosses, and a line
/// from the foot of a cliff to a target on top meets the cliff face; neither is in the way of a shot fired over the
/// edge. Only ground that rises above both ends of the shot stops it. Integer leptons throughout, so every machine
/// agrees.
/// </summary>
namespace ShotLine
{
	/// Ground no higher than this does not stop a shot between ends standing on these ground heights. Half a height
	/// level above the higher end absorbs slope rounding.
	inline constexpr int Block_Height(int ground_a, int ground_b, int level)
	{
		return(std::max(ground_a, ground_b) + level / 2);
	}

	/// Does a projectile in flight pass this ground? Ground of the raised end (the cliff top it was fired from or
	/// up to) is passed; ground at the lower end's level is the ground a shot lands on, and ground above both ends is
	/// in the way.
	inline constexpr bool Passes_Ground(int ground, int launch_ground, int target_ground, int level)
	{
		return(ground > std::min(launch_ground, target_ground) + level / 2 && ground <= Block_Height(launch_ground, target_ground, level));
	}

	/// Is the straight line from (x0, y0, z0) to (x1, y1, z1) stopped by the ground? It is sampled every `spacing`
	/// leptons of flat distance, both ends excluded; `height(x, y)` returns the ground height there. The line is
	/// stopped where the ground rises above both the line and Block_Height of its two ends.
	template<typename Height>
	bool Line_Blocked(int x0, int y0, int z0, int x1, int y1, int z1, int level, int spacing, Height height)
	{
		long long const dx = (long long)x1 - x0;
		long long const dy = (long long)y1 - y0;
		long long const dz = (long long)z1 - z0;
		long long const flat = (long long)std::sqrt((double)(dx * dx + dy * dy));	// IEEE square root: the same everywhere.
		int const steps = spacing > 0 ? (int)(flat / spacing) : 0;
		if (steps < 2) {
			return(false);
		}
		int const block = Block_Height(height(x0, y0), height(x1, y1), level);
		for (int step = 1; step < steps; step++) {
			int const x = x0 + (int)(dx * step / steps);
			int const y = y0 + (int)(dy * step / steps);
			int const z = z0 + (int)(dz * step / steps);
			int const ground = height(x, y);
			if (ground > z && ground > block) {
				return(true);
			}
		}
		return(false);
	}
}
