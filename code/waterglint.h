/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "lunar.h"

#include <algorithm>
#include <cmath>

// Where the sun or moon stands for the glint on water, by the day and night clock (docs/gpu_water_stealth.md, The glint
// follows the clock). Render only; every function here is pure. Axes: x right, y toward the viewer, z up.
namespace WaterGlint
{
	// The noon light, and what level water mirrors toward the camera.
	constexpr float NOON[3] = { -0.501f, -0.751f, 0.431f };
	constexpr float LEVEL[3] = { 0.0f, -0.7071f, 0.7071f };

	constexpr float ARC_HOURS = 7.0f;		// From noon (the moon: from its highest) to either end of the arc.
	constexpr float SWING = 0.227f;			// Azimuth either side of noon at the ends, radians (13 degrees).
	constexpr float DROP = 0.105f;			// Lower at the ends, radians (6 degrees).

	constexpr float MOON_FADE = 1.5f;		// Hours the moon takes to brighten after rising, and to fade before setting.
	constexpr float COVER_LOSS = 0.8f;		// Share of the glint heavy weather takes.

	// The light's path: a band from the middle of the view toward the light. Weight 1 + BAND * (shape - BAND_MEAN).
	constexpr float BAND = 0.55f;
	constexpr float BAND_MEAN = 0.50f;
	constexpr float BAND_NARROW = 1.1f;		// Fall-off across the band, per squared half view.

	// Virtual telephoto camera basis for water light diffusion (ground axes: x right, y toward viewer, z up).
	// Angled gently toward the sun-arc azimuth so the diffused swath sweeps naturally across the viewport by hour.
	constexpr float DIFF_FOV_Y = 0.40f;
	constexpr float DIFF_ASPECT_SCALE = 0.68f;
	constexpr float DIFF_ASPECT_MAX = 1.18f;
	constexpr float DIFF_VIEW_0[3] = { 0.382f, 0.806f, 0.452f };
	constexpr float DIFF_RIGHT[3] = { 0.9036f, -0.4283f, 0.0f };
	constexpr float DIFF_UP[3] = { -0.1935f, -0.4084f, 0.8921f };

	struct Input
	{
		bool Hourly = false;		// The hour table runs; without it everything is as at noon.
		float Hour = 12.0f;
		int Phase = Lunar::PHASE_FULL;
		float Night = 0.0f;			// 0 day .. 1 night.
		float MoonLight = 1.0f;		// Lit share of the moon.
		float LowSun = 0.0f;		// How low the sun stands by the hour alone, 0 .. 1.
		float Weather = 0.0f;		// 0 clear .. 1 heavy overcast, rain, dust, snow or ion storm.
	};

	// One light's reflection: the mirror term is d * Spread + 1 - Spread, d = dot(reflected view, Dir).
	struct Lobe
	{
		float Dir[3] = { NOON[0], NOON[1], NOON[2] };
		float Spread = 1.0f;
		float Gain = 1.0f;
	};

	struct Look
	{
		Lobe Sparkle;				// The day's sharp sparkles: always the sun's. Their strength is the shader's daylight times Gain.
		Lobe Path;					// The broad glitter of the low sun or the moon ...
		float PathStrength = 0.0f;	// ... and its strength, Gain included.
		float Cover = 1.0f;			// Weather's factor on both.
		float Band = 0.0f;			// Strength of the light path's band.
		float SunUp = 1.0f;			// Smooth solar presence 0 .. 1 for water light diffusion (1 from 06:00 through 18:00).
		float MoonStrength = 0.0f;	// Lunar diffusion strength 0 .. 1 (0 by day, new moon, or when set).
	};

	inline float Smooth(float e0, float e1, float x)
	{
		float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
		return(t * t * (3.0f - 2.0f * t));
	}

	inline float Dot(float const a[3], float const b[3])
	{
		return(a[0] * b[0] + a[1] * b[1] + a[2] * b[2]);
	}

	// The light on its arc, s -1 (rising) .. 1 (setting): clockwise seen from above, highest at 0, where it is exactly NOON.
	inline void Arc(float s, float out[3])
	{
		s = std::clamp(s, -1.0f, 1.0f);
		float const flat = std::sqrt(NOON[0] * NOON[0] + NOON[1] * NOON[1]);
		float const drop = DROP * s * s;
		float const wide = (flat * std::cos(drop) + NOON[2] * std::sin(drop)) / flat;
		float const turn = SWING * s;
		out[0] = (NOON[0] * std::cos(turn) - NOON[1] * std::sin(turn)) * wide;
		out[1] = (NOON[0] * std::sin(turn) + NOON[1] * std::cos(turn)) * wide;
		out[2] = NOON[2] * std::cos(drop) - flat * std::sin(drop);
	}

	// Squared slope of the wave facet that mirrors the light to the camera: the smaller, the more waves have one.
	inline float Facet(float const dir[3])
	{
		float const x = dir[0];
		float const y = dir[1] - LEVEL[1];
		float const z = dir[2] + LEVEL[2];
		return((x * x + y * y) / (z * z));
	}

	// The broad glitter. Spread keeps level water at exactly its noon share wherever the light stands, so a light that
	// turns toward what level water mirrors does not lift all of it; Gain takes back the facets that come nearer to it.
	inline Lobe Path_Lobe(float s)
	{
		Lobe lobe;
		Arc(s, lobe.Dir);
		lobe.Spread = (1.0f - Dot(NOON, LEVEL)) / (1.0f - Dot(lobe.Dir, LEVEL));
		lobe.Gain = std::min(1.0f, std::exp(4.0f * (Facet(lobe.Dir) - Facet(NOON))));
		return(lobe);
	}

