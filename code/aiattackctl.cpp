/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "aiattackctl.h"

#include "_rules.h"
#include "aiarmyctl.h"
#include "aiattack.h"
#include "aibase.h"
#include "aidefend.h"
#include "aifix.h"
#include "ailearnctl.h"	// learn-2431
#include "ailog.h"
#include "aimemory.h"
#include "aipersonality.h"
#include "aiprofilectl.h"	// profile-2440
#include "aiscoutctl.h"
#include "aitrig.h"
#include "aivision.h"
#include "computerlevel.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "houstype.h"
#include "infantry.h"
#include "infatype.h"
#include "rules.h"
#include "session.h"
#include "taskforc.h"
#include "team.h"
#include "teamtype.h"
#include "techno.h"
#include "techtype.h"
#include "unit.h"
#include "unittype.h"

#include <algorithm>
#include <cstdio>
#include <vector>

/*
 * Simulation code. Whole numbers only (the style's cost bias of AIPersonality::Trigger_Weight is the classic weighting,
 * kept as it is), no random numbers. Teams are walked in heap order, Units and Infantry in array order.
 */
namespace
{
	struct HouseState
	{
		AIAttack::Record Record;
		uint32_t Digest = 0;
		bool Dirty = false;
		int Pending = -1;	// the trigger of the pick running now (Note_Pick to Pick_Ran); never saved, never kept across frames
	};

	HouseState States[AIVision::HOUSE_SLOTS];

	HouseState * State_Of(HouseClass const * house)
	{
		if (house == NULL) {
			return(NULL);
		}
		int const slot = (int)house->HeapID;
		return(slot >= 0 && slot < AIVision::HOUSE_SLOTS ? &States[slot] : NULL);
	}

	AIAttack::Record & Edit(HouseState & state)
	{
		state.Dirty = true;
		return(state.Record);
	}

	AIAttack::Values Values_Now(void)
	{
		AIAttack::Values values = Rule->Attack;
		values.SpendLow = std::max(0, values.SpendLow);
		values.SpendHigh = std::max(values.SpendLow, values.SpendHigh);
		values.SpendFast = std::max(1, values.SpendFast);
		values.SpendHold = std::max(0, values.SpendHold);
		values.WeightUp = std::max(0, values.WeightUp);
		values.WeightDown = std::max(0, values.WeightDown);
		return(values);
	}

	int Team_Cost(TeamTypeClass const * team)
	{
		if (team == NULL || team->TaskForce == NULL) {
			return(0);
		}
		int cost = 0;
		TaskForceClass const * force = team->TaskForce;
		for (int index = 0; index < force->ClassCount; index++) {
			if (force->Members[index].Class != NULL) {
				cost += force->Members[index].Quantity * force->Members[index].Class->Raw_Cost();
			}
		}
		return(cost);
	}

	bool Is_Attack_Team(TeamClass const * team)
	{
		return(team != NULL && team->Class != NULL && !team->Class->IsBaseDefense && !AIScoutControl::Is_Scout_Team(team));
	}

	char const * Trigger_Name(int index)
	{
		return(index >= 0 && index < AITriggerTypes.Count() && AITriggerTypes[index] != NULL ? AITriggerTypes[index]->Name() : "none");
	}

	char const * Deadline_Name(int how)
	{
		switch (how) {
			case AIAttack::DEADLINE_SENT_BEFORE: return("sent_before");
			case AIAttack::DEADLINE_TEAMS: return("teams");
			case AIAttack::DEADLINE_FORCE: return("search_in_force");
			case AIAttack::DEADLINE_NOTHING: return("nothing");
			case AIAttack::DEADLINE_LATE_START: return("late_start");
			default: return("none");
		}
	}

	// May the unit go in a search in force? An armed ground unit or soldier of the house in no team, not in the base
	// defence's group, with no other job (harvesting, deploying, engineering) and not holding a hill.
	bool Joins_Force(FootClass const * foot, HouseClass const * house)
	{
		if (foot == NULL || foot->House != house || !foot->IsActive || foot->IsInLimbo || foot->Strength <= 0 || foot->Team != NULL
			|| foot->IsHoldingHill || !foot->Is_Weapon_Equipped() || foot->TClass->DeploysInto != NULL || AIDefend::Is_Defending(foot)) {
			return(false);
		}
		if (foot->RTTI == RTTI_UNIT) {
			UnitTypeClass const * type = static_cast<UnitClass const *>(foot)->Class;
			return(!type->IsToHarvest && !type->IsToVeinHarvest && !type->IsDeployToFire);
		}
		InfantryTypeClass const * type = static_cast<InfantryClass const *>(foot)->Class;
		return(!type->IsEngineer && !type->IsAgent && !type->IsThief && !type->IsCapture);
	}

