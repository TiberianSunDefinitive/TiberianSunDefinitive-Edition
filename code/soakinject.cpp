/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "soakinject.h"

#include "ccini.h"
#include "dbgprint.h"
#include "event.h"
#include "_map.h"
#include "foot.h"
#include "globals.h"
#include "house.h"
#include "target.h"
#include "infantry.h"
#include "queue.h"
#include "savemgr.h"
#include "session.h"
#include "soakplan.h"
#include "unit.h"

#include <string>
#include <vector>


namespace {

SoakPlan Plan;

// [Soak] InjectFriendlyFire=yes: about half the orders are an attack on a unit of the player's own house or an ally,
// so a match with friendly fire off meets damage from allies through the ordinary event queue.
bool FireOnAllies = false;

// What the copy does where a player would press a button. 0 and -1 stand for nothing.
struct ActionsType {
	int LeaveFrame = 0;
	int LoadFrame = 0;
	int VoteAgainst = -1;
	bool IsSpoiledForGood = false;
	SoakAnswerType Answer = SoakAnswerType::None;
};

ActionsType Actions;

constexpr long long ANSWER_AFTER_MS = 5000;


void Act_For_Player(void)
{
	if (Actions.LeaveFrame > 0 && Frame >= Actions.LeaveFrame) {
		Actions.LeaveFrame = 0;
		DebugString("[Soak] Leaving the match, frame %d\n", Frame);
		Queue_Exit();
	}
	if (Actions.LoadFrame > 0 && Frame >= Actions.LoadFrame) {
		Actions.LoadFrame = 0;
		bool const asked = SaveManager.Multiplayer_Load_Request(0);
		DebugString("[Soak] The load of the first save is %s, frame %d\n", asked ? "asked for" : "refused", Frame);
	}
}

}


void Soak_Inject_Configure(CCINIClass const & ini, int house)
{
	int const every = ini.Get_Int("Soak", "InjectEvery", 0);
	int const seed = ini.Get_Int("Soak", "InjectSeed", 1);
	Plan.Configure(every, static_cast<unsigned int>(seed), house);
	FireOnAllies = ini.Get_Bool("Soak", "InjectFriendlyFire", false);
	if (Plan.Enabled()) {
		DebugString("[Soak] Injecting an order about every %d frames, seed %d\n", every, seed);
	}

	Actions = ActionsType();
	Actions.LeaveFrame = ini.Get_Int("Soak", "LeaveFrame", 0);
	Actions.LoadFrame = ini.Get_Int("Soak", "LoadFrame", 0);
	Actions.VoteAgainst = ini.Get_Int("Soak", "VoteAgainst", -1);
	std::string const answer = ini.Get_String("Soak", "DesyncAnswer");
	if (answer == "continue") {
		Actions.Answer = SoakAnswerType::Continue;
	} else if (answer == "load") {
		Actions.Answer = SoakAnswerType::Load;
	} else if (answer == "quit") {
		Actions.Answer = SoakAnswerType::Quit;
	}
	int const spoil = ini.Get_Int("Soak", "DesyncFrame", 0);
	if (spoil > 0) {
		Session.ForceDesyncFrame = spoil;
	}
	Actions.IsSpoiledForGood = ini.Get_Bool("Soak", "DesyncStays", false);
}


SoakAnswerType Soak_Desync_Answer(long long standing_ms)
{
	if (standing_ms < ANSWER_AFTER_MS) {
		return(SoakAnswerType::None);
	}
	SoakAnswerType const answer = Actions.Answer;
	if (answer == SoakAnswerType::Load) {
		Actions.Answer = SoakAnswerType::None;
	}
	return(answer);
}


bool Soak_Desync_Stays(void)
{
	return(Actions.IsSpoiledForGood);
}


int Soak_Vote_Against(void)
{
	return(Actions.VoteAgainst);
}


void Soak_Inject_Events(void)
{
	if (PlayerPtr != NULL && (Session.Type == GAME_IPX || Session.Type == GAME_INTERNET)) {
		Act_For_Player();
	}

	// A skirmish takes orders only for the friendly fire runs, which compare two of them frame by frame.
	if (!Plan.Enabled() || PlayerPtr == NULL || Session.Type == GAME_NORMAL || (Session.Type == GAME_SKIRMISH && !FireOnAllies) || !Plan.Due(Frame)) {
		return;
	}

	std::vector<FootClass *> own;
	for (int index = 0; index < Units.Count(); index++) {
		UnitClass * unit = Units[index];
		if (unit != NULL && unit->IsActive && !unit->IsInLimbo && unit->House == PlayerPtr && unit->Strength > 0) {
			own.push_back(unit);
		}
	}
	for (int index = 0; index < Infantry.Count(); index++) {
		InfantryClass * soldier = Infantry[index];
		if (soldier != NULL && soldier->IsActive && !soldier->IsInLimbo && soldier->House == PlayerPtr && soldier->Strength > 0) {
			own.push_back(soldier);
		}
	}
	if (own.empty()) {
		return;
	}

	FootClass * foot = own[Plan.Next() % own.size()];
	if (FireOnAllies && Plan.Next() % 2u == 0) {
		std::vector<FootClass *> friends;
		for (int index = 0; index < Units.Count(); index++) {
			UnitClass * unit = Units[index];
			if (unit != NULL && unit != foot && unit->IsActive && !unit->IsInLimbo && unit->Strength > 0 && PlayerPtr->Is_Ally(unit->House)) {
				friends.push_back(unit);
			}
		}
		for (int index = 0; index < Infantry.Count(); index++) {
			InfantryClass * soldier = Infantry[index];
			if (soldier != NULL && soldier != foot && soldier->IsActive && !soldier->IsInLimbo && soldier->Strength > 0 && PlayerPtr->Is_Ally(soldier->House)) {
				friends.push_back(soldier);
			}
		}
		if (!friends.empty()) {
			FootClass * victim = friends[Plan.Next() % friends.size()];
			OutList.push_back(EventClass(PlayerPtr->HeapID, TargetClass(foot), MISSION_ATTACK, TargetClass(victim), TargetClass()));
			return;
		}
	}
	switch (Plan.Pick_Order()) {
		case 0: {
			Cell const here = foot->Get_Cell();
			int const dx = static_cast<int>(Plan.Next() % 17u) - 8;
			int const dy = static_cast<int>(Plan.Next() % 17u) - 8;
			Cell const there(here.X + dx, here.Y + dy);
			if (Map.In_Radar(there)) {
				OutList.push_back(EventClass(PlayerPtr->HeapID, TargetClass(foot), MISSION_MOVE, TargetClass(), TargetClass(there)));
			}
			break;
		}

		case 1:
			OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::SCATTER, TargetClass(foot)));
			break;

		default:
			OutList.push_back(EventClass(PlayerPtr->HeapID, EventClass::IDLE, TargetClass(foot)));
			break;
	}
}
