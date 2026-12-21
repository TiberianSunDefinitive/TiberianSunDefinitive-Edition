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
#include <climits>
#include <cmath>

namespace BuildTimeMult {

inline constexpr double DEFAULT_MULTIPLIER = 1.0;
inline constexpr double MAX_MULTIPLIER = 1000.0;

inline double Sanitize(double value)
{
	if (!std::isfinite(value) || value <= 0.0) {
		return(DEFAULT_MULTIPLIER);
	}
	return(std::min(value, MAX_MULTIPLIER));
}

// Scales build time by multiplier, leaving the integer untouched at the default 1.0.
inline int Apply(int base_time, double multiplier)
{
	if (multiplier == DEFAULT_MULTIPLIER || base_time <= 0) {
		return(base_time);
	}
	double const scaled = double(base_time) * Sanitize(multiplier);
	if (!std::isfinite(scaled) || scaled <= 1.0) {
		return(1);
	}
	if (scaled >= double(INT_MAX)) {
		return(INT_MAX);
	}
	return(int(scaled));
}

}
