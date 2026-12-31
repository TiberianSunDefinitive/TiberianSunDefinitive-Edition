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

	// The disc grows from frame to frame, never shrinks, and ends at the edge of the effect area.
	for (int cells : { 2, 6, 11, 20 }) {
		float const full = Full_Radius_Px(cells);
		float before = 0.0f;
		for (float f = DISC_FROM; f < DISC_END; f += 0.1f) {
			float const r = Disc_Radius_Px(f, full);
			Check(r >= before - 1e-3f && r <= full + 1e-2f, "the disc grows and stays inside the effect area");
			before = r;
		}
		Check(Near(before, full, 1e-2f), "the disc ends at the edge of the effect area");
		Check(Near(Ring_Radius_Px(RING_FRAMES, full), full, 1e-2f), "the ring ends at the edge of the effect area");
	}
	Check(Near(Disc_Radius_Px(12.5f, DISC_FULL_PX), 76.5f, 1e-3f), "a pulse of the size of 1999 keeps its frames' sizes");
	Check(Near(Disc_Radius_Px(8.0f, Full_Radius_Px(11)), Disc_Radius_1999_Px(8.0f), 1e-3f), "a large disc starts at the old size inside the flash");

	// The flash is there from the first moment, largest at frame 5, and gone when the animation of 1999 has dropped it.
	Check(Flash_Strength(0.0f, false) == 1.0f && Flash_Strength(0.0f, true) == 1.0f, "the flash starts at full strength");
	Check(Near(Flash_Radius_Px(5.5f, false), 75.0f, 1e-3f) && Near(Flash_Radius_Px(2.5f, true), 49.0f, 1e-3f), "the flash reaches its old size");
	Check(Flash_Strength(9.5f, false) == 0.0f && Flash_Strength(3.5f, true) == 0.0f && Flash_Strength(-0.1f, false) == 0.0f,
		"the flash is over in time");
	Check(Flash_Light(0.0f, false) > 0.2f && Near(Flash_Light(5.5f, false), 1.0f, 1e-3f) && Flash_Light(9.5f, false) == 0.0f, "its light follows it");

	// Both disc animations end together with their last frame, and no light is left then.
	Check(DISC_END < VIOLET_FRAMES && DISC_END < CYAN_FRAMES + CYAN_LEAD, "the disc is over before its animation");
	Check(Disc_Light(DISC_END) == 0.0f && Disc_Light(DISC_FROM) == 0.0f && Ring_Light(RING_FRAMES) == 0.0f, "no light is left behind");

	if (_Failures != 0) {
		std::fprintf(stderr, "%d EmpFxMath test failure(s)\n", _Failures);
		return EXIT_FAILURE;
	}
	std::puts("EmpFxMathTest: PASS");
	return EXIT_SUCCESS;
}
