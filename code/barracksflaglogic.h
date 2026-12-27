/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cctype>

/*
 * Presentation-only flag selection for the GDI Barracks (GAPILE_C / GAPILE_CD):
 * shows the Nod flag when a Nod house owns the structure, and the stock GDI flag otherwise.
 */
namespace BarracksFlagLogic
{
	constexpr int FLAG_WIDTH = 96;
	constexpr int FLAG_HEIGHT = 96;
	constexpr int FLAG_FRAMES = 28;
	constexpr int BUILDUP_FIRST_FLAG_FRAME = 14;
	constexpr int BUILDUP_FLAG_BODY_FRAMES = 6;
	constexpr int BUILDUP_FLAG_TOTAL_FRAMES = BUILDUP_FLAG_BODY_FRAMES * 2;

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

	inline bool Is_Barracks_Flag_Anim(char const * ini_name, char const * graphic_name)
	{
		return Same_Name(ini_name, "GAPILE_C")
			|| Same_Name(ini_name, "GAPILE_CD")
			|| Same_Name(graphic_name, "GAPILE_C");
	}

	// Matches Garrison_Banner_Side: passive and mutant houses keep the default GDI flag; Nod is tested directly because [Nod] can carry Side=GDI.
	inline bool Use_Nod_Flag(bool neutral_or_special, bool mutant, bool nod)
	{
		if (neutral_or_special || mutant) {
			return false;
		}
		return nod;
	}

	inline char const * Nod_Flag_File(bool white_ink)
	{
		return white_ink ? "GAPILE_CNW.SHP" : "GAPILE_CN.SHP";
	}

	inline bool Is_Barracks_Buildup(char const * ini_name, char const * buildup_name)
	{
		return Same_Name(ini_name, "GAPILE") || Same_Name(buildup_name, "GAPILEMK");
	}

	inline int Buildup_Flag_Frame(int body_shapenum)
	{
		if (body_shapenum < BUILDUP_FIRST_FLAG_FRAME || body_shapenum >= BUILDUP_FIRST_FLAG_FRAME + BUILDUP_FLAG_BODY_FRAMES) {
			return -1;
		}
		return body_shapenum - BUILDUP_FIRST_FLAG_FRAME;
	}

	inline char const * Nod_Buildup_File(bool snow, bool white_ink)
	{
		if (snow) {
			return white_ink ? "GAPILEMW.SHP" : "GAPILEMN.SHP";
		}
		return white_ink ? "GTPILEMW.SHP" : "GTPILEMN.SHP";
	}
}
