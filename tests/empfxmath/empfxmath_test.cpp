/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "empfxmath.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace
{

int _Failures = 0;

void Check(bool ok, char const * msg)
{
	if (!ok) {
		std::fprintf(stderr, "FAIL: %s\n", msg);
		++_Failures;
	}
}

bool Near(float a, float b, float eps = 1e-4f)
{
	return std::fabs(a - b) <= eps;
}

} // namespace

int main()
{
	using namespace EmpFxMath;

	Check(Full_Radius_Px(0) == 0.0f && Full_Radius_Px(-3) == 0.0f, "non-positive cell radii map to zero pixels");
	Check(Near(Full_Radius_Px(11), 11.0f * 33.94f, 1e-2f), "11-cell cannon pulse matches exact 11 * 33.94 px radius");
	Check(Near(Full_Radius_Px(6), 6.0f * 33.94f, 1e-2f), "6-cell mobile EMP pulse matches exact 6 * 33.94 px radius");
	Check(Near(Full_Radius_Px(2), 2.0f * 33.94f, 1e-2f), "2-cell limpet EMP pulse matches exact 2 * 33.94 px radius");

	// Outer ball front must expand monotonically and reach exact 1.000 of the effect area by ARRIVAL_U.
	float prev_r = Ball_Radius_Share(0.0f);
	Check(prev_r > 0.10f && prev_r < 0.25f, "burst starts from a compact core ball");
	for (int k = 1; k <= 100; ++k) {
		float const u = static_cast<float>(k) / 100.0f;
		float const r = Ball_Radius_Share(u);
		Check(r >= prev_r - 1e-6f, "ball expansion is monotonic");
		prev_r = r;
	}
	Check(Near(Ball_Radius_Share(ARRIVAL_U), 1.0f, 1e-5f), "ball reaches 100% of effect-area radius at arrival");
	Check(Near(Ball_Radius_Share(0.85f), 1.0f, 1e-5f), "ball holds full effect-area boundary during boundary crackle");

	// Dome envelope must stay intense (>= 0.85) upon reaching the outer boundary, then decay cleanly to 0 at u >= 1.
	Check(Dome_Envelope(ARRIVAL_U) >= 0.85f, "electrical dome remains intense when reaching the end of the effect area");
	Check(Dome_Envelope(1.0f) == 0.0f && Dome_Envelope(1.5f) == 0.0f && Dome_Envelope(-0.1f) == 0.0f,
		"dome envelope vanishes outside [0, 1) so loaded saves mid-stun do not replay the burst");

	// North-limb screen Y monotonicity: center -> mid_rho -> 1.0 must never fold over on flat ground.
	float const mid_zn = std::sqrt(1.0f - MID_RING_RHO * MID_RING_RHO);
	for (int cells : { 2, 6, 11, 20 }) {
		float const r_px = Full_Radius_Px(cells);
		for (int k = 0; k <= 20; ++k) {
			float const u = static_cast<float>(k) / 20.0f;
			float const lift = Dome_Apex_Lift_Px(r_px, u);
			float const y_center = -lift;
			float const y_mid_north = -0.5f * r_px * MID_RING_RHO - lift * mid_zn;
			float const y_rim_north = -0.5f * r_px;
			Check(y_center > y_mid_north && y_mid_north > y_rim_north, "north dome limb never folds over the ground rim");

			float const y_mid_south = 0.5f * r_px * MID_RING_RHO - lift * mid_zn;
			float const y_rim_south = 0.5f * r_px;
			Check(y_center < y_mid_south && y_mid_south < y_rim_south, "south dome limb is strictly monotonic");
		}
	}

	// Dynamic illumination reaches the pulse's full boundary at arrival.
	Check(Center_Light_Reach_Cells(11, ARRIVAL_U) >= 11.0f, "center flash light covers full 11-cell cannon effect area");
	Check(Wavefront_Light_Radius_Cells(11, ARRIVAL_U) > 9.5f && Wavefront_Light_Radius_Cells(11, ARRIVAL_U) <= 11.0f,
		"wavefront arc lights reach the outer 11-cell perimeter");

	if (_Failures != 0) {
		std::fprintf(stderr, "%d EmpFxMath test failure(s)\n", _Failures);
		return EXIT_FAILURE;
	}
	std::puts("EmpFxMathTest: PASS");
	return EXIT_SUCCESS;
}
