/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the duck bookkeeping that returns the effects volume to its menu level after a match that
// ended with a movie still ducking it.

#include "volumeduck.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	VolumeDuck duck;
	int volume = 255;

	Check(duck.Release(volume) == 255, "nothing ducked: release keeps the level");

	volume = duck.Duck(volume, 50);
	Check(volume == 127, "a duck halves the level");
	Check(duck.Resting == 255, "the level before the duck is remembered");

	volume = duck.Duck(volume, 50);
	Check(volume == 63, "a nested duck halves again");
	Check(duck.Resting == 255, "a nested duck keeps the outermost level");

	int const out = duck.Release(volume);
	Check(out == 255, "release returns the menu level after an abandoned movie");
	Check(duck.Resting == -1, "release clears the duck");

	volume = duck.Duck(255, 50);
	duck.Set(255);
	Check(duck.Resting == -1, "restoring the level by hand clears the duck");
	duck.Duck(255, 50);
	duck.Duck(127, 50);
	duck.Set(127);
	Check(duck.Resting == 255, "an intermediate restore keeps the outer duck");

	std::printf("%s\n", Failures == 0 ? "ALL OK" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
