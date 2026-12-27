/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgcoast.h"
#include "rmgsymmetry.h"

#include "cell.h"

#include <vector>

// What those passes of the random map generator share that lay things on the finished ground: the places a thing has
// on a symmetric map, tiles that go down whole, and whether something would close a way.

namespace RMGPlace
{
	int Index(Cell const & cell);

	RMGSymmetry::Mode Symmetry(void);
	int Symmetry_Sum(void);

	// Is this cell the one of its copies that decides for them all?
	bool Is_Own_Half(Cell const & cell);

	// The places of a footprint: its own and, on a symmetric map, its copies.
	struct Places
	{
		Cell At[4];
		int Count = 0;
	};

	Places Find_Places(Cell const & at, int width, int height);

	// Where one copy of something of this size lies (rmgsymmetry.h).
	Cell Copy_Of(Cell const & at, int width, int height, int copy);
	bool Are_Places_Apart(Places const & places, int width, int height);

	// Where the players begin.
	std::vector<Cell> Start_Cells(void);

	// How many cells, counted along the longer side, lie between a cell and the nearest of a list.
	int Nearest(Cell const & cell, std::vector<Cell> const & list);

	void Set_Tile(Cell const & cell, int tile, int subtile);

	constexpr int LAT_TILES = 16;		// the tiles with the edges of one ground
	bool Is_In_Tiles(CellClass const & ground, IsometricTileType first, int count);

	// A road, a path, pavement or a bridge.
	bool Is_Road(Cell const & cell);

	// A tile that is laid down whole. Ground holds the land of its cells, LAND_NONE where the tile has none.
	struct Piece
	{
		int Tile = RMGCoast::NO_TILE;
		int Width = 0;
		int Height = 0;
		std::vector<LandType> Ground;

		LandType At(int x, int y) const { return(Ground[y * Width + x]); }
	};

	bool Read_Piece(int tile, Piece & piece);

	// One cell of rock, for the way check of a stone or a tree.
	Piece Single_Rock(void);

	bool Is_Land_Closed(LandType land);

	// Can a unit drive over this cell?
	bool Is_Way(Cell const & cell);

	/*
	 * May this piece be put here without closing a way? Its rock closes the cells under it, and with is_all set the
	 * whole of it counts, for ground that nobody likes to cross. With is_along_road set a road beside it is way enough.
	 */
	bool Is_Way_Left(Cell const & at, Piece const & piece, bool is_all, bool is_along_road = false);
}
