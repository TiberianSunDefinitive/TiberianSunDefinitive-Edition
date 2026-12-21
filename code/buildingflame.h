/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Cooldown rules for repeated building damage-flame spawns (#304).

#pragma once

#include <cstdint>

namespace BuildingFlame {

inline int Sanitize_Block_Frames(int frames)
{
	return(frames > 0 ? frames : 0);
}

inline bool Should_Block_Spawn(int block_frames, int last_spawn_frame, int current_frame)
{
	if (block_frames <= 0 || last_spawn_frame < 0) {
		return(false);
	}
	std::int64_t const elapsed = static_cast<std::int64_t>(current_frame) - static_cast<std::int64_t>(last_spawn_frame);
	return(elapsed < static_cast<std::int64_t>(block_frames));
}

inline int Updated_Last_Spawn_Frame(int block_frames, int previous_last_spawn_frame, int current_frame, bool spawned_any_flame)
{
	if (block_frames <= 0 || !spawned_any_flame) {
		return(previous_last_spawn_frame);
	}
	return(current_frame);
}

}
