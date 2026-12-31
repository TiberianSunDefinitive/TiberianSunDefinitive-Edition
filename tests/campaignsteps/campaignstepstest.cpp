/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Mission numbers and unlocking from the campaign map's graph. The links are the Tiberian Sun
// MAPSEL.INI graphs reduced to missions (several stages that play one map are one mission).

#include "campaignsteps.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace CampaignSteps;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

std::vector<LinkType> Links(std::vector<std::pair<char const *, char const *>> const & pairs)
{
	std::vector<LinkType> links;
	for (auto const & pair : pairs) {
		links.push_back({pair.first, pair.second});
	}
	return(links);
}

std::string Code(std::vector<StepType> const & steps, char const * map)
{
	for (StepType const & step : steps) {
		if (step.Map == map) return(Code_Of(step));
	}
	return("missing");
}

}


int main(void)
{
	// Nod, as the table of places lists the maps.
	std::vector<std::string> const nod_maps = {"NOD1A", "NOD2A", "NOD3A", "NOD3B", "NOD4A", "NOD4B", "NOD5A", "NOD6A", "NOD6B", "NOD6C",
		"NOD7A", "NOD7B", "NOD8A", "NOD9A", "NOD9B", "NOD10A", "NOD11A", "NOD12A", "NOD12B"};
	std::vector<LinkType> const nod = Links({
		{"NOD1A", "NOD2A"}, {"NOD2A", "NOD3A"}, {"NOD2A", "NOD3B"}, {"NOD3A", "NOD4A"}, {"NOD3A", "NOD4B"}, {"NOD3B", "NOD3A"},
		{"NOD4A", "NOD5A"}, {"NOD4B", "NOD4A"}, {"NOD5A", "NOD6B"}, {"NOD5A", "NOD6C"}, {"NOD6B", "NOD6A"}, {"NOD6C", "NOD6A"},
		{"NOD6A", "NOD7A"}, {"NOD6A", "NOD7B"}, {"NOD7A", "NOD8A"}, {"NOD7B", "NOD7A"}, {"NOD8A", "NOD9A"}, {"NOD8A", "NOD9B"},
		{"NOD9A", "NOD10A"}, {"NOD9B", "NOD10A"}, {"NOD10A", "NOD11A"}, {"NOD11A", "NOD12A"}, {"NOD11A", "NOD12B"}, {"NOD12B", "NOD12A"},
	});
	std::vector<StepType> const nod_steps = Steps_Of("NOD1A", nod_maps, nod);

	Check(Code(nod_steps, "NOD1A") == "1A", "Nod: The Messiah Returns is 1A");
	Check(Code(nod_steps, "NOD3A") == "3A" && Code(nod_steps, "NOD3B") == "3B", "Nod: Hassan's Temple 3A, the optional Free Rebel Commander 3B");
	Check(Code(nod_steps, "NOD4A") == "4A" && Code(nod_steps, "NOD4B") == "4B", "Nod: Eviction Notice 4A, the optional Blackout 4B");
	Check(Code(nod_steps, "NOD6B") == "6A" && Code(nod_steps, "NOD6C") == "6B", "Nod: the two Capture Umagon missions are step 6");
	Check(Code(nod_steps, "NOD6A") == "7A", "Nod: Sheep's Clothing is mission 7");
	Check(Code(nod_steps, "NOD7A") == "8A" && Code(nod_steps, "NOD7B") == "8B", "Nod: Research Facility 8A, the optional Bio-toxin Trucks 8B");
	Check(Code(nod_steps, "NOD8A") == "9A", "Nod: Villainess in Distress is mission 9");
	Check(Code(nod_steps, "NOD9A") == "10A" && Code(nod_steps, "NOD9B") == "10B", "Nod: Nod Presence and Waste Convoys are the alternatives of 10");
	Check(Code(nod_steps, "NOD10A") == "11A" && Code(nod_steps, "NOD11A") == "12A", "Nod: Mammoth Mk II is 11, Jake McNeil 12");
	Check(Code(nod_steps, "NOD12A") == "13A" && Code(nod_steps, "NOD12B") == "13B", "Nod: A New Beginning 13A, the optional Illegal Data Transfer 13B");

	std::vector<std::string> won = {"NOD1A", "NOD2A", "NOD3A", "NOD4A", "NOD5A", "NOD6B", "NOD6A", "NOD7B"};
	Check(Is_Open("NOD7A", "NOD1A", won, nod), "Nod: after the trucks, the Research Facility is open");
	Check(!Is_Open("NOD8A", "NOD1A", won, nod), "Nod: Villainess in Distress waits for the Research Facility");
	Check(!Is_Open("NOD9A", "NOD1A", won, nod) && !Is_Open("NOD9B", "NOD1A", won, nod), "Nod: mission 10 stays locked before 9 is won (the owner's picture)");
	Check(Is_Open("NOD6C", "NOD1A", won, nod), "Nod: the other Capture Umagon can still be played");
	Check(Is_Open("NOD1A", "NOD1A", {}, nod) && !Is_Open("NOD2A", "NOD1A", {}, nod), "Nod: a new campaign opens its first mission only");
	won.push_back("NOD8A");
	Check(Is_Open("NOD9A", "NOD1A", won, nod) && Is_Open("NOD9B", "NOD1A", won, nod), "Nod: the alternatives of a step open together");

	// GDI.
	std::vector<std::string> const gdi_maps = {"GDI1A", "GDI2A", "GDI3A", "GDI3B", "GDI4A", "GDI5A", "GDI5B", "GDI5C", "GDI6A", "GDI6B",
		"GDI7A", "GDI8A", "GDI9A", "GDI9B", "GDI9C", "GDI9D", "GDI10A", "GDI10B", "GDI11A", "GDI12A"};
	std::vector<LinkType> const gdi = Links({
		{"GDI1A", "GDI2A"}, {"GDI2A", "GDI3A"}, {"GDI2A", "GDI3B"}, {"GDI3B", "GDI3A"}, {"GDI3A", "GDI4A"}, {"GDI4A", "GDI5A"},
		{"GDI4A", "GDI5C"}, {"GDI5A", "GDI5B"}, {"GDI5A", "GDI6B"}, {"GDI5C", "GDI6A"}, {"GDI5C", "GDI6B"}, {"GDI5B", "GDI6A"},
		{"GDI5B", "GDI6B"}, {"GDI6A", "GDI6B"}, {"GDI6B", "GDI7A"}, {"GDI7A", "GDI8A"}, {"GDI8A", "GDI9A"}, {"GDI8A", "GDI9B"},
		{"GDI8A", "GDI9D"}, {"GDI9A", "GDI9B"}, {"GDI9A", "GDI9D"}, {"GDI9B", "GDI9D"}, {"GDI9B", "GDI9C"}, {"GDI9C", "GDI9D"},
		{"GDI9D", "GDI10A"}, {"GDI9D", "GDI10B"}, {"GDI10A", "GDI11A"}, {"GDI10B", "GDI11A"}, {"GDI11A", "GDI12A"},
	});
	std::vector<StepType> const gdi_steps = Steps_Of("GDI1A", gdi_maps, gdi);
	Check(Code(gdi_steps, "GDI3A") == "3A" && Code(gdi_steps, "GDI3B") == "3B", "GDI: Crash Site 3A, the optional Train Station 3B");
	Check(Code(gdi_steps, "GDI5A") == "5A" && Code(gdi_steps, "GDI5C") == "5B", "GDI: Radar Array and Rescue Tratos (5C) are step 5");
	Check(Code(gdi_steps, "GDI5B") == "6A" && Code(gdi_steps, "GDI6A") == "6B" && Code(gdi_steps, "GDI6B") == "6C", "GDI: Rescue Tratos after the radar, Vega's Dam and Vega's Base are step 6");
	Check(Code(gdi_steps, "GDI7A") == "7A" && Code(gdi_steps, "GDI8A") == "8A", "GDI: Hammerfest 7, Disrupter Crystals 8");
	Check(Code(gdi_steps, "GDI9C") == "9C" && Code(gdi_steps, "GDI9D") == "9D", "GDI: the optional Power Grid shares step 9 with the Missile Plant");
	Check(Code(gdi_steps, "GDI10A") == "10A" && Code(gdi_steps, "GDI10B") == "10B", "GDI: the two Prototype Facility missions are 10A and 10B");
	Check(Code(gdi_steps, "GDI12A") == "12A", "GDI: Final Conflict is mission 12");

	std::vector<SavedMissionType> const choices = {
		{1, "THE MESSIAH RETURNS"}, {3, "HASSAN'S TEMPLE"}, {3, "FREE REBEL COMMANDER"},
		{6, "CAPTURE UMAGON"}, {6, "CAPTURE UMAGON"}, {7, "SHEEP'S CLOTHING"}
	};
	Check(Saved_Missions(choices, 1, "CUSTOM NAME") == std::vector<int>{0}, "A unique step identifies a renamed save");
	Check(Saved_Missions(choices, 3, "AUTO-SAVE 1: FREE REBEL COMMANDER") == std::vector<int>{2}, "Autosaves identify a side mission by name");
	Check(Saved_Missions(choices, 7, "HASSAN'S TEMPLE") == std::vector<int>{1}, "A side mission can advance the counter beyond the shortest path");
	Check(Saved_Missions(choices, 3, "CUSTOM NAME") == std::vector<int>{1, 2}, "A shared step alone does not identify a branch");
	Check(Saved_Missions(choices, 7, "CAPTURE UMAGON") == std::vector<int>{3, 4}, "Multiple branches can share a briefing");
	Check(Saved_Missions(choices, 0, "").empty(), "An unrecognized save has no matching mission");

	// Firestorm runs straight through.
	std::vector<std::string> const fs_maps = {"FSNOD01", "FSNOD02", "FSNOD03"};
	std::vector<StepType> const fs_steps = Steps_Of("FSNOD01", fs_maps, Links({{"FSNOD01", "FSNOD02"}, {"FSNOD02", "FSNOD03"}}));
	Check(fs_steps.size() == 3 && fs_steps[0].Step == 1 && fs_steps[1].Step == 2 && fs_steps[2].Step == 3, "Firestorm: one mission a step");

	// A map the graph never reaches keeps step 0.
	std::vector<StepType> const stray = Steps_Of("NOD1A", {"NOD1A", "NOD99A"}, Links({{"NOD1A", "NOD2A"}}));
	Check(stray[1].Step == 0, "a map the graph does not reach has no step");

	return(Failures == 0 ? 0 : 1);
}
