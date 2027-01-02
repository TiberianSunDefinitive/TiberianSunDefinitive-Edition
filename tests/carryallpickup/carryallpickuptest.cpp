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

	// Refuses_Water_Landing matrix (empty/loaded/pickup, carryall/other, water/land, Definitive/Classic).
	Check(!Refuses_Water_Landing(false, true, false, false, false), "classic rules never refuse water landing (gunship)");
	Check(!Refuses_Water_Landing(false, true, true, false, false), "classic rules never refuse water landing (empty carryall)");
	Check(!Refuses_Water_Landing(false, true, true, false, true), "classic rules never refuse water landing (pickup carryall)");
	Check(!Refuses_Water_Landing(false, true, true, true, false), "classic rules never refuse water landing (loaded carryall)");
	Check(!Refuses_Water_Landing(true, false, false, false, false), "over land or bridge never refuses landing (gunship)");
	Check(!Refuses_Water_Landing(true, false, true, false, false), "over land or bridge never refuses landing (empty carryall)");
	Check(Refuses_Water_Landing(true, true, false, false, false), "definitive refuses non-carryall landing on open water");
	Check(Refuses_Water_Landing(true, true, false, true, true), "definitive refuses non-carryall even with flags set");
	Check(Refuses_Water_Landing(true, true, true, false, false), "definitive refuses empty carryall landing on open water");
	Check(!Refuses_Water_Landing(true, true, true, false, true), "definitive allows empty carryall picking up unit on open water");
	Check(!Refuses_Water_Landing(true, true, true, true, false), "definitive allows loaded carryall dropping off on open water");
	Check(!Refuses_Water_Landing(true, true, true, true, true), "definitive allows loaded carryall with pickup flag on open water");

	// Can_Tote_Unit shared legality checks (cursor What_Action + RADIO_WANT_RIDE).
	Check(Can_Tote_Unit(true, false, false, false, false, false, false), "normal land or amphib unit is liftable");
	Check(Can_Tote_Unit(true, false, false, false, false, false, false, true, true), "non-locked naval unit is liftable when allowed");
	Check(!Can_Tote_Unit(true, false, false, false, false, false, false, false, true), "naval unit rejected when naval_allowed is false");
	Check(Can_Tote_Unit(true, false, false, false, false, false, false, false, false), "non-naval unit unaffected when naval_allowed is false");
	Check(!Can_Tote_Unit(false, false, false, false, false, false, false), "non-unit object is never liftable");
	Check(!Can_Tote_Unit(true, true, false, false, false, false, false), "habitat-locked wildlife is unliftable");
	Check(!Can_Tote_Unit(true, false, true, false, false, false, false), "sinking unit (e.g. broken ice) is unliftable");
	Check(!Can_Tote_Unit(true, false, false, true, false, false, false), "falling unit is unliftable");
	Check(!Can_Tote_Unit(true, false, false, false, true, false, false), "unit inside tunnel is unliftable");
	Check(!Can_Tote_Unit(true, false, false, false, false, true, false), "unit inside weapons factory is unliftable");
	Check(!Can_Tote_Unit(true, false, false, false, false, false, true), "unit under bridge (not on deck) is unliftable");

	return(Failures == 0 ? 0 : 1);
}
