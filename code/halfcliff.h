/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>

// The half-height cliff set and its ramp set: where their tiles sit in a theatre.
//
// A map stores tile numbers, so a set that maps use must keep its numbers whatever else the theatre holds. The
// theatre's own sets are numbered without gaps from 0, and the generated ground sets of LATGEN.INI follow them, so
// the next free number moves when either grows. The half cliff sets are therefore read at fixed tile numbers past
// both, in every theatre, and the numbers between are filled with empty sets and tiles that have no image.
//
// Reserved: tile sets below HALF_CLIFF_SET_MIN and tiles below CLIFF_FIRST_TILE stay free for the theatre's own
// sets and further generated ground sets. The ramp set owns RAMP_FIRST_TILE up to FIXED_END, more than it holds
// today, so it can grow without moving anything behind it.

namespace HalfCliff
{
	constexpr int LEVELS = 2;				// the height of a half cliff face
	constexpr int CLIFF_SET = 100;			// the set number the shipped theatre files give the half cliff set
	constexpr int CLIFF_FIRST_TILE = 1300;
	constexpr int CLIFF_TILES = 40;			// one piece for each piece of the full cliff set, in its order
	constexpr int RAMP_SET = 101;
	constexpr int RAMP_FIRST_TILE = 1340;
	constexpr int RAMP_TILES = 8;			// as shipped: two pieces (the lane's two sides) for each of the four directions.
											// The game asks the loaded count (IsometricTileTypeClass::HalfCliffRampsCount), not this.
	constexpr int FIXED_END = 1380;			// one past the last tile number kept for the two sets

	/*
	 * Sets a theatre may hold behind the narrow bridges, whose tiles run from FIXED_END to the first of these. No key
	 * of [General] names them: a theatre whose file has one of the sections holds that set, at its own number.
	 */
	struct FurtherSet
	{
		int Set;
		int FirstTile;
		int Room;
	};

