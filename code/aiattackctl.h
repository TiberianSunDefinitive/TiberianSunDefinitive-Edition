/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

class AITriggerTypeClass;
class FootClass;
class HouseClass;
class TeamClass;
class TechnoClass;

/*
 * The engine side of stage 3, bigger and sooner attacks (rules in aiattack.h): keeps each "new" computer house's ATCK
 * record of the memory block, which goes into the frame check. Simulation code: whole numbers, no random numbers, game
 * state only. A classic house never changes here; the log calls in ailog.h write its lines alike.
 */
namespace AIAttackControl
{
	/// Does stage 3 run for the house: AIFix::New_Attack and a memory slot?
	bool Runs(HouseClass const * house);

	/// Every frame for every house, before HouseClass::AI's team pick: the start money and the fewest credits held, the deadline count, a pick
	/// brought forward by idle money, the first-wave deadline.
	void House_AI(HouseClass * house);

	/// The trigger the house's team pick drew, by its index in AITriggerTypes (-1 none). TeamTypeClass::Suggested_New_Team.
	void Note_Pick(HouseClass const * house, int trigger);

	/// The team pick of HouseClass::AI made team (NULL when Create_One_Of made none): it remembers the trigger.
	void Team_Made(HouseClass * house, TeamClass * team);

	/// The team pick of HouseClass::AI ran (its timer ran out).
	void Pick_Ran(HouseClass * house);

	/// A team left (TeamClass::Flag_Into_Action).
	void Team_Sent(TeamClass const * team);

	/// A team is ending (TeamClass's destructor). True when its house is "new": its own trigger was credited here and the
	/// classic credit of every trigger with its type must not run.
	bool Team_Ended(TeamClass const * team);

	/// victim is recorded as killed by source (TechnoClass::Record_The_Kill): the value a team destroyed or lost.
	void Note_Kill(TechnoClass const * victim, TechnoClass const * source);

	/// The weight of a trigger in a new house's draw (index in AITriggerTypes): its own weight, the style's cost bias and the
	/// cheap-team weight when rich. classic: the weight a classic house would use, returned unchanged for any other house.
	/// cheap, when given, is set when the cheap-team weight lowered it.
	unsigned Pick_Weight(HouseClass const * house, AITriggerTypeClass * trigger, int index, unsigned classic, bool * cheap = nullptr);

	/// learn-2431: stage 3's own weight of a trigger for the house (the data value and the result offset); the data value
	/// for a house where stage 3 does not run. Read only.
	int Own_Weight(HouseClass const * house, AITriggerTypeClass const * trigger, int index);

	/// Does the house's first-wave deadline outrank the defence-team lock now (AIDefend::Attacks_Locked)? From the deadline
	/// until the first attack team left, and never for a record that started after the match's first frame (aiattack.h).
	bool Lock_Off(HouseClass const * house);

	/// Does a war factory or barracks of the house stand idle (owned, nothing in production)? Read only.
	bool Factory_Idle(HouseClass const * house);

	/// The fewest credits the house has held since its attack pass first ran (spare money lies above it), -1 when it has
	/// none. Read only.
	int Low_Money(HouseClass const * house);

	/// The frame of the house's first-wave deadline while it is still ahead, -1 when it acted or there is none. Read only.
	int Deadline_Ahead(HouseClass const * house);

	/// The ATTACKSUM part of a new house's match summary: picks brought forward, the deadline; "" for any other house.
	void Summary(HouseClass const * house, char * buffer, int size);
}
