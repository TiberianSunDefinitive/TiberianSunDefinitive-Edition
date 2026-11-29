/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The static cloud noise of the soft shroud. shroudfx.cpp bakes it into the mask over the map
// and bgfxbackend.cpp bakes the same function into a tile for the ground past the map's diamond,
// so the cloud runs on across the boundary with no step.

#pragma once

#include "cloudnoise.h"

/// Haze noise 0.20 .. 1.0 for the texel (gx, gy) of a grid with `sub` texels per map cell: a broad
/// octave (half a cell per noise sample) plus a finer one (a third of a cell). It repeats every
/// CLOUD_NOISE_SIZE cells along each axis.
inline float Shroud_Haze_Noise(int gx, int gy, int sub)
{
	int const mask = CLOUD_NOISE_SIZE - 1;
	float const a = (float)CloudNoise256[(((gy * 2 / sub) & mask) * CLOUD_NOISE_SIZE) + ((gx * 2 / sub) & mask)] / 255.0f;
	float const b = (float)CloudNoise256[((((gy * 3 + 23 * sub) / sub) & mask) * CLOUD_NOISE_SIZE) + (((gx * 3 + 61 * sub) / sub) & mask)] / 255.0f;
	return(0.20f + 0.80f * (0.65f * a + 0.35f * b));
}
