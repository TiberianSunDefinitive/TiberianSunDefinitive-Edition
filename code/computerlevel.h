/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "diff.hh"

// A computer opponent's level is what a menu, lobby or tour offers: DIFF_EASY is the easiest
// opponent. Its handicap is the rules table the house plays on (HouseClass::Assign_Handicap),
// numbered the other way: handicap DIFF_EASY reads [Easy], the table that favours its house, so
// it makes the strongest computer. Every place that turns a level into a handicap goes through
// Computer_Handicap. It has no engine dependencies so a test can run it without game assets.

inline int Difficulty_Clamp(int value)
{
	return(value < DIFF_EASY ? DIFF_EASY : (value > DIFF_HARD ? DIFF_HARD : value));
}


// The handicap a computer asked for at this level plays on. Out of range levels are clamped.
inline DiffType Computer_Handicap(int level)
{
	return((DiffType)(DIFF_COUNT - 1 - Difficulty_Clamp(level)));
}


// The level a computer on this handicap plays at. The mapping is its own inverse.
inline DiffType Computer_Level(int handicap)
{
	return(Computer_Handicap(handicap));
}


// The level's name as the skirmish seats show it.
inline char const * Computer_Level_Name(int level)
{
	static char const * const _names[DIFF_COUNT] = {"Easy", "Medium", "Hard"};
	return(_names[Difficulty_Clamp(level)]);
}


// The rules section a handicap's table is read from.
inline char const * Handicap_Table_Name(int handicap)
{
	static char const * const _names[DIFF_COUNT] = {"Easy", "Normal", "Difficult"};
	return(_names[Difficulty_Clamp(handicap)]);
}
