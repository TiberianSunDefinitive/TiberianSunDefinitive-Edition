/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "carryallrules.h"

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
	using namespace CarryallRules;

	Check(Evaluate_Pickup_Contact(true, false, true, true, false) == PICKUP_KEEP_FLYING,
		"matching pickup radio contact keeps flying to LZ");
	Check(Evaluate_Pickup_Contact(true, true, false, false, false) == PICKUP_KEEP_FLYING,
		"cell destination keeps flying to dropoff LZ");
	Check(Evaluate_Pickup_Contact(false, false, false, false, false) == PICKUP_KEEP_FLYING,
		"null destination falls through to normal checks");
	Check(Evaluate_Pickup_Contact(true, false, false, false, false) == PICKUP_REVALIDATE,
		"dropped contact with no takeover revalidates LZ");
	Check(Evaluate_Pickup_Contact(true, false, false, true, false) == PICKUP_CANCEL_TO_IDLE,
		"takeover by another contact without queued mission enters idle");
	Check(Evaluate_Pickup_Contact(true, false, false, true, true) == PICKUP_CANCEL_TO_QUEUED,
		"takeover by another contact with queued mission commences it");

	return(Failures == 0 ? 0 : 1);
}
