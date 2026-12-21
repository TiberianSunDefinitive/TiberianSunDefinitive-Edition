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

namespace TibOverlay {

struct Layout
{
	int BaseOverlay;
	int Variety;
	int RampVariety;
	int FrameCount;
};

// Validates a Tiberium overlay run against OverlayTypes.Count().
// Returns BaseOverlay == -1 when the starting overlay index is out of range.
constexpr Layout Validate_Range(int base_overlay, int variety, int ramp_variety, int frame_count, int overlay_count)
{
	if (base_overlay < 0 || base_overlay >= overlay_count) {
		return(Layout{-1, 0, 0, 0});
	}
	int const avail = overlay_count - base_overlay;
	int const raw_variety = (variety <= 0) ? 12 : variety;
	int const valid_variety = std::clamp(raw_variety, 1, avail);
	int const valid_ramp = (ramp_variety >= 8 && base_overlay + valid_variety + 8 <= overlay_count) ? 8 : 0;
	int const valid_frames = (frame_count <= 0) ? 12 : frame_count;
	return(Layout{base_overlay, valid_variety, valid_ramp, valid_frames});
}

constexpr int Safe_Mod(int hash_val, int mod)
{
	if (mod <= 0) {
		return(0);
	}
	int const rem = hash_val % mod;
	return(rem < 0 ? rem + mod : rem);
}

// Computes a bounds-checked flat Tiberium overlay index, or -1 if invalid.
constexpr int Flat_Overlay_Index(int base_overlay, int variety, int hash_val, int overlay_count)
{
	if (base_overlay < 0 || base_overlay >= overlay_count || variety <= 0) {
		return(-1);
	}
	int const offset = Safe_Mod(hash_val, variety);
	int const idx = base_overlay + offset;
	return((idx >= 0 && idx < overlay_count) ? idx : -1);
}

// Computes a bounds-checked sloped Tiberium overlay index (ramp in 1..4), or -1 if invalid.
constexpr int Slope_Overlay_Index(int base_overlay, int variety, int ramp_variety, int ramp, int hash_val, int overlay_count)
{
	if (base_overlay < 0 || base_overlay >= overlay_count || variety <= 0 || ramp_variety < 8 || ramp < 1 || ramp > 4) {
		return(-1);
	}
	int const per_ramp = ramp_variety / 4;
	if (per_ramp <= 0) {
		return(-1);
	}
	int const idx = base_overlay + variety + per_ramp * (ramp - 1) + Safe_Mod(hash_val, per_ramp);
	return((idx >= 0 && idx < overlay_count) ? idx : -1);
}

}
