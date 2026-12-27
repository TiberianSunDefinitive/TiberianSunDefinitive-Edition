/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Finds the pieces of the creeks on the map in use, and keeps for each of their cells which way its water runs.

#include "always.h"

#include "creekway.h"

#include "_map.h"
#include "cell.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"

#include <algorithm>
#include <tuple>
#include <vector>


namespace {

// By the number of the cell, for the picture only.
std::vector<unsigned char> IsAgainst;

int const FIRST_TILE = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CREEKS].FirstTile;


// The creek piece a cell belongs to and where that lies, NO_PIECE for none.
RMGCreek::Part Part_At(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	int const bridge = (int)ground.ITType - HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SMALL_BRIDGES].FirstTile;
	if (IsometricTileTypeClass::Further_Set(ground.ITType) == HalfCliff::FURTHER_SMALL_BRIDGES && HalfCliff::Is_Over_Creek(bridge, ground.SubTile)) {
		return(RMGCreek::Part{bridge % 2 == 0 ? 1 : 0, cell.X, cell.Y});		// The run below, across the road.
	}
	int const piece = ground.Is_Tile_Creek() ? (int)ground.ITType - FIRST_TILE : RMGCreek::NO_PIECE;
	if (piece < 0 || piece >= RMGCreek::PIECE_COUNT) {
		return(RMGCreek::Part());
	}
	int const width = RMGCreek::PIECES[piece].Width;
	return(RMGCreek::Part{piece, cell.X - ground.SubTile % width, cell.Y - ground.SubTile / width});
}


bool Is_In_Tiles(Cell const & cell, IsometricTileType first, int count)
{
	return(first != ISOTILE_INVALID && Map.In_Radar(cell) && Map[cell].ITType >= first && Map[cell].ITType < first + count);
}


// Looks beside an end of a creek: for a bog, or for a cliff or a mountain that rises there.
CreekWay::Place Place_Of(Cell const & cell)
{
	int const REACH = 4;		// Within so many cells a rock rises
	int const LEVELS = 3;		// by so much.

	CreekWay::Place place = CreekWay::Place::GROUND;
	for (int side = 0; side < RMGCreek::SIDES; side++) {
		RMGCreek::Offset const step = RMGCreek::Step((RMGCreek::Side)side);
		Cell const next = cell + Cell(step.X, step.Y);
		if (Is_In_Tiles(next, IsometricTileTypeClass::SwampPatchSet, IsometricTileTypeClass::SwampPatchCount)) {
			return(CreekWay::Place::BOG);
		}
		if (!Map.In_Radar(next) || (!Map[next].Is_Tile_Cliff() && !Is_In_Tiles(next, IsometricTileTypeClass::MountainSet, IsometricTileTypeClass::MountainCount))) {
			continue;
		}
		for (int cells = 1; cells <= REACH; cells++) {
			Cell const rock = cell + Cell(step.X * cells, step.Y * cells);
			if (Map.In_Radar(rock) && Map[rock].Height >= Map[cell].Height + LEVELS) {
				place = CreekWay::Place::ROCK;
			}
		}
	}
	return(place);
}

}


void CreekWay::Look_At_Map(void)
{
	IsAgainst.clear();
	if (IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_CREEKS] == 0) {
		return;
	}

	std::vector<std::tuple<int, int, int>> found;		// y, x and piece
	std::vector<Cell> cells;
	int const bound = std::min(MAP_CELL_W, Map.PlayRect.Width + Map.PlayRect.Height + 2);
	for (int y = 0; y < bound; y++) {
		for (int x = 0; x < bound; x++) {
			RMGCreek::Part const part = Map.In_Radar(Cell(x, y)) ? Part_At(Cell(x, y)) : RMGCreek::Part();
			if (part.Piece != RMGCreek::NO_PIECE) {
				found.push_back({part.Y, part.X, part.Piece});
				cells.push_back(Cell(x, y));
			}
		}
	}
	std::vector<std::tuple<int, int, int>> const by_cell = found;
	std::sort(found.begin(), found.end());
	found.erase(std::unique(found.begin(), found.end()), found.end());

	if (found.empty()) {
		return;
	}

	std::vector<Stretch> pieces;
	for (auto const & [y, x, piece] : found) {
		pieces.push_back({{piece, x, y}, RMGCreek::Is_Kind(piece, RMGCreek::Kind::END) ? Place_Of(Cell(x, y)) : Place::GROUND});
	}
	Net const net(pieces);
	IsAgainst.assign(MAP_CELL_TOTAL, 0);
	for (size_t n = 0; n < cells.size(); n++) {
		int const piece = (int)(std::lower_bound(found.begin(), found.end(), by_cell[n]) - found.begin());
		IsAgainst[cells[n].Y * MAP_CELL_W + cells[n].X] = net.Is_Against(piece) ? 1 : 0;
	}
}


bool CreekWay::Against(Cell const & cell)
{
	return(!IsAgainst.empty() && (unsigned)cell.X < (unsigned)MAP_CELL_W && (unsigned)cell.Y < (unsigned)MAP_CELL_H && IsAgainst[cell.Y * MAP_CELL_W + cell.X] != 0);
}
