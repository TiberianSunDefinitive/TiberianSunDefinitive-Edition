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

#include "_rules.h"
#include "aiattackctl.h"
#include "aifix.h"
#include "ailog.h"
#include "aistyles.h"
#include "aitacticsctl.h"	// tactics-2441
#include "aitrig.h"
#include "ccini.h"
#include "ccrand.h"
#include "computerlevel.h"
#include "emember.h"
#include "gamemode.h"
#include "globals.h"
#include "house.h"
#include "rules.h"
#include "session.h"
#include "taskforc.h"
#include "teamtype.h"
#include "techtype.h"

#include <algorithm>
#include <cstdint>
#include <string>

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

namespace
{
	// A new computer's style from the rules table (aistyles.h). Rebuilt on every call, so it always follows the rules in
	// force; DefenseScale is percent / 100.0, the same double as the compiled table's literal for the default values.
	AIPersonalityType const & Rules_Style(int index)
	{
		static AIPersonalityType live[AIP_COUNT];
		int const at = AIStyles::Style_Index(index);
		AIStyles::Values const & values = Rule->Styles;
		AIPersonalityType & style = live[at];
		style = Styles[at];
		style.TeamDelayPercent = values.TeamDelay[at];
		style.TeamCapPercent = values.TeamCap[at];
		style.DefenseTeamBonus = values.DefenceTeams[at];
		style.DefenseScale = (double)std::max(0, values.DefenceBuild[at]) / 100.0;
		style.ExtraRefineries = values.Refineries[at];
		style.HateDelayPercent = std::max(0, values.HateDelay[at]);
		style.CostBias = std::clamp(values.CostBias[at], -1, 1);
		style.RaidsEconomy = values.RaidsEconomy[at] != 0;
		style.GridBase = values.Grid[at] != 0;
		style.PavesBase = values.Paves[at] != 0;
		style.WallsPerimeter = values.Walls[at] != 0;
		return(style);
	}

	int Style_Of(HouseClass const * house)
	{
		return(AIStyles::Style_Index(house->Personality));
	}

	int64_t Whole_Team_Cost(TeamTypeClass const * team)
	{
		if (team == NULL || team->TaskForce == NULL) {
			return(0);
		}
		int64_t cost = 0;
		TaskForceClass const * force = team->TaskForce;
		for (int index = 0; index < force->ClassCount; index++) {
			if (force->Members[index].Class != NULL) {
				cost += (int64_t)force->Members[index].Quantity * force->Members[index].Class->Raw_Cost();
			}
		}
		return(cost);
	}

	// Log counts per house slot; reset at the start of each match.
	constexpr int NOTE_SLOTS = 32;
	int Notes[NOTE_SLOTS][AIPersonality::NOTE_COUNT] = {};
}

