/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "aiblock.h"

#include <algorithm>
#include <cstdint>
#include <vector>

/*
 * Stage 3 of the computer-player overhaul, bigger and sooner attacks (modernization/docs/_triage/plan-ai-overhaul-v2.md),
 * free of engine types so that tests/aiattack runs it alone: the learning signal (trigger weights per house in whole
 * numbers, each team crediting the trigger that made it by value destroyed against value lost), spending through
 * team picks, the cheap-team weight when rich, and the first-wave deadline. The record is the ATCK record of the
 * computer memory block (aimemory.h). Whole numbers only.
 */
namespace AIAttack
{
	constexpr uint32_t RECORD_VERSION = 2;		// 2 added LowMoney; a version 1 record still loads
	constexpr int MAX_TEAMS = 64;		// live team entries kept (an entry goes when its team ends); the oldest makes room
	constexpr int STYLES = 6;			// AIPersonalityIndex: Balanced, Rusher, Turtle, Guerrilla, Steamroller, Urbanist
	constexpr int LEVELS = 3;			// computer levels: Easy, Medium, Hard

	// The rules values (RulesClass::AIAttack); see rules.h for the keys.
	struct Values
	{
		int SpendLow = 1500;		// spare credits at which picks come as usual (ai-567 tuning: 2,000 to 1,500)
		int SpendHigh = 8000;		// spare credits from which a pick comes every SpendFast frames
		int SpendFast = 225;		// frames between picks at SpendHigh
		int SpendHold = 150;		// frames spare credits must stay above SpendLow with a factory idle
		int RichCredits = 8000;		// spare credits from which cheap attack teams are weighed down
		int CheapCost = 2000;		// an attack team that costs less than this is cheap
		int CheapPercent = 25;		// the weight a cheap team keeps when rich, percent
		int WeightUp = 5;			// weight a trigger gains when its team destroyed more value than it lost
		int WeightDown = 5;			// weight a trigger loses when its team lost more value than it destroyed
		int Deadline[STYLES] = { 11000, 6000, 15000, 7500, 11000, 18000 };	// first-wave deadline at Hard, frames
		int LevelPercent[LEVELS] = { 250, 125, 100 };					// the deadline at Easy, Medium, Hard, percent
	};

	struct Team
	{
		int Id = -1;			// the team's key (TeamClass::AttackKey), from Record::NextKey
		int Trigger = -1;		// index of the trigger that made it in AITriggerTypes, -1 none
		int Made = -1;			// frame
		int Sent = -1;			// frame of its first launch, -1 while forming
		int Size = 0;			// members at the first launch
		int Destroyed = 0;		// value of what its members destroyed, credits
		int Lost = 0;			// value of its members lost, credits
		bool Attack = false;	// not a base-defence team
	};

	struct Weight
	{
		int Trigger = -1;
		int Value = 0;
	};

	struct Record
	{
		int StartMoney = -1;	// credits when the house's attack pass first ran (the Hard gift included)
		int LowMoney = -1;		// the fewest credits the house has held since then (a running minimum); spare money is above it
		int CountFrom = -1;		// frame the first-wave deadline counts from (the end of an opening truce)
		int Deadline = -1;		// frame of the deadline, set with CountFrom
		int DeadlineAt = -1;	// frame the deadline acted, -1 before
		int DeadlineHow = 0;	// what it did: DEADLINE_ values
		int FirstSent = -1;		// frame the first attack team left
		int LastPick = -1;		// frame of the last team pick
		int RichSince = -1;		// frame since which spare credits stayed above SpendLow with a factory idle, -1 none
		int Sooner = 0;			// team picks brought forward by spare credits
		int NextKey = 0;		// the key the next team made by a pick gets (TeamClass::AttackKey)
		std::vector<Weight> Weights;	// triggers whose weight differs from the start, by trigger index
		std::vector<Team> Teams;		// live teams the house's trigger picks made, in the order made
	};

