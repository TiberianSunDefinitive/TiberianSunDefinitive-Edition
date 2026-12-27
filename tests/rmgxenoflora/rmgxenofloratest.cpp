/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules of the generator for the plants of [XenoFlora]: what is read, which species a map gets, and how a colony stands.

#include "rmgxenoflora.h"

#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

using namespace RMGXenoFlora;
using RMGUndergrowth::Offset;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-92s %s\n", what, condition ? "ok" : "FAILED");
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
	Check(Read_Plant("sail,L,XF1LA+XF1LB+XF1LC,65,10,tiberium,yes", plant) && plant.Species == "sail" && plant.Size == BIG && plant.Sprites.size() == 3 && plant.Sprites[2] == "XF1LC",
		"a line gives the species, the size and the sprites");
	Check(plant.Height == 65 && plant.Weight == 10 && plant.Places == TIBERIUM && plant.IsSolid, "its height, how often, where, and whether it stops vehicles");
	Check(Read_Plant(" bulbs , S , XF8SA , 14 , 8 , tiberium + water , no ", plant) && plant.Size == SMALL && plant.Places == (TIBERIUM | WATER) && !plant.IsSolid, "blanks do not matter");
	Check(Read_Plant("a,M,b,1,1,close,no", plant) && plant.Size == MIDDLE && plant.Places == CLOSE, "every size and every place has its name");
	Check(Read_Plant("gold,L,G1,50,9,shore,yes", plant) && plant.Places == SHORE && Read_Plant("red,L,R1,35,8,bluefield,yes", plant) && plant.Places == BLUE_FIELD, "a shore and a blue field are places too");
	Check(Is_Refused("") && Is_Refused("sail,L,XF1LA,65,10,tiberium") && Is_Refused("sail,L,XF1LA,65,10,tiberium,yes,1") && Is_Refused(",,,,,,"), "a line with too few or too many parts is refused");
	Check(Is_Refused("sa il,L,X,65,10,tiberium,yes") && Is_Refused("sail,L,,65,10,tiberium,yes") && Is_Refused("sail,L,A+,65,10,tiberium,yes") && Is_Refused("sail,L,A..B,65,10,tiberium,yes")
		&& Is_Refused("sail,L,A+B+C+D+E+F+G+H+I,65,10,tiberium,yes") && Is_Refused("sail,L,ABCDEFGHIJKLMNOP,65,10,tiberium,yes"), "so is a name no type can have, and too many of them");
	Check(Is_Refused("sail,X,A,65,10,tiberium,yes") && Is_Refused("sail,l,A,65,10,tiberium,yes") && Is_Refused("sail,L,A,65,10,snow,yes") && Is_Refused("sail,L,A,65,10,,yes"),
		"a size or a place nobody knows");
	Check(Is_Refused("sail,L,A,0,10,tiberium,yes") && Is_Refused("sail,L,A,201,10,tiberium,yes") && Is_Refused("sail,L,A,65,0,tiberium,yes") && Is_Refused("sail,L,A,65,101,tiberium,yes")
		&& Is_Refused("sail,L,A,-1,10,tiberium,yes") && Is_Refused("sail,L,A,65,10,tiberium,maybe"), "a number out of its range, and anything but yes or no at the end");
	Check(Is_Refused(std::string(20000, ',')) && Is_Refused("sail,L," + std::string(20000, '+') + ",65,10,tiberium,yes"), "a very long line does no harm");
}

Table Some_Plants()
{
	Table table;
	for (char const * line : {
		"sail,L,A1+A2+A3,65,10,tiberium,yes", "sail,M,A4+A5+A6,44,4,tiberium,yes", "sail,S,A7+A8+A9,27,8,tiberium,no",
		"red,L,B1+B2+B3,30,30,close,yes", "red,M,B4+B5+B6,20,4,close,yes", "red,S,B7+B8+B9,12,8,close,no",
		"quill,L,C1+C2+C3,30,10,tiberium+water,yes", "quill,S,C7,12,8,tiberium+water,no",
		"bulbs,L,D1+D2,30,10,water,yes", "bulbs,S,D3+D4,12,8,water,no",
		"lone,S,E1,12,8,water,no", "giant,L,F1,90,9,tiberium,yes"}) {
		Plant plant;
		if (Read_Plant(line, plant)) table.push_back(plant);
	}
	return table;
}

