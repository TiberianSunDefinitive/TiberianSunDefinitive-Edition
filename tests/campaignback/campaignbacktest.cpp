/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the way back from a campaign briefing to the directive map, with no engine and no game
// data: which button a transition offers, what follows each way a briefing ends, how the side's
// house is found again when the house lists of two missions differ, and that a back never
// returns to the mission just won.

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "campaignback.h"

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");

	if (!condition) {
		Failures++;
	}
}


// House lists as the engine builds them: the rules put four houses first and a map appends its
// own. Leaving a briefing clears the list entirely, and Do_Win then makes the side again by name.
std::vector<char const *> const HousesWon = {"GDI", "Nod", "Neutral", "Special", "Neutral5"};
std::vector<char const *> const HousesNext = {"GDI", "Nod", "Neutral", "Special", "Hassan", "Neutral2", "Neutral3", "Neutral4", "Neutral5", "Hassan2", "SafeHassan"};
std::vector<char const *> const HousesShifted = {"Special", "Neutral", "GDI", "Hassan", "Nod"};


// The count stands for the engine's list, whose slots past it still hold the deleted houses.
int Find(std::vector<char const *> const & houses, char const * name, int count = -1)
{
	return(Campaign_Hop_Find_House(name, count >= 0 ? count : (int)houses.size(), [&houses](int at) {return(houses[at]);}));
}


void Test_Buttons()
{
	Check(Campaign_Hop_Button(-1) == HOP_BUTTON_MAIN_MENU, "no directive map shown: main menu button");
	Check(Campaign_Hop_Button(0) == HOP_BUTTON_BACK, "one target shown, first chosen: back button");
	Check(Campaign_Hop_Button(1) == HOP_BUTTON_BACK, "two targets shown, second chosen: back button");
	Check(Campaign_Hop_Button(2) == HOP_BUTTON_BACK, "three targets shown, third chosen: back button");
}


void Test_Steps()
{
	Check(Campaign_Hop_Step(true, false, 1) == HOP_STEP_CONTINUE, "begun: the mission starts");
	Check(Campaign_Hop_Step(true, false, -1) == HOP_STEP_CONTINUE, "begun with no map shown: the mission starts");
	Check(Campaign_Hop_Step(false, true, 0) == HOP_STEP_REOPEN_MAP, "back after a map: the map opens again");
	Check(Campaign_Hop_Step(false, true, 2) == HOP_STEP_REOPEN_MAP, "back after a three target map: the map opens again");
	Check(Campaign_Hop_Step(false, true, -1) == HOP_STEP_MAIN_MENU, "back with no map: the main menu");
	Check(Campaign_Hop_Step(false, false, 1) == HOP_STEP_CONTINUE, "load failure is not a way back");
	Check(Campaign_Hop_Step(false, false, -1) == HOP_STEP_CONTINUE, "load failure with no map is not a way back");
}


void Test_House()
{
	CampaignHopType hop;
	hop.House = "Nod";
	Check(Find(HousesWon, "Nod") == 1, "side found in the list of the mission won");
	Check(Find(HousesNext, hop.House.c_str()) == 1, "side found again in the next mission's list");
	Check(Find(HousesShifted, hop.House.c_str()) == 4, "side found where a map orders its houses otherwise");
	Check(Find(HousesNext, "Nod", 0) == -1, "a list cleared with the mission finds nothing, so the side is made again");
	Check(Find(HousesNext, "NOD") == 1, "comparison ignores case");
	Check(Find(HousesNext, "Nod2") == -1, "a name that only starts like a house is not found");
	Check(Find(HousesNext, "") == -1, "an empty name finds nothing");
	Check(Find(std::vector<char const *>(), "Nod") == -1, "an empty list finds nothing");
}


// A campaign as Do_Win drives it: each briefing ends in a scripted way and the map shown again
// opens on the choice made next. Records the missions started, in order.
struct CampaignRun {
	std::vector<std::string> Started;
	int Maps = 0;
	int Choice = -1;
	bool Menu = false;
};


CampaignRun Run(std::vector<char const *> const & targets, std::vector<int> const & picks, std::vector<bool> const & backs, bool map_shown)
{
	CampaignRun run;
	size_t pick = 0;
	size_t brief = 0;

	if (map_shown) {
		run.Choice = picks[pick++];
		run.Maps++;
	}
	std::string next = run.Choice >= 0 ? targets[run.Choice] : targets[0];

	for (;;) {
		run.Started.push_back(next);
		bool went_back = brief < backs.size() && backs[brief++];
		CampaignHopStepType step = Campaign_Hop_Step(!went_back, went_back, run.Choice);

		if (step == HOP_STEP_CONTINUE) {
			break;
		}
		if (step == HOP_STEP_MAIN_MENU) {
			run.Menu = true;
			break;
		}
		run.Maps++;
		run.Choice = picks[pick++];
		next = targets[run.Choice];
	}
	return(run);
}


void Test_Flow()
{
	std::vector<char const *> two = {"NOD3A.MAP", "NOD3B.MAP"};

	CampaignRun run = Run(two, {0, 1}, {true, false}, true);
	Check(run.Started.size() == 2 && run.Started[0] == "NOD3A.MAP" && run.Started[1] == "NOD3B.MAP", "two targets: back, then the other target begins");
	Check(run.Maps == 2 && run.Choice == 1 && !run.Menu, "the map opened again once, on the choice made after it");

	run = Run(two, {1, 1}, {true, false}, true);
	Check(run.Started.size() == 2 && run.Started[0] == "NOD3B.MAP" && run.Started[1] == "NOD3B.MAP", "back and the same target again");

	run = Run(two, {0, 1, 0}, {true, true, false}, true);
	Check(run.Started.size() == 3 && run.Maps == 3, "back twice: the map opens each time");

	run = Run({"NOD2A.MAP"}, {0, 0}, {true, false}, true);
	Check(run.Started.size() == 2 && run.Started[0] == "NOD2A.MAP" && run.Started[1] == "NOD2A.MAP", "one target: back reopens the map and the target is chosen again");
	Check(run.Started[0] != "NOD1A.MAP" && run.Started[1] != "NOD1A.MAP", "the mission just won is never started again");

	run = Run({"FSNOD03.MAP"}, {}, {true}, false);
	Check(run.Started.size() == 1 && run.Menu && run.Maps == 0, "no map shown: back means the main menu and no map opens");
	run = Run({"FSNOD03.MAP"}, {}, {false}, false);
	Check(run.Started.size() == 1 && !run.Menu, "no map shown: begin starts the next mission");
}


// A mission started from the mission record: won before, passed by or reached, it leads on from its
// place on the campaign map; only a mission the map does not know is a one-off (stage -1).
void Test_Pick_Stage()
{
	Check(Campaign_Pick_Stage(true, -1) == 0, "the opening mission carries on from the map's first stage");
	Check(Campaign_Pick_Stage(true, 7) == 0, "the opening mission ignores any other stage naming it");
	Check(Campaign_Pick_Stage(false, 5) == 5, "a mission the map names leads on from that stage");
	Check(Campaign_Pick_Stage(false, 0) == 0, "stage 0 found for a later mission still leads on");
	Check(Campaign_Pick_Stage(false, -1) == -1, "a mission the map does not know is a one-off");
	Check(Campaign_Pick_Stage(false, -5) == -1, "any negative lookup is a one-off");
}

}


int main()
{
	Test_Buttons();
	Test_Steps();
	Test_House();
	Test_Flow();
	Test_Pick_Stage();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
