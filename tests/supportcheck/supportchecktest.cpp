/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Support power refusal reasons and refunds (supportcheck.h).

#include "supportcheck.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// A small map for the landing search. '.' open ground, '#' cliff or rock, '~' water, '=' bridge,
// '/' slope, 'B' structure, 'x' the hidden border past the map's edge; outside the rows is off the map.
struct MapModel
{
	char const * const * Rows;
	int Height;

	char At(int x, int y) const
	{
		if (y < 0 || y >= Height || x < 0) return('x');
		int width = 0;
		while (Rows[y][width] != '\0') width++;
		return(x < width ? Rows[y][x] : 'x');
	}

	SupportCheck::LandingFacts Facts(int x, int y) const
	{
		char const c = At(x, y);
		SupportCheck::LandingFacts facts;
		facts.Inside = c != 'x';
		facts.Occupied = c == 'B';
		facts.Clear = c == '.' || c == '=' || c == '/';
		facts.Bridge = c == '=';
		facts.Burrow = c == '.';
		return(facts);
	}

	// Where passengers can step: what the game asks of each neighbour (in the play area, no structure, clear
	// for the passenger; a bridge deck counts, as a unit can drive over it). The game also asks for the same
	// ground zone, which here is joining through open cells.
	bool Open(int x, int y) const
	{
		SupportCheck::LandingFacts const facts = Facts(x, y);
		return(facts.Inside && !facts.Occupied && facts.Clear);
	}

	bool Land(int x, int y, bool tunnelling, int vehicles, int & lx, int & ly) const
	{
		int const need = SupportCheck::Room_Needed(vehicles, 0);
		auto accept = [&](int cx, int cy) {
			return(SupportCheck::Landing_Ok(Facts(cx, cy), tunnelling)
				&& SupportCheck::Room_Around(cx, cy, need, [&](int ox, int oy) {return(Open(ox, oy));}) >= need);
		};
		return(SupportCheck::Find_Landing(x, y, 8, accept, lx, ly));
	}
};


