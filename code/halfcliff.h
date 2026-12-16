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
		TOO_MANY		// the section holds more tiles than the fixed numbering keeps for it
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

	constexpr char const * Fit_Text(Fit fit)
	{
		switch (fit) {
		case Fit::OK: return "read";
		case Fit::NO_SECTION: return "the theatre file has no section for that set";
		case Fit::SET_TAKEN: return "the theatre already holds a set with that number or a later one";
		case Fit::TILE_TAKEN: return "the theatre's tiles already run past the set's fixed first tile";
		case Fit::TOO_MANY: return "the section holds more tiles than the fixed numbering keeps for the set";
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
