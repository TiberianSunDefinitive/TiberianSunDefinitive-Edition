/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the alert list filter: real super weapons show by default, ShowInAlertList=no hides one,
// and a support power never shows.

#include "alertlist.h"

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
	Check(Alert_List_Shows(false, true), "a super weapon with the default key shows");
	Check(!Alert_List_Shows(false, false), "a super weapon with ShowInAlertList=no is hidden");
	Check(!Alert_List_Shows(true, true), "a support power is hidden");
	Check(!Alert_List_Shows(true, false), "a hidden support power stays hidden");
	return Failures == 0 ? 0 : 1;
}
