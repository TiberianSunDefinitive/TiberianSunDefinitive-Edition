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

}

#endif
