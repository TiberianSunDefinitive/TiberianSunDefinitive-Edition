/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins how a computer opponent's level becomes the handicap its house plays on, with no engine
// and no game data: an Easy seat plays the weakest rules table and a Hard seat the strongest,
// the mapping undoes itself, out of range values land on the nearest level, and the launch file
// convention (handicap 0 is the hardest opponent) agrees with it.

#include <cstdio>
#include <cstring>

#include "computerlevel.h"

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");

	if (!condition) {
		Failures++;
	}
}


void Test_Levels()
{
	Check(Computer_Handicap(DIFF_EASY) == DIFF_HARD, "easy opponent plays handicap 2");
	Check(Computer_Handicap(DIFF_NORMAL) == DIFF_NORMAL, "medium opponent plays handicap 1");
	Check(Computer_Handicap(DIFF_HARD) == DIFF_EASY, "hard opponent plays handicap 0");

	Check(std::strcmp(Handicap_Table_Name(Computer_Handicap(DIFF_EASY)), "Difficult") == 0, "easy opponent reads [Difficult], the weakest table");
	Check(std::strcmp(Handicap_Table_Name(Computer_Handicap(DIFF_NORMAL)), "Normal") == 0, "medium opponent reads [Normal]");
	Check(std::strcmp(Handicap_Table_Name(Computer_Handicap(DIFF_HARD)), "Easy") == 0, "hard opponent reads [Easy], the strongest table");
}


void Test_Order()
{
	// A lower handicap is a stronger house, so a harder level must never give a higher one.
	bool ordered = true;
	for (int level = DIFF_EASY; level < DIFF_HARD; level++) {
		if (!(Computer_Handicap(level + 1) < Computer_Handicap(level))) {
			ordered = false;
		}
	}
	Check(ordered, "each harder level plays a stronger handicap");
}


void Test_Inverse()
{
	bool round = true;
	for (int level = DIFF_EASY; level <= DIFF_HARD; level++) {
		if (Computer_Level(Computer_Handicap(level)) != level) {
			round = false;
		}
	}
	Check(round, "the level of a level's handicap is that level");

	Check(std::strcmp(Computer_Level_Name(Computer_Level(0)), "Hard") == 0, "handicap 0 is named Hard, as the launch file treats it");
	Check(std::strcmp(Computer_Level_Name(Computer_Level(2)), "Easy") == 0, "handicap 2 is named Easy");
}


void Test_Range()
{
	Check(Computer_Handicap(-1) == DIFF_HARD, "a level below Easy plays as Easy");
	Check(Computer_Handicap(5) == DIFF_EASY, "a level above Hard plays as Hard");
	Check(std::strcmp(Computer_Level_Name(9), "Hard") == 0, "a name above Hard reads Hard");
	Check(std::strcmp(Handicap_Table_Name(-3), "Easy") == 0, "a table below 0 reads [Easy]");
}

}


int main()
{
	Test_Levels();
	Test_Order();
	Test_Inverse();
	Test_Range();

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