	constexpr int FURTHER_WIDE_ROADS = 0;	// roads of two lanes, two cells wide
	constexpr int FURTHER_NARROW_ROADS = 1;	// roads of one lane, one cell wide
	constexpr int FURTHER_FOOTPATHS = 2;
	constexpr int FURTHER_CREEKS = 3;		// the pieces of a creek, in the order of rmgcreek.h
	constexpr int FURTHER_BEACH = 4;		// more pieces for a beach, behind those of BeachPieceSet
	constexpr int FURTHER_SEA_WALLS = 5;	// shores with a wall and a road of one lane on it
	constexpr int FURTHER_RETAINING_WALLS = 6;	// half cliffs with a wall for a face
	constexpr int FURTHER_SMALL_BRIDGES = 7;	// a road or a footpath over a creek
	constexpr int FURTHER_SEA_PATHS = 8;	// shores with a wall and a footpath on it
	constexpr int FURTHER_SLOPES = 9;		// cliffs of fallen rock, earth and roots in the place of a sheer face
	constexpr int FURTHER_HALF_SLOPES = 10;	// the same for the half cliffs
	constexpr int FURTHER_SLOPE_FEET = 11;	// rock lying on level ground before the two
	constexpr int FURTHER_LIT_ROAD_TUNNELS = 12;	// tunnel mouths (tunnelset.h): a road through concrete with lamps
	constexpr int FURTHER_ROCK_ROAD_TUNNELS = 13;	// a road through bare rock
	constexpr int FURTHER_STONE_RAIL_TUNNELS = 14;	// rails through an old arch of stone
	constexpr int FURTHER_LIT_RAIL_TUNNELS = 15;	// rails through concrete with lamps
	constexpr int FURTHER_STEPS = 16;		// ground that comes down in broken steps: the shapes of the plain ramps, closed
	constexpr int FURTHER_SHELVES = 17;		// closed level ground between them, at any height
	constexpr int FURTHER_GRAVEL = 18;		// cliffs that are a hillside of loose gravel, with the half ones and the feet behind them
	constexpr int FURTHER_HALF_GRAVEL = 19;
	constexpr int FURTHER_GRAVEL_FEET = 20;
	constexpr int FURTHER_FOREST = 21;		// the same grown over with forest; the trees are the map's own
	constexpr int FURTHER_HALF_FOREST = 22;
	constexpr int FURTHER_FOREST_FEET = 23;
	constexpr int FURTHER_LANDSLIDES = 24;	// a whole landslide in one tile, with the ground behind its brow and under its tongue; it falls to the south
	constexpr int FURTHER_CURVED_RAMPS = 25;	// curved ramps (rmgramps.h): 6 earth shapes x 8 orientations, then 4 road shapes x 8
	constexpr int FURTHER_BREAKABLE_SLOPES = 26;	// breakable slopes (CSLOPE, set 129, tiles 2900..2979): 16 a kind, intact/fallen pairs
	constexpr int FURTHER_SLOPE_FLANKS = 27;	// slope flanks beside ramps (SFLANK, set 130, tiles 2980..3059): 16 a kind, 8 used
	constexpr int FURTHER_PALE_GRAVEL = 28;	// gravel of another colour
	constexpr int FURTHER_HALF_PALE_GRAVEL = 29;
	constexpr int FURTHER_PALE_GRAVEL_FEET = 30;
	constexpr int FURTHER_GROWTH = 31;		// slopes under low plants, without trees
	constexpr int FURTHER_HALF_GROWTH = 32;
	constexpr int FURTHER_GROWTH_FEET = 33;
	constexpr int FURTHER_EAST_LANDSLIDES = 34;	// landslides that fall to the east
	constexpr int FURTHER_PLOUGH_X = 35;	// ploughed soil, its rows along x; of each kind of field the set behind it has them along y
	constexpr int FURTHER_PLOUGH_Y = 36;
	constexpr int FURTHER_STUBBLE_X = 37;
	constexpr int FURTHER_STUBBLE_Y = 38;
	constexpr int FURTHER_CROP_X = 39;
	constexpr int FURTHER_CROP_Y = 40;
	constexpr int FURTHER_OLD_FIELD_X = 41;	// a field that was given up
	constexpr int FURTHER_OLD_FIELD_Y = 42;
	constexpr int FURTHER_FARM_TRACKS = 43;	// farm tracks, ditches and drowned hollows
	constexpr int FURTHER_CRANBERRIES = 44;
	constexpr int FURTHER_QUAYS = 45;		// shores with a quay, the head of a wharf or a boat ramp
	constexpr int FURTHER_WHARVES = 46;		// decks on piles, on open water as the two behind them
	constexpr int FURTHER_FLOATS = 47;
	constexpr int FURTHER_BREAKWATERS = 48;
	constexpr int FURTHER_SUSPENSION_BRIDGES = 49;	// Pacific Northwest Lions Gate two-lane suspension bridge (tile set 180)
	constexpr int FURTHER_LOG_CUT = 50;		// felled forest floor, edges and corners (LGCUT)
	constexpr int FURTHER_LOG_MUD = 51;		// 3 x 3 churned landing of a logged patch (LGMUD)
	constexpr int FURTHER_LOG_RUT = 52;		// ruts on open and felled ground (LGRUT)
	constexpr int FURTHER_PATH_CLEAR = 53;	// walk paths on clear ground and slopes (WPATH)
	constexpr int FURTHER_PATH_ROUGH = 54;	// walk paths on rough / forest floor (WPATR)
	constexpr int FURTHER_PATH_GREEN = 55;	// walk paths on green ground (WPATG)
	constexpr int FURTHER_PATH_SAND = 56;	// walk paths on sand (WPATS)
	constexpr int FURTHER_PATH_RIM = 57;	// walk paths on patch rims: clear look, patch land (WPATF)
	constexpr int FURTHER_WIDE_CROSSWALKS = 58;	// 2-lane road stop bars, crosswalks, and rail crossing pavement marks
	constexpr int FURTHER_NARROW_CROSSWALKS = 59;	// 1-lane road stop bars, crosswalks, and rail crossing pavement marks
	constexpr int FURTHER_AIRPORT_RUNWAY = 60;	// 3-cell-wide regional civilian airport asphalt runway
	constexpr int FURTHER_AIRPORT_TAXIWAY = 61;	// airport yellow-centreline taxiways and hold-short bars
	constexpr int FURTHER_AIRPORT_APRON = 62;		// poured-concrete airport tie-down apron and road throat
	constexpr int FURTHER_ERAIL_TUNA_MAX = 63;		// elevated rail tunnel style A (corrugated arch), max cliff (4 levels)
	constexpr int FURTHER_ERAIL_TUNB_MAX = 64;		// elevated rail tunnel style B (fortified blast-gate), max cliff (4 levels)
	constexpr int FURTHER_ERAIL_TUNC_MAX = 65;		// elevated rail tunnel style C (rock-cut), max cliff (4 levels)
	constexpr int FURTHER_ERAIL_TUNA_HALF = 66;		// elevated rail tunnel style A, half cliff (2 levels)
	constexpr int FURTHER_ERAIL_TUNB_HALF = 67;		// elevated rail tunnel style B, half cliff (2 levels)
	constexpr int FURTHER_ERAIL_TUNC_HALF = 68;		// elevated rail tunnel style C, half cliff (2 levels)
	constexpr int FURTHER_TOKYO_RAIL_TUN_MAX = 69;	// Tokyo style D (Shinkansen flared acoustic hood), max cliff (4 levels)
	constexpr int FURTHER_TOKYO_RAIL_TUN_HALF = 70;	// Tokyo style D (urban concrete box portal), half cliff (2 levels)
	constexpr int FURTHER_QUARANTINE_PAD = 71;		// Blue-Zone GDI/OLL ferro-concrete Tiberium containment pads and harvester throats (TileSet0223)
	constexpr int FURTHER_COUNT = 72;
	constexpr FurtherSet FURTHER_SETS[FURTHER_COUNT] = {
		{103, 1416, 20},
		{104, 1436, 20},
		{105, 1456, 24},
		{106, 1480, 60},
		{107, 1540, 30},
		{108, 1570, 60},
		{109, 1630, 60},
		{110, 1690, 30},
		{111, 1720, 60},
		{112, 1780, 80},
		{113, 1860, 80},
		{114, 1940, 60},
		{115, 2000, 10},
		{116, 2010, 10},
		{117, 2020, 10},
		{118, 2030, 10},
		{119, 2040, 80},
		{120, 2120, 60},
		{121, 2180, 80},
		{122, 2260, 80},
		{123, 2340, 60},
		{124, 2400, 80},
		{125, 2480, 80},
		{126, 2560, 60},
		{127, 2620, 80},
		{128, 2700, 200},		// curved ramps
		{129, 2900, 80},		// breakable slopes
		{130, 2980, 80},		// slope flanks beside ramps
		{131, 3060, 80},
		{132, 3140, 80},
		{133, 3220, 60},
		{134, 3280, 80},
		{135, 3360, 80},
		{136, 3440, 60},
		{137, 3500, 80},
		{160, 4540, 30},		// 138 to 159, tiles 3580 to 4539, are kept for slopes and mountains
		{161, 4570, 30},
		{162, 4600, 30},
		{163, 4630, 30},
		{164, 4660, 30},
		{165, 4690, 30},
		{166, 4720, 30},
		{167, 4750, 30},
		{168, 4780, 40},
		{169, 4820, 30},
		{170, 4900, 24},		// tiles 4850 to 4899 are kept for farms
		{171, 4924, 24},
		{172, 4948, 12},
		{173, 4960, 16},
		{180, 5100, 24},		// sets 174..179 and tiles 4976..5099 are kept free
		{190, 5400, 20},		// sets 181..189 and tiles 5124..5399 are kept free
		{191, 5420, 10},
		{192, 5430, 30},
		{200, 6000, 80},		// sets 193..199 and tiles 5460..5999 are kept free
		{201, 6080, 80},
		{202, 6160, 80},
		{203, 6240, 80},
		{204, 6320, 80},
		{210, 6500, 20},		// sets 205..209 and tiles 6400..6499 are kept free
		{211, 6520, 20},
		{212, 6600, 60},		// tiles 6540 to 6599 are kept free behind crosswalks
		{213, 6660, 40},
		{214, 6700, 40},
		{215, 6740, 10},		// elevrail style A max (RTUNA01..04)
		{216, 6750, 10},		// elevrail style B max (RTUNB01..04)
		{217, 6760, 10},		// elevrail style C max (RTUNC01..04)
		{218, 6770, 10},		// elevrail style A half (HRTUNA01..04)
		{219, 6780, 10},		// elevrail style B half (HRTUNB01..04)
		{220, 6790, 10},		// elevrail style C half (HRTUNC01..04)
		{221, 6800, 10},		// Tokyo style D max (TKTUND01..04)
		{222, 6810, 10},		// Tokyo style D half (HKTUND01..04)
		{223, 6820, 40}			// Blue-Zone quarantine containment pads (TKQPD01..24)
	};

