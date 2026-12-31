/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator's undergrowth: what is read from a control file, which plant grows where, how a
// group of them stands, and how Tiberium changes them and the trees.

#include "rmgundergrowth.h"

#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <utility>
#include <vector>

using namespace RMGUndergrowth;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

struct Source
{
	std::uint32_t State;
	int operator()(int lo, int hi)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return lo + (int)(State % (std::uint32_t)(hi - lo + 1));
	}
};

bool Is_Refused(std::string const & line)
{
	Plant plant;
	return !Read_Plant(line, plant);
}

void Check_Reading()
{
	Plant plant;
	Check(Read_Plant("PFERN01,fern,clear+green+rough,wood,24,9,8,no", plant) && plant.Name == "PFERN01" && plant.Kind == "fern", "a line gives name and kind");
	Check(plant.Grounds == (CLEAR | GREEN | ROUGH) && plant.Places == WOOD && plant.Height == 24 && plant.Clump == 9 && plant.Weight == 8 && !plant.IsSolid,
		"where it grows, its height, how many stand together, how often, and whether it blocks");
	Check(Read_Plant(" TREE24 , log , rough , wood + bank , 40 , 1 , 2 , yes ", plant) && plant.Places == (WOOD | BANK) && plant.IsSolid, "blanks do not matter");
	Check(Read_Plant("X,y,sand+swamp+dry,open+log+shore+tiberium,1,1,1,no", plant) && plant.Grounds == (SAND | SWAMP | DRY) && plant.Places == (OPEN | LOG | SHORE | TIBERIUM),
		"every ground and every place has its name");
	Check(Is_Refused("") && Is_Refused(",,,,,,,") && Is_Refused("PFERN01") && Is_Refused("PFERN01,fern,clear,wood,24,9,8") && Is_Refused("PFERN01,fern,clear,wood,24,9,8,no,1"),
		"a line with too few or too many parts is refused");
	Check(Is_Refused("A NAME,fern,clear,wood,24,9,8,no") && Is_Refused("PFERN..01,fern,clear,wood,24,9,8,no") && Is_Refused("ABCDEFGHIJKLMNOP,fern,clear,wood,24,9,8,no")
		&& Is_Refused("PFERN01,,clear,wood,24,9,8,no") && Is_Refused("%s%s%n,fern,clear,wood,24,9,8,no"), "so is a name no type can have");
	Check(Is_Refused("P,k,grass,wood,24,9,8,no") && Is_Refused("P,k,Clear,wood,24,9,8,no") && Is_Refused("P,k,clear+,wood,24,9,8,no") && Is_Refused("P,k,+clear,wood,24,9,8,no")
		&& Is_Refused("P,k,,wood,24,9,8,no") && Is_Refused("P,k,clear,roof,24,9,8,no") && Is_Refused("P,k,clear,,24,9,8,no"), "a ground or a place nobody knows");
	Check(Is_Refused("P,k,clear,wood,0,9,8,no") && Is_Refused("P,k,clear,wood,201,9,8,no") && Is_Refused("P,k,clear,wood,24,0,8,no") && Is_Refused("P,k,clear,wood,24,21,8,no")
		&& Is_Refused("P,k,clear,wood,24,9,0,no") && Is_Refused("P,k,clear,wood,24,9,101,no") && Is_Refused("P,k,clear,wood,24,9,-1,no") && Is_Refused("P,k,clear,wood,99999999999,9,8,no")
		&& Is_Refused("P,k,clear,wood,24,9,8x,no"), "a number out of its range");
	Check(Is_Refused("P,k,clear,wood,24,9,8,maybe") && Is_Refused("P,k,clear,wood,24,9,8,") && Is_Refused("P,k,clear,wood,24,9,8,1"), "and anything but yes or no at the end");
	std::string const many(20000, '+');
	Check(Is_Refused("P,k," + many + ",wood,24,9,8,no") && Is_Refused(std::string(20000, 'P') + ",k,clear,wood,24,9,8,no") && Is_Refused(std::string(20000, ',')), "a very long line does no harm");
}

