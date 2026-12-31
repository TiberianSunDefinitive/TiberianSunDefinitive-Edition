/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "webtarget.h"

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

} // namespace


int main()
{
	using WebTarget::Wanted;

	Check(Wanted(true, false, false, false), "an enemy soldier is webbed");
	Check(!Wanted(false, false, false, false), "ground, vehicles and structures are not");
	Check(!Wanted(true, true, false, false), "a forced attack on an allied soldier does not web it");
	Check(!Wanted(true, false, true, false), "a soldier already held is not webbed again");
	Check(!Wanted(true, false, false, true), "a web immune soldier is not webbed");
	Check(Wanted(false, false, false, false, true, true), "scripted waypoint team webs plain ground");
	Check(!Wanted(false, false, false, false, false, true), "scripted waypoint team skips non-plain ground and non-soldiers");
	Check(Wanted(true, true, false, false, false, true), "scripted waypoint team webs allied soldier");
	Check(!Wanted(true, true, true, false, false, true) && !Wanted(true, true, false, true, false, true),
		"scripted waypoint team skips held or immune allied soldier");

	return(Failures == 0 ? 0 : 1);
}
