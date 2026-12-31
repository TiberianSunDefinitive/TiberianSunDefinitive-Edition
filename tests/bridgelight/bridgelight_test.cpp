/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "bridgelight.h"

#include <cmath>
#include <cstdio>

static int Failures = 0;


static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}


int main(void)
{
	// The light of a level is 32 on this map and the ambient 340. The foot of the bridge lies at height 2, its road at 6.
	int const levels = 4;
	auto const at = [](int height) { return 340 + 32 * height; };

	Check(BridgeLight::At_Road(at(2), at(6), 0, levels) == at(6), "anchor at the foot");
	Check(BridgeLight::At_Road(at(6), at(10), 4, levels) == at(6), "anchor on the bank: a head");
	Check(BridgeLight::At_Road(at(3), at(7), 1, levels) == at(6), "anchor on a slope");
	Check(BridgeLight::At_Road(500, 500, 4, levels) == 500, "a map that gives a level nothing");

	std::printf(Failures == 0 ? "bridgelight: all right\n" : "bridgelight: %d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
