/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdio>
#include <string>

class HouseClass;

/*
 * Credits between allies: the match rule "Shared credits" (GameOptionsType::SharedCredits), with which mutual allies
 * spend from one pool, and gifts of credits from one ally to another (EventClass::DONATE). There is no pool account:
 * every house keeps its own cash and silos, HouseClass::Available_Money adds up the team's and HouseClass::Spend_Money
 * draws on the house's own first. The inline rules are pure; every machine works them out from simulation state.
 */
namespace TeamFunds
{
	// What the two houses of a pair are, as the rules below need it.
	struct PairType
	{
		bool Same;				// One and the same house.
		bool Allied;			// The first is allied with the second...
		bool AlliedBack;		// ...and the second with the first.
		bool Passive;			// One of them is a neutral or civilian house.
		bool Observer;			// One of them only watches.
		bool ReceiverDefeated;	// The second house is out of the match.
	};

	inline bool Is_Team(PairType const & pair)
	{
		return(!pair.Same && pair.Allied && pair.AlliedBack && !pair.Passive && !pair.Observer);
	}

	// Does the first house spend the second's money too? A beaten ally's credits stay in the pool.
	inline bool Pools(bool rule, PairType const & pair)
	{
		return(rule && Is_Team(pair));
	}

	// May the first house give the second credits? Not where they spend from one pool already.
	inline bool May_Give(bool rule, PairType const & pair)
	{
		return(!rule && Is_Team(pair) && !pair.ReceiverDefeated);
	}

	// What changes hands of an order for that many credits: never more than the giver holds.
	inline int Gift(int asked, int held)
	{
		if (asked <= 0 || held <= 0) {
			return(0);
		}
		return(asked < held ? asked : held);
	}

	// The gifts the donation arch offers, in its order: fixed sums, then shares of what the player holds.
	struct OfferType
	{
		int Credits;			// The sum, or 0 for a share.
		int Percent;
		char const * Label;		// A share's label.
	};

	inline constexpr OfferType Offers[] = {
		{500, 0, ""}, {1000, 0, ""}, {2500, 0, ""}, {5000, 0, ""}, {10000, 0, ""}, {0, 50, "Half"}, {0, 100, "All"}
	};
	inline constexpr int OFFER_COUNT = (int)(sizeof(Offers) / sizeof(Offers[0]));

	// What the offer comes to for a player who holds that much; 0 when it cannot be made.
	inline int Offer_Sum(int offer, int held)
	{
		if (offer < 0 || offer >= OFFER_COUNT || held <= 0) {
			return(0);
		}
		OfferType const & type = Offers[offer];
		if (type.Percent > 0) {
			return((int)((long long)held * type.Percent / 100));
		}
		return(type.Credits <= held ? type.Credits : 0);
	}

	// A sum with commas between the thousands.
	inline std::string Sum_Text(int credits)
	{
		std::string text = std::to_string(credits);
		for (int at = (int)text.size() - 3; at > (credits < 0 ? 1 : 0); at -= 3) {
			text.insert((size_t)at, ",");
		}
		return(text);
	}

	PairType Pair_Of(HouseClass const * house, HouseClass const * other);

	// Does the rule hold in this match, and do the two houses spend from one pool under it?
	bool Is_Shared(void);
	bool Pools_With(HouseClass const * house, HouseClass const * other);

	// May the house give credits to the other now? Never in the campaign.
	bool Can_Give(HouseClass const * house, HouseClass const * other);

	// Orders a gift from the local player (EventClass::DONATE).
	void Send_Gift(HouseClass const * to, int credits);

	// Carries out such an order, on every machine alike.
	void Gift_Event(HouseClass * house, int to, int credits);
}
