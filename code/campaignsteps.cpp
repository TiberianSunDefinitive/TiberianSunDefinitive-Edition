/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "campaignsteps.h"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <deque>
#include <map>


namespace CampaignSteps {

std::vector<StepType> Steps_Of(std::string const & first, std::vector<std::string> const & maps, std::vector<LinkType> const & links)
{
	// The fewest missions to each one, found breadth first from the first.
	std::map<std::string, int> depth;
	std::deque<std::string> queue;
	depth[first] = 1;
	queue.push_back(first);
	while (!queue.empty()) {
		std::string const at = queue.front();
		queue.pop_front();
		for (LinkType const & link : links) {
			if (link.From == at && depth.find(link.To) == depth.end()) {
				depth[link.To] = depth[at] + 1;
				queue.push_back(link.To);
			}
		}
	}

	// A mission leading back into one no further on shares that one's step; repeated so that a
	// chain of optional missions settles.
	std::map<std::string, int> step = depth;
	for (bool changed = true; changed;) {
		changed = false;
		for (LinkType const & link : links) {
			auto from = step.find(link.From);
			auto to = step.find(link.To);
			if (from == step.end() || to == step.end()) continue;
			if (depth[link.To] <= depth[link.From] && to->second < from->second) {
				from->second = to->second;
				changed = true;
			}
		}
	}

	std::vector<StepType> steps;
	std::map<int, char> letters;
	for (std::string const & map : maps) {
		StepType entry;
		entry.Map = map;
		auto found = step.find(map);
		entry.Step = found != step.end() ? found->second : 0;
		char & letter = letters[entry.Step];
		if (letter == '\0') letter = 'A';
		entry.Letter = letter;
		if (letter < 'Z') letter++;
		steps.push_back(entry);
	}
	return(steps);
}


bool Is_Open(std::string const & map, std::string const & first, std::vector<std::string> const & completed, std::vector<LinkType> const & links)
{
	if (map == first) {
		return(true);
	}
	for (LinkType const & link : links) {
		if (link.To == map && std::find(completed.begin(), completed.end(), link.From) != completed.end()) {
			return(true);
		}
	}
	return(false);
}


std::vector<int> Saved_Missions(std::vector<SavedMissionType> const & missions, unsigned step, std::string_view description)
{
	// An optional mission can advance the counter beyond the shortest path. The mission
	// name at the end of an autosave label then carries more weight than the counter.
	std::vector<int> matches;
	int best = 0;
	for (int i = 0; i < (int)missions.size(); ++i) {
		auto const & mission = missions[i];
		int const score = (step && step == mission.Step ? 1 : 0)
			+ (!mission.Name.empty() && description.ends_with(mission.Name) ? 2 : 0);
		if (!score || score < best) continue;
		if (score > best) matches.clear();
		matches.push_back(i);
		best = score;
	}
	return(matches);
}


std::string Code_Of(StepType const & step)
{
	char text[16];
	std::snprintf(text, sizeof(text), "%d%c", step.Step, step.Letter);
	return(text);
}

}