	// The deadline came with no attack sent: the attack teams still forming leave together; with none, the free army goes
	// to hunt, which for a new house means the search's goal (the found base nearest home, else the best guess).
	void Act_Deadline(HouseClass * house, HouseState & state)
	{
		AIAttack::Record & record = Edit(state);
		int teams = 0;
		int members = 0;
		for (int index = 0; index < Teams.Count(); index++) {
			TeamClass * team = Teams[index];
			if (team == NULL || team->House != house || !Is_Attack_Team(team) || team->IsMoving || team->Total <= 0) {
				continue;
			}
			team->Force_Active();
			teams++;
			members += team->Total;
		}
		if (teams > 0) {
			AIArmyControl::Deadline(house);	// The army at home, or the one these teams make now, leaves at once (stage 4).
		}
		int units = 0;
		if (teams == 0) {
			auto send = [&](FootClass * foot) {
				if (Joins_Force(foot, house)) {
					foot->Assign_Target(NULL);
					foot->Assign_Mission(MISSION_HUNT);
					units++;
				}
			};
			for (int index = 0; index < Units.Count(); index++) {
				send(Units[index]);
			}
			for (int index = 0; index < Infantry.Count(); index++) {
				send(Infantry[index]);
			}
		}
		record.DeadlineAt = Frame;
		record.DeadlineHow = teams > 0 ? AIAttack::DEADLINE_TEAMS : (units > 0 ? AIAttack::DEADLINE_FORCE : AIAttack::DEADLINE_NOTHING);
		AI_Log(house, "FIRSTWAVE_DEADLINE how=%s deadline=%d teams=%d members=%d units=%d defence_teams=%d min=%d", Deadline_Name(record.DeadlineHow), record.Deadline,
			teams, members, units, house->BaseDefenseTeamCount, Rule->MinimumAIDefensiveTeams[house->Difficulty]);
	}

	// The ATCK record of the memory block.
	void Write_Record(HouseClass const * house, AIBlock::Writer & out)
	{
		HouseState const * state = State_Of(house);
		AIAttack::Write(state != NULL ? state->Record : AIAttack::Record{}, out);
	}

	void Read_Record(HouseClass * house, AIBlock::Reader & in)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			AIAttack::Read(state->Record, in);
			state->Dirty = true;
			state->Pending = -1;
		}
	}

	void Clear_Record(HouseClass * house)
	{
		HouseState * state = State_Of(house);
		if (state != NULL) {
			*state = HouseState{};
		}
	}

	uint32_t Digest_Record(HouseClass const * house)
	{
		HouseState * state = State_Of(house);
		if (state == NULL) {
			return(0);
		}
		if (state->Dirty) {
			state->Digest = AIAttack::Digest(state->Record);
			state->Dirty = false;
		}
		return(state->Digest);
	}

	bool const Registered = AIMemory::Register({ AIBlock::Tag('A', 'T', 'C', 'K'), Write_Record, Read_Record, Clear_Record, Digest_Record });
}


bool AIAttackControl::Runs(HouseClass const * house)
{
	return(Registered && State_Of(house) != NULL && AIFix::New_Attack(house));
}


bool AIAttackControl::Factory_Idle(HouseClass const * house)
{
	if (house == NULL) {
		return(false);
	}
	bool const units = house->UnitFactories > 0 && house->Fetch_Factory(RTTI_UNIT) == NULL;
	bool const infantry = house->InfantryFactories > 0 && house->Fetch_Factory(RTTI_INFANTRY) == NULL;
	return(units || infantry);
}


int AIAttackControl::Deadline_Ahead(HouseClass const * house)
{
	HouseState const * state = State_Of(house);
	if (state == NULL || !Runs(house) || state->Record.DeadlineAt >= 0) {
		return(-1);
	}
	return(state->Record.Deadline);
}


int AIAttackControl::Low_Money(HouseClass const * house)
{
	HouseState const * state = State_Of(house);
	return(state != NULL && Runs(house) ? state->Record.LowMoney : -1);
}


