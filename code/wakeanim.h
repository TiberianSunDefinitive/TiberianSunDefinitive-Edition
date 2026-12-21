/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace WakeAnim {

inline constexpr int DEFAULT_WAKE_RATE = 10;

inline constexpr int Effective_Rate(int configured_rate) noexcept
{
	return (configured_rate > 0) ? configured_rate : DEFAULT_WAKE_RATE;
}

inline constexpr bool Should_Spawn_Moving_Wake(
	bool is_moving_now,
	int frame,
	int configured_rate,
	bool on_bridge,
	bool on_water,
	bool is_cloaked,
	bool hide_when_cloaked,
	bool has_anim) noexcept
{
	if (!is_moving_now || on_bridge || !on_water || !has_anim) {
		return false;
	}
	if (hide_when_cloaked && is_cloaked) {
		return false;
	}
	return (frame % Effective_Rate(configured_rate)) == 0;
}

inline constexpr bool Should_Show_Idle_Wake(
	bool is_active,
	bool in_limbo,
	bool is_moving_now,
	bool on_bridge,
	bool on_water,
	bool is_cloaked,
	bool hide_when_cloaked,
	bool has_idle_anim,
	int height_agl) noexcept
{
	return is_active && !in_limbo && !is_moving_now && !on_bridge && on_water
		&& height_agl <= 0 && has_idle_anim && !(hide_when_cloaked && is_cloaked);
}

}
