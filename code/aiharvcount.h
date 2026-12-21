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

namespace AIHarvCount {

inline constexpr int DEFAULT_BY_DIFF[3] = {2, 2, 1};

// Returns the target harvesters per refinery for the given mode and difficulty.
// Difficulty index follows DiffType (0 = Easy, 1 = Normal, 2 = Hard).
constexpr int Multiplier(bool is_campaign, bool one_in_singleplayer, int difficulty, int const * list, int list_count)
{
	if (is_campaign && one_in_singleplayer) {
		return(1);
	}
	if (list != nullptr && list_count > 0) {
		int const idx = std::clamp(difficulty, 0, list_count - 1);
		return(std::max(0, list[idx]));
	}
	int const idx = std::clamp(difficulty, 0, 2);
	return(DEFAULT_BY_DIFF[idx]);
}

}
