/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include <cctype>

/// <summary>
/// Pure classification and presentation helpers for vehicles deployed as structures
/// (GATICK, GAARTY, DJUGG, GADPSA, MSTL, DGWEAP, DNWEAP, etc.). Presentation only.
/// </summary>
namespace DeployedVehicle {

	inline bool Is_Deployed_Vehicle_Flags(bool is_building, bool has_undeploys_into, bool is_construction_yard)
	{
		return(is_building && has_undeploys_into && !is_construction_yard);
	}

	/// Carries a non-negative voice seed across deploy/undeploy, freezing the initial ID on first transition.
	inline int Carry_Voice_Seed(int voice_seed, int object_id)
	{
		return(voice_seed >= 0 ? voice_seed : object_id);
	}

	inline unsigned Effective_Voice_Seed(int voice_seed, int object_id)
	{
		return(static_cast<unsigned>(voice_seed >= 0 ? voice_seed : object_id));
	}

	inline bool Has_Explicit_Cameo_Name(char const * name)
	{
		if (name == nullptr || name[0] == '\0') return(false);
		char const placeholder[] = "XXICON";
		for (int i = 0; i < 6; i++) {
			if (name[i] == '\0') return(true);
			if (std::toupper(static_cast<unsigned char>(name[i])) != placeholder[i]) return(true);
		}
		return(name[6] != '\0');
	}

	inline bool Should_Use_Originator_Cameo(bool is_building_type, bool has_undeploys_into, bool is_construction_yard, char const * cameo_filename)
	{
		return(is_building_type && has_undeploys_into && !is_construction_yard && !Has_Explicit_Cameo_Name(cameo_filename));
	}
}
