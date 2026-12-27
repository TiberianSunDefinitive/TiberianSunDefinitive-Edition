/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure arithmetic and filtering for extremely light atmospheric dust motes and air shimmer
// beneath visible lamp posts (GALITE/GTLITE building posts and PNWLAMP01..16 street lamps).
// Compiled standalone by tests/lampdust without engine headers.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>

namespace LampDustMath
{
	enum Mode : int {
		MODE_TWIN = 0,			// Intact double-headed lamp post (GALITE/GTLITE frame 0).
		MODE_TWIN_DAMAGED = 1,	// Damaged double-headed lamp post (left glass broken, right intact).
		MODE_SINGLE = 2			// Single-headed overhanging street lamp (PNWLAMP01..16).
	};

	// Night ramp aligned with tactical.cpp lamp_night: off in bright daylight, smooth through dusk to night.
	inline constexpr float NIGHT_START = 0.05f;
	inline constexpr float NIGHT_SPAN = 0.40f;

	// Weather modulation: mild lift in dry dust/mist, damping during heavy precipitation or ion storms.
	inline constexpr float WEATHER_MIN = 0.40f;
	inline constexpr float WEATHER_MAX = 1.25f;

	// Damaged lamp post dimming and waver floor (matches GpuLightLook::LAMP_DAMAGE_LOW).
	inline constexpr float DAMAGED_SHARE = 0.55f;
	inline constexpr float DAMAGED_WAVER_LOW = 0.80f;

	// Overall strength ceiling kept intentionally subtle ("extremely light").
	inline constexpr float BASE_STRENGTH = 1.0f;
	inline constexpr float STREET_STRENGTH = 0.92f;
	inline constexpr float MIN_VISIBLE = 0.015f;

	// Building lamp post quad layout in 1x pixels relative to Render_Coord() pixel.
	// Twin lens panels sit at (-5, -7) and (+4, -7).
	inline constexpr float GALITE_OFFSET_X = -0.5f;
	inline constexpr float GALITE_OFFSET_Y = 5.0f;
	inline constexpr float GALITE_RX = 26.0f;
	inline constexpr float GALITE_RY = 18.0f;

	// Terrain street lamp (PNWLAMP01..16) quad layout in 1x pixels relative to the lamp head pixel.
	inline constexpr float PNW_OFFSET_Y = 16.0f;
	inline constexpr float PNW_ARM_SHIFT = 3.0f;
	inline constexpr float PNW_RX = 24.0f;
	inline constexpr float PNW_RY = 22.0f;

	// Depth bias (keys nearer than the post's upright front plane) so dust drifts cleanly around the pole
	// while foreground structures, cliffs, and vehicles occlude it.
	inline constexpr float FRONT_BIAS = 3.0f;

	// Power/EMP smooth fade rate (seconds^-1, matches tactical.cpp _LightFade 0.5s ease).
	inline constexpr float FADE_RATE = 2.0f;

	// Neutral warm-white tint for alpha-only lamp posts (TSTLAMP with LightIntensity == 0).
	inline constexpr float ALPHA_POST_R = 1.00f;
	inline constexpr float ALPHA_POST_G = 0.94f;
	inline constexpr float ALPHA_POST_B = 0.80f;

	// Matches 6-character theater-prefixed lamp post art (GALITE, GTLITE, case-insensitive).
	inline bool Is_Building_Lamp_Graphic(char const * graphic)
	{
		if (graphic == nullptr || std::strlen(graphic) != 6) {
			return(false);
		}
		auto up = [](char c) {
			return(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
		};
		return(up(graphic[0]) == 'G'
			&& up(graphic[2]) == 'L'
			&& up(graphic[3]) == 'I'
			&& up(graphic[4]) == 'T'
			&& up(graphic[5]) == 'E');
	}

	// True when a building is a visible, active lamp post that should emit atmospheric dust/shimmer.
	inline bool Building_Is_Visible_Lamp_Post(
		char const * graphic,
		bool is_invisible,
		bool is_wall,
		bool is_constructing,
		bool is_down,
		bool is_hidden,
		int light_intensity,
		bool light_enabled,
		bool has_alpha_image)
	{
		if (is_invisible || is_wall || is_constructing || !is_down || is_hidden) {
			return(false);
		}
		if (!Is_Building_Lamp_Graphic(graphic)) {
			return(false);
		}
		bool const lit_rules = (light_intensity > 0 && light_enabled);
		bool const lit_alpha = (light_intensity == 0 && has_alpha_image);
		return(lit_rules || lit_alpha);
	}

	// Night visibility curve 0..1 from normalized night level 0..1.
	inline float Night_Share(float night_01)
	{
		return(std::clamp((night_01 - NIGHT_START) / NIGHT_SPAN, 0.0f, 1.0f));
	}

	// Weather atmosphere scale: slightly stronger in dry dust/mist, damped during heavy rain/snow/ion storms.
	inline float Weather_Share(float rain, float snow, float dust, float ion_storm, float fog)
	{
		float const r = std::clamp(rain, 0.0f, 1.0f);
		float const s = std::clamp(snow, 0.0f, 1.0f);
		float const d = std::clamp(dust, 0.0f, 1.0f);
		float const i = std::clamp(ion_storm, 0.0f, 1.0f);
		float const f = std::clamp(fog, 0.0f, 1.0f);
		float const boost = 1.0f + 0.22f * std::max(d, f);
		float const damp = 1.0f - 0.55f * std::max({ r, s * 0.85f, i * 0.80f });
		return(std::clamp(boost * damp, WEATHER_MIN, WEATHER_MAX));
	}

	// Twinkle modulation scale (damped when Reduce Flashes accessibility option is enabled).
	inline float Twinkle_Scale(bool reduce_flashes)
	{
		return(reduce_flashes ? 0.35f : 1.0f);
	}

	// Final lamp dust strength 0..1.5 before shader-internal subtle opacity scaling.
	inline float Post_Strength(
		float night_share,
		float power_level,
		float cloak_alpha,
		float weather_share,
		bool damaged,
		float damage_waver,
		float dev_scale)
	{
		float const n = std::clamp(night_share, 0.0f, 1.0f);
		float const p = std::clamp(power_level, 0.0f, 1.0f);
		float const c = std::clamp(cloak_alpha, 0.0f, 1.0f);
		float const w = std::clamp(weather_share, 0.0f, WEATHER_MAX);
		float const k = std::clamp(dev_scale, 0.0f, 2.0f);
		float dmg = 1.0f;
		if (damaged) {
			float const wv = std::clamp(damage_waver, 0.0f, 1.0f);
			dmg = DAMAGED_SHARE * (DAMAGED_WAVER_LOW + (1.0f - DAMAGED_WAVER_LOW) * wv);
		}
		return(std::clamp(n * p * c * w * dmg * k, 0.0f, 1.5f));
	}

	// Elevation-aware depth offset at quad centre row cy so the upright quad stands front_bias keys
	// nearer than the post's upright front plane (matching CfxDepth::Upright).
	inline float Upright_Depth_Offset(float cy, float front_ground_row, float foot_screen_y, float front_bias = FRONT_BIAS)
	{
		return(cy - front_ground_row - (foot_screen_y - cy) / 3.0f - front_bias);
	}

	// Smooth power/EMP fade step toward target (0 or 1) over dt seconds.
	inline float Fade_Step(float current, float target, float dt)
	{
		float const step = std::clamp(dt, 0.0f, 0.25f) * FADE_RATE;
		if (current < target) {
			return(std::min(target, current + step));
		}
		if (current > target) {
			return(std::max(target, current - step));
		}
		return(current);
	}
}
