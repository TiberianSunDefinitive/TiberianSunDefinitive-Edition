/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef NUKEFXMATH_H
#define NUKEFXMATH_H

/*
 * Geometry, multi-stage timing curves, and radial wavefront damage schedule for the
 * Nuclear Detonation Demo (shaderfx.cpp & viewdiag.cpp; demo only, not a buildable superweapon).
 * Models atmospheric re-entry, bhangmeter double-flash, 3D boiling Ground Zero fireball,
 * fleeting Wilson condensation dome, supersonic Mach shockwave sweeping 100% of the effect area,
 * molten crater cooling, towering 3D toroidal rising mushroom cloud, and frame-synchronized
 * circular blast damage attenuation. Pure: no engine types.
 */

#include <algorithm>
#include <cmath>

namespace NukeFxMath
{

inline constexpr float CELL_LEPTONS = 256.0f;
inline constexpr float LEPTONS_TO_SCREEN_PX = 33.94f / 256.0f;
inline constexpr int DEFAULT_RADIUS_CELLS = 11;		// Matches the 11-cell EM Pulse AOE (~373.3 px horizontal radius).
inline constexpr int DEFAULT_PEAK_DAMAGE = 1400;

inline constexpr float REENTRY_FRAMES = 14.0f;		// Pre-detonation atmospheric warhead streak (-14 .. 0 frames).
inline constexpr float FLASH_FRAMES = 26.0f;		// Bhangmeter double-flash optical window.
inline constexpr float MACH_ARRIVAL_FRAMES = 26.0f;	// Frame age when the supersonic Mach front hits 100% of radius_cells.
inline constexpr float MACH_TOTAL_FRAMES = 42.0f;	// Total life of the full-AOE Mach thermal dome & dust wall.
inline constexpr float FIREBALL_FRAMES = 48.0f;		// 3D boiling Ground Zero fireball before full handoff into the cap.
inline constexpr float PLUME_START_FRAME = 6.0f;	// Rising mushroom column & toroidal cap emergence.
inline constexpr float PLUME_TOTAL_FRAMES = 215.0f;	// Duration of the rising & cooling mushroom cloud after emergence.
inline constexpr float CRATER_FRAMES = 260.0f;		// Molten crater fissures & radial blast scorch apron duration.
inline constexpr float TOTAL_EVENT_FRAMES = 260.0f;

inline constexpr int BLAST_STEPS = 26;				// Discrete simulation ticks (0..BLAST_STEPS) for radial blast sweep.

inline constexpr float MID_RING_RHO = 0.56f;		// Inner/outer 3D dome mesh split radius.
inline constexpr float OUTER_PAD_RHO = 1.04f;		// Polygon margin outside r = 1.0 so shader rims never clip on chords.
inline constexpr float MAX_SAFE_LIFT_SHARE = 0.25f;	// Bounds vertical dome apex lift so north-limb quads never fold.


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


// Pre-detonation warhead descent progress (0 at high altitude .. 1 at Ground Zero); -1 outside [-REENTRY_FRAMES, 0).
inline float Reentry_Progress(float age_frames)
{
	if (age_frames < -REENTRY_FRAMES || age_frames >= 0.0f) {
		return -1.0f;
	}
	return std::clamp((age_frames + REENTRY_FRAMES) / REENTRY_FRAMES, 0.0f, 1.0f);
}


// Atmospheric nuclear double-flash ("bhangmeter") optical intensity (0..1).
// Normal mode exhibits prompt peak -> hydrodynamic opaque shock minimum -> broader second thermal maximum.
// Reduced-flashes mode replaces the two-peak strobe with a single moderated smooth thermal swell (<= 0.50).
inline float Double_Flash_Intensity(float age_frames, bool reduced_flashes)
{
	if (age_frames < 0.0f || age_frames >= FLASH_FRAMES) {
		return 0.0f;
	}
	if (reduced_flashes) {
		float const rise = Smooth01(0.0f, 3.0f, age_frames);
		float const fall = std::pow(1.0f - Smooth01(4.5f, FLASH_FRAMES, age_frames), 1.35f);
		return std::clamp(0.50f * rise * fall, 0.0f, 0.50f);
	}
	float const d1 = std::max(0.0f, age_frames - 0.8f) / 2.1f;
	float const p1 = Smooth01(0.0f, 0.55f, age_frames) * std::exp(-d1 * d1);
	float const d2 = std::max(0.0f, age_frames - 8.5f) / 7.8f;
	float const p2 = Smooth01(3.2f, 7.8f, age_frames) * std::exp(-std::pow(d2, 1.75f));
	float const base = 0.24f * (1.0f - Smooth01(4.0f, 22.0f, age_frames));
	return std::clamp(p1 * 0.82f + p2 * 0.74f + base, 0.0f, 1.0f);
}


// Share (0..1) of the full effect-area radius reached by the supersonic Mach shockwave & thermal front.
// Expands monotonically via Sedov-Taylor deceleration to exact 1.000 at age = MACH_ARRIVAL_FRAMES.
inline float Mach_Blast_Radius_Share(float age_frames)
{
	if (age_frames <= 0.0f) {
		return 0.10f;
	}
	if (age_frames >= MACH_ARRIVAL_FRAMES) {
		return 1.0f;
	}
	float const t = std::clamp(age_frames / MACH_ARRIVAL_FRAMES, 0.0f, 1.0f);
	return 0.10f + 0.90f * (1.0f - std::pow(1.0f - t, 2.35f));
}


// Opacity envelope (0..1) of the full-AOE supersonic Mach thermal dome across 0..MACH_TOTAL_FRAMES.
inline float Mach_Dome_Envelope(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= MACH_TOTAL_FRAMES) {
		return 0.0f;
	}
	float const ignite = Smooth01(0.0f, 1.2f, age_frames);
	if (age_frames <= MACH_ARRIVAL_FRAMES) {
		float const u = age_frames / MACH_ARRIVAL_FRAMES;
		return ignite * (1.0f - 0.16f * u);
	}
	float const tail = (age_frames - MACH_ARRIVAL_FRAMES) / (MACH_TOTAL_FRAMES - MACH_ARRIVAL_FRAMES);
	float const rim_lock = 0.12f * std::exp(-tail * 5.0f);
	float const decay = std::pow(std::max(0.0f, 1.0f - tail), 1.50f);
	return std::clamp((0.84f + rim_lock) * decay, 0.0f, 1.0f);
}


