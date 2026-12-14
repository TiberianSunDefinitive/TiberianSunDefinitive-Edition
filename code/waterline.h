/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The waterline on vehicles in water (docs/gpu_water_stealth.md section 3.19): which objects take one, how high it stands
// over the object's base for the water depth under it, and how much of the water's colour a pixel below it takes. Pure;
// render-only. fs_gpusprite.sc applies Cover per pixel from the values gpusprite.cpp hands it.

#pragma once

#include <algorithm>

namespace Waterline {

constexpr float MIN_DEPTH = 0.05f;			// Shallower water (cells from the bank) draws no line.
constexpr float LINE_PX_PER_CELL = 2.0f;	// Line height over the object's base per cell of depth, tactical pixels.
constexpr float DRAFT_PX = 3.0f;			// The most a vehicle sits in the water, tactical pixels.
constexpr float COVER_MIN = 0.45f;			// Share of the water's colour just under the line ...
constexpr float COVER_MAX = 0.80f;			// ... and at the object's base.
constexpr float FOAM_PX = 1.0f;				// The foam line under the line, tactical pixels.

// What the gate needs to know of an object.
struct Subject
{
	float Depth = 0.0f;			// The fine water depth under it, cells; 0 on a bank or dry ground.
	bool Swims = false;			// It can be in water: amphibious, floating or a ship. A land vehicle on a beach is not.
	bool OnBridge = false;
	bool InAir = false;
	bool Hover = false;			// Hover units ride above the surface.
	bool InLimbo = false;
	bool Ice = false;
};


inline bool Takes_Line(Subject const & s)
{
	return s.Swims && !s.OnBridge && !s.InAir && !s.Hover && !s.InLimbo && !s.Ice && s.Depth > MIN_DEPTH;
}


// The line's height over the object's base, in pixels of a view scaled by scale.
inline float Line_Px(float depth_cells, float draft_px, float scale)
{
	return std::min(std::max(depth_cells, 0.0f) * LINE_PX_PER_CELL, draft_px) * scale;
}


// The share of the water's colour a pixel height_px over the base takes under a line line_px high: 0 above the line.
inline float Cover(float height_px, float line_px)
{
	float const sub = line_px - height_px;
	if (sub <= 0.0f) {
		return 0.0f;
	}
	float const t = std::clamp(sub / std::max(line_px, 1.0f), 0.0f, 1.0f);
	return COVER_MIN + (COVER_MAX - COVER_MIN) * t;
}

}	// namespace Waterline
