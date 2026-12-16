/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The announcer line for another house's defeat: commander recordings for computers, stock lines for humans.

#include "speechdefeat.h"
#include "aiprofile.h"

#include <cstdio>


namespace {

using namespace SpeechDefeatLogic;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


auto const ALL = [](VoxType) { return(true); };
auto const NONE = [](VoxType) { return(false); };
auto const ONLY_COMPUTER = [](VoxType voice) { return(voice == VOX_COMPUTER_WAS_DEFEATED); };


void Test_Commander_With_Recording(void)
{
	Check(Defeat_Line(false, false, "Col. Traynor", true, true, ALL) == VOX_DEFEATED_GDI_TRAYNOR, "GDI commander is named");
	Check(Defeat_Line(false, false, "Brother Malachi", true, true, ALL) == VOX_DEFEATED_NOD_MALACHI, "Nod commander is named");
	Check(Defeat_Line(false, false, "Lt. Col. Reyes", true, true, ALL) == VOX_DEFEATED_GDI_REYES, "two-word rank is matched whole");
	Check(Defeat_Line(false, false, "Brother Drakov", true, true, ALL) == VOX_DEFEATED_NOD_DRAKOV, "Brother Drakov is named");
	Check(Defeat_Line(false, false, "Gen. Moros", true, true, ALL) == VOX_DEFEATED_NOD_MOROS, "General Moros is named");
	Check(Defeat_Line(false, true, "Sub-Cdr. Kael", true, true, ALL) == VOX_DEFEATED_NOD_KAEL, "a computer reported as resigned is named as defeated");
}


void Test_Commander_Without_Recording(void)
{
	Check(Defeat_Line(false, false, "Col. Traynor", true, true, ONLY_COMPUTER) == VOX_COMPUTER_WAS_DEFEATED, "commander without a recording: computer line");
	Check(Defeat_Line(false, false, "Col. Traynor", true, true, NONE) == VOX_PLAYER_WAS_DEFEATED, "no new recording at all: stock defeat line");
	Check(Defeat_Line(false, true, "Col. Traynor", true, true, NONE) == VOX_PLAYER_WAS_DEFEATED, "no new recording, resigned computer: stock defeat line");
	Check(Defeat_Line(false, false, "Computer", true, true, ALL) == VOX_COMPUTER_WAS_DEFEATED, "unnamed computer: computer line");
}


void Test_Custom_Name(void)
{
	Check(Commander_Line("Major Payne") == VOX_NONE, "custom roster name has no recording");
	Check(Defeat_Line(false, false, "Major Payne", true, true, ALL) == VOX_COMPUTER_WAS_DEFEATED, "custom roster name: computer line");
	Check(Commander_Line("col. traynor") == VOX_NONE, "name match is exact");
	Check(Commander_Line(nullptr) == VOX_NONE, "no name: no commander line");
}


void Test_Human(void)
{
	Check(Defeat_Line(true, false, "Col. Traynor", true, true, ALL) == VOX_PLAYER_WAS_DEFEATED, "human named like a commander: stock defeat line");
	Check(Defeat_Line(true, true, "Player", true, true, ALL) == VOX_PLAYER_HAS_RESIGNED, "resigned human: resignation line");
	Check(Defeat_Line(true, true, "Player", true, false, ALL) == VOX_PLAYER_WAS_DEFEATED, "resigned human without the resignation line: defeat line");
}


void Test_Option_Off(void)
{
	Check(Defeat_Line(false, false, "Col. Traynor", false, false, ALL) == VOX_PLAYER_WAS_DEFEATED, "option off: computer gets the stock defeat line");
	Check(Defeat_Line(false, true, "Col. Traynor", false, false, ALL) == VOX_PLAYER_WAS_DEFEATED, "option off: resigned computer gets the stock defeat line");
	Check(Defeat_Line(true, true, "Player", false, false, ALL) == VOX_PLAYER_WAS_DEFEATED, "option off: resigned human gets the stock defeat line");
}


void Test_Roster_Matches_Defaults(void)
{
	bool same = sizeof(COMMANDERS) / sizeof(COMMANDERS[0]) == 2 * AIProfile::DEFAULT_COMMANDERS_PER_SIDE;
	for (int side = 0; side < 2; side++) {
		for (int index = 0; index < AIProfile::DEFAULT_COMMANDERS_PER_SIDE; index++) {
			int const side_index = side == 0 ? AIProfile::SIDE_GDI_IDX : AIProfile::SIDE_NOD_IDX;
			same = same && Commander_Line(AIProfile::Default_Commander_Name(side_index, index)) == COMMANDERS[side * AIProfile::DEFAULT_COMMANDERS_PER_SIDE + index].Voice;
		}
	}
	Check(same, "every default commander has its own line, in roster order");
	bool defeat_lines = true;
	for (CommanderLine const & line : COMMANDERS) {
		defeat_lines = defeat_lines && Is_Defeat_Line(line.Voice);
	}
	Check(defeat_lines && Is_Defeat_Line(VOX_COMPUTER_WAS_DEFEATED), "commander and computer lines are defeat lines");
	Check(!Is_Defeat_Line(VOX_PLAYER_WAS_DEFEATED) && !Is_Defeat_Line(VOX_ION_STORM_CLEAR), "other lines are not");
}

}


int main(void)
{
	Test_Commander_With_Recording();
	Test_Commander_Without_Recording();
	Test_Custom_Name();
	Test_Human();
	Test_Option_Off();
	Test_Roster_Matches_Defaults();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
