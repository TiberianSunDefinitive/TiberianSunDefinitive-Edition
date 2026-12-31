/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 mission record: each campaign's completed missions with the medal earned on each,
// and the way to play any of them again. A mission's medal is the hardest difficulty it has
// been won on: gold for hard, silver for medium, bronze for easy.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

class ShellCanvasClass;

// The ranks a completed mission can hold. They match the difficulty the mission was won on,
// so a difficulty can be used as a rank directly; unranked is a mission won before ranks
// were kept, with nothing to say how hard it was.
enum ShellRankType {
	SHELL_RANK_UNRANKED = -1,
	SHELL_RANK_BRONZE,
	SHELL_RANK_SILVER,
	SHELL_RANK_GOLD,

	SHELL_RANK_COUNT
};

// How far the active profile has taken one campaign.
struct ShellCampaignTallyType
{
	int Total = 0;			// The campaign's missions, counting the branches of one as one.
	int Done = 0;			// How many of those have been won, by any branch.
	int Medals[SHELL_RANK_COUNT] = {0, 0, 0};	// Best medal for each completed mission, across its branches.
	int Unranked = 0;		// Completed missions with no ranked wins.
};

// Returns the selected difficulty, or -1 on cancel.
int Shell_Choose_Difficulty(int initial);
char const * Shell_Rank_Difficulty(int rank);
unsigned Shell_Rank_Color(int rank);

// Draws a rank's medal centred on cx, cy, with r the radius of its disc in design units. Each
// rank has its own emblem as well as its own metal, so it reads without the colour.
void Shell_Draw_Medal(ShellCanvasClass & canvas, float cx, float cy, float r, int rank);

ShellCampaignTallyType Shell_Campaign_Tally(int campaign);

// Recover a stock mission's briefing picture even when starting from a saved game.
bool Shell_Mission_Still(char const * scenario, std::vector<uint32_t> & pixels, int & width, int & height);

struct ShellSaveMissionType
{
	std::string Map;
	std::vector<std::string> Movies;
};

// Ambiguous branches expose only shared footage, without a map.
ShellSaveMissionType Shell_Save_Mission(int campaign, unsigned step, std::string const & title, char const * scenario);

// Where each mission of a campaign stands for the active profile, in the mission record's order.
struct ShellMissionStandingType
{
	std::string Map;
	std::string Code;
	std::string Name;
	int Number = 0;
	bool Completed = false;
	bool Locked = true;		// Further on than the player has been; the record keeps its name out of sight.
};
std::vector<ShellMissionStandingType> Shell_Campaign_Standing(int campaign);

// Shows the campaign's mission record. Returns 1 when the player asked to play a mission,
// which is then set to start in place of the campaign's opening, as the campaign itself picked
// up there: won, it leads on to the map selection and the next mission, whether it was won
// before, passed by or is the one the campaign has reached. Only a mission the campaign map has
// no place for is played as a one-off. Returns 0 when they backed out, and -1 when the shell cannot draw. The campaign's
// rules must be in force, since the mission names and the campaign map are read under them.
int Shell_Missions_Screen(int campaign, bool nod, char const * title);
// Test only (HoloShot, HoloShotSet=p2b; queue/w2/holopages-2520.md, part 2): the mission record on the holotable
// (stills p2_missions_<scheme>_open, _selection and p2_missions_difficulty).
void Shell_Missions_Holo_Shoot(char const * folder, char const * scheme, int campaign, bool nod, char const * title);

// The mission a campaign carries on with for the active profile (the holotable menu's CONTINUE tile).
struct ShellCampaignNextType
{
	bool Valid = false;		// There is a mission the campaign has reached and not won.
	bool UnderWay = false;	// A mission of it has been played, won or lost.
	std::string Code;
	std::string Name;
	int Difficulty = 1;		// As the mission record would offer it.
	std::string Last;		// When a mission of the campaign was last won, "YYYY-MM-DD HH:MM:SS", or empty.
	std::string LastName;	// The mission won then.
	int Done = 0;
	int Total = 0;
};
ShellCampaignNextType Shell_Campaign_Next(int campaign);
// Fetches both continuation state and medal tally in one pass over CAMPAIGN.INI.
void Shell_Campaign_Summary(int campaign, ShellCampaignNextType & next, ShellCampaignTallyType & tally);

// Sets that mission to start as the campaign itself, the way the mission record's CONTINUE CAMPAIGN
// does. Returns 1 when it is set, 0 when the campaign has no such mission. The campaign's rules must
// be in force.
int Shell_Campaign_Continue(int campaign, bool nod, int difficulty);

// Test only ([Benchmark] MissionStartProbe=yes, viewdiag.cpp): logs, for every mission of the
// campaign, the map selection stage a start from the mission record would carry on from, and
// whether it leads on or is a one-off. The campaign's rules must be in force.
void Shell_Missions_Start_Probe(int campaign, bool nod);

// Test only ([Benchmark] ReplayAdvanceProbe=yes, viewdiag.cpp): records the scenario as won in the
// scratch profile, reads the mission record back, checks the row is completed, and starts it through
// Start_Row as clicking REPLAY MISSION does.
bool Shell_Missions_Replay_Bench(int campaign, bool nod, char const * scenario_name);
