/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

// Original score numbering, the mission-song decision and the front-end screen scores.

#include "themeplan.h"

#include <cstdio>

namespace {

using namespace ThemePlan;

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

int Index_Of(std::vector<std::string> const & list, char const * name)
{
	for (std::size_t i = 0; i < list.size(); i++) {
		if (Same_Name(list[i].c_str(), name)) return((int)i);
	}
	return(-1);
}

void Test_Order(void)
{
	// A THEME01.INI that numbers its own list, leaves out the Firestorm scores and lists TIMEBOMB.
	std::vector<std::string> listed = {"INTRO", "VALVES1B", "TIMEBOMB", "SCORE", "MAPS", "COMMANDO", "GOTAPRES", "timebomb"};
	std::vector<std::string> order = Build_Theme_Order(listed);
	Check(Index_Of(order, "TIMEBOMB") == 11, "TIMEBOMB keeps number 11");
	Check(Index_Of(order, "WHATLURK") == 12, "WHATLURK keeps number 12");
	Check(Index_Of(order, "SCORE") == 19 && Index_Of(order, "MAPS") == 20, "SCORE and MAPS keep 19 and 20");
	Check(Index_Of(order, "IONSTORM") == 21, "IONSTORM is 21");
	Check(Index_Of(order, "SLAVESYS") == 29, "SLAVESYS is 29, the number maps use");
	Check(Index_Of(order, "DMACHINE") == 31, "the last Firestorm score is 31");
	Check(Index_Of(order, "COMMANDO") == 32 && Index_Of(order, "GOTAPRES") == 33, "new names follow the originals in file order");
	Check(order.size() == 34, "a name listed twice is kept once");
	Check(Index_Of(order, "TIME") == -1, "a part of a name matches nothing");
}

void Test_Choice(void)
{
	MissionSongState s;
	Check(Choose_Mission_Song(s) == MISSION_SONG_LEGACY, "skirmish and multiplayer keep the old behaviour");
	s.SinglePlayer = true;
	s.Known = s.Available = s.InPlaylist = s.Audible = true;
	Check(Choose_Mission_Song(s) == MISSION_SONG_START, "a mission's song starts");
	s.Playing = true;
	Check(Choose_Mission_Song(s) == MISSION_SONG_KEEP, "a song already playing is not started again");
	s.Playing = false;
	s.InPlaylist = false;
	Check(Choose_Mission_Song(s) == MISSION_SONG_SKIP, "a score the player removed from the playlist is not forced");
	s.InPlaylist = true;
	s.Audible = false;
	Check(Choose_Mission_Song(s) == MISSION_SONG_SKIP, "music off forces nothing");
	s.Audible = true;
	s.Available = false;
	Check(Choose_Mission_Song(s) == MISSION_SONG_SKIP, "a missing score file forces nothing");
	s.Available = true;
	s.Known = false;
	Check(Choose_Mission_Song(s) == MISSION_SONG_SKIP, "a mission with no song forces nothing");
}

void Test_Screens(void)
{
	Check(std::strcmp(Screen_Score(SCREEN_CAMPAIGN_MAP, false), "MAPS") == 0, "Tiberian Sun's mission selection plays MAPS");
	Check(std::strcmp(Screen_Score(SCREEN_CAMPAIGN_MAP, true), "FSMAP") == 0, "a Firestorm mission selection plays FSMAP");
	Check(std::strcmp(Screen_Score(SCREEN_TOUR_SIDE, true), "FSMAP") == 0, "the tour's side choice plays FSMAP");
	Check(std::strcmp(Screen_Score(SCREEN_TOUR_MAP, true), "MAPS") == 0, "the tour's territory map plays MAPS");
	Check(Screen_Score(SCREEN_MAIN_MENU, false) == NULL, "the main menu is chosen elsewhere");
}

}

int main(void)
{
	Test_Order();
	Test_Choice();
	Test_Screens();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
