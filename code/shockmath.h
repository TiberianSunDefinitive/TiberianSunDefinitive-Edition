/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef SHOCKMATH_H
#define SHOCKMATH_H

/*
 * How big an explosion's shock front is drawn (shaderfx.cpp Draw_Fire_Ring, render only), from the impact of the
 * weapon hit that made it. The explosion art alone does not tell a heavy hit from a light one: the AP and RPG
 * warheads list wide, flat splash art, so a Titan shell or an RPG tower hit drew a front as large as artillery.
 * Pure: no engine types.
 */

#include <algorithm>
#include <cmath>

namespace ShockMath
{

inline constexpr float SPREAD_FULL = 4.0f;		// Warhead Spread counted up to this (the HE family's).
inline constexpr float SPREAD_NONE = 0.75f;		// Spread 0 counts as this (Modify_Damage's own fall-off without one).
inline constexpr float WEIGHT_SMALL = 90.0f;	// Blast weight of the smallest front and below.
inline constexpr float WEIGHT_FULL = 140.0f;	// Blast weight from which a hit keeps the front its art gives it.
inline constexpr float K_SMALL = 0.35f;			// Explosion size the smallest front is drawn at.
inline constexpr float STRENGTH_SMALL = 0.7f;	// Share of the wall's height and strength the smallest front keeps.


// The impact of a weapon hit: its damage, weighted by how far its warhead spreads it (Spread, capped at SPREAD_FULL).
inline float Blast_Weight(int damage, int spread)
{
	float const s = (spread <= 0) ? SPREAD_NONE : std::min(static_cast<float>(spread), SPREAD_FULL);
	return static_cast<float>(std::max(damage, 0)) * s / SPREAD_FULL;
}


// 0 (a light hit: the smallest front) to 1 (a heavy hit: the front its art gives it).
inline float Impact_Share(float weight)
{
	return std::clamp((weight - WEIGHT_SMALL) / (WEIGHT_FULL - WEIGHT_SMALL), 0.0f, 1.0f);
}


// The explosion size the front is drawn at: the art's own size k for a full share, K_SMALL for none.
inline float Ring_K(float k, float share)
{
	if (k <= K_SMALL || share >= 1.0f) {
		return k;
	}
	return K_SMALL + (k - K_SMALL) * std::clamp(share, 0.0f, 1.0f);
}


// Multiplier for the wall's height, its dust and the bend of the air.
inline float Ring_Strength(float share)
{
	if (share >= 1.0f) {
		return 1.0f;
	}
	return STRENGTH_SMALL + (1.0f - STRENGTH_SMALL) * std::clamp(share, 0.0f, 1.0f);
}


inline constexpr float TWO_PI = 6.283185307f;
inline constexpr float SLOPE_LEVEL_LEPTONS = 104.0f;	// One terrain elevation step in leptons (LEVEL_LEPTON_H).


// Deterministic uncorrelated phase angle in [0, 2*pi) from a 0..1 blast seed and harmonic salt.
inline float Phase_From_Seed(float seed, float salt)
{
	float const raw = std::sin(seed * 91.3458f + salt * 47.9531f) * 43758.5453f;
	float const f = raw - std::floor(raw);
	return f * TWO_PI;
}


/*
 * Anisotropic blast-front radius multiplier around screen azimuth phi (radians). Combines odd and even
 * non-aligned directional harmonics (venting dipole, shear quadrupole, and Rayleigh-Taylor fingers) whose
 * relative amplitude grows as the wave decelerates over progress 0..1, avoiding a compass-round ellipse
 * while keeping mean reach 1.0 and periodic seam continuity at 0 / 2*pi.
 */
inline float Azimuth_Warp(float phi, float seed, float progress)
{
	float const p = std::clamp(progress, 0.0f, 1.0f);
	float const m1 = std::cos(phi - Phase_From_Seed(seed, 1.1f));
	float const m2 = std::cos(2.0f * phi - Phase_From_Seed(seed, 2.3f));
	float const m3 = std::cos(3.0f * phi - Phase_From_Seed(seed, 3.7f));
	float const m5 = std::cos(5.0f * phi - Phase_From_Seed(seed, 5.9f));
	float const wave = 0.36f * m1 + 0.27f * m2 + 0.23f * m3 + 0.14f * m5;
	return std::clamp(1.0f + (0.10f + 0.14f * p) * wave, 0.74f, 1.26f);
}


/*
 * Azimuthal overpressure channeling 0..1 at angle phi and expansion progress 0..1. Concentrates energy into
 * 2-4 irregular blowout surges separated by zero-energy vent breaks, and progressively erodes weaker bridges
 * as the shock expands so no blast ever forms an unbroken 360-degree hoop.
 */
inline float Lobe_Energy(float phi, float seed, float progress)
{
	float const p = std::clamp(progress, 0.0f, 1.0f);
	float const s1 = std::cos(phi - Phase_From_Seed(seed, 1.1f) + 0.18f);
	float const s2 = std::cos(2.0f * phi - Phase_From_Seed(seed, 7.1f) + 0.30f * p);
	float const s3 = std::cos(3.0f * phi - Phase_From_Seed(seed, 3.7f) - 0.25f * p);
	float const s4 = std::cos(4.0f * phi - Phase_From_Seed(seed, 11.3f) + 0.40f * p);
	float const raw = 0.50f + 0.24f * s1 + 0.22f * s2 + 0.24f * s3 + 0.16f * s4;
	float const cut = 0.28f + 0.34f * p;
	float const t = std::clamp((raw - cut) / 0.44f, 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


// Ground topography impedance: uphill slopes retard outward ground shock reach; downhill slopes let it spill slightly further.
inline float Slope_Reach_Scale(int origin_z, int sample_z)
{
	float const levels = static_cast<float>(sample_z - origin_z) / SLOPE_LEVEL_LEPTONS;
	if (levels > 0.0f) {
		return std::clamp(1.0f / (1.0f + 0.24f * levels), 0.64f, 1.0f);
	}
	return std::clamp(1.0f + 0.06f * std::min(-levels, 2.0f), 1.0f, 1.12f);
}


// Mach reflection pile-up against ascending slopes and thinning down descending slopes.
inline float Slope_Pileup(int origin_z, int sample_z)
{
	float const levels = static_cast<float>(sample_z - origin_z) / SLOPE_LEVEL_LEPTONS;
	if (levels > 0.0f) {
		return 1.0f + 0.20f * std::min(levels, 2.0f);
	}
	return std::max(0.78f, 1.0f + 0.09f * levels);
}


// Radial thickness (in screen horizontal pixels) of the 3D rolling shock shell so left/right limbs never pinch to a 1px wire.
inline float Skirt_Thickness_Px(float radius_px, float k, float progress)
{
	float const p = std::clamp(progress, 0.0f, 1.0f);
	float const target = (12.0f + 13.0f * std::min(std::max(k, 0.35f), 1.5f)) * (0.62f + 0.58f * p);
	float const cap = std::max(1.0f, radius_px * 0.62f);
	return std::min(std::max(target, 6.0f), cap);
}

}

#endif
