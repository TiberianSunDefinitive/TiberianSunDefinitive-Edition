/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// A vehicle chasing a moving target under the Definitive rules keeps its speed. Its approach spot (a cell at weapon
// range from where the target stood) goes stale as the target drives on, so without these rules it slowed down for
// the spot, stopped on it and started again from rest each time a new spot was picked. Pure logic, so the rules are
// tested on their own (tests/chasemomentum).
namespace ChaseMomentum
{
	// Does the vehicle skip the slow-down before its destination? Only while it chases a target that is moving
	// and still out of range.
	constexpr bool Keeps_Speed(bool target_moving, bool in_range)
	{
		return(target_moving && !in_range);
	}

	// Does the chaser pick a fresh spot now, before it reaches the old one? Only a ground vehicle (infantry and
	// aircraft have no Drive braking to save), when it is within the slow-down distance of the spot and the target
	// has left the cell the spot was picked against.
	constexpr bool Replan_Near_Spot(bool ground_vehicle, int moved_cells, int to_spot, int slowdown, bool target_moving)
	{
		return(ground_vehicle && target_moving && moved_cells >= 1 && to_spot < slowdown);
	}

	// The speed to drive on at when a new destination arrives mid track after a stop order cut the target speed to
	// a crawl: the vehicle's cruising speed (0.75 when damaged), never lower than the speed it was already set to.
	constexpr double Resume_Speed(double target_speed, bool damaged)
	{
		double const cruise = damaged ? 0.75 : 1.0;
		return(target_speed < cruise ? cruise : target_speed);
	}
}
