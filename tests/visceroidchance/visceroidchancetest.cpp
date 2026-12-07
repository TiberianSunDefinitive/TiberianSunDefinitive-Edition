/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The VisceroidChance= eligibility and roll rules.

#include "visceroidchance.h"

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

}


int main(void)
{
	using namespace VisceroidChance;

	Check(Eligible(25, true, false, false), "a set key on an ordinary victim is eligible");
	Check(!Eligible(0, true, false, false), "an unset key is never eligible");
	Check(!Eligible(25, false, false, false), "a scenario that forbids Tiberium visceroids blocks it");
	Check(!Eligible(25, true, true, false), "a Tiberium proof victim is spared");
	Check(!Eligible(25, true, false, true), "a victim inside a building or transport is spared");

	Check(!Succeeds(0, 0), "zero percent never succeeds");
	Check(Succeeds(25, 0), "a low roll succeeds at 25 percent");
	Check(Succeeds(25, 24), "roll 24 succeeds at 25 percent");
	Check(!Succeeds(25, 25), "roll 25 fails at 25 percent");
	Check(!Succeeds(25, 99), "the highest roll fails at 25 percent");
	Check(Succeeds(100, 99), "one hundred percent always succeeds");

	int hits = 0;
	for (int roll = 0; roll < 100; roll++) {
		hits += Succeeds(25, roll) ? 1 : 0;
	}
	Check(hits == 25, "25 percent succeeds on exactly 25 of the 100 rolls");

	Check(Gas_Victim_Crewed(true, false, false), "infantry victims always count as crewed for gas visceroids");
	Check(Gas_Victim_Crewed(false, false, true), "crewed non-building vehicles count as crewed for gas visceroids");
	Check(!Gas_Victim_Crewed(false, false, false), "uncrewed non-building objects do not spawn gas visceroids");
	Check(!Gas_Victim_Crewed(false, true, true), "crewed buildings never spawn gas visceroids");
	Check(!Gas_Victim_Crewed(false, true, false), "uncrewed buildings never spawn gas visceroids");

	std::printf(Failures == 0 ? "all passed\n" : "%d failed\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