	// Which of the further sets a tile number belongs to by the fixed numbering, loaded or not; -1 for none.
	constexpr int Further_Of_Tile(int tile)
	{
		if (tile < FURTHER_SETS[0].FirstTile) return -1;
		for (int n = 0; n < FURTHER_COUNT; n++) {
			if (tile >= FURTHER_SETS[n].FirstTile && tile < FURTHER_SETS[n].FirstTile + FURTHER_SETS[n].Room) return n;
		}
		return -1;
	}

	/*
	 * Some pieces of the further sets are a piece of another set, cell for cell, with something built on it or running
	 * over it: a shore or a half cliff with a wall, a shore with a quay, a shore a creek runs out of, a cliff it falls over, a cliff
	 * whose face is a slope of fallen rock. Everything that asks what a tile is takes such a twin for the plain piece (IsometricTileTypeClass::Plain_Twin).
	 */
	enum class PlainSet { NONE, SHORE, HALF_CLIFF, CLIFF, RAMP, HALF_RAMP, NARROW_BRIDGE };

	/*
	 * What a slope is made of. Each kind has three sets with the same pieces: full slopes, half slopes and their feet.
	 */
	enum class SlopeKind : unsigned char { NONE, ROCK, GRAVEL, PALE_GRAVEL, FOREST, GROWTH };

	struct SlopeSets
	{
		int Full;
		int Half;
		int Feet;
	};

	constexpr int SLOPE_KINDS = 6;
	constexpr SlopeSets SLOPE_SETS[SLOPE_KINDS] = {
		{-1, -1, -1},
		{FURTHER_SLOPES, FURTHER_HALF_SLOPES, FURTHER_SLOPE_FEET},
		{FURTHER_GRAVEL, FURTHER_HALF_GRAVEL, FURTHER_GRAVEL_FEET},
		{FURTHER_PALE_GRAVEL, FURTHER_HALF_PALE_GRAVEL, FURTHER_PALE_GRAVEL_FEET},
		{FURTHER_FOREST, FURTHER_HALF_FOREST, FURTHER_FOREST_FEET},
		{FURTHER_GROWTH, FURTHER_HALF_GROWTH, FURTHER_GROWTH_FEET}
	};

	constexpr SlopeSets const & Sets_Of(SlopeKind kind)
	{
		return SLOPE_SETS[static_cast<int>(kind)];
	}

	// The kind of slope a set belongs to, its feet counted in. NONE for every other set.
	constexpr SlopeKind Slope_Kind_Of(int further)
	{
		for (int kind = 1; kind < SLOPE_KINDS; kind++) {
			if (further == SLOPE_SETS[kind].Full || further == SLOPE_SETS[kind].Half || further == SLOPE_SETS[kind].Feet) return static_cast<SlopeKind>(kind);
		}
		return SlopeKind::NONE;
	}

	constexpr bool Is_Full_Slope(int further)
	{
		SlopeKind const kind = Slope_Kind_Of(further);
		return kind != SlopeKind::NONE && further == Sets_Of(kind).Full;
	}

	constexpr bool Is_Half_Slope(int further)
	{
		SlopeKind const kind = Slope_Kind_Of(further);
		return kind != SlopeKind::NONE && further == Sets_Of(kind).Half;
	}

	struct PlainPiece
	{
		PlainSet Set;
		int Piece;			// counted from 0
	};

	constexpr int WALL_COPIES = 40;			// the wall sets begin with a twin of each piece, in the order of the plain set
	constexpr int WALL_ENDS = 40;			// then eight ends, two on each of four pieces
	constexpr int SEA_WALL_STEPS = 48;		// one with steps to the water on each of the straight pieces of one cell
	constexpr int SEA_WALL_BROKEN = 52;		// one whose wall has fallen down
	constexpr int SEA_WALL_COUNT = 56;
	constexpr int RETAINING_WALL_COUNT = 52;