void AIAttackControl::House_AI(HouseClass * house)
{
	if (house == NULL || house->IsDefeated || !Runs(house)) {
		return;
	}
	HouseState & state = *State_Of(house);
	AIAttack::Values const values = Values_Now();

	if (state.Record.StartMoney < 0) {
		AIAttack::Record & record = Edit(state);
		record.StartMoney = house->Available_Money();
		record.LowMoney = AIAttack::Next_Low(-1, record.StartMoney);
		record.LastPick = Frame;
		AI_Log(house, "ATTACK begin start_money=%d", record.StartMoney);
		// A record that starts after the match's first frame (a takeover, a seat that did not return after a network
		// reload, an older save) has no first wave.
		if (!AIAttack::First_Wave_Applies(Frame)) {
			AIAttack::Skip_First_Wave(record, Frame);
			AI_Log(house, "FIRSTWAVE skipped why=late_start at=%d style=%s level=%s", Frame, AIPersonality::Of(house).Name,
				Computer_Level_Name(Computer_Level(house->Difficulty)));
		}
	}

	// The deadline counts from the first frame without an opening truce (Siege: the end of the truce).
	if (state.Record.CountFrom < 0 && state.Record.DeadlineHow != AIAttack::DEADLINE_LATE_START && !GameModes::Truce_Active()) {
		AIAttack::Record & record = Edit(state);
		record.CountFrom = Frame;
		record.Deadline = AIAttack::Deadline_Frame(Frame, house->Personality, (int)Computer_Level(house->Difficulty), values);
		AI_Log(house, "FIRSTWAVE deadline=%d from=%d style=%s level=%s", record.Deadline, record.CountFrom, AIPersonality::Of(house).Name,
			Computer_Level_Name(Computer_Level(house->Difficulty)));
	}

	// Money sitting idle brings the next team pick forward. Spare money is what lies above the fewest credits the house
	// has held so far, so the start money (the Hard gift) never counts and money that piles up later does.
	int const money = house->Available_Money();
	int const low = AIAttack::Next_Low(state.Record.LowMoney, money);
	if (low != state.Record.LowMoney) {
		Edit(state).LowMoney = low;
	}
	int const spare = AIAttack::Spare(state.Record, money);
	bool const idle = Factory_Idle(house);
	int const rich_since = state.Record.RichSince;
	AIAttack::Record probe;	// only RichSince is read and written: no copy of the record's lists each frame
	probe.RichSince = rich_since;
	AIAttack::Note_Rich(probe, Frame, spare, values.SpendLow, idle);
	if (probe.RichSince != rich_since) {
		Edit(state).RichSince = probe.RichSince;
	}
	if (house->Team_Time_Left() > 0) {
		int const normal = AIPersonality::Team_Delay(house, Rule->TeamDelays[house->Difficulty]);
		int const delay = AIAttack::Spend_Delay(spare, normal, values.SpendLow, values.SpendHigh, values.SpendFast);
		if (delay < normal && AIAttack::Pick_Due(state.Record, Frame, delay, values.SpendHold)) {
			AIAttack::Record & record = Edit(state);
			record.Sooner++;
			AI_Log(house, "SPENDPICK spare=%d low=%d delay=%d normal=%d since=%d last=%d left=%d", spare, record.LowMoney, delay, normal, record.RichSince,
				record.LastPick, house->Team_Time_Left());
			house->Team_Time_Now();
		}
	}

	if (AIAttack::Deadline_Due(state.Record, Frame)) {
		Act_Deadline(house, state);
	}
}


void AIAttackControl::Note_Pick(HouseClass const * house, int trigger)
{
	HouseState * state = State_Of(house);
	if (state != NULL) {
		state->Pending = trigger;
	}
}


void AIAttackControl::Team_Made(HouseClass * house, TeamClass * team)
{
	HouseState * state = State_Of(house);
	if (state == NULL || team == NULL) {
		return;
	}
	AI_Log_Team_Made(house, team, Trigger_Name(state->Pending));
	AILearnControl::Pick_Made(house, state->Pending);	// learn-2431: a LEARNPICK line when learning moved the weight
	if (!Runs(house)) {
		return;
	}
	AIAttack::Record & record = Edit(*state);
	AIAttack::Team entry;
	entry.Id = record.NextKey++;
	team->AttackKey = entry.Id;
	entry.Trigger = state->Pending;
	entry.Made = Frame;
	entry.Attack = Is_Attack_Team(team);
	AIAttack::Add_Team(record, entry);
}


