/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aipersonality.h"

#include "aitrig.h"
#include "ccrand.h"
#include "emember.h"
#include "globals.h"
#include "house.h"
#include "session.h"
#include "taskforc.h"
#include "teamtype.h"
#include "techtype.h"

#include <algorithm>

namespace
{
	AIPersonalityType const Styles[AIP_COUNT] = {
		//                                                                             delay cap  def  defense refs hate cost  raids  grid   paves  walls
		{"Balanced",    "Even mix of attack, defense and economy.",                     100, 100,  0,   1.0,    0,  100,   0,  false, false, false, false},
		{"Rusher",      "Attacks early and often with cheap forces. Thin defenses.",     55, 100, -1,   0.4,   -1,   40,  -1,  false, false, false, false},
		{"Turtle",      "Fortifies heavily and holds its base. Attacks late.",          140,  80,  2,   2.0,    0,  150,   0,  false, false, false, false},
		{"Guerrilla",   "Many small raids on harvesters and power plants.",              75, 130,  0,   0.7,    0,   70,  -1,  true,  false, false, false},
		{"Steamroller", "Builds its income, then attacks with large, costly forces.",   150, 160,  0,   1.0,    1,  130,   1,  false, false, false, false},
		{"Urbanist",    "Tidy, paved, walled base on a street grid. Rarely attacks.",       220,  60,  1,   1.3,    1,  250,   0,  false, true,  true,  true},
	};

	/// A team costing this much is neither cheap nor expensive.
	constexpr double TYPICAL_TEAM_COST = 3000.0;

	double Team_Cost(TeamTypeClass const * team)
	{
		if (team == NULL || team->TaskForce == NULL) {
			return(0.0);
		}
		double cost = 0.0;
		TaskForceClass const * force = team->TaskForce;
		for (int index = 0; index < force->ClassCount; index++) {
			if (force->Members[index].Class != NULL) {
				cost += (double)force->Members[index].Quantity * force->Members[index].Class->Raw_Cost();
			}
		}
		return(cost);
	}
}

AIPersonalityType const & AIPersonality::At(int index)
{
	if (index < 0 || index >= AIP_COUNT) {
		return(Styles[AIP_BALANCED]);
	}
	return(Styles[index]);
}

AIPersonalityType const & AIPersonality::Of(HouseClass const * house)
{
	if (house == NULL || Session.Type == GAME_NORMAL || house->IsHuman) {
		return(Styles[AIP_BALANCED]);
	}
	return(At(house->Personality));
}

char const * AIPersonality::Name(int choice)
{
	if (choice == AIP_RANDOM) {
		return("Random");
	}
	return(At(choice).Name);
}

char const * AIPersonality::Summary(int choice)
{
	if (choice == AIP_RANDOM) {
		return("A different style for each computer, picked when the match starts.");
	}
	return(At(choice).Summary);
}

int AIPersonality::Resolve(int seat_choice, int session_choice)
{
	int choice = seat_choice;
	if (choice < 0 || choice > AIP_RANDOM) {
		choice = session_choice;
	}
	if (choice == AIP_RANDOM) {
		return(Random_Pick(0, AIP_COUNT - 1));
	}
	if (choice < 0 || choice >= AIP_COUNT) {
		return(AIP_BALANCED);
	}
	return(choice);
}

int AIPersonality::Team_Delay(HouseClass const * house, int delay)
{
	return(std::max(1, delay * Of(house).TeamDelayPercent / 100));
}

int AIPersonality::Team_Cap(HouseClass const * house, int cap)
{
	return(std::max(1, cap * Of(house).TeamCapPercent / 100));
}

int AIPersonality::Max_Defense_Teams(HouseClass const * house, int teams)
{
	return(std::max(0, teams + Of(house).DefenseTeamBonus));
}

int AIPersonality::Hate_Delay(HouseClass const * house, int delay)
{
	return(delay * Of(house).HateDelayPercent / 100);
}

double AIPersonality::Trigger_Weight(HouseClass const * house, AITriggerTypeClass * trigger, double weight)
{
	AIPersonalityType const & style = Of(house);
	if (style.CostBias == 0 || trigger == NULL) {
		return(weight);
	}
	TeamTypeClass const * team = trigger->Get_First_TeamType();
	if (team == NULL || team->IsBaseDefense) {
		return(weight);
	}
	double cost = Team_Cost(team) + Team_Cost(trigger->Get_Second_TeamType());
	if (cost <= 0.0) {
		return(weight);
	}
	double ratio = cost / TYPICAL_TEAM_COST;
	if (style.CostBias < 0) {
		ratio = 1.0 / ratio;
	}
	/*
	**	The distribution keeps whole-number weights, so a team that qualified must not be
	**	scaled down to nothing.
	*/
	double scaled = weight * std::clamp(ratio, 0.35, 3.0);
	return(weight >= 1.0 ? std::max(1.0, scaled) : scaled);
}
