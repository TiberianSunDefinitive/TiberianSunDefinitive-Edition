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

	Check(Start_Delay(0, 0) == 0.0f && Start_Delay(4, 4) == 0.0f, "the restored segment nearest the hut appears at once");
	Check(Start_Delay(5, 4) == Look::STAGGER_S && Start_Delay(7, 4) == 3.0f * Look::STAGGER_S, "each segment further out appears one step later");
	Check(Start_Delay(3, 4) == 0.0f, "a segment nearer than the first never waits");
	Check(Start_Delay(-6, 2) == Start_Delay(6, 2), "distance has no sign");
	Check(Start_Delay(1000, 0) == Look::MAX_DELAY_S, "far segments appear after the cap");
	bool mono = true;
	for (int d = 0; d < 60; ++d) {
		mono = mono && Start_Delay(d + 1, 0) > Start_Delay(d, 0) - 1.0e-6f && Start_Delay(d + 1, 0) - Start_Delay(d, 0) <= Look::STAGGER_S + 1.0e-6f;
	}
	Check(mono, "segments appear in order of distance, one step apart at most");
	Check(Look::STAGGER_S >= 0.1f && Look::STAGGER_S <= 0.4f && Look::MAX_DELAY_S >= 20.0f * Look::STAGGER_S, "a usual span appears one segment at a time within a few seconds");

	Check(!Shown(-0.01f) && Shown(0.0f) && Shown(3.0f), "a segment is hidden until its start, then whole");

	Check(Low_Piece_Comes_In(27) && Low_Piece_Comes_In(28), "the gap of a low bridge comes in");
	bool standing = true;
	for (int i = 1; i <= 26; ++i) {
		standing = standing && !Low_Piece_Comes_In(i);
	}
	Check(standing, "a standing low bridge piece is swapped at once");
	Check(Cell_Distance(10, 20, 13, 18) == 3 && Cell_Distance(5, 5, 5, 5) == 0, "cell distance is the larger axis");

	return Failures == 0 ? 0 : 1;
}
