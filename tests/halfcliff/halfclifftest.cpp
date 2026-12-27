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
#include <vector>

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

	// The further sets behind the narrow bridges: each at its own first tile, whatever the ones before it hold.
	Check(FURTHER_SETS[0].FirstTile == FIXED_END + 36 && FURTHER_SETS[0].Set == 103, "the further sets begin behind the 36 narrow bridge tiles");
	for (int n = 1; n < FURTHER_COUNT; n++) {
		int const kept_sets = n == FURTHER_PLOUGH_X ? 22 : n == FURTHER_SUSPENSION_BRIDGES ? 6 : n == FURTHER_LOG_CUT ? 9 : n == FURTHER_PATH_CLEAR ? 7 : n == FURTHER_WIDE_CROSSWALKS ? 5 : 0;
		int const kept_tiles = n == FURTHER_PLOUGH_X ? 960 : n == FURTHER_QUAYS ? 50 : n == FURTHER_SUSPENSION_BRIDGES ? 124 : n == FURTHER_LOG_CUT ? 276 : n == FURTHER_PATH_CLEAR ? 540 : n == FURTHER_WIDE_CROSSWALKS ? 100 : n == FURTHER_AIRPORT_RUNWAY ? 60 : 0;
		Check(FURTHER_SETS[n].FirstTile == FURTHER_SETS[n - 1].FirstTile + FURTHER_SETS[n - 1].Room + kept_tiles && FURTHER_SETS[n].Set == FURTHER_SETS[n - 1].Set + 1 + kept_sets,
			"a further set begins where the room of the one before it ends, or behind what is kept free");
	}
	Check(FURTHER_SETS[FURTHER_GRAVEL].Set == 121 && FURTHER_SETS[FURTHER_GRAVEL].FirstTile == 2180 && FURTHER_SETS[FURTHER_FOREST].Set == 124 && FURTHER_SETS[FURTHER_FOREST].FirstTile == 2400
		&& FURTHER_SETS[FURTHER_LANDSLIDES].Set == 127 && FURTHER_SETS[FURTHER_LANDSLIDES].FirstTile == 2620
		&& FURTHER_SETS[FURTHER_BREAKABLE_SLOPES].Set == 129 && FURTHER_SETS[FURTHER_BREAKABLE_SLOPES].FirstTile == 2900
		&& FURTHER_SETS[FURTHER_SLOPE_FLANKS].Set == 130 && FURTHER_SETS[FURTHER_SLOPE_FLANKS].FirstTile == 2980
		&& FURTHER_SETS[FURTHER_PALE_GRAVEL].Set == 131 && FURTHER_SETS[FURTHER_PALE_GRAVEL].FirstTile == 3060
		&& FURTHER_SETS[FURTHER_GROWTH].Set == 134 && FURTHER_SETS[FURTHER_GROWTH].FirstTile == 3280 && FURTHER_SETS[FURTHER_EAST_LANDSLIDES].Set == 137 && FURTHER_SETS[FURTHER_EAST_LANDSLIDES].FirstTile == 3500,
		"the kinds of slope and the landslides have the numbers their art was made for");
	Check(FURTHER_SETS[FURTHER_LANDSLIDES].Set == 127 && FURTHER_SETS[FURTHER_LANDSLIDES].FirstTile == 2620 && FURTHER_SETS[FURTHER_CURVED_RAMPS].Set == 128 && FURTHER_SETS[FURTHER_CURVED_RAMPS].FirstTile == 2700 && FURTHER_SETS[FURTHER_CURVED_RAMPS].Room == 200, "curved ramps occupy set 128, tiles 2700 to 2899");
	Check(Further_Of_Tile(2699) == FURTHER_LANDSLIDES && Further_Of_Tile(2700) == FURTHER_CURVED_RAMPS && Further_Of_Tile(2899) == FURTHER_CURVED_RAMPS
		&& Further_Of_Tile(2900) == FURTHER_BREAKABLE_SLOPES && Further_Of_Tile(2979) == FURTHER_BREAKABLE_SLOPES
		&& Further_Of_Tile(2980) == FURTHER_SLOPE_FLANKS && Further_Of_Tile(3059) == FURTHER_SLOPE_FLANKS
		&& Further_Of_Tile(3060) == FURTHER_PALE_GRAVEL && Further_Of_Tile(3580) == -1, "tiles 2700 to 2899 are curved ramps, 2900 to 3059 are breakable slopes and flanks");
	Check(Is_Curved_Ramp(FURTHER_CURVED_RAMPS) && !Is_Curved_Ramp(FURTHER_LANDSLIDES) && !Is_Curved_Ramp(-1) && Is_Closed_To_Building(FURTHER_CURVED_RAMPS) && !Is_Slope_Rock(FURTHER_CURVED_RAMPS), "curved ramps are closed to building and are not slope rock");
	Check(FURTHER_SETS[FURTHER_PLOUGH_X].Set == 160 && FURTHER_SETS[FURTHER_PLOUGH_X].FirstTile == 4540 && FURTHER_SETS[FURTHER_CROP_Y].Set == 165 && FURTHER_SETS[FURTHER_CROP_Y].FirstTile == 4690
		&& FURTHER_SETS[FURTHER_FARM_TRACKS].Set == 168 && FURTHER_SETS[FURTHER_FARM_TRACKS].FirstTile == 4780 && FURTHER_SETS[FURTHER_CRANBERRIES].Set == 169 && FURTHER_SETS[FURTHER_CRANBERRIES].FirstTile == 4820
		&& FURTHER_SETS[FURTHER_QUAYS].Set == 170 && FURTHER_SETS[FURTHER_QUAYS].FirstTile == 4900 && FURTHER_SETS[FURTHER_WHARVES].Set == 171 && FURTHER_SETS[FURTHER_WHARVES].FirstTile == 4924
		&& FURTHER_SETS[FURTHER_FLOATS].Set == 172 && FURTHER_SETS[FURTHER_FLOATS].FirstTile == 4948 && FURTHER_SETS[FURTHER_BREAKWATERS].Set == 173 && FURTHER_SETS[FURTHER_BREAKWATERS].FirstTile == 4960,
		"farms and harbours have the numbers their art was made for");
	Check(Further_Of_Tile(4539) == -1 && Further_Of_Tile(4540) == FURTHER_PLOUGH_X && Further_Of_Tile(4849) == FURTHER_CRANBERRIES && Further_Of_Tile(4850) == -1 && Further_Of_Tile(4899) == -1
		&& Further_Of_Tile(4900) == FURTHER_QUAYS && Further_Of_Tile(4975) == FURTHER_BREAKWATERS && Further_Of_Tile(4976) == -1, "4540 to 4849 are farms and 4900 to 4975 harbours");
	Check(FURTHER_SETS[FURTHER_SUSPENSION_BRIDGES].Set == 180 && FURTHER_SETS[FURTHER_SUSPENSION_BRIDGES].FirstTile == 5100 && FURTHER_SETS[FURTHER_SUSPENSION_BRIDGES].Room == 24
		&& Further_Of_Tile(5099) == -1 && Further_Of_Tile(5100) == FURTHER_SUSPENSION_BRIDGES && Further_Of_Tile(5123) == FURTHER_SUSPENSION_BRIDGES && Further_Of_Tile(5124) == -1,
		"5100 to 5123 are reserved for the PNW suspension bridge (set 180)");
	Check(FURTHER_SETS[FURTHER_LOG_CUT].Set == 190 && FURTHER_SETS[FURTHER_LOG_CUT].FirstTile == 5400 && FURTHER_SETS[FURTHER_LOG_CUT].Room == 20
		&& FURTHER_SETS[FURTHER_LOG_MUD].Set == 191 && FURTHER_SETS[FURTHER_LOG_MUD].FirstTile == 5420 && FURTHER_SETS[FURTHER_LOG_MUD].Room == 10
		&& FURTHER_SETS[FURTHER_LOG_RUT].Set == 192 && FURTHER_SETS[FURTHER_LOG_RUT].FirstTile == 5430 && FURTHER_SETS[FURTHER_LOG_RUT].Room == 30,
		"logged forest ground sets 190 to 192 have their fixed numbers and room");
	Check(Further_Of_Tile(5399) == -1 && Further_Of_Tile(5400) == FURTHER_LOG_CUT && Further_Of_Tile(5419) == FURTHER_LOG_CUT
		&& Further_Of_Tile(5420) == FURTHER_LOG_MUD && Further_Of_Tile(5429) == FURTHER_LOG_MUD
		&& Further_Of_Tile(5430) == FURTHER_LOG_RUT && Further_Of_Tile(5459) == FURTHER_LOG_RUT && Further_Of_Tile(5460) == -1,
		"5400 to 5459 are logged forest ground sets");
	Check(FURTHER_SETS[FURTHER_LOG_CUT].Room >= 13 && FURTHER_SETS[FURTHER_LOG_MUD].Room >= 1 && FURTHER_SETS[FURTHER_LOG_RUT].Room >= 20,
		"logged forest sets have room for all of their pieces");
	Check(FURTHER_SETS[FURTHER_PATH_CLEAR].Set == 200 && FURTHER_SETS[FURTHER_PATH_CLEAR].FirstTile == 6000 && FURTHER_SETS[FURTHER_PATH_CLEAR].Room == 80
		&& FURTHER_SETS[FURTHER_PATH_ROUGH].Set == 201 && FURTHER_SETS[FURTHER_PATH_ROUGH].FirstTile == 6080 && FURTHER_SETS[FURTHER_PATH_ROUGH].Room == 80
		&& FURTHER_SETS[FURTHER_PATH_GREEN].Set == 202 && FURTHER_SETS[FURTHER_PATH_GREEN].FirstTile == 6160 && FURTHER_SETS[FURTHER_PATH_GREEN].Room == 80
		&& FURTHER_SETS[FURTHER_PATH_SAND].Set == 203 && FURTHER_SETS[FURTHER_PATH_SAND].FirstTile == 6240 && FURTHER_SETS[FURTHER_PATH_SAND].Room == 80
		&& FURTHER_SETS[FURTHER_PATH_RIM].Set == 204 && FURTHER_SETS[FURTHER_PATH_RIM].FirstTile == 6320 && FURTHER_SETS[FURTHER_PATH_RIM].Room == 80,
		"walk paths occupy sets 200 to 204 at tiles 6000 to 6399");
	Check(Further_Of_Tile(5999) == -1
		&& Further_Of_Tile(6000) == FURTHER_PATH_CLEAR && Further_Of_Tile(6079) == FURTHER_PATH_CLEAR
		&& Further_Of_Tile(6080) == FURTHER_PATH_ROUGH && Further_Of_Tile(6160) == FURTHER_PATH_GREEN
		&& Further_Of_Tile(6240) == FURTHER_PATH_SAND && Further_Of_Tile(6320) == FURTHER_PATH_RIM
		&& Further_Of_Tile(6399) == FURTHER_PATH_RIM && Further_Of_Tile(6400) == -1,
		"6000 to 6399 map to walk-path sets");
	Check(Is_Walk_Path(FURTHER_PATH_CLEAR) && Is_Walk_Path(FURTHER_PATH_ROUGH) && Is_Walk_Path(FURTHER_PATH_GREEN)
		&& Is_Walk_Path(FURTHER_PATH_SAND) && Is_Walk_Path(FURTHER_PATH_RIM)
		&& !Is_Walk_Path(FURTHER_FOOTPATHS) && !Is_Walk_Path(FURTHER_BREAKWATERS) && !Is_Walk_Path(-1),
		"Is_Walk_Path matches only sets 200 to 204");
	Check(Path_Ground(FURTHER_PATH_CLEAR) == PathGround::CLEAR && Path_Ground(FURTHER_PATH_RIM) == PathGround::CLEAR
		&& Path_Ground(FURTHER_PATH_ROUGH) == PathGround::ROUGH && Path_Ground(FURTHER_PATH_GREEN) == PathGround::GREEN
		&& Path_Ground(FURTHER_PATH_SAND) == PathGround::SAND && Path_Ground(FURTHER_FOOTPATHS) == PathGround::NONE
		&& !Is_Closed_To_Building(FURTHER_PATH_CLEAR) && !Is_Slope_Rock(FURTHER_PATH_CLEAR),
		"Path_Ground maps 200 and 204 to clear, 201..203 to their families, and paths stay open ground");
	Check(FURTHER_SETS[FURTHER_WIDE_CROSSWALKS].Set == 210 && FURTHER_SETS[FURTHER_WIDE_CROSSWALKS].FirstTile == 6500 && FURTHER_SETS[FURTHER_WIDE_CROSSWALKS].Room == 20
		&& FURTHER_SETS[FURTHER_NARROW_CROSSWALKS].Set == 211 && FURTHER_SETS[FURTHER_NARROW_CROSSWALKS].FirstTile == 6520 && FURTHER_SETS[FURTHER_NARROW_CROSSWALKS].Room == 20
		&& Further_Of_Tile(6499) == -1 && Further_Of_Tile(6500) == FURTHER_WIDE_CROSSWALKS && Further_Of_Tile(6539) == FURTHER_NARROW_CROSSWALKS && Further_Of_Tile(6540) == -1
		&& Is_Crosswalk_Set(FURTHER_WIDE_CROSSWALKS) && Is_Crosswalk_Set(FURTHER_NARROW_CROSSWALKS) && !Is_Crosswalk_Set(FURTHER_WIDE_ROADS) && !Is_Closed_To_Building(FURTHER_WIDE_CROSSWALKS),
		"6500 to 6539 are controlled crosswalk road tiles");
	Check(FURTHER_SETS[FURTHER_AIRPORT_RUNWAY].Set == 212 && FURTHER_SETS[FURTHER_AIRPORT_RUNWAY].FirstTile == 6600 && FURTHER_SETS[FURTHER_AIRPORT_RUNWAY].Room == 60
		&& FURTHER_SETS[FURTHER_AIRPORT_TAXIWAY].Set == 213 && FURTHER_SETS[FURTHER_AIRPORT_TAXIWAY].FirstTile == 6660 && FURTHER_SETS[FURTHER_AIRPORT_TAXIWAY].Room == 40
		&& FURTHER_SETS[FURTHER_AIRPORT_APRON].Set == 214 && FURTHER_SETS[FURTHER_AIRPORT_APRON].FirstTile == 6700 && FURTHER_SETS[FURTHER_AIRPORT_APRON].Room == 40
		&& Further_Of_Tile(6599) == -1 && Further_Of_Tile(6600) == FURTHER_AIRPORT_RUNWAY && Further_Of_Tile(6660) == FURTHER_AIRPORT_TAXIWAY
		&& Further_Of_Tile(6700) == FURTHER_AIRPORT_APRON && Further_Of_Tile(6739) == FURTHER_AIRPORT_APRON && Further_Of_Tile(6740) == FURTHER_ERAIL_TUNA_MAX
		&& FURTHER_SETS[FURTHER_ERAIL_TUNA_MAX].Set == 215 && FURTHER_SETS[FURTHER_ERAIL_TUNA_MAX].FirstTile == 6740
		&& FURTHER_SETS[FURTHER_TOKYO_RAIL_TUN_HALF].Set == 222 && FURTHER_SETS[FURTHER_TOKYO_RAIL_TUN_HALF].FirstTile == 6810
		&& Further_Of_Tile(6819) == FURTHER_TOKYO_RAIL_TUN_HALF && Further_Of_Tile(6820) == FURTHER_QUARANTINE_PAD
		&& Is_Airport_Ground(FURTHER_AIRPORT_RUNWAY) && Is_Airport_Ground(FURTHER_AIRPORT_TAXIWAY) && Is_Airport_Ground(FURTHER_AIRPORT_APRON)
		&& !Is_Airport_Ground(FURTHER_WIDE_CROSSWALKS) && Is_Airport_Apron(FURTHER_AIRPORT_APRON) && !Is_Airport_Apron(FURTHER_AIRPORT_RUNWAY)
		&& !Is_Closed_To_Building(FURTHER_AIRPORT_RUNWAY) && !Is_Closed_To_Building(FURTHER_AIRPORT_TAXIWAY) && !Is_Closed_To_Building(FURTHER_AIRPORT_APRON),
		"6600 to 6739 are regional airport ground tiles");
	Check(FURTHER_SETS[FURTHER_QUARANTINE_PAD].Set == 223 && FURTHER_SETS[FURTHER_QUARANTINE_PAD].FirstTile == 6820 && FURTHER_SETS[FURTHER_QUARANTINE_PAD].Room == 40
		&& Further_Of_Tile(6820) == FURTHER_QUARANTINE_PAD && Further_Of_Tile(6859) == FURTHER_QUARANTINE_PAD && Further_Of_Tile(6860) == -1
		&& Is_Quarantine_Pad(FURTHER_QUARANTINE_PAD) && !Is_Quarantine_Pad(FURTHER_AIRPORT_APRON) && !Is_Closed_To_Building(FURTHER_QUARANTINE_PAD),
		"6820 to 6859 are Blue-Zone quarantine containment pad tiles (set 223)");
	Check(FURTHER_SETS[FURTHER_PLOUGH_X].Room >= 21 && FURTHER_SETS[FURTHER_FARM_TRACKS].Room >= 32 && FURTHER_SETS[FURTHER_QUAYS].Room >= QUAY_COUNT, "with room for all of their pieces");
	place = Place_Further(138, 3580, FURTHER_SETS[FURTHER_PLOUGH_X], 21);
	Check(place.Result == Fit::OK && place.EmptySets == 22 && place.EmptyTiles == 960, "ploughed soil behind the landslides keeps tile 4540");
	Check(FURTHER_SETS[FURTHER_LIT_ROAD_TUNNELS].Set == 115 && FURTHER_SETS[FURTHER_LIT_ROAD_TUNNELS].FirstTile == 2000 && FURTHER_SETS[FURTHER_LIT_RAIL_TUNNELS].Set == 118 && FURTHER_SETS[FURTHER_LIT_RAIL_TUNNELS].FirstTile == 2030,
		"the tunnel sets keep their numbers, whatever fills the room before them");
	place = Place_Further(103, 1416, FURTHER_SETS[FURTHER_WIDE_ROADS], 19);
	Check(place.Result == Fit::OK && place.EmptySets == 0 && place.EmptyTiles == 0, "two-lane roads directly behind the narrow bridges");
	place = Place_Further(104, 1435, FURTHER_SETS[FURTHER_NARROW_ROADS], 19);
	Check(place.Result == Fit::OK && place.EmptySets == 0 && place.EmptyTiles == 1, "one-lane roads keep tile 1436 behind 19 two-lane ones");
	place = Place_Further(103, 1416, FURTHER_SETS[FURTHER_FOOTPATHS], 24);
	Check(place.Result == Fit::OK && place.EmptySets == 2 && place.EmptyTiles == 40, "footpaths alone: still set 105, tile 1456");
	Check(Place_Further(103, 1416, FURTHER_SETS[FURTHER_WIDE_ROADS], 21).Result == Fit::TOO_MANY, "more two-lane pieces than their room: refused");
	Check(Place_Further(103, 1416, FURTHER_SETS[FURTHER_WIDE_ROADS], 0).Result == Fit::NO_TILES && Place_Further(103, 1416, FURTHER_SETS[FURTHER_WIDE_ROADS], -5).Result == Fit::NO_TILES, "no pieces: refused");
	Check(Place_Further(104, 1420, FURTHER_SETS[FURTHER_WIDE_ROADS], 19).Result == Fit::SET_TAKEN && Place_Further(103, 1417, FURTHER_SETS[FURTHER_WIDE_ROADS], 19).Result == Fit::TILE_TAKEN, "number or first tile taken: refused");
	Check(Further_Of_Tile(1415) == -1 && Further_Of_Tile(1416) == FURTHER_WIDE_ROADS && Further_Of_Tile(1435) == FURTHER_WIDE_ROADS && Further_Of_Tile(1436) == FURTHER_NARROW_ROADS
		&& Further_Of_Tile(1456) == FURTHER_FOOTPATHS && Further_Of_Tile(1479) == FURTHER_FOOTPATHS, "tiles 1416 to 1479 are roads and footpaths");
	Check(Further_Of_Tile(1480) == FURTHER_CREEKS && Further_Of_Tile(1539) == FURTHER_CREEKS && Further_Of_Tile(1540) == FURTHER_BEACH && Further_Of_Tile(1569) == FURTHER_BEACH
		&& Further_Of_Tile(1570) == FURTHER_SEA_WALLS && Further_Of_Tile(1630) == FURTHER_RETAINING_WALLS && Further_Of_Tile(1690) == FURTHER_SMALL_BRIDGES && Further_Of_Tile(1720) == FURTHER_SEA_PATHS
		&& Further_Of_Tile(1779) == FURTHER_SEA_PATHS && Further_Of_Tile(-1) == -1 && Further_Of_Tile(0xFFFF) == -1, "1480 to 1779 are creeks, beaches, walls, small bridges and sea paths");

	Check(Further_Of_Tile(1780) == FURTHER_SLOPES && Further_Of_Tile(1859) == FURTHER_SLOPES && Further_Of_Tile(1860) == FURTHER_HALF_SLOPES && Further_Of_Tile(1939) == FURTHER_HALF_SLOPES
		&& Further_Of_Tile(1940) == FURTHER_SLOPE_FEET && Further_Of_Tile(1999) == FURTHER_SLOPE_FEET && Further_Of_Tile(2000) == FURTHER_LIT_ROAD_TUNNELS, "1780 to 1999 are the rock slopes and their feet");
	Check(Further_Of_Tile(2039) == FURTHER_LIT_RAIL_TUNNELS && Further_Of_Tile(2040) == FURTHER_STEPS && Further_Of_Tile(2119) == FURTHER_STEPS && Further_Of_Tile(2120) == FURTHER_SHELVES && Further_Of_Tile(2179) == FURTHER_SHELVES
		&& Further_Of_Tile(2180) == FURTHER_GRAVEL, "2040 to 2179 are the steps and shelves");
	place = Place_Further(115, 1972, FURTHER_SETS[FURTHER_STEPS], STEP_SET_COUNT);
	Check(place.Result == Fit::OK && place.EmptySets == 4 && place.EmptyTiles == 68, "steps without tunnels before them: still set 119, tile 2040");

	// The plain piece a twin stands for.
	auto const is_plain = [](int further, int piece, PlainSet set, int plain) {
		PlainPiece const found = Plain_Piece(further, piece);
		return found.Set == set && (set == PlainSet::NONE || found.Piece == plain);
	};
	Check(is_plain(FURTHER_SUSPENSION_BRIDGES, 0, PlainSet::NARROW_BRIDGE, 0) && is_plain(FURTHER_SUSPENSION_BRIDGES, 5, PlainSet::NARROW_BRIDGE, 5)
		&& is_plain(FURTHER_SUSPENSION_BRIDGES, 6, PlainSet::NARROW_BRIDGE, 2) && is_plain(FURTHER_SUSPENSION_BRIDGES, 7, PlainSet::NARROW_BRIDGE, 5)
		&& is_plain(FURTHER_SUSPENSION_BRIDGES, 8, PlainSet::NONE, 0) && is_plain(FURTHER_SUSPENSION_BRIDGES, 11, PlainSet::NONE, 0)
		&& Is_Closed_To_Building(FURTHER_SUSPENSION_BRIDGES), "set 180 twins map 0..5 -> 0..5, 6 -> 2, 7 -> 5, 8..11 -> none, closed to building");
	bool copies = true;
	for (int piece = 0; piece < WALL_COPIES; piece++) {
		copies = copies && is_plain(FURTHER_SEA_WALLS, piece, PlainSet::SHORE, piece) && is_plain(FURTHER_SEA_PATHS, piece, PlainSet::SHORE, piece) && is_plain(FURTHER_RETAINING_WALLS, piece, PlainSet::HALF_CLIFF, piece);
	}
	Check(copies, "the first forty pieces of the wall sets are the plain set's, in its order");
	Check(is_plain(FURTHER_SEA_WALLS, 40, PlainSet::SHORE, 3) && is_plain(FURTHER_SEA_WALLS, 41, PlainSet::SHORE, 3) && is_plain(FURTHER_SEA_WALLS, 42, PlainSet::SHORE, 11) && is_plain(FURTHER_SEA_PATHS, 47, PlainSet::SHORE, 27)
		&& is_plain(FURTHER_SEA_PATHS, 48, PlainSet::SHORE, 3) && is_plain(FURTHER_SEA_WALLS, 51, PlainSet::SHORE, 27) && is_plain(FURTHER_SEA_WALLS, 53, PlainSet::SHORE, 11) && is_plain(FURTHER_SEA_WALLS, 55, PlainSet::SHORE, 27), "ends, steps and fallen walls stand on the four straight shores");
	Check(is_plain(FURTHER_RETAINING_WALLS, 41, PlainSet::HALF_CLIFF, 1) && is_plain(FURTHER_RETAINING_WALLS, 42, PlainSet::HALF_CLIFF, 21) && is_plain(FURTHER_RETAINING_WALLS, 47, PlainSet::HALF_CLIFF, 37)
		&& is_plain(FURTHER_RETAINING_WALLS, 48, PlainSet::HALF_CLIFF, 7) && is_plain(FURTHER_RETAINING_WALLS, 51, PlainSet::HALF_CLIFF, 21), "ends, stairs and fallen walls of the half cliffs");
	Check(is_plain(FURTHER_CREEKS, 31, PlainSet::NONE, 0) && is_plain(FURTHER_CREEKS, 32, PlainSet::SHORE, 3) && is_plain(FURTHER_CREEKS, 35, PlainSet::SHORE, 27) && is_plain(FURTHER_CREEKS, 36, PlainSet::CLIFF, 1)
		&& is_plain(FURTHER_CREEKS, 37, PlainSet::CLIFF, 21) && is_plain(FURTHER_CREEKS, 38, PlainSet::NONE, 0), "a creek's mouths are shores, its falls cliffs, the rest nothing else");
	bool slopes = true;
	for (int piece = 0; piece < SLOPE_COPIES; piece++) {
		slopes = slopes && is_plain(FURTHER_SLOPES, piece, PlainSet::CLIFF, piece) && is_plain(FURTHER_HALF_SLOPES, piece, PlainSet::HALF_CLIFF, piece) && is_plain(FURTHER_SLOPE_FEET, piece, PlainSet::NONE, 0);
	}
	Check(slopes, "the slopes begin with the pieces of the cliffs and the half cliffs, a foot stands for itself");
	Check(is_plain(FURTHER_SLOPES, 40, PlainSet::CLIFF, 7) && is_plain(FURTHER_SLOPES, 43, PlainSet::CLIFF, 17) && is_plain(FURTHER_SLOPES, 44, PlainSet::CLIFF, 25) && is_plain(FURTHER_SLOPES, 47, PlainSet::CLIFF, 37)
		&& is_plain(FURTHER_HALF_SLOPES, 41, PlainSet::HALF_CLIFF, 7) && is_plain(FURTHER_HALF_SLOPES, 46, PlainSet::HALF_CLIFF, 37) && is_plain(FURTHER_SLOPES, 48, PlainSet::NONE, 0) && is_plain(FURTHER_HALF_SLOPES, 48, PlainSet::NONE, 0), "their ends stand on the four straight cliffs");
	bool kinds = Slope_Kind_Of(-1) == SlopeKind::NONE && Slope_Kind_Of(FURTHER_LANDSLIDES) == SlopeKind::NONE && Slope_Kind_Of(FURTHER_STEPS) == SlopeKind::NONE;
	for (int number = 1; number < SLOPE_KINDS; number++) {
		SlopeKind const kind = static_cast<SlopeKind>(number);
		SlopeSets const & sets = Sets_Of(kind);
		for (int const set : {sets.Full, sets.Half, sets.Feet}) {
			kinds = kinds && Slope_Kind_Of(set) == kind && Is_Slope_Rock(set) && Is_Full_Slope(set) == (set == sets.Full) && Is_Half_Slope(set) == (set == sets.Half);
		}
		kinds = kinds && FURTHER_SETS[sets.Full].Room >= SLOPE_SET_COUNT && FURTHER_SETS[sets.Half].Room >= SLOPE_SET_COUNT;
		for (int piece = 0; piece < SLOPE_SET_COUNT; piece++) {
			PlainPiece const rock = Plain_Piece(FURTHER_SLOPES, piece);
			kinds = kinds && is_plain(sets.Full, piece, PlainSet::CLIFF, rock.Piece) && is_plain(sets.Half, piece, PlainSet::HALF_CLIFF, rock.Piece) && is_plain(sets.Feet, piece, PlainSet::NONE, 0);
		}
	}
	Check(kinds, "gravel, forest and plants have the pieces of the fallen rock");

	bool slides = Is_Landslide(FURTHER_LANDSLIDES) && Is_Landslide(FURTHER_EAST_LANDSLIDES) && !Is_Landslide(FURTHER_FOREST) && !Is_Landslide(-1);
	for (int const set : {FURTHER_LANDSLIDES, FURTHER_EAST_LANDSLIDES}) {
		slides = slides && Is_Slope_Rock(set) && Is_Closed_To_Building(set) && is_plain(set, 0, PlainSet::NONE, 0);
		for (int piece = 0; piece < 4; piece++) {
			std::vector<int> found((std::size_t)(Slide_Length(piece) * SLIDE_ROWS), 0);
			for (int along = 0; along < Slide_Length(piece); along++) {
				for (int row = 0; row < SLIDE_ROWS; row++) {
					int const slot = Slide_Slot(set, piece, along, row);
					found[(std::size_t)slot]++;
					slides = slides && Slide_Row(set, piece, slot) == row && Slide_Face_Levels(set, piece, slot) == (row == 1 || row == 2 ? (piece % 2 == 0 ? 4 : 2) : 0);
				}
			}
			for (int const count : found) slides = slides && count == 1;
		}
	}
	Check(slides && Slide_Face_Levels(FURTHER_FOREST, 0, 8) == 0 && Slide_Slot(FURTHER_LANDSLIDES, 0, 2, 1) == 10 && Slide_Slot(FURTHER_EAST_LANDSLIDES, 0, 2, 1) == 13, "a landslide has its cliff in its second and third row");
	Check(Is_Slope_Rock(FURTHER_SLOPES) && Is_Slope_Rock(FURTHER_HALF_SLOPES) && Is_Slope_Rock(FURTHER_SLOPE_FEET) && !Is_Slope_Rock(FURTHER_RETAINING_WALLS) && !Is_Slope_Rock(-1), "all three are rock that never bends");
	Check(Is_Slope_Rock(FURTHER_STEPS) && Is_Slope_Rock(FURTHER_SHELVES) && Is_Step_Rock(FURTHER_STEPS) && Is_Step_Rock(FURTHER_SHELVES) && !Is_Step_Rock(FURTHER_SLOPE_FEET) && !Is_Step_Rock(-1)
		&& is_plain(FURTHER_STEPS, 0, PlainSet::NONE, 0) && is_plain(FURTHER_STEPS, 20, PlainSet::NONE, 0) && is_plain(FURTHER_SHELVES, 0, PlainSet::NONE, 0), "so are steps and shelves, which stand for no other piece");
	bool quays = true;
	for (int piece = 0; piece < QUAY_RAMPS; piece++) {
		quays = quays && is_plain(FURTHER_QUAYS, piece, PlainSet::SHORE, SHORE_STRAIGHT[piece % 4]);
	}
	Check(quays && is_plain(FURTHER_QUAYS, 4, PlainSet::SHORE, 3) && is_plain(FURTHER_QUAYS, 11, PlainSet::SHORE, 27), "quays and heads of wharves are shores of one cell, south, east, north, west");
	Check(is_plain(FURTHER_QUAYS, 12, PlainSet::SHORE, 0) && is_plain(FURTHER_QUAYS, 13, PlainSet::SHORE, 8) && is_plain(FURTHER_QUAYS, 14, PlainSet::SHORE, 16) && is_plain(FURTHER_QUAYS, 15, PlainSet::SHORE, 24)
		&& is_plain(FURTHER_QUAYS, 16, PlainSet::NONE, 0), "boat ramps are shores of two");
	bool farms = !Is_Farm_Ground(-1) && !Is_Farm_Ground(FURTHER_EAST_LANDSLIDES) && !Is_Farm_Ground(FURTHER_QUAYS);
	for (int set = FURTHER_PLOUGH_X; set <= FURTHER_CRANBERRIES; set++) {
		farms = farms && Is_Farm_Ground(set) && !Is_Closed_To_Building(set) && !Is_Slope_Rock(set) && is_plain(set, 0, PlainSet::NONE, 0)
			&& Turned_Field(Turned_Field(set)) == set && (Turned_Field(set) == set) == (set >= FURTHER_FARM_TRACKS);
	}
	Check(farms && Turned_Field(FURTHER_PLOUGH_X) == FURTHER_PLOUGH_Y && Turned_Field(FURTHER_OLD_FIELD_Y) == FURTHER_OLD_FIELD_X && Turned_Field(FURTHER_WIDE_ROADS) == FURTHER_WIDE_ROADS && Turned_Field(-1) == -1,
		"a farm is open to building, and each field has its like with the rows the other way");
	bool logging = !Is_Logging_Ground(-1) && !Is_Logging_Ground(FURTHER_BREAKWATERS) && !Is_Logging_Ground(FURTHER_COUNT);
	for (int set = FURTHER_LOG_CUT; set <= FURTHER_LOG_RUT; set++) {
		logging = logging && Is_Logging_Ground(set) && !Is_Closed_To_Building(set) && !Is_Slope_Rock(set) && !Is_Farm_Ground(set) && is_plain(set, 0, PlainSet::NONE, 0);
	}
	Check(logging, "logged forest ground is open to building, not slope rock, and not farm ground");
	bool harbours = !Stands_In_Water(FURTHER_QUAYS) && !Stands_In_Water(FURTHER_SEA_WALLS) && !Stands_In_Water(-1) && Is_Closed_To_Building(FURTHER_QUAYS);
	for (int const set : {FURTHER_WHARVES, FURTHER_FLOATS, FURTHER_BREAKWATERS}) {
		harbours = harbours && Stands_In_Water(set) && Is_Closed_To_Building(set) && is_plain(set, 0, PlainSet::NONE, 0);
	}
	Check(harbours, "no structure on a harbour, and what lies out on the water stands for no shore");
	Check(!Is_Wharf_Deck(FURTHER_WHARVES, 0) && Is_Wharf_Deck(FURTHER_WHARVES, 1) && Is_Wharf_Deck(FURTHER_WHARVES, 15) && !Is_Wharf_Deck(FURTHER_FLOATS, 1) && !Is_Wharf_Deck(-1, 3)
		&& Is_Quay_Wall(FURTHER_QUAYS, 0) && Is_Quay_Wall(FURTHER_QUAYS, QUAY_HEADS + 3) && !Is_Quay_Wall(FURTHER_QUAYS, QUAY_BEACH_HEADS) && !Is_Quay_Wall(FURTHER_QUAYS, QUAY_RAMPS) && !Is_Quay_Wall(FURTHER_SEA_WALLS, 0),
		"water runs on below a deck, and the edge of a quay is no beach");
	Check(is_plain(FURTHER_SEA_WALLS, 56, PlainSet::NONE, 0) && is_plain(FURTHER_SEA_WALLS, -1, PlainSet::NONE, 0) && is_plain(FURTHER_RETAINING_WALLS, 52, PlainSet::NONE, 0) && is_plain(FURTHER_SMALL_BRIDGES, 0, PlainSet::NONE, 0)
		&& is_plain(FURTHER_WIDE_ROADS, 3, PlainSet::NONE, 0) && is_plain(FURTHER_BEACH, 0, PlainSet::NONE, 0) && is_plain(-1, 3, PlainSet::NONE, 0), "every other piece stands for itself");
	Check(Road_Over_Bridge(0) == FURTHER_NARROW_ROADS && Road_Over_Bridge(3) == FURTHER_WIDE_ROADS && Road_Over_Bridge(5) == FURTHER_FOOTPATHS && Road_Over_Bridge(7) == FURTHER_NARROW_ROADS && Road_Over_Bridge(9) == FURTHER_FOOTPATHS
		&& Road_Over_Bridge(10) == -1 && Road_Over_Bridge(-1) == -1, "the roads over the small bridges");
	bool is_bridge = true;
	constexpr int ROADS[] = {FURTHER_WIDE_ROADS, FURTHER_NARROW_ROADS, FURTHER_FOOTPATHS};
	for (int const road : ROADS) {
		for (int kind = 0; kind < 4; kind++) {
			int const piece = Small_Bridge(road, (kind & 1) == 0, (kind & 2) != 0);
			int const wide = road == FURTHER_WIDE_ROADS ? 2 : 1;
			int crossed = 0;
			for (int cell = 0; cell < 3 * wide; cell++) {
				int const along = (kind & 1) == 0 ? cell % 3 : cell / wide;
				is_bridge = is_bridge && Is_Over_Creek(piece, cell) == (along == 1);
				crossed += Is_Over_Creek(piece, cell) ? 1 : 0;
			}
			is_bridge = is_bridge && piece >= 0 && piece < SMALL_BRIDGE_COUNT && Road_Over_Bridge(piece) == road && crossed == wide;
		}
	}
	Check(is_bridge && Small_Bridge(FURTHER_NARROW_ROADS, false, false) == 1 && Small_Bridge(FURTHER_WIDE_ROADS, true, true) == 2 && Small_Bridge(FURTHER_FOOTPATHS, true, true) == 8, "each road has its bridges, and the creek runs below the middle of them");
	Check(Is_Closed_To_Building(FURTHER_SEA_WALLS) && Is_Closed_To_Building(FURTHER_CREEKS) && !Is_Closed_To_Building(FURTHER_NARROW_ROADS) && !Is_Closed_To_Building(FURTHER_BEACH) && !Is_Closed_To_Building(-1), "no structure on walls and creeks");
	Check(Is_Closed_To_Building(FURTHER_LIT_ROAD_TUNNELS) && Is_Closed_To_Building(FURTHER_ROCK_ROAD_TUNNELS) && Is_Closed_To_Building(FURTHER_STONE_RAIL_TUNNELS) && Is_Closed_To_Building(FURTHER_LIT_RAIL_TUNNELS), "nor in the mouths of the tunnels");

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
