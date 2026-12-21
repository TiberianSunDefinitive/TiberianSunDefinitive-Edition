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


/*
 * Presentation-only body lean of a car-mode wheeled vehicle in a turn: a motorcycle leans into the
 * turn, a car rolls a little out of it on its suspension. Nothing here is read by the simulation.
 */
namespace BodyLean
{
	double const PI = 3.14159265358979323846;

	// A vehicle at top speed on an arc of this radius (leptons) takes the reference lean below.
	double const REF_RADIUS = 232.0;

	double const BIKE_REF_DEGREES = 25.0;
	double const BIKE_MAX_DEGREES = 35.0;
	double const CAR_REF_DEGREES = 2.5;
	double const CAR_MAX_DEGREES = 4.0;

	/*
	 * Roll in radians, positive tipping the hull to its left as idleanim.h's Roll does. `speed` and
	 * `max_speed` are leptons per tick, `yaw16` the heading change per tick in 16-bit units (positive
	 * clockwise, a right turn). Lateral acceleration is measured against the vehicle's own top speed, so
	 * the lean does not depend on the speed scale of a ruleset.
	 */
	inline float Roll(double speed, double yaw16, double max_speed, bool motorcycle)
	{
		if (!(speed > 0.0) || !(max_speed > 0.0)) {
			return(0.0f);
		}
		double const omega = yaw16 * (2.0 * PI / 65536.0);
		double const lateral = speed * omega * REF_RADIUS / (max_speed * max_speed);
		double const ref = (motorcycle ? BIKE_REF_DEGREES : CAR_REF_DEGREES) * PI / 180.0;
		double const cap = (motorcycle ? BIKE_MAX_DEGREES : CAR_MAX_DEGREES) * PI / 180.0;
		double const angle = std::clamp(std::atan(std::tan(ref) * lateral), -cap, cap);
		return(static_cast<float>(motorcycle ? -angle : angle));
	}
}
