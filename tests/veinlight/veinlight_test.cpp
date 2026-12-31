/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "veinlight.h"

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


static bool Is(float const (&share)[3], float r, float g, float b)
{
	return std::fabs(share[0] - r) < 1e-4f && std::fabs(share[1] - g) < 1e-4f && std::fabs(share[2] - b) < 1e-4f;
}


int main(void)
{
	int const none[3] = { 1000, 1000, 1000 };
	int const moon[3] = { 820, 920, 1180 };
	float share[3];

	// At noon the veins look as they were painted: on every map, at every height.
	VeinLight::Share(850, none, 85, 0, 32, 0, share);
	Check(Is(share, 1.0f, 1.0f, 1.0f), "noon on a map of the usual light");
	VeinLight::Share(1000 + 6 * 32 - 10, none, 100, 6, 32, 10, share);
	Check(Is(share, 1.0f, 1.0f, 1.0f), "noon on a hill of a bright map");
	VeinLight::Share(850 + 3 * (32 * 85 / 100), none, 85, 3, 32, 0, share);
	Check(Is(share, 1.0f, 1.0f, 1.0f), "noon on a hill, whose share of the level is that of the ambient");

	// By night by the factor of the ground: 0.34 of 0.85, in the moon's colour.
	VeinLight::Share(340, moon, 85, 0, 32, 0, share);
	Check(Is(share, 0.4f * 0.82f, 0.4f * 0.92f, 0.4f * 1.18f), "full night");
	Check(std::fabs((share[2] / share[0]) - 1.18f / 0.82f) < 1e-4f, "the colour is the ground's");

	// Nothing brighter than twice the paint, nothing below black, no division by a map without light.
	VeinLight::Share(5000, none, 85, 0, 0, 0, share);
	Check(Is(share, 2.0f, 2.0f, 2.0f), "the brightest");
	VeinLight::Share(0, none, 0, 0, 0, 900, share);
	Check(Is(share, 0.0f, 0.0f, 0.0f), "the darkest");

	std::printf(Failures == 0 ? "veinlight: all right\n" : "veinlight: %d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