	// The sharp sparkles: spread and gain hold their number near noon's as the facets they need get steeper or flatter.
	inline Lobe Sparkle_Lobe(float s)
	{
		Lobe lobe;
		Arc(s, lobe.Dir);
		float const steeper = Facet(lobe.Dir) - Facet(NOON);
		lobe.Spread = std::clamp(std::exp(-8.0f * steeper), 0.35f, 1.6f);
		lobe.Gain = std::min(1.0f, std::exp(15.0f * steeper));
		return(lobe);
	}

	// Hours since the moon rose, 0 .. 24: it rises three hours later each phase, at 18:00 when full, and is up for twelve.
	inline float Moon_Age(float hour, int phase)
	{
		float const age = std::fmod(hour - (6.0f + 3.0f * static_cast<float>(Lunar::Clamp(phase))) + 48.0f, 24.0f);
		return(age);
	}

	// How far the moon is up, 0 .. 1. It waits until the sun's own path has gone (19:00) and ends before that returns (05:00).
	inline float Moon_Up(float hour, int phase)
	{
		if (Lunar::Clamp(phase) == Lunar::PHASE_NEW) {
			return(0.0f);
		}
		float const age = Moon_Age(hour, phase);
		float const up = Smooth(0.0f, MOON_FADE, age) * (1.0f - Smooth(12.0f - MOON_FADE, 12.0f, age));
		float const dark = (hour >= 12.0f) ? Smooth(19.0f, 20.0f, hour) : 1.0f - Smooth(4.0f, 5.0f, hour);
		return(up * dark);
	}

	inline float Cover(float weather)
	{
		return(1.0f - COVER_LOSS * std::clamp(weather, 0.0f, 1.0f));
	}

	// moon_gain: the moon's share of the path at full night under a full moon.
	inline Look Evaluate(Input const & in, float moon_gain)
	{
		Look look;
		float const night = std::clamp(in.Night, 0.0f, 1.0f);
		float const lit = std::clamp(in.MoonLight, 0.0f, 1.0f);
		look.SunUp = Smooth(0.08f, 0.48f, 1.0f - night);
		if (!in.Hourly) {
			look.PathStrength = moon_gain * lit * night;
			look.MoonStrength = moon_gain * lit * Smooth(0.65f, 0.95f, night);
			return(look);
		}
		float const sun_arc = (in.Hour - 12.0f) / ARC_HOURS;
		float const sun = std::clamp(in.LowSun, 0.0f, 1.0f) * (1.0f - night);
		float const moon = moon_gain * lit * night * Moon_Up(in.Hour, in.Phase);
		look.Sparkle = Sparkle_Lobe(sun_arc);
		look.Path = Path_Lobe((moon > sun) ? (Moon_Age(in.Hour, in.Phase) - 6.0f) / ARC_HOURS : sun_arc);
		look.PathStrength = std::max(sun, moon) * look.Path.Gain;
		look.MoonStrength = moon;
		look.Cover = Cover(in.Weather);
		look.Band = BAND;
		return(look);
	}

	// Virtual telephoto camera ray (surface to eye) matching water_common.sh Wc_Iso_View.
	inline void View_Dir(float vp_x, float vp_y, float fov_y, float aspect, float out[3])
	{
		float const fov_x = fov_y * std::min(std::clamp(aspect, 0.75f, 2.2f) * DIFF_ASPECT_SCALE, DIFF_ASPECT_MAX);
		out[0] = DIFF_VIEW_0[0] - vp_x * fov_x * DIFF_RIGHT[0] + vp_y * fov_y * DIFF_UP[0];
		out[1] = DIFF_VIEW_0[1] - vp_x * fov_x * DIFF_RIGHT[1] + vp_y * fov_y * DIFF_UP[1];
		out[2] = DIFF_VIEW_0[2] - vp_x * fov_x * DIFF_RIGHT[2] + vp_y * fov_y * DIFF_UP[2];
		float const len = std::max(std::sqrt(out[0] * out[0] + out[1] * out[1] + out[2] * out[2]), 1.0e-9f);
		out[0] /= len;
		out[1] /= len;
		out[2] /= len;
	}

	// Normalized Trowbridge-Reitz GGX lobe matching water_common.sh Wc_Ggx.
	inline float Ggx_Norm(float ndh, float alpha)
	{
		float const a2 = alpha * alpha;
		float const d = ndh * ndh * (a2 - 1.0f) + 1.0f;
		float const r = a2 / std::max(d, 1.0e-5f);
		return(r * r);
	}

	// The light's direction over a view whose half width and half height both count as 1 (unit; x right, y down).
	inline void Band_Direction(float const dir[3], float width, float height, float & x, float & y)
	{
		x = dir[0] / std::max(width, 1.0f);
		y = 0.5f * dir[1] / std::max(height, 1.0f);
		float const length = std::max(std::sqrt(x * x + y * y), 1.0e-9f);
		x /= length;
		y /= length;
	}

	// The band's weight at a view place (-1 .. 1 each way), as fs_gputerrain.sc draws it before the waves break it.
	inline float Band_Weight(float px, float py, float dx, float dy, float band)
	{
		float const along = px * dx + py * dy;
		float const across = px * dy - py * dx;
		float const shape = std::exp(-BAND_NARROW * across * across) * Smooth(-1.3f, 0.9f, along);
		return(1.0f + band * (shape - BAND_MEAN));
	}
}
