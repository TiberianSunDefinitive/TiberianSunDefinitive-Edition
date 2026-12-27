/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the heights of the rock of mountains and slopes: how a line of the control file is read, and how high a cell counts.

#include "rockrise.h"
#include "sunshadow.h"

#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

}


int main()
{
	using namespace RockRise;

	Check(Level_Of('0') == 0 && Level_Of('9') == 9 && Level_Of('A') == 10 && Level_Of('Z') == 35, "a digit or a letter is a height");
	Check(Level_Of('-') == NONE, "a hyphen is a slot without a tile");
	Check(Level_Of('a') == WRONG && Level_Of(' ') == WRONG && Level_Of('.') == WRONG, "nothing else is one");

	std::vector<std::int8_t> levels;
	Check(Parse("0-3B", 4, levels) && levels == std::vector<std::int8_t>({0, -1, 3, 11}), "a line gives one height for each slot");
	Check(!Parse("0-3", 4, levels) && levels.empty(), "a short line gives none");
	Check(!Parse("0-3B0", 4, levels) && levels.empty(), "nor does a long one");
	Check(!Parse("0?3B", 4, levels) && levels.empty(), "nor one with another character");
	Check(!Parse("", 0, levels) && levels.empty(), "nor a block without slots");

	// The heights count from the block's ground; the cells of a block may lie above it.
	Check(Seen_Level(4, 0, 9) == 13, "rock stands on the ground of its block");
	Check(Seen_Level(5, 1, 9) == 13, "a cell a level up in the block is as high as its rock, not a level more");
	Check(Seen_Level(5, 1, 0) == 5, "a cell never counts as lower than it is");
	Check(Seen_Level(4, 0, NONE) == 4, "a slot without a tile keeps the cell's height");
	Check(Seen_Level(14, 0, 35) == SEEN_MAX, "the highest rock stays within the height maps");
	Check(SEEN_MAX * 104 * 16 + MARK <= 65535, "which hold it with its mark");

	// A slope comes down the step its cells make.
	Check(Slope_Level(8, 4, 3) == 7 && Slope_Level(4, 0, 1) == 5, "the rock of a slope lies below its rim and above its foot");
	Check(Slope_Level(4, 0, NONE) == 4 && Slope_Level(1, 4, 0) == 0 && Slope_Level(14, 0, 35) == SEEN_MAX, "and stays within the height maps");
	Check(Slope_Default(4, 4) == 3 && Slope_Default(0, 4) == 1 && Slope_Default(2, 2) == 2 && Slope_Default(0, 2) == 1 && Slope_Default(0, 0) == 0, "without a line a slope is even, and its foot flat");

	Check(Marked(1664) == 1665 && Unmarked(1665) == 1664 && Unmarked(1664) == 1664, "the mark comes off again");
	Check(MARK == SunShadow::ROCK_MARK, "and is the one the sun shadow looks for");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return Failures == 0 ? 0 : 1;
}
