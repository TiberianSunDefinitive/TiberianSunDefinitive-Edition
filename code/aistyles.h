/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>

/*
 * Stage 7 of the computer-player overhaul, first half (modernization/docs/_triage/plan-ai-overhaul-v2.md, "Stage 7" and
 * part 7): the style table and the level table as rules data, in whole numbers, free of engine types so that
 * tests/aistyles runs it alone. A "new" computer plays these values (RulesClass::Styles, read from [AI]); a "classic"
 * computer keeps the compiled table in aipersonality.cpp. No state of its own: nothing here is saved.
 */
namespace AIStyles
{
	constexpr int STYLES = 6;	// AIPersonalityIndex: Balanced, Rusher, Turtle, Guerrilla, Steamroller, Urbanist
	constexpr int LEVELS = 3;	// computer levels: Easy, Medium, Hard

	// When a style keeps a mobile sensor array deployed at home (plan stage 7, added 2026-12-12).
	enum : int { SENSOR_NEVER = 0, SENSOR_AFTER_LOSSES = 1, SENSOR_PRECAUTION = 2 };

	// The rules values (RulesClass::Styles); see rules.cpp for the keys. Style lists run in AIPersonalityIndex order,
	// level lists Easy, Medium, Hard.
	struct Values
	{
		bool Enabled = true;		// AINewStyles=: a new computer plays this table (off: the compiled one, as classic)

		// The style table, as compiled until stage 7 (aipersonality.cpp keeps that copy for classic seats).
		int TeamDelay[STYLES] = { 100, 55, 140, 75, 150, 220 };		// frames between team picks, percent of the level's
		int TeamCap[STYLES] = { 100, 100, 80, 130, 160, 60 };		// teams at once, percent of the level's cap
		int DefenceTeams[STYLES] = { 0, -1, 2, 0, 0, 1 };			// added to the level's most defence teams
		int DefenceBuild[STYLES] = { 100, 40, 200, 70, 100, 130 };	// base defences the build plan asks for, percent
		int Refineries[STYLES] = { 0, -1, 0, 0, 1, 1 };			// added to the extra refineries of the build plan
		int HateDelay[STYLES] = { 100, 40, 150, 70, 130, 250 };		// frames before it picks an enemy unprovoked, percent
		int CostBias[STYLES] = { 0, -1, 0, -1, 1, 0 };				// -1 favours cheap attack teams, +1 costly ones
		int RaidsEconomy[STYLES] = { 0, 0, 0, 1, 0, 0 };			// attack teams go for harvesters and power first
		int Grid[STYLES] = { 0, 0, 0, 0, 0, 1 };					// buildings on a street grid
		int Paves[STYLES] = { 0, 0, 0, 0, 0, 1 };					// paves the ground around each building
		int Walls[STYLES] = { 0, 0, 0, 0, 0, 1 };					// rings the base with walls
		int TypicalCost = 3000;		// credits of a team that is neither cheap nor costly (the cost bias)
		int CostLow = 35;			// the cost bias weighs a team by at least this percent ...
		int CostHigh = 300;			// ... and at most this percent

		// Each style's countable marks (plan stage 7 table). 100 = as stage 4 built it.
		int WaveWait[STYLES] = { 200, 25, 225, 100, 250, 100 };	// the army's home waits (bigger or smaller waves), percent
																	// (ai-89 tuning: Balanced 200, Rusher 25, Turtle 225, Steamroller 250)
		int RaidShare[STYLES] = { 100, 100, 100, 100, 100, 100 };	// armies whose gather raid goes, percent (before the level)
		int DefenceShare[STYLES] = { 100, 100, 100, 100, 100, 100 };	// the free army one base incident may commit, percent of AIDefenceCap
		int Recheck[STYLES] = { 100, 100, 100, 100, 100, 100 };		// the waits between looks at a found base, percent
		int HomeSensor[STYLES] = { 1, 0, 2, 0, 1, 2 };				// SENSOR_ values