	enum : int { DEADLINE_NONE = 0, DEADLINE_SENT_BEFORE = 1, DEADLINE_TEAMS = 2, DEADLINE_FORCE = 3, DEADLINE_NOTHING = 4, DEADLINE_LATE_START = 5 };

	/// Does the first-wave deadline apply to a record whose attack pass first ran at start_frame? Only to one that started
	/// with the match (frame 0). A house that becomes a stage-3 house later (it took over a departed player, its seat did
	/// not return after a network reload, an older save was loaded) has no first wave: its army is its defence.
	inline bool First_Wave_Applies(int start_frame)
	{
		return(start_frame <= 0);
	}

	/// Marks the first-wave deadline as not applicable at frame (a record that started after the match's first frame):
	/// nothing is due and the defence-team lock is never lifted by it.
	inline void Skip_First_Wave(Record & record, int frame)
	{
		record.CountFrom = -1;
		record.Deadline = -1;
		record.DeadlineAt = frame;
		record.DeadlineHow = DEADLINE_LATE_START;
	}

	/// Is the first-wave deadline due to act now? Once: it has come and has not acted yet.
	inline bool Deadline_Due(Record const & record, int frame)
	{
		return(record.DeadlineAt < 0 && record.Deadline >= 0 && frame >= record.Deadline);
	}

	/// Does the first-wave deadline outrank the defence-team lock now? Only from the deadline until the first attack team
	/// left; after that, or where the deadline does not apply, the stage-2 rule governs again.
	inline bool Lock_Off(Record const & record, int frame)
	{
		return(record.DeadlineHow != DEADLINE_LATE_START && record.Deadline >= 0 && frame >= record.Deadline && record.FirstSent < 0);
	}

	/// The running minimum of the house's credits after it held money: the lower of the two (money alone for none yet).
	inline int Next_Low(int low, int money)
	{
		return(low < 0 ? std::max(0, money) : std::min(low, std::max(0, money)));
	}

	/// Spare credits: those above the fewest the house has held so far in the match (0 before the record has a minimum).
	/// The start money, a Hard gift included, is therefore never spare; money that piles up later is.
	inline int Spare(Record const & record, int money)
	{
		return(record.LowMoney < 0 ? 0 : std::max(0, money - record.LowMoney));
	}

	/// Frames between team picks for spare credits: normal at low or less, fast at high or more, a straight line
	/// between. Never longer than normal.
	inline int Spend_Delay(int spare, int normal, int low, int high, int fast)
	{
		if (normal <= fast || spare <= low) {
			return(normal);
		}
		if (spare >= high || high <= low) {
			return(std::max(1, fast));
		}
		int64_t const span = (int64_t)(normal - fast) * (spare - low) / (high - low);
		return(std::max(1, normal - (int)span));
	}

	/// Keeps RichSince: spare credits above low with a factory idle starts or continues the span, anything else ends it.
	inline void Note_Rich(Record & record, int frame, int spare, int low, bool idle)
	{
		if (idle && spare > low) {
			if (record.RichSince < 0) {
				record.RichSince = frame;
			}
		} else {
			record.RichSince = -1;
		}
	}

	/// Is a team pick due now because money sits idle? The span must have lasted hold frames and the last pick be
	/// delay frames ago.
	inline bool Pick_Due(Record const & record, int frame, int delay, int hold)
	{
		return(record.RichSince >= 0 && frame - record.RichSince >= hold && record.LastPick >= 0 && frame - record.LastPick >= delay);
	}

	/// A trigger's weight in the draw: an attack team cheaper than cheap_cost keeps percent of it while spare credits are at
	/// rich or more. A weight of 1 or more stays at least 1.
	inline int Cheap_Weight(int weight, int team_cost, bool attack, int spare, Values const & values)
	{
		if (!attack || team_cost <= 0 || team_cost >= values.CheapCost || spare < values.RichCredits) {
			return(weight);
		}
		int const scaled = (int)((int64_t)weight * std::clamp(values.CheapPercent, 0, 100) / 100);
		return(weight >= 1 ? std::max(1, scaled) : scaled);
	}

