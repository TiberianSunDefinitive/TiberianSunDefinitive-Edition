/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "matchresult.h"

#include "_rules.h"
#include "_tactica.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "hud.h"
#include "language/language.h"
#include "msglist.h"
#include "rules.h"
#include "session.h"
#include "tactical.h"
#include "vox.h"
#include "horde.h"
#include "gamemode.h"


namespace {

bool Takes_Part(HouseClass const * house)
{
	return(house != NULL && house->Class != NULL && !house->Class->IsMultiplayPassive && !house->IsObserver && !Horde::Is_Horde(house));
}


std::string Names_Text(std::vector<int> const & winners)
{
	std::string text;
	for (size_t index = 0; index < winners.size(); index++) {
		if (index > 0) {
			text += (index + 1 == winners.size()) ? " and " : ", ";
		}
		text += (char const *)Houses[winners[index]]->IniName;
	}
	return(text);
}

}


void Match_Result(MatchResultType & result)
{
	result = MatchResultType();
	result.Observer = (PlayerPtr != NULL && PlayerPtr->IsObserver);
	for (int index = 0; index < Houses.Count(); index++) {
		HouseClass const * house = Houses[index];
		if (Takes_Part(house) && !house->IsDefeated) {
			result.Winners.push_back(index);
		}
	}
	result.LocalWon = !result.Observer && PlayerPtr != NULL && !PlayerPtr->IsDefeated;

	if (result.Winners.empty()) {
		result.Headline = Horde::Is_Active() ? "The horde wins" : "Draw";
	} else {
		result.Headline = Names_Text(result.Winners) + (result.Winners.size() == 1 ? " wins" : " win");
	}
}


void Match_Announce_End(bool local_fell)
{
	if (PlayerPtr == NULL || Session.Type == GAME_NORMAL) {
		return;
	}

	MatchResultType result;
	Match_Result(result);

	bool const spectating_end = result.Observer || ((GameModes::Active().SoleSurvivor || Session.Type == GAME_SKIRMISH) && PlayerPtr->IsDefeated);
	if (spectating_end) {
		int const lead = result.Winners.empty() ? -1 : result.Winners[0];
		if (local_fell ? !Hud_Active() : !Hud_Banner_Result(result.Headline.c_str(), lead)) {
			Session.Messages.Add_Message(NULL, 0, result.Headline.c_str(), lead >= 0 ? Houses[lead]->Scheme : PlayerPtr->Scheme,
				TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW), int(Rule->MessageDelay * TICKS_PER_MINUTE));
		}
		Speak(VOX_OBSERVER_MATCH_END);
		return;
	}

	if (result.LocalWon) {
		if (!Hud_Banner(true, TXT_VICTORIOUS)) {
			TacticalMap->Set_Caption_Text(TXT_VICTORIOUS);
		}
		Speak(Match_End_Voice(true));
	}
}


VoxType Match_End_Voice(bool won)
{
	static VoxType latched[2] = {VOX_NONE, VOX_NONE};
	static long long latched_at[2] = {-1, -1};

	VoxType const original = won ? VOX_YOU_ARE_VICTORIOUS : VOX_YOU_HAVE_LOST;
	if (!won && Speech_Has_Resigned(PlayerPtr)) {
		return(Restored_Voice_Or(VOX_YOU_HAVE_RESIGNED, original));
	}
	// The latch can outlive a match, so a ruleset that never speaks the new line must not reach it.
	if (!GameModes::Hill_Won_By_Hold() || !Rulesets::Is_Definitive()) {
		return(original);
	}
	int const slot = won ? 1 : 0;
	long long const now = Frame;
	if (latched[slot] == VOX_NONE || now < latched_at[slot] || now - latched_at[slot] > TICKS_PER_MINUTE) {
		latched[slot] = Extended_Voice_Or(won ? VOX_KOTH_VICTORY : VOX_KOTH_DEFEAT, original);
		latched_at[slot] = now;
	}
	return(latched[slot]);
}
