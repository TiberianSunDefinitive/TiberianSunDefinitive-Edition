/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Only unarmed civilians get a colour of their own; other units of a passive house keep the house colour.

#include "civpaint.h"

#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}

int main()
{
	CivilianPaint::Keys civilian;
	civilian.Passive_House = true;
	civilian.Infantry = true;
	civilian.Civilian_Infantry = true;
	Check(CivilianPaint::Gets_Own_Colour(civilian), "unarmed civilian infantry is painted");

	CivilianPaint::Keys armed = civilian;
	armed.Armed = true;
	Check(!CivilianPaint::Gets_Own_Colour(armed), "armed civilian infantry keeps the house colour");

	CivilianPaint::Keys mutant;
	mutant.Passive_House = true;
	mutant.Infantry = true;
	Check(!CivilianPaint::Gets_Own_Colour(mutant), "unarmed non-civilian infantry (a mutant) keeps the house colour");

	CivilianPaint::Keys car;
	car.Passive_House = true;
	car.Unit = true;
	car.Civilian_Vehicle = true;
	Check(CivilianPaint::Gets_Own_Colour(car), "unarmed civilian vehicle is painted");

	CivilianPaint::Keys tank = car;
	tank.Civilian_Vehicle = false;
	Check(!CivilianPaint::Gets_Own_Colour(tank), "unarmed unit that is no civilian vehicle keeps the house colour");

	CivilianPaint::Keys gun = car;
	gun.Armed = true;
	Check(!CivilianPaint::Gets_Own_Colour(gun), "armed vehicle keeps the house colour");

	CivilianPaint::Keys player = car;
	player.Passive_House = false;
	Check(!CivilianPaint::Gets_Own_Colour(player), "a player's vehicle keeps the house colour");

	return(Failures == 0 ? 0 : 1);
}
