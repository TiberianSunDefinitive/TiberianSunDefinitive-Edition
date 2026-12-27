/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef LIQTIBFXMATH_H
#define LIQTIBFXMATH_H

/*
 * Geometry, multi-stage timing curves, and catalyst wavefront schedule for the
 * Liquid Tiberium Missile Blast Demo (shaderfx.cpp & viewdiag.cpp; demo only, not a buildable superweapon).
 * Inspired by C&C 3's Liquid Tiberium / Catalyst detonations: pressurized emerald warhead descent,
 * brief sub-critical implosion pinch, blinding emerald-white exothermic flash, full-AOE (11-cell)
 * neon-green crystalline shockwave, bubbling Ichor-LQ crater & crystal vein fractures, 30-degree
 * 3D raymarched Sarajevo sky-pillar & dual-torus toxic aerosol vortex plume, and fallout crystal seeding.
 * Pure: no engine types.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace LiqTibFxMath
{

inline constexpr float CELL_LEPTONS = 256.0f;
inline constexpr float LEPTONS_TO_SCREEN_PX = 33.94f / 256.0f;
inline constexpr int DEFAULT_RADIUS_CELLS = 11;		// Matches the 11-cell EM Pulse and Nuke Demo AOE (~373.3 px).
inline constexpr int DEFAULT_PEAK_DAMAGE = 1950;

inline constexpr float MISSILE_FRAMES = 14.0f;		// Incoming Liquid-T missile descent (-14 .. 0 frames).
inline constexpr float IMPLOSION_FRAMES = 3.5f;		// Sub-critical emerald energy pinch (0 .. 3.5 frames).
inline constexpr float FLASH_FRAMES = 24.0f;		// Exothermic emerald-white luminescence window.
inline constexpr float SHOCK_ARRIVAL_FRAMES = 24.0f;// Frame age when the neon-emerald shockfront hits 100% of radius_cells.
inline constexpr float SHOCK_TOTAL_FRAMES = 42.0f;	// Total life of the full-AOE emerald shock dome & liquid splash jets.
inline constexpr float CORE_DOME_FRAMES = 24.0f;	// 3D pressurized Liquid-Ichor bubble on Ground Zero before bursting.
inline constexpr float PLUME_START_FRAME = 2.0f;	// 3D crystal monolith cluster, liquid fountain & Sarajevo sky-beacon start.
inline constexpr float PLUME_TOTAL_FRAMES = 220.0f;	// Duration of the 3D Liquid-T sky-pillar & toxic aerosol cloud.
inline constexpr float CRATER_FRAMES = 260.0f;		// Bubbling Liquid-Ichor cauldron & radial crystal vein glow duration.
inline constexpr float TOTAL_EVENT_FRAMES = 260.0f;

inline constexpr int BLAST_STEPS = 24;				// Discrete simulation ticks (0..BLAST_STEPS) for radial catalyst sweep.

inline constexpr float MID_RING_RHO = 0.56f;
inline constexpr float OUTER_PAD_RHO = 1.04f;
inline constexpr float MAX_SAFE_LIFT_SHARE = 0.25f;


inline float Smooth01(float e0, float e1, float x)
{
	if (e1 <= e0) {
		return (x >= e1) ? 1.0f : 0.0f;
	}
	float const t = std::clamp((x - e0) / (e1 - e0), 0.0f, 1.0f);
	return t * t * (3.0f - 2.0f * t);
}


inline float Full_Radius_Px(int radius_cells)
{
	if (radius_cells <= 0) {
		return 0.0f;
	}
	return static_cast<float>(radius_cells) * CELL_LEPTONS * LEPTONS_TO_SCREEN_PX;
}


// Pre-detonation missile descent progress (0 high altitude .. 1 Ground Zero); -1 outside [-MISSILE_FRAMES, 0).
inline float Missile_Progress(float age_frames)
{
	if (age_frames < -MISSILE_FRAMES || age_frames >= 0.0f) {
		return -1.0f;
	}
	return std::clamp((age_frames + MISSILE_FRAMES) / MISSILE_FRAMES, 0.0f, 1.0f);
}


// Sub-critical implosive pinch radius share (0.30 shrinking to 0.07 over 0..IMPLOSION_FRAMES; 0 outside).
inline float Implosion_Pinch_Share(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= IMPLOSION_FRAMES) {
		return 0.0f;
	}
	float const u = age_frames / IMPLOSION_FRAMES;
	return 0.30f - 0.23f * Smooth01(0.0f, 1.0f, u);
}


// Exothermic emerald luminescence flash intensity (0..1); peaks right as the implosion pinch snaps into eruption.
inline float Emerald_Flash_Intensity(float age_frames, bool reduced_flashes)
{
	if (age_frames < 0.0f || age_frames >= FLASH_FRAMES) {
		return 0.0f;
	}
	if (reduced_flashes) {
		float const rise = Smooth01(0.0f, 3.2f, age_frames);
		float const fall = std::pow(1.0f - Smooth01(4.5f, FLASH_FRAMES, age_frames), 1.35f);
		return std::clamp(0.50f * rise * fall, 0.0f, 0.50f);
	}
	float const pre_glow = 0.32f * Smooth01(0.0f, 2.2f, age_frames);
	float const d = std::max(0.0f, age_frames - 3.2f) / 6.8f;
	float const burst = Smooth01(1.8f, 3.4f, age_frames) * std::exp(-std::pow(d, 1.65f));
	return std::clamp(pre_glow * (1.0f - Smooth01(2.5f, 5.0f, age_frames)) + burst, 0.0f, 1.0f);
}


// Share (0..1) of the full 11-cell effect-area radius reached by the supersonic neon-emerald exothermic shockwave.
// Monotonically expands to exact 1.000 at age = SHOCK_ARRIVAL_FRAMES.
inline float Shock_Radius_Share(float age_frames)
{
	if (age_frames <= 0.0f) {
		return 0.09f;
	}
	if (age_frames >= SHOCK_ARRIVAL_FRAMES) {
		return 1.0f;
	}
	float const t = std::clamp(age_frames / SHOCK_ARRIVAL_FRAMES, 0.0f, 1.0f);
	return 0.09f + 0.91f * (1.0f - std::pow(1.0f - t, 2.45f));
}


// Opacity envelope (0..1) of the full-AOE 3D emerald shock dome across 0..SHOCK_TOTAL_FRAMES.
inline float Shock_Dome_Envelope(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= SHOCK_TOTAL_FRAMES) {
		return 0.0f;
	}
	float const ignite = Smooth01(0.0f, 1.4f, age_frames);
	if (age_frames <= SHOCK_ARRIVAL_FRAMES) {
		float const u = age_frames / SHOCK_ARRIVAL_FRAMES;
		return ignite * (1.0f - 0.12f * u);
	}
	float const tail = (age_frames - SHOCK_ARRIVAL_FRAMES) / (SHOCK_TOTAL_FRAMES - SHOCK_ARRIVAL_FRAMES);
	float const surge = 0.12f * std::exp(-tail * 5.2f);
	float const decay = std::pow(std::max(0.0f, 1.0f - tail), 1.45f);
	return std::clamp((0.88f + surge) * decay, 0.0f, 1.0f);
}


// Secondary concentric inner catalyst resonance wave share (0..1.02 inside current shock dome).
inline float Catalyst_Ripple_Share(float age_frames)
{
	float const w = (age_frames - 3.5f) / (SHOCK_ARRIVAL_FRAMES * 0.92f);
	if (w <= 0.0f) {
		return 0.0f;
	}
	if (w >= 1.0f) {
		return 1.02f;
	}
	return 1.02f * (1.0f - std::pow(1.0f - w, 1.90f));
}


// Boundary-arrival surge (0..1) as the emerald shockfront slams into 100% of the effect area.
inline float Boundary_Resonance_Surge(float age_frames)
{
	if (age_frames <= 12.0f || age_frames >= SHOCK_TOTAL_FRAMES) {
		return 0.0f;
	}
	float const rise = Smooth01(12.0f, SHOCK_ARRIVAL_FRAMES, age_frames);
	float const fall = 1.0f - Smooth01(SHOCK_ARRIVAL_FRAMES + 1.5f, SHOCK_TOTAL_FRAMES, age_frames);
	return rise * fall;
}


// Share (0..0.43) of full_px occupied by the 3D boiling Ground Zero Liquid-Ichor plasma dome.
inline float Core_Dome_Radius_Share(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= CORE_DOME_FRAMES) {
		return 0.0f;
	}
	float const swell = Smooth01(0.5f, 11.0f, age_frames);
	float const burst = Smooth01(14.0f, CORE_DOME_FRAMES, age_frames);
	return (0.09f + 0.35f * swell) * (1.0f - 0.20f * burst);
}


inline float Core_Dome_Envelope(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= CORE_DOME_FRAMES) {
		return 0.0f;
	}
	return Smooth01(0.0f, 1.0f, age_frames) * (1.0f - Smooth01(11.0f, CORE_DOME_FRAMES, age_frames));
}


inline float Dome_Apex_Lift_Px(float radius_px, float u)
{
	if (radius_px <= 0.0f) {
		return 0.0f;
	}
	float const cu = std::clamp(u, 0.0f, 1.0f);
	float const share = std::min(MAX_SAFE_LIFT_SHARE, 0.24f - 0.045f * cu);
	return radius_px * share;
}


// Normalized age (0..1) of the 3D Sarajevo Emerald Sky-Pillar & Dual-Torus Aerosol Vortex Plume.
inline float Plume_Progress(float age_frames)
{
	float const rel = age_frames - PLUME_START_FRAME;
	if (rel < 0.0f || rel >= PLUME_TOTAL_FRAMES) {
		return -1.0f;
	}
	return std::clamp(rel / PLUME_TOTAL_FRAMES, 0.0f, 1.0f);
}


// Monotonically rising screen-pixel height of the 3D Liquid-T Sky-Pillar & Aerosol Vortex Plume.
inline float Plume_Height_Px(float full_px, float age_frames)
{
	if (full_px <= 0.0f) {
		return 0.0f;
	}
	float const p = std::clamp((age_frames - PLUME_START_FRAME) / PLUME_TOTAL_FRAMES, 0.0f, 1.0f);
	float const climb = 1.0f - std::pow(1.0f - p, 2.45f);
	return full_px * (0.36f + 0.76f * climb);
}


// Monotonically widening screen-pixel half-width of the 3D Liquid-T Vortex Plume canvas.
inline float Plume_Half_Width_Px(float full_px, float age_frames)
{
	if (full_px <= 0.0f) {
		return 0.0f;
	}
	float const p = std::clamp((age_frames - PLUME_START_FRAME) / PLUME_TOTAL_FRAMES, 0.0f, 1.0f);
	float const spread = 1.0f - std::pow(1.0f - p, 2.00f);
	return full_px * (0.25f + 0.29f * spread);
}


// Bioluminescent emerald plasma & sky-beacon intensity (0..1) inside the 3D column and dual vortex rings.
inline float Plume_Luminescence(float age_frames)
{
	float const p = Plume_Progress(age_frames);
	if (p < 0.0f) {
		return 0.0f;
	}
	return std::pow(1.0f - p, 1.12f);
}


inline float Plume_Envelope(float age_frames)
{
	float const p = Plume_Progress(age_frames);
	if (p < 0.0f) {
		return 0.0f;
	}
	return Smooth01(0.0f, 0.06f, p) * (1.0f - Smooth01(0.72f, 1.0f, p));
}


inline float Crater_Radius_Px(float full_px)
{
	return (full_px > 0.0f) ? (full_px * 0.90f) : 0.0f;
}


inline float Crater_Ichor_Glow(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= CRATER_FRAMES) {
		return 0.0f;
	}
	return std::pow(1.0f - age_frames / CRATER_FRAMES, 1.85f);
}


inline float Crater_Envelope(float age_frames)
{
	if (age_frames < 0.0f || age_frames >= CRATER_FRAMES) {
		return 0.0f;
	}
	return Smooth01(0.0f, 1.5f, age_frames) * (1.0f - Smooth01(CRATER_FRAMES * 0.75f, CRATER_FRAMES, age_frames));
}


inline float Blast_Band_Radius_Cells(int step, int radius_cells)
{
	if (radius_cells <= 0 || step < 0) {
		return 0.0f;
	}
	float const clamped_step = static_cast<float>(std::min(step, BLAST_STEPS));
	float const share = (step >= BLAST_STEPS)
		? 1.0f
		: Shock_Radius_Share(clamped_step * (SHOCK_ARRIVAL_FRAMES / static_cast<float>(BLAST_STEPS)));
	return static_cast<float>(radius_cells) * share;
}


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


inline int Blast_Damage_At_Ratio(float dist_ratio, int peak_damage)
{
	if (peak_damage <= 0 || dist_ratio > 1.0f) {
		return 0;
	}
	float const r = std::clamp(dist_ratio, 0.0f, 1.0f);
	float const curve = 0.16f + 0.84f * std::pow(1.0f - r, 1.50f);
	return std::max(1, static_cast<int>(std::lround(static_cast<float>(peak_damage) * curve)));
}


// Deterministic C&C 3 fallout Tiberium seeding rule: plants Riparius crystals in the inner/mid blast zone (dist_ratio <= 0.66).
inline bool Should_Seed_Fallout_Crystal(float dist_ratio, uint32_t cell_hash, int & out_stage)
{
	out_stage = 0;
	if (dist_ratio < 0.06f || dist_ratio > 0.66f) {
		return false;
	}
	// Denser crystal ring near Ground Zero rim (0.14..0.38), tapering outward to scattered crystals at 0.66.
	float const density = 0.44f * (1.0f - Smooth01(0.28f, 0.66f, dist_ratio));
	float const u = static_cast<float>(cell_hash & 0xFFFFu) / 65535.0f;
	if (u >= density) {
		return false;
	}
	out_stage = 1 + static_cast<int>((cell_hash >> 16) % 4u);
	return true;
}


// Compact tactical rupture profile borrowed lightly from the Liquid Tiberium blast for loaded Harvesters and Silos.
struct StorageRupturePlan
{
	bool Active = false;
	bool HasBlue = false;
	bool IsSilo = false;
	float FillRatio = 0.0f;			// 0..1 of capacity filled at destruction.
	float BlueShare = 0.0f;			// 0..1 fraction of stored bails that are Blue Tiberium.
	float BlueVisualMix = 0.0f;		// 0 (emerald Riparius) .. 1 (electric sapphire/cyan Cruentus).
	float DomeRadiusCells = 0.0f;	// Tactical shock dome radius in cells (~1.3 .. 3.1 cells).
	float DomeRadiusPx = 0.0f;		// Tactical shock dome radius in screen pixels (~45 .. 105 px).
	float VentHeightPx = 0.0f;		// Compact 3D crystal/liquid blowout vent height in screen pixels.
	float VentHalfWidthPx = 0.0f;	// Compact 3D blowout canvas half-width in screen pixels.
	float ShockArrivalFrames = 10.0f;
	float ShockTotalFrames = 20.0f;
	float VentTotalFrames = 36.0f;
	float StainFrames = 70.0f;
	int LiquidJetCount = 0;			// Compact parabolic GPU_CFX_CHEM_SPRAY slurry jets (4..9).
	int CrystalShardCount = 0;		// Ballistic GPU_CFX_SHARD crystal prisms (5..14).
};


inline StorageRupturePlan Evaluate_Storage_Rupture(
	int total_amount,
	int blue_amount,
	int capacity,
	bool is_silo,
	bool is_refinery = false)
{
	StorageRupturePlan p;
	if (total_amount <= 0) {
		return p;
	}
	p.Active = true;
	p.IsSilo = is_silo;
	int const safe_blue = std::clamp(blue_amount, 0, total_amount);
	int const eff_cap = std::max({ 1, capacity, total_amount });
	p.FillRatio = std::clamp(static_cast<float>(total_amount) / static_cast<float>(eff_cap), 0.14f, 1.0f);
	p.BlueShare = std::clamp(static_cast<float>(safe_blue) / static_cast<float>(total_amount), 0.0f, 1.0f);
	p.HasBlue = (safe_blue > 0);
	p.BlueVisualMix = p.HasBlue ? std::clamp(0.35f + 0.65f * std::sqrt(p.BlueShare), 0.0f, 1.0f) : 0.0f;

	if (!is_silo) {
		// Loaded Harvester rupture: Blue load reaches up to ~3.0 cells (matching MAX_HARV_BLAST_LEPTONS); Green stays ~1.35..2.0 cells.
		p.DomeRadiusCells = p.HasBlue
			? (1.72f + 1.28f * p.FillRatio * (0.55f + 0.45f * p.BlueShare))
			: (1.26f + 0.74f * p.FillRatio);
	} else if (!is_refinery) {
		// Dedicated Tiberium Silo (GASILO / NASILO) vat blowout (~1.5 .. 2.85 cells).
		p.DomeRadiusCells = (p.HasBlue ? 1.68f : 1.38f) + (p.HasBlue ? 1.16f : 0.86f) * p.FillRatio;
	} else {
		// Refinery destroyed with bails sitting in its storage vats (~1.7 .. 3.1 cells).
		p.DomeRadiusCells = (p.HasBlue ? 1.90f : 1.56f) + (p.HasBlue ? 1.18f : 0.88f) * p.FillRatio;
	}

	p.DomeRadiusPx = p.DomeRadiusCells * CELL_LEPTONS * LEPTONS_TO_SCREEN_PX;
	// Silos vent slightly taller vertically from their storage cylinder; Harvesters burst wider and lower from their dump tank.
	p.VentHeightPx = p.DomeRadiusPx * ((is_silo ? 0.98f : 0.78f) + 0.24f * p.BlueVisualMix);
	p.VentHalfWidthPx = p.DomeRadiusPx * (is_silo ? 0.74f : 0.80f);

	p.ShockArrivalFrames = p.HasBlue ? 9.5f : 11.5f;
	p.ShockTotalFrames = p.HasBlue ? 21.0f : 18.0f;
	p.VentTotalFrames = (is_silo ? 38.0f : 32.0f) + 8.0f * p.FillRatio;
	p.StainFrames = 60.0f + 26.0f * p.FillRatio;

	p.LiquidJetCount = std::clamp(
		static_cast<int>(std::lround((p.HasBlue ? 5.0f : 4.0f) + (is_silo ? 4.0f : 3.5f) * p.FillRatio)),
		4, 9);
	p.CrystalShardCount = std::clamp(
		static_cast<int>(std::lround((p.HasBlue ? 7.0f : 5.0f) + 7.0f * p.FillRatio)),
		5, 14);
	return p;
}


inline float Rupture_Shock_Share(float age_frames, float arrival_frames)
{
	if (age_frames <= 0.0f || arrival_frames <= 0.0f) {
		return 0.14f;
	}
	if (age_frames >= arrival_frames) {
		return 1.0f;
	}
	float const t = std::clamp(age_frames / arrival_frames, 0.0f, 1.0f);
	return 0.14f + 0.86f * (1.0f - std::pow(1.0f - t, 2.35f));
}

} // namespace LiqTibFxMath

#endif
