/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies the counts the random map page shows: what was asked for, and what the map has room for.

#include "rmgplaced.h"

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


int main()
{
	RMGPlaced::Counts counts;
	Check(RMGPlaced::Shown(6, counts.Tech) == "6", "a count not known shows only what was asked");
	Check(RMGPlaced::Shown(6, 6) == "6", "all placed shows one number");
	Check(RMGPlaced::Shown(6, 4) == "6\xE2\x86\x92" "4", "fewer placed shows both");
	Check(RMGPlaced::Shown(1, 2) == "1\xE2\x86\x92" "2", "a mirrored pair for one asked shows both");
	Check(RMGPlaced::Shown(3, 0) == "3\xE2\x86\x92" "0", "none placed is said too");

	counts.Tech = 4;
	counts.Veinholes = 2;
	RMGPlaced::Counts const again = RMGPlaced::Parse(RMGPlaced::Text(counts).c_str());
	Check(again.Tech == 4 && again.Veinholes == 2, "the counts kept beside a cached picture read back");
	RMGPlaced::Counts const none = RMGPlaced::Parse("");
	RMGPlaced::Counts const half = RMGPlaced::Parse("tech=5");
	Check(none.Tech == -1 && none.Veinholes == -1 && half.Tech == -1, "a missing or cut file leaves them unknown");

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
