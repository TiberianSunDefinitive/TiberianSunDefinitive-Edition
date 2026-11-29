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
// been won on: gold for hard, silver for normal, bronze for easy.

#pragma once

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
	int Medals[SHELL_RANK_COUNT] = {0, 0, 0};	// Medals held, one for each mission branch won.
	int Unranked = 0;		// Branches won before ranks were kept.
};

char const * Shell_Rank_Name(int rank);
char const * Shell_Rank_Difficulty(int rank);
unsigned Shell_Rank_Color(int rank);

// Draws a rank's medal centred on cx, cy, with r the radius of its disc in design units. Each
// rank has its own emblem as well as its own metal, so it reads without the colour.
void Shell_Draw_Medal(ShellCanvasClass & canvas, float cx, float cy, float r, int rank);

ShellCampaignTallyType Shell_Campaign_Tally(int campaign);

// Shows the campaign's mission record. Returns 1 when the player asked to play a mission,
// which is then set to start in place of the campaign's opening: a mission already won, or one
// passed by, as a one-off replay, and the mission the campaign has reached as the campaign
// itself. Returns 0 when they backed out, and -1 when the shell cannot draw. The campaign's
// rules must be in force, since the mission names and the campaign map are read under them.
int Shell_Missions_Screen(int campaign, bool nod, char const * title);
