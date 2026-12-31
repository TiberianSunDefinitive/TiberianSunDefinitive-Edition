/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aichatterctl.h"

#include "_rules.h"
#include "aifix.h"
#include "aipersonality.h"
#include "aiprofilectl.h"
#include "aiseat.h"
#include "gamemode.h"
#include "globals.h"
#include "goptions.h"
#include "horde.h"
#include "house.h"
#include "houstype.h"
#include "msglist.h"
#include "options.h"
#include "rules.h"
#include "scenario.h"
#include "session.h"

#include <cstdio>


namespace
{
	AIChatter::MatchState State;

	bool Allows(HouseClass const * house)
	{
		if (!Options.AIChatter || Debug_Map) {
			return(false);
		}
		if (Rule == NULL || !Rule->Chatter.Enabled || !AIFix::Active()) {
			return(false);
		}
		if (Session.Type == GAME_NORMAL || Scen == NULL || Scen->Campaign != CAMPAIGN_NONE) {
			return(false);
		}
		if (house == NULL || house->Class == NULL || house->Class->IsMultiplayPassive) {
			return(false);
		}
		if (house->AISeat != AISeat::NEW || house->Is_Human_Player() || house->IsObserver) {
			return(false);
		}
		if (Horde::Is_Horde(house) || Horde::Is_Active()) {
			return(false);
		}
		if (GameModes::Is_Arena_Active() || GameModes::Is_Drop_Active() || GameModes::Active().SoleSurvivor) {
			return(false);
		}
		int const slot = (int)house->HeapID;
		return(slot >= 0 && slot < AIChatter::HOUSE_SLOTS);
	}

	unsigned Side_Bit(HouseClass const * house)
	{
		if (house != NULL && (house->ActLike == HOUSE_BAD || (house->Class != NULL && (house->Class->House == HOUSE_BAD || house->Class->Side == SIDE_NOD || _stricmp(house->Class->IniName, "Nod") == 0)))) {
			return(AIChatter::SIDE_NOD);
		}
		return(AIChatter::SIDE_GDI);
	}

	unsigned Style_Bit(HouseClass const * house)
	{
		int const idx = (int)house->Personality;
		if (idx >= 0 && idx < 6) {
			return(1u << idx);
		}
		return(AIChatter::STYLE_BALANCED);
	}

	AIChatter::MemoryHint Hint_From_Expect(AIProfile::Expectations const & exp)
	{
		if (exp.ExpectsAir) return(AIChatter::MEM_AIR);
		if (exp.ExpectsStealth) return(AIChatter::MEM_STEALTH);
		if (exp.ExpectsArtillery) return(AIChatter::MEM_ARTILLERY);
		if (exp.ExpectsRaid) return(AIChatter::MEM_RAID);
		if (exp.ExpectsEngineers) return(AIChatter::MEM_ENGINEER);
		if (exp.EarlyAttackMin > 0) return(AIChatter::MEM_RUSH);
		return(AIChatter::MEM_GENERAL);
	}

	void Emit(HouseClass const * house, AIChatter::Event ev, AIChatter::MemoryHint mem_hint, bool bypass_cooldown)
	{
		if (!Allows(house)) {
			return;
		}
		int const slot = (int)house->HeapID;
		char const * line = AIChatter::Pick_Line(
			State,
			Rule->Chatter,
			(int)Frame,
			slot,
			Side_Bit(house),
			Style_Bit(house),
			ev,
			mem_hint,
			bypass_cooldown);
		if (line == nullptr || line[0] == '\0') {
			return;
		}

		char const * raw_name = (char const *)house->IniName;
		char const * speaker = (raw_name != nullptr && raw_name[0] != '\0') ? raw_name : "Commander";

		char formatted[MAX_MESSAGE_LENGTH + 32];
		std::snprintf(formatted, sizeof(formatted), "[%s]: %s", speaker, line);

		int const timeout = std::max(TICKS_PER_SECOND * 6, int(Rule->MessageDelay * TICKS_PER_MINUTE));
		Session.Messages.Add_Message(
			NULL,
			0,
			formatted,
			house->Scheme,
			TextPrintType(TPF_6PT_GRAD | TPF_USE_GRAD_PAL | TPF_FULLSHADOW),
			timeout);
	}
}


void AIChatterControl::Reset(void)
{
	State.Reset();
}


std::function<void()> AIChatterControl::Keep(void)
{
	return(Keep_State(State));
}


void AIChatterControl::House_AI(HouseClass * house)
{
	if (!Allows(house) || house->IsDefeated) {
		return;
	}
	int const slot = (int)house->HeapID;

	// Staggered opening greeting early in the match.
	if (!State.OpeningSent[slot] && Frame >= (unsigned)(75 + slot * 45) && Frame < 900) {
		State.OpeningSent[slot] = true;
		AIProfile::Expectations exp;
		if (AIProfileControl::Peek_Expectations(house, exp) && exp.RemembersMatches > 0) {
			Emit(house, AIChatter::EV_OPENING_MEMORY, Hint_From_Expect(exp), false);
		} else {
			Emit(house, AIChatter::EV_OPENING, AIChatter::MEM_GENERAL, false);
		}
		return;
	}

	// Base under attack callout (only when actively attacked recently).
	if (house->State == STATE_ATTACKED && house->LATime > 0 && (int)Frame - house->LATime < 150) {
		Emit(house, AIChatter::EV_UNDER_ATTACK, AIChatter::MEM_GENERAL, false);
	}
}


void AIChatterControl::Notify(HouseClass const * house, AIChatter::Event ev, bool bypass_cooldown)
{
	Emit(house, ev, AIChatter::MEM_GENERAL, bypass_cooldown);
}


void AIChatterControl::Notify_Defeated(HouseClass const * defeated_house)
{
	if (defeated_house == NULL) {
		return;
	}
	if (Allows(defeated_house)) {
		int const slot = (int)defeated_house->HeapID;
		if (!State.DefeatSent[slot]) {
			State.DefeatSent[slot] = true;
			Emit(defeated_house, AIChatter::EV_DEFEAT, AIChatter::MEM_GENERAL, true);
		}
		return;
	}

	// If the local human player was defeated, let one surviving hostile AI commander deliver a victory taunt.
	if (PlayerPtr != NULL && defeated_house == PlayerPtr) {
		for (int i = 0; i < Houses.Count(); i++) {
			HouseClass const * h = Houses[i];
			if (Allows(h) && !h->IsDefeated && !h->Is_Ally(PlayerPtr)) {
				Emit(h, AIChatter::EV_VICTORY, AIChatter::MEM_GENERAL, true);
				break;
			}
		}
	}
}
