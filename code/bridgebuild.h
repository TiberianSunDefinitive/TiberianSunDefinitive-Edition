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
 * build-in"): the segments a repair restores appear whole, one after another, starting with the one nearest the
 * repair hut. A segment that was standing before the repair is not part of the sequence. Pure timing on the render
 * clock; no engine types, nothing saved, nothing the simulation reads. damagefx.cpp keeps the record and hides the
 * sprites of a segment still waiting; tests/bridgebuild checks the rules.
 */
namespace BridgeBuild {

namespace Look {
	static constexpr float STAGGER_S = 0.20f;		// Between a segment and the next one a cell further from the hut.
	static constexpr float MAX_DELAY_S = 6.0f;		// The far segments of a very long span appear together after this.
	static constexpr int MAX_CELLS = 8192;			// Records kept at once.
	static constexpr float WRECK_CLEAR_S = 1.6f;	// The wreck under a narrow elevated bridge sinks away in this time once its segment stands.
}

// Seconds before a segment `distance` cells from the hut appears, the restored segment nearest the hut being `first` cells from it.
inline float Start_Delay(int distance, int first)
{
	int const steps = std::max(0, std::abs(distance) - std::abs(first));
	return std::min(Look::MAX_DELAY_S, static_cast<float>(steps) * Look::STAGGER_S);
}

// True once a segment is shown, `age` seconds after its start time; its record can then go.
inline bool Shown(float age)
{
	return age >= 0.0f;
}

// A low bridge piece (1 for OVERLAY_LOWBRIDGE_01 .. 28 for _28, damagelook.h Low_Bridge_Look) the repair replaced: only
// the gap of a destroyed span (27, 28) comes in; a standing piece (whole, damaged, a flank beside the gap) is swapped at once.
inline bool Low_Piece_Comes_In(int index)
{
	return index == 27 || index == 28;
}

// Chebyshev distance in cells from the hut.
inline int Cell_Distance(int x, int y, int hut_x, int hut_y)
{
	return std::max(std::abs(x - hut_x), std::abs(y - hut_y));
}

}
