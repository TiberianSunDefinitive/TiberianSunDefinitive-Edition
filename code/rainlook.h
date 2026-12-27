/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// RainLook: pure presentation look curves for diorama-faithful heavy rain, wet asphalt puddles,
// live raindrop ripple shimmer, elongated point-light wet glare, and saturated neon reflections
// on rain-slicked avenues and canals (especially THEATER_TOKYO). Presentation-only: never saved,
// hashed, or read by the simulation.

#pragma once

#include <algorithm>
#include <cmath>

namespace RainLook {

struct PaveProfile {
	float Darken;
	float Saturate;
	float Sheen;
	float FilmMin;
	float RainSheen;
	float RippleSheen;		// u_pave[2].z: live raindrop ring glints on wet asphalt puddles.
	float Light;
	float LightBase;
	float LightPatch;
	float LightRain;
	float PointGlare;		// u_wlPuddle.w: camera-facing wet-road specular stretch for POINT lights.
};

struct ReflectProfile {
	float WaterShare;
	float PaveShare;
	float PaveFilm;
	float ShortReach;		// Search reach on wet pavement / puddles (px).
	float PaveRipple;		// u_wfRefl6.z: Wc_Still_Rings wobble amplitude share on wet asphalt mirrors.
	float NeonPunch;		// u_wfRefl6.w: Fresnel emissive neon reflection boost on wet roads & canals.
};

struct WaterRingProfile {
	float Slope;
	float Density;
	float Cell;
	float Radius;
	float Rate;
	float LightGlintScale;
	float LightSharpScale;
};

struct StreakProfile {
	float DropsAt4K;
	float RainLum;
	float NightAlpha;
	float HeadAlpha;
	float HalfWidth;
	float LengthScale;
	float SlantLight;
	float SlantHeavy;
	float AtmoLumFloor;
	float AtmoLenBoost;
	float AtmoAlphaBoost;
	float SplashLife;
	float SprayMinPrecip;
	int SprayMod;
	float SprayAlpha;
	int GlintMod;
	float WetFromAtmoScale;
};

inline PaveProfile Pave_Look(bool urban_tokyo)
{
	if (!urban_tokyo) {
		return PaveProfile{
			0.10f,		// GpuSurfaceLook::PAVE_DARKEN
			0.18f,		// GpuSurfaceLook::PAVE_SATURATE
			0.16f,		// GpuSurfaceLook::PAVE_SHEEN
			0.35f,		// GpuSurfaceLook::PAVE_FILM_MIN
			0.03f,		// GpuSurfaceLook::PAVE_RAIN_SHEEN
			0.00f,		// RippleSheen off on stock theatres
			0.55f,		// GpuSurfaceLook::PAVE_LIGHT
			0.35f,		// GpuSurfaceLook::PAVE_LIGHT_BASE
			0.20f,		// GpuSurfaceLook::PAVE_LIGHT_PATCH
			0.60f,		// GpuSurfaceLook::PAVE_LIGHT_RAIN
			0.35f,		// Subtle wet-road specular glare for point/lamp lights globally
		};
	}
	return PaveProfile{
		0.26f,			// Deep rain-soaked charcoal asphalt so crosswalks & neon reflections pop
		0.28f,			// Rich wet asphalt / lane-paint saturation
		0.28f,			// Strong sky specular sheen inside wet asphalt puddles
		0.42f,			// Continuous wet sheen film between deep puddles
		0.10f,			// Pronounced wet sheen lift during active rainfall
		0.22f,			// Live raindrop ripple glints on soaked asphalt
		1.05f,			// Vivid neon & streetlamp specular reflection gain on wet Tokyo roads
		0.42f,			// Even wet-film reflection base
		0.48f,			// Puddle-patch specular concentration
		0.85f,			// Extra reflection surge during active rain
		1.15f,			// Elongated camera-facing neon & streetlamp glare streaks down wet avenues
	};
}

inline ReflectProfile Reflect_Look(bool urban_tokyo)
{
	if (!urban_tokyo) {
		return ReflectProfile{
			0.36f,		// GpuWaterLook::REFLECT_WATER
			0.30f,		// GpuWaterLook::REFLECT_PAVE
			0.35f,		// GpuWaterLook::REFLECT_PAVE_FILM
			72.0f,		// GpuWaterLook::REFLECT_SHORT
			0.20f,		// Subtle raindrop ripple shimmer on wet pavement reflections
			0.35f,		// Mild emissive reflection preservation
		};
	}
	return ReflectProfile{
		0.46f,			// Richer dark canal reflections
		0.56f,			// Strong wet-puddle planar mirror for neon storefronts & signs
		0.44f,			// Wet film between puddles keeps bright signage legible
		168.0f,			// Tall search reach so mid-rise vertical neon signs & rooftop frames reflect across avenues
		0.48f,			// Active raindrop ripple shimmer distorting neon reflections on wet asphalt
		1.00f,			// Full Fresnel neon punch on wet asphalt & dark night canals
	};
}

inline WaterRingProfile Water_Rings(bool urban_tokyo)
{
	if (!urban_tokyo) {
		return WaterRingProfile{
			1.0f,		// GpuWaterLook::RING
			0.55f,		// GpuWaterLook::RING_DENSITY
			26.0f,		// GpuWaterLook::RING_CELL
			9.0f,		// GpuWaterLook::RING_RADIUS
			0.045f,		// GpuWaterLook::RING_RATE
			1.0f,		// LightGlintScale
			1.0f,		// LightSharpScale
		};
	}
	return WaterRingProfile{
		1.35f,			// Crisper canal raindrop ring slope
		0.80f,			// Higher drop density across canals & harbors
		19.0f,			// Tighter drop grid (ground px)
		8.5f,			// Crisp ring radius
		0.055f,			// Lively rain impact tempo
		1.35f,			// Stronger colored neon shimmer ribbons on dark canals
		0.72f,			// Slightly broader specular ribbon along canal ripples
	};
}

inline StreakProfile Rain_Streaks(float precip, float ambient, bool urban_tokyo)
{
	float const p = std::clamp(precip, 0.0f, 1.0f);
	float const amb = std::clamp(ambient, 0.14f, 1.1f);
	StreakProfile s{};
	s.DropsAt4K = urban_tokyo ? 6800.0f : 5200.0f;
	s.RainLum = urban_tokyo ? (0.46f + 0.54f * amb) : (0.28f + 0.72f * amb);
	s.NightAlpha = urban_tokyo ? (0.78f + 0.22f * amb) : (0.68f + 0.32f * amb);
	s.HeadAlpha = (urban_tokyo ? (0.48f + 0.28f * p) : (0.42f + 0.22f * p)) * s.NightAlpha;
	s.HalfWidth = (urban_tokyo ? 0.70f : 0.65f) + (urban_tokyo ? 0.35f : 0.30f) * p;
	s.LengthScale = (urban_tokyo ? 1.15f : 1.05f) + (urban_tokyo ? 0.85f : 0.70f) * p;
	s.SlantLight = 0.18f;
	s.SlantHeavy = urban_tokyo ? 0.38f : 0.34f;
	s.AtmoLumFloor = urban_tokyo ? 0.44f : 0.28f;
	s.AtmoLenBoost = urban_tokyo ? 1.45f : 1.25f;
	s.AtmoAlphaBoost = urban_tokyo ? 1.35f : 1.18f;
	s.SplashLife = urban_tokyo ? 0.28f : 0.26f;
	s.SprayMinPrecip = urban_tokyo ? 0.42f : 0.50f;
	s.SprayMod = urban_tokyo ? 3 : 4;
	s.SprayAlpha = urban_tokyo ? 0.24f : 0.18f;
	s.GlintMod = urban_tokyo ? 3 : 4;
	s.WetFromAtmoScale = urban_tokyo ? 1.20f : 1.05f;
	return s;
}

inline float Smoothstep(float lo, float hi, float v)
{
	if (hi <= lo) return (v >= hi) ? 1.0f : 0.0f;
	float const t = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}

/// CPU mirror of fs_waterfx.sc emissive neon reflection factor (0..1) so matte concrete stays grounded
/// while saturated neon signage and warm storefronts punch brightly across wet asphalt & canals.
inline float Neon_Reflect_Factor(float r, float g, float b, float punch)
{
	float const rmax = std::max({ r, g, b });
	float const rmin = std::min({ r, g, b });
	float const rsat = rmax - rmin;
	return std::clamp(punch * Smoothstep(0.14f, 0.36f, rsat) * Smoothstep(0.20f, 0.55f, rmax), 0.0f, 1.0f);
}

/// CPU mirror of fs_worldlight.sc viewer-facing wet-asphalt glare multiplier for POINT lights
/// (streetlamps and building neon spill lights). dx/dy are ground-plane offsets (pixel - light) in leptons.
inline float Point_Pave_Glare_Factor(float dx, float dy, float point_glare, float pave_patch_gain)
{
	if (point_glare <= 0.001f) {
		return 1.0f;
	}
	float const fwd = (dx + dy) * 0.70710678f;
	float const lat = std::fabs(dx - dy) * 0.70710678f;
	float const ldl = std::max(std::hypot(dx, dy), 1.0f);
	float const dir_k = std::pow(std::clamp(fwd / ldl, 0.0f, 1.0f), 2.0f);
	float const narrow = std::exp(-(lat * lat) / std::max(ldl * ldl * 0.22f + 9216.0f, 1.0f));
	float const glare = dir_k * narrow;
	return 1.0f + point_glare * 1.45f * glare * (0.50f + 0.50f * std::clamp(pave_patch_gain, 0.0f, 1.5f));
}

} // namespace RainLook
