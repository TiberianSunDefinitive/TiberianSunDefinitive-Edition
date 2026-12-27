/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "groundglow.h"

#include <cstdio>

namespace {

int failures = 0;

void Check(bool ok, char const * label)
{
	if (!ok) {
		std::printf("FAIL: %s\n", label);
		++failures;
	}
}

}

int main()
{
	using L = GroundGlowLook;
	Check(Ground_Glow_Kept(0.0f) == 0.0f, "nothing by day");
	Check(Ground_Glow_Kept(1.0f) == L::KEPT && Ground_Glow_Kept(7.0f) == L::KEPT, "all of it at full night and no more");
	Check(Ground_Glow_Kept(0.5f) > 0.0f && Ground_Glow_Kept(0.5f) < L::KEPT, "a part at dusk");

	Check(Ground_Glow_Phase(0.0, L::BREATH_SHORT) == 0.0f, "a wave starts at 0");
	Check(std::fabs(Ground_Glow_Phase(9.0, 6.0f) - 0.5f) < 1.0e-5f, "a turn and a half");
	bool steady = true;
	for (double base : { 0.0, 3600.0 * 20.0 }) {
		float last = Ground_Glow_Phase(base, L::BREATH_LONG);
		for (int i = 1; i < 600; ++i) {
			float const now = Ground_Glow_Phase(base + double(i) / 60.0, L::BREATH_LONG);
			float const step = now - last;
			steady = steady && now >= 0.0f && now < 1.0f && (std::fabs(step - 1.0f / 600.0f) < 1.0e-4f || step < -0.99f);
			last = now;
		}
	}
	Check(steady, "it moves on evenly, after hours of play too");
	Check(L::FROM < L::FULL && L::WEB_FROM < L::WEB_FULL, "the bounds are in order");

	if (failures == 0) {
		std::printf("groundglow: all checks passed\n");
		return 0;
	}
	return 1;
}
