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

	enum BridgeDepthKind {
		BRIDGE_DEPTH_NONE = 0,
		BRIDGE_DEPTH_ROAD = 1,			// Standard -2 road/wood/narrow/suspension/low bridge deck & -2.15 3D rail span.
		BRIDGE_DEPTH_RAIL_TROUGH = 2,	// 3D rail bridge head trough (-4.15).
		BRIDGE_DEPTH_ELEVATED_RAIL = 3	// 2D elevated rail viaduct (-6.0).
	};

	// Encodes the world-depth code passed to UnitInd_Bracket for occluded rear edges of 3D building selection boxes.
	inline float Rear_Bracket_Depth_Code(bool rear, float ground_row, int coord_z, int base_z, BridgeDepthKind bridge = BRIDGE_DEPTH_NONE)
	{
		if (!rear) return(0.0f);
		float bias = 2.0f;
		if (coord_z <= base_z) {
			switch (bridge) {
				case BRIDGE_DEPTH_ROAD:          bias = -3.25f; break;
				case BRIDGE_DEPTH_RAIL_TROUGH:   bias = -5.0f;  break;
				case BRIDGE_DEPTH_ELEVATED_RAIL: bias = -7.0f;  break;
				default:                         bias = -2.0f;  break;
			}
		}
		return(std::clamp(32768.0f - ground_row + bias, 1.0f, 65534.0f));
	}
}
