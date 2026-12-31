/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "garrisonlook.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <string_view>

/*
 * Presentation-only rules for the yellow wrench tech structure flag (TECHFLAG / TECHFLGW):
 * 76x56 1x canvas (4x HD TC32 twin), 80 frames (20 intact, 20 damaged, 40 cast ground shadows),
 * pole foot at (6, 51). Applies to both standard (1x SHP) and HD/upscale (4x TC32) artwork modes.
 */
namespace TechFlagLogic
{
	constexpr int FLAG_WIDTH = 76;
	constexpr int FLAG_HEIGHT = 56;
	constexpr int POLE_X = 6;
	constexpr int POLE_Y = 51;
	constexpr int FLAG_LOOP = 20;
	constexpr int FLAG_BODY_FRAMES = FLAG_LOOP * 2;
	constexpr int FLAG_TOTAL_FRAMES = FLAG_BODY_FRAMES * 2;

	// Foot of the courtyard flagpole drawn into CTARMR.SHP / CTARMR.TC32, relative to draw point.
	constexpr int ARMORY_POLE_X = 12;
	constexpr int ARMORY_POLE_Y = 61;
	// Pulls CAARMR's flag in front of the east bunker roof behind its courtyard pole.
	constexpr int ARMORY_ZADJUST_EXTRA = 72;

	// Tucks CAHOSP's ground pole beside its east concrete wall (cell 2,0 is empty apron).
	constexpr int HOSPITAL_POLE_X = 43;
	constexpr int HOSPITAL_POLE_Y = 34;

	constexpr int PLATFORM_MAST_X = 31;
	constexpr int PLATFORM_MAST_Y = 8;
	constexpr int ROOF_POLE_X = 26;
	constexpr int ROOF_POLE_Y = -12;

	constexpr float CALM_CYCLES_PER_SEC = 0.85f;
	constexpr float STORM_CYCLES_PER_SEC = 1.55f;

	struct TypeFacts
	{
		bool IsWall = false;
		bool IsGate = false;
		bool HasLight = false;
		bool IsInvisible = false;
		bool IsBridgeRepairHut = false;
		bool IsTechStructure = false;
		bool IsNamedTech = false;
		bool IsOriginalCivilianArray = false;
		bool OwnedOnlyByPassiveHouses = false;
		bool IsUnbuildableTechBuilding = false;
	};

	inline bool Same_Name(char const * a, char const * b)
	{
		if (a == nullptr || b == nullptr) {
			return false;
		}
		while (*a != '\0' && *b != '\0') {
			if (std::toupper(static_cast<unsigned char>(*a)) != std::toupper(static_cast<unsigned char>(*b))) {
				return false;
			}
			++a;
			++b;
		}
		return *a == '\0' && *b == '\0';
	}

	inline bool Should_Fly_Tech_Flag(TypeFacts const & facts)
	{
		if (facts.IsWall || facts.IsGate || facts.HasLight || facts.IsInvisible || facts.IsBridgeRepairHut) {
			return false;
		}
		if (!facts.IsTechStructure && !facts.IsNamedTech && !facts.IsOriginalCivilianArray) {
			return false;
		}
		return facts.OwnedOnlyByPassiveHouses || facts.IsUnbuildableTechBuilding;
	}

	inline bool Use_Built_In_Armory_Pole(char const * ini_name)
	{
		return Same_Name(ini_name, "CAARMR");
	}

	inline bool Use_Hospital_Corner_Anchor(char const * ini_name)
	{
		return Same_Name(ini_name, "CAHOSP");
	}

	inline bool Use_Deck_Mast(char const * name)
	{
		if (name == nullptr) return false;
		for (char c : std::string_view("CAPLAT")) {
			if (std::toupper(static_cast<unsigned char>(*name++)) != c) return false;
		}
		return true;
	}

	inline bool Use_Roof_Pole(char const * name)
	{
		return Same_Name(name, "GAOLLW");
	}

	inline bool Is_Armory_Flag_Anim(char const * ini_name, char const * graphic_name)
	{
		return Same_Name(ini_name, "CAARMR_A")
			|| Same_Name(ini_name, "CTARMR_A")
			|| Same_Name(graphic_name, "CAARMR_A")
			|| Same_Name(graphic_name, "CTARMR_A");
	}

	inline char const * Flag_File(bool white_ink)
	{
		return white_ink ? "TECHFLGW.SHP" : "TECHFLAG.SHP";
	}

	constexpr std::array<char const *, 4> Default_Scheme_Names(void)
	{
		return { "DarkGold", "DarkYellow", "Gold", "Yellow" };
	}

	inline bool Use_White_Ink(bool neutral_or_special, int red, int green, int blue)
	{
		if (neutral_or_special) {
			return false;
		}
		return GarrisonLook::Art_White_Ink(red, green, blue);
	}

	inline float Wave_Cycles_Per_Second(float wind_storm)
	{
		float const t = std::clamp(wind_storm, 0.0f, 1.0f);
		return CALM_CYCLES_PER_SEC + t * (STORM_CYCLES_PER_SEC - CALM_CYCLES_PER_SEC);
	}

	inline int Wave_Frame(double cycles, unsigned building_id, bool damaged)
	{
		double phase = cycles + static_cast<double>(building_id % 19u) * (1.0 / 19.0);
		phase = phase - std::floor(phase);
		int frame = static_cast<int>(phase * static_cast<double>(FLAG_LOOP));
		if (frame < 0) {
			frame = 0;
		} else if (frame >= FLAG_LOOP) {
			frame = FLAG_LOOP - 1;
		}
		return frame + (damaged ? FLAG_LOOP : 0);
	}

	inline int Shadow_Frame(int body_frame)
	{
		return body_frame + FLAG_BODY_FRAMES;
	}
}