		// The level table (plan part 7). Easy keeps its 3 defence teams (MinimumAIDefensiveTeams); the first attack is
		// AIFirstWaveEasy/Medium/Hard; the gift and the lasting edges stay ([Easy], [Normal], [Difficult], MultiplayerAICM).
		int LevelWaveCap[LEVELS] = { 6, 0, 0 };			// ground units at most in one wave, 0 no cap ("one at a time, smaller")
		int LevelRaids[LEVELS] = { 0, 50, 100 };		// share of the style's raids the level keeps, percent
		int LevelSignature[LEVELS] = { 50, 75, 100 };	// ... at least this for a raiding style (its signature, scaled down)
		int LevelRecheck[LEVELS] = { 150, 100, 75 };	// the waits between looks at a found base, percent ("rarely", "often")
		int LevelFirstCall[LEVELS] = { 150, 0, 0 };		// frames a base incident waits before its first answer ("slow")
		int LevelCallDelay[LEVELS] = { 150, 100, 75 };	// frames between two answers of one incident, percent ("fast")
		int LevelRaidWithWave[LEVELS] = { 0, 0, 1 };	// a raid leaves with the wave when none went while it gathered
	};

	constexpr int Style_Index(int style)
	{
		return(style < 0 || style >= STYLES ? 0 : style);
	}

	constexpr int Level_Index(int level)
	{
		return(level < 0 ? 0 : (level >= LEVELS ? LEVELS - 1 : level));
	}

	/// Reads a list of whole numbers separated by commas into values[0..count). An empty or missing entry keeps the value
	/// there; text after the last number is ignored. Returns how many numbers were read.
	inline int Parse_List(char const * text, int * values, int count)
	{
		if (text == nullptr || values == nullptr) {
			return(0);
		}
		int read = 0;
		char const * at = text;
		for (int index = 0; index < count; index++) {
			while (*at == ' ' || *at == '\t') {
				at++;
			}
			if (*at == '\0') {
				break;
			}
			if (*at != ',') {
				bool negative = false;
				if (*at == '-' || *at == '+') {
					negative = *at == '-';
					at++;
				}
				if (*at >= '0' && *at <= '9') {
					int64_t number = 0;
					while (*at >= '0' && *at <= '9') {
						number = std::min<int64_t>(number * 10 + (*at - '0'), INT32_MAX);
						at++;
					}
					values[index] = (int)(negative ? -number : number);
					read++;
				}
				while (*at != '\0' && *at != ',') {
					at++;
				}
			}
			if (*at == ',') {
				at++;
			}
		}
		return(read);
	}

	/// frames x a percent x b percent, never below 0.
	inline int Scale(int frames, int a, int b = 100)
	{
		return((int)std::max<int64_t>(0, (int64_t)std::max(0, frames) * std::max(0, a) / 100 * std::max(0, b) / 100));
	}

	/// The cost bias in whole numbers: weight x (cost / typical), or x (typical / cost) for a style that favours cheap
	/// teams, the ratio held between low and high percent. A weight of 1 or more never drops below 1.
	inline int Cost_Weight(int weight, int64_t cost, int bias, int typical, int low, int high)
	{
		if (bias == 0 || cost <= 0 || typical <= 0 || weight <= 0) {
			return(weight);
		}
		low = std::max(0, low);
		high = std::max(low, high);
		int64_t const top = bias > 0 ? cost : typical;
		int64_t const bottom = bias > 0 ? typical : cost;
		int64_t scaled = 0;
		if (top * 100 < bottom * low) {
			scaled = (int64_t)weight * low / 100;
		} else if (top * 100 > bottom * high) {
			scaled = (int64_t)weight * high / 100;
		} else {
			scaled = (int64_t)weight * top / bottom;
		}
		return((int)std::clamp<int64_t>(scaled, 1, INT32_MAX));
	}

	/// The share of armies, percent, whose raid goes: the style's share, scaled by the level; a raiding style keeps at
	/// least the level's signature share ("an Easy Guerrilla still raids, less often").
	inline int Raid_Share(Values const & values, int style, int level)
	{
		style = Style_Index(style);
		level = Level_Index(level);
		int share = std::clamp(values.LevelRaids[level], 0, 100);
		if (values.RaidsEconomy[style] != 0) {
			share = std::max(share, std::clamp(values.LevelSignature[level], 0, 100));
		}
		return((int)((int64_t)std::clamp(values.RaidShare[style], 0, 100) * share / 100));
	}