void AIAttackControl::Pick_Ran(HouseClass * house)
{
	HouseState * state = State_Of(house);
	if (state == NULL) {
		return;
	}
	state->Pending = -1;
	if (Runs(house)) {
		Edit(*state).LastPick = Frame;
	}
}


void AIAttackControl::Team_Sent(TeamClass const * team)
{
	if (team == NULL || team->House == NULL) {
		return;
	}
	HouseClass * house = team->House;
	AI_Log_Team_Sent(team, Is_Attack_Team(team));
	if (!Runs(house)) {
		return;
	}
	// learn-2431: an attack team that leaves without a stage 4 army is a wave for the fading of what was learned.
	if (Is_Attack_Team(team) && !AIArmyControl::Runs(house)) {
		AILearnControl::Wave_Sent(house);
	}
	HouseState & state = *State_Of(house);
	int const at = AIAttack::Find_Team(state.Record, team->AttackKey);
	if (at >= 0 && state.Record.Teams[at].Sent < 0) {
		AIAttack::Team & entry = Edit(state).Teams[at];
		entry.Sent = Frame;
		entry.Size = team->Total;
	}
	// The first attack team to leave, kept in the record or not, ends the deadline's hold over the defence-team lock.
	if (Is_Attack_Team(team) && state.Record.FirstSent < 0) {
		AIAttack::Record & record = Edit(state);
		record.FirstSent = Frame;
		if (record.DeadlineAt < 0) {
			record.DeadlineAt = Frame;
			record.DeadlineHow = AIAttack::DEADLINE_SENT_BEFORE;
			AI_Log(house, "FIRSTWAVE_DEADLINE how=%s deadline=%d team=%s size=%d", Deadline_Name(record.DeadlineHow), record.Deadline,
				team->Class->Name(), team->Total);
		} else if (record.DeadlineHow != AIAttack::DEADLINE_LATE_START) {
			// The deadline acted with no attack sent; this first attack team gives the defence-team lock back to stage 2.
			AI_Log(house, "FIRSTWAVE_LEFT team=%s size=%d deadline=%d how=%s lock=stage2", team->Class->Name(), team->Total, record.Deadline,
				Deadline_Name(record.DeadlineHow));
		}
	}
}


bool AIAttackControl::Team_Ended(TeamClass const * team)
{
	if (team == NULL || team->House == NULL || !Runs(team->House)) {
		return(false);
	}
	HouseClass * house = team->House;
	HouseState & state = *State_Of(house);
	int const at = AIAttack::Find_Team(state.Record, team->AttackKey);
	if (at < 0) {
		return(true);
	}
	// A team cleared away with its scenario (the frame counter already behind its making) teaches nothing: the last
	// match's endings must not leak into the next.
	if (Frame <= 0 || Frame < state.Record.Teams[at].Made) {
		return(true);
	}
	AIAttack::Team const entry = state.Record.Teams[at];
	AIAttack::Record & record = Edit(state);
	record.Teams.erase(record.Teams.begin() + at);

	// Only a team that left teaches its trigger anything, and only a trigger the house's level could have sprung.
	if (entry.Sent < 0 || entry.Trigger < 0 || entry.Trigger >= AITriggerTypes.Count() || AITriggerTypes[entry.Trigger] == NULL) {
		return(true);
	}
	AITriggerTypeClass const * trigger = AITriggerTypes[entry.Trigger];
	if (AIFix::Trigger_Credit_By_Level() && !trigger->Is_Enabled_For_Level(house)) {
		return(true);
	}
	AIAttack::Values const values = Values_Now();
	int const start = trigger->Get_Start_Weight();
	int const before = AIAttack::Weight_Of(record, entry.Trigger, start);
	int const verdict = AIAttack::Verdict(entry.Destroyed, entry.Lost);
	int const after = AIAttack::Next_Weight(before, verdict, values.WeightUp, values.WeightDown, trigger->Get_Min_Weight(), trigger->Get_Max_Weight());
	AIAttack::Set_Weight(record, entry.Trigger, after, start);
	AI_Log_Weight(house, trigger->Name(), before, after, verdict > 0 ? "success" : (verdict < 0 ? "failure" : "even"), entry.Destroyed,
		entry.Lost, team->Class != NULL ? team->Class->Name() : "?", Frame - entry.Made);
	return(true);
}


