/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Which objects of a passive house are painted in a colour of their own instead of the house
// colour. Presentation only: the choice reads the object's ID and never the random number stream.
namespace CivilianPaint
{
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
