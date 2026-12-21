/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "tiboverlay.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	// Out-of-range base overlay returns invalid layout.
	auto bad_neg = TibOverlay::Validate_Range(-1, 12, 8, 12, 100);
	Check(bad_neg.BaseOverlay == -1 && bad_neg.Variety == 0 && bad_neg.RampVariety == 0 && bad_neg.FrameCount == 0, "negative base overlay yields invalid layout");
	auto bad_hi = TibOverlay::Validate_Range(100, 12, 8, 12, 100);
	Check(bad_hi.BaseOverlay == -1, "base overlay equal to overlay_count yields invalid layout");
	auto bad_empty = TibOverlay::Validate_Range(0, 12, 8, 12, 0);
	Check(bad_empty.BaseOverlay == -1, "empty overlay table yields invalid layout");

	// Valid full layout with flat + 8 slope overlays.
	auto ok = TibOverlay::Validate_Range(10, 12, 8, 12, 40);
	Check(ok.BaseOverlay == 10 && ok.Variety == 12 && ok.RampVariety == 8 && ok.FrameCount == 12, "valid flat plus slope layout preserved");

	// Default variety/frame count when <= 0.
	auto defs = TibOverlay::Validate_Range(5, 0, 0, 0, 50);
	Check(defs.Variety == 12 && defs.RampVariety == 0 && defs.FrameCount == 12, "non-positive variety and frame count default to 12");

	// Variety clamped to remaining overlay slots, disabling slopes when insufficient room remains.
	auto clamped = TibOverlay::Validate_Range(95, 12, 8, 12, 100);
	Check(clamped.Variety == 5 && clamped.RampVariety == 0, "variety clamps to available overlays and disables slopes");

	auto no_slope_room = TibOverlay::Validate_Range(81, 12, 8, 12, 100);
	Check(no_slope_room.Variety == 12 && no_slope_room.RampVariety == 0, "slopes disabled when fewer than 8 slots follow flat run");

	auto exact_slope_room = TibOverlay::Validate_Range(80, 12, 8, 12, 100);
	Check(exact_slope_room.Variety == 12 && exact_slope_room.RampVariety == 8, "slopes enabled when exact 8 slots follow flat run");

	// Partial ramp_variety (< 8) disabled.
	auto short_ramp = TibOverlay::Validate_Range(10, 12, 4, 12, 100);
	Check(short_ramp.RampVariety == 0, "ramp variety below 8 disables slopes");

	// Flat index with positive, zero, and negative hashes plus bounds checks.
	Check(TibOverlay::Flat_Overlay_Index(10, 12, 0, 30) == 10, "flat index hash 0 picks base overlay");
	Check(TibOverlay::Flat_Overlay_Index(10, 12, 13, 30) == 11, "flat index wraps positive hash");
	Check(TibOverlay::Flat_Overlay_Index(10, 12, -1, 30) == 21, "flat index wraps negative hash cleanly");
	Check(TibOverlay::Flat_Overlay_Index(25, 10, 6, 30) == -1, "flat index rejects overflow past overlay_count");
	Check(TibOverlay::Flat_Overlay_Index(-1, 12, 1, 30) == -1, "flat index rejects negative base");
	Check(TibOverlay::Flat_Overlay_Index(10, 0, 1, 30) == -1, "flat index rejects zero variety");

	// Slope index across all 4 ramp directions and invalid inputs.
	Check(TibOverlay::Slope_Overlay_Index(10, 12, 8, 1, 0, 30) == 22, "ramp 1 even hash picks slot 22");
	Check(TibOverlay::Slope_Overlay_Index(10, 12, 8, 1, -1, 30) == 23, "ramp 1 negative hash wraps to slot 23");
	Check(TibOverlay::Slope_Overlay_Index(10, 12, 8, 4, 1, 30) == 29, "ramp 4 odd hash picks last slope slot 29");
	Check(TibOverlay::Slope_Overlay_Index(10, 12, 8, 4, 1, 29) == -1, "slope index rejects out-of-bounds slot");
	Check(TibOverlay::Slope_Overlay_Index(10, 12, 8, 0, 0, 30) == -1, "slope index rejects ramp 0");
	Check(TibOverlay::Slope_Overlay_Index(10, 12, 8, 5, 0, 30) == -1, "slope index rejects ramp 5");
	Check(TibOverlay::Slope_Overlay_Index(10, 12, 7, 1, 0, 30) == -1, "slope index rejects ramp_variety < 8");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
