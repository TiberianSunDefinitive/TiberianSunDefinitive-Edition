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

/*
 * Modern HD Tiberium poison gas lifecycle and time-of-day weights (G2 + G1 + G3 + G4).
 * Pure render-only math: no simulation state, no random draws, safe for unit tests.
 */
namespace GasLook {

struct Weights
{
	float FloorAlpha = 0.0f;	// Ground-hugging miasma skirt opacity scale (0..1).
	float CoreAlpha = 0.0f;		// Dark absorbing Viridian core opacity scale (0..1).
	float Erosion = 0.0f;		// Downwind noise erosion during dissipation (0..1).
	float Shimmer = 0.0f;		// Refractive heat-haze strength scale (0..1).
	float MoteShare = 0.0f;		// Sparse aerosol mote count/opacity scale (0..1).
	float Darkness = 0.0f;		// Night/dusk factor driving emerald ground-seam glow (0..1).
	float FloorScale = 1.0f;	// Spread multiplier on the floor miasma ellipse.
};

inline Weights Evaluate(
	bool first_stage,
	bool last_stage,
	bool active_damage,
	bool weak_gas,
	float growth,
	float left,
	float night_luma)
{
	growth = std::clamp(growth, 0.0f, 1.0f);
	left = std::clamp(left, 0.0f, 1.0f);
	auto smooth01 = [](float x) {
		float const t = std::clamp(x, 0.0f, 1.0f);
		return t * t * (3.0f - 2.0f * t);
	};

	Weights w;
	if (first_stage) {
		// Formation (GasCloudM*): C1 Hermite rise matching active stage values at growth == 1.
		float const g = smooth01(growth);
		float const gc = smooth01(growth / 0.18f);
		w.CoreAlpha = 0.88f * gc;
		w.FloorScale = 0.62f + 0.38f * g;
		w.FloorAlpha = g;
		w.Shimmer = g;
		w.MoteShare = g;
		w.Erosion = 0.0f;
	} else if (!last_stage) {
		// Active cloud (GasCloud1/2): full floor skirt, brooding core, refractive haze and motes.
		w.FloorAlpha = 1.0f;
		w.FloorScale = 1.0f;
		w.CoreAlpha = 0.88f;
		w.Shimmer = 1.0f;
		w.MoteShare = 1.0f;
		w.Erosion = 0.0f;
	} else {
		// Dissipation (GasCloudD*): starts at exact active values (left == 1) and fades smoothly to 0.
		float const fl = smooth01(left / 0.55f);
		float const core = smooth01((left - 0.35f) / 0.65f);
		float const er = smooth01(1.0f - left);
		w.CoreAlpha = 0.88f * core;
		w.FloorAlpha = fl;
		w.Erosion = er;
		w.FloorScale = 1.0f + 0.08f * er;
		w.Shimmer = smooth01(left);
		w.MoteShare = smooth01(left / 0.60f);
	}

	if (weak_gas) {
		w.FloorAlpha *= 0.72f;
		w.CoreAlpha *= 0.40f;
		w.Shimmer *= 0.45f;
		w.MoteShare *= 0.40f;
	}

	if (active_damage && !last_stage) {
		w.FloorAlpha = std::max(w.FloorAlpha, 0.45f);
		w.Erosion = std::min(w.Erosion, 0.30f);
	} else if (active_damage && last_stage) {
		float const boost = smooth01(left / 0.25f);
		w.FloorAlpha = std::max(w.FloorAlpha, 0.45f * boost);
		w.Erosion = std::min(w.Erosion, 0.30f + 0.70f * (1.0f - boost));
	}

	w.Darkness = std::clamp((1.0f - night_luma) / 0.55f, 0.0f, 1.0f);
	return w;
}

} // namespace GasLook
