/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "shellscore.h"

#include <cstdint>
#include <string>
#include <vector>

class FileEntryClass;

// A save without highlights can leave the preview caption empty.
std::vector<std::string> Save_Highlights(FileEntryClass const & entry);


namespace SaveHighlights {

// Only numeric events go into the optional stream, so shared saves never carry profile names here.
enum class Moment : uint32_t {
	NO_MOMENT = 0,
	FIRST_CONTACT = 1,
	STRUCTURE_LOST = 2,
	ARMY_LEAD = 3,
	HILL_TAKEN = 4,
	EMERGENCY = 5,
	LOCKDOWN = 6,
	RIOT = 7,
	STATION_LOST = 8,
	EVACUATION = 9,
};


struct Record
{
	uint32_t Version = 1;
	int32_t Seconds = 0;
	int32_t Kills = 0;
	int32_t Losses = 0;
	Moment Event = Moment::NO_MOMENT;
	int32_t EventSeconds = 0;
};

static_assert(sizeof(Record) == 24);

bool Capture(Record & record);


inline char const * Caption(Moment event)
{
	switch (event) {
		case Moment::FIRST_CONTACT: return("First contact");
		case Moment::STRUCTURE_LOST: return("First structure lost");
		case Moment::ARMY_LEAD: return("Took the lead in army value");
		case Moment::HILL_TAKEN: return("First to take the hill");
		case Moment::EMERGENCY: return("City enters emergency response");
		case Moment::LOCKDOWN: return("Citywide lockdown declared");
		case Moment::RIOT: return("Riot police mobilized");
		case Moment::STATION_LOST: return("Emergency station destroyed");
		case Moment::EVACUATION: return("First hospital evacuation");
		default: return(nullptr);
	}
}


inline std::vector<std::string> Lines(Record const & record)
{
	if (record.Version != 1 || record.Seconds < 0 || record.Kills < 0 || record.Losses < 0) return {};

	std::vector<std::string> lines;
	char const * caption = Caption(record.Event);
	if (caption != nullptr && record.EventSeconds >= 0 && record.EventSeconds <= record.Seconds) {
		lines.push_back(Shell_Score_Clock(record.EventSeconds) + "  " + caption);
	}
	std::string stats;
	if (lines.empty() || record.Seconds != record.EventSeconds) stats = Shell_Score_Clock(record.Seconds);
	if (record.Kills || record.Losses) {
		if (!stats.empty()) stats += "  \xC2\xB7  ";
		stats += std::to_string(record.Kills) + (record.Kills == 1 ? " kill" : " kills");
		stats += "  \xC2\xB7  " + std::to_string(record.Losses) + (record.Losses == 1 ? " loss" : " losses");
	}
	if (!stats.empty()) lines.push_back(stats);
	return(lines);
}

}
