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
#include <cstdlib>

/*
 * Build-in of repaired bridge segments in the GPU world view (docs/gpu_damage_look.md, "Bridge repair
 * build-in"). Pure timing functions on the render clock; no engine types, nothing saved, nothing the
 * simulation reads. damagefx.cpp keeps the record and tags the sprites, fs_gpusprite.sc Bridge_Build
 * reveals the pixels; tests/bridgebuild checks the timing.
 */
namespace BridgeBuild {

namespace Look {
	static constexpr float DURATION_S = 1.4f;		// One segment, from nothing to whole.
	static constexpr float STAGGER_S = 0.16f;		// Start delay per cell of distance from the repair hut.
	static constexpr int HUT_REACH = 2;				// Cells nearest the hut start at once (the hut stands beside the span's end).
	static constexpr float MAX_DELAY_S = 4.0f;		// Far segments of a long span start together after this.
	static constexpr float GLOW = 0.55f;			// Strength of the warm edge on the reveal front; none under Reduce flashes.
	static constexpr int MAX_CELLS = 2048;			// Records kept at once.
}

// Seconds before a segment `distance` cells from the hut starts to come in.
inline float Start_Delay(int distance)
{
	int const steps = std::max(0, std::abs(distance) - Look::HUT_REACH);
	return std::min(Look::MAX_DELAY_S, static_cast<float>(steps) * Look::STAGGER_S);
}

// The segment's reveal, 0 (not drawn) to 1 (whole), `age` seconds after the repair; a negative age waits.
inline float Progress(float age, float delay)
{
	return std::clamp((age - delay) / Look::DURATION_S, 0.0f, 1.0f);
}

// True once the segment is whole and its record can go.
inline bool Finished(float age, float delay)
{
	return age - delay >= Look::DURATION_S;
}

// Strength of the glowing edge: the front is steady (no flicker); Reduce flashes removes it.
inline float Edge_Glow(bool reduce_flashes)
{
	return reduce_flashes ? 0.0f : Look::GLOW;
}

// Chebyshev distance in cells from the hut.
inline int Cell_Distance(int x, int y, int hut_x, int hut_y)
{
	return std::max(std::abs(x - hut_x), std::abs(y - hut_y));
}

}
