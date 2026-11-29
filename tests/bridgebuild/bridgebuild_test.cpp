/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Bridge repair build-in timing (bridgebuild.h).

#include "bridgebuild.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	using namespace BridgeBuild;

	Check(Start_Delay(0) == 0.0f && Start_Delay(Look::HUT_REACH) == 0.0f, "the cells beside the hut start at once");
	Check(Start_Delay(Look::HUT_REACH + 1) == Look::STAGGER_S, "each cell further out starts one step later");
	Check(Start_Delay(-5) == Start_Delay(5), "distance has no sign");
	Check(Start_Delay(1000) == Look::MAX_DELAY_S, "far segments start after the cap");
	bool mono = true;
	for (int d = 0; d < 60; ++d) {
		mono = mono && Start_Delay(d + 1) >= Start_Delay(d);
	}
	Check(mono, "the start delay never falls with distance");

	Check(Progress(-1.0f, 0.5f) == 0.0f && Progress(0.5f, 0.5f) == 0.0f, "nothing is shown before the start");
	Check(Progress(0.5f + Look::DURATION_S * 0.5f, 0.5f) > 0.49f && Progress(0.5f + Look::DURATION_S * 0.5f, 0.5f) < 0.51f, "half way through is half");
	Check(Progress(100.0f, 0.5f) == 1.0f, "a finished segment is whole");
	Check(!Finished(1.0f, 0.0f) && Finished(Look::DURATION_S, 0.0f) && Finished(5.0f, 1.0f), "a record is finished once whole");
	Check(Look::DURATION_S >= 1.0f && Look::DURATION_S <= 2.0f, "a segment takes one to two seconds");

	Check(Edge_Glow(true) == 0.0f && Edge_Glow(false) > 0.0f, "Reduce flashes removes the glowing edge");
	Check(Cell_Distance(10, 20, 13, 18) == 3 && Cell_Distance(5, 5, 5, 5) == 0, "cell distance is the larger axis");

	return Failures == 0 ? 0 : 1;
}
