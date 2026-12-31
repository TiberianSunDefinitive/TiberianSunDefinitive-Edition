/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 score screen for skirmish and multiplayer rounds: the outcome, each side's tallies,
// army value over the match and the moments that decided it.

#pragma once

#include <cstdio>
#include <string>
#include <vector>

// Watches the match as it runs, for the army value graph and the key moments. Called once a
// game frame; it only reads the game, so it has no effect on the simulation.
void Shell_Score_Sample(void);
void Shell_Score_Match_Loaded(void);


inline std::string Shell_Score_Clock(int seconds)
{
	char text[32];
	if (seconds >= 3600) {
		std::snprintf(text, sizeof(text), "%d:%02d:%02d", seconds / 3600, seconds / 60 % 60, seconds % 60);
	} else {
		std::snprintf(text, sizeof(text), "%02d:%02d", seconds / 60, seconds % 60);
	}
	return(text);
}

// Shows the score screen for the round just finished. Returns false when the shell cannot
// draw, so the old screen should be used instead. With fighting the local player is beaten and
// leaves while others fight on: they are given no result and nobody is named the winner.
bool Shell_Score_Screen(bool won, bool fighting = false);

struct ShellScoreMomentType
{
	int Seconds;
	int House;			// Index into Houses, or -1 for the battle as a whole.
	std::string Text;
};

// What the watcher has seen of the match, each list indexed by house.
struct ShellScoreRecordType
{
	std::vector<int> Times;					// Seconds into the match of each graph point.
	std::vector<std::vector<int>> Army;		// Each house's army value at each graph point.
	std::vector<bool> Fighting;				// Does the house take part, rather than sit it out?
	std::vector<int> UnitsBuilt;
	std::vector<int> StructuresBuilt;
	std::vector<ShellScoreMomentType> Moments;
};

// Hands over the watcher's record of the match just ended, with a last graph point added at
// the end. Returns false when nothing of the match was watched.
bool Shell_Score_Record(ShellScoreRecordType & record);

// A house's army value at the watcher's latest graph point, or -1; reads only.
int Shell_Score_Army(int house);

// Are the two houses, by their index into Houses, on one team? The teams stay as they were before the first house fell.
bool Shell_Score_Same_Team(int house, int other);

// What the player chose on the campaign debrief.
enum ShellDebriefType {
	SHELL_DEBRIEF_NONE = -1,		// The shell cannot draw; use the old screens.
	SHELL_DEBRIEF_CONTINUE = 0,		// On to the next mission.
	SHELL_DEBRIEF_RETRY = 1,		// Play the lost mission again.
	SHELL_DEBRIEF_MENU = 2,			// Back to the main menu.
	SHELL_DEBRIEF_LOAD = 3			// Pick a saved game (lost missions only).
};

// Shows the v2 debrief for the campaign mission just won or lost. Returns SHELL_DEBRIEF_NONE
// when the shell cannot draw, so the old screens should be used instead.
int Shell_Debrief_Screen(bool won);