void AIAttackControl::Note_Kill(TechnoClass const * victim, TechnoClass const * source)
{
	AILearnControl::Note_Kill(victim, source);	// learn-2431: what killed the units of a "new" house
	AIProfileControl::Note_Kill(victim, source);	// profile-2440: early own-harvester raids before minute 10
	if (victim == NULL || victim->House == NULL || victim->TClass == NULL) {
		return;
	}
	int const value = victim->TClass->Cost_Of(victim->House);
	if (value <= 0) {
		return;
	}
	if (victim->Is_Foot()) {
		TeamClass const * team = static_cast<FootClass const *>(victim)->Team;
		if (team != NULL && team->House == victim->House && Runs(victim->House)) {
			HouseState & state = *State_Of(victim->House);
			int const at = AIAttack::Find_Team(state.Record, team->AttackKey);
			if (at >= 0) {
				Edit(state).Teams[at].Lost += value;
			}
		}
	}
	if (source != NULL && source->House != NULL && source->Is_Foot()
		&& AIBase::Active_Enemy_Owner(source->House->Is_Ally(victim->House), victim->House->Class != NULL && victim->House->Class->IsMultiplayPassive, Session.Type == GAME_NORMAL)) {
		TeamClass const * team = static_cast<FootClass const *>(source)->Team;
		if (team != NULL && team->House == source->House && Runs(source->House)) {
			HouseState & state = *State_Of(source->House);
			int const at = AIAttack::Find_Team(state.Record, team->AttackKey);
			if (at >= 0) {
				Edit(state).Teams[at].Destroyed += value;
			}
		}
	}
}


unsigned AIAttackControl::Pick_Weight(HouseClass const * house, AITriggerTypeClass * trigger, int index, unsigned classic, bool * cheap)
{
	if (cheap != nullptr) {
		*cheap = false;
	}
	if (trigger == NULL || !Runs(house)) {
		return(classic);
	}
	HouseState const & state = *State_Of(house);
	int const own = AIAttack::Weight_Of(state.Record, index, trigger->Get_Start_Weight());
	// learn-2431: the data value times the evidence factor of what killed its units, plus stage 3's offset.
	int const learned = AILearnControl::Weight(house, trigger, index, own);
	int weight = (int)AIPersonality::Trigger_Weight(house, trigger, (double)learned);
	weight = AIProfileControl::Pick_Weight(house, trigger, weight);	// profile-2440: gentle pre-sighting dual-use nudge
	TeamTypeClass const * one = trigger->Get_First_TeamType();
	bool const attack = !trigger->Is_Base_Defense_Pick();
	int const cost = Team_Cost(one) + Team_Cost(trigger->Get_Second_TeamType());
	int const spare = AIAttack::Spare(state.Record, const_cast<HouseClass *>(house)->Available_Money());
	int const full = weight;
	weight = AIAttack::Cheap_Weight(weight, cost, attack, spare, Values_Now());
	if (cheap != nullptr) {
		*cheap = weight != full;
	}
	return((unsigned)std::max(0, weight));
}


// learn-2431: the per-draw factors of stage 6 need every drawable trigger's own weight first.
int AIAttackControl::Own_Weight(HouseClass const * house, AITriggerTypeClass const * trigger, int index)
{
	if (trigger == NULL) {
		return(0);
	}
	if (!Runs(house)) {
		return(trigger->Get_Start_Weight());
	}
	return(AIAttack::Weight_Of(State_Of(house)->Record, index, trigger->Get_Start_Weight()));
}


bool AIAttackControl::Lock_Off(HouseClass const * house)
{
	if (!Runs(house)) {
		return(false);
	}
	return(AIAttack::Lock_Off(State_Of(house)->Record, Frame));
}


void AIAttackControl::Summary(HouseClass const * house, char * buffer, int size)
{
	if (buffer == NULL || size <= 0) {
		return;
	}
	buffer[0] = '\0';
	if (!Runs(house)) {
		return;
	}
	AIAttack::Record const & record = State_Of(house)->Record;
	std::snprintf(buffer, (size_t)size, "sooner=%d deadline=%d deadline_how=%s first_sent=%d weights_changed=%d start_money=%d low_money=%d",
		record.Sooner, record.Deadline, Deadline_Name(record.DeadlineHow), record.FirstSent, (int)record.Weights.size(), record.StartMoney,
		record.LowMoney);
}