// Boundary-arrival surge (0..1) as the Mach blast wave reaches 100% of the effect area.
inline float Mach_Boundary_Surge(float age_frames)
{
	if (age_frames <= 14.0f || age_frames >= MACH_TOTAL_FRAMES) {
		return 0.0f;
	}
	float const rise = Smooth01(14.0f, MACH_ARRIVAL_FRAMES, age_frames);
	float const fall = 1.0f - Smooth01(MACH_ARRIVAL_FRAMES + 1.5f, MACH_TOTAL_FRAMES, age_frames);
	return rise * fall;
}


// Fleeting white transonic Wilson condensation vapor cloud envelope (0..1) behind the early Mach shock dome.
inline float Wilson_Vapor_Envelope(float age_frames)
{
	if (age_frames <= 1.5f || age_frames >= 16.5f) {
		return 0.0f;
	}
	float const form = Smooth01(1.5f, 5.5f, age_frames);
	float const evap = 1.0f - Smooth01(7.5f, 16.5f, age_frames);
	return form * evap;
}


// Share (0..0.46) of full_px occupied by the 3D boiling Ground Zero core fireball before lifting into the cap.
inline float Fireball_Radius_Share(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= FIREBALL_FRAMES) {
		return 0.0f;
	}
	float const swell = Smooth01(0.0f, 14.0f, age_frames);
	float const pinch = Smooth01(18.0f, FIREBALL_FRAMES, age_frames);
	return (0.11f + 0.33f * swell) * (1.0f - 0.34f * pinch);
}


// Screen-pixel buoyant upward lift of the 3D fireball center as it detaches from Ground Zero into the rising cap.
inline float Fireball_Lift_Px(float full_px, float age_frames)
{
	if (full_px <= 0.0f || age_frames <= 10.0f) {
		return 0.0f;
	}
	float const u = std::clamp((age_frames - 10.0f) / (FIREBALL_FRAMES - 10.0f), 0.0f, 1.0f);
	return full_px * 0.38f * std::pow(u, 1.25f);
}


// Opacity envelope (0..1) of the Ground Zero 3D fireball hemisphere as it hands off into the Mushroom Cloud.
inline float Fireball_Envelope(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= FIREBALL_FRAMES) {
		return 0.0f;
	}
	float const ignite = Smooth01(0.0f, 0.8f, age_frames);
	float const handoff = 1.0f - Smooth01(16.0f, FIREBALL_FRAMES, age_frames);
	return ignite * handoff;
}


// Bounded vertical screen-pixel arch of a 3D dome apex at radius_px and normalized age u, preventing north-limb folding.
inline float Dome_Apex_Lift_Px(float radius_px, float u)
{
	if (radius_px <= 0.0f) {
		return 0.0f;
	}
	float const cu = std::clamp(u, 0.0f, 1.0f);
	float const share = std::min(MAX_SAFE_LIFT_SHARE, 0.24f - 0.045f * cu);
	return radius_px * share;
}


// Normalized age (0..1) of the rising Mushroom Cloud; -1 before emergence or after dissipation.
inline float Plume_Progress(float age_frames)
{
	float const rel = age_frames - PLUME_START_FRAME;
	if (rel < 0.0f || rel >= PLUME_TOTAL_FRAMES) {
		return -1.0f;
	}
	return std::clamp(rel / PLUME_TOTAL_FRAMES, 0.0f, 1.0f);
}


