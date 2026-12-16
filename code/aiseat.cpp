/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aiseat.h"

#include "aifix.h"
#include "gamemode.h"
#include "horde.h"
#include "house.h"
#include "houstype.h"
#include "_rules.h"
#include "rules.h"
#include "session.h"

namespace
{
	AISeat::Facts Facts_Of(HouseClass const * house)
	{
		AISeat::Facts facts{};
		facts.Definitive = AIFix::Active();
		facts.Seat = house->AISeat;
		facts.Human = house->Is_Human_Player() || house->IsObserver;
		facts.Campaign = Session.Type == GAME_NORMAL;
		facts.Horde = Horde::Is_Horde(house);
		facts.SoleSurvivor = !facts.Campaign && GameModes::Active().SoleSurvivor;
		facts.DiscArena = GameModes::Is_Arena_Active();
		facts.OrbitalDrop = GameModes::Is_Drop_Active();
		facts.HordeMode = Horde::Is_Active();
		return(facts);
	}
}

bool AIFix::New_Search(HouseClass const * house)
{
	return(house != NULL && AISeat::Search_Runs(Facts_Of(house), Rule->AIOverhaul.Search));
}

bool AIFix::New_Defence(HouseClass const * house)
{
	return(house != NULL && AISeat::Defence_Runs(Facts_Of(house), Rule->AIOverhaul.Defence));
}

bool AIFix::New_Attack(HouseClass const * house)
{
	return(house != NULL && AISeat::Attack_Runs(Facts_Of(house), Rule->AIOverhaul.Attack));
}

bool AIFix::New_Army(HouseClass const * house)
{
	return(New_Attack(house) && Rule->AIOverhaul.Army);
}

// learn-2431: stage 6, learning within a match.
bool AIFix::New_Learn(HouseClass const * house)
{
	return(New_Attack(house) && Rule->AIOverhaul.Learn);
}

// styles-2432 begin
bool AIFix::New_Styles(HouseClass const * house)
{
	return(house != NULL && Rule->Styles.Enabled && AISeat::Is_New_Computer(Facts_Of(house)));
}
// styles-2432 end

// --- tactics-2441 ---
bool AIFix::New_Powers(HouseClass const * house)
{
	return(house != NULL && Rule->Tactics.Powers && AISeat::Is_New_Computer(Facts_Of(house)));
}

bool AIFix::New_Retreat(HouseClass const * house)
{
	return(house != NULL && AISeat::Attack_Runs(Facts_Of(house), Rule->Tactics.Retreat));
}

bool AIFix::New_Faction_Tools(HouseClass const * house)
{
	return(house != NULL && AISeat::Attack_Runs(Facts_Of(house), Rule->Tactics.FactionTools));
}
// --- tactics-2441 ---

bool AIFix::Horde_Defender(HouseClass const * house)
{
	return(house != NULL && house->Class != NULL && !house->Class->IsMultiplayPassive && AISeat::Horde_Defender(Facts_Of(house)));
}

int AIFix::Initial_Seat(int forced)
{
	return(AISeat::Initial(Active(), Session.Type == GAME_NORMAL, forced));
}