Table Some_Plants()
{
	Table table;
	for (char const * line : {
		"FERN,fern,rough,wood,24,9,8,no", "BIGFERN,fern,rough,wood,26,3,4,no", "LOWFERN,fern,rough+green,wood+bank,16,6,6,no", "STUMP,fern,rough,wood,60,1,2,yes",
		"RUSH,swamp,swamp+clear,bank,22,14,8,no", "KELP,wrack,sand,shore,8,12,8,no", "CAPS,fungus,rough,log,12,5,5,no"}) {
		Plant plant;
		if (Read_Plant(line, plant)) table.push_back(plant);
	}
	return table;
}

void Check_Choice()
{
	Table const table = Some_Plants();
	Source roll{4711};
	Need need;
	need.Ground = ROUGH;
	need.Places = WOOD;
	int taken[7] = {};
	bool is_fitting = true;
	for (int n = 0; n < 4000; n++) {
		int const line = Choose_Plant(table, need, roll);
		is_fitting = is_fitting && line >= 0 && line <= 3;
		if (line >= 0) taken[line]++;
	}
	Check(is_fitting, "only what grows on the ground and at the place is taken");
	Check(taken[0] > taken[1] && taken[1] > taken[3] && taken[3] > 100, "and more often what has the greater weight");

	need.IsLow = true;
	need.IsInGroup = true;
	need.Highest = 24;
	int const beside[] = {0};
	need.Beside = beside;
	need.BesideCount = 1;
	bool is_low = true;
	for (int n = 0; n < 200; n++) is_low = is_low && Choose_Plant(table, need, roll) == 2;
	Check(is_low, "in a group none is taller than asked for, blocks beside another, stands alone or repeats its neighbour");

	need = Need();
	need.Ground = ROUGH;
	need.Places = WOOD | LOG;
	need.Kind = "fungus";
	Check(Choose_Plant(table, need, roll) == 6, "a kind can be asked for");
	need.Kind = "moss";
	Check(Choose_Plant(table, need, roll) == -1, "without a plant that fits there is none");
	need = Need();
	Check(Choose_Plant(table, need, roll) == -1 && Choose_Plant(Table(), need, roll) == -1, "nor on ground that is none, nor out of an empty table");
}

void Check_Groups()
{
	Source roll{99};
	Plant plant;
	Read_Plant("FERN,fern,rough,wood,24,9,8,no", plant);
	int least = 100;
	int most = 0;
	for (int n = 0; n < 1000; n++) {
		int const size = Group_Size(plant, roll);
		least = std::min(least, size);
		most = std::max(most, size);
	}
	Check(least == 3 && most == 9, "a group has a third of the clump at least, and never more");
	plant.Clump = 1;
	Check(Group_Size(plant, roll) == 1, "a plant that stands alone is a group of one");

	bool is_round = true;
	bool is_ordered = true;
	bool is_open = true;
	std::size_t fewest = 100;
	for (int n = 0; n < 500; n++) {
		int const reach = 2 + n % 4;
		std::vector<Offset> const cells = Group_Cells(reach, roll);
		std::set<std::pair<int, int>> places;
		int sides[4] = {};
		for (Offset const & cell : cells) {
			is_round = is_round && places.insert({cell.X, cell.Y}).second && (cell.X != 0 || cell.Y != 0) && cell.X * cell.X + cell.Y * cell.Y <= reach * reach + 1;
			sides[0] += cell.X > 0 && std::abs(cell.X) > std::abs(cell.Y);
			sides[1] += cell.X < 0 && std::abs(cell.X) > std::abs(cell.Y);
			sides[2] += cell.Y > 0 && std::abs(cell.Y) > std::abs(cell.X);
			sides[3] += cell.Y < 0 && std::abs(cell.Y) > std::abs(cell.X);
		}
		for (std::size_t i = 0; i < cells.size(); i++) {
			for (std::size_t k = i + 1; k < cells.size(); k++) {
				is_ordered = is_ordered && 2 * (cells[i].X * cells[i].X + cells[i].Y * cells[i].Y) <= 2 * (cells[k].X * cells[k].X + cells[k].Y * cells[k].Y) + 5;
			}
		}
		is_open = is_open && *std::min_element(sides, sides + 4) <= reach * reach / 2;
		if (reach == 3) fewest = std::min(fewest, cells.size());
	}
	Check(is_round, "the cells of a group lie round its first plant, none twice");
	Check(is_ordered, "from the inside out");
	Check(is_open && fewest >= 6, "with a side left open, and room enough");
	Check(Highest_At(60, 1) == 60 && Highest_At(60, 4) == 45 && Highest_At(60, 9) == 30 && Highest_At(9, 2) == 28 && Highest_At(9, 9) == 22, "the sizes fall outward, and low growth counts as one height");
	Check(Group_Cells(-5, roll).size() <= 8 && Group_Cells(1000, roll).size() < 200, "a reach that makes no sense is cut to one that does");
}

