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
#include <vector>

// Which objects of a passive house are painted in a colour of their own instead of the house
// colour. Presentation only: the choice reads the object's ID and never the random number stream.
namespace CivilianPaint
{
	int const COLOURS = 11;

	/*
	 * The rules draw object IDs from the same counter as the map's objects: every type, and every
	 * super weapon each house is given. A type added to the rules would shift every later ID and
	 * repaint the map's civilians, so the colour key counts those IDs out and puts back the counts
	 * of release 26.12.0, whose colours were kept.
	 */
	int const KEPT_TYPE_IDS = 1123;		// Types that drew an ID under the 26.12.0 rules and data (26.12.1: 1124, with GAUNPAVE).
	int const KEPT_SUPERS_PER_HOUSE = 14;	// Super weapons a house was given under 26.12.0 (and 26.12.1).

	// How many of the sorted IDs lie below id.
	inline int Count_Below(std::vector<int> const & sorted_ids, int id)
	{
		return((int)(std::lower_bound(sorted_ids.begin(), sorted_ids.end(), id) - sorted_ids.begin()));
	}

	// An object's colour key: its ID less the rules' IDs drawn before it, plus those of 26.12.0.
	inline int Colour_Key(int id, int types_below, int houses_below, int supers_below)
	{
		return(id - types_below - supers_below + KEPT_TYPE_IDS + KEPT_SUPERS_PER_HOUSE * houses_below);
	}

	// Which colour a key picks. The stride is coprime with the count, so objects made one after
	// another never land on neighbouring colours.
	inline int Colour_Slot(int key)
	{
		int slot = (key % COLOURS) * 4 % COLOURS;
		return(slot < 0 ? slot + COLOURS : slot);
	}

	struct Keys
	{
		bool Passive_House = false;		// The owner is a neutral, special or other passive house.
		bool Infantry = false;
		bool Unit = false;
		bool Armed = false;				// Carries a primary weapon.
		bool Civilian_Infantry = false;	// The infantry type's Civilian=yes.
		bool Civilian_Vehicle = false;	// Commandeerable=yes or IsTrain=yes: the rules' civilian vehicles.
	};

	// Only unarmed civilians qualify; a soldier, mutant or turret of a passive house keeps the house colour.
	inline bool Gets_Own_Colour(Keys const & keys)
	{
		if (!keys.Passive_House || keys.Armed) {
			return(false);
		}
		if (keys.Infantry) {
			return(keys.Civilian_Infantry);
		}
		return(keys.Unit && keys.Civilian_Vehicle);
	}
}
