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

namespace TibSpreadStage {

inline constexpr int USE_LEGACY_MIN_STAGE = -1;
inline constexpr int USE_LEGACY_SPAWN_STAGE = -1;
inline constexpr int DEFAULT_SPAWN_STAGE = 5;

// Preserves stock (overlay_data > heap_id / 2) when configured_min is negative;
// explicit non-negative values use inclusive threshold (overlay_data >= configured_min).
constexpr bool Can_Spread_At_Stage(int overlay_data, int configured_min, int tiberium_heap_id)
{
	if (configured_min < 0) {
		return(overlay_data > (tiberium_heap_id / 2));
	}
	return(overlay_data >= configured_min);
}

// Clamps the spawn stage to [0, max(0, frame_count - 1)], using DEFAULT_SPAWN_STAGE when omitted.
constexpr int Effective_Spawn_Stage(int configured_spawn, int frame_count)
{
	int const raw = (configured_spawn < 0) ? DEFAULT_SPAWN_STAGE : configured_spawn;
	int const max_stage = std::max(0, frame_count - 1);
	return(std::clamp(raw, 0, max_stage));
}

}
