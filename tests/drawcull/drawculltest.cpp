/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Coarse screen-space frustum culling invariants (drawcull.h).

#include "drawcull.h"

#include <cstdio>

using namespace DrawCull;

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	int const W = 1920;
	int const H = 1080;

	// 1. Tall spires & multi-cell buildings overlapping any edge of the viewport.
	{
		// Tall spire whose origin/footprint is below the bottom edge, but render rect reaches into view.
		Check(Overlaps_View(Building_Box(400, 1070, 140, 260), W, H),
			"multi-cell building straddling bottom edge is kept");
		// Building whose render rect is 60px off-screen left, still within BUILDING_MARGIN_PX for brackets/bars.
		Check(Overlaps_View(Building_Box(-200, 300, 140, 120), W, H),
			"building whose UI/turret margin reaches left edge is kept");
		// Building clearly outside all margins on all 4 sides.
		Check(!Overlaps_View(Building_Box(-400, 300, 120, 120), W, H),
			"building clearly off-screen left is rejected");
		Check(!Overlaps_View(Building_Box(2100, 300, 120, 120), W, H),
			"building clearly off-screen right is rejected");
		Check(!Overlaps_View(Building_Box(400, -400, 120, 160), W, H),
			"tall building clearly above top edge is rejected");
		Check(!Overlaps_View(Building_Box(400, 1300, 120, 160), W, H),
			"building clearly below bottom edge is rejected");
	}

	// 2. High-altitude aircraft whose ground shadow at Z = 0 intersects the viewport.
	{
		// Aircraft lifted 260px above ground, located at py = -220 (above top edge); shadow at Z=0 is at +40.
		Check(Overlaps_View(Mobile_Box(500, -220, MOBILE_AIRCRAFT, 260, false, false, LERP_PAD_PX), W, H),
			"high-altitude aircraft above top edge with ground shadow in view is kept");
		// Same aircraft with mirror off and altitude 0 at py = -220: body and shadow are above top edge.
		Check(!Overlaps_View(Mobile_Box(500, -220, MOBILE_AIRCRAFT, 0, false, false, LERP_PAD_PX), W, H),
			"ground-level aircraft well above top edge without mirror is rejected");
		// Aircraft at py = -500 with 260px altitude: even shadow at -240 is well above top edge.
		Check(!Overlaps_View(Mobile_Box(500, -500, MOBILE_AIRCRAFT, 260, false, false, LERP_PAD_PX), W, H),
			"high-altitude aircraft whose ground shadow is also above top edge is rejected");
	}

	// 3. Water mirror reflections: units just above top edge reflecting into water below.
	{
		// Unit at py = -180 with mirror_possible = true (reflection reaches down to -180 + 160 + 64 = +44 >= 0).
		Check(Overlaps_View(Mobile_Box(600, -180, MOBILE_UNIT, 0, true, false, LERP_PAD_PX), W, H),
			"unit above top edge whose mirror reflection reaches viewport is kept");
		// Unit at py = -180 with mirror_possible = false: ground bottom = 96 + 64 = 160 -> -180 + 160 = -20 < 0.
		Check(!Overlaps_View(Mobile_Box(600, -180, MOBILE_UNIT, 0, false, false, LERP_PAD_PX), W, H),
			"unit at py=-180 without mirror reflection is rejected");
		// Unit at py = -300 even with mirror_possible = true (reflection ends at -300 + 160 + 64 = -76 < 0).
		Check(!Overlaps_View(Mobile_Box(600, -300, MOBILE_UNIT, 0, true, false, LERP_PAD_PX), W, H),
			"unit far above top edge whose mirror reflection also misses viewport is rejected");
		// Flying aircraft above top edge with mirror_possible = true: 2*agl + 160.
		Check(Overlaps_View(Mobile_Box(600, -350, MOBILE_AIRCRAFT, 100, true, false, LERP_PAD_PX), W, H),
			"flying aircraft above top edge whose mirrored reflection reaches view is kept");
	}

	// 4. Dynamic light casters and edge-touching infantry/units.
	{
		// Infantry on bridge without lights keeps projected shadow tip up to 96 px right; clearly off-left is rejected.
		Check(Overlaps_View(Mobile_Box(-90, 400, MOBILE_INFANTRY, 0, false, false, 0), W, H),
			"infantry on bridge whose projected shadow reaches left edge without lights is kept");
		Check(!Overlaps_View(Mobile_Box(-170, 400, MOBILE_INFANTRY, 0, false, false, LERP_PAD_PX), W, H),
			"infantry clearly outside left edge without lights is rejected");
		Check(Overlaps_View(Mobile_Box(-170, 400, MOBILE_INFANTRY, 0, false, true, LERP_PAD_PX), W, H),
			"infantry whose cast shadow reaches left edge with lights active is kept");
		// Infantry touching right edge.
		Check(Overlaps_View(Mobile_Box(W + 50, 400, MOBILE_INFANTRY, 0, false, false, LERP_PAD_PX), W, H),
			"infantry overlapping right edge is kept");
		// Clearly off-screen on all margins.
		Check(!Overlaps_View(Mobile_Box(-400, 400, MOBILE_UNIT, 0, true, true, LERP_PAD_PX), W, H),
			"unit clearly off-screen left even with mirror and lights is rejected");
		Check(!Overlaps_View(Mobile_Box(W + 400, 400, MOBILE_UNIT, 0, true, true, LERP_PAD_PX), W, H),
			"unit clearly off-screen right even with mirror and lights is rejected");
		Check(!Overlaps_View(Mobile_Box(400, H + 400, MOBILE_UNIT, 0, true, true, LERP_PAD_PX), W, H),
			"unit clearly off-screen bottom is rejected");
	}

	// 5. Multi-tick RenderInterp::Behind() lag padding and subterranean plateau projection.
	{
		Check(Lerp_Pad_For_Lag(0.0) == 0 && Lerp_Pad_For_Lag(1.0) == LERP_PAD_PX && Lerp_Pad_For_Lag(4.5) == 5 * LERP_PAD_PX,
			"dynamic interpolation lag pad scales cleanly up to 5-tick Behind() bound");
		int const lag5 = Lerp_Pad_For_Lag(4.5); // 320 px (>= 272 px max 5-tick offset)
		// Fast unit at p.X = -196 with 4.5 ticks lag (body draws on-screen around x=+20) must be kept.
		Check(Overlaps_View(Mobile_Box(-196, 400, MOBILE_UNIT, 0, false, false, lag5), W, H),
			"fast multi-tick lagged unit near left edge is kept under dynamic lag pad");
		// Fast aircraft/bullet at p.X = -380 with 4.5 ticks lag still inside Edge_Zone_Box + lag5.
		Check(Overlaps_View(Edge_Zone_Box(-380, 400, lag5), W, H),
			"fast multi-tick lagged object stays inside Edge_Zone_Box + lag pad");
		// Subterranean unit (agl_px = -190 under a level-13 plateau) below bottom edge at py = H + 150.
		Check(Overlaps_View(Mobile_Box(500, H + 150, MOBILE_UNIT, -190, false, false, 0), W, H),
			"subterranean unit under elevated plateau near bottom edge is kept for ground mark");
		Check(!Overlaps_View(Mobile_Box(500, H + 150, MOBILE_UNIT, 0, false, false, 0), W, H),
			"surface unit at py = H + 150 with zero lag is rejected");
	}

	// 6. Edge-zone box for anims/particles/projectiles.
	{
		Check(Overlaps_View(Edge_Zone_Box(-EDGE_ZONE_W, 200, 0), W, H),
			"edge-zone box touching left boundary is kept");
		Check(!Overlaps_View(Edge_Zone_Box(-EDGE_ZONE_W - LERP_PAD_PX - 1, 200, LERP_PAD_PX), W, H),
			"object outside edge-zone + lerp pad is rejected");
	}

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