	constexpr int SLOPE_COPIES = 40;		// the slope sets begin in the same way
	constexpr int SLOPE_ENDS = 40;			// eight ends, where plain cliff goes on: two on each straight piece of one cell
	constexpr int SLOPE_SET_COUNT = 48;

	// Breakable slopes (set 129, CSLOPE): 16 slots a kind: kind * 16 + (0 full, 8 half) + (S 0, E 2, N 4, W 6) + (0 intact, 1 fallen).
	// Slope flanks (set 130, SFLANK): 16 slots a kind, 8 used: kind * 16 + (0 full, 4 half) + (S 0, E 2) + (0 W/N flank, 1 E/S flank).
	constexpr int BREAKABLE_STRIDE = 16;
	constexpr int BREAKABLE_KINDS = 4;		// 0 rock, 1 gravel, 2 forest, 3 pale gravel (kind 4 kept free)
	constexpr int BREAKABLE_USED_COUNT = BREAKABLE_KINDS * BREAKABLE_STRIDE;
	constexpr int FLANK_STRIDE = 16;
	constexpr int FLANK_PER_KIND = 8;

	constexpr int Breakable_Kind_Index(SlopeKind kind)
	{
		switch (kind) {
		case SlopeKind::ROCK: return 0;
		case SlopeKind::GRAVEL: return 1;
		case SlopeKind::FOREST: return 2;
		case SlopeKind::PALE_GRAVEL: return 3;
		default: return -1;
		}
	}

	constexpr SlopeKind Breakable_Kind(int piece)
	{
		if (piece < 0 || piece >= BREAKABLE_USED_COUNT) return SlopeKind::NONE;
		switch (piece / BREAKABLE_STRIDE) {
		case 0: return SlopeKind::ROCK;
		case 1: return SlopeKind::GRAVEL;
		case 2: return SlopeKind::FOREST;
		case 3: return SlopeKind::PALE_GRAVEL;
		default: return SlopeKind::NONE;
		}
	}

	constexpr bool Is_Breakable_Intact(int further, int piece)
	{
		return further == FURTHER_BREAKABLE_SLOPES && piece >= 0 && piece < BREAKABLE_USED_COUNT && (piece & 1) == 0;
	}

	constexpr bool Is_Breakable_Fallen(int further, int piece)
	{
		return further == FURTHER_BREAKABLE_SLOPES && piece >= 0 && piece < BREAKABLE_USED_COUNT && (piece & 1) == 1;
	}

	constexpr bool Is_Breakable_Full(int piece)
	{
		return piece >= 0 && piece < BREAKABLE_USED_COUNT && (piece % BREAKABLE_STRIDE) < 8;
	}

	// Slot index in set 129. dir: 0 = S, 1 = E, 2 = N, 3 = W.
	constexpr int Breakable_Index(SlopeKind kind, bool is_full, int dir, bool fallen)
	{
		int const k = Breakable_Kind_Index(kind);
		if (k < 0 || dir < 0 || dir >= 4) return -1;
		return k * BREAKABLE_STRIDE + (is_full ? 0 : 8) + dir * 2 + (fallen ? 1 : 0);
	}

	constexpr bool Is_Flank_Full(int piece)
	{
		return piece >= 0 && piece < BREAKABLE_USED_COUNT && (piece % FLANK_STRIDE) < 4;
	}

	// Slot index in set 130. is_east: false = S-facing ramp, true = E-facing. is_second: false = W/N flank, true = E/S flank.
	constexpr int Flank_Index(SlopeKind kind, bool is_full, bool is_east, bool is_second)
	{
		int const k = Breakable_Kind_Index(kind);
		if (k < 0) return -1;
		return k * FLANK_STRIDE + (is_full ? 0 : 4) + (is_east ? 2 : 0) + (is_second ? 1 : 0);
	}

	// Slot index in set 130 matching a plain SlopeSetPieces (RAMP01..04 -> 0..3) or HalfCliffRamps (HRAMP01..04 -> 0..3) twin piece.
	constexpr int Flank_For_Twin(SlopeKind kind, bool is_full, int twin_piece)
	{
		int const k = Breakable_Kind_Index(kind);
		if (k < 0 || twin_piece < 0 || twin_piece >= 4) return -1;
		constexpr int FULL_OFFSET[4] = {0, 1, 3, 2};	// RAMP01->0, RAMP02->1, RAMP03->3, RAMP04->2
		constexpr int HALF_OFFSET[4] = {6, 7, 4, 5};	// HRAMP01->6, HRAMP02->7, HRAMP03->4, HRAMP04->5
		return k * FLANK_STRIDE + (is_full ? FULL_OFFSET[twin_piece] : HALF_OFFSET[twin_piece]);
	}

	// Rim cells of standing full breakable slopes falling N (5x4, y=2) or W (4x5, x=2), for Is_Flat_Rock_Cliff.
	constexpr bool Is_Breakable_NW_Rim(int piece, int subtile)
	{
		if (piece < 0 || piece >= BREAKABLE_USED_COUNT || subtile < 0 || subtile >= 20) return false;
		int const offset = piece % BREAKABLE_STRIDE;
		if (offset == 4) return subtile / 5 == 2;	// full N intact: row y = 2 (subtiles 10..14)
		if (offset == 6) return subtile % 4 == 2;	// full W intact: col x = 2 (subtiles 2, 6, 10, 14, 18)
		return false;
	}

	// The straight shore pieces that are one cell long, counted from 0: water south, east, north and west of the land.
	constexpr int SHORE_STRAIGHT[4] = {3, 11, 19, 27};

