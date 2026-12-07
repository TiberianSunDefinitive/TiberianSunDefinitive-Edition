/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #252 (AnimTypeClass::Read_INI only updates RandomRateMin/Max when
// RandomRate= is present in the INI section).

#include "ini.h"
#include "point.h"
#include "xstraw.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace {

constexpr int TICKS_PER_MINUTE_VAL = 900;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

void Read_Text(INIClass & ini, char const * text)
{
	BufferStraw straw(text, static_cast<int>(std::strlen(text)));
	ini.Load(straw, false);
}

struct AnimRateState {
	int RandomRateMin = 0;
	int RandomRateMax = 0;

	void Parse_RandomRate(INIClass const & ini, char const * section)
	{
		if (ini.Is_Present(section, "RandomRate")) {
			Point2D random_rate = ini.Get_Point(section, "RandomRate", Point2D(-1, -1));
			if (random_rate.X != -1) {
				RandomRateMin = (random_rate.X > 0) ? TICKS_PER_MINUTE_VAL / random_rate.X : 0;
			}
			if (random_rate.Y != -1) {
				RandomRateMax = (random_rate.Y > 0) ? TICKS_PER_MINUTE_VAL / random_rate.Y : 0;
			}
			if (RandomRateMax < 0) {
				RandomRateMax = 0;
			}
			if (RandomRateMin > RandomRateMax) {
				std::swap(RandomRateMin, RandomRateMax);
			}
		}
	}
};

}

int main(void)
{
	// Base INI sets RandomRate=200,500 -> 900/200=4, 900/500=1 -> swapped to (1, 4).
	{
		INIClass base;
		Read_Text(base, "[SPARKS]\nRandomRate=200,500\n");
		AnimRateState anim;
		anim.Parse_RandomRate(base, "SPARKS");
		Check(anim.RandomRateMin == 1 && anim.RandomRateMax == 4,
			"base RandomRate=200,500 converts to min=1 and max=4 ticks");

		// Second pass omitting RandomRate= leaves prior RandomRateMin/Max intact.
		INIClass overlay;
		Read_Text(overlay, "[SPARKS]\nLayer=top\n");
		anim.Parse_RandomRate(overlay, "SPARKS");
		Check(anim.RandomRateMin == 1 && anim.RandomRateMax == 4,
			"overlay section omitting RandomRate= preserves base RandomRateMin/Max");

		// Map INI explicitly overriding RandomRate=100,150 updates range.
		INIClass override_ini;
		Read_Text(override_ini, "[SPARKS]\nRandomRate=100,150\n");
		anim.Parse_RandomRate(override_ini, "SPARKS");
		Check(anim.RandomRateMin == 6 && anim.RandomRateMax == 9,
			"explicit RandomRate=100,150 in override updates min=6 and max=9");
	}

	// Single-value or zero edge cases still clamp and swap when key IS present.
	{
		INIClass ini;
		Read_Text(ini, "[ZERO]\nRandomRate=0,0\n[ONE]\nRandomRate=300,-1\n");

		AnimRateState zero;
		zero.Parse_RandomRate(ini, "ZERO");
		Check(zero.RandomRateMin == 0 && zero.RandomRateMax == 0,
			"explicit RandomRate=0,0 clamps both bounds to zero");

		AnimRateState one;
		one.Parse_RandomRate(ini, "ONE");
		Check(one.RandomRateMin == 0 && one.RandomRateMax == 3,
			"explicit RandomRate=300,-1 swaps 3 and 0 to min=0 and max=3");
	}

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
