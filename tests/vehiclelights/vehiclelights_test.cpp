/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies regenerated vehicle/infantry/aircraft light tables, structure placed lamps, and game-clock easing.

#include "gameclock.h"
#include "structlamps_data.h"
#include "vehiclelamps_data.h"
#include "vehiclelights_data.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

template <typename T, size_t N>
T const * Find_Named(T const (&table)[N], char const * name)
{
	for (size_t i = 0; i < N; i++) {
		if (std::strcmp(table[i].Name, name) == 0) {
			return &table[i];
		}
	}
	return nullptr;
}

template <typename T, size_t N>
bool Has_No_Duplicates(T const (&table)[N])
{
	std::unordered_set<std::string> seen;
	for (size_t i = 0; i < N; i++) {
		if (!seen.insert(table[i].Name).second) {
			return false;
		}
	}
	return true;
}

int Count_Structure_Lamps(char const * image)
{
	int count = 0;
	for (StructurePlacedLamp const & lamp : StructurePlacedLamps) {
		if (std::strcmp(lamp.Image, image) == 0) {
			count++;
		}
	}
	return count;
}

}


int main()
{
	Check(Has_No_Duplicates(VehicleLightDefs), "VehicleLightDefs has no duplicate unit names");
	Check(Has_No_Duplicates(VehicleLampDefs), "VehicleLampDefs has no duplicate unit names");

	char const * const td_vehicles[] = {
		"TD1TNK", "TD2TNK", "TD4TNK", "TDJEEP", "TDM113", "TDMLRS", "TDARTY", "TDFTNK"
	};
	for (char const * name : td_vehicles) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, name);
		VehicleLampDef const * pd = Find_Named(VehicleLampDefs, name);
		char msg[128];
		std::snprintf(msg, sizeof(msg), "TD vehicle %s has real VehicleLightDefs & VehicleLampDefs bounds", name);
		bool const not_generic = (ld != nullptr) && !(ld->HeadFwd == 100 && ld->HeadHalf == 50 && ld->TailBack == 100 && ld->TailHalf == 55);
		bool const real_lamp = (pd != nullptr) && !(pd->Fwd == 100 && pd->Side == 50 && pd->Height == 90);
		Check(not_generic && real_lamp, msg);
	}

	char const * const replaced[] = { "NLPST", "NMCV", "REPAIR" };
	for (char const * name : replaced) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, name);
		VehicleLampDef const * pd = Find_Named(VehicleLampDefs, name);
		char msg[128];
		std::snprintf(msg, sizeof(msg), "%s replaced generic (100, 50, 90) placeholder", name);
		bool const real_light = (ld != nullptr) && !(ld->HeadFwd == 100 && ld->HeadHalf == 50 && ld->TailBack == 100 && ld->TailHalf == 55);
		bool const real_lamp = (pd != nullptr) && !(pd->Fwd == 100 && pd->Side == 50 && pd->Height == 90);
		Check(real_light && real_lamp, msg);
	}
	VehicleLampDef const * nlpst_lamp = Find_Named(VehicleLampDefs, "NLPST");
	Check(nlpst_lamp != nullptr && (nlpst_lamp->Flags & VLAMP_FOUND) != 0, "NLPST lamp position resolved from PCACHE voxels");

	char const * const new_infantry[] = {
		"E1", "E2", "E3", "MEDIC", "JUMPJET", "GHOST", "ENGINEER", "CYBORG",
		"WEEDGUY", "CYC2", "ELCAD", "CHAMSPY", "MWMN", "UMAGON", "MUTANT",
		"MUTANT3", "MHIJACK", "SLAV", "OXANNA", "TRATOS", "HUEY"
	};
	for (char const * name : new_infantry) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, name);
		VehicleLampDef const * pd = Find_Named(VehicleLampDefs, name);
		char msg[128];
		std::snprintf(msg, sizeof(msg), "infantry %s carries single helmet/suit lamp", name);
		Check(ld != nullptr && (ld->Flags & (VLF_ONE_HEAD | VLF_NO_TAIL)) == (VLF_ONE_HEAD | VLF_NO_TAIL)
			&& pd != nullptr && pd->Height > 100, msg);
	}

	char const * const aircraft[] = {
		"FIREHAWK", "ORCA", "ORCAB", "ORCATRAN", "TRNSPORT", "APACHE", "SCRIN", "DSHP"
	};
	for (char const * name : aircraft) {
		VehicleLightDef const * ld = Find_Named(VehicleLightDefs, name);
		char msg[128];
		std::snprintf(msg, sizeof(msg), "aircraft %s has airframe bounds and VLF_AIRCRAFT", name);
		Check(ld != nullptr && (ld->Flags & VLF_AIRCRAFT) != 0 && ld->HeadFwd > 0 && ld->HeadHalf > 0 && ld->TailBack > 0, msg);
	}

	char const * const structures[] = { "GAAIRS", "GADROP", "GARADR", "NALASR", "NAGATE_A", "NAGATE_B" };
	for (char const * image : structures) {
		char msg[128];
		std::snprintf(msg, sizeof(msg), "StructurePlacedLamps defines lights for %s", image);
		Check(Count_Structure_Lamps(image) > 0, msg);
	}
	bool all_valid_placed = true;
	for (StructurePlacedLamp const & lamp : StructurePlacedLamps) {
		if (lamp.Image == nullptr || lamp.Frame0 > lamp.Frame1 || lamp.Weight <= 0.0f
			|| lamp.Red < 0.0f || lamp.Red > 1.0f || lamp.Green < 0.0f || lamp.Green > 1.0f || lamp.Blue < 0.0f || lamp.Blue > 1.0f) {
			all_valid_placed = false;
		}
	}
	Check(all_valid_placed, "all StructurePlacedLamps entries have valid colors and frames");

	double last_s = 0.0;
	bool clock_init = false;
	Check(GameClock::Step_Dt(10.0, last_s, clock_init, 0.1f) == 0.0f && clock_init, "GameClock::Step_Dt initializes cleanly to zero dt");
	Check(GameClock::Step_Dt(10.0, last_s, clock_init, 0.1f) == 0.0f, "GameClock::Step_Dt returns zero when game clock is paused");
	float const step_dt = GameClock::Step_Dt(10.05, last_s, clock_init, 0.1f);
	Check(std::fabs(step_dt - 0.05f) < 1.0e-5f, "GameClock::Step_Dt measures positive game dt");
	Check(std::fabs(GameClock::Step_Dt(15.0, last_s, clock_init, 0.1f) - 0.1f) < 1.0e-6f, "GameClock::Step_Dt clamps stalls to max_dt");
	Check(GameClock::Step_Dt(1.0, last_s, clock_init, 0.1f) == 0.0f && last_s == 1.0, "GameClock::Step_Dt resets safely on scenario rewind");

	Check(GameClock::Ease_Factor(11.0f, 0.0f) == 0.0f, "GameClock::Ease_Factor freezes (0) when paused");
	float const k_coarse = GameClock::Ease_Factor(11.0f, 1.0f / 15.0f);
	float const k_fine = GameClock::Ease_Factor(11.0f, 1.0f / 60.0f);
	float const rem_coarse = 1.0f - k_coarse;
	float const rem_fine4 = std::pow(1.0f - k_fine, 4.0f);
	Check(std::fabs(rem_coarse - rem_fine4) < 1.0e-5f, "GameClock::Ease_Factor is frame-rate independent");

	std::printf("%s\n", Failures == 0 ? "all checks passed" : "CHECKS FAILED");
	return(Failures == 0 ? 0 : 1);
}