static void Check_Maps(void)
{
	int lx = 0;
	int ly = 0;

	static char const * const field[] = {
		"..........",
		"..........",
		"..........",
		"..........",
		"..........",
	};
	MapModel const open = {field, 5};
	Check(open.Land(5, 2, false, 3, lx, ly) && lx == 5 && ly == 2, "open field: the transport lands on the aim");
	Check(open.Land(5, 2, true, 3, lx, ly) && lx == 5 && ly == 2, "open field: the tunnelling transport surfaces on the aim");

	// A canyon one cell wide: three vehicles can drive out along it.
	static char const * const canyon[] = {
		"##########",
		"..........",
		"##########",
	};
	MapModel const narrow = {canyon, 3};
	Check(narrow.Land(4, 1, false, 3, lx, ly) && ly == 1, "a narrow canyon with an open run takes a three-vehicle drop");
	Check(narrow.Land(4, 0, false, 3, lx, ly) && ly == 1, "aimed at the canyon wall, the drop lands on the canyon floor");

	// A pocket of two cells walled in by cliffs: no room for three vehicles; the open ground beyond is far.
	static char const * const pocket[] = {
		"###################",
		"###################",
		"###################",
		"###################",
		"###################",
		"###################",
		"###################",
		"###################",
		"#########..########",
		"###################",
		"###################",
		"###################",
		"###################",
		"###################",
		"###################",
		"###################",
		"###################",
	};
	MapModel const walled = {pocket, 17};
	Check(!walled.Land(9, 8, false, 3, lx, ly), "a cliff pocket too small to unload three vehicles is refused");
	Check(walled.Land(9, 8, false, 1, lx, ly) && ly == 8, "the same pocket takes a single vehicle");

	// A lake with a bridge across it: the deck and the water are refused, the shore is taken.
	static char const * const lake[] = {
		"..~~~~~~~~~~~..",
		"..~~~~~~~~~~~..",
		"..===========..",
		"..~~~~~~~~~~~..",
		"..~~~~~~~~~~~..",
	};
	MapModel const water = {lake, 5};
	Check(water.Land(7, 2, false, 1, lx, ly) && water.At(lx, ly) == '.', "aimed at a bridge over water, the drop lands on the shore");
	static char const * const sea[] = {
		"~~~~~~~~~~~~~~~~~~~~~",
		"~~~~~~~~~~~~~~~~~~~~~",
		"~~~~~~~~~~~~~~~~~~~~~",
		"~~~~~~~~~~~~~~~~~~~~~",
		"~~~~~~~~~~~~~~~~~~~~~",
		"~~~~~~~~~~~~~~~~~~~~~",
		"~~~~~~~~~~~~~~~~~~~~~",
		"~~~~~~~~~~~~~~~~~~~~~",
		"~~~~~~~~~~~~~~~~~~~~~",
		"~~~~~~~~~~~~~~~~~~~~~",
		"~~~~~~~~~~~~~~~~~~~~.",
	};
	MapModel const open_sea = {sea, 11};
	Check(!open_sea.Land(5, 5, false, 1, lx, ly), "open water with no shore within reach is refused");

	// Slopes: the dropship sets down, the tunnelling transport needs the flat cell beyond.
	static char const * const hill[] = {
		"///////",
		"///////",
		"///////",
		"///.///",
		"///////",
	};
	MapModel const slopes = {hill, 5};
	Check(slopes.Land(1, 1, false, 1, lx, ly) && lx == 1 && ly == 1, "a dropship lands on a slope");
	Check(slopes.Land(1, 1, true, 1, lx, ly) && lx == 3 && ly == 3, "a tunnelling transport surfaces on the nearest flat cell");

	// The map's edge: the hidden border and the outside are never taken.
	static char const * const border[] = {
		"xxxxxxx",
		"xxxxxxx",
		"xx.....",
		"xx.....",
	};
	MapModel const edge = {border, 4};
	Check(edge.Land(0, 0, false, 1, lx, ly) && edge.At(lx, ly) == '.', "aimed past the edge, the drop lands inside the play area");
	static char const * const all_border[] = {
		"xxxxxxx",
		"xxxxxxx",
	};
	MapModel const outside = {all_border, 2};
	Check(!outside.Land(3, 1, false, 1, lx, ly), "no play area within reach is refused");

	// A structure on the aim: the drop moves off it.
	static char const * const base[] = {
		".....",
		".BBB.",
		".BBB.",
		".BBB.",
		".....",
	};
	MapModel const yard = {base, 5};
	Check(yard.Land(2, 2, false, 1, lx, ly) && yard.At(lx, ly) == '.', "aimed at a structure, the drop lands beside it");

	// Room_Around asks no cell twice and stops at the cap.
	int asked = 0;
	int const room = SupportCheck::Room_Around(0, 0, 1000, [&](int, int) {asked++; return(true);});
	Check(room > 0 && asked < 64, "the room count stops at its cap");
}


