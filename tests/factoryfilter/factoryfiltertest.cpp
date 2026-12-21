/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "factoryfilter.h"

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
	// Truth table for all 8 combinations of (exclusive, has_built_at, in_built_at).
	Check(FactoryFilter::Allows_Factory(false, false, false), "normal factory accepts unconstrained techno");
	Check(FactoryFilter::Allows_Factory(false, false, true), "normal factory accepts unconstrained techno regardless of membership bit");
	Check(!FactoryFilter::Allows_Factory(false, true, false), "normal factory rejects techno listing other factories");
	Check(FactoryFilter::Allows_Factory(false, true, true), "normal factory accepts techno listing it");

	Check(!FactoryFilter::Allows_Factory(true, false, false), "exclusive factory rejects unconstrained techno");
	Check(!FactoryFilter::Allows_Factory(true, false, true), "exclusive factory rejects unconstrained techno regardless of membership bit");
	Check(!FactoryFilter::Allows_Factory(true, true, false), "exclusive factory rejects techno listing other factories");
	Check(FactoryFilter::Allows_Factory(true, true, true), "exclusive factory accepts techno explicitly listing it");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
