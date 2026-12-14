/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Stage 7 of the computer player, first half: the style and level tables as rules values.

#include "aistyles.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <string>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


// The cost bias as the compiled table computes it for a classic seat (aipersonality.cpp, 26.12.13).
int Classic_Cost_Weight(double weight, double cost, int bias)
{
	double ratio = cost / 3000.0;
	if (bias < 0) {
		ratio = 1.0 / ratio;
	}
	double const scaled = weight * std::clamp(ratio, 0.35, 3.0);
	return((int)(weight >= 1.0 ? std::max(1.0, scaled) : scaled));
}

}


int main(void)
{
	using namespace AIStyles;
	Values const values;

	// The defaults are the compiled table of release 26.12.13, so a new computer plays its style as before.
	int const delay[STYLES] = { 100, 55, 140, 75, 150, 220 };
	int const cap[STYLES] = { 100, 100, 80, 130, 160, 60 };
	int const teams[STYLES] = { 0, -1, 2, 0, 0, 1 };
	int const refineries[STYLES] = { 0, -1, 0, 0, 1, 1 };
	int const hate[STYLES] = { 100, 40, 150, 70, 130, 250 };
	int const bias[STYLES] = { 0, -1, 0, -1, 1, 0 };
	double const scale[STYLES] = { 1.0, 0.4, 2.0, 0.7, 1.0, 1.3 };
	bool same = true;
	bool doubles = true;
	for (int style = 0; style < STYLES; style++) {
		same = same && values.TeamDelay[style] == delay[style] && values.TeamCap[style] == cap[style] && values.DefenceTeams[style] == teams[style]
			&& values.Refineries[style] == refineries[style] && values.HateDelay[style] == hate[style] && values.CostBias[style] == bias[style]
			&& values.RaidsEconomy[style] == (style == 3 ? 1 : 0) && values.Grid[style] == (style == 5 ? 1 : 0)
			&& values.Paves[style] == (style == 5 ? 1 : 0) && values.Walls[style] == (style == 5 ? 1 : 0);
		doubles = doubles && (double)values.DefenceBuild[style] / 100.0 == scale[style];
	}
	Check(same, "the style table's defaults equal the compiled table");
	Check(doubles, "defence build percent / 100.0 is the compiled double exactly");
	Check(values.Enabled && values.TypicalCost == 3000 && values.CostLow == 35 && values.CostHigh == 300, "the cost bias limits are the compiled ones");

	// The marks start where stage 4 left each style, except the wave waits of the tuning step (ai-567); the sensor at home
	// follows the owner's rule of 2026-12-12.
	bool neutral = true;
	for (int style = 0; style < STYLES; style++) {
		neutral = neutral && values.RaidShare[style] == 100 && values.DefenceShare[style] == 100 && values.Recheck[style] == 100;
	}
	Check(neutral, "raid share, defence share and re-check start at 100");
	Check(values.WaveWait[0] == 200 && values.WaveWait[1] == 25 && values.WaveWait[2] == 225 && values.WaveWait[3] == 100 && values.WaveWait[4] == 250
		&& values.WaveWait[5] == 100, "wave waits: Rusher quarter (25), Balanced 200, Turtle 225, Steamroller 250, the rest 100");
	Check(values.HomeSensor[0] == SENSOR_AFTER_LOSSES && values.HomeSensor[4] == SENSOR_AFTER_LOSSES, "Balanced and Steamroller: a sensor at home after cloak losses");
	Check(values.HomeSensor[2] == SENSOR_PRECAUTION && values.HomeSensor[5] == SENSOR_PRECAUTION, "Turtle and Urbanist: a sensor at home as a precaution");
	Check(values.HomeSensor[1] == SENSOR_NEVER && values.HomeSensor[3] == SENSOR_NEVER, "Rusher and Guerrilla: never");

	// Rules lists.
	int list[6] = { 1, 2, 3, 4, 5, 6 };
	Check(Parse_List("10,20,30,40,50,60", list, 6) == 6 && list[0] == 10 && list[5] == 60, "a full list is read");
	int part[6] = { 1, 2, 3, 4, 5, 6 };
	Check(Parse_List(" 7, ,-9", part, 6) == 2 && part[0] == 7 && part[1] == 2 && part[2] == -9 && part[3] == 4, "an empty entry keeps its value");
	int none[3] = { 4, 5, 6 };
	Check(Parse_List("", none, 3) == 0 && none[0] == 4 && none[2] == 6, "an empty key keeps every value");
	int extra[3] = { 0, 0, 0 };
	Check(Parse_List("1,2,3,4,5", extra, 3) == 3 && extra[2] == 3, "numbers past the list are ignored");
	int junk[2] = { 8, 9 };
	Check(Parse_List("x,12 ; note", junk, 2) == 1 && junk[0] == 8 && junk[1] == 12, "text that is no number keeps the value");
	int big[1] = { 0 };
	Check(Parse_List("99999999999", big, 1) == 1 && big[0] == 2147483647, "a number too large is held at the largest");

	// The cost bias in whole numbers equals the classic double result over the range teams have, except where the exact
	// result is a whole number and the double product fell just short of it (the whole-number result is then the exact one).
	int exact_ones = 0;
	int wrong = 0;
	for (int weight = 1; weight <= 1000; weight += 7) {
		for (int cost = 100; cost <= 20000; cost += 137) {
			for (int b = -1; b <= 1; b += 2) {
				int const whole = Cost_Weight(weight, cost, b, 3000, 35, 300);
				int const classic = Classic_Cost_Weight(weight, cost, b);
				if (whole == classic) {
					continue;
				}
				// The exact ratio, held between 35 and 300 percent, as top / bottom.
				int64_t top = b > 0 ? cost : 3000;
				int64_t bottom = b > 0 ? 3000 : cost;
				if (top * 100 < bottom * 35) {
					top = 35;
					bottom = 100;
				} else if (top * 100 > bottom * 300) {
					top = 3;
					bottom = 1;
				}
				if (whole == classic + 1 && ((int64_t)weight * top) % bottom == 0) {
					exact_ones++;
				} else {
					wrong++;
				}
			}
		}
	}
	std::printf("cost bias: %d weights where the double fell short of an exact whole number, %d other differences\n", exact_ones, wrong);
	Check(wrong == 0, "the whole-number cost bias gives the classic weights, or the exact ones");
	Check(Cost_Weight(500, 9000, 1, 3000, 35, 300) == 1500 && Cost_Weight(500, 9000, -1, 3000, 35, 300) == 175, "costly team: x3 for Steamroller, x0.35 for Rusher");
	Check(Cost_Weight(1, 100, 1, 3000, 35, 300) == 1, "a weight of 1 never drops to 0");
	Check(Cost_Weight(500, 9000, 0, 3000, 35, 300) == 500 && Cost_Weight(500, 0, 1, 3000, 35, 300) == 500, "no bias, or no cost: unchanged");

	// Raids: the level's share, and a raiding style's signature kept, scaled down.
	Check(Raid_Share(values, 0, 0) == 0 && Raid_Share(values, 0, 1) == 50 && Raid_Share(values, 0, 2) == 100, "Balanced: Easy none, Medium half, Hard all");
	Check(Raid_Share(values, 3, 0) == 50 && Raid_Share(values, 3, 1) == 75 && Raid_Share(values, 3, 2) == 100, "Guerrilla: Easy still raids, less often");
	Values half = values;
	half.RaidShare[4] = 50;
	Check(Raid_Share(half, 4, 2) == 50 && Raid_Share(half, 4, 1) == 25, "the style's share scales the level's");
	int count50 = 0;
	int count25 = 0;
	bool alternate = true;
	for (int id = 0; id < 100; id++) {
		count50 += Raid_Turn(id, 50) ? 1 : 0;
		count25 += Raid_Turn(id, 25) ? 1 : 0;
		alternate = alternate && Raid_Turn(id, 50) != Raid_Turn(id + 1, 50);
	}
	Check(count50 == 50 && alternate, "at 50 every other army raids");
	Check(count25 == 25 && Raid_Turn(3, 25) && !Raid_Turn(2, 25), "at 25 every fourth army raids");
	Check(Raid_Turn(0, 100) && Raid_Turn(7, 100) && !Raid_Turn(0, 0) && !Raid_Turn(5, 0), "100 always, 0 never");

	// Guerrilla's small teams that leave alone, by their keys in order, at its level's share (review M2).
	int alone50 = 0;
	int alone75 = 0;
	int alone100 = 0;
	for (int key = 0; key < 100; key++) {
		alone50 += Leaves_Alone(key, Raid_Share(values, 3, 0)) ? 1 : 0;
		alone75 += Leaves_Alone(key, Raid_Share(values, 3, 1)) ? 1 : 0;
		alone100 += Leaves_Alone(key, Raid_Share(values, 3, 2)) ? 1 : 0;
	}
	std::printf("Guerrilla small teams leaving alone of 100 keys: Easy %d, Medium %d, Hard %d\n", alone50, alone75, alone100);
	Check(alone50 == 50 && alone75 == 75 && alone100 == 100, "Guerrilla: Easy half its small teams raid alone, Medium three quarters, Hard all");
	bool spread75 = true;
	for (int key = 0; key < 100; key += 4) {
		int run = 0;
		for (int at = key; at < key + 4; at++) {
			run += Leaves_Alone(at, 75) ? 1 : 0;
		}
		spread75 = spread75 && run == 3;
	}
	Check(spread75 && !Leaves_Alone(-1, 75), "at 75 three of every four consecutive keys; no key, no raid");

	// The classic double cost bias fed with the rules values (new seats where stage 3 does not draw, review M3) uses the
	// compiled limits bit for bit at the defaults.
	Check((double)values.TypicalCost == 3000.0 && (double)values.CostLow / 100.0 == 0.35 && (double)values.CostHigh / 100.0 == 3.0,
		"rules cost limits as doubles are the compiled 3000.0, 0.35 and 3.0 exactly");

	// Waves: Easy one at a time and smaller.
	Check(!Wave_Full(6, 0, 10), "a wave always takes its first team");
	Check(Wave_Full(6, 4, 3) && !Wave_Full(6, 4, 2), "Easy's cap of 6 holds the team that would overfill it");
	Check(!Wave_Full(0, 40, 10), "no cap on Medium and Hard");

	// Reaction and rhythm.
	Check(First_Call_Waits(1000, 1100, 150, 0) && !First_Call_Waits(1000, 1150, 150, 0), "Easy's first answer waits 150 frames");
	Check(!First_Call_Waits(1000, 1001, 150, 1) && !First_Call_Waits(1000, 1001, 0, 0), "later answers and other levels do not wait");
	Check(Scale(1800, 100, 75) == 1350 && Scale(2700, 100, 150) == 4050 && Scale(1800, 100, 100) == 1800, "re-check waits: Hard often, Easy rarely");
	Check(Scale(225, 75) == 168 && Scale(-5, 100) == 0 && Scale(900, -10) == 0, "scaling stays a whole number, never below 0");

	// The sensor at home.
	Check(Home_Sensor_Wanted(SENSOR_PRECAUTION, true, true, 0) && !Home_Sensor_Wanted(SENSOR_PRECAUTION, false, true, 0)
		&& !Home_Sensor_Wanted(SENSOR_PRECAUTION, true, false, 0), "precaution: once it owns a radar and an enemy may be Nod");
	Check(Home_Sensor_Wanted(SENSOR_AFTER_LOSSES, true, true, 1) && !Home_Sensor_Wanted(SENSOR_AFTER_LOSSES, true, true, 0), "after losses: only after a loss to a cloaked unit");
	Check(Home_Sensor_Wanted(SENSOR_PRECAUTION, false, false, 2), "a precaution style also answers losses");
	Check(!Home_Sensor_Wanted(SENSOR_NEVER, true, true, 5), "never: never");

	// The level's hover text.
	std::string const hard = Level_Tip(2, 150, 100, 83, 80, 80);
	std::string const medium = Level_Tip(1, 50, 100, 100, 100, 100);
	std::string const easy = Level_Tip(0, 0, 100, 125, 120, 100);
	std::printf("%s\n%s\n%s\n", hard.c_str(), medium.c_str(), easy.c_str());
	Check(hard == "Hard: starts with 150% more money than you, once. All match long it takes 83% damage, reloads in 80% of the time and builds in 80% of the time.",
		"Hard names its gift and its three lasting edges");
	Check(medium == "Medium: starts with 50% more money than you, once. No lasting edges.", "Medium names its gift and no edges");
	Check(easy == "Easy: no extra starting money. All match long it takes 125% damage and reloads in 120% of the time.", "Easy names its handicaps");
	// An unread table (every bias 0) never promises 0 % (review M1).
	std::string const unread = Level_Tip(2, 0, 0, 0, 0, -5);
	std::printf("%s\n", unread.c_str());
	Check(unread == "Hard: no extra starting money. No lasting edges.", "an edge of 0 % or less is shown as none");
	Check(Level_Tip(2, 150, 0, 83, 0, 80) == "Hard: starts with 150% more money than you, once. All match long it takes 83% damage and builds in 80% of the time.",
		"a zero edge drops out, the real ones stay");

	std::printf("%s: %d failure(s)\n", Failures == 0 ? "PASS" : "FAIL", Failures);
	return(Failures == 0 ? 0 : 1);
}
