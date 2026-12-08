/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "seatlimit.h"

#include <algorithm>

/*
 * Pure layout and leader-selection math for the Classic 640x400 multiplayer score screen
 * (mpscore.cpp) and 16-player score tally safety. Header-only so unit tests verify the
 * exact production bounds without pulling in the full game engine.
 */
namespace MultiScoreLayout
{
	constexpr int MAX_NAMES = SeatLimit::MAX_SEATS;		// 16: matches MAX_MULTI_NAMES / MAX_PLAYERS.
	constexpr int SURFACE_HEIGHT = 400;
	constexpr int PANEL_BOTTOM = 355;					// Column frame runs y = 40..355 on the 640x400 surface.

	struct RowMetricsType
	{
		int StartY;
		int StepY;
		int BandH;
		int BandOffY;
		int BarH;
	};

	/// Computes row pitch and band/bar heights so 1..16 rows stay strictly inside the 640x400 panel.
	constexpr RowMetricsType Compute_Rows(int count)
	{
		if (count <= 8) {
			return(RowMetricsType{80, 35, 30, -5, 20});
		}
		int const rows = std::clamp(count, 9, MAX_NAMES);
		int const step = std::max(16, 276 / rows);
		int const band = std::max(14, step - 2);
		int const bar = std::min(14, std::max(10, step - 3));
		return(RowMetricsType{74, step, band, -1, bar});
	}

	/// Picks the winning tallied score entry [0..min(num_scores, max_names)) by highest score,
	/// ignoring entries whose associated house pointer/tag is null/invalid (-1).
	template<typename HouseHandle>
	inline int Best_Score_Index(int const * scores, HouseHandle const * houses, int num_scores, int max_names, HouseHandle invalid)
	{
		if (scores == nullptr || houses == nullptr || num_scores <= 0 || max_names <= 0) {
			return(-1);
		}
		int const count = std::min(num_scores, max_names);
		int bestScore = 0;
		int bestIndex = -1;
		for (int i = 0; i < count; i++) {
			if (houses[i] != invalid) {
				if (bestIndex == -1 || bestScore < scores[i]) {
					bestScore = scores[i];
					bestIndex = i;
				}
			}
		}
		return(bestIndex);
	}
}
