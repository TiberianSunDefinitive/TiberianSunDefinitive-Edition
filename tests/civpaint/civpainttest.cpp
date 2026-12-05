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

	// The colour key: the rules' own IDs are counted out, so a type added to the rules repaints nothing.
	using namespace CivilianPaint;
	std::vector<int> const types = {1000003, 1000004, 1000005, 1000009};
	Check(Count_Below(types, 1000005) == 2 && Count_Below(types, 1000100) == 4 && Count_Below(types, 1000001) == 0, "counts the IDs below an object's");
	int const before = Colour_Key(1000500, 4, 2, 20);
	int const added_type = Colour_Key(1000501, 5, 2, 20);
	int const added_super = Colour_Key(1000502, 4, 2, 22);
	Check(before == added_type && before == added_super, "a type or a super weapon added to the rules keeps every key");
	Check(Colour_Key(1000500, 4, 2, 20) + 1 == Colour_Key(1000501, 4, 2, 20), "objects made one after another get keys one apart");
	Check(Colour_Key(1000000 + KEPT_TYPE_IDS + 50, KEPT_TYPE_IDS, 3, 3 * KEPT_SUPERS_PER_HOUSE) == 1000000 + KEPT_TYPE_IDS + 50,
		"under the 26.12.0 counts the key is the ID itself, as 26.12.0 painted");
	bool spread = true;
	for (int k = 0; k < COLOURS; k++) {
		spread = spread && Colour_Slot(1000000 + k) != Colour_Slot(1000000 + k + 1) && Colour_Slot(k) >= 0 && Colour_Slot(k) < COLOURS;
	}
	Check(spread && Colour_Slot(1000002) == (1000002 * 4) % 11, "the slot is 26.12.0's (id * 4) % 11, never the same twice in a row");

	return(Failures == 0 ? 0 : 1);
}
