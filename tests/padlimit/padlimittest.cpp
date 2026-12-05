/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// One helipad, one aircraft (padlimit.h).

#include "padlimit.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-70s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}


int main()
{
	using namespace PadLimit;

	Check(Is_Full(0, 0, 0), "no helipad: no pad aircraft at all");
	Check(!Is_Full(1, 0, 0), "one pad, nothing built: room for one");
	Check(Is_Full(1, 1, 0), "one pad, one aircraft: full, no free extra slot");
	Check(Is_Full(1, 0, 1), "one pad, one queued: the queued order takes the pad");
	Check(!Is_Full(3, 1, 1), "three pads, one built, one queued: room for one more");
	Check(Is_Full(3, 2, 1), "three pads, two built, one queued: full");
	Check(Is_Full(1, 4, 0), "pads lost: more aircraft than pads stays full");

	Check(Excess_Queued(2, 1, 3) == 2, "two pads, one built, three queued: two queued go");
	Check(Excess_Queued(2, 3, 2) == 2, "fewer pads than built: every queued order goes, no aircraft");
	Check(Excess_Queued(4, 1, 2) == 0, "room for all: nothing goes");
	Check(Excess_Queued(0, 0, 0) == 0, "nothing queued: nothing goes");
	Check(Excess_Queued(1, -1, -2) == 0, "negative counts are read as none");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