	constexpr int QUAY_HEADS = 4;			// four quays, then four heads of wharves on one
	constexpr int QUAY_BEACH_HEADS = 8;		// and four on the plain beach
	constexpr int QUAY_RAMPS = 12;			// quays and heads of wharves on straight pieces of one cell, then boat ramps on those of two
	constexpr int QUAY_COUNT = 16;
	constexpr int SHORE_STRAIGHT_LONG[4] = {0, 8, 16, 24};

	constexpr PlainPiece Plain_Piece(int further, int piece)
	{
		if (piece < 0) return {PlainSet::NONE, 0};
		switch (further) {
		case FURTHER_CREEKS:
			if (piece >= 32 && piece < 36) return {PlainSet::SHORE, SHORE_STRAIGHT[piece - 32]};
			if (piece == 36 || piece == 37) return {PlainSet::CLIFF, piece == 36 ? 1 : 21};
			break;
		case FURTHER_SEA_WALLS:
		case FURTHER_SEA_PATHS:
			if (piece < WALL_COPIES) return {PlainSet::SHORE, piece};
			if (piece < SEA_WALL_STEPS) return {PlainSet::SHORE, SHORE_STRAIGHT[(piece - WALL_ENDS) / 2]};
			if (piece < SEA_WALL_COUNT) return {PlainSet::SHORE, SHORE_STRAIGHT[piece % 4]};
			break;
		case FURTHER_QUAYS:
			if (piece < QUAY_RAMPS) return {PlainSet::SHORE, SHORE_STRAIGHT[piece % 4]};
			if (piece < QUAY_COUNT) return {PlainSet::SHORE, SHORE_STRAIGHT_LONG[piece - QUAY_RAMPS]};
			break;
		case FURTHER_SUSPENSION_BRIDGES: {
			// Pieces 0..5 match set 102's bank ends and piers; 6 and 7 are water piers (twins of 2 and 5); 8..11 are outer anchorage blocks.
			constexpr int SUSP_TWINS[8] = {0, 1, 2, 3, 4, 5, 2, 5};
			if (piece < 8) return {PlainSet::NARROW_BRIDGE, SUSP_TWINS[piece]};
			break;
		}
		case FURTHER_RETAINING_WALLS: {
			constexpr int OTHERS[RETAINING_WALL_COUNT - WALL_COPIES] = {1, 1, 21, 21, 28, 28, 37, 37, 7, 17, 1, 21};
			if (piece < WALL_COPIES) return {PlainSet::HALF_CLIFF, piece};
			if (piece < RETAINING_WALL_COUNT) return {PlainSet::HALF_CLIFF, OTHERS[piece - WALL_COPIES]};
			break;
		}
		case FURTHER_SLOPE_FLANKS: {
			int const offset = piece % FLANK_STRIDE;
			if (piece < BREAKABLE_USED_COUNT && offset < FLANK_PER_KIND) {
				constexpr int FULL_TWINS[4] = {0, 1, 3, 2};	// RAMP01, RAMP02, RAMP04, RAMP03
				constexpr int HALF_TWINS[4] = {2, 3, 0, 1};	// HRAMP03, HRAMP04, HRAMP01, HRAMP02
				if (offset < 4) return {PlainSet::RAMP, FULL_TWINS[offset]};
				return {PlainSet::HALF_RAMP, HALF_TWINS[offset - 4]};
			}
			break;
		}
		default:
			if (Is_Full_Slope(further) || Is_Half_Slope(further)) {
				constexpr int STRAIGHT[4] = {7, 17, 25, 37};		// falling to the south, east, north and west
				PlainSet const plain = Is_Full_Slope(further) ? PlainSet::CLIFF : PlainSet::HALF_CLIFF;
				if (piece < SLOPE_COPIES) return {plain, piece};
				if (piece < SLOPE_SET_COUNT) return {plain, STRAIGHT[(piece - SLOPE_ENDS) / 2]};
			}
			break;
		}
		return {PlainSet::NONE, 0};
	}

	constexpr int STEP_SHAPES = 20;			// one step for each kind of ramp, in the order of RampType
	constexpr int STEP_ENDS = 20;			// then eight ends, where plain cliff goes on
	constexpr int STEP_SET_COUNT = 28;
	constexpr int STEP_DIAGONAL_ENDS = 28;	// and twelve in a corner of a cliff that runs diagonally: bands do without them
	constexpr int STEP_FULL_COUNT = 40;

	// Rock a stepped escarpment is made of besides its cliffs. A step has the corners of a ramp and lets nothing up.
	constexpr bool Is_Step_Rock(int further)
	{
		return further == FURTHER_STEPS || further == FURTHER_SHELVES;
	}

	/*
	 * A landslide is one tile. Its rows, counted away from the hill: the one behind the rim, the rim, the low rock, the foot and
	 * two that its tongue runs out over. The pieces take turns, a full one and a half one, which is shorter.
	 */
	constexpr int SLIDE_ROWS = 6;
	constexpr int SLIDE_RIM = 1;
	constexpr int SLIDE_LOW = 2;
	constexpr int SLIDE_FOOT = 3;

	constexpr bool Is_Landslide(int further)
	{
		return further == FURTHER_LANDSLIDES || further == FURTHER_EAST_LANDSLIDES;
	}

	constexpr int Slide_Levels(int piece)
	{
		return piece % 2 == 0 ? 4 : LEVELS;
	}

	// Its cells along the cliff.
	constexpr int Slide_Length(int piece)
	{
		return piece % 2 == 0 ? 8 : 6;
	}

	constexpr int Slide_Row(int further, int piece, int subtile)
	{
		return further == FURTHER_EAST_LANDSLIDES ? subtile % SLIDE_ROWS : subtile / Slide_Length(piece);
	}