void Check_Stages()
{
	Source roll{7};
	int stages[10][STAGES] = {};
	for (int distance = 0; distance < 10; distance++) {
		for (int n = 0; n < 2000; n++) stages[distance][Stage_Of(distance, roll)]++;
	}
	Check(stages[1][2] > 1300 && stages[1][1] > 200 && stages[1][0] > 50, "beside Tiberium most plants are changed, some touched, a few healthy");
	Check(stages[4][1] > 1100 && stages[4][2] > 100 && stages[4][0] > 300, "further off most are touched");
	Check(stages[7][1] > 100 && stages[7][2] == 0 && stages[8][1] == 0 && stages[8][2] == 0, "a few run ahead, and then all are healthy");
}

void Check_Trees()
{
	Source roll{31};
	int conifers = 0;
	for (int tree = -1; tree <= TREES + 1; tree++) conifers += Is_Conifer(tree);
	Check(conifers == 16 && Is_Dead_Tree(12) && Is_Dead_Tree(13) && !Is_Conifer(12) && !Is_Conifer(18), "of the twenty trees sixteen are conifers and two are dead");

	bool is_kept = true;
	for (int tree = 1; tree <= TREES; tree++) is_kept = is_kept && Tree_Of(tree, ~(1u << tree), false, roll) == tree;
	Check(is_kept, "a tree keeps its picture while no other one near it has the same");
	bool is_other = true;
	std::set<int> taken;
	unsigned const beside = 1u << 3 | 1u << 11 | 1u << 20;
	for (int n = 0; n < 500; n++) {
		int const tree = Tree_Of(n % 2 == 0 ? 3 : 11, beside, false, roll);
		is_other = is_other && Is_Conifer(tree) && tree != 3 && tree != 20;
		taken.insert(tree);
	}
	Check(is_other && taken.size() == 14, "else it is any conifer that does not stand there");
	Check(Tree_Of(12, 0, false, roll) == 12 && Is_Conifer(Tree_Of(12, 0, true, roll)) && Tree_Of(4, 0, true, roll) == 4, "beside a dead trunk a second one becomes a conifer");
	Check(Tree_Of(5, ~0u, true, roll) == 5, "and where every picture stands the tree stays as it is");

	Check(Distance(0, 0) == 0 && Distance(1, 0) == 100 && Distance(-3, 4) == 500 && Distance(1, 1) == 141 && Distance(11, 11) == 1555, "distances are true to a hundredth of a cell");
	int least = 1000;
	int most = -1000;
	int steepest = 0;
	bool is_same = true;
	bool is_salted = false;
	for (int y = 0; y < 200; y++) {
		for (int x = 0; x < 200; x++) {
			int const height = Slow_Noise(x, y, 4711);
			least = std::min(least, height);
			most = std::max(most, height);
			steepest = std::max({steepest, std::abs(height - Slow_Noise(x + 1, y, 4711)), std::abs(height - Slow_Noise(x, y + 1, 4711))});
			is_same = is_same && height == Slow_Noise(x, y, 4711);
			is_salted = is_salted || height != Slow_Noise(x, y, 4712);
		}
	}
	Check(least >= -100 && least < -70 && most <= 100 && most > 70 && steepest <= 36, "the noise stays in its bounds and changes slowly");
	Check(is_same && is_salted && Slow_Noise(-5, -9, 7) == Slow_Noise(0, 0, 7), "it comes from its number alone, and off the map it does no harm");

	auto const no_jitter = [](int, int) { return 0; };
	Check(Tree_Stage(149, 0, no_jitter) == 2 && Tree_Stage(150, 0, no_jitter) == 1, "changed trees stop at 1.5 cells");
	auto const typical = [](int lo, int) { return lo < 0 ? 0 : 50; };
	Check(Tree_Stage(319, 0, typical) == 1 && Tree_Stage(320, 0, typical) == 0, "most touched trees stop at 3.2 cells");
	Check(Tree_Stage(479, 0, no_jitter) == 1 && Tree_Stage(480, 0, no_jitter) == 0, "the last touched trees stop at 4.8 cells");

	int stages[16][STAGES] = {};
	for (int cells = 0; cells < 16; cells++) {
		for (int n = 0; n < 2000; n++) stages[cells][Tree_Stage(cells * 100, 0, roll)]++;
	}
	Check(stages[1][2] > 1300 && stages[1][1] > 200 && stages[1][0] > 200, "beside a field most trees are changed, some touched, a few healthy");
	Check(stages[2][1] > 1600 && stages[2][2] == 0 && stages[2][0] > 200, "behind them most are touched");
	Check(stages[4][1] > 250 && stages[4][1] < 500 && stages[4][2] == 0 && stages[6][0] == 2000, "a few stand further off, and then all are healthy");
	int shifted = 0;
	for (int n = 0; n < 2000; n++) shifted += Tree_Stage(200, -100, roll) == 2;
	Check(shifted > 900, "the noise pushes the belt out and in");
}

