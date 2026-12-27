/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef EMPFXMATH_H
#define EMPFXMATH_H

/*
 * Geometry and timing curves for the EM Pulse electrical ball effect (shaderfx.cpp, render only).
 * Maps a pulse's cell radius and frame age onto a non-folding 3D plasma dome, concentric inner
 * surge shell, radial/perimeter arc reach, and dynamic wavefront lights reaching the exact outer
 * boundary of the pulse's effect area. Pure: no engine types.
 */

#include <algorithm>
#include <cmath>

namespace EmpFxMath
{

inline constexpr float CELL_LEPTONS = 256.0f;
inline constexpr float LEPTONS_TO_SCREEN_PX = 33.94f / 256.0f;
inline constexpr float DOME_FRAMES = 38.0f;
inline constexpr float AFTER_FRAMES = 14.0f;
inline constexpr float ARRIVAL_U = 0.63f;		// Normalized dome age when the outer front reaches 100% of the effect area.
inline constexpr float MID_RING_RHO = 0.56f;	// Inner/outer dome mesh split radius.
inline constexpr float OUTER_PAD_RHO = 1.04f;	// Polygon margin outside r = 1.0 so the shader rim never clips on chords.
inline constexpr float MAX_SAFE_LIFT_SHARE = 0.25f;	// Below 0.22 / sqrt(1 - 0.56^2) = 0.265 so north limb quads never fold.


inline float Smooth01(float e0, float e1, float x)
{
	if (e1 <= e0) {
		return (x >= e1) ? 1.0f : 0.0f;
	}
	float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


// Exact horizontal screen-pixel radius corresponding to 'radius_cells * CELL_LEPTON' world leptons.
inline float Full_Radius_Px(int radius_cells)
{
	if (radius_cells <= 0) {
		return 0.0f;
	}
	return static_cast<float>(radius_cells) * CELL_LEPTONS * LEPTONS_TO_SCREEN_PX;
}


// Share (0..1) of the pulse's full effect-area radius reached at normalized dome age u (age / DOME_FRAMES).
// Surges rapidly from an initial core orb (0.14) to exact 1.000 at u = ARRIVAL_U and holds the boundary through decay.
inline float Ball_Radius_Share(float u)
{
	if (u <= 0.0f) {
		return 0.14f;
	}
	if (u >= ARRIVAL_U) {
		return 1.0f;
	}
	float const t = std::clamp(u / ARRIVAL_U, 0.0f, 1.0f);
	return 0.14f + 0.86f * (1.0f - std::pow(1.0f - t, 2.35f));
}


// Opacity envelope (0..1) of the 3D electrical plasma dome across normalized age u (0..1).
// Stays intense all the way to boundary arrival (u = ARRIVAL_U), flashes along the perimeter, and decays cleanly to 0 at u = 1.
inline float Dome_Envelope(float u)
{
	if (u < 0.0f || u >= 1.0f) {
		return 0.0f;
	}
	float const ignite = Smooth01(0.0f, 0.035f, u);
	if (u <= ARRIVAL_U) {
		float const travel = u / ARRIVAL_U;
		return ignite * (1.0f - 0.10f * travel);
	}
	float const tail = (u - ARRIVAL_U) / (1.0f - ARRIVAL_U);
	float const boundary_surge = 0.10f * std::exp(-tail * 5.5f);
	float const decay = std::pow(std::max(0.0f, 1.0f - tail), 1.45f);
	return std::clamp((0.90f + boundary_surge) * decay, 0.0f, 1.0f);
}


// Normalized radius (0..1.05, inside the current ball) of the secondary inner plasma surge shell.
inline float Secondary_Wave_Share(float u)
{
	float const w = (u - 0.12f) / 0.72f;
	if (w <= 0.0f) {
		return 0.0f;
	}
	if (w >= 1.0f) {
		return 1.02f;
	}
	return 1.02f * (1.0f - std::pow(1.0f - w, 1.85f));
}


// Normalized radius (0..0.48, inside the current ball) of the incandescent central detonation orb.
inline float Core_Orb_Share(float u)
{
	if (u < 0.0f || u >= 0.72f) {
		return 0.0f;
	}
	float const swell = Smooth01(0.0f, 0.10f, u);
	float const cool = 1.0f - Smooth01(0.18f, 0.72f, u);
	return (0.14f + 0.30f * swell) * cool;
}


// Boundary-arrival surge (0..1): peaks as the electrical ball slams into and locks onto the outer edge of the effect area.
inline float Boundary_Lock_Surge(float u)
{
	if (u <= 0.42f || u >= 1.0f) {
		return 0.0f;
	}
	float const rise = Smooth01(0.42f, ARRIVAL_U, u);
	float const fall = 1.0f - Smooth01(ARRIVAL_U + 0.08f, 1.0f, u);
	return rise * fall;
}


// Vertical screen-pixel arch of the 3D dome apex at radius_px and normalized age u, bounded so north quads stay monotonic.
inline float Dome_Apex_Lift_Px(float radius_px, float u)
{
	if (radius_px <= 0.0f) {
		return 0.0f;
	}
	float const clamped_u = std::clamp(u, 0.0f, 1.0f);
	float const share = std::min(MAX_SAFE_LIFT_SHARE, 0.235f - 0.045f * clamped_u);
	return radius_px * share;
}


// Central dynamic flash light reach in cells: covers the expanding ball out to the full effect-area radius + 1.5 cells margin.
inline float Center_Light_Reach_Cells(int radius_cells, float u)
{
	if (radius_cells <= 0) {
		return 0.0f;
	}
	float const r = static_cast<float>(radius_cells);
	float const cur = r * Ball_Radius_Share(std::clamp(u, 0.0f, 1.0f));
	return std::min(r + 1.5f, std::max(2.5f, cur + 1.5f));
}


// Radial distance in cells of the travelling perimeter arc lights riding the expanding wavefront to the boundary.
inline float Wavefront_Light_Radius_Cells(int radius_cells, float u)
{
	if (radius_cells <= 0) {
		return 0.0f;
	}
	return static_cast<float>(radius_cells) * Ball_Radius_Share(std::clamp(u, 0.0f, 1.0f)) * 0.94f;
}

} // namespace EmpFxMath

#endif