	constexpr int Slide_Slot(int further, int piece, int along, int row)
	{
		return further == FURTHER_EAST_LANDSLIDES ? along * SLIDE_ROWS + row : row * Slide_Length(piece) + along;
	}

	// How high is the cliff this cell of a landslide lies in the place of? 0 behind the rim, before the low rock and in every other set.
	constexpr int Slide_Face_Levels(int further, int piece, int subtile)
	{
		if (!Is_Landslide(further) || piece < 0 || subtile < 0) return 0;
		int const row = Slide_Row(further, piece, subtile);
		return row == SLIDE_RIM || row == SLIDE_LOW ? Slide_Levels(piece) : 0;
	}

	// Rock that a slope is made of: a cliff that is one, the foot of one, a landslide, a step or a shelf. It never bends with the ground, and
	// nothing drives over it but the ground at the edges of a landslide.
	constexpr bool Is_Slope_Rock(int further)
	{
		return Slope_Kind_Of(further) != SlopeKind::NONE || Is_Landslide(further) || Is_Step_Rock(further);
	}

	// Ground of a farm: a field or what lies between fields. It is clear ground with a picture of its own.
	constexpr bool Is_Farm_Ground(int further)
	{
		return further >= FURTHER_PLOUGH_X && further <= FURTHER_CRANBERRIES;
	}

	// Ground of a logged forest patch: felled floor, landing and ruts. Clear ground open to building and vehicles.
	constexpr bool Is_Logging_Ground(int further)
	{
		return further >= FURTHER_LOG_CUT && further <= FURTHER_LOG_RUT;
	}

	// Pavement marking tiles (stop bars, crosswalks, rail-crossing X) over 2-lane and 1-lane roads.
	constexpr bool Is_Crosswalk_Set(int further)
	{
		return further == FURTHER_WIDE_CROSSWALKS || further == FURTHER_NARROW_CROSSWALKS;
	}

	// Ground sets of a regional civilian airport (runway, taxiway, apron).
	constexpr bool Is_Airport_Ground(int further)
	{
		return further >= FURTHER_AIRPORT_RUNWAY && further <= FURTHER_AIRPORT_APRON;
	}

	constexpr bool Is_Airport_Apron(int further)
	{
		return further == FURTHER_AIRPORT_APRON;
	}

	constexpr bool Is_Quarantine_Pad(int further)
	{
		return further == FURTHER_QUARANTINE_PAD;
	}

	// The set with the same field when its rows run the other way, as they do on a map turned by a quarter. Every other set stands for itself.
	constexpr int Turned_Field(int further)
	{
		return further >= FURTHER_PLOUGH_X && further <= FURTHER_OLD_FIELD_Y ? FURTHER_PLOUGH_X + ((further - FURTHER_PLOUGH_X) ^ 1) : further;
	}

	// Pieces that stand in open water, which shows round and below them. To the rules they are the road or the rock their tiles say.
	constexpr bool Stands_In_Water(int further)
	{
		return further == FURTHER_WHARVES || further == FURTHER_FLOATS || further == FURTHER_BREAKWATERS;
	}

	// The floor of a wharf, one level over the water that runs on below it. The first piece of the set is piles without a floor.
	constexpr bool Is_Wharf_Deck(int further, int piece)
	{
		return further == FURTHER_WHARVES && piece > 0;
	}

	// A quay or the head of a wharf that stands on one: a shore whose edge is a wall in the water, not a beach.
	constexpr bool Is_Quay_Wall(int further, int piece)
	{
		return further == FURTHER_QUAYS && piece >= 0 && piece < QUAY_BEACH_HEADS;
	}

	constexpr int SMALL_BRIDGE_COUNT = 10;

	// Which road runs over a small bridge: a stone and a wooden one for each road, along x and along y.
	constexpr int Road_Over_Bridge(int piece)
	{
		if (piece < 0 || piece > 9) return -1;
		return piece == 0 || piece == 1 || piece == 6 || piece == 7 ? FURTHER_NARROW_ROADS : piece == 2 || piece == 3 ? FURTHER_WIDE_ROADS : FURTHER_FOOTPATHS;
	}

	// The small bridge for a road of one of these sets. A road of two lanes has none of wood.
	constexpr int Small_Bridge(int road, bool is_along_x, bool is_wooden)
	{
		int const first = road == FURTHER_WIDE_ROADS ? 2 : road == FURTHER_NARROW_ROADS ? (is_wooden ? 6 : 0) : is_wooden ? 8 : 4;
		return is_along_x ? first : first + 1;
	}

	// Does the creek pass under this cell of a small bridge? It crosses the middle one of the three along the road.
	constexpr bool Is_Over_Creek(int piece, int subtile)
	{
		return piece % 2 == 0 ? subtile % 3 == 1 : subtile / (piece == 3 ? 2 : 1) == 1;
	}

	// A curved ramp (set 128, rmgramps.h): banks are rock cliffs, lane is track/road and closed to building.
	constexpr bool Is_Curved_Ramp(int further)
	{
		return further == FURTHER_CURVED_RAMPS;
	}

	// Dedicated single-track elevated rail / Tokyo rail tunnel entrance sets (sets 215..222, tiles 6740..6819).
	constexpr bool Is_ElevRail_Tunnel(int further)
	{
		return(further >= FURTHER_ERAIL_TUNA_MAX && further <= FURTHER_TOKYO_RAIL_TUN_HALF);
	}

