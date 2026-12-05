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
 * Ground marks laid along a unit's path between two rendered frames (shaderfx.cpp Track_Units). A paced draw lets
 * several game ticks run undrawn, so a unit's track bridges a gap of ticks and the marks of the whole path are laid at
 * once, each at its own distance along the path. Render-only arithmetic.
 */
namespace TrackGap {

// Does a track last seen at tick seen still continue at tick frame?
constexpr bool Bridged(int seen, int frame, int gap_max)
{
	return frame > seen && frame - seen <= gap_max;
}

// Calls emit(distance) for every mark along a path of length moved, one every spacing, the first spacing - carry from
// the start (carry: distance since the last mark before this path). Returns the carry after the path.
template <typename Emit>
float Lay_Marks(float carry, float moved, float spacing, Emit && emit)
{
	if (spacing <= 0.0f) {
		return 0.0f;
	}
	carry = std::fmod(std::max(carry, 0.0f), spacing);
	if (moved <= 0.0f) {
		return carry;
	}
	for (float at = spacing - carry; at <= moved; at += spacing) {
		emit(at);
	}
	return std::fmod(carry + moved, spacing);
}

// The tick a mark at distance at along a path of length moved, covered over gap ticks ending at frame, was made in.
constexpr int Mark_Tick(int frame, int gap, float at, float moved)
{
	float const share = (moved > 0.0f) ? std::clamp(at / moved, 0.0f, 1.0f) : 1.0f;
	return frame - gap + std::clamp(static_cast<int>(share * static_cast<float>(gap) + 0.5f), 0, gap);
}

} // namespace TrackGap
