/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace AirDeploy {

/// <summary>
/// Reports whether an aircraft can accept a deploy order where it is: it must be a loaded
/// passenger transport or carryall, and it cannot unload while landed on top of a structure.
/// </summary>
constexpr bool Allows_Aircraft_Can_Deploy_Now(bool is_carryall, int max_passengers, int cargo_count, bool on_ground = false, bool has_cell_building = false, bool drop_cell_passable = true)
{
	if (!is_carryall && max_passengers <= 0) {
		return(false);
	}
	if (cargo_count <= 0) {
		return(false);
	}
	if (on_ground && has_cell_building) {
		return(false);
	}
	if (is_carryall && !drop_cell_passable) {
		return(false);
	}
	return(true);
}

/// <summary>
/// Reports whether EventClass::DEPLOY permits an object to enter MISSION_UNLOAD.
/// </summary>
constexpr bool Allows_Deploy_Event(bool is_aircraft, bool has_passenger_capacity, bool is_carryall, int cargo_count, bool on_ground = false, bool has_cell_building = false, bool drop_cell_passable = true)
{
	if (!is_aircraft) {
		return(true);
	}
	return(Allows_Aircraft_Can_Deploy_Now(is_carryall, has_passenger_capacity ? 1 : 0, cargo_count, on_ground, has_cell_building, drop_cell_passable));
}

}
