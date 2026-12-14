/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>
#include <vector>

// What a player leaving a campaign briefing needs from the mission just won, and the decisions
// that follow. It has no engine dependencies so a test can run it without game assets.

// The house index of a side differs from one mission to the next, since each map brings its own
// house list, so the side is kept by name and found again in the list of the mission then loaded.
struct CampaignHopType {
	std::string Name;
	unsigned short Stage = 0;
	std::string House;
	int Scenario = 0;
	int Addon = 0;
	std::vector<std::string> Movies;
};

enum CampaignHopButtonType {
	HOP_BUTTON_MAIN_MENU,
	HOP_BUTTON_BACK
};

enum CampaignHopStepType {
	HOP_STEP_CONTINUE,
	HOP_STEP_REOPEN_MAP,
	HOP_STEP_MAIN_MENU
};

// BACK where a directive map was shown (the choice is its selection); the main menu where none was.
inline CampaignHopButtonType Campaign_Hop_Button(int choice)
{
	return(choice >= 0 ? HOP_BUTTON_BACK : HOP_BUTTON_MAIN_MENU);
}

// What the campaign does once the briefing is over. A briefing that failed to load for another
// reason is not a way back and is left to the caller.
inline CampaignHopStepType Campaign_Hop_Step(bool started, bool went_back, int choice)
{
	if (started || !went_back) {
		return(HOP_STEP_CONTINUE);
	}
	return(choice >= 0 ? HOP_STEP_REOPEN_MAP : HOP_STEP_MAIN_MENU);
}

// The map selection stage a mission started from the campaign page's mission record carries on
// from when it is won: the campaign map's first stage for the campaign's opening mission, else the
// stage that names the mission (found_stage, -1 where none does). Whether the mission was won
// before, passed by or is the one the campaign has reached does not matter: played again and won,
// it leads on to the map selection and the next mission as it does the first time. Only a mission
// the campaign map does not know (-1) has no place to lead on from and is played as a one-off.
inline int Campaign_Pick_Stage(bool opening, int found_stage)
{
	if (opening) {
		return(0);
	}
	return(found_stage >= 0 ? found_stage : -1);
}

// Finds a house in the current list by name, comparing without regard to case. The result is -1
// when the list has no such house.
template <typename NameAt>
int Campaign_Hop_Find_House(std::string const & name, int count, NameAt name_at)
{
	for (int index = 0; index < count; index++) {
		char const * candidate = name_at(index);
		if (candidate == nullptr || name.size() != std::char_traits<char>::length(candidate)) {
			continue;
		}
		bool same = true;
		for (size_t at = 0; at < name.size() && same; at++) {
			char a = name[at];
			char b = candidate[at];
			if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
			if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
			same = a == b;
		}
		if (same) {
			return(index);
		}
	}
	return(-1);
}
