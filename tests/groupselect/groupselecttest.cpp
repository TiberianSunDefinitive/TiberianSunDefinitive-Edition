/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Harvesters in a drag box (groupselect.h).

#include "groupselect.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

int main()
{
	Check(GroupSelect::Skips_Harvester(true, true, true), "a harvester is left out of a box that holds another unit");
	Check(!GroupSelect::Skips_Harvester(true, true, false), "a box of harvesters alone selects them");
	Check(!GroupSelect::Skips_Harvester(true, false, true), "other units are never skipped");
	Check(!GroupSelect::Skips_Harvester(false, true, true), "with the option off a harvester is selected");
	return(Failures == 0 ? 0 : 1);
}
