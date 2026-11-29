/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Horde Defence: level counts, the mix by largest remainder, veterancy shares and wave pay.

#include "hordewave.h"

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

	// Solo Normal with the 100-level defaults.
	Check(Count(1, 100, 10, rules) == 11, "solo normal level 1 brings 11");
	Check(Count(10, 100, 10, rules) == 40, "solo normal level 10 brings 40");
	Check(Count(30, 100, 10, rules) == 116, "solo normal level 30 brings 116");
	Check(Count(50, 100, 10, rules) == 208, "solo normal level 50 brings 208");
	Check(Count(100, 100, 10, rules) == 508, "solo normal level 100 brings 508");
	Check(Count(100, 100, 40, rules) == 1499, "four players at level 100 bring 1499");
	Check(Count(200, 130, 40, rules) == 5400, "four players on hard at level 200 bring 5400");
	Check(Count(1, 75, 10, rules) == 8&& Count(1, 130, 10, rules) == 14, "easy and hard scale the count");
	Check(Count(0, 100, 10, rules) == 0, "level 0 brings nobody");
	bool rises = true;
	for (int level = 2; level <= 200; level++) {
		rises = rises && Count(level, 100, 10, rules) > Count(level - 1, 100, 10, rules) && Count(level, 75, 10, rules) > Count(level - 1, 75, 10, rules);
	}
	Check(rises, "the count rises with every level to 200");

	// The 30-level plan's rules, passed explicitly.
	CountRulesType thirty;
	thirty.Base = 6;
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

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
