/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "cutscenearchive.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>


namespace CutsceneArchive {

char const * Role_Label(RoleType role)
{
	switch (role) {
		case ROLE_INTRO: return("INTRODUCTION");
		case ROLE_BRIEFING: return("BRIEFING");
		case ROLE_OPENING: return("OPENING");
		case ROLE_SCRIPTED: return("IN MISSION");
		case ROLE_TRANSMISSION: return("TRANSMISSION");
		case ROLE_VICTORY: return("VICTORY");
		case ROLE_DEFEAT: return("DEFEAT");
		case ROLE_AFTERMATH: return("AFTERMATH");
		case ROLE_NEXT_BRIEFING: return("NEXT BRIEFING");
		case ROLE_ENDING: return("ENDING");
		default: break;
	}
	return("");
}


std::vector<EntryType> Build(std::vector<MissionMoviesType> const & missions)
{
	struct FoundType
	{
		int First = -1;			// The first mission naming it.
		int FirstDone = -1;		// The first complete mission naming it.
		int Order = 0;			// The order it was first met in.
	};
	std::map<std::string, FoundType> found;
	int order = 0;
	for (int index = 0; index < (int)missions.size(); index++) {
		for (MovieRefType const & movie : missions[index].Movies) {
			if (movie.Name.empty()) continue;
			FoundType & entry = found[movie.Name];
			if (entry.First < 0) {
				entry.First = index;
				entry.Order = order++;
			}
			if (missions[index].Completed && entry.FirstDone < 0) {
				entry.FirstDone = index;
			}
		}
	}

	std::vector<std::pair<int, EntryType>> listed;
	for (auto const & [name, where] : found) {
		EntryType entry;
		entry.Name = name;
		entry.Open = where.FirstDone >= 0;
		entry.Mission = entry.Open ? where.FirstDone : where.First;

		// The role it has in the mission it is listed under; the earliest when it has two there.
		entry.Role = ROLE_COUNT;
		for (MovieRefType const & movie : missions[entry.Mission].Movies) {
			if (movie.Name == name && movie.Role < entry.Role) entry.Role = movie.Role;
		}
		listed.push_back({where.Order, entry});
	}

	std::stable_sort(listed.begin(), listed.end(), [](auto const & a, auto const & b) {
		if (a.second.Mission != b.second.Mission) return(a.second.Mission < b.second.Mission);
		if (a.second.Role != b.second.Role) return(a.second.Role < b.second.Role);
		return(a.first < b.first);
	});

	std::vector<EntryType> entries;
	for (auto const & item : listed) entries.push_back(item.second);
	return(entries);
}


std::vector<std::pair<int, bool>> Actions_Movies(char const * line, int play_movie, int play_ingame_movie)
{
	std::vector<std::pair<int, bool>> movies;
	if (line == nullptr) return(movies);

	std::vector<std::string> fields;
	std::string field;
	for (char const * at = line; ; at++) {
		if (*at == ',' || *at == '\0') {
			fields.push_back(field);
			field.clear();
			if (*at == '\0') break;
		} else if (*at != ' ' && *at != '\t') {
			field += *at;
		}
	}
	if (fields.empty()) return(movies);

	// Each action takes eight fields after the count: type, parameter kind, value, four of
	// rectangle, and the waypoint.
	int const count = atoi(fields[0].c_str());
	for (int action = 0; action < count; action++) {
		size_t const at = 1 + (size_t)action * 8;
		if (at + 2 >= fields.size()) break;
		int const type = atoi(fields[at].c_str());
		if (type == play_movie || type == play_ingame_movie) {
			movies.push_back({atoi(fields[at + 2].c_str()), type == play_movie});
		}
	}
	return(movies);
}


int Script_Movie(char const * line, int play_movie)
{
	if (line == nullptr) return(-1);
	char const * comma = strchr(line, ',');
	if (comma == nullptr || atoi(line) != play_movie) return(-1);
	return(atoi(comma + 1));
}

}