AIPersonalityType const & AIPersonality::Of(HouseClass const * house)
{
	if (house == NULL || Session.Type == GAME_NORMAL || house->IsHuman) {
		return(Styles[AIP_BALANCED]);
	}
	if (From_Rules(house)) {
		return(Rules_Style(house->Personality));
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
	// styles-2432 begin: a new computer takes the rules' typical cost and limits. In whole numbers only where stage 3
	// draws (AIAttackControl::Runs: the weight is its whole-number own weight); elsewhere (Sole Survivor, Disc Arena,
	// Orbital Drop, Horde, AINewAttack=no) the weight is the engine's fractional double, so the classic double formula
	// runs on the rules values, which at the defaults are 3000.0, 0.35 and 3.0 exactly (bit-identical to 0901952d).
	double typical = TYPICAL_TEAM_COST;
	double low = 0.35;
	double high = 3.0;
	if (From_Rules(house)) {
		AIStyles::Values const & values = Rule->Styles;
		if (AIAttackControl::Runs(house)) {
			int64_t const whole = Whole_Team_Cost(team) + Whole_Team_Cost(trigger->Get_Second_TeamType());
			return((double)AIStyles::Cost_Weight((int)weight, whole, style.CostBias, values.TypicalCost, values.CostLow, values.CostHigh));
		}
		if (values.TypicalCost <= 0) {
			return(weight);
		}
		typical = (double)values.TypicalCost;
		low = (double)std::max(0, values.CostLow) / 100.0;
		high = std::max(low, (double)values.CostHigh / 100.0);
	}
	// styles-2432 end
	double cost = Team_Cost(team) + Team_Cost(trigger->Get_Second_TeamType());
	if (cost <= 0.0) {
		return(weight);
	}
	double ratio = cost / typical;
	if (style.CostBias < 0) {
		ratio = 1.0 / ratio;
	}
	/*
	**	The distribution keeps whole-number weights, so a team that qualified must not be
	**	scaled down to nothing.
	*/
	double scaled = weight * std::clamp(ratio, low, high);
	return(weight >= 1.0 ? std::max(1.0, scaled) : scaled);
}


bool AIPersonality::From_Rules(HouseClass const * house)
{
	return(AIFix::New_Styles(house));
}


int AIPersonality::Level_Of(HouseClass const * house)
{
	return(house != NULL ? AIStyles::Level_Index((int)Computer_Level(house->Difficulty)) : 1);
}


int AIPersonality::Wave_Wait(HouseClass const * house, int frames)
{
	if (!From_Rules(house)) {
		return(frames);
	}
	return(AIStyles::Scale(frames, Rule->Styles.WaveWait[Style_Of(house)]));
}


int AIPersonality::Wave_Cap(HouseClass const * house)
{
	if (!From_Rules(house)) {
		return(0);
	}
	return(std::max(0, Rule->Styles.LevelWaveCap[Level_Of(house)]));
}


int AIPersonality::Raid_Share(HouseClass const * house)
{
	if (!From_Rules(house)) {
		return(100);
	}
	return(AIStyles::Raid_Share(Rule->Styles, Style_Of(house), Level_Of(house)));
}


bool AIPersonality::Raid_Turn(HouseClass const * house, int army)
{
	return(AIStyles::Raid_Turn(army, Raid_Share(house)));
}


bool AIPersonality::Raid_With_Wave(HouseClass const * house)
{
	return(From_Rules(house) && Rule->Styles.LevelRaidWithWave[Level_Of(house)] != 0);
}


int AIPersonality::Defence_Cap(HouseClass const * house, int cap)
{
	if (!From_Rules(house)) {
		return(cap);
	}
	return(std::clamp(AIStyles::Scale(cap, Rule->Styles.DefenceShare[Style_Of(house)]), 0, 100));
}


int AIPersonality::First_Call(HouseClass const * house)
{
	if (!From_Rules(house)) {
		return(0);
	}
	return(std::max(0, Rule->Styles.LevelFirstCall[Level_Of(house)]));
}


int AIPersonality::Call_Delay(HouseClass const * house, int delay)
{
	if (!From_Rules(house)) {
		return(delay);
	}
	return(std::max(1, AIStyles::Scale(delay, Rule->Styles.LevelCallDelay[Level_Of(house)])));
}


int AIPersonality::Recheck(HouseClass const * house, int frames)
{
	if (!From_Rules(house)) {
		return(frames);
	}
	return(AIStyles::Scale(frames, Rule->Styles.Recheck[Style_Of(house)], Rule->Styles.LevelRecheck[Level_Of(house)]));
}


int AIPersonality::Home_Sensor(HouseClass const * house)
{
	if (!From_Rules(house)) {
		return(AIStyles::SENSOR_NEVER);
	}
	return(std::clamp(Rule->Styles.HomeSensor[Style_Of(house)], (int)AIStyles::SENSOR_NEVER, (int)AIStyles::SENSOR_PRECAUTION));
}


bool AIPersonality::Enemy_May_Be_Nod(HouseClass const * house)
{
	return(AITacticsControl::Enemy_May_Be_Nod(house));
}


char const * AIPersonality::Level_Tip(int level)
{
	static std::string tips[AIStyles::LEVELS];
	int const index = AIStyles::Level_Index(level);
	// styles-2432 begin (review M1): read the rules INI the next match reads (the Definitive ruleset, the only one offered,
	// with YRPARITY merged at start-up in init.cpp; firestrm.ini sets none of these keys), not Rule: Rule->Diff and
	// MultiplayerAICM are filled only when a match starts, so before the first match of a session they are zero and empty,
	// and after one they hold that match's map overrides. Defaults as Difficulty_Get (1). Presentation only.
	CCINIClass const * const rules = Rulesets::Base_Rules();
	if (rules == NULL) {
		return("");
	}
	CCINIClass const & ini = *rules;
	auto percent = [](double value) {
		return((int)(value * 100.0 + 0.5));
	};
	int const handicap = (int)Computer_Handicap(index);
	char const * const section = Handicap_Table_Name(handicap);
	TypeList<int> const gifts = ini.Get_IntList("General", "MultiplayerAICM", TypeList<int>());
	int const gift = handicap < gifts.Count() ? gifts[handicap] : 0;
	double const firepower = ini.Get_Float(section, "FirePower", 1);
	double const armor = ini.Get_Float(section, "Armor", 1);
	double const rof = ini.Get_Float(section, "ROF", 1);
	double const build = ini.Get_Float(section, "BuildTime", 1);
	int const taken = armor > 0.0 ? percent(1.0 / armor) : 100;
	std::string const text = AIStyles::Level_Tip(index, gift, percent(firepower), taken, percent(rof), percent(build));
	// styles-2432 end
	// A screen keeps the pointer until it draws its tips, so the text is replaced only when the rules change it.
	if (tips[index] != text) {
		tips[index] = text;
	}
	return(tips[index].c_str());
}


void AIPersonality::Note(HouseClass const * house, int what)
{
	if (house != NULL && (int)house->HeapID >= 0 && (int)house->HeapID < NOTE_SLOTS && what >= 0 && what < NOTE_COUNT) {
		Notes[house->HeapID][what]++;
	}
}


void AIPersonality::Log_Match_Start(void)
{
	for (auto & slot : Notes) {
		for (int & count : slot) {
			count = 0;
		}
	}
}


void AIPersonality::Log_Table(HouseClass const * house)
{
	if (!From_Rules(house)) {
		return;
	}
	AIPersonalityType const & style = Of(house);
	AIStyles::Values const & values = Rule->Styles;
	int const at = Style_Of(house);
	int const level = Level_Of(house);
	AI_Log(house, "STYLETABLE style=%s level=%s team_delay=%d team_cap=%d defence_teams=%d defence_build=%d refineries=%d hate_delay=%d "
		"cost_bias=%d raids_economy=%d grid=%d paves=%d walls=%d wave_wait=%d raid_share=%d defence_share=%d recheck=%d home_sensor=%d "
		"wave_cap=%d first_call=%d call_delay=%d raid_with_wave=%d",
		style.Name, Computer_Level_Name(level), style.TeamDelayPercent, style.TeamCapPercent, style.DefenseTeamBonus, values.DefenceBuild[at],
		style.ExtraRefineries, style.HateDelayPercent, style.CostBias, style.RaidsEconomy ? 1 : 0, style.GridBase ? 1 : 0, style.PavesBase ? 1 : 0,
		style.WallsPerimeter ? 1 : 0, values.WaveWait[at], AIStyles::Raid_Share(values, at, level), values.DefenceShare[at],
		AIStyles::Scale(100, values.Recheck[at], values.LevelRecheck[level]), Home_Sensor(house), Wave_Cap(house), First_Call(house),
		values.LevelCallDelay[level], Raid_With_Wave(house) ? 1 : 0);
}


void AIPersonality::Log_Summary(HouseClass const * house)
{
	if (!From_Rules(house) || (int)house->HeapID < 0 || (int)house->HeapID >= NOTE_SLOTS) {
		return;
	}
	int const * notes = Notes[house->HeapID];
	int const style = Style_Of(house);
	int const level = Level_Of(house);
	AI_Log(house, "STYLESUM style=%s level=%s raid_share=%d wave_cap=%d raids_skipped=%d waves_full=%d first_call_waits=%d raids_with_wave=%d",
		Of(house).Name, Computer_Level_Name(level), AIStyles::Raid_Share(Rule->Styles, style, level), Wave_Cap(house), notes[NOTE_RAID_SKIP],
		notes[NOTE_WAVE_FULL], notes[NOTE_FIRST_CALL_WAIT], notes[NOTE_RAID_WITH_WAVE]);
}