void Check_Kinds()
{
	Table const table = Some_Plants();
	std::vector<Kind> const kinds = Kinds_Of(table);
	Check(table.size() == 12 && kinds.size() == 4, "a species has a big plant and one that is less grown; others are left out");
	Check(Kinds_Of(Table()).empty(), "an empty list has none");

	Source roll{4711};
	int taken[12] = {};
	bool is_few = true;
	for (int n = 0; n < 4000; n++) {
		std::vector<Kind> const chosen = Choose_Kinds(table, kinds, roll);
		std::set<int> lines;
		for (Kind const & kind : chosen) {
			lines.insert(kind.Lines[BIG]);
			taken[kind.Lines[BIG]]++;
		}
		is_few = is_few && (chosen.size() == 2 || chosen.size() == 3) && lines.size() == chosen.size();
	}
	Check(is_few, "a map has two or three species, none of them twice");
	Check(taken[3] > taken[0] && taken[0] > 500 && taken[6] > 500 && taken[8] > 500, "the one with the greater weight more often, and each its share");
	Check(Choose_Kinds(table, {}, roll).empty() && Choose_Kinds(table, {kinds[0]}, roll).size() == 1, "and no more than there are");

	bool is_right = true;
	for (int n = 0; n < 500; n++) {
		int const small = Colonies_At(12, roll);
		int const large = Colonies_At(200, roll);
		is_right = is_right && Colonies_At(3, roll) == 0 && small == 1 && large >= 1 && large <= 3;
	}
	Check(is_right, "a field has one to three colonies by its size, a few cells have none");
}

void Check_Places()
{
	Table table = Some_Plants();
	for (char const * line : {"gold,L,G1+G2,50,9,shore,yes", "gold,S,G3,20,8,shore,no", "mixed,L,H1,50,9,tiberium+shore,yes", "mixed,S,H2,20,8,tiberium+shore,no",
		"ruby,L,R1,35,8,bluefield,yes", "ruby,M,R2,23,5,bluefield,yes", "ruby,S,R3,15,8,bluefield,no", "opal,L,O1,35,8,bluefield,yes", "opal,S,O2,15,8,bluefield,no"}) {
		Plant plant;
		if (Read_Plant(line, plant)) table.push_back(plant);
	}
	std::vector<Kind> kinds = Kinds_Of(table);
	std::size_t const all = kinds.size();
	std::vector<Kind> const hearts = Take_Kinds(kinds, [&](Kind const & kind) { return Is_Of_Blue_Field(table, kind); });
	std::vector<Kind> const shores = Take_Kinds(kinds, [&](Kind const & kind) { return Is_Of_Shore(table, kind); });
	Check(all == 8 && hearts.size() == 2 && shores.size() == 1 && kinds.size() == 5 && table[shores[0].Lines[BIG]].Species == "gold" && table[hearts[0].Lines[BIG]].Species == "ruby",
		"those of the blue fields and of the shores alone are not drawn with the others");
	Check(Has_Shore(table, shores) && Has_Shore(table, kinds) && !Has_Shore(table, {kinds[0]}), "one that takes a shore among other places is drawn, and known for it");
	int const * const ruby = hearts[0].Lines;
	int const * const opal = hearts[1].Lines;
	using Lines = std::vector<int>;
	Check(Heart_Lines(hearts[0], 5).empty() && Heart_Lines(hearts[0], 6) == Lines{ruby[SMALL]} && Heart_Lines(hearts[0], 25) == Lines{ruby[MIDDLE], ruby[SMALL]}
		&& Heart_Lines(hearts[0], 60) == Lines{ruby[BIG], ruby[MIDDLE], ruby[SMALL]}, "the larger a blue field, the more its one plant has grown, less grown ones where that has no room; a patch has none");
	Check(Heart_Lines(hearts[1], 30) == Lines{opal[SMALL]} && Heart_Lines(hearts[1], 90) == Lines{opal[BIG], opal[SMALL]}, "a size the species lacks is passed over");
	Kind no_small = hearts[0];
	no_small.Lines[SMALL] = -1;
	Check(Heart_Lines(no_small, 6) == Lines{ruby[MIDDLE]}, "without a young one a small field gets the next");

	Source roll{77};
	bool is_right = true;
	for (int n = 0; n < 500; n++) {
		int const some = Shore_Colonies(50, roll);
		int const many = Shore_Colonies(5000, roll);
		is_right = is_right && Shore_Colonies(SHORE_LEAST - 1, roll) == 0 && Shore_Colonies(SHORE_LEAST, roll) == 1 && some >= 1 && some <= 2 && many >= SHORE_MOST / 2 && many <= SHORE_MOST;
	}
	Check(is_right, "a longer shore has more colonies, up to a limit");
}

