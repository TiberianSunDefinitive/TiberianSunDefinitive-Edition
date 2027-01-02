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

	/// Maximum horizontal (planar) distance in leptons reachable by a ballistic projectile launched at `speed`
	/// under `gravity` to a target `height` leptons above (negative: below) the launch point. Returns 0 when no
	/// ballistic solution exists. Pure IEEE square root, so every machine agrees.
	inline int Max_Ballistic_Planar(int speed, int height, double gravity)
	{
		if (speed <= 0 || gravity <= 0.0) {
			return(0);
		}
		double const v = (double)speed;
		double const vsq = v * v;
		double const rad = vsq * vsq - 2.0 * vsq * (double)height * gravity;
		if (rad <= 0.0) {
			return(0);
		}
		double const reach = std::sqrt(rad) / gravity;
		return(reach >= 1.0 ? (int)reach : 0);
	}

	/// When a ballistic projectile hits terrain at `ground_z`, should its impact Z be clamped onto `ground_z`?
	/// Westwood's `ground_z - 100 < new_z` test kept horizontally moving shells that struck a tall cliff face from
	/// snapping onto the plateau above, but steep lobbed artillery shells routinely descend 101..180 leptons past
	/// the surface in a single tick and were left underground (breaking near-ground blast and terrain effects).
	/// Any shell that was at or above `ground_z` on the previous tick crossed down through the ground from above
	/// and belongs on `ground_z`.
	inline constexpr bool Should_Clamp_Impact_To_Ground(int old_z, double new_z, int ground_z, int cliff_tolerance = 100)
	{
		return(new_z > (double)(ground_z - cliff_tolerance) || old_z >= ground_z);
	}

	/// When a ground unit with a minimum-range weapon (`min_range > 0`) cannot fire at a target at `(dist3d, dist2d)`
	/// with height advantage `shooter_above_target = shooter_z - target_z`, determines whether it is blocked by being
	/// too close (inside `min_range` or steeper than the 45-degree downward ground firing angle). Returns the starting
	/// outward retreat radius in leptons (`> 0`), or 0 when the unit is not too close.
	inline constexpr int Min_Range_Retreat_Start(int min_range, int dist3d, int dist2d, int shooter_above_target, int step_pad)
	{
		if (min_range <= 0) {
			return(0);
		}
		bool const inside_min = (dist3d < min_range);
		bool const cliff_steep = (shooter_above_target > 0 && shooter_above_target >= dist2d);
		if (!inside_min && !cliff_steep) {
			return(0);
		}
		return(std::max(min_range, shooter_above_target) + step_pad);
	}
}
