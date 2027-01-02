/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Stage 3 of the computer player: spending through team picks, the learning signal, the first-wave deadline, the record.

#include "aiattack.h"
#include "aibase.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}


int main(void)
{
	using namespace AIAttack;
	Values const values;

	// Spending through team picks: no change at 2,000 spare, every 225 frames at 8,000 or more, a straight line between.
	Check(Spend_Delay(0, 3375, 2000, 8000, 225) == 3375 && Spend_Delay(2000, 3375, 2000, 8000, 225) == 3375, "no change at 2,000 spare or less");
	Check(Spend_Delay(8000, 3375, 2000, 8000, 225) == 225 && Spend_Delay(50000, 3375, 2000, 8000, 225) == 225, "a pick every 225 frames at 8,000 or more");
	Check(Spend_Delay(5000, 3375, 2000, 8000, 225) == 3375 - (3375 - 225) / 2, "half way between at 5,000");
	Check(Spend_Delay(5000, 200, 2000, 8000, 225) == 200, "never longer than the normal delay");
	Check(Spend_Delay(-15000, 5400, 2000, 8000, 225) == 5400, "money below the start changes nothing");

	// Spare money lies above the fewest credits held so far (a running minimum), not above the start.
	Record money;
	Check(Spare(money, 25000) == 0, "no minimum yet: nothing is spare");
	money.LowMoney = Next_Low(-1, 25000);
	Check(money.LowMoney == 25000 && Spare(money, 25000) == 0, "the Hard gift at the start is not spare");
	money.LowMoney = Next_Low(money.LowMoney, 2300);
	Check(money.LowMoney == 2300 && Spare(money, 2300) == 0, "spending lowers the minimum");
	money.LowMoney = Next_Low(money.LowMoney, 14700);
	Check(money.LowMoney == 2300 && Spare(money, 14700) == 12400, "money that piles up later is spare");
	Check(Spend_Delay(Spare(money, 14700), 3375, 2000, 8000, 225) == 225, "and brings the picks forward");
	Check(Next_Low(500, -40) == 0 && Spare(money, 1000) == 0, "never below zero");

	Record record;
	record.LastPick = 1000;
	Note_Rich(record, 1100, 3000, 2000, true);
	Check(record.RichSince == 1100, "spare above the line with a factory idle starts the span");
	Note_Rich(record, 1200, 3500, 2000, true);
	Check(record.RichSince == 1100, "the span goes on while it holds");
	Check(!Pick_Due(record, 1200, 100, 150), "not due before the span has held long enough");
	Check(Pick_Due(record, 1250, 250, 150), "due once the span held and the delay since the last pick passed");
	Check(!Pick_Due(record, 1250, 251, 150), "not due before the delay since the last pick");
	Note_Rich(record, 1300, 3500, 2000, false);
	Check(record.RichSince == -1 && !Pick_Due(record, 5000, 0, 0), "a busy factory ends the span");
	Note_Rich(record, 1400, 2000, 2000, true);
	Check(record.RichSince == -1, "2,000 spare is not above the line");

	// Cheap teams weighed down when rich.
	Check(Cheap_Weight(40, 1000, true, 8000, values) == 10, "a cheap attack team keeps a quarter of its weight when rich");
	Check(Cheap_Weight(40, 1000, true, 7999, values) == 40, "not below the rich line");
	Check(Cheap_Weight(40, 2000, true, 9000, values) == 40, "a team of 2,000 credits is not cheap");
	Check(Cheap_Weight(40, 1000, false, 9000, values) == 40, "a defence team is never weighed down");
	Check(Cheap_Weight(2, 500, true, 9000, values) == 1, "a weight of 1 or more stays at least 1");

	// The learning signal: value destroyed against value lost, whole numbers, within the trigger's bounds.
	Check(Verdict(1500, 800) == 1 && Verdict(800, 1500) == -1 && Verdict(0, 0) == 0 && Verdict(700, 700) == 0, "the verdict of a team");
	Check(Next_Weight(40, 1, 5, 5, 10, 70) == 45 && Next_Weight(40, -1, 5, 5, 10, 70) == 35 && Next_Weight(40, 0, 5, 5, 10, 70) == 40,
		"a success adds, a failure takes away, even changes nothing");
	Check(Next_Weight(68, 1, 5, 5, 10, 70) == 70 && Next_Weight(12, -1, 5, 5, 10, 70) == 10, "the weight stays within its bounds");
	Check(Next_Weight(60, -1, 5, 5, 60, 60) == 60, "a trigger with equal bounds never moves");
	Check(Next_Weight(40, -1, 5, 5, 10, 70) == 35 && Next_Weight(35, -1, 5, 5, 10, 70) == 30, "no track-record term: each failure costs the same");

	Record weights;
	Check(Weight_Of(weights, 7, 40) == 40, "an untouched trigger has its start weight");
	Set_Weight(weights, 7, 45, 40);
	Set_Weight(weights, 3, 20, 30);
	Set_Weight(weights, 12, 50, 50);
	Check(weights.Weights.size() == 2 && weights.Weights[0].Trigger == 3 && weights.Weights[1].Trigger == 7, "entries kept in trigger order, differences only");
	Check(Weight_Of(weights, 7, 40) == 45 && Weight_Of(weights, 3, 30) == 20 && Weight_Of(weights, 12, 50) == 50, "the house's own weights");
	Set_Weight(weights, 7, 40, 40);
	Check(weights.Weights.size() == 1 && Weight_Of(weights, 7, 40) == 40, "back at the start, the entry goes");

	// The first-wave deadline per style and level.
	Check(Deadline_Frame(0, 4, 2, values) == 11000, "Hard Steamroller: 11,000 (the tuning pass, from 10,000)");
	Check(Deadline_Frame(0, 4, 0, values) == 27500, "Easy Steamroller: 250 percent");
	Check(Deadline_Frame(0, 1, 2, values) == 6000, "Hard Rusher: 6,000");
	Check(Deadline_Frame(9000, 1, 2, values) == 15000, "it counts from the end of a truce");
	Check(Deadline_Frame(0, 99, 99, values) == Deadline_Frame(0, STYLES - 1, LEVELS - 1, values), "out of range style and level are clamped");

	// The deadline applies only to a record that started with the match.
	Check(First_Wave_Applies(0) && !First_Wave_Applies(1) && !First_Wave_Applies(9000), "the first wave applies only to a record begun at frame 0");
	Record wave;
	wave.StartMoney = 25000;
	wave.CountFrom = 0;
	wave.Deadline = 12000;
	Check(!Deadline_Due(wave, 11999) && !Lock_Off(wave, 11999), "before the deadline: not due, the lock holds");
	Check(Deadline_Due(wave, 12000) && Lock_Off(wave, 12000), "at the deadline with nothing sent: due, the lock is off");
	wave.DeadlineAt = 12000;
	wave.DeadlineHow = DEADLINE_TEAMS;
	Check(!Deadline_Due(wave, 12001) && Lock_Off(wave, 12001), "it acts once; the lock stays off until an attack team left");
	wave.FirstSent = 12050;
	Check(!Lock_Off(wave, 12050) && !Lock_Off(wave, 30000), "after the first attack team left the stage-2 lock governs again");
	Record early;
	early.Deadline = 12000;
	early.DeadlineAt = 10440;
	early.DeadlineHow = DEADLINE_SENT_BEFORE;
	early.FirstSent = 10440;
	Check(!Deadline_Due(early, 12000) && !Lock_Off(early, 12000), "an attack sent before the deadline: nothing due, the lock untouched");
	Record late;
	late.StartMoney = 9000;
	late.CountFrom = 3000;
	late.Deadline = 15000;
	Skip_First_Wave(late, 3001);
	Check(late.Deadline == -1 && late.CountFrom == -1 && late.DeadlineAt == 3001 && late.DeadlineHow == DEADLINE_LATE_START, "a late record: not applicable at once");
	Check(!Deadline_Due(late, 15000) && !Deadline_Due(late, 100000) && !Lock_Off(late, 15000) && !Lock_Off(late, 100000),
		"a late record: the deadline never acts and never lifts the lock");
	late.Deadline = 15000;	// even with a deadline somehow set, a late start never lifts the lock
	Check(!Lock_Off(late, 20000), "late_start outranks a stray deadline");

	// Teams and the record.
	Record teams;
	Team team;
	team.Id = 100;
	team.Trigger = 4;
	Add_Team(teams, team);
	team.Id = 101;
	Add_Team(teams, team);
	Check(Find_Team(teams, 101) == 1 && Find_Team(teams, 5) == -1, "teams are found by ID");
	for (int index = 0; index < MAX_TEAMS + 3; index++) {
		team.Id = 200 + index;
		Add_Team(teams, team);
	}
	Check((int)teams.Teams.size() == MAX_TEAMS && Find_Team(teams, 100) == -1, "the oldest entry makes room");

	Check(Median({}) == -1 && Median({ 4 }) == 4 && Median({ 6, 2, 4 }) == 4 && Median({ 2, 8, 4, 6 }) == 5 && Median({ 3, 8 }) == 5, "the median (the two middles averaged, rounded down)");

	Record full;
	Check(Digest(full) == 0, "an empty record digests to 0");
	full.StartMoney = 25000;
	full.LowMoney = 2300;
	full.CountFrom = 0;
	full.Deadline = 12000;
	full.DeadlineAt = 12000;
	full.DeadlineHow = DEADLINE_FORCE;
	full.FirstSent = 12010;
	full.LastPick = 11800;
	full.RichSince = 11000;
	full.Sooner = 3;
	Set_Weight(full, 9, 55, 50);
	Team member;
	member.Id = 77;
	member.Trigger = 9;
	member.Made = 400;
	member.Sent = 900;
	member.Size = 6;
	member.Destroyed = 2400;
	member.Lost = 800;
	member.Attack = true;
	Add_Team(full, member);
	AIBlock::Writer out;
	Write(full, out);
	AIBlock::Reader in(out.Bytes.data(), out.Bytes.size());
	Record back;
	bool const read = Read(back, in);
	Check(read && in.At_End(), "the record reads back what was written");
	Check(back.StartMoney == 25000 && back.LowMoney == 2300 && back.Deadline == 12000 && back.DeadlineHow == DEADLINE_FORCE && back.Sooner == 3 && back.RichSince == 11000,
		"its fields come back");
	Check(back.Weights.size() == 1 && back.Weights[0].Value == 55 && back.Teams.size() == 1 && back.Teams[0].Destroyed == 2400 &&
		back.Teams[0].Attack, "its weights and teams come back");
	Check(Digest(back) == Digest(full) && Digest(full) != 0, "the digest is a function of the contents");
	back.Teams[0].Lost++;
	Check(Digest(back) != Digest(full), "a change shows in the digest");
	AIBlock::Reader cut(out.Bytes.data(), out.Bytes.size() - 4);
	Record broken;
	Check(!Read(broken, cut) && Empty(broken), "a short record loads empty");
	AIBlock::Writer later;
	later.Put(RECORD_VERSION + 1);
	for (size_t at = 4; at < out.Bytes.size(); at++) {
		later.Bytes.push_back(out.Bytes[at]);
	}
	AIBlock::Reader unknown(later.Bytes.data(), later.Bytes.size());
	Check(!Read(broken, unknown) && Empty(broken), "a record of an unknown version loads empty");
	// A version 1 record (no LowMoney after StartMoney) still loads, its start money as the minimum.
	AIBlock::Writer older;
	older.Put(1);
	for (size_t at = 4; at < out.Bytes.size(); at++) {
		if (at < 8 || at >= 12) {
			older.Bytes.push_back(out.Bytes[at]);
		}
	}
	AIBlock::Reader first(older.Bytes.data(), older.Bytes.size());
	Record one;
	Check(Read(one, first) && first.At_End() && one.StartMoney == 25000 && one.LowMoney == 25000 && one.Deadline == 12000 &&
		one.Teams.size() == 1, "a version 1 record loads with its start money as the minimum");

	// Passive-owner kill credit exclusion (22-urban-ai): skirmish teams never earn Destroyed credit for Neutral traffic/trains.
	Check(!AIBase::Active_Enemy_Owner(false, true, false), "skirmish: killing passive Neutral unit earns no attack trigger credit");
	Check(AIBase::Active_Enemy_Owner(false, false, false), "skirmish: killing active enemy earns attack trigger credit");
	Check(!AIBase::Active_Enemy_Owner(true, false, false), "skirmish: allied kill earns no attack trigger credit");
	Check(AIBase::Active_Enemy_Owner(false, true, true), "campaign: passive house kill handling stays identical");
	Check(RECORD_VERSION == 2u, "attack record version unchanged (zero AIMemory change)");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
