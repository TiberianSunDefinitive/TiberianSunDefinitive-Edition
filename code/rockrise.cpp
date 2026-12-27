/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The heights of the rock of mountains and rock slopes: reads them from the theater's control file and gives them cell by cell.

#include "always.h"

#include "rockrise.h"

#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "halfcliff.h"
#include "isotype.h"

#include <string>
#include <vector>


namespace {

struct Block
{
	std::string Text;						// the line of the control file, until the tile's size is known
	std::vector<std::int8_t> Levels;		// by slot; none: the cells' own heights
	bool IsRead = false;
};

std::vector<Block> Blocks;					// by place in the mountain set, from 0
std::vector<Block> Slopes[HalfCliff::FURTHER_COUNT];	// of the sets of slopes and landslides, by tile from the first one
bool AnySlopes = false;


/*
 * The levels of a block. Its line is measured against the tile when a cell of it first asks: a tile loads its picture late.
 */
std::vector<std::int8_t> const & Block_Levels(Block & block, char const * section, int number, IsometricTileTypeClass const & tile)
{
	if (!block.IsRead && tile.Get_Image_Data() != nullptr) {
		block.IsRead = true;
		Point2D const size = IsoTile_Dimensions(&tile);
		if (!RockRise::Parse(block.Text, size.X * size.Y, block.Levels) && !block.Text.empty()) {
			DebugString("[MOUNTAIN] ERROR [%s] %d holds %d heights, the block has %d slots; its cells keep their own height\n",
				section, number, (int)block.Text.size(), size.X * size.Y);
		}
		block.Text.clear();
	}
	return(block.Levels);
}


// The record of a cell in its tile, NULL when it has none.
IsoTileRecord const * Record_Of(CellClass const & cell)
{
	IsoTileSet const * const image = static_cast<IsoTileSet const *>(IsometricTileTypes[cell.ITType]->Get_Image_Data());
	return(image != nullptr ? image->Fetch_Record_Pointer(static_cast<int>(cell.SubTile)) : nullptr);
}


bool Has_Heights(int set)
{
	return(HalfCliff::Slope_Kind_Of(set) != HalfCliff::SlopeKind::NONE
		|| HalfCliff::Is_Landslide(set)
		|| HalfCliff::Is_Curved_Ramp(set)
		|| set == HalfCliff::FURTHER_BREAKABLE_SLOPES
		|| set == HalfCliff::FURTHER_SLOPE_FLANKS);
}


bool Is_Slope(int tile)
{
	int const set = IsometricTileTypeClass::Further_Set((IsometricTileType)tile);
	return(set >= 0 && !Slopes[set].empty());
}


int Slope_Level_Of(CellClass const & cell)
{
	int const tile = (int)cell.ITType;
	int const set = IsometricTileTypeClass::Further_Set(cell.ITType);
	std::vector<std::int8_t> const & levels = Block_Levels(Slopes[set][static_cast<std::size_t>(tile - HalfCliff::FURTHER_SETS[set].FirstTile)], "SlopeHeights", tile, *IsometricTileTypes[cell.ITType]);
	IsoTileRecord const * const record = Record_Of(cell);
	if (record == nullptr) {
		return(RockRise::NONE);
	}
	if (levels.empty()) {
		if (HalfCliff::Is_Curved_Ramp(set)) {
			return(RockRise::NONE);
		}
		int const piece = tile - HalfCliff::FURTHER_SETS[set].FirstTile;
		int const drop = HalfCliff::Is_Full_Slope(set) ? 4
			: HalfCliff::Is_Half_Slope(set) ? HalfCliff::LEVELS
			: set == HalfCliff::FURTHER_BREAKABLE_SLOPES ? (HalfCliff::Is_Breakable_Full(piece) ? 4 : HalfCliff::LEVELS)
			: set == HalfCliff::FURTHER_SLOPE_FLANKS ? (HalfCliff::Is_Flank_Full(piece) ? 4 : HalfCliff::LEVELS)
			: IsometricTileTypeClass::Slide_Levels(cell.ITType, cell.SubTile);
		return(RockRise::Slope_Level(cell.Height, record->Height, RockRise::Slope_Default(record->Height, drop)));
	}
	return(cell.SubTile < levels.size() ? RockRise::Slope_Level(cell.Height, record->Height, levels[cell.SubTile]) : RockRise::NONE);
}

}


