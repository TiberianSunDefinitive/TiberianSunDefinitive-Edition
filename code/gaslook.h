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

	Weights w;
	if (first_stage) {
		// Formation (GasCloudM*): dense erupting core while the floor miasma spreads outward.
		w.CoreAlpha = 0.25f + 0.75f * std::clamp(growth / 0.18f, 0.0f, 1.0f);
		w.FloorScale = 0.62f + 0.38f * growth;
		w.FloorAlpha = 0.20f + 0.68f * growth;
		w.Shimmer = 0.45f * growth;
		w.MoteShare = 0.35f * growth;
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
		// Dissipation (GasCloudD*): core collapses first while floor miasma lingers and shears downwind.
		w.CoreAlpha = 0.85f * std::clamp((left - 0.35f) / 0.65f, 0.0f, 1.0f);
		w.FloorAlpha = std::clamp(left / 0.42f, 0.0f, 1.0f);
		w.Erosion = std::clamp(1.0f - left / 0.72f, 0.0f, 1.0f);
		w.FloorScale = 1.0f + 0.08f * w.Erosion;
		w.Shimmer = left;
		w.MoteShare = 0.75f * std::clamp(left / 0.35f, 0.0f, 1.0f);
	}

	if (weak_gas) {
		w.FloorAlpha *= 0.72f;
		w.CoreAlpha *= 0.40f;
		w.Shimmer *= 0.45f;
		w.MoteShare *= 0.40f;
	}

	if (active_damage) {
		w.FloorAlpha = std::max(w.FloorAlpha, 0.45f);
		w.Erosion = std::min(w.Erosion, 0.30f);
	}

	w.Darkness = std::clamp((1.0f - night_luma) / 0.55f, 0.0f, 1.0f);
	return w;
}

} // namespace GasLook