// Monotonically rising screen-pixel height of the Mushroom Cloud from Ground Zero base to toroidal crown apex.
inline float Plume_Height_Px(float full_px, float age_frames)
{
	if (full_px <= 0.0f) {
		return 0.0f;
	}
	float const p = std::clamp((age_frames - PLUME_START_FRAME) / PLUME_TOTAL_FRAMES, 0.0f, 1.0f);
	float const climb = 1.0f - std::pow(1.0f - p, 2.25f);
	return full_px * (0.28f + 0.66f * climb);
}


// Monotonically widening screen-pixel half-width of the Mushroom Cloud upright canvas (toroidal cap + ground dust skirt).
inline float Plume_Half_Width_Px(float full_px, float age_frames)
{
	if (full_px <= 0.0f) {
		return 0.0f;
	}
	float const p = std::clamp((age_frames - PLUME_START_FRAME) / PLUME_TOTAL_FRAMES, 0.0f, 1.0f);
	float const spread = 1.0f - std::pow(1.0f - p, 1.95f);
	return full_px * (0.26f + 0.30f * spread);
}


// Normalized vertical center (0..1 inside the upright plume quad) of the rolling toroidal mushroom cap.
inline float Plume_Cap_Center_Y(float age_frames)
{
	float const p = std::clamp((age_frames - PLUME_START_FRAME) / PLUME_TOTAL_FRAMES, 0.0f, 1.0f);
	return 0.52f + 0.22f * (1.0f - std::pow(1.0f - p, 1.80f));
}


// Internal thermonuclear firelight heat (0..1) glowing from inside the mushroom stem and toroidal vortex cap.
inline float Plume_Fire_Heat(float age_frames)
{
	float const p = Plume_Progress(age_frames);
	if (p < 0.0f) {
		return 0.0f;
	}
	return std::pow(1.0f - p, 1.18f);
}


// Opacity envelope (0..1) of the Mushroom Cloud across its emergence, towering maturity, and high-altitude drift.
inline float Plume_Envelope(float age_frames)
{
	float const p = Plume_Progress(age_frames);
	if (p < 0.0f) {
		return 0.0f;
	}
	float const emerge = Smooth01(0.0f, 0.08f, p);
	float const dissipate = 1.0f - Smooth01(0.70f, 1.0f, p);
	return emerge * dissipate;
}


// Screen-pixel horizontal radius of the Ground Zero molten crater & charred radial blast apron.
inline float Crater_Radius_Px(float full_px)
{
	return (full_px > 0.0f) ? (full_px * 0.88f) : 0.0f;
}


// Incandescent molten-glass fissure glow (0..1) at Ground Zero cooling over CRATER_FRAMES.
inline float Crater_Molten_Glow(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= CRATER_FRAMES) {
		return 0.0f;
	}
	float const u = age_frames / CRATER_FRAMES;
	return std::pow(1.0f - u, 2.10f);
}


// Overall Ground Zero scorch & molten crater opacity envelope (0..1).
inline float Crater_Envelope(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= CRATER_FRAMES) {
		return 0.0f;
	}
	float const stamp = Smooth01(0.0f, 1.5f, age_frames);
	float const fade = 1.0f - Smooth01(CRATER_FRAMES * 0.72f, CRATER_FRAMES, age_frames);
	return stamp * fade;
}


// Outer radius (in cells) reached by the synchronized blast damage wave at discrete simulation step (0..BLAST_STEPS).
inline float Blast_Band_Radius_Cells(int step, int radius_cells)
{
	if (radius_cells <= 0 || step < 0) {
		return 0.0f;
	}
	float const clamped_step = static_cast<float>(std::min(step, BLAST_STEPS));
	float const share = (step >= BLAST_STEPS)
		? 1.0f
		: Mach_Blast_Radius_Share(clamped_step * (MACH_ARRIVAL_FRAMES / static_cast<float>(BLAST_STEPS)));
	return static_cast<float>(radius_cells) * share;
}


// Outer radius (in world leptons) reached by the synchronized blast damage wave at discrete simulation step (0..BLAST_STEPS).
inline int Blast_Band_Radius_Leptons(int step, int radius_cells)
{
	if (radius_cells <= 0 || step < 0) {
		return 0;
	}
	if (step >= BLAST_STEPS) {
		return radius_cells * static_cast<int>(CELL_LEPTONS);
	}
	return static_cast<int>(std::lround(Blast_Band_Radius_Cells(step, radius_cells) * CELL_LEPTONS));
}


// Circularly attenuated blast damage at normalized radial distance dist_ratio = dist / (radius_cells * CELL_LEPTONS).
// Strictly 0 outside the effect area (dist_ratio > 1.0); searing overpressure & thermal damage right out to 1.0.
inline int Blast_Damage_At_Ratio(float dist_ratio, int peak_damage)
{
	if (peak_damage <= 0 || dist_ratio > 1.0f) {
		return 0;
	}
	float const r = std::clamp(dist_ratio, 0.0f, 1.0f);
	float const curve = 0.15f + 0.85f * std::pow(1.0f - r, 1.55f);
	return std::max(1, static_cast<int>(std::lround(static_cast<float>(peak_damage) * curve)));
}

} // namespace NukeFxMath

#endif
