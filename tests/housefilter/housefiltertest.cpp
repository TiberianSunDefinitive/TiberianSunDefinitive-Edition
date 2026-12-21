/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "housefilter.h"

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
	int const req[2] = {0, 2};
	int const forb[2] = {1, 2};

	Check(!HouseFilter::Contains(0, nullptr, 0), "null list never contains target");
	Check(!HouseFilter::Contains(0, req, 0), "empty count never contains target");
	Check(!HouseFilter::Contains(0, req, -1), "negative count never contains target");
	Check(HouseFilter::Contains(0, req, 2), "contains finds first entry");
	Check(HouseFilter::Contains(2, req, 2), "contains finds last entry");
	Check(!HouseFilter::Contains(1, req, 2), "contains returns false when absent");

	// Empty lists allow every house.
	Check(HouseFilter::Is_House_Allowed(0, nullptr, 0, nullptr, 0), "no filters allow house 0");
	Check(HouseFilter::Is_House_Allowed(5, req, 0, forb, 0), "zero counts allow house 5");

	// RequiredHouses only.
	Check(HouseFilter::Is_House_Allowed(0, req, 2, nullptr, 0), "required list allows matching house 0");
	Check(HouseFilter::Is_House_Allowed(2, req, 2, nullptr, 0), "required list allows matching house 2");
	Check(!HouseFilter::Is_House_Allowed(1, req, 2, nullptr, 0), "required list rejects non-matching house 1");

	// ForbiddenHouses only.
	Check(HouseFilter::Is_House_Allowed(0, nullptr, 0, forb, 2), "forbidden list allows unlisted house 0");
	Check(!HouseFilter::Is_House_Allowed(1, nullptr, 0, forb, 2), "forbidden list blocks listed house 1");

	// ForbiddenHouses overrides RequiredHouses when both list the same house.
	Check(HouseFilter::Is_House_Allowed(0, req, 2, forb, 2), "required and not forbidden is allowed");
	Check(!HouseFilter::Is_House_Allowed(1, req, 2, forb, 2), "neither required nor allowed when forbidden");
	Check(!HouseFilter::Is_House_Allowed(2, req, 2, forb, 2), "forbidden takes precedence over required");
	Check(!HouseFilter::Is_House_Allowed(3, req, 2, forb, 2), "absent from required and forbidden is rejected");

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