/*
 * Reads how high the rock of the mountains and of the slopes stands out of a theater's control file. A block without a line
 * keeps the heights of its cells, a slope without one gets those of an even slope. Call it when all sets are loaded.
 */
void RockRise_Read(CCINIClass const & ini, char const * theater)
{
	Blocks.clear();
	AnySlopes = false;
	int own = 0;
	for (int set = 0; set < HalfCliff::FURTHER_COUNT; set++) {
		Slopes[set].clear();
		if (!Has_Heights(set)) continue;
		Slopes[set].resize(static_cast<std::size_t>(IsometricTileTypeClass::FurtherSetCounts[set]));
		for (std::size_t piece = 0; piece < Slopes[set].size(); piece++) {
			std::string & text = Slopes[set][piece].Text;
			text = ini.Get_String("SlopeHeights", std::to_string(HalfCliff::FURTHER_SETS[set].FirstTile + static_cast<int>(piece)).c_str());
			own += text.empty() ? 0 : 1;
			AnySlopes = true;
		}
	}
	if (AnySlopes) {
		DebugString("[MOUNTAIN] %s: heights of the rock for %d tiles of the slopes, an even slope for the others\n", theater, own);
	}
	int const count = IsometricTileTypeClass::MountainCount;
	if (count <= 0 || !ini.Is_Present("MountainHeights")) {
		return;
	}
	Blocks.resize(static_cast<std::size_t>(count));
	int lines = 0;
	for (int place = 1; place <= count; place++) {
		Block & block = Blocks[static_cast<std::size_t>(place) - 1];
		block.Text = ini.Get_String("MountainHeights", std::to_string(place).c_str());
		lines += block.Text.empty() ? 0 : 1;
	}
	DebugString("[MOUNTAIN] %s: heights of the rock for %d of %d tiles\n", theater, lines, count);
}


/// <summary>
/// Does the loaded theater say how high its mountains or its slopes stand?
/// </summary>
bool RockRise_Any(void)
{
	return(!Blocks.empty() || AnySlopes);
}


/// <summary>
/// Does a tile belong to the mountains or slopes whose rock has heights? Safe on any thread while no theater loads.
/// </summary>
bool RockRise_Is_Block(int tile)
{
	int const place = tile - (int)IsometricTileTypeClass::MountainSet;
	return((place >= 0 && place < static_cast<int>(Blocks.size())) || Is_Slope(tile));
}


/// <summary>
/// Gets the level up to which a cell of a mountain or a slope is filled with its rock.
/// </summary>
/// <returns>The level, on a mountain at least the cell's own; RockRise::NONE for a cell that belongs to neither or has no heights.</returns>
int RockRise_Level(CellClass const & cell)
{
	if (!RockRise_Is_Block((int)cell.ITType) || (int)cell.ITType >= IsometricTileTypes.Count()) {
		return(RockRise::NONE);
	}
	if (Is_Slope((int)cell.ITType)) {
		return(Slope_Level_Of(cell));
	}
	int const place = (int)cell.ITType - (int)IsometricTileTypeClass::MountainSet;
	IsometricTileTypeClass const * const tile = IsometricTileTypes[cell.ITType];
	std::vector<std::int8_t> const & levels = Block_Levels(Blocks[static_cast<std::size_t>(place)], "MountainHeights", place + 1, *tile);
	int const slot = static_cast<int>(cell.SubTile);
	if (slot < 0 || slot >= static_cast<int>(levels.size()) || levels[static_cast<std::size_t>(slot)] < 0) {
		return(RockRise::NONE);
	}
	IsoTileRecord const * const record = Record_Of(cell);
	if (record == nullptr) {
		return(RockRise::NONE);
	}
	return(RockRise::Seen_Level(cell.Height, record->Height, levels[static_cast<std::size_t>(slot)]));
}
