/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The order of a campaign's missions, worked out from its map selection graph (MAPSEL.INI): which
// mission leads on to which.
//
// A mission's step is the fewest missions it takes to reach it, the campaign's first mission
// being step 1. An optional mission that leads back into a mission of its own step or an earlier
// one shares that step: Nod's Free Rebel Commander (3B) is played on the way to Hassan's Temple
// (3A), so both are step 3. The map names' own numbers are not the order: Nod's 6A, Sheep's
// Clothing, comes after 6B or 6C, Capture Umagon, and is step 7.

#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace CampaignSteps {

struct LinkType
{
	std::string From;		// A mission's map, "NOD5A".
	std::string To;			// A mission it leads on to, "NOD6B".
};

struct StepType
{
	std::string Map;
	int Step = 0;			// From 1; 0 when the graph never reaches the map.
	char Letter = 'A';		// Its place among the missions of its step, from A.
};

// The steps of the maps given, which are lettered within a step in the order given. Names are
// compared as given; the caller makes them alike (no extension, one case).
std::vector<StepType> Steps_Of(std::string const & first, std::vector<std::string> const & maps, std::vector<LinkType> const & links);

// Is the mission open to play: the campaign's first, or one that a completed mission leads to?
bool Is_Open(std::string const & map, std::string const & first, std::vector<std::string> const & completed, std::vector<LinkType> const & links);

// A legacy save identifies a mission by the running counter and the player's description.
// Supply names and description in one case. Tied branches may share the same briefing.
struct SavedMissionType
{
	unsigned Step;
	std::string Name;
};

std::vector<int> Saved_Missions(std::vector<SavedMissionType> const & missions, unsigned step, std::string_view description);

// A mission's number and letter as the mission list shows it, "7A".
std::string Code_Of(StepType const & step);

}
