/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// From where the rules throw a soldier's jet to the nozzle of his model on the screen (spraynozzle.h).

#include "spraynozzle.h"

#include <cmath>
#include <cstdio>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-80s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

bool Near(float a, float b, float by = 0.1f) { return std::fabs(a - b) <= by; }

}


int main()
{
	using namespace SprayNozzle;
	float px[2];

	bool same = true;
	for (int facing = 0; facing < 8; facing++) {
		double const a = facing * 3.14159265358979 / 4.0;
		int const thrown[3] = { int(std::lround(60.0 * std::cos(a))), int(std::lround(-60.0 * std::sin(a))), 100 };
		float const nozzle[3] = { float(60.0 * std::cos(a)) * MESH_PER_LEPTON, float(60.0 * std::sin(a)) * MESH_PER_LEPTON, 100.0f * MESH_PER_LEPTON };
		Offset(nozzle, thrown, px);
		same = same && Near(px[0], 0.0f) && Near(px[1], 0.0f);
	}
	Check(same, "a nozzle where the jet is thrown from moves nothing, in eight facings");

	float const east[3] = { 256.0f * MESH_PER_LEPTON, 0.0f, 0.0f };
	Offset(east, { 0, 0, 0 }, px);
	Check(Near(px[0], 24.0f) && Near(px[1], 12.0f), "a cell to the east is half a tile right and down");

	float const south[3] = {};
	Offset(south, { 0, 256, 0 }, px);
	Check(Near(px[0], 24.0f) && Near(px[1], -12.0f), "thrown a cell to the south, the nozzle is half a tile right and up");

	float const low[3] = { 0.0f, 0.0f, 2.4f };
	Offset(low, { 0, 0, 100 }, px);
	Check(Near(px[0], 0.0f) && px[1] > 9.0f && px[1] < 10.0f, "lying down the nozzle is under the place the rules have");

	Check(Share(0.0f) == 1.0f && Share(1.0f) == 0.0f && Share(-1.0f) == 1.0f && Share(2.0f) == 0.0f && Near(Share(0.5f), 0.5f, 0.001f),
		"the jet goes straight to where it ends");

	std::printf("%d failures\n", Failures);
	return Failures == 0 ? 0 : 1;
}
