/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cctype>

// Pure decision rules for neutral/passive structure hover labels, damaged-structure sparking audio,
// and rear selection-bracket world-depth encoding so both the engine and unit tests share one source of truth.
namespace HudAudioLogic
{
	inline bool Equals_Ignore_Case(char const * a, char const * b)
	{
		if (a == nullptr || b == nullptr) return(false);
		while (*a != '\0' && *b != '\0') {
			if (std::tolower(static_cast<unsigned char>(*a)) != std::tolower(static_cast<unsigned char>(*b))) {
				return(false);
			}
			++a;
			++b;
		}
		return(*a == '\0' && *b == '\0');
	}

	inline bool Starts_With_Ignore_Case(char const * text, char const * prefix)
	{
		if (text == nullptr || prefix == nullptr) return(false);
		while (*prefix != '\0') {
			if (*text == '\0'
				|| std::tolower(static_cast<unsigned char>(*text)) != std::tolower(static_cast<unsigned char>(*prefix))) {
				return(false);
			}
			++text;
			++prefix;
		}
		return(true);
	}

	// Passive, neutral or civilian houses whose uncaptured buildings should neither masquerade as
	// hostile structures on hover nor emit Base_Damage electrical sparking when ruins are damaged.
	inline bool Is_Passive_Or_Neutral_House(bool multiplay_passive, bool house_is_neutral, bool side_is_civilian, char const * house_ini_name)
	{
		return(multiplay_passive || house_is_neutral || side_is_civilian
			|| Equals_Ignore_Case(house_ini_name, "Neutral")
			|| Equals_Ignore_Case(house_ini_name, "Special"));
	}

	// Returns true when hovering a building should show its real Full_Name() instead of "Enemy Structure".
	inline bool Keep_Building_Hover_Name(bool nominal, bool is_tech_building, bool passive_or_neutral, bool is_hostile, bool keep_shared_or_unowned)
	{
		if (keep_shared_or_unowned || nominal || is_tech_building) return(true);
		return(passive_or_neutral && !is_hostile);
	}

	// Returns true when hovering a non-building unit or soldier should show its real Full_Name() instead of "Enemy Vehicle/Soldier".
	inline bool Keep_Techno_Hover_Name(bool nominal, bool multiplay_passive_in_mp, bool keep_shared_or_unowned)
	{
		return(keep_shared_or_unowned || nominal || multiplay_passive_in_mp);
	}

	// Returns true when a damaged building should emit the Base_Damage sparking loop in Scan_Base.
	inline bool Is_Powered_Damage_Source(double health_ratio, int power, int drain, bool is_powered, char const * building_ini_name, bool has_house, bool passive_or_neutral)
	{
		if (health_ratio >= 0.5) return(false);
		if (power == 0 && drain == 0 && !is_powered) return(false);
		if (Starts_With_Ignore_Case(building_ini_name, "ABAN")) return(false);
		if (!has_house || passive_or_neutral) return(false);
		return(true);
	}

	// Encodes the world-depth code passed to UnitInd_Bracket for occluded rear edges of 3D building selection boxes.
	inline float Rear_Bracket_Depth_Code(bool rear, float ground_row, int coord_z, int base_z)
	{
		if (!rear) return(0.0f);
		float const bias = (coord_z <= base_z) ? -2.0f : 2.0f;
		return(std::clamp(32768.0f - ground_row + bias, 1.0f, 65534.0f));
	}
}