	// Ground of these sets carries no structure, whatever its land type allows.
	constexpr bool Is_Closed_To_Building(int further)
	{
		return further == FURTHER_CREEKS || further == FURTHER_SEA_WALLS || further == FURTHER_RETAINING_WALLS || further == FURTHER_SMALL_BRIDGES || further == FURTHER_SEA_PATHS
			|| Is_Landslide(further) || Is_Curved_Ramp(further) || further == FURTHER_BREAKABLE_SLOPES || further == FURTHER_QUAYS || Stands_In_Water(further) || further == FURTHER_LIT_ROAD_TUNNELS || further == FURTHER_ROCK_ROAD_TUNNELS || further == FURTHER_STONE_RAIL_TUNNELS || further == FURTHER_LIT_RAIL_TUNNELS
			|| further == FURTHER_SUSPENSION_BRIDGES || Is_ElevRail_Tunnel(further);
	}

	constexpr int PATH_PIECES = 59;			// pieces in each walk-path set (sets 200 to 204)

	enum class PathGround : unsigned char { NONE, CLEAR, ROUGH, GREEN, SAND };

	// A walk path of the Pacific Northwest (sets 200 to 204): paint on ground, never a road and open to building.
	constexpr bool Is_Walk_Path(int further)
	{
		return further >= FURTHER_PATH_CLEAR && further <= FURTHER_PATH_RIM;
	}

	// Which ground family a walk-path set belongs to; 204 (patch rims) draws as clear ground while keeping patch land.
	constexpr PathGround Path_Ground(int further)
	{
		switch (further) {
		case FURTHER_PATH_CLEAR:
		case FURTHER_PATH_RIM:
			return PathGround::CLEAR;
		case FURTHER_PATH_ROUGH:
			return PathGround::ROUGH;
		case FURTHER_PATH_GREEN:
			return PathGround::GREEN;
		case FURTHER_PATH_SAND:
			return PathGround::SAND;
		default:
			return PathGround::NONE;
		}
	}

	enum class Role { NONE, CLIFF, RAMP };

	// Which of the two sets a tile number belongs to by the fixed numbering, loaded or not.
	constexpr Role Role_Of_Tile(int tile)
	{
		if (tile >= CLIFF_FIRST_TILE && tile < CLIFF_FIRST_TILE + CLIFF_TILES) return Role::CLIFF;
		if (tile >= RAMP_FIRST_TILE && tile < FIXED_END) return Role::RAMP;
		return Role::NONE;
	}

	/*
	 * Which of the two sets a map tile belongs to when this theatre holds no piece for it, NONE when it does or
	 * when the tile is not of the fixed numbers. cliff_first and ramp_first: the tile each role was read at (any
	 * other number than the fixed one counts as not loaded for maps); the counts: how many pieces each holds.
	 */
	constexpr Role Lost_Role(int tile, int cliff_first, int cliff_count, int ramp_first, int ramp_count)
	{
		Role const role = Role_Of_Tile(tile);
		if (role == Role::CLIFF && (cliff_first != CLIFF_FIRST_TILE || tile >= cliff_first + cliff_count)) return role;
		if (role == Role::RAMP && (ramp_first != RAMP_FIRST_TILE || tile >= ramp_first + ramp_count)) return role;
		return Role::NONE;
	}

	// How many pieces of a set count as loaded: what its section declares, never past the room kept for it.
	constexpr int Loaded_Count(int tiles_in_set, int room)
	{
		return tiles_in_set < 0 ? 0 : tiles_in_set > room ? room : tiles_in_set;
	}

	enum class Fit {
		OK,
		NO_SECTION,		// the role names a set the theatre file has no section for
		SET_TAKEN,		// the theatre already holds a set with that number or a later one
		TILE_TAKEN,		// the theatre's tiles already run past the fixed first tile
		TOO_MANY,		// the section holds more tiles than the fixed numbering keeps for it
		NO_TILES		// the section holds no tiles
	};

	struct Placement
	{
		Fit Result;
		int EmptySets;		// sets to add before the wanted one
		int EmptyTiles;		// tiles without an image to add before the fixed first tile
	};

	// Where a fixed set goes when the theatre so far holds next_set sets and next_tile tiles.
	constexpr Placement Place(int next_set, int next_tile, int wanted_set, int first_tile, int tiles_in_set, int room)
	{
		if (tiles_in_set < 0) return {Fit::NO_SECTION, 0, 0};
		if (wanted_set < next_set) return {Fit::SET_TAKEN, 0, 0};
		if (first_tile < next_tile) return {Fit::TILE_TAKEN, 0, 0};
		if (tiles_in_set > room) return {Fit::TOO_MANY, 0, 0};
		return {Fit::OK, wanted_set - next_set, first_tile - next_tile};
	}

	constexpr Placement Place_Further(int next_set, int next_tile, FurtherSet const & further, int tiles_in_set)
	{
		if (tiles_in_set < 1) return {Fit::NO_TILES, 0, 0};
		return Place(next_set, next_tile, further.Set, further.FirstTile, tiles_in_set, further.Room);
	}

	constexpr char const * Fit_Text(Fit fit)
	{
		switch (fit) {
		case Fit::OK: return "read";
		case Fit::NO_SECTION: return "the theatre file has no section for that set";
		case Fit::SET_TAKEN: return "the theatre already holds a set with that number or a later one";
		case Fit::TILE_TAKEN: return "the theatre's tiles already run past the set's fixed first tile";
		case Fit::TOO_MANY: return "the section holds more tiles than the fixed numbering keeps for the set";
		case Fit::NO_TILES: return "the section holds no tiles";
		}
		return "";
	}

