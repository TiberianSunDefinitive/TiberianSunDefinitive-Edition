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
	// [CrateRules] CrateLifeScale multiplies the stock window of a random crate's life (CrateRegen x
	// 0.5..2 minutes). The code default is the stock life; the Definitive rules set their own value.
	double const DEFAULT_LIFE_SCALE = 1.0;
	double const MIN_LIFE_SCALE = 0.1;
	double const MAX_LIFE_SCALE = 20.0;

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


	// A rules value for CrateLifeScale, kept inside a sane range (an unusable value is the stock life).
	inline double Clamp_Life_Scale(double scale)
	{
		if (!(scale > 0.0)) {
			return(DEFAULT_LIFE_SCALE);
		}
		return(std::clamp(scale, MIN_LIFE_SCALE, MAX_LIFE_SCALE));
	}


	// Shortest and longest life of a random crate, in ticks: the stock CrateRegen x [0.5, 2] minutes
	// times the life scale, each bound rounded to the nearest tick.
	inline void Lifespan_Tick_Bounds(double crate_time_minutes, int ticks_per_minute, double life_scale, int & out_min_ticks, int & out_max_ticks)
	{
		if (!(crate_time_minutes > 0.0) || ticks_per_minute <= 0) {
			out_min_ticks = 0;
			out_max_ticks = 0;
			return;
		}
		double const scale = Clamp_Life_Scale(life_scale);
		double const scaled_min = crate_time_minutes * (static_cast<double>(ticks_per_minute) * 0.5) * scale;
		double const scaled_max = crate_time_minutes * (static_cast<double>(ticks_per_minute) * 2.0) * scale;
		out_min_ticks = std::max(1, static_cast<int>(std::lround(scaled_min)));
		out_max_ticks = std::max(out_min_ticks, static_cast<int>(std::lround(scaled_max)));
	}


	// The life of one random crate from one synchronised draw in 0..draw_max: a uniform pick between the
	// bounds, the same arithmetic as the real-number Random_Double (the integer overload of Random_Double
	// returns draw * (min + 1) / max instead, which gave a quarter of the meant life in 26.12.10..26.12.12).
	inline int Lifespan_Ticks(int min_ticks, int max_ticks, int draw, int draw_max)
	{
		if (draw_max <= 0 || max_ticks <= min_ticks) {
			return(min_ticks);
		}
		double const frac = static_cast<double>(std::clamp(draw, 0, draw_max)) / static_cast<double>(draw_max);
		return(static_cast<int>(static_cast<double>(max_ticks - min_ticks) * frac + static_cast<double>(min_ticks)));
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


	// The warning telegraph is drawn only on a cell that holds a crate: a tracked slot whose cell has
	// no crate (a refused placement) shows nothing.
	inline float Warn_Strength_If_Crate(int remaining_ticks, int warn_window_ticks, bool cell_has_crate)
	{
		if (!cell_has_crate) {
			return(0.0f);
		}
		return(Warn_Strength(remaining_ticks, warn_window_ticks));
	}


	// Whether a crate effect event may be drawn this frame. The arrival (kind 0) belongs to a crate in
	// its cell and is drawn only while the crate is there; the disappear (1) and capture (2) events
	// outlive the crate on purpose.
	inline bool Event_Drawable(int kind, bool cell_has_crate)
	{
		return(kind != 0 || cell_has_crate);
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
