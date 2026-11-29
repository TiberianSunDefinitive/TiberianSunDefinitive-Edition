/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "crate.hh"

class HouseClass;
class SuperClass;

// Sole Survivor's one-shot super weapon crates (Ion Cannon, Multi-Missile, Chemical Missile).
namespace SurvivorCrates
{
	// True in a skirmish or network Sole Survivor match.
	bool Active(void);

	bool Is_Super_Crate(CrateType crate);

	// The crate's share of the draw for this house: its [Powerups] share in Sole Survivor, otherwise
	// 0. Also 0 when the active rules lack the weapon or the house already holds one of that kind.
	int Share(CrateType crate, HouseClass const * house);

	// Gives the house the weapon once, charged. Returns false when nothing was given.
	bool Grant(CrateType crate, HouseClass * house);

	// In Sole Survivor, fires a computer house's ready super weapon at the densest group of enemy
	// units that has none of its own or its allies' units near it. Returns true when the house
	// should not use the stock targeting (the mode is active), whether or not it fired.
	bool AI_Fire(HouseClass * house, SuperClass * super);
}
