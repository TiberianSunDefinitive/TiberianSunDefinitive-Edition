/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The weighted crate pick, with super weapon crates whose weapon the rules lack (share 0).

#include "survivorpick.h"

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

}	// namespace


int main()
{
	using namespace SurvivorPick;

	// Two stock crates, then Ion Cannon, Multi-Missile, Chemical Missile.
	static constexpr int all[] = {10, 5, 4, 4, 4};
	Check(Total(all, 5) == 27, "total counts every share");
	Check(Index(all, 5, 1) == 0, "first ticket picks the first crate");
	Check(Index(all, 5, 10) == 0, "last ticket of the first crate");
	Check(Index(all, 5, 11) == 1, "first ticket of the second crate");
	Check(Index(all, 5, 16) == 2, "first super weapon ticket picks the Ion Cannon");
	Check(Index(all, 5, 27) == 4, "last ticket picks the Chemical Missile");
	Check(Index(all, 5, 28) == -1, "a pick past the total picks nothing");

	// Rules without a Chemical Missile, and the house already holds a Multi-Missile.
	int const missing[] = {10, 5, 4, 0, 0};
	Check(Total(missing, 5) == 19, "missing weapons leave the total");
	Check(Index(missing, 5, 19) == 2, "the last ticket goes to the Ion Cannon");
	bool never = true;
	for (int pick = 1; pick <= Total(missing, 5); pick++) {
		int const index = Index(missing, 5, pick);
		if (index == 3 || index == 4) never = false;
	}
	Check(never, "a weapon with no share is never picked");

	// Outside Sole Survivor all three are zero: the stock table and its draw are unchanged.
	int const stock[] = {10, 5, 0, 0, 0};
	int const plain[] = {10, 5};
	bool same = Total(stock, 5) == Total(plain, 2);
	for (int pick = 1; pick <= Total(plain, 2); pick++) {
		if (Index(stock, 5, pick) != Index(plain, 2, pick)) same = false;
	}
	Check(same, "zero shares at the end leave every stock pick in place");

	int const leading_zero[] = {0, 3};
	Check(Index(leading_zero, 2, 1) == 1, "a zero share in front is skipped");

	static_assert(Index(all, 5, 15) == 1);

	std::printf("%s\n", Failures == 0 ? "PASSED" : "FAILED");
	return(Failures == 0 ? 0 : 1);
}
