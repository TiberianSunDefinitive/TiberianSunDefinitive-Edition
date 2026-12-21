/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace UnitIdle {

inline constexpr bool Should_Advance(int idle_rate, bool moving_now, unsigned int frame) noexcept
{
	return idle_rate > 0 && !moving_now && (frame % static_cast<unsigned int>(idle_rate)) == 0u;
}

inline constexpr int Select_Frame(
	int start_idle_frame,
	int idle_frames,
	int start_walk_frame,
	int walk_frames,
	int facing,
	unsigned int idle_counter,
	int shape_frame_count) noexcept
{
	int const frames = (idle_frames > 0) ? idle_frames : walk_frames;
	if (frames <= 0 || facing < 0) {
		return -1;
	}
	int const start = (start_idle_frame >= 0) ? start_idle_frame : start_walk_frame;
	if (start < 0) {
		return -1;
	}
	int const step = static_cast<int>(idle_counter % static_cast<unsigned int>(frames));
	int const candidate = start + facing * frames + step;
	if (shape_frame_count > 0 && (candidate < 0 || candidate >= shape_frame_count)) {
		return -1;
	}
	return candidate;
}

}
