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

/*
 * What glows on ground made of sheets keeps its light at night (presentation only; tests/groundglow): the growth round Tiberium, its liquid and
 * the crystals in the tiles' pictures, told by their green. The night takes only a part from them of what it takes elsewhere, and a slow breath
 * lies on that light, out of step from place to place (ground_sheets.sh Sheet_Glow).
 */
struct GroundGlowLook
{
	static constexpr float KEPT = 0.7f;				// The share the strongest glow keeps of what the night takes elsewhere.
	static constexpr float FROM = 0.18f;			// How far a colour's green lies over its red and its blue where it begins to glow ...
	static constexpr float FULL = 0.43f;			// ... and where it glows in full. Grass lies below.
	static constexpr float WEB_FROM = 0.24f;		// The web of the growth is too yellow for that. On its own sheet green over blue tells it
	static constexpr float WEB_FULL = 0.60f;		// from the moss between.
	static constexpr float BREATH = 0.08f;			// The breath, as a share of the light kept,
	static constexpr float BREATH_SHORT = 6.0f;		// between these two periods in seconds,
	static constexpr float BREATH_LONG = 10.0f;
	static constexpr float BREATH_WAVE = 9.0f;		// and the cells over which it falls out of step.
};


/// The share of the light of day a full glow keeps at a night of 0 to 1. Nothing by day, when the ground has all its light.
inline float Ground_Glow_Kept(float night)
{
	return GroundGlowLook::KEPT * std::clamp(night, 0.0f, 1.0f);
}


/// Where a wave of the breath stands at a game time in seconds, 0 to 1.
inline float Ground_Glow_Phase(double seconds, float period)
{
	double const turns = std::max(seconds, 0.0) / double(period);
	return float(turns - std::floor(turns));
}
