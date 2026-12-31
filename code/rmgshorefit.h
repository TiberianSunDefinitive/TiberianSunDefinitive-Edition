/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdlib>
#include <vector>

// Do two pieces of a shore belong side by side? A straight cut through the shore line is an edge between two cells that has
// water on one side and land on the other.
//
// Whole numbers only, so that every machine finds the same edges.

namespace RMGShoreFit
{
	// The sides of a cell. North is the smaller y.
	constexpr int NORTH = 0;
	constexpr int EAST = 1;
	constexpr int SOUTH = 2;
	constexpr int WEST = 3;
	constexpr int SIDES = 4;
	constexpr int STEP_X[SIDES] = {0, 1, 0, -1};
	constexpr int STEP_Y[SIDES] = {-1, 0, 1, 0};

	constexpr int WATER = 8;		// eighths of an edge
	constexpr int PIECES = 40;		// the two behind them are heads of a river and are not judged
	constexpr int CELLS = 6;		// that a piece has at most

	/*
	 * A piece of the plain shore set, cell by cell, row after row: how many eighths of its edge lie in water to the north, east,
	 * south and west. Measured on the pictures of the tiles, the same for every theater; on the sides where a shore faces west the
	 * line runs through the middle of an edge.
	 */
	struct Piece
	{
		int Width;
		int Height;
		char const * Edges[CELLS];
	};

	constexpr Piece SHORES[PIECES] = {
		{2, 2, {"0010", "0010", "3688", "2886"}},
		{2, 2, {"0000", "0050", "1588", "6885"}},
		{2, 2, {"0010", "0020", "3788", "3887"}},
		{1, 2, {"0010", "2888"}},
		{2, 3, {"0000", "0000", "1468", "0043", "6788", "6886"}},
		{2, 3, {"0000", "0000", "0340", "1884", "6888", "8888"}},
		{2, 2, {"0360", "8885", "6888", "8888"}},
		{2, 2, {"0330", "8884", "4888", "8888"}},
		{2, 2, {"0000", "8871", "0100", "7883"}},
		{2, 2, {"0000", "8871", "0100", "7884"}},
		{2, 2, {"0000", "8871", "0100", "8884"}},
		{2, 1, {"0100", "8883"}},
		{3, 2, {"0000", "0210", "8883", "0000", "1881", "8888"}},
		{3, 2, {"0000", "8601", "8877", "0000", "0500", "8886"}},
		{2, 2, {"8858", "8888", "3300", "8884"}},
		{2, 2, {"8878", "8888", "5400", "8886"}},
		{2, 2, {"8518", "8825", "0000", "0000"}},
		{2, 2, {"8848", "8828", "2000", "1000"}},
		{2, 2, {"8718", "8847", "1000", "3000"}},
		{1, 2, {"8838", "1000"}},
		{2, 3, {"8788", "8817", "7018", "0000", "1000", "0000"}},
		{2, 3, {"8648", "8856", "3400", "5814", "0000", "0000"}},
		{2, 2, {"8888", "8828", "8458", "1002"}},
		{2, 2, {"8558", "8815", "5048", "0000"}},
		{2, 2, {"4048", "0000", "4058", "0000"}},
		{2, 2, {"5038", "0000", "3058", "0000"}},
		{2, 2, {"2358", "0002", "3048", "0000"}},
		{2, 1, {"4058", "0000"}},
		{3, 2, {"3078", "0000", "0000", "8488", "0054", "0000"}},
		{3, 2, {"8568", "5005", "0000", "5048", "0000", "0000"}},
		{2, 2, {"4368", "0022", "7888", "3888"}},
		{2, 2, {"4378", "0013", "8888", "2888"}},
		{2, 2, {"0000", "0000", "0000", "1881"}},
		{2, 2, {"0000", "0000", "0000", "1881"}},
		{2, 2, {"0100", "8822", "0000", "1000"}},
		{2, 2, {"0100", "8812", "0000", "0000"}},
		{2, 2, {"5018", "0000", "0000", "0000"}},
		{2, 2, {"4018", "0000", "0000", "0000"}},
		{2, 2, {"0000", "0000", "1058", "0000"}},
		{2, 2, {"0000", "0000", "1058", "0000"}}
	};

	// What lies on a cell: open ground, open water, a cell of a shore piece, or something this has no say in.
	constexpr int OTHER = -3;
	constexpr int OPEN_WATER = -2;
	constexpr int OPEN_LAND = -1;

	struct Spot
	{
		signed char Piece = OTHER;		// counted from 0, or one of the three above
		signed char Cell = 0;			// of the piece

		bool operator==(Spot const & other) const { return(Piece == other.Piece && Cell == other.Cell); }
	};

	constexpr bool Is_Judged(Spot const & spot)
	{
		return(spot.Piece == OPEN_WATER || spot.Piece == OPEN_LAND
			|| (spot.Piece >= 0 && spot.Piece < PIECES && spot.Cell >= 0 && spot.Cell < SHORES[spot.Piece].Width * SHORES[spot.Piece].Height));
	}

	// How much of an edge of this cell lies in water, in eighths.
	constexpr int Water_At(Spot const & spot, int side)
	{
		return(spot.Piece == OPEN_WATER ? WATER : spot.Piece < 0 ? 0 : SHORES[spot.Piece].Edges[spot.Cell][side] - '0');
	}

	// How far two neighbors are apart on the edge they share, in eighths. Side: where the second lies, seen from the first.
	constexpr int Gap(Spot const & spot, Spot const & beside, int side)
	{
		if (!Is_Judged(spot) || !Is_Judged(beside)) return(0);
		int const own = Water_At(spot, side);
		int const other = Water_At(beside, side ^ 2);
		return(own > other ? own - other : other - own);
	}

	// From here on the eye takes an edge for a cut. Pieces that belong together are up to three eighths apart.
	constexpr int CUT = 4;

	struct Cut
	{
		int X;
		int Y;
		int Side;		// EAST or SOUTH
	};

	// The cuts in an area. Look(x, y) gives a Spot; it is asked one cell beyond the area to the east and south.
	template<class Look>
	std::vector<Cut> Cuts_In(int left, int top, int width, int height, Look && look)
	{
		std::vector<Cut> cuts;
		for (int y = top; y < top + height; y++) {
			for (int x = left; x < left + width; x++) {
				Spot const spot = look(x, y);
				if (spot.Piece == OTHER) continue;
				for (int side : {EAST, SOUTH}) {
					if (Gap(spot, look(x + STEP_X[side], y + STEP_Y[side]), side) >= CUT) cuts.push_back({x, y, side});
				}
			}
		}
		return(cuts);
	}
}
