/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The fixed numbering of the half cliff set and its ramp set, the row behind it and sight from its foot (halfcliff.h).

#include "halfcliff.h"

#include <cstdio>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


int main()
{
	using namespace HalfCliff;

	// What the shipped theatres hold before the fixed sets: temperate with its generated ground sets, snow without.
	constexpr int TEMPERATE_SETS = 90, TEMPERATE_TILES = 1106;
	constexpr int SNOW_SETS = 71, SNOW_TILES = 1062;
	constexpr int RAMP_ROOM = FIXED_END - RAMP_FIRST_TILE;

	Placement place = Place(TEMPERATE_SETS, TEMPERATE_TILES, CLIFF_SET, CLIFF_FIRST_TILE, CLIFF_TILES, CLIFF_TILES);
	Check(place.Result == Fit::OK && place.EmptySets == 10 && place.EmptyTiles == 194, "temperate: 10 empty sets and 194 empty tiles before the half cliffs");
	place = Place(SNOW_SETS, SNOW_TILES, CLIFF_SET, CLIFF_FIRST_TILE, CLIFF_TILES, CLIFF_TILES);
	Check(place.Result == Fit::OK && place.EmptySets == 29 && place.EmptyTiles == 238, "snow: 29 empty sets and 238 empty tiles before the half cliffs");

	// The same first tile with or without generated ground sets, and with more of them.
	place = Place(82, 1032, CLIFF_SET, CLIFF_FIRST_TILE, CLIFF_TILES, CLIFF_TILES);
	Check(place.Result == Fit::OK && 1032 + place.EmptyTiles == CLIFF_FIRST_TILE, "temperate without LATGEN.INI: still tile 1300");
	place = Place(95, 1206, CLIFF_SET, CLIFF_FIRST_TILE, CLIFF_TILES, CLIFF_TILES);
	Check(place.Result == Fit::OK && 95 + place.EmptySets == CLIFF_SET && 1206 + place.EmptyTiles == CLIFF_FIRST_TILE, "five more generated families: still set 100, tile 1300");

	// The ramp set follows the half cliffs directly.
	place = Place(CLIFF_SET + 1, CLIFF_FIRST_TILE + CLIFF_TILES, RAMP_SET, RAMP_FIRST_TILE, RAMP_TILES, RAMP_ROOM);
	Check(place.Result == Fit::OK && place.EmptySets == 0 && place.EmptyTiles == 0, "ramp set directly after the half cliffs");
	place = Place(RAMP_SET + 1, RAMP_FIRST_TILE + RAMP_TILES, 102, FIXED_END, 36, 36);
	Check(place.Result == Fit::OK && place.EmptySets == 0 && place.EmptyTiles == 32, "narrow bridges start at tile 1380 after the ramp reserve");
	// Without the half cliff set the ramp set still lands on its own number.
	place = Place(TEMPERATE_SETS, TEMPERATE_TILES, RAMP_SET, RAMP_FIRST_TILE, RAMP_TILES, RAMP_ROOM);
	Check(place.Result == Fit::OK && TEMPERATE_SETS + place.EmptySets == RAMP_SET && TEMPERATE_TILES + place.EmptyTiles == RAMP_FIRST_TILE, "ramp set alone: set 101, tile 1340");
	// A half cliff section with fewer tiles leaves a gap, not a moved ramp set.
	place = Place(CLIFF_SET + 1, CLIFF_FIRST_TILE + 30, RAMP_SET, RAMP_FIRST_TILE, RAMP_TILES, RAMP_ROOM);
	Check(place.Result == Fit::OK && place.EmptyTiles == 10, "short half cliff set: ramp set keeps tile 1340");

	// Refusals.
	Check(Place(TEMPERATE_SETS, TEMPERATE_TILES, CLIFF_SET, CLIFF_FIRST_TILE, -1, CLIFF_TILES).Result == Fit::NO_SECTION, "no section: refused");
	Check(Place(101, 1200, CLIFF_SET, CLIFF_FIRST_TILE, CLIFF_TILES, CLIFF_TILES).Result == Fit::SET_TAKEN, "theatre already past set 100: refused");
	Check(Place(100, 1200, CLIFF_SET, CLIFF_FIRST_TILE, CLIFF_TILES, CLIFF_TILES).Result == Fit::OK, "theatre ends at set 99: fits");
	Check(Place(95, 1301, CLIFF_SET, CLIFF_FIRST_TILE, CLIFF_TILES, CLIFF_TILES).Result == Fit::TILE_TAKEN, "theatre already past tile 1300: refused");
	Check(Place(95, 1300, CLIFF_SET, CLIFF_FIRST_TILE, CLIFF_TILES, CLIFF_TILES).Result == Fit::OK, "theatre ends at tile 1299: fits");
	Check(Place(95, 1200, CLIFF_SET, CLIFF_FIRST_TILE, CLIFF_TILES + 1, CLIFF_TILES).Result == Fit::TOO_MANY, "forty-one half cliff tiles: refused");
	Check(Place(101, 1340, RAMP_SET, RAMP_FIRST_TILE, RAMP_ROOM, RAMP_ROOM).Result == Fit::OK, "ramp set grown to its whole room: fits");
	Check(Place(101, 1340, RAMP_SET, RAMP_FIRST_TILE, RAMP_ROOM + 1, RAMP_ROOM).Result == Fit::TOO_MANY, "ramp set past its room: refused");

	// Tile numbers.
	Check(Role_Of_Tile(1299) == Role::NONE && Role_Of_Tile(1300) == Role::CLIFF && Role_Of_Tile(1339) == Role::CLIFF, "tiles 1300..1339 are half cliffs");
	Check(Role_Of_Tile(1340) == Role::RAMP && Role_Of_Tile(1379) == Role::RAMP && Role_Of_Tile(1380) == Role::NONE, "tiles 1340..1379 are kept for the ramp set");
	Check(Role_Of_Tile(60) == Role::NONE && Role_Of_Tile(1106) == Role::NONE && Role_Of_Tile(-1) == Role::NONE && Role_Of_Tile(0xFFFF) == Role::NONE, "stock, generated and no tile are neither");
	Check(RAMP_FIRST_TILE == CLIFF_FIRST_TILE + CLIFF_TILES && RAMP_TILES <= RAMP_ROOM && RAMP_SET == CLIFF_SET + 1, "the two sets are numbered one after the other");

	// A map tile without a loaded piece, and the count of loaded pieces.
	Check(Lost_Role(1300, 1300, 40, 1340, 8) == Role::NONE && Lost_Role(1339, 1300, 40, 1340, 8) == Role::NONE && Lost_Role(1347, 1300, 40, 1340, 8) == Role::NONE, "shipped sets: every piece is held");
	Check(Lost_Role(1348, 1300, 40, 1340, 8) == Role::RAMP && Lost_Role(1379, 1300, 40, 1340, 8) == Role::RAMP, "a map tile past the eight ramp pieces is lost");
	Check(Lost_Role(1348, 1300, 40, 1340, 9) == Role::NONE && Lost_Role(1349, 1300, 40, 1340, 9) == Role::RAMP, "a ninth ramp piece is held once the set declares it");
	Check(Lost_Role(1329, 1300, 30, 1340, 8) == Role::NONE && Lost_Role(1330, 1300, 30, 1340, 8) == Role::CLIFF, "a short half cliff set: the tiles after its last piece are lost");
	Check(Lost_Role(1300, -1, 0, -1, 0) == Role::CLIFF && Lost_Role(1340, -1, 0, -1, 0) == Role::RAMP, "sets not loaded: lost");
	Check(Lost_Role(1300, 1010, 40, 1050, 8) == Role::CLIFF && Lost_Role(1020, 1010, 40, 1050, 8) == Role::NONE, "a set read at another number does not hold the fixed tiles");
	Check(Lost_Role(1299, -1, 0, -1, 0) == Role::NONE && Lost_Role(1380, -1, 0, -1, 0) == Role::NONE && Lost_Role(0xFFFF, -1, 0, -1, 0) == Role::NONE, "other tiles are never lost");
	Check(Loaded_Count(8, 40) == 8 && Loaded_Count(40, 40) == 40 && Loaded_Count(41, 40) == 40 && Loaded_Count(-1, 40) == 0 && Loaded_Count(0, 40) == 0, "loaded pieces: what the section declares, within the room");

	// The row behind a half cliff. Neighbour order: (0,-1) (-1,0) (1,1) (-1,1) (1,-1).
	{
		BackNeighbour flat[BACK_NEIGHBOURS] = { {0, false}, {0, false}, {0, false}, {0, false}, {0, false} };
		Check(!Back_Row_Closed(0, false, flat), "level ground: open");
		BackNeighbour behind[BACK_NEIGHBOURS] = { {0, false}, {0, false}, {2, true}, {0, false}, {0, false} };
		Check(Back_Row_Closed(0, false, behind), "half cliff rock two levels up at (1,1): closed");
		BackNeighbour beside[BACK_NEIGHBOURS] = { {0, false}, {0, false}, {0, false}, {0, false}, {2, true} };
		Check(Back_Row_Closed(0, false, beside), "half cliff rock two levels up at (1,-1): closed");
		BackNeighbour plain_step[BACK_NEIGHBOURS] = { {2, false}, {2, false}, {2, false}, {3, false}, {2, false} };
		Check(!Back_Row_Closed(0, false, plain_step), "plain two and three level steps without the set: open");
		BackNeighbour one_level[BACK_NEIGHBOURS] = { {2, true}, {2, true}, {2, true}, {2, true}, {2, true} };
		Check(!Back_Row_Closed(1, false, one_level), "half cliff rock only one level up: open");
		Check(Back_Row_Closed(0, false, one_level) && !Back_Row_Closed(0, true, one_level), "a slope cell (ramp lane) is never closed");
		BackNeighbour foot_rock[BACK_NEIGHBOURS] = { {0, true}, {0, true}, {0, false}, {0, false}, {0, false} };
		Check(!Back_Row_Closed(0, false, foot_rock), "low face cells of the set beside foot ground: open");
		BackNeighbour high[BACK_NEIGHBOURS] = { {6, true}, {0, false}, {0, false}, {0, false}, {0, false} };
		Check(Back_Row_Closed(2, false, high) && Back_Row_Closed(0, false, high), "a half cliff on higher ground closes the row below it");
		bool two_down = false;
		for (int n = 0; n < BACK_NEIGHBOURS; n++) {
			two_down = two_down || (BACK_DX[n] == 2 && BACK_DY[n] == 2);
		}
		Check(BACK_NEIGHBOURS == 5 && !two_down && BACK_DX[2] == 1 && BACK_DY[2] == 1, "one row behind, not two: (+2,+2) is not asked");
	}

	// Sight from the foot.
	Check(Sight_Reach(8, 3, 50) == 5 && Sight_Reach(8, 6, 50) == 7 && Sight_Reach(8, 1, 50) == 4 && Sight_Reach(5, 2, 50) == 3, "half of what a full cliff hides stays in sight, the hidden part rounded down");
	Check(Sight_Reach(8, 8, 50) == 8 && Sight_Reach(8, 9, 50) == 8, "an edge at the end of the range or past it costs nothing");
	Check(Sight_Reach(8, 3, 100) == 8 && Sight_Reach(8, 3, 0) == 2 && Sight_Reach(8, 3, 250) == 8 && Sight_Reach(8, 3, -5) == 2, "100 hides nothing, 0 hides all from the edge on as a full cliff does");
	for (int sight = 1; sight <= 10; sight++) {
		for (int edge = 1; edge <= sight; edge++) {
			int const full = sight - edge + 1;
			int const half = sight - Sight_Reach(sight, edge, 50);
			Check(half == full / 2, "at 50 percent a half cliff hides half of what a full cliff hides");
		}
	}
	Check(!Sight_Is_Above(0, 0) && !Sight_Is_Above(0, 1) && Sight_Is_Above(0, 2) && Sight_Is_Above(0, 3) && !Sight_Is_Above(0, 4), "the rule covers ground two and three levels up");
	Check(Sight_Is_Above(2, 4) && !Sight_Is_Above(2, 2) && !Sight_Is_Above(4, 0), "from a half plateau to the next; never downward");
	Check(!Sight_Withheld(0, 2, 3, 5, 8, 50) && Sight_Withheld(0, 2, 3, 6, 8, 50), "sight 8, edge at 3: top seen to 5, kept from 6");
	Check(!Sight_Withheld(0, 2, 6, 7, 8, 50) && Sight_Withheld(0, 2, 6, 8, 8, 50), "sight 8, edge at 6: a looker standing back still sees onto the top");
	Check(!Sight_Withheld(0, 0, 3, 8, 8, 50) && !Sight_Withheld(0, 1, 3, 8, 8, 50), "ground at the looker's level or one above: seen");
	Check(!Sight_Withheld(0, 4, 3, 8, 8, 50), "four levels up is the full cliff rule's, not this one's");
	Check(!Sight_Withheld(0, 2, 3, 8, 8, 100) && Sight_Withheld(0, 2, 3, 3, 8, 0), "100 percent keeps the stock rule, 0 hides the top");
	{
		// Low face rock at x = 3, high rim rock at x = 4, ground on top from x = 5.
		auto const face = [](int x, int) { return x == 3 || x == 4; };
		auto const high = [](int x, int) { return x >= 4; };
		auto const none = [](int, int) { return false; };
		int ex = 0;
		int ey = 0;
		Check(Find_Edge(0, 0, 8, 0, face, high, ex, ey) && ex == 4 && ey == 0, "the edge is the first high cell, not the low face rock");
		Check(Find_Edge(0, 0, 4, 0, face, high, ex, ey) && ex == 4, "the rim cell itself is the edge");
		Check(Find_Edge(0, 5, 8, 1, face, high, ex, ey) && ex == 4, "a slanted line");
		Check(!Find_Edge(0, 0, 8, 0, none, high, ex, ey), "no half cliff rock on the line (plain slope): no edge");
		Check(!Find_Edge(2, 2, 2, 2, face, high, ex, ey), "the looker's own cell");
		auto const corner = [](int x, int y) { return (x == 1 && y == 0) || (x == 0 && y == 1); };
		auto const beyond = [](int x, int y) { return x + y >= 2; };
		Check(Find_Edge(0, 0, 3, 3, corner, beyond, ex, ey) && ex == 1 && ey == 1, "no sight through the gap between two touching corners");
	}
	Check(SIGHT_PERCENT_DEFAULT == 50 && LEVELS == 2, "defaults");
	Check(Rows_Up_Screen(0) == 0 && Rows_Up_Screen(1) == 0 && Rows_Up_Screen(2) == 1 && Rows_Up_Screen(3) == 1 && Rows_Up_Screen(4) == 2 && Rows_Up_Screen(-1) == 0, "a half plateau is drawn one cell up the screen, a full one two");

	// The theatre digest.
	{
		unsigned char const a[4] = { 1, 2, 3, 15 };
		unsigned char const b[4] = { 1, 2, 3, 13 };		// one land type byte changed from Rock to Clear
		unsigned int const start = Fold_Number(DIGEST_SEED, 0x12345678u);
		Check(Fold_File(start, a, 4) != Fold_File(start, b, 4), "digest: one changed byte of a tile file changes it");
		Check(Fold_File(start, a, 4) != Fold_File(start, a, 3), "digest: a shorter file changes it");
		Check(Fold_File(Fold_File(start, a, 4), b, 4) != Fold_File(Fold_File(start, b, 4), a, 4), "digest: the order of the files counts");
		Check(Fold_Number(start, DIGEST_NO_FILE) != Fold_File(start, a, 0) && Fold_Number(start, DIGEST_NO_FILE) != start, "digest: a missing file is not an empty one");
		Check(Fold_Number(DIGEST_SEED, 1300) != Fold_Number(DIGEST_SEED, 0xFFFFFFFFu), "digest: where the set landed counts");
		Check(Fold_File(start, a, 4) == Fold_File(start, a, 4) && Fold_Bytes(DIGEST_SEED, a, 0) == DIGEST_SEED, "digest: the same input gives the same value");
	}

	std::printf("%s\n", Failures == 0 ? "halfcliff: all checks passed" : "halfcliff: FAILURES");
	return Failures == 0 ? 0 : 1;
}