void Check_Feet()
{
	Check(Things_At_Feet(-3) == 0 && Things_At_Feet(2) == 0 && Things_At_Feet(90) == 30 && Things_At_Feet(100000) == MOST_AT_FEET, "one thing lies for three cells of a mountain's foot, up to a limit");
	int near = 0;
	int far_off = 0;
	int joined = 0;
	for (int y = 0; y < 100; y++) {
		for (int x = 0; x < 100; x++) {
			bool const is_far = Is_Tongue(2, x, y, 99);
			near += Is_Tongue(1, x, y, 99);
			far_off += is_far;
			joined += is_far && Is_Tongue(1, x, y, 99);
		}
	}
	Check(near > 6500 && near < 9500 && far_off > 2000 && far_off < 5000 && joined == far_off && !Is_Tongue(3, 5, 5, 99), "rough ground lies along most of it, and reaches out in tongues");
}

void Check_Limits()
{
	Check(Plant_Limit(0) == 0 && Plant_Limit(-50) == 0 && Plant_Limit(6600) == 330 && Plant_Limit(66000) == 700 && Plant_Limit(2000000000) == 700, "one plant to twenty cells, and seven hundred at most");
	Check(Moisture(SAND, SHORE) > Moisture(CLEAR, BANK) && Moisture(CLEAR, BANK | WOOD) == Moisture(SWAMP, BANK) && Moisture(CLEAR, BANK) > Moisture(ROUGH, WOOD)
		&& Moisture(ROUGH, WOOD) > Moisture(DRY, BANK) && Moisture(DRY, OPEN) > Moisture(CLEAR, OPEN) && Moisture(CLEAR, OPEN) > 0, "thickest by the water, then among trees, thin in the open");
}

}


int main()
{
	Check_Reading();
	Check_Choice();
	Check_Groups();
	Check_Stages();
	Check_Trees();
	Check_Feet();
	Check_Limits();
	std::printf("%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
