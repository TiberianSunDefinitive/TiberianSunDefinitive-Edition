/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdint>

namespace VehDropPod {

constexpr int APPROACH_DIRECTIONS = 4;
constexpr int MAX_PICK_COUNT = 16;

// Final altitude window (leptons AGL) where vehicular drop pods fire retro-thrusters
// to brake from ballistic entry speed down to a cushioned touchdown.
constexpr int RETRO_BURN_HEIGHT = 560;
constexpr int RETRO_IGNITION_RAMP = 90;
constexpr int RETRO_MIN_SPEED = 12;

struct DropCell
{
	int X = 0;
	int Y = 0;
};

constexpr int Drawing_Frame(int direction, bool is_vehicle)
{
	unsigned const dir = (direction < 0) ? 0u : static_cast<unsigned>(direction);
	return(is_vehicle ? static_cast<int>(dir % 4u) : static_cast<int>(dir % 2u));
}

constexpr bool Should_Strafe_On_Descent(bool is_vehicle)
{
	return(!is_vehicle);
}

constexpr int Descent_Speed(int height_agl, int min_pod_speed, bool is_vehicle)
{
	int const base = (height_agl > 0 ? height_agl : 0) / 10 + 2;
	int const ballistic = (min_pod_speed > base) ? min_pod_speed : base;
	if (!is_vehicle || height_agl <= 0 || height_agl > RETRO_BURN_HEIGHT) {
		return(ballistic);
	}
	int const entry_base = RETRO_BURN_HEIGHT / 10 + 2;
	int const entry_speed = (min_pod_speed > entry_base) ? min_pod_speed : entry_base;
	if (entry_speed <= RETRO_MIN_SPEED) {
		return(entry_speed);
	}
	int const span = entry_speed - RETRO_MIN_SPEED;
	int64_t const num = static_cast<int64_t>(span) * height_agl * height_agl;
	int64_t const den = static_cast<int64_t>(RETRO_BURN_HEIGHT) * RETRO_BURN_HEIGHT;
	return(RETRO_MIN_SPEED + static_cast<int>((num + den / 2) / den));
}

constexpr bool Is_Retro_Burning(int height_agl, bool is_vehicle)
{
	return(is_vehicle && height_agl > 0 && height_agl <= RETRO_BURN_HEIGHT);
}

constexpr bool Just_Ignited_Retro(int prev_height_agl, int new_height_agl, bool is_vehicle)
{
	return(is_vehicle && prev_height_agl > RETRO_BURN_HEIGHT && new_height_agl > 0 && new_height_agl <= RETRO_BURN_HEIGHT);
}

constexpr float Retro_Burn_Factor(int height_agl, bool is_vehicle)
{
	if (!Is_Retro_Burning(height_agl, is_vehicle)) {
		return(0.0f);
	}
	int const below_top = RETRO_BURN_HEIGHT - height_agl;
	if (below_top < RETRO_IGNITION_RAMP) {
		return(static_cast<float>(below_top) / static_cast<float>(RETRO_IGNITION_RAMP));
	}
	if (height_agl < 90) {
		return(0.80f + 0.20f * (static_cast<float>(height_agl) / 90.0f));
	}
	return(1.0f);
}

constexpr float Retro_Ground_Wash(int height_agl, bool is_vehicle)
{
	if (!Is_Retro_Burning(height_agl, is_vehicle)) {
		return(0.0f);
	}
	float const prox = 1.0f - static_cast<float>(height_agl) / static_cast<float>(RETRO_BURN_HEIGHT);
	return(prox * (0.45f + 0.55f * prox));
}

constexpr bool Has_Custom_Payload(int payload_count)
{
	return(payload_count > 0);
}

constexpr int Clamp_Pick_Count(int raw)
{
	if (raw < 0) return(0);
	if (raw > MAX_PICK_COUNT) return(MAX_PICK_COUNT);
	return(raw);
}

template<typename PickFn>
int Select_Payload_Indices(int pool_size, int pick_count, int * out_indices, int max_out, PickFn && pick_fn)
{
	if (pool_size <= 0 || max_out <= 0 || out_indices == nullptr) {
		return(0);
	}
	int const clamped_pick = Clamp_Pick_Count(pick_count);
	if (clamped_pick == 0) {
		int const count = (pool_size < max_out) ? pool_size : max_out;
		for (int i = 0; i < count; i++) {
			out_indices[i] = i;
		}
		return(count);
	}
	int const count = (clamped_pick < max_out) ? clamped_pick : max_out;
	for (int i = 0; i < count; i++) {
		int idx = pick_fn(pool_size);
		if (idx < 0) idx = 0;
		if (idx >= pool_size) idx = pool_size - 1;
		out_indices[i] = idx;
	}
	return(count);
}

constexpr bool Is_Cell_Used(int x, int y, DropCell const * used, int count)
{
	if (used == nullptr || count <= 0) {
		return(false);
	}
	for (int i = 0; i < count; i++) {
		if (used[i].X == x && used[i].Y == y) {
			return(true);
		}
	}
	return(false);
}

constexpr bool Should_Apply_Strength(bool is_support_power, int strength_pct)
{
	return(is_support_power && strength_pct > 0 && strength_pct != 100);
}

constexpr bool Needs_Support_Refund(bool is_support_power, int landed_count)
{
	return(is_support_power && landed_count <= 0);
}

} // namespace VehDropPod
