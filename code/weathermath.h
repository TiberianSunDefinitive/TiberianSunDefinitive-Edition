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
#include <cmath>

/*
 * Per-sprite weathering state and pure deterministic structure-heat math.
 * Header-only so unit tests can exercise state transitions, packing, and heat
 * computation without linking the rendering backend.
 */
struct WeatheringState
{
	bool active = false;
	int top = 0;
	int height = 0;
	float charge = 1.0f;
	float heat = 0.0f;
	bool flat_pad = false;
	bool no_snow = false;
};

namespace WeatherMath {

struct BuildingHeatInput
{
	bool active = false;
	bool under_construction = false;
	bool wall = false;
	bool burning_fire = false;
	int fire_count = 0;
	double health_ratio = 1.0;
	double condition_red = 0.25;
	bool is_on = true;
	bool stunned = false;
	bool power_plant = false;
	int power_output = 0;
	bool consumer_powered = true;
	double power_fraction = 1.0;
	bool is_refinery = false;
	bool is_factory = false;
	bool is_radar = false;
	bool is_tech = false;
	bool high_drain = false;
};

/// Encodes `(active, flat_pad, heat, no_snow)` into `p12.w`: 0 when inactive, `1 + 2*flat + 4*q + 1024*no_snow` when active.
inline float Pack_Tag(bool active, bool flat_pad, float heat, bool no_snow = false)
{
	if (!active) {
		return 0.0f;
	}
	float const clamped = std::clamp(heat, 0.0f, 1.0f);
	int const heat_q = std::clamp(static_cast<int>(std::lround(clamped * 255.0f)), 0, 255);
	return static_cast<float>(1 + (flat_pad ? 2 : 0) + 4 * heat_q + (no_snow ? 1024 : 0));
}

inline void Decode_Tag(float code, bool & active, bool & flat_pad, float & heat)
{
	int v = static_cast<int>(std::lround(code));
	if (v <= 0) {
		active = false;
		flat_pad = false;
		heat = 0.0f;
		return;
	}
	if (v >= 1024) {
		v -= 1024;
	}
	active = true;
	int const hq = std::clamp(v / 4, 0, 255);
	int const rem = v - 4 * hq;
	flat_pad = rem >= 3;
	heat = static_cast<float>(hq) / 255.0f;
}

/// Encodes `(dy, height)` into `p12.z` within the exact 24-bit integer mantissa of float32.
inline float Pack_Rows(int dy, int height)
{
	int const h = std::clamp(height, 1, 4095);
	int const dy_biased = std::clamp(dy + 2048, 0, 4095);
	return static_cast<float>(dy_biased + 4096 * h);
}

inline void Decode_Rows(float packed, int & dy, int & height)
{
	int const v = static_cast<int>(std::lround(packed));
	height = std::max(1, v / 4096);
	dy = (v - height * 4096) - 2048;
}

/// Pure deterministic structure surface heat in [0, 1] from read-only building state.
inline float Compute_Building_Heat(BuildingHeatInput const & in)
{
	if (!in.active || in.wall || in.health_ratio <= 0.0) {
		return 0.0f;
	}
	float burn = 0.0f;
	if (in.health_ratio <= in.condition_red && in.condition_red > 0.0) {
		float const red = static_cast<float>(std::max(in.condition_red, 0.01));
		float const red_frac = std::clamp(1.0f - static_cast<float>(in.health_ratio) / red, 0.0f, 1.0f);
		burn = std::max(burn, 0.65f + 0.35f * red_frac);
	}
	if (in.burning_fire || in.fire_count > 0) {
		int const fires = std::max(1, in.fire_count);
		float const fire_heat = std::min(1.0f, 0.65f + 0.12f * static_cast<float>(fires - 1));
		burn = std::max(burn, fire_heat);
	}
	if (burn > 0.0f) {
		return std::clamp(burn, 0.65f, 1.0f);
	}
	if (in.under_construction || !in.is_on || in.stunned) {
		return 0.0f;
	}
	if (!in.power_plant && (!in.consumer_powered || in.power_fraction < 1.0)) {
		return 0.0f;
	}
	if (in.power_plant) {
		return (in.power_output >= 200) ? 0.35f : 0.30f;
	}
	if (in.is_refinery) {
		return 0.28f;
	}
	if (in.is_factory) {
		return 0.25f;
	}
	if (in.is_radar || in.is_tech || in.high_drain) {
		return 0.22f;
	}
	return 0.0f;
}

}	// namespace WeatherMath