	/*
	 * The row of cells behind a half cliff ([General] CliffBackImpassability=2 closes it, as at a full cliff).
	 * A full cliff closes every low cell that has one of six neighbours four levels above it, whatever tile that
	 * neighbour holds. The half rule looks at five of them and counts only rock cells of the two half sets, so
	 * ground beside a plain two-level step stays as it is on every existing map. The sixth neighbour, two cells
	 * down the screen at (+2,+2), is left out: ground four levels up there is drawn over the cell and hides it,
	 * ground two levels up is drawn one cell short of it. A slope cell is never closed: the lane of a half ramp
	 * piece runs beside the rock end of the cliff line.
	 */
	constexpr int BACK_NEIGHBOURS = 5;
	constexpr int BACK_DX[BACK_NEIGHBOURS] = { 0, -1, 1, -1, 1 };
	constexpr int BACK_DY[BACK_NEIGHBOURS] = { -1, 0, 1, 1, -1 };

	struct BackNeighbour
	{
		int Height;
		bool HalfRock;		// a rock cell of the half cliff set or of its ramp set
	};

	constexpr bool Back_Row_Closed(int height, bool is_slope, BackNeighbour const * neighbours)
	{
		if (is_slope) return false;
		for (int n = 0; n < BACK_NEIGHBOURS; n++) {
			if (neighbours[n].HalfRock && neighbours[n].Height >= height + LEVELS) return true;
		}
		return false;
	}

	/*
	 * Sight from the foot ([General] HalfCliffSight, percent). Ground two or three levels above a looker is in
	 * its sight by the stock rule and ground four levels above is not: a full cliff hides everything from its top
	 * edge to the end of the sight range. A half cliff hides only part of that. This is the share of it that
	 * stays in sight, counted from the edge outward. Whole numbers only; what is hidden rounds down.
	 */
	constexpr int SIGHT_PERCENT_DEFAULT = 50;

	// The farthest cell in sight on top, for a looker whose line meets the top edge at edge_distance.
	constexpr int Sight_Reach(int sight_range, int edge_distance, int percent)
	{
		int const behind = sight_range - edge_distance + 1;		// what a full cliff would hide
		if (percent >= 100 || behind <= 0) return sight_range;
		if (percent <= 0) return edge_distance - 1;
		return sight_range - behind * (100 - percent) / 100;
	}

	/*
	 * Walks the line of sight from the looker to a cell on top and finds the top edge: the first cell that is_high
	 * says is on top, at or after the first half cliff rock (is_face). The line passes between two rock cells that
	 * touch at their corners no more than through one. False when no half cliff rock is on the line.
	 */
	template <typename Face, typename High>
	constexpr bool Find_Edge(int fromx, int fromy, int tox, int toy, Face const & is_face, High const & is_high, int & edgex, int & edgey)
	{
		int x = fromx;
		int y = fromy;
		int const dx = tox > x ? tox - x : x - tox;
		int const dy = toy > y ? y - toy : toy - y;
		int const sx = x < tox ? 1 : -1;
		int const sy = y < toy ? 1 : -1;
		int error = dx + dy;
		bool crossed = false;

		while (x != tox || y != toy) {
			int const e2 = error * 2;
			int const lastx = x;
			int const lasty = y;
			if (e2 >= dy) {
				error += dy;
				x += sx;
			}
			if (e2 <= dx) {
				error += dx;
				y += sy;
			}
			crossed = crossed || is_face(x, y) || (x != lastx && y != lasty && is_face(x, lasty) && is_face(lastx, y));
			if (crossed && is_high(x, y)) {
				edgex = x;
				edgey = y;
				return true;
			}
		}
		return false;
	}

	// Is the ground of a cell high enough above the looker for the rule, and still within the stock rule's sight?
	constexpr bool Sight_Is_Above(int looker_height, int cell_height)
	{
		return cell_height >= looker_height + LEVELS && cell_height <= looker_height + 3;
	}

	// How many cells up the screen ground at this height is drawn from its own place: one for each two levels.
	// The shroud lies on the ground plane, so the place that shows a cell is that many cells before it.
	constexpr int Rows_Up_Screen(int height)
	{
		return height > 0 ? height / 2 : 0;
	}

	// Is a cell on top kept from the looker? Distances in cells; edge_distance as found by Find_Edge.
	constexpr bool Sight_Withheld(int looker_height, int cell_height, int edge_distance, int distance, int sight_range, int percent)
	{
		return percent < 100 && Sight_Is_Above(looker_height, cell_height) && distance > Sight_Reach(sight_range, edge_distance, percent);
	}

	/*
	 * The theatre digest of the multiplayer match check (IsometricTileTypeClass::Theater_Digest): the control
	 * file, where the two sets landed and the bytes of their tile files. A half cliff is a wall through the Rock
	 * land type its tile files carry, so two machines whose files differ must not start a game together.
	 */
	constexpr unsigned int DIGEST_SEED = 2166136261u;
	constexpr unsigned int DIGEST_NO_FILE = 0xFFFFFFFFu;	// folded in place of a tile file that is not there

	constexpr unsigned int Fold_Bytes(unsigned int value, unsigned char const * bytes, std::size_t count)
	{
		for (std::size_t n = 0; n < count; n++) {
			value ^= bytes[n];
			value *= 16777619u;
		}
		return value;
	}

	constexpr unsigned int Fold_Number(unsigned int value, unsigned int number)
	{
		for (int shift = 0; shift < 32; shift += 8) {
			value ^= (number >> shift) & 0xFFu;
			value *= 16777619u;
		}
		return value;
	}

	// One tile file: its length, then its bytes.
	constexpr unsigned int Fold_File(unsigned int value, unsigned char const * bytes, std::size_t count)
	{
		return Fold_Bytes(Fold_Number(value, static_cast<unsigned int>(count)), bytes, count);
	}
}
