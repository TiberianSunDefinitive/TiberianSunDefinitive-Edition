/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace WaypointLine {

inline constexpr int PATTERN_LENGTH = 16;

inline constexpr bool DASH_PATTERN[PATTERN_LENGTH] = {
	true, true, true, true, true,
	false, false, false,
	true, true, true, true, true,
	false, false, false
};

inline constexpr unsigned RALLY_STEP_MS = 32u;
inline constexpr unsigned WAYPOINT_STEP_MS = 64u;
inline constexpr int UI_SCOPE_PAD = 6;

struct StrokePass
{
	int Dy;
	bool IsShadow;
};

// Back-to-front draw order: shadow below, mid stroke, then top stroke.
inline constexpr StrokePass STROKE_PASSES[3] = {
	{2, true},
	{1, false},
	{0, false}
};

// Advances backward through the 16-pixel pattern so dashes march forward.
// Both 32 ms and 64 ms divide 2^32 evenly modulo 16, so uint32 clock wrap stays seamless.
inline constexpr int Dash_Phase(unsigned clock_ms, unsigned step_ms) noexcept
{
	if (step_ms == 0u) {
		return 0;
	}
	unsigned const step = clock_ms / step_ms;
	return static_cast<int>((0u - step) % static_cast<unsigned>(PATTERN_LENGTH));
}

// The part of the next step already gone by (0..1): the GPU's lines move on by it, so the dashes
// march without steps however far the camera is zoomed in.
inline constexpr float Dash_Slide(unsigned clock_ms, unsigned step_ms) noexcept
{
	return step_ms == 0u ? 0.0f : static_cast<float>(clock_ms % step_ms) / static_cast<float>(step_ms);
}

inline void Copy_Dash_Pattern(bool (&out)[PATTERN_LENGTH]) noexcept
{
	for (int i = 0; i < PATTERN_LENGTH; i++) {
		out[i] = DASH_PATTERN[i];
	}
}

}
