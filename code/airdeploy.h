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

// Whether an aircraft type may pass Can_Deploy_Now as a transport or carryall.
constexpr bool Allows_Aircraft_Can_Deploy_Now(bool is_carryall, int max_passengers)
{
	return(is_carryall || max_passengers > 0);
}

// Whether EventClass::DEPLOY permits an object to enter MISSION_UNLOAD.
// Non-aircraft pass unconditionally; aircraft require cargo capacity (or carryall) and loaded cargo.
constexpr bool Allows_Deploy_Event(bool is_aircraft, bool has_passenger_capacity, bool is_carryall, int cargo_count)
{
	if (!is_aircraft) {
		return(true);
	}
	return((has_passenger_capacity || is_carryall) && cargo_count > 0);
}

}
