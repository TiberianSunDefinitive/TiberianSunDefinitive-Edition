/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure timing, despawn-rate scaling, and shader-FX math for map crates.

#include <algorithm>
#include <cmath>


namespace CrateMath
{
	// Random map crates live 2.5x longer before despawning (0.4x stock despawn rate).
	double const LIFESPAN_SCALE = 2.5;

	float const APPEAR_SECONDS = 1.25f;
	float const DISAPPEAR_SECONDS = 1.35f;
	float const CAPTURE_SECONDS = 0.90f;
	float const CAPTURE_GHOST_SECONDS = 0.28f;
	float const WARN_SECONDS = 12.0f;

	enum VisualMode
	{
		MODE_IDLE = 0,
		MODE_APPEAR = 1,
		MODE_WARN = 2,
		MODE_DISAPPEAR = 3,
		MODE_CAPTURE = 4
	};


	// Bounds passed to Random_Double for a random crate's expiration timer (ticks).
	inline void Lifespan_Tick_Bounds(double crate_time_minutes, int ticks_per_minute, int & out_min_ticks, int & out_max_ticks)
	{
		if (!(crate_time_minutes > 0.0) || ticks_per_minute <= 0) {
			out_min_ticks = 0;
			out_max_ticks = 0;
			return;
		}
		double const scaled_min = crate_time_minutes * (static_cast<double>(ticks_per_minute) * 0.5) * LIFESPAN_SCALE;
		double const scaled_max = crate_time_minutes * (static_cast<double>(ticks_per_minute) * 2.0) * LIFESPAN_SCALE;
		out_min_ticks = std::max(1, static_cast<int>(scaled_min));
		out_max_ticks = std::max(out_min_ticks, static_cast<int>(scaled_max));
	}


	inline float Clamp01(float x)
	{
		return(x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x));
	}


	inline float Progress(float elapsed_seconds, float duration_seconds)
	{
		if (!(elapsed_seconds > 0.0f) || !(duration_seconds > 0.0f)) {
			return(0.0f);
		}
		return(Clamp01(elapsed_seconds / duration_seconds));
	}


	inline int Warn_Window_Ticks(int ticks_per_second)
	{
		if (ticks_per_second <= 0) {
			return(0);
		}
		return(std::max(1, static_cast<int>(std::lround(WARN_SECONDS * static_cast<float>(ticks_per_second)))));
	}


	// 0 outside the pre-despawn window, rising toward 1 as the random crate approaches timeout.
	inline float Warn_Strength(int remaining_ticks, int warn_window_ticks)
	{
		if (remaining_ticks <= 0 || warn_window_ticks <= 0 || remaining_ticks > warn_window_ticks) {
			return(0.0f);
		}
		float const frac = static_cast<float>(remaining_ticks) / static_cast<float>(warn_window_ticks);
		return(Clamp01(1.0f - frac));
	}


	inline float Appear_Envelope(float progress)
	{
		float const u = Clamp01(progress);
		float const rise = std::min(1.0f, u / 0.22f);
		float const tail = 1.0f - std::max(0.0f, (u - 0.35f) / 0.65f);
		return(rise * rise * tail * tail);
	}


	inline float Disappear_Envelope(float progress)
	{
		float const u = Clamp01(progress);
		float const fade = 1.0f - u;
		return(fade * std::sqrt(fade));
	}


	inline float Capture_Envelope(float progress)
	{
		float const u = Clamp01(progress);
		float const fade = 1.0f - u;
		return(fade * fade);
	}


	// Powerup-tinted color palette for the capture burst (matches CrateType values in crate.hh).
	inline void Capture_Theme(int crate_type, bool is_silver, float & out_r, float & out_g, float & out_b, float & out_power)
	{
		switch (crate_type) {
			case 4:		// CRATE_EXPLOSION
			case 5:		// CRATE_NAPALM
			case 16:	// CRATE_GAS
				out_r = 1.00f;
				out_g = 0.44f;
				out_b = 0.14f;
				out_power = 1.05f;
				return;

			case 7:		// CRATE_DARKNESS
				out_r = 0.62f;
				out_g = 0.36f;
				out_b = 0.96f;
				out_power = 0.95f;
				return;

			case 2:		// CRATE_HEAL_BASE
				out_r = 0.46f;
				out_g = 1.00f;
				out_b = 0.56f;
				out_power = 1.05f;
				return;

			case 3:		// CRATE_CLOAK
			case 8:		// CRATE_REVEAL
			case 12:	// CRATE_ICBM
			case 15:	// CRATE_ION_STORM
			case 17:	// CRATE_TIBERIUM
			case 19:	// CRATE_ION_CANNON
			case 20:	// CRATE_MULTI_MISSILE
			case 21:	// CRATE_CHEM_MISSILE
				out_r = 0.30f;
				out_g = 0.96f;
				out_b = 0.84f;
				out_power = 1.15f;
				return;

			default:
				break;
		}
		if (is_silver) {
			out_r = 0.78f;
			out_g = 0.92f;
			out_b = 1.00f;
			out_power = 1.08f;
			return;
		}
		out_r = 1.00f;
		out_g = 0.85f;
		out_b = 0.30f;
		out_power = 1.05f;
	}
}
