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

namespace CrewCount {

inline constexpr int DEFAULT_COUNT = 1;
inline constexpr int MAX_COUNT = 32;

constexpr int Sanitize(int value)
{
	return(std::clamp(value, 0, MAX_COUNT));
}

constexpr int Survivor_Count(bool is_crew, int crew_count)
{
	return(is_crew ? Sanitize(crew_count) : 0);
}

}