int main()
{
	using namespace SupportCheck;

	Check(Reason(REFUSE_NONE)[0] == '\0', "no refusal has no reason");
	for (int refusal = REFUSE_NONE + 1; refusal < REFUSE_COUNT; refusal++) {
		Check(Reason(refusal)[0] != '\0', "every refusal has a reason");
	}

	// Air Raid: 600 credits over three craft.
	Check(Craft_Refund(600, 3) == 200, "one of three raid craft returns a third");
	Check(3 * Craft_Refund(600, 3) == 600, "three unfired raid craft return the full price");
	Check(Craft_Refund(500, 1) == 500, "the only seeding craft returns the full price");
	Check(Craft_Refund(500, 0) == 500, "a power with no craft count returns the full price");
	Check(Craft_Refund(0, 3) == 0, "a free power returns nothing");
	Check(Craft_Refund(-10, 3) == 0, "a negative price returns nothing");
	Check(3 * Craft_Refund(100, 3) <= 100, "shares never add up to more than the price");

	// Dropship: 1200 credits for three vehicles.
	Check(Cargo_Refund(1200, 3, 3) == 1200, "a transport leaving full returns the full price");
	Check(Cargo_Refund(1200, 1, 3) == 400, "one of three still aboard returns a third");
	Check(Cargo_Refund(1200, 5, 3) == 1200, "more aboard than listed never returns more than the price");
	Check(Cargo_Refund(1200, 0, 3) == 0, "an empty transport returns nothing");
	Check(Cargo_Refund(1200, 2, 0) == 0, "a power with no payload list returns nothing");
	Check(Cargo_Refund(0, 3, 3) == 0, "a free drop returns nothing");

	Check(Craft_Delivered(3, 0, false), "a craft without an ammunition count returns nothing");
	Check(!Craft_Delivered(3, 3, false), "full ammunition and no shot pending is undelivered");
	Check(Craft_Delivered(3, 3, true), "a shot fired but not yet counted is delivered");
	Check(Craft_Delivered(2, 3, false), "spent ammunition is delivered");
	Check(Craft_Delivered(0, 1, false), "the seeding craft's one bomb dropped is delivered");

	// The charge a failed call gives back. Air Raid: 3 craft, a 9000-frame recharge, 8000 still to wait.
	Check(Charge_Left(8000, 9000, 3, 3) == 0, "a call none of whose craft delivered is ready again");
	Check(Charge_Left(8000, 9000, 1, 3) == 5000, "one of three craft back takes a third of the recharge off");
	Check(Charge_Left(Charge_Left(Charge_Left(8000, 9000, 1, 3), 9000, 1, 3), 9000, 1, 3) == 0, "three thirds make the power ready");
	Check(Charge_Left(2000, 9000, 1, 3) == 0, "a share larger than the wait left makes it ready, never negative");
	Check(Charge_Left(8000, 9000, 0, 3) == 8000, "nothing back leaves the wait");
	Check(Charge_Left(0, 9000, 1, 3) == 0, "a power already charged stays charged");
	Check(Charge_Left(8000, 9000, 2, 0) == 8000, "no share count gives nothing back");
	Check(Charge_Left(2000000000, 2000000000, 1, 2) == 1000000000, "large recharge times do not overflow");

	Check(Room_Needed(0, 0) == 1, "an empty payload still needs a cell");
	Check(Room_Needed(3, 0) == 3, "three vehicles need three cells");
	Check(Room_Needed(0, 5) == 1 && Room_Needed(0, 6) == 2, "five infantry share a cell");
	Check(Room_Needed(2, 3) == 3, "two vehicles and a squad need three cells");

	// Landing cells as the drop sees them.
	LandingFacts ground;
	ground.Inside = true;
	ground.Clear = true;
	ground.Burrow = true;
	Check(Landing_Ok(ground, false) && Landing_Ok(ground, true), "open flat ground takes a dropship and a tunnelling transport");
	LandingFacts edge = ground;
	edge.Inside = false;
	Check(!Landing_Ok(edge, false) && !Landing_Ok(edge, true), "the hidden border past the map's edge is refused");
	LandingFacts water = ground;
	water.Clear = false;
	water.Burrow = false;
	Check(!Landing_Ok(water, false) && !Landing_Ok(water, true), "water and cliff faces are refused");
	LandingFacts bridge = ground;
	bridge.Bridge = true;
	Check(!Landing_Ok(bridge, false) && !Landing_Ok(bridge, true), "a bridge cell is refused");
	LandingFacts slope = ground;
	slope.Burrow = false;
	Check(Landing_Ok(slope, false) && !Landing_Ok(slope, true), "a slope takes a dropship but no tunnelling transport surfaces on it");
	LandingFacts taken = ground;
	taken.Occupied = true;
	Check(!Landing_Ok(taken, false), "an occupied cell is refused");

	std::printf("-- maps --\n");
	Check_Maps();

	std::printf("-- cabal subterranean support gate --\n");
	Check(Forbids_Subterranean_Support(false, "Cabal", true, true, false), "FS CABAL AI is forbidden subterranean drop support");
	Check(Forbids_Subterranean_Support(false, "CABAL", true, true, false), "CABAL house name match is case-insensitive");
	Check(Forbids_Subterranean_Support(false, "Cabal1", true, true, false), "numbered CABAL AI houses (Cabal1..4) are also forbidden");
	Check(Forbids_Subterranean_Support(false, "Cabal_Air", true, true, false), "Cabal_Air AI house is also forbidden subterranean drop");
	Check(!Forbids_Subterranean_Support(true, "Cabal", true, true, false), "human player capturing CABAL keeps subterranean drop support");
	Check(!Forbids_Subterranean_Support(false, "Nod", true, true, false), "genuine Nod AI keeps subterranean drop support");
	Check(!Forbids_Subterranean_Support(false, "Cabal", true, false, false), "CABAL AI still keeps NodRadarScan");
	Check(!Forbids_Subterranean_Support(false, "Cabal", true, true, true), "aircraft-delivered dropship powers are not gated as subterranean");
	Check(!Forbids_Subterranean_Support(false, nullptr, true, true, false), "null house name does not trigger the gate");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
