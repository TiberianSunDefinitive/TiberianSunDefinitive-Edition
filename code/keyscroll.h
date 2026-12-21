/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "facing.hh"

#include <algorithm>
#include <cstring>

namespace KeyScroll {

inline constexpr unsigned HOLD_DELAY_MS = 120u;

inline constexpr int RATE_TABLE[9] = {
	0x00E0 * 2,
	0x00C0 * 2,
	0x00A0 * 2,
	0x0080 * 2,
	0x0060 * 2,
	0x0040 * 2,
	0x0020 * 2,
	0x0010 * 2,
	0x0008 * 2
};

struct Vector
{
	int Dx = 0;
	int Dy = 0;
};

inline Vector Direction_For_Command(char const * unique_name) noexcept
{
	if (unique_name == nullptr) {
		return {0, 0};
	}
	if (std::strcmp(unique_name, "ScrollNorth") == 0) return {0, -1};
	if (std::strcmp(unique_name, "ScrollSouth") == 0) return {0, 1};
	if (std::strcmp(unique_name, "ScrollEast") == 0) return {1, 0};
	if (std::strcmp(unique_name, "ScrollWest") == 0) return {-1, 0};
	if (std::strcmp(unique_name, "ScrollNorthEast") == 0) return {1, -1};
	if (std::strcmp(unique_name, "ScrollSouthEast") == 0) return {1, 1};
	if (std::strcmp(unique_name, "ScrollSouthWest") == 0) return {-1, 1};
	if (std::strcmp(unique_name, "ScrollNorthWest") == 0) return {-1, -1};
	return {0, 0};
}

inline constexpr bool Modifiers_Match(
	unsigned bound_key,
	unsigned shift_bit,
	unsigned ctrl_bit,
	unsigned alt_bit,
	bool shift_down,
	bool ctrl_down,
	bool alt_down) noexcept
{
	return (((bound_key & shift_bit) != 0u) == shift_down)
		&& (((bound_key & ctrl_bit) != 0u) == ctrl_down)
		&& (((bound_key & alt_bit) != 0u) == alt_down);
}

inline constexpr FacingType Facing_From_Vector(int dx, int dy) noexcept
{
	int const sx = (dx > 0) ? 1 : ((dx < 0) ? -1 : 0);
	int const sy = (dy > 0) ? 1 : ((dy < 0) ? -1 : 0);
	if (sx == 0 && sy == -1) return FACING_N;
	if (sx == 1 && sy == -1) return FACING_NE;
	if (sx == 1 && sy == 0) return FACING_E;
	if (sx == 1 && sy == 1) return FACING_SE;
	if (sx == 0 && sy == 1) return FACING_S;
	if (sx == -1 && sy == 1) return FACING_SW;
	if (sx == -1 && sy == 0) return FACING_W;
	if (sx == -1 && sy == -1) return FACING_NW;
	return FACING_NONE;
}

struct HoldState
{
	bool Holding = false;
	unsigned StartMs = 0u;
	double Remainder = 0.0;

	void Reset(void) noexcept
	{
		Holding = false;
		StartMs = 0u;
		Remainder = 0.0;
	}
};

inline int Step_Distance(
	HoldState & state,
	bool any_held,
	unsigned now_ms,
	double scroll_fraction,
	int scroll_rate,
	double scroll_multiplier,
	double camera_zoom) noexcept
{
	if (!any_held) {
		state.Reset();
		return 0;
	}
	if (!state.Holding) {
		state.Holding = true;
		state.StartMs = now_ms;
		state.Remainder = 0.0;
		return 0;
	}
	if ((now_ms - state.StartMs) < HOLD_DELAY_MS || scroll_fraction <= 0.0) {
		return 0;
	}
	int const rate_idx = std::clamp(scroll_rate + 1, 0, 8);
	double const step = static_cast<double>(RATE_TABLE[rate_idx]) * std::max(0.0, scroll_multiplier);
	double const zoom = (camera_zoom > 0.25) ? camera_zoom : 0.25;
	double const scaled = step * scroll_fraction / zoom + state.Remainder;
	int const distance = (scaled > 0.0) ? static_cast<int>(scaled) : 0;
	state.Remainder = std::max(0.0, scaled - static_cast<double>(distance));
	return distance;
}

}
