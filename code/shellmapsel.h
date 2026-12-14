/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 campaign mission selection: an Earth map with the campaign's path across it, the
// camera flying from the mission just won to the next one, and each branch as a marker.

#pragma once

#include <string>
#include <vector>

class ScenarioClass;

// One campaign mission as the campaign map knows it.
struct ShellMissionInfoType
{
	std::string Map;		// Its map name without the extension, "GDI5A".
	std::string Code;		// Its number and letter, "7A" for Nod's Sheep's Clothing (NOD6A).
	std::string Name;		// Its name from the mission database, or the map name.
	std::string Place;		// Where it takes place, or empty when the map does not say.
	bool Approx = false;	// Is the place a best guess?
	int Number = 0;			// Its step within the campaign, from 1 (campaignsteps.h).
	std::vector<std::string> Before;	// The missions that lead on to it ("NOD5A"); empty for the first.
};

// Lists the missions of the campaign that opens with the scenario named ("GDI1A.MAP"), in the
// order of its map selection graph, branches included. Empty when the campaign map has no
// missions for it.
std::vector<ShellMissionInfoType> Shell_Campaign_Missions(char const * opening_scenario);

// Finds the map selection stage that leads into the scenario named ("GDI3A.MAP"), for the side
// given and the rules in force, so a campaign can be picked up at that mission. Returns the
// stage's number, or -1 when no stage of the campaign map names the scenario.
int Shell_Campaign_Stage(bool nod, char const * scenario_name);

// Names the mission the campaign map leads into the scenario from ("GDI2A.MAP" for
// "GDI3A.MAP"), for the side given and the rules in force. That mission's closing movies are
// the ones that lead into the scenario. Empty for a campaign's first mission.
std::string Shell_Campaign_Predecessor(bool nod, char const * scenario_name);

// Runs the v2 mission selection for the stage the scenario has reached, and advances the
// scenario the same way the old screen does (its name and its stage). Returns false when the
// shell cannot draw or the stage offers nothing, so the old screen should be used instead.
// A choice of 0 or more opens the screen already landed on that mission (the player came back
// from its briefing); on return it holds the mission picked, counted among the stage's choices.
// When to_menu is given it is set if the player left for the main menu instead of confirming;
// the scenario then names the mission that was on show, for the campaign to resume at.
bool Shell_Map_Selection(ScenarioClass * scenario, int * choice = nullptr, bool * to_menu = nullptr);

// Runs the v2 World Domination Tour map: one Earth with every theatre, the tour's side and
// every contested territory, and the battle launch. Returns 1 when a battle is ready to play,
// 0 when the player went back, and -1 when the shell cannot draw so the old dialogs should be used.
int Shell_WDT_Screen(void);
// The next Shell_WDT_Screen opens with the first front territory selected (false: drop a request not taken).
void Shell_WDT_Request_Front_Select(bool on = true);
void Shell_WDT_Holo_Shoot(char const * folder);

// Test only (-SHELLSHOT=): pictures of the tour map over the whole tour and over each theatre.
void Shell_WDT_Shoot(char const * folder);
