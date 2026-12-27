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
#include <limits>

namespace JumpjetConfig {

inline constexpr int UNSET_INT = std::numeric_limits<int>::min();
inline constexpr double UNSET_DOUBLE = -std::numeric_limits<double>::max();
inline constexpr double TWO_PI = 6.283185307179586476925286766559;

constexpr int Effective_Turn_Rate(int type_val, int rule_val)
{
	return(std::max(0, (type_val != UNSET_INT) ? type_val : rule_val));
}

constexpr int Effective_Speed(int type_val, int rule_val)
{
	return(std::max(0, (type_val != UNSET_INT) ? type_val : rule_val));
}

constexpr double Effective_Climb(double type_val, double rule_val)
{
	return(std::max(0.0, (type_val != UNSET_DOUBLE) ? type_val : rule_val));
}

// A cell lists a jumpjet only while it stands there, so in flight means off the ground.
constexpr int Effective_Cruise_Height(int type_val, int rule_val)
{
	return(std::max(1, (type_val != UNSET_INT) ? type_val : rule_val));
}

constexpr double Effective_Acceleration(double type_val, double rule_val)
{
	return(std::max(0.0, (type_val != UNSET_DOUBLE) ? type_val : rule_val));
}

constexpr double Effective_Wobbles_Per_Second(bool no_wobbles, double type_val, double rule_val)
{
	if (no_wobbles) {
		return(0.0);
	}
	return(std::max(0.0, (type_val != UNSET_DOUBLE) ? type_val : rule_val));
}

constexpr int Effective_Wobble_Deviation(bool no_wobbles, int type_val, int rule_val)
{
	if (no_wobbles) {
		return(0);
	}
	return((type_val != UNSET_INT) ? type_val : rule_val);
}

constexpr int Effective_Cloak_Detection_Radius(int type_val, int rule_val)
{
	return((type_val != UNSET_INT) ? type_val : rule_val);
}

constexpr double Speed_Fraction(double current_speed, int effective_speed)
{
	if (effective_speed <= 0) {
		return(0.0);
	}
	return(current_speed / effective_speed);
}

constexpr double Wobble_Step(bool no_wobbles, double type_wobbles_per_sec, double rule_wobbles_per_sec)
{
	double const wps = Effective_Wobbles_Per_Second(no_wobbles, type_wobbles_per_sec, rule_wobbles_per_sec);
	if (wps <= 0.0) {
		return(0.0);
	}
	return(TWO_PI / (15.0 / wps));
}

constexpr bool Has_Custom_Config(
	int turn_rate,
	int speed,
	double climb,
	int cruise_height,
	double acceleration,
	double wobbles_per_sec,
	int wobble_deviation,
	int cloak_detection_radius,
	bool no_wobbles)
{
	return(turn_rate != UNSET_INT
		|| speed != UNSET_INT
		|| climb != UNSET_DOUBLE
		|| cruise_height != UNSET_INT
		|| acceleration != UNSET_DOUBLE
		|| wobbles_per_sec != UNSET_DOUBLE
		|| wobble_deviation != UNSET_INT
		|| cloak_detection_radius != UNSET_INT
		|| no_wobbles);
}

}