	/// What a team that ended tells its trigger: 1 it destroyed more value than it lost, -1 it lost more, 0 even (a team
	/// that met nothing teaches nothing).
	inline int Verdict(int destroyed, int lost)
	{
		return(destroyed > lost ? 1 : (lost > destroyed ? -1 : 0));
	}

	/// The weight after a verdict, held within the trigger's bounds.
	inline int Next_Weight(int weight, int verdict, int up, int down, int lowest, int highest)
	{
		int next = weight + (verdict > 0 ? up : (verdict < 0 ? -down : 0));
		int const hi = std::max(lowest, highest);
		return(std::clamp(next, lowest, hi));
	}

	/// The house's weight of a trigger: its own entry, else the trigger's weight at the start of the match.
	inline int Weight_Of(Record const & record, int trigger, int start)
	{
		auto const found = std::lower_bound(record.Weights.begin(), record.Weights.end(), trigger,
			[](Weight const & entry, int key) { return(entry.Trigger < key); });
		return(found != record.Weights.end() && found->Trigger == trigger ? found->Value : start);
	}

	/// Sets the house's weight of a trigger; an entry equal to the start is dropped, so the record holds differences only.
	inline void Set_Weight(Record & record, int trigger, int value, int start)
	{
		auto found = std::lower_bound(record.Weights.begin(), record.Weights.end(), trigger,
			[](Weight const & entry, int key) { return(entry.Trigger < key); });
		bool const exists = found != record.Weights.end() && found->Trigger == trigger;
		if (value == start) {
			if (exists) {
				record.Weights.erase(found);
			}
			return;
		}
		if (exists) {
			found->Value = value;
		} else {
			record.Weights.insert(found, Weight{ trigger, value });
		}
	}

	/// The first-wave deadline: count_from plus the style's frames at Hard scaled by the level's percent.
	inline int Deadline_Frame(int count_from, int style, int level, Values const & values)
	{
		int const base = values.Deadline[std::clamp(style, 0, STYLES - 1)];
		int const percent = values.LevelPercent[std::clamp(level, 0, LEVELS - 1)];
		return(count_from + (int)((int64_t)std::max(0, base) * std::max(0, percent) / 100));
	}

	inline int Find_Team(Record const & record, int id)
	{
		for (int index = 0; index < (int)record.Teams.size(); index++) {
			if (record.Teams[index].Id == id) {
				return(index);
			}
		}
		return(-1);
	}

	/// Adds a team the house made; at MAX_TEAMS the oldest entry goes first.
	inline void Add_Team(Record & record, Team const & team)
	{
		if ((int)record.Teams.size() >= MAX_TEAMS) {
			record.Teams.erase(record.Teams.begin());
		}
		record.Teams.push_back(team);
	}

	/// The median of whole numbers (for an even count the two middles averaged, rounded down), -1 for none.
	inline int Median(std::vector<int> values)
	{
		if (values.empty()) {
			return(-1);
		}
		std::sort(values.begin(), values.end());
		return((values[(values.size() - 1) / 2] + values[values.size() / 2]) / 2);
	}

