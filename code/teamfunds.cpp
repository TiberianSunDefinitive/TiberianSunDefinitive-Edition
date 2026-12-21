/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "teamfunds.h"

#include "cheats.h"
#include "dbgprint.h"
#include "event.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "inline.h"
#include "netsemantic.h"
#include "_rules.h"
#include "rules.h"
#include "session.h"

#include <algorithm>
#include <climits>


TeamFunds::PairType TeamFunds::Pair_Of(HouseClass const * house, HouseClass const * other)
{
	PairType pair{};
	if (house == NULL || other == NULL) {
		return(pair);
	}
	pair.Same = (house == other);
	pair.Allied = house->Is_Ally(other);
	pair.AlliedBack = other->Is_Ally(house);
	pair.Passive = (house->Class != NULL && house->Class->IsMultiplayPassive) || (other->Class != NULL && other->Class->IsMultiplayPassive);
	pair.Observer = house->IsObserver || other->IsObserver;
	pair.ReceiverDefeated = other->IsDefeated;
	return(pair);
}


bool TeamFunds::Is_Shared(void)
{
	return(Session.Type != GAME_NORMAL && Session.Options.SharedCredits);
}


bool TeamFunds::Pools_With(HouseClass const * house, HouseClass const * other)
{
	return(Is_Shared() && Pools(true, Pair_Of(house, other)));
}


bool TeamFunds::Can_Give(HouseClass const * house, HouseClass const * other)
{
	return(Session.Type != GAME_NORMAL && house != NULL && !house->IsDefeated && May_Give(Session.Options.SharedCredits, Pair_Of(house, other)));
}


void TeamFunds::Send_Gift(HouseClass const * to, int credits)
{
	if (PlayerPtr == NULL || credits <= 0 || !Can_Give(PlayerPtr, to)) {
		return;
	}
	EventClass event(PlayerPtr->HeapID, EventClass::DONATE);
	event.Data.Gift.To = to->HeapID;
	event.Data.Gift.Credits = credits;
	OutList.push_back(event);
}


/// <summary>
/// Moves credits from a house to its ally. The order is checked again here, on its frame: the alliance may have
/// ended and the money been spent since it was sent. A gift counts as spent or harvested in no score.
/// </summary>
/// <param name="house">The house that gives.</param>
/// <param name="to">The heap index of the house that receives.</param>
/// <param name="credits">The credits ordered; a house that holds less gives what it holds.</param>
void TeamFunds::Gift_Event(HouseClass * house, int to, int credits)
{
	if (house == NULL || !NetSemantic::Index_Is_Valid(to, Houses.Count()) || !Can_Give(house, Houses[to])) {
		return;
	}
	HouseClass * const other = Houses[to];
	int given = Gift(credits, house->Own_Money());
	int const room = std::max(0, INT_MAX - std::max(0, other->Credits));
	given = std::min(given, room);
	if (given <= 0) {
		return;
	}
	if (!Cheats::Is_On(house, CHEAT_MONEYBAGS)) {
		given = house->Take_Money(given);
	}
	if (given <= 0) {
		return;
	}
	other->Refund_Money(given);
	DebugString("[GIFT] frame=%d house=%d to=%d credits=%d\n", (int)Frame, (int)house->HeapID, to, given);

	if (house == PlayerPtr || other == PlayerPtr) {
		char text[128];
		if (house == PlayerPtr) {
			std::snprintf(text, sizeof(text), "You gave %s %s credits.", (char const *)other->IniName, Sum_Text(given).c_str());
		} else {
			std::snprintf(text, sizeof(text), "%s gave you %s credits.", (char const *)house->IniName, Sum_Text(given).c_str());
		}
		Session.Messages.Add_Message(NULL, 0, text, house->Scheme, TextPrintType(TPF_6PT_GRAD|TPF_USE_GRAD_PAL|TPF_FULLSHADOW),
			int(Rule->MessageDelay * TICKS_PER_MINUTE));
	}
}
