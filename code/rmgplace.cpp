/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "rmgplace.h"

#include "_map.h"
#include "globals.h"
#include "inline.h"
#include "isotype.h"
#include "mapgen.h"
#include "overlay.hh"
#include "overtype.h"
#include "scenario.h"

#include <algorithm>
#include <climits>


namespace {

int const WAY_MARGIN = 5;		// Ground looked at round something that may close a way.

}


namespace RMGPlace
{

int Index(Cell const & cell)
{
	return(cell.Y * MapCellStride + cell.X);
}


RMGSymmetry::Mode Symmetry(void)
{
	return(RMGSymmetry::Clamp_Mode(RandomMapGen.SeedData.Symmetry));
}


int Symmetry_Sum(void)
{
	return(RMGSymmetry::Center_Sum(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight, Map.LocalRect.X, Map.LocalRect.Y));
}


bool Is_Own_Half(Cell const & cell)
{
	return(RMGSymmetry::Is_Canonical_Cell({cell.X, cell.Y}, Symmetry_Sum(), Symmetry()));
}


Places Find_Places(Cell const & at, int width, int height)
{
	Places places;
	RMGSymmetry::Mode const mode = Symmetry();
	for (int copy = 0; copy < RMGSymmetry::Copy_Count(mode); copy++) {
		RMGSymmetry::Point const point = RMGSymmetry::Transform_Footprint({at.X, at.Y}, width, height, Symmetry_Sum(), mode, copy);
		Cell const cell(point.X, point.Y);
		if (std::find(places.At, places.At + places.Count, cell) == places.At + places.Count) {
			places.At[places.Count++] = cell;
		}
	}
	return(places);
}


Cell Copy_Of(Cell const & at, int width, int height, int copy)
{
	RMGSymmetry::Point const point = RMGSymmetry::Transform_Footprint({at.X, at.Y}, width, height, Symmetry_Sum(), Symmetry(), copy);
	return(Cell(point.X, point.Y));
}


bool Are_Places_Apart(Places const & places, int width, int height)
{
	for (int i = 0; i < places.Count; i++) {
		for (int k = i + 1; k < places.Count; k++) {
			if (abs(places.At[i].X - places.At[k].X) <= width && abs(places.At[i].Y - places.At[k].Y) <= height) {
				return(false);
			}
		}
	}
	return(true);
}


std::vector<Cell> Start_Cells(void)
{
	std::vector<Cell> starts;
	for (int index = 0; index < RandomMapGen.SeedData.Start_Count(); index++) {
		if (Scen->Is_Valid_Waypoint((WAYPOINT)index)) {
			starts.push_back(Scen->Get_Waypoint_Cell((WAYPOINT)index));
		}
	}
	return(starts);
}


int Nearest(Cell const & cell, std::vector<Cell> const & list)
{
	int nearest = INT_MAX;
	for (Cell const & other : list) {
		nearest = std::min(nearest, std::max(abs(cell.X - other.X), abs(cell.Y - other.Y)));
	}
	return(nearest);
}


void Set_Tile(Cell const & cell, int tile, int subtile)
{
	CellClass & ground = Map[cell];
	ground.ITType = (IsometricTileType)tile;
	ground.SubTile = subtile;
	ground.Recalc_Attributes();
}


bool Is_In_Tiles(CellClass const & ground, IsometricTileType first, int count)
{
	return(first != ISOTILE_INVALID && ground.ITType >= first && ground.ITType < first + count);
}


bool Is_Road(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	return(ground.Is_Tile_Paved_Road() || ground.Is_Tile_Paved_Road_End() || ground.Is_Tile_Paved_Road_Slope() || ground.Is_Tile_Dirt_Road()
		|| ground.Is_Tile_Narrow_Road() || ground.Is_Tile_Footpath() || ground.Is_Tile_Pavement() || ground.Is_Tile_Misc_Pavement() || ground.Is_Bridge_Here()
		|| Is_In_Tiles(ground, IsometricTileTypeClass::ClearToPaveLat, LAT_TILES));
}


bool Read_Piece(int tile, Piece & piece)
{
	if (tile < 0 || tile >= IsometricTileTypes.Count()) {
		return(false);
	}
	IsometricTileTypeClass * type = IsometricTileTypes[tile];
	if (!type->Load_Tile_Image() || type->Width <= 0 || type->Height <= 0) {
		return(false);
	}
	if (Symmetry() == RMGSymmetry::Mode::FourWay && type->Width != type->Height) {
		return(false);
	}
	piece.Tile = tile;
	piece.Width = type->Width;
	piece.Height = type->Height;
	piece.Ground.clear();
	for (int y = 0; y < piece.Height; y++) {
		for (int x = 0; x < piece.Width; x++) {
			int const subtile = type->SubTile_Index(x, y);
			piece.Ground.push_back(type->Is_Tile_Index_Valid(subtile, false) ? type->Land_Type(subtile) : LAND_NONE);
		}
	}
	return(true);
}


bool Is_Land_Closed(LandType land)
{
	return(land == LAND_WATER || land == LAND_BEACH || land == LAND_ROCK || land == LAND_WALL);
}


bool Is_Way(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	// A wall is an overlay, and most of them leave the land type of their cell as it was.
	bool const is_walled = ground.Overlay != OVERLAY_NONE && OverlayTypes[ground.Overlay]->IsWall;
	return(Map.In_Local_Radar(cell) && !Is_Land_Closed(ground.Land_Type()) && !is_walled && ground.Cell_Occupier() == NULL);
}


bool Is_Way_Left(Cell const & at, Piece const & piece, bool is_all, bool is_along_road)
{
	RMGCoast::WayWindow window(piece.Width + 2 * WAY_MARGIN, piece.Height + 2 * WAY_MARGIN);
	for (int y = -WAY_MARGIN; y < piece.Height + WAY_MARGIN; y++) {
		for (int x = -WAY_MARGIN; x < piece.Width + WAY_MARGIN; x++) {
			if (!Is_Way(at + Cell(x, y))) {
				continue;
			}
			LandType const land = (x >= 0 && y >= 0 && x < piece.Width && y < piece.Height) ? piece.At(x, y) : LAND_NONE;
			if (Is_Land_Closed(land) || (is_all && land != LAND_NONE)) {
				window.Set_Closing(x + WAY_MARGIN, y + WAY_MARGIN);
			} else if (is_along_road && Map[at + Cell(x, y)].Land_Type() == LAND_ROAD) {
				window.Set_Road(x + WAY_MARGIN, y + WAY_MARGIN);
			} else {
				window.Set_Open(x + WAY_MARGIN, y + WAY_MARGIN);
			}
		}
	}
	return(window.Is_Way_Left());
}


Piece Single_Rock(void)
{
	Piece piece;
	piece.Width = 1;
	piece.Height = 1;
	piece.Ground.assign(1, LAND_ROCK);
	return(piece);
}

}
