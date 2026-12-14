/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The cutscene archive's rules: which movies a campaign lists, where, and which are open. The
// missions here carry the movies the stock maps name (GDI1A, GDI2A, NOD3B and NOD4B share
// GENWIN01 and GENNODL1, as the stock maps do).

#include "cutscenearchive.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace CutsceneArchive;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

EntryType const * Find(std::vector<EntryType> const & entries, char const * name)
{
	for (EntryType const & entry : entries) {
		if (entry.Name == name) return(&entry);
	}
	return(nullptr);
}

std::vector<MissionMoviesType> Missions(bool first_done, bool second_done)
{
	std::vector<MissionMoviesType> missions(3);
	missions[0].Map = "GDI1A";
	missions[0].Completed = first_done;
	missions[0].Movies = {{"INTR0", ROLE_INTRO}, {"PODASSLT", ROLE_VICTORY}, {"GENWIN01", ROLE_DEFEAT}, {"GDI_M02", ROLE_NEXT_BRIEFING}, {"GDI01_SB", ROLE_TRANSMISSION}};
	missions[1].Map = "GDI2A";
	missions[1].Completed = second_done;
	missions[1].Movies = {{"DISKDEST", ROLE_VICTORY}, {"RETRBTN", ROLE_DEFEAT}, {"GDI_M03", ROLE_NEXT_BRIEFING}};
	missions[2].Map = "GDI6B";
	missions[2].Completed = false;
	missions[2].Movies = {{"BEACHEAD", ROLE_VICTORY}, {"GENWIN01", ROLE_DEFEAT}, {"GDI_M07", ROLE_NEXT_BRIEFING}};
	return(missions);
}

}


int main()
{
	{
		std::vector<EntryType> const entries = Build(Missions(false, false));
		bool none_open = true;
		for (EntryType const & entry : entries) none_open = none_open && !entry.Open;
		Check(entries.size() == 10, "every movie named is listed once (GENWIN01 once for two missions)");
		Check(none_open, "nothing is open on a fresh profile");
		Check(Find(entries, "GENWIN01") != nullptr && Find(entries, "GENWIN01")->Mission == 0, "a locked shared movie sits under the first mission naming it");
		Check(entries.front().Name == "INTR0" && entries.front().Role == ROLE_INTRO, "the list opens on the first mission's intro");
	}

	{
		std::vector<EntryType> const entries = Build(Missions(false, true));
		Check(!Find(entries, "INTR0")->Open, "a mission not complete keeps its movies locked");
		Check(Find(entries, "DISKDEST")->Open && Find(entries, "GDI_M03")->Open, "a complete mission opens every movie it names");
		Check(!Find(entries, "BEACHEAD")->Open, "a later mission's movies stay locked");
	}

	{
		std::vector<MissionMoviesType> missions = Missions(false, false);
		missions[2].Completed = true;
		std::vector<EntryType> const entries = Build(missions);
		EntryType const * shared = Find(entries, "GENWIN01");
		Check(shared->Open && shared->Mission == 2, "a shared movie opens with any mission naming it, and is listed there");
		Check(shared->Role == ROLE_DEFEAT, "it keeps the role it has in that mission");
	}

	{
		std::vector<EntryType> const entries = Build(Missions(true, true));
		bool ordered = true;
		for (size_t index = 1; index < entries.size(); index++) {
			EntryType const & a = entries[index - 1];
			EntryType const & b = entries[index];
			ordered = ordered && (a.Mission < b.Mission || (a.Mission == b.Mission && a.Role <= b.Role));
		}
		Check(ordered, "entries follow the missions, then the order a player meets them in");
	}

	{
		// count, then type,param,value,x,y,w,h,waypoint per action: a movie at the transmission
		// window (100), a text trigger (11) and a full-screen movie (10).
		auto const movies = Actions_Movies("3,100,0,44,0,0,0,0,A,11,4,Txt,0,0,0,0,A,10,0,66,0,0,0,0,A", 10, 100);
		Check(movies.size() == 2, "two of three actions play movies");
		Check(movies.size() == 2 && movies[0].first == 44 && !movies[0].second, "the transmission is movie 44, in the window");
		Check(movies.size() == 2 && movies[1].first == 66 && movies[1].second, "the full-screen movie is movie 66");
		Check(Actions_Movies("1,10,0", 10, 100).empty(), "a cut-short entry yields nothing");
	}

	{
		Check(Script_Movie("26,43", 26) == 43, "a team script's Play Movie line names movie 43");
		Check(Script_Movie("8,43", 26) == -1, "other script lines name no movie");
	}

	Check(std::string(Role_Label(ROLE_NEXT_BRIEFING)) == "NEXT BRIEFING", "the PreMapSelect movie is labelled as the next briefing");

	std::printf("%s\n", Failures == 0 ? "All tests passed." : "Some tests FAILED.");
	return(Failures == 0 ? 0 : 1);
}
