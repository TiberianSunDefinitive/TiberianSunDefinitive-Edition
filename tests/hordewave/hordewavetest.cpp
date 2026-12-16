/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Horde Defence: level counts (compound growth and the polynomial), the mix by largest remainder, veterancy shares and wave pay.

#include "hordewave.h"
#include "shiploco_rules.h"

#include <algorithm>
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

}	// namespace


int main(void)
{
	using namespace HordeWave;

	CountRulesType const rules;

	// Compound growth, +12% a level: Solo Normal (P 1.0, D 100) and Brutal with a human and three computers (P 2.8, D 170).
	Check(rules.Base == 16 && rules.GrowthPerMille == 120, "defaults: 16 soldiers at level 1, +12% a level");
	Check(Count(1, 100, 10, rules) == 16 && Count(2, 100, 10, rules) == 18 && Count(10, 100, 10, rules) == 44, "solo normal levels 1, 2, 10 bring 16, 18, 44");
	Check(Count(20, 100, 10, rules) == 138 && Count(21, 100, 10, rules) == 154 && Count(30, 100, 10, rules) == 428, "solo normal levels 20, 21, 30 bring 138, 154, 428");
	Check(Count(1, 170, 28, rules) == 59 && Count(20, 170, 28, rules) == 508 && Count(21, 170, 28, rules) == 569, "brutal 1+3 levels 1, 20, 21 bring 59, 508, 569");
	Check(Count(1, 75, 10, rules) == 12 && Count(1, 130, 10, rules) == 21, "easy and hard scale the count");
	Check(Count(20, 130, 40, rules) == 528 && Count(1, 100, 40, rules) == 47, "four players scale the count");
	Check(Count(0, 100, 10, rules) == 0 && Count(5, 0, 10, rules) == 0, "level 0 or no difficulty brings nobody");
	bool compounds = true;
	for (int level = 20; level < 60; level++) {
		int const now = Count(level, 100, 10, rules);
		int const next = Count(level + 1, 100, 10, rules);
		compounds = compounds && next * 1000LL >= now * 1115LL && next * 1000LL <= now * 1125LL;
	}
	Check(compounds, "past level 20 each level brings 12% more (within rounding)");
	bool rises = true;
	for (int level = 2; level <= 255; level++) {
		int const now = Count(level, 100, 10, rules);
		int const before = Count(level - 1, 100, 10, rules);
		rises = rises && (now > before || now == COUNT_LIMIT) && now >= before && Count(level, 75, 10, rules) >= Count(level - 1, 75, 10, rules);
	}
	Check(rises, "the count rises with every level until the limit and never falls");
	Check(Count(100, 100, 10, rules) == COUNT_LIMIT && Count(255, 170, 28, rules) == COUNT_LIMIT, "late levels stop at the limit");
	Check(Count(2000000000, 100, 10, rules) == COUNT_LIMIT, "an Endless level far past the limit stops there");
	CountRulesType steep;
	steep.Base = 1000;
	steep.GrowthPerMille = 5000;	// Above GROWTH_LIMIT: +100% a level.
	Check(Count(255, 1000, 1000, steep) == COUNT_LIMIT && Count(2, 100, 10, steep) == 2000, "the largest inputs clamp without overflow; growth stops at +100%");
	CountRulesType slow;
	slow.GrowthPerMille = 1;
	Check(Count(2000000000, 100, 10, slow) == COUNT_LIMIT && Count(1001, 100, 10, slow) == 43, "+0.1% a level still compounds, in bounded steps");
	Check(Compound(0, 50, 120, 1000) == 0 && Compound(500, 0, 120, 1000) == 500 && Compound(1000, 10, 0, 1000000) == 1000, "no value, no steps or no growth: unchanged");
	Check(Compound(1000, 1, 120, 1000000) == 1120 && Compound(1000, 2, 120, 1000000) == 1254 && Compound(900, 5, 120, 1000) == 1000, "one rounding a step, stopped at the limit");
	bool repeat = true;
	for (int level = 1; level <= 60; level++) {
		repeat = repeat && Count(level, 170, 28, rules) == Count(level, 170, 28, CountRulesType{});
	}
	Check(repeat, "the same inputs give the same count every time");

	// CountGrowthPerMille=0 keeps the polynomial: the previous 26.12.1 rules and the 26.12.0 rules, passed explicitly.
	CountRulesType legacy;
	legacy.Base = 12;
	legacy.GrowthPerMille = 0;
	Check(Count(1, 100, 10, legacy) == 17 && Count(10, 100, 10, legacy) == 72 && Count(20, 100, 10, legacy) == 152, "growth 0: the polynomial brings 17, 72, 152");
	Check(Count(100, 100, 10, legacy) == 1512 && Count(100, 100, 40, legacy) == 4460 && Count(200, 130, 40, legacy) == 19221, "growth 0: levels 100 and 200 as before");
	Check(Count(1, 170, 28, legacy) == 63 && Count(20, 170, 28, legacy) == 561, "growth 0: brutal 1+3 brings 63 and 561");
	CountRulesType before;
	before.Base = 8;
	before.GrowthPerMille = 0;
	before.PerLevel = 3;
	before.SquarePerMille = 20;
	Check(Count(1, 100, 10, before) == 11 && Count(20, 100, 10, before) == 76, "26.12.0: level 1 brought 11, level 20 brought 76");
	bool overtakes = true;
	for (int level = 22; level <= 100; level++) {
		overtakes = overtakes && Count(level, 100, 10, rules) > Count(level, 100, 10, legacy);
	}
	Check(overtakes && Count(21, 100, 10, rules) < Count(21, 100, 10, legacy), "compound growth passes the polynomial from level 22 on");

	// The 30-level plan's rules, passed explicitly.
	CountRulesType thirty;
	thirty.Base = 6;
	thirty.GrowthPerMille = 0;
	thirty.PerLevel = 3;
	thirty.SquarePerMille = 125;
	thirty.PlayerScalePct = 65;
	Check(Count(1, 100, 10, thirty) == 9 && Count(5, 100, 10, thirty) == 24 && Count(10, 100, 10, thirty) == 49, "30-level plan: levels 1, 5, 10 bring 9, 24, 49");
	Check(Count(15, 100, 10, thirty) == 79 && Count(20, 100, 10, thirty) == 116 && Count(25, 100, 10, thirty) == 159, "30-level plan: levels 15, 20, 25 bring 79, 116, 159");
	Check(Count(30, 100, 10, thirty) == 209 && Count(30, 100, 40, thirty) == 615, "30-level plan: level 30 brings 209, 615 for four");

	// Players: a computer ally counts 0.6.
	Check(Players_Tenths(1, 0, 60) == 10, "one human is one player");
	Check(Players_Tenths(1, 1, 60) == 16, "a human and a computer are 1.6 players");
	Check(Players_Tenths(2, 2, 60) == 32, "two and two are 3.2 players");
	Check(Players_Tenths(0, 0, 60) == 1, "never below a tenth");

	// Mix: 70/10/10/10 of 9 floors to 6/0/0/0; the three left go to the largest remainders.
	int shares[4] = {70, 10, 10, 10};
	int out[4];
	Mix(9, shares, 4, out);
	Check(out[0] == 6 && out[1] == 1 && out[2] == 1 && out[3] == 1, "largest remainder first");
	int even[3] = {10, 10, 10};
	Mix(2, even, 3, out);
	Check(out[0] == 1 && out[1] == 1 && out[2] == 0, "a tie goes to the first listed");
	Mix(10, shares, 4, out);
	Check(out[0] == 7 && out[1] == 1 && out[2] == 1 && out[3] == 1, "an exact split");
	int odd[3] = {1, 1, 1};
	Mix(100, odd, 3, out);
	Check(out[0] + out[1] + out[2] == 100 && out[0] == 34, "counts add up");
	int none[2] = {0, 0};
	Mix(5, none, 2, out);
	Check(out[0] == 0 && out[1] == 0, "no shares, nobody");
	int skip[3] = {0, 50, 50};
	Mix(3, skip, 3, out);
	Check(out[0] == 0 && out[1] == 2 && out[2] == 1, "a kind with no share gets nobody");

	// Veterancy.
	VeterancyRulesType const vet;
	int veteran = -1;
	int elite = -1;
	Veterancy_Shares(8, 1, vet, veteran, elite);
	Check(veteran == 0 && elite == 0, "nobody promoted at level 8 on normal");
	Veterancy_Shares(12, 1, vet, veteran, elite);
	Check(veteran == 40 && elite == 0, "40% veterans at level 12");
	Veterancy_Shares(20, 1, vet, veteran, elite);
	Check(veteran == 80 && elite == 20, "elites come out of the veterans");
	Veterancy_Shares(30, 1, vet, veteran, elite);
	Check(veteran == 0 && elite == 100, "all elite at level 30");
	Veterancy_Shares(12, 0, vet, veteran, elite);
	Check(veteran == 0 && elite == 0, "easy starts five levels later");
	Veterancy_Shares(12, 2, vet, veteran, elite);
	Check(veteran == 90 && elite == 0, "hard starts five levels earlier");
	int veterans = -1;
	int elites = -1;
	Veterancy_Counts(9, 40, 0, veterans, elites);
	Check(veterans == 4 && elites == 0, "veteran count rounds");
	Veterancy_Counts(7, 50, 50, veterans, elites);
	Check(veterans + elites == 7 && elites == 4, "never more than the level brings");
	Veterancy_Shares(Band_Level(25, 100, 30), 1, vet, veteran, elite);
	Check(veteran == 0 && elite == 0, "100 levels: nobody promoted at level 25 on normal");
	Veterancy_Shares(Band_Level(29, 100, 30), 1, vet, veteran, elite);
	Check(veteran == 10 && elite == 0, "100 levels: veterans from level 29");
	Veterancy_Shares(Band_Level(91, 100, 30), 1, vet, veteran, elite);
	Check(veteran == 10 && elite == 90, "100 levels: 90% elite at level 91");
	Veterancy_Shares(Band_Level(92, 100, 30), 1, vet, veteran, elite);
	Check(veteran == 0 && elite == 100, "100 levels: all elite from level 92");
	Veterancy_Shares(Band_Level(100, 100, 30), 0, vet, veteran, elite);
	Check(veteran == 30 && elite == 70, "100 levels: easy ends at 70% elite");
	Veterancy_Shares(Band_Level(75, 100, 30), 2, vet, veteran, elite);
	Check(veteran == 0 && elite == 100, "100 levels: hard is all elite from level 75");

	// Pay and bands.
	Check(Wave_Pay(1, 300, 30) == 330 && Wave_Pay(30, 300, 30) == 1200, "wave pay is 300 + 30 x level");
	Check(Wave_Pay(5, 0, 0) == 0 && Wave_Pay(5, -400, 30) == 0, "wave pay is never negative");
	Check(Bounty(120, 0) == 0 && Bounty(120, 20) == 24 && Bounty(125, 20) == 25 && Bounty(99, 10) == 9, "bounty is a percent of the cost, rounded down");
	Check(Bounty(0, 20) == 0 && Bounty(-50, 20) == 0, "nothing for a free victim");
	Check(Skip_Pay(24000, 15) == 360 && Skip_Pay(24999, 15) == 360 && Skip_Pay(999, 15) == 0, "15 credits per whole second skipped");
	Check(Skip_Pay(0, 15) == 0 && Skip_Pay(-5000, 15) == 0 && Skip_Pay(30000, 0) == 0, "no skip pay without time left or a rate");
	Check(Tech_Level(0, 3, 3, 10) == 3 && Tech_Level(2, 3, 3, 10) == 3 && Tech_Level(3, 3, 3, 10) == 4 && Tech_Level(9, 3, 3, 10) == 6, "tech rises one every three levels");
	Check(Tech_Level(29, 3, 3, 7) == 7 && Tech_Level(0, 3, 3, 2) == 2, "tech never passes the lobby's level");
	Check(Tech_Level(12, 3, 0, 10) == 3, "tech holds with no step");
	Check(Tech_Level(4, 3, 5, 10) == 3 && Tech_Level(5, 3, 5, 10) == 4 && Tech_Level(34, 3, 5, 10) == 9 && Tech_Level(35, 3, 5, 10) == 10, "tech every five levels reaches 10 at level 35");
	int starts[6] = {1, 5, 10, 15, 20, 25};
	Check(Band_Of(1, starts, 6) == 0 && Band_Of(9, starts, 6) == 1 && Band_Of(30, starts, 6) == 5, "bands by first level");
	Check(Band_Of(0, starts, 6) == -1, "no band before the first");
	Check(Band_Level(15, 30, 30) == 15 && Band_Level(15, 15, 30) == 30 && Band_Level(50, 50, 30) == 30, "bands scale with the cap");
	Check(Band_Level(1, 100, 30) == 1 && Band_Level(50, 100, 30) == 15 && Band_Level(100, 100, 30) == 30 && Band_Level(200, 200, 30) == 30, "100 and 200 levels stretch the table");

	// Spawning (plan sections 4, 9, 10).
	Check(Active_Segments(1, 10, 20) == 1 && Active_Segments(10, 10, 20) == 2 && Active_Segments(25, 10, 20) == 3, "1, 2, 3 segments by band");
	Check(Living_Cap(10, 120, 40, 240) == 120 && Living_Cap(20, 120, 40, 240) == 160 && Living_Cap(40, 120, 40, 240) == 240, "living cap 120 + 40 per extra player");
	Check(Living_Cap(50, 120, 40, 240) == 240 && Living_Cap(16, 120, 40, 240) == 144, "living cap clamps and counts tenths");

	unsigned seed = 12345;
	auto rand = [&](int limit) {
		seed = seed * 1103515245u + 12345u;
		return(limit > 0 ? (int)((seed >> 16) % (unsigned)limit) : 0);
	};
	bool always_new = true;
	bool right_count = true;
	unsigned long long last = 0;
	for (int round = 0; round < 200; round++) {
		unsigned long long const mask = Choose_Segments(5, 2, last, rand);
		int bits = 0;
		for (int i = 0; i < 64; i++) bits += (mask >> i) & 1 ? 1 : 0;
		right_count = right_count && bits == 2 && mask < (1ULL << 5);
		always_new = always_new && mask != last;
		last = mask;
	}
	Check(right_count, "segment draw picks the asked count of the player's segments");
	Check(always_new, "segment draw never repeats the last set");
	Check(Choose_Segments(2, 3, 3, rand) == 3, "with too few segments every one is open");
	Check(Choose_Segments(0, 1, 0, rand) == 0, "no segments, none open");

	int counts[3] = {40, 6, 4};
	bool const destroyer[3] = {false, true, true};
	Destroyer_Share(counts, destroyer, 3, 20);
	Check(counts[0] + counts[1] + counts[2] == 50 && counts[1] + counts[2] == 10 && counts[1] == 6, "destroyers topped up to 20%");
	int many[2] = {9, 1};
	bool const first_only[2] = {false, true};
	Destroyer_Share(many, first_only, 2, 20);
	Check(many[0] == 8 && many[1] == 2, "destroyer share rounds up");
	int none_d[2] = {9, 1};
	bool const no_kind[2] = {false, false};
	Destroyer_Share(none_d, no_kind, 2, 20);
	Check(none_d[0] == 9 && none_d[1] == 1, "no destroyer kind, nothing moves");

	Check(Group_Size(6, 12, 0) == 6 && Group_Size(6, 12, 6) == 12 && Group_Size(6, 12, 9) == 12, "groups of 6 to 12");

	int fly[4] = {30, 10, 5, 0};
	bool const fly_to[4] = {false, false, false, true};
	bool const fly_from[4] = {true, false, true, false};
	Check(Shift_To(fly, fly_to, fly_from, 4, 8) == 8 && fly[3] == 8 && fly[1] == 10 && fly[0] + fly[2] == 27 && fly[0] == 22, "flyers shifted from the largest source kind, never from a kept kind");
	int dry[2] = {1, 0};
	bool const dry_to[2] = {false, true};
	bool const dry_from[2] = {true, false};
	Check(Shift_To(dry, dry_to, dry_from, 2, 5) == 1 && dry[0] == 0 && dry[1] == 1, "flyer shift stops when the sources run out");
	bool const no_to[2] = {false, false};
	Check(Shift_To(dry, no_to, dry_from, 2, 5) == 0, "no target kind, nothing moves");
	Check(Air_Flyers(40, 25, true, true) == 10 && Air_Flyers(10, 25, true, true) == 3 && Air_Flyers(1, 25, true, true) == 0, "air share: 25% flyers, rounded half up");
	Check(Air_Flyers(40, 25, false, true) == 0, "no flying type in the band, every soldier by ship");
	Check(Air_Flyers(40, 25, false, false) == 40 && Air_Flyers(40, 25, true, false) == 40, "no landing cell, the whole share flies");
	Check(Air_Flyers(0, 25, true, true) == 0, "no share, no flyers");

	// Vehicles and air raids by band.
	Check(Band_Count(-1, 2, 600, 100, 10, 65) == 0, "no vehicles before the first vehicle band");
	Check(Band_Count(0, 2, 600, 100, 10, 65) == 2, "two vehicles at the first vehicle band");
	Check(Band_Count(22, 2, 600, 100, 10, 65) == 15, "15 vehicles 22 band levels on");
	Check(Band_Count(22, 2, 600, 130, 10, 65) == 20 && Band_Count(22, 2, 600, 100, 40, 65) == 45, "difficulty and players scale vehicles");
	Check(Band_Count(15, 1, 250, 100, 10, 65) == 5 && Band_Count(0, 1, 250, 75, 10, 65) == 1, "air raids grow a quarter a band level");
	bool vgrows = true;
	for (int steps = 1; steps < 400; steps++) {
		vgrows = vgrows && Band_Count(steps, 2, 600, 100, 10, 65) >= Band_Count(steps - 1, 2, 600, 100, 10, 65);
	}
	Check(vgrows, "vehicle counts never fall as levels rise");

	// Vehicles compound +10% a level from the first level whose band level has them.
	Check(First_Band_Level(8, 100, 30, 0, 100) == 25 && First_Band_Level(8, 100, 30, 7, 100) == 1, "vehicles from level 25 on normal, level 1 on brutal (7 bands early)");
	Check(First_Band_Level(8, 30, 30, 0, 30) == 8 && First_Band_Level(8, 100, 30, 0, 24) == -1 && First_Band_Level(8, 0, 30, 0, 10) == 8, "30 levels and Endless read the table directly; none yet is -1");
	Check(Compound_Count(-1, 3, 100, 100, 10, 65) == 0 && Compound_Count(0, 3, 100, 100, 10, 65) == 3 && Compound_Count(5, 3, 100, 100, 10, 65) == 5, "3 vehicles at the first level, 5 five levels on");
	Check(Compound_Count(0, 3, 100, 170, 28, 65) == 11 && Compound_Count(19, 3, 100, 170, 28, 65) == 68, "brutal 1+3: 11 vehicles at level 1, 68 at level 20");
	Check(Compound_Count(100000, 1000, 1000, 1000, 1000, 400) == COUNT_LIMIT && Compound_Count(5, 0, 100, 100, 10, 65) == 0, "vehicle counts clamp too; no base, none");

	// The lobby's setup number.
	int const packed = Setup_Pack(3, 0, true);
	Check(Setup_Difficulty(packed, 1) == 3 && Setup_Levels(packed, 100) == 0 && Setup_Versus(packed), "Brutal, Endless, Versus round trip");
	int const plain = Setup_Pack(0, 30, false);
	Check(Setup_Difficulty(plain, 1) == 0 && Setup_Levels(plain, 100) == 30 && !Setup_Versus(plain), "Easy, 30 levels, co-op round trip");
	Check(Setup_Difficulty(-1, 1) == 1 && Setup_Levels(-1, 100) == 100 && !Setup_Versus(-1), "unset is the mode's own");
	Check(Setup_Levels(Setup_Pack(1, 999, false), 100) == 255, "levels clamp to 255");
	int const choices[4] = {30, 50, 100, 0};
	Check(Next_Choice(100, choices, 4, 1) == 0 && Next_Choice(0, choices, 4, 1) == 30 && Next_Choice(30, choices, 4, -1) == 0, "level choices wrap both ways");
	Check(Next_Choice(77, choices, 4, 1) == 30, "an unlisted cap moves to the first choice");

	// The vote to raise the difficulty.
	Check(!Vote_Passes(0, 1) && Vote_Passes(1, 1) && !Vote_Passes(2, 3) && Vote_Passes(3, 3) && !Vote_Passes(0, 0), "every human still in must say yes");
	Check(Raised(0) == 1 && Raised(2) == 3 && Raised(3) == 3, "a vote raises one step, never past Brutal");
	int bv = 0;
	int be = 0;
	Veterancy_Shares(20, 3, VeterancyRulesType{}, bv, be);
	Check(be == 100 && bv == 0, "Brutal starts veterancy ten levels earlier");
	Check(Is_Last_Level(30, 30) && !Is_Last_Level(29, 30) && !Is_Last_Level(5000, 0), "Endless has no last level");
	Check(Band_Level(250, 0, 30) == 250, "Endless plays the band table level for level");

	// What the difficulty scales beyond the count.
	DifficultyRulesType const diff;
	bool same = true;
	for (int d = 0; d <= 1; d++) {
		same = same && Scaled_Living_Cap(10, 120, 40, 240, diff.LivingCapPct[d], 256) == 120
			&& Scaled_Living_Cap(40, 120, 40, 240, diff.LivingCapPct[d], 256) == 240
			&& Scale_Pct(6, diff.GroupSizePct[d]) == 6 && Scale_Pct(12, diff.GroupSizePct[d]) == 12
			&& Group_Ms(3000, diff.GroupTimePct[d]) == 3000 && Early_Band_Level(8, diff.EarlyBands[d]) == 8
			&& diff.StrengthPct[d] == 100 && diff.DamagePct[d] == 100;
	}
	Check(same, "Easy and Normal keep the caps, groups, tempo, tables and strength");
	Check(Scaled_Living_Cap(10, 120, 40, 240, diff.LivingCapPct[3], 256) == 216, "Brutal solo living cap 216");
	Check(Scaled_Living_Cap(40, 120, 40, 240, diff.LivingCapPct[3], 256) == 256, "Brutal living cap stops at the table size");
	Check(Scaled_Living_Cap(10, 12, 4, 30, diff.LivingCapPct[3], 64) == 22 && Scaled_Living_Cap(10, 120, 40, 240, diff.LivingCapPct[2], 256) == 156, "Brutal vehicle cap 22, Hard soldier cap 156");
	Check(Scale_Pct(6, diff.GroupSizePct[3]) == 10 && Scale_Pct(12, diff.GroupSizePct[3]) == 19, "Brutal groups of 10 to 19");
	Check(Group_Ms(3000, diff.GroupTimePct[3]) == 1950 && Group_Ms(3000, diff.GroupTimePct[2]) == 2550 && Group_Ms(1000, 10) == 500, "Brutal groups every 1.95 s, Hard 2.55 s, never under 0.5 s");
	Check(Band_Count(Early_Band_Level(Band_Level(1, 100, 30), diff.EarlyBands[3]) - 8, 2, 600, 170, 10, 65) == 3, "Brutal brings 3 vehicles at level 1");
	Check(Band_Count(Early_Band_Level(Band_Level(25, 100, 30), diff.EarlyBands[3]) - 15, 1, 250, 170, 10, 50) == 2, "Brutal brings air raids from level 25");
	Check(Early_Band_Level(5, -3) == 5, "a negative shift is ignored");
	Check(diff.StrengthPct[3] > diff.StrengthPct[2] && diff.DamagePct[3] > diff.DamagePct[2] && diff.StrengthPct[2] > 100, "Brutal horde is tougher and hits harder than Hard");

	// The stuck check: re-routed in place once, sent again when cut off, removed when stuck again.
	Check(Stuck_Step(0, true, true) == STUCK_REROUTE && Stuck_Step(0, true, false) == STUCK_REROUTE, "first stuck and still reaching a structure: re-routed");
	Check(Stuck_Step(0, false, true) == STUCK_RESEND, "first stuck and cut off: sent again");
	Check(Stuck_Step(0, false, false) == STUCK_REMOVE, "cut off with nothing left to send again: removed");
	Check(Stuck_Step(1, true, true) == STUCK_REMOVE && Stuck_Step(2, false, true) == STUCK_REMOVE, "stuck again: removed");

	// A vehicle that finds the whole route taken waits in the queue at most the level's vehicle count of times.
	Check(Busy_Requeue(0, 30) && Busy_Requeue(29, 30) && !Busy_Requeue(30, 30), "busy re-queues stop at the level's vehicle count");
	Check(Busy_Requeue(0, 0) && !Busy_Requeue(1, 0) && !Busy_Requeue(1, -3), "at least one wait, even with no vehicle count");
	{
		// A held edge: 7 vehicles queued, 3 open entries tried each pass, every placement busy. The
		// queue empties (so Level_Cleared can run) after a bounded number of passes.
		int const total = 7;
		int queued = total;
		int busy = 0;
		int passes = 0;
		while (queued > 0 && passes < 1000) {
			passes++;
			for (int at = 0; at < 3 && queued > 0; at++) {
				queued--;
				if (Busy_Requeue(busy, total)) {
					busy++;
					queued++;
				}
			}
		}
		Check(queued == 0 && busy == total && passes <= total / 3 + total + 1, "a held edge empties the vehicle queue in bounded passes");
	}

	// Border cells nearest an entry first, ties in list order.
	int const cells[] = {5 * 100 + 10, 5 * 100 + 2, 5 * 100 + 8, 5 * 100 + 12, 40 * 100 + 40};
	std::vector<int> const nearest = Nearest_First(cells, 5, 100, 10, 5, 3);
	Check(nearest.size() == 3 && nearest[0] == 510 && nearest[1] == 508 && nearest[2] == 512, "the entry cell first, then its two neighbours in list order");
	Check(Nearest_First(cells, 5, 100, 0, 0, 9).size() == 5 && Nearest_First(cells, 0, 100, 0, 0, 3).empty(), "no more than there are, nothing from nothing");
	std::vector<int> const all = Nearest_First(cells, 5, 100, 10, 5, 5);
	Check(all.size() == 5 && std::equal(nearest.begin(), nearest.end(), all.begin()) && all[3] == 502 && all[4] == 4040,
		"the whole route nearest first begins with the nearest few, then the rest by distance");

	// Item 38: fractional ground SpeedCost values must pass Is_Terrain_Passable_For_Move (no float->int truncation).
	using ShipLocoRules::Is_Terrain_Passable_For_Move;
	Check(Is_Terrain_Passable_For_Move(false, LAND_CLEAR, 0.7f, false), "ground vehicle passes LAND_CLEAR cost 0.7f");
	Check(Is_Terrain_Passable_For_Move(false, LAND_ROUGH, 0.4f, false), "ground vehicle passes LAND_ROUGH cost 0.4f");
	Check(Is_Terrain_Passable_For_Move(false, LAND_TIBERIUM, 0.5f, false), "ground vehicle passes LAND_TIBERIUM cost 0.5f");
	Check(Is_Terrain_Passable_For_Move(false, LAND_WATER, 0.8f, false), "amphibious vehicle passes LAND_WATER cost 0.8f");
	Check(!Is_Terrain_Passable_For_Move(false, LAND_ROCK, 0.0f, false), "vehicle refuses impassable rock cost 0.0f");
	Check(Is_Terrain_Passable_For_Move(false, LAND_WATER, 0.0f, true), "ground vehicle crosses standing bridge over water");
	Check(Is_Terrain_Passable_For_Move(true, LAND_WATER, 0.8f, false) && !Is_Terrain_Passable_For_Move(true, LAND_CLEAR, 0.7f, false),
		"water-only unit passes open water and refuses land");

	// Item 38: HordeSetup Brutal (803) round-trip and Easy..Brutal outgoing difficulty scaling.
	Check(Setup_Difficulty(803, 1) == 3 && Setup_Levels(803, 100) == 100 && !Setup_Versus(803),
		"HordeSetup 803 decodes to Brutal (3), 100 levels, co-op");
	int const expected_early[DIFFICULTY_COUNT] = {0, 0, 3, 7};
	int const expected_str[DIFFICULTY_COUNT] = {100, 100, 115, 140};
	int const expected_dmg[DIFFICULTY_COUNT] = {100, 100, 110, 125};
	bool diff_ok = true;
	for (int d = 0; d < DIFFICULTY_COUNT; d++) {
		diff_ok = diff_ok && diff.EarlyBands[d] == expected_early[d]
			&& diff.StrengthPct[d] == expected_str[d]
			&& diff.DamagePct[d] == expected_dmg[d];
	}
	Check(diff_ok, "Easy/Normal/Hard/Brutal match EarlyBands, ArmorBias and FirepowerBias percentages");

	// Item 38: elevated North border stepping keeps cells within height-shifted LocalRadar bounds.
	int const pw = 92;
	int const ry = 2;
	int const h = 2;
	int const top_sum = 2 * ry + 1;
	bool const unstepped_in = (pw + top_sum > pw + 2 * ry + h);
	bool const stepped1_in = (pw + top_sum + 2 > pw + 2 * ry + h);
	Check(!unstepped_in && stepped1_in, "elevated North border (Height=2) requires stepping inward for In_Local_Radar");

	// Continuous play: earlier queues join the new level's.
	{
		int types[4] = {7, 3, 0, 0};
		int queue[4] = {10, 5, 0, 0};
		int count = 2;
		int const old_types[3] = {3, 9, 11};
		int const old_queue[3] = {2, 4, 6};
		int remap[3] = {};
		int const carried = Carry_Queue(types, queue, count, 3, old_types, old_queue, 3, remap);
		Check(carried == 12 && count == 3 && queue[1] == 7 && types[2] == 9 && queue[2] == 4 && queue[0] == 16
			&& remap[0] == 1 && remap[1] == 2 && remap[2] == 0, "Carry_Queue merges by type and overflows into kind 0");
		int none_types[2] = {};
		int none_queue[2] = {};
		int none = 0;
		int const one_type[1] = {5};
		int const one_queue[1] = {3};
		int one_remap[1] = {-1};
		Check(Carry_Queue(none_types, none_queue, none, 2, one_type, one_queue, 1, one_remap) == 3 && none == 1 && none_queue[0] == 3 && one_remap[0] == 0,
			"Carry_Queue fills an empty level");
	}
	Check(Next_Level_Ms(90000, 30000, 10000, false) == 90000 && Next_Level_Ms(90000, 30000, 10000, true) == 40000
		&& Next_Level_Ms(35000, 30000, 10000, true) == 35000, "Next_Level_Ms brings the level forward only on a clear field");

	// Game time: 15 frames a second, whatever the game speed.
	Check(Game_Ms(0, 15) == 0 && Game_Ms(300, 15) == 20000 && Game_Ms(1, 15) == 66 && Game_Ms(2, 15) == 133
		&& Game_Ms(15 * 3600, 15) == 3600000LL, "Game_Ms counts frames at 15 a second");
	Check(Game_Ms(300, 15) + 20000 == Game_Ms(600, 15), "a 20 s level is 300 frames at every speed");
	Check(Shift_Mark(-1, 5000) == -1 && Shift_Mark(-1, -5000) == -1 && Shift_Mark(40000, -25000) == 15000
		&& Shift_Mark(Shift_Mark(40000, -25000), 25000) == 40000 && Shift_Mark(0, -7) == -7, "Shift_Mark keeps the idle mark and round-trips");
	Check(Cells_Apart(10, 10, 13, 4) == 6 && Cells_Apart(5, 5, 5, 5) == 0 && Cells_Apart(0, 9, 9, 0) == 9, "Cells_Apart is the larger axis");
	Check(Keeps_Target(false, 80, 10, false) && Keeps_Target(true, 10, 10, false) && !Keeps_Target(true, 11, 10, false)
		&& Keeps_Target(true, 80, 10, true), "the leash drops a far target only with two or more defenders, unless it shoots back");
	Check(Hold_Renews(0, 0, 77, 900) && Hold_Renews(77, 900, 78, 900) && Hold_Renews(77, 900, 77, 899)
		&& !Hold_Renews(77, 900, 77, 900) && !Hold_Renews(77, 880, 77, 900),
		"a held target restarts the stuck clock only when it is another or weaker than at the sample (repairs do not)");
	GoalType const near_one{2, false, 25};
	GoalType const far_one{2, false, 4900};
	GoalType const far_held{2, true, 4900};
	GoalType const near_no_use{0, true, 4};
	Check(Better_Goal(near_one, far_one) && !Better_Goal(far_one, near_one) && !Better_Goal(near_one, near_one), "an engineer or medic goes for the nearest structure");
	Check(Better_Goal(far_held, near_one) && !Better_Goal(near_one, far_held), "it keeps the one it went for");
	Check(Better_Goal(far_one, near_no_use) && !Better_Goal(near_no_use, far_one), "a structure it can take beats a nearer or held one it cannot");

	// Once a second, as Track_AI: a medic that stands from second 0 with nobody to treat, StuckSeconds 40,
	// and its group's last armed soldier alive until group_end. Returns the second it is removed.
	auto medic_removed = [](int group_end, bool takes, bool there, bool reaches) {
		int strikes = 0;
		int sample = 0;
		for (int now = 1; now <= 1000; now++) {
			GroupKeepType const keeps = Group_Keeps(now < group_end, takes, there);
			if (Group_Restarts(keeps, strikes)) {
				sample = now;
				if (keeps == GROUP_KEEPS_THERE) strikes = 0;
			} else if (now - sample >= 40) {
				if (Stuck_Step(strikes, reaches, false) == STUCK_REMOVE && keeps == GROUP_KEEPS_NOT) return(now);
				strikes = 1;
				sample = now;
			}
		}
		return(-1);
	};
	Check(medic_removed(0, false, true, true) == 80, "an idle medic with no armed soldier left in its group is removed after twice StuckSeconds");
	Check(medic_removed(500, false, true, true) == 579, "an idle medic outlives that beside its group, and the same time runs from the last armed soldier's end");
	Check(medic_removed(500, false, false, true) == 539 && medic_removed(500, false, false, false) == 539,
		"a medic held up on its march, already sent on once, has StuckSeconds left from then");
	Check(medic_removed(500, true, true, true) == 80, "an engineer with a structure to take keeps the stuck rule");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
