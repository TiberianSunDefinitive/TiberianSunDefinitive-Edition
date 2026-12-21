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
#include <cstdlib>

#include "weatherwind.h"

namespace WeatherSurface {

// Pure integer exponential-like approach for 0..1024 wetness/snow levels.
inline int Step_Level(int current, int target, int dt_frames, int up_tau_frames, int down_tau_frames)
{
	int cur = std::clamp(current, 0, 1024);
	int const tgt = std::clamp(target, 0, 1024);
	if (dt_frames <= 0 || cur == tgt) {
		return cur;
	}
	int const tau = std::max((tgt > cur) ? up_tau_frames : down_tau_frames, 1);
	int const delta = tgt - cur;
	// First-order discrete step clamped cleanly so large dt converges deterministically without floating point.
	int step = static_cast<int>((static_cast<long long>(delta) * dt_frames) / (tau + dt_frames));
	if (step == 0 && dt_frames > 0) {
		step = (delta > 0) ? 1 : -1;
	}
	cur += step;
	if ((delta > 0 && cur > tgt) || (delta < 0 && cur < tgt)) {
		cur = tgt;
	}
	if (tgt == 0 && cur <= 2) {
		cur = 0;
	}
	return std::clamp(cur, 0, 1024);
}

// Wetness 0..1024 -> permille speed multiplier (1000 = full speed). Onset above 256.
inline int Mud_Speed_Permille(int wetness_0_1024, int mud_min_percent)
{
	int const min_pct = std::clamp(mud_min_percent, 40, 100);
	int const wet = std::clamp(wetness_0_1024, 0, 1024);
	if (min_pct >= 100 || wet <= 256) {
		return 1000;
	}
	int const t = wet - 256; // 1..768
	int const penalty_pm = ((100 - min_pct) * 10 * t) / 768;
	return std::clamp(1000 - penalty_pm, min_pct * 10, 1000);
}

// Snow cover 0..1024 -> permille speed multiplier (1000 = full speed). Onset above 256.
inline int Snow_Speed_Permille(int snow_cover_0_1024, int snow_min_percent)
{
	int const min_pct = std::clamp(snow_min_percent, 40, 100);
	int const snow = std::clamp(snow_cover_0_1024, 0, 1024);
	if (min_pct >= 100 || snow <= 256) {
		return 1000;
	}
	int const t = snow - 256; // 1..768
	int const penalty_pm = ((100 - min_pct) * 10 * t) / 768;
	return std::clamp(1000 - penalty_pm, min_pct * 10, 1000);
}

// Reduces night darkness 0..1024 when the target cell has artificial light boost 0..1024.
inline int Night_Light_Relief(int dark_0_1024, int light_boost_0_1024, int light_counters_percent)
{
	int const dark = std::clamp(dark_0_1024, 0, 1024);
	int const boost = std::clamp(light_boost_0_1024, 0, 1024);
	int const pct = std::clamp(light_counters_percent, 0, 100);
	if (dark <= 0 || boost <= 0 || pct <= 0) {
		return dark;
	}
	int const relief_pm = (boost * pct * 10) / 1024; // 0..1000 permille of darkness removed.
	int const kept_pm = std::clamp(1000 - relief_pm, 0, 1000);
	return std::clamp((dark * kept_pm) / 1000, 0, 1024);
}

// Fire spread multiplier in permille (~550 upwind .. 1000 crosswind/calm .. ~1650 downwind).
inline int Wind_Fire_Bias_Permille(int wind_dir_0_7, int spread_dir_0_7, int wind_speed_0_1024)
{
	int const ws = std::clamp(wind_speed_0_1024, 0, 1024);
	if (ws <= 64) return 1000;
	int const w = ((wind_dir_0_7 % 8) + 8) % 8;
	int const s = ((spread_dir_0_7 % 8) + 8) % 8;
	int diff = std::abs(w - s);
	if (diff > 4) diff = 8 - diff; // 0 = downwind, 2 = crosswind, 4 = upwind.
	int const alignment = 2 - diff; // +2 downwind, +1 angled down, 0 cross, -1 angled up, -2 upwind.
	int const bias = (alignment >= 0) ? (alignment * 325 * ws) / 1024 : (alignment * 225 * ws) / 1024;
	return std::clamp(1000 + bias, 450, 1750);
}

// Arcing projectile crosswind drift in leptons (capped <= 256 per axis magnitude / total).
inline void Wind_Arc_Drift(int wind_dir_0_7, int wind_speed_0_1024, int flight_frames, int drift_scale, int & out_dx, int & out_dy)
{
	out_dx = 0;
	out_dy = 0;
	int const ws = std::clamp(wind_speed_0_1024, 0, 1024);
	int const sc = std::clamp(drift_scale, 0, 200);
	int const ff = std::clamp(flight_frames, 0, 120);
	if (ws <= 64 || sc <= 0 || ff <= 0) {
		return;
	}
	// Unit octant vectors (x east, y south), scaled by 1000.
	static int const DX[8] = { 0, 707, 1000, 707, 0, -707, -1000, -707 };
	static int const DY[8] = { -1000, -707, 0, 707, 1000, 707, 0, -707 };
	int const dir = ((wind_dir_0_7 % 8) + 8) % 8;
	// At wind=1024, flight=60, scale=100 -> ~102 leptons (~0.4 cell).
	int const mag = std::min(static_cast<int>((static_cast<long long>(ws) * ff * sc) / 60000LL), 256);
	out_dx = (DX[dir] * mag) / 1000;
	out_dy = (DY[dir] * mag) / 1000;
}

// Exact integer half-step count [1..4] where 2 = exact 1.0x Classic GasWindX/Y displacement.
inline int Gas_Wind_Step_Half(int wind_speed_0_1024, int drift_scale)
{
	if (drift_scale <= 0) {
		return 2;
	}
	int const raw = 500 + (std::clamp(wind_speed_0_1024, 0, 1024) * 1500) / 1024;
	int const permille = std::clamp(1000 + ((raw - 1000) * std::clamp(drift_scale, 0, 200)) / 100, 250, 2500);
	return std::clamp((permille + 250) / 500, 1, 4);
}

// Deterministic extra decay tick for gas clouds during rain (onset above rain 256).
inline bool Rain_Gas_Washout_Hit(int rain_0_1024, int washout_percent, int frame, unsigned particle_id)
{
	int const rain = std::clamp(rain_0_1024, 0, 1024);
	int const pct = std::clamp(washout_percent, 0, 90);
	if (rain <= 256 || pct <= 0) {
		return false;
	}
	int const chance_1024 = ((rain - 256) * pct * 1024) / (768 * 100);
	unsigned const roll = WeatherWind::Weather_Hash(static_cast<unsigned>(std::max(frame, 0)), particle_id, 0x9A50u) & 1023u;
	return static_cast<int>(roll) < chance_1024;
}

} // namespace WeatherSurface
