/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "halfcliff.h"

// The tile sets that hold tunnel mouths: which piece of a mouth a tile is and what runs through it. Everything that has
// to know whether a tile belongs to a tunnel asks IsometricTileTypeClass::Tunnel_At, which puts the parts here together.
// A further family of tunnels is added there and nowhere else.

namespace TunnelSet
{
	enum class Bed { NONE, ROAD, RAIL };

	/*
	 * A mouth is a floor, named after the side of the hill it opens to. The mouths of the games' own maps have at two of the
	 * four sides a piece more, which closes the end of the floor. The floors come first in every set, and the sets of
	 * [General] and the further ones hold nothing else.
	 */
	constexpr int NO_PIECE = -1;
	constexpr int OPEN_WEST = 0;
	constexpr int OPEN_NORTH = 1;
	constexpr int OPEN_EAST = 2;
	constexpr int OPEN_SOUTH = 3;
	constexpr int FLOORS = 4;
	constexpr int SIDE_OF_EAST = 4;
	constexpr int SIDE_OF_SOUTH = 5;
	constexpr int PIECES = 6;

	struct Tile
	{
		Bed Is = Bed::NONE;
		int Piece = NO_PIECE;		// also NO_PIECE for a tile that is known only by the name of its file

		constexpr bool Is_Tunnel(void) const { return(Is != Bed::NONE); }
		constexpr bool Is_Floor(void) const { return(Piece >= 0 && Piece < FLOORS); }
	};

	// The facing in which a mouth is entered, as the numbers of FacingType.
	constexpr int Way_In(int floor)
	{
		constexpr int FACINGS[FLOORS] = {2, 4, 6, 0};
		return(floor >= 0 && floor < FLOORS ? FACINGS[floor] : -1);
	}

	constexpr Bed Bed_Of_Further(int further)
	{
		if (HalfCliff::Is_ElevRail_Tunnel(further)) {
			return(Bed::RAIL);
		}
		switch (further) {
		case HalfCliff::FURTHER_LIT_ROAD_TUNNELS:
		case HalfCliff::FURTHER_ROCK_ROAD_TUNNELS:
			return(Bed::ROAD);
		case HalfCliff::FURTHER_STONE_RAIL_TUNNELS:
		case HalfCliff::FURTHER_LIT_RAIL_TUNNELS:
			return(Bed::RAIL);
		default:
			return(Bed::NONE);
		}
	}

	/*
	 * The measure of a mouth of the further sets, which is as wide as the way that leads to it. It takes the place of a
	 * straight run of full cliff, cell for cell, with one cell of rock on each side of its lanes. Rows count from the rim (0)
	 * away from the hill, Along runs along the cliff. A mouth that opens to the east or the south, which the player looks
	 * into, goes one row into the hill under its roof. Of one that opens to the west or the north the hill hides everything,
	 * so the lanes go underground at the foot of its closed cliff.
	 */
	struct Shape
	{
		int Lanes = 1;

		constexpr int Wide(void) const { return(Lanes + 2); }
		constexpr bool Is_Lane(int along) const { return(along >= 1 && along <= Lanes); }

		static constexpr bool Is_Open_To_View(int floor) { return(floor == OPEN_EAST || floor == OPEN_SOUTH); }

		// The row in which the lanes go underground.
		static constexpr int Row_In(int floor) { return(Is_Open_To_View(floor) ? -1 : 1); }

		// How many cells long the lane is between the rocks, from the open ground to the cell where it goes underground.
		static constexpr int Lane_Length(int floor) { return(Is_Open_To_View(floor) ? 3 : 2); }
		static constexpr int LANE_MOST = 3;

		// How many cells before a taken lane those who wait leave free, so that whoever comes out finds a way past them.
		static constexpr int ROOM_TO_LEAVE = 4;

		// Does the piece cover this cell, and does the cell lie high, on the level of the hill?
		constexpr bool Has_Cell(int floor, int row, int along) const
		{
			if (along < 0 || along >= Wide()) return(false);
			return(row == 0 || (row == 1 && Is_Open_To_View(floor)) || (row == Row_In(floor) && Is_Lane(along)));
		}
		constexpr bool Is_High(int floor, int row, int along) const { return(row == 0 && !(Is_Open_To_View(floor) && Is_Lane(along))); }
	};

	// Do lamps burn in the mouths of a further set?
	constexpr bool Has_Lamps(int further)
	{
		return(further == HalfCliff::FURTHER_LIT_ROAD_TUNNELS
			|| further == HalfCliff::FURTHER_LIT_RAIL_TUNNELS
			|| further == HalfCliff::FURTHER_ERAIL_TUNB_MAX
			|| further == HalfCliff::FURTHER_ERAIL_TUNB_HALF
			|| further == HalfCliff::FURTHER_TOKYO_RAIL_TUN_MAX
			|| further == HalfCliff::FURTHER_TOKYO_RAIL_TUN_HALF);
	}

	constexpr int OUTSIDE = 2;		// The row of the first cells before a mouth, on every side the same.

	constexpr Shape Shape_Of_Further(int further)
	{
		return(Shape{further == HalfCliff::FURTHER_LIT_ROAD_TUNNELS ? 2 : 1});
	}

	// A tile of the further sets, counted from the first of its set.
	constexpr Tile In_Further(int further, int piece)
	{
		Bed const bed = Bed_Of_Further(further);
		return(bed == Bed::NONE || piece < 0 || piece >= FLOORS ? Tile() : Tile{bed, piece});
	}

	// A tile of a set that a key of [General] names.
	constexpr Tile In_Named(Bed bed, int first, int tile)
	{
		return(first < 0 || tile < first || tile >= first + FLOORS ? Tile() : Tile{bed, tile - first});
	}

	/*
	 * No key names the set of the stock side pieces, so these are known by their files, and with them the floors of a theater
	 * without the keys. Number counts the tile in its set.
	 */
	constexpr Tile By_File(char const * name, int number)
	{
		auto begins = [name](char const * stem) {
			for (int i = 0; stem[i] != '\0'; i++) {
				char const letter = name[i] >= 'A' && name[i] <= 'Z' ? (char)(name[i] - 'A' + 'a') : name[i];
				if (letter != stem[i]) return(false);
			}
			return(true);
		};
		if (name == nullptr || name[0] == '\0') return(Tile());
		if (begins("tunnex")) return(Tile{Bed::ROAD, number >= 0 && number < PIECES - FLOORS ? FLOORS + number : NO_PIECE});
		if (begins("tunnet") || begins("rtun") || begins("hrtun") || begins("tktund") || begins("hktund")) return(Tile{Bed::RAIL, NO_PIECE});
		if (begins("tunnel") || begins("dtunn")) return(Tile{Bed::ROAD, NO_PIECE});
		return(Tile());
	}
}
