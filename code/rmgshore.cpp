/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "rmgshore.h"

#include "_map.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "inline.h"
#include "isotype.h"
#include "mapgen.h"
#include "rmgshorefit.h"
#include "rmgshoremend.h"

#include <vector>


RMGShoreFit::Spot RMG_Shore_Spot(Cell const & cell)
{
	using namespace RMGShoreFit;

	if (!My_In_Radar(cell)) {
		return {OTHER, 0};
	}
	CellClass const & ground = Map[cell];
	if (ground.Is_Tile_Clear()) {
		return {OPEN_LAND, 0};
	}
	if (ground.Is_Tile_Water()) {
		return {OPEN_WATER, 0};
	}
	int const first[] = {IsometricTileTypeClass::ShorePieces, IsometricTileTypeClass::DryShoreSet};
	int const tile = IsometricTileTypeClass::Plain_Twin(ground.ITType);
	for (int set : first) {
		if (set != ISOTILE_INVALID && tile >= set && tile < set + PIECES) {
			Spot const spot = {(signed char)(tile - set), (signed char)ground.SubTile};
			return(Is_Judged(spot) ? spot : Spot());
		}
	}
	return {OTHER, 0};
}


std::vector<RMGShoreFit::Cut> RMG_Shore_Cuts(void)
{
	return(RMGShoreFit::Cuts_In(0, 0, MapCellStride - 1, MapCellStride - 1, [](int x, int y) { return(RMG_Shore_Spot(Cell(x, y))); }));
}


// May the piece on this cell be changed? Every shore lies level with its water, so a cell beside another level is left alone,
// and so is one between two waters.
static bool May_Mend(Cell const & cell)
{
	if (RMG_Shore_Spot(cell).Piece == RMGShoreFit::OTHER) {
		return(false);
	}
	int const region = MapRegionClass::CellData::Get_Region(cell);
	for (int side = 0; side < RMGShoreFit::SIDES; side++) {
		Cell const beside = cell + Cell(RMGShoreFit::STEP_X[side], RMGShoreFit::STEP_Y[side]);
		if (!My_In_Radar(beside) || Map[beside].Height != Map[cell].Height) {
			return(false);
		}
		int const other = MapRegionClass::CellData::Get_Region(beside);
		if (region > 0 && other > 0 && other != region) {
			return(false);
		}
	}
	return(true);
}


static void Lay_Shore(Cell const & cell, RMGShoreFit::Spot const & spot)
{
	CellClass & ground = Map[cell];
	bool const was_land = ground.Is_Tile_Clear();
	if (spot.Piece == RMGShoreFit::OPEN_LAND) {
		ground.ITType = ISOTILE_NONE;
	} else if (spot.Piece == RMGShoreFit::OPEN_WATER) {
		ground.ITType = IsometricTileType(IsometricTileTypeClass::WaterSet);
	} else {
		ground.ITType = IsometricTileType(IsometricTileTypeClass::ShorePieces + spot.Piece);
	}
	ground.SubTile = spot.Cell;

	// New shore belongs to the water beside it.
	MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cell);
	for (int side = 0; was_land && side < RMGShoreFit::SIDES; side++) {
		Cell const beside = cell + Cell(RMGShoreFit::STEP_X[side], RMGShoreFit::STEP_Y[side]);
		if (!Map[beside].Is_Tile_With_Water()) {
			continue;
		}
		MapRegionClass::CellData const & other = MapRegionClass::Get_Cell_Data(beside);
		if (data.RegionID == 0) {
			data.RegionID = other.RegionID;
		}
		if (data.WaterBody == WATER_BODY_NONE) {
			data.WaterBody = other.WaterBody;
		}
		data.IsDryRiver = data.IsDryRiver || other.IsDryRiver;
	}
}


void RMG_Mend_Shores(void)
{
	if (IsometricTileTypeClass::ShorePieces == ISOTILE_INVALID || IsometricTileTypeClass::WaterSet == ISOTILE_INVALID) {
		return;
	}
	int const before = (int)RMG_Shore_Cuts().size();
	int left = 0;
	int changed = 0;
	if (before > 0) {
		left = RMGShoreFit::Mend(0, 0, MapCellStride - 1, MapCellStride - 1,
			[](int x, int y) { return(RMG_Shore_Spot(Cell(x, y))); },
			[&changed](int x, int y, RMGShoreFit::Spot const & spot) {
				Lay_Shore(Cell(x, y), spot);
				changed++;
			},
			[](int x, int y) { return(May_Mend(Cell(x, y))); });
	}
	DebugString("[SHORE] %d straight cuts, %d left, %d cells laid anew\n", before, left, changed);
}
