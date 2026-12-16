/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Tests the rules of the shared credits pool and of gifts between allies (teamfunds.h).

#include "teamfunds.h"

#include <cstdio>

using namespace TeamFunds;

static int Failures = 0;

static void Check(bool ok, char const * what)
{
	if (!ok) {
		std::printf("FAILED: %s\n", what);
		Failures++;
	}
}


int main(void)
{
	PairType const allies{false, true, true, false, false, false};
	PairType pair = allies;

	Check(Pools(true, allies) && !Pools(false, allies), "allies pool only under the rule");
	Check(May_Give(false, allies) && !May_Give(true, allies), "gifts are for matches without the pool");
	pair.Same = true;
	Check(!Pools(true, pair) && !May_Give(false, pair), "a house is not its own teammate");
	pair = allies;
	pair.AlliedBack = false;
	Check(!Pools(true, pair) && !May_Give(false, pair), "a one-sided alliance shares nothing");
	pair = allies;
	pair.Allied = false;
	Check(!Pools(true, pair) && !May_Give(false, pair), "nor does one from the other side");
	pair = allies;
	pair.Passive = true;
	Check(!Pools(true, pair) && !May_Give(false, pair), "neutral houses are left out");
	pair = allies;
	pair.Observer = true;
	Check(!Pools(true, pair) && !May_Give(false, pair), "observers are left out");
	pair = allies;
	pair.ReceiverDefeated = true;
	Check(Pools(true, pair) && !May_Give(false, pair), "a beaten ally's credits stay in the pool, but nobody gives to one");

	Check(Gift(1000, 5000) == 1000 && Gift(5000, 1000) == 1000, "a gift is capped at what the giver holds");
	Check(Gift(0, 1000) == 0 && Gift(-500, 1000) == 0 && Gift(500, 0) == 0 && Gift(500, -20) == 0, "no empty or negative gift");

	Check(Offer_Sum(0, 499) == 0 && Offer_Sum(0, 500) == 500, "a fixed sum needs the whole sum");
	Check(Offer_Sum(5, 1001) == 500 && Offer_Sum(6, 1001) == 1001, "half and all follow the balance");
	Check(Offer_Sum(5, 2000000000) == 1000000000, "half of a huge balance does not overflow");
	Check(Offer_Sum(5, 1) == 0 && Offer_Sum(6, 0) == 0, "half of one credit and all of nothing cannot be given");
	Check(Offer_Sum(-1, 5000) == 0 && Offer_Sum(OFFER_COUNT, 5000) == 0, "an offer outside the table is nothing");

	Check(Sum_Text(0) == "0" && Sum_Text(500) == "500" && Sum_Text(1000) == "1,000" && Sum_Text(1234567) == "1,234,567"
		&& Sum_Text(-500) == "-500", "sums read with commas");

	if (Failures == 0) {
		std::printf("team funds: all checks passed\n");
	}
	return(Failures == 0 ? 0 : 1);
}
