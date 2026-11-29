/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The rounding of the cell tint that objects are drawn with.

#include "objecttint.h"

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


bool Tint_Is(int red, int green, int blue, int want_red, int want_green, int want_blue)
{
	return(Object_Tint_Quantize(red) == want_red &&
		Object_Tint_Quantize(green) == want_green &&
		Object_Tint_Quantize(blue) == want_blue);
}

}


int main()
{
	// Power Plants A and C of GDI mission 1 at night under the map's blue lamp (m22-cyan-power.md).
	Check(Tint_Is(595, 656, 1000, 600, 650, 1000), "plant A 595/656/1000 is drawn 600/650/1000");
	Check(Tint_Is(685, 758, 1000, 700, 750, 1000), "plant C 685/758/1000 is drawn 700/750/1000");

	bool within = true;
	bool rising = true;
	bool stable = true;
	int previous = Object_Tint_Quantize(0);
	for (int value = 0; value <= 2000; value++) {
		int const q = Object_Tint_Quantize(value);
		int const diff = q - value;
		if (diff > OBJECT_TINT_STEP / 2 || diff < -OBJECT_TINT_STEP / 2) {
			within = false;
		}
		if (q < previous) {
			rising = false;
		}
		if (Object_Tint_Quantize(q) != q) {
			stable = false;
		}
		previous = q;
	}
	Check(within, "every value 0 .. 2000 is rounded by at most 25");
	Check(rising, "the rounded value never falls as the input rises");
	Check(stable, "rounding a rounded value changes nothing");

	Check(Object_Tint_Quantize(-1) == 0 && Object_Tint_Quantize(-5000) == 0, "values below 0 give 0");
	Check(Object_Tint_Quantize(2001) == 2000 && Object_Tint_Quantize(9000) == 2000, "values above 2000 give 2000");
	Check(Object_Tint_Quantize(1000) == 1000, "the neutral tint 1000 is kept, so the scheme's own converter is used");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
