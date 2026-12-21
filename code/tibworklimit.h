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
#include <cstdint>

namespace TibWorkLimit {

inline constexpr int DEFAULT_SPREAD_MAX = 25;
inline constexpr int DEFAULT_GROWTH_MAX = 50;
inline constexpr int DEFAULT_PASS_MIN = 5;
inline constexpr int MAX_WORK_LIMIT = 10000;

constexpr int Sanitize_Spread_Limit(int value)
{
	if (value <= 0) {
		return(DEFAULT_SPREAD_MAX);
	}
	return(std::min(value, MAX_WORK_LIMIT));
}

constexpr int Sanitize_Growth_Limit(int value)
{
	if (value <= 0) {
		return(DEFAULT_GROWTH_MAX);
	}
	return(std::min(value, MAX_WORK_LIMIT));
}

// Computes the overflow-safe per-pass work cap, preserving stock [5, max_limit] when max_limit >= 5.
inline int Compute_Pass_Cap(int queue_count, double percentage, int max_limit)
{
	int const safe_max = std::clamp(max_limit, 1, MAX_WORK_LIMIT);
	int const min_floor = std::min(DEFAULT_PASS_MIN, safe_max);
	if (queue_count <= 0 || !std::isfinite(percentage) || percentage <= 0.0) {
		return(min_floor);
	}
	double const scaled = double(queue_count) * percentage;
	if (!std::isfinite(scaled) || scaled <= double(min_floor)) {
		return(min_floor);
	}
	if (scaled >= double(safe_max)) {
		return(safe_max);
	}
	int64_t const trunc = static_cast<int64_t>(scaled);
	return(static_cast<int>(std::clamp<int64_t>(trunc, min_floor, safe_max)));
}

}