	/// Does army number id get its raid at a share of percent? Spread evenly over the armies in their order, with no
	/// random number: at 50 every other army, at 25 every fourth.
	constexpr bool Raid_Turn(int id, int percent)
	{
		if (percent >= 100) {
			return(true);
		}
		if (percent <= 0 || id < 0) {
			return(false);
		}
		return((int64_t)(id + 1) * percent / 100 > (int64_t)id * percent / 100);
	}

	/// Does a raiding style's small team of key leave alone as a raid at a share of percent (Raid_Share for its level)?
	/// Spread over the team keys in their order (stage 3's NextKey, saved), with no random number: at 50 every other
	/// team, at 75 three of every four, at 100 all. The others join the army like any team.
	constexpr bool Leaves_Alone(int key, int percent)
	{
		return(Raid_Turn(key, percent));
	}

	/// Would a team of add ground units overfill a wave that holds have, at a cap of cap (0 none)? A wave always takes
	/// its first team.
	constexpr bool Wave_Full(int cap, int have, int add)
	{
		return(cap > 0 && have > 0 && have + add > cap);
	}

	/// Does a base incident still wait before its first answer? opened: the frame it opened; calls: answers so far.
	constexpr bool First_Call_Waits(int opened, int frame, int wait, int calls)
	{
		return(calls == 0 && wait > 0 && opened >= 0 && frame - opened < wait);
	}

	/// Does the style want a mobile sensor array deployed at home now? mode: a SENSOR_ value; radar: the house owns a
	/// radar; nod: an enemy is Nod or may be (a seat shown as "Random"); cloak_losses: its units lost to units that cloak.
	constexpr bool Home_Sensor_Wanted(int mode, bool radar, bool nod, int cloak_losses)
	{
		if (mode == SENSOR_PRECAUTION && radar && nod) {
			return(true);
		}
		return(mode >= SENSOR_AFTER_LOSSES && cloak_losses > 0);
	}

	/// The hover text of a computer level in the setup: its starting gift and the lasting edges it plays with all match.
	/// gift: extra starting money, percent of the player's; firepower: damage it deals, percent; taken: damage it takes,
	/// percent; reload: its reload time, percent; build: its build time, percent (100 = no edge).
	inline std::string Level_Tip(int level, int gift, int firepower, int taken, int reload, int build)
	{
		static char const * const names[LEVELS] = { "Easy", "Medium", "Hard" };
		// An edge of 0 % or less is no reading of the rules (an unread table), never a promise: shown as none.
		firepower = firepower <= 0 ? 100 : firepower;
		taken = taken <= 0 ? 100 : taken;
		reload = reload <= 0 ? 100 : reload;
		build = build <= 0 ? 100 : build;
		char buffer[128];
		std::string text = names[Level_Index(level)];
		if (gift > 0) {
			std::snprintf(buffer, sizeof(buffer), ": starts with %d%% more money than you, once.", gift);
		} else {
			std::snprintf(buffer, sizeof(buffer), ": no extra starting money.");
		}
		text += buffer;
		std::string parts[4];
		int count = 0;
		if (firepower != 100) {
			std::snprintf(buffer, sizeof(buffer), "deals %d%% damage", firepower);
			parts[count++] = buffer;
		}
		if (taken != 100) {
			std::snprintf(buffer, sizeof(buffer), "takes %d%% damage", taken);
			parts[count++] = buffer;
		}
		if (reload != 100) {
			std::snprintf(buffer, sizeof(buffer), "reloads in %d%% of the time", reload);
			parts[count++] = buffer;
		}
		if (build != 100) {
			std::snprintf(buffer, sizeof(buffer), "builds in %d%% of the time", build);
			parts[count++] = buffer;
		}
		if (count == 0) {
			text += " No lasting edges.";
			return(text);
		}
		text += " All match long it ";
		for (int index = 0; index < count; index++) {
			if (index > 0) {
				text += index == count - 1 ? " and " : ", ";
			}
			text += parts[index];
		}
		text += ".";
		return(text);
	}
}
