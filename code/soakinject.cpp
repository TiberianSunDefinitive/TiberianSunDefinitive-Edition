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
#include "session.h"
#include "soakplan.h"
#include "unit.h"

#include <vector>


namespace {

SoakPlan Plan;

// [Soak] InjectFriendlyFire=yes: about half the orders are an attack on a unit of the player's own house or an ally,
// so a match with friendly fire off meets damage from allies through the ordinary event queue.
bool FireOnAllies = false;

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
}


void Soak_Inject_Events(void)
{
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