	inline void Write(Record const & record, AIBlock::Writer & out)
	{
		out.Put(RECORD_VERSION);
		out.Put_Int(record.StartMoney);
		out.Put_Int(record.LowMoney);
		out.Put_Int(record.CountFrom);
		out.Put_Int(record.Deadline);
		out.Put_Int(record.DeadlineAt);
		out.Put_Int(record.DeadlineHow);
		out.Put_Int(record.FirstSent);
		out.Put_Int(record.LastPick);
		out.Put_Int(record.RichSince);
		out.Put_Int(record.Sooner);
		out.Put_Int(record.NextKey);
		out.Put((uint32_t)record.Weights.size());
		for (Weight const & weight : record.Weights) {
			out.Put_Int(weight.Trigger);
			out.Put_Int(weight.Value);
		}
		out.Put((uint32_t)record.Teams.size());
		for (Team const & team : record.Teams) {
			out.Put_Int(team.Id);
			out.Put_Int(team.Trigger);
			out.Put_Int(team.Made);
			out.Put_Int(team.Sent);
			out.Put_Int(team.Size);
			out.Put_Int(team.Destroyed);
			out.Put_Int(team.Lost);
			out.Put_Int(team.Attack ? 1 : 0);
		}
	}

	/// Reads what Write wrote. False (and the record empty) if the bytes are short or the version unknown. A version 1
	/// record (no LowMoney) takes its start money as the minimum; the next attack pass lowers it to the money held.
	inline bool Read(Record & record, AIBlock::Reader & in)
	{
		record = Record{};
		uint32_t version = 0;
		bool ok = in.Get(version) && (version == 1 || version == RECORD_VERSION);
		ok = ok && in.Get_Int(record.StartMoney);
		if (ok && version >= 2) {
			ok = in.Get_Int(record.LowMoney);
		} else if (ok) {
			record.LowMoney = record.StartMoney;
		}
		ok = ok && in.Get_Int(record.CountFrom) && in.Get_Int(record.Deadline) &&
			in.Get_Int(record.DeadlineAt) && in.Get_Int(record.DeadlineHow) && in.Get_Int(record.FirstSent) &&
			in.Get_Int(record.LastPick) && in.Get_Int(record.RichSince) && in.Get_Int(record.Sooner) && in.Get_Int(record.NextKey);
		uint32_t weights = 0;
		ok = ok && in.Get(weights) && weights <= 100000u;
		for (uint32_t index = 0; ok && index < weights; index++) {
			Weight weight;
			ok = in.Get_Int(weight.Trigger) && in.Get_Int(weight.Value);
			if (ok) {
				record.Weights.push_back(weight);
			}
		}
		uint32_t teams = 0;
		ok = ok && in.Get(teams) && teams <= (uint32_t)MAX_TEAMS;
		for (uint32_t index = 0; ok && index < teams; index++) {
			Team team;
			int attack = 0;
			ok = in.Get_Int(team.Id) && in.Get_Int(team.Trigger) && in.Get_Int(team.Made) && in.Get_Int(team.Sent) &&
				in.Get_Int(team.Size) && in.Get_Int(team.Destroyed) && in.Get_Int(team.Lost) && in.Get_Int(attack);
			team.Attack = attack != 0;
			if (ok) {
				record.Teams.push_back(team);
			}
		}
		if (!ok) {
			record = Record{};
			return(false);
		}
		return(true);
	}

	inline bool Empty(Record const & record)
	{
		return(record.StartMoney < 0 && record.LowMoney < 0 && record.CountFrom < 0 && record.LastPick < 0 && record.NextKey == 0 && record.Weights.empty() && record.Teams.empty());
	}

	/// The record's part of the frame check: a function of its contents alone, 0 for an empty record.
	inline uint32_t Digest(Record const & record)
	{
		if (Empty(record)) {
			return(0);
		}
		AIBlock::Writer out;
		Write(record, out);
		uint32_t digest = 0x4154434Bu;
		for (size_t at = 0; at + 4 <= out.Bytes.size(); at += 4) {
			uint32_t const word = (uint32_t)out.Bytes[at] | ((uint32_t)out.Bytes[at + 1] << 8) |
				((uint32_t)out.Bytes[at + 2] << 16) | ((uint32_t)out.Bytes[at + 3] << 24);
			digest = AIBlock::Mix(digest, word);
		}
		return(digest == 0 ? 1 : digest);
	}
}
