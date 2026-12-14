/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The cutscene archive's rules, apart from the engine so they can be tested alone: which movies
// a campaign lists, under which mission each is listed, and whether it is open. A movie opens
// when a mission that names it is complete; nothing else opens one.

#pragma once

#include <string>
#include <utility>
#include <vector>

namespace CutsceneArchive {

// Where a movie plays in a mission, in the order a player meets them there.
enum RoleType {
	ROLE_INTRO,				// [Basic] Intro, or the side's intro ahead of a first mission.
	ROLE_BRIEFING,			// [Basic] Brief.
	ROLE_OPENING,			// [Basic] Action: plays as the mission starts.
	ROLE_SCRIPTED,			// A trigger's or a team script's full-screen Play Movie.
	ROLE_TRANSMISSION,		// A trigger's Play Ingame Movie: the transmission window.
	ROLE_VICTORY,			// [Basic] Win.
	ROLE_DEFEAT,			// [Basic] Lose.
	ROLE_AFTERMATH,			// [Basic] PostScore.
	ROLE_NEXT_BRIEFING,		// [Basic] PreMapSelect: leads into the mission that follows.
	ROLE_ENDING,			// What a mission that ends the campaign plays once it is won.

	ROLE_COUNT
};

char const * Role_Label(RoleType role);

// A movie as a map names it: its name in capitals with no extension.
struct MovieRefType
{
	std::string Name;
	RoleType Role = ROLE_VICTORY;
};

// One mission of a campaign, in the campaign's order.
struct MissionMoviesType
{
	std::string Map;
	bool Completed = false;
	std::vector<MovieRefType> Movies;
};

// One line of a campaign's archive.
struct EntryType
{
	std::string Name;
	RoleType Role = ROLE_VICTORY;
	int Mission = -1;		// The mission it is listed under, an index into the missions given.
	bool Open = false;
};

// Lists every movie the campaign's missions name, each once. A movie opens when any mission
// naming it is complete, and is then listed under the first such mission; a locked movie is
// listed under the first mission naming it. Within a mission the entries follow the role order.
std::vector<EntryType> Build(std::vector<MissionMoviesType> const & missions);

// The movie numbers a map's [Actions] entry plays: true for a full-screen movie, false for the
// transmission window. The entry is "count,action,param,value,x,y,w,h,waypoint,..." as stored.
std::vector<std::pair<int, bool>> Actions_Movies(char const * line, int play_movie, int play_ingame_movie);

// The movie number a team script line ("26,43") plays, or -1.
int Script_Movie(char const * line, int play_movie);

}