void Check_Colony()
{
	Table const table = Some_Plants();
	Kind const sail = Kinds_Of(table)[0];
	Source roll{99};
	auto anywhere = [](Offset const &, Plant const &) { return true; };
	bool is_sound = true;
	bool is_apart = true;
	bool is_wall = false;
	int least = 100;
	int most = 0;
	int beside = 0;
	int alike = 0;
	int middles = 0;
	int smalls = 0;
	for (int n = 0; n < 3000; n++) {
		std::vector<Member> const colony = Lay_Colony(table, sail, roll, anywhere);
		least = std::min(least, (int)colony.size());
		most = std::max(most, (int)colony.size());
		is_sound = is_sound && !colony.empty() && colony[0].Line == sail.Lines[BIG] && colony[0].At.X == 0 && colony[0].At.Y == 0;
		for (std::size_t i = 0; i < colony.size(); i++) {
			is_sound = is_sound && table[colony[i].Line].Species == "sail" && (i == 0 || colony[i].Line != sail.Lines[BIG])
				&& colony[i].Sprite >= 0 && colony[i].Sprite < 3 && std::abs(colony[i].At.X) <= COLONY_REACH && std::abs(colony[i].At.Y) <= COLONY_REACH;
			middles += colony[i].Line == sail.Lines[MIDDLE] ? 1 : 0;
			smalls += colony[i].Line == sail.Lines[SMALL] ? 1 : 0;
			for (std::size_t k = 0; k < i; k++) {
				int const cells = std::max(std::abs(colony[i].At.X - colony[k].At.X), std::abs(colony[i].At.Y - colony[k].At.Y));
				is_apart = is_apart && cells > 0;
				is_wall = is_wall || (cells == 1 && table[colony[i].Line].IsSolid && table[colony[k].Line].IsSolid);
				if (cells == 1 && colony[i].Line == colony[k].Line) {
					beside++;
					alike += colony[i].Sprite == colony[k].Sprite ? 1 : 0;
				}
			}
		}
	}
	Check(is_sound, "one big plant in the middle, and less grown ones of its species within reach");
	Check(least == COLONY_LEAST && most == COLONY_MOST, "three to seven of them");
	Check(is_apart && !is_wall, "each has a cell of its own, and none that stops vehicles stands beside another such");
	Check(beside > 1000 && alike * 20 < beside, "neighbours of one size show different sides");
	Check(middles > 1000 && smalls > middles, "there are middle ones, and more small ones");

	auto nowhere = [](Offset const &, Plant const &) { return false; };
	auto alone = [](Offset const & at, Plant const &) { return at.X == 0 && at.Y == 0; };
	auto half = [](Offset const & at, Plant const &) { return at.X >= 0; };
	Check(Lay_Colony(table, sail, roll, nowhere).empty() && Lay_Colony(table, sail, roll, alone).empty(), "without room for three there is no colony");
	bool is_kept = true;
	for (int n = 0; n < 500; n++) {
		for (Member const & member : Lay_Colony(table, sail, roll, half)) is_kept = is_kept && member.At.X >= 0;
	}
	Check(is_kept, "none stands where it may not");

	Source one{12345};
	Source two{12345};
	std::vector<Member> const a = Lay_Colony(table, sail, one, anywhere);
	std::vector<Member> const b = Lay_Colony(table, sail, two, anywhere);
	bool is_same = a.size() == b.size();
	for (std::size_t i = 0; is_same && i < a.size(); i++) {
		is_same = a[i].Line == b[i].Line && a[i].Sprite == b[i].Sprite && a[i].At.X == b[i].At.X && a[i].At.Y == b[i].At.Y;
	}
	Check(is_same, "the same numbers give the same colony");
}

}


int main()
{
	Check_Reading();
	Check_Kinds();
	Check_Places();
	Check_Colony();
	std::printf("%d failures\n", Failures);
	return Failures == 0 ? 0 : 1;
}
