/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's land beyond the edge of the playable area (a map with EdgeScenery, edgescenery.h): keeps
// everything players need out of it, and grows its woods by the rules of rmgedge.h. Its mountains are in rmgmountain.cpp.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "inline.h"
#include "isotype.h"
#include "rmgedge.h"
#include "rmgundergrowth.h"
#include "terrain.h"
#include "terrtype.h"

#include "ramp.hh"

#include <string>
#include <vector>


namespace {

bool Is_Mountain(Cell const & cell)
{
	int const first = IsometricTileTypeClass::MountainSet;
	return(first >= 0 && Map[cell].ITType >= first && Map[cell].ITType < first + IsometricTileTypeClass::MountainCount);
}


// Do mountains right before a cell hide whatever would stand on it?
bool Is_Hidden(Cell const & cell)
{
	for (int step = 2; step <= 5; step++) {
		Cell const before = cell + Cell(step, step);
		if (!My_In_Radar(before) || !Is_Mountain(before)) {
			return(false);
		}
	}
	return(true);
}


// Level ground with nothing on it.
bool Is_Bare(CellClass const & ground)
{
	return(ground.Is_Tile_Clear() && ground.Ramp == RAMP_NONE && ground.Overlay == OVERLAY_NONE && ground.Cell_Occupier() == NULL
		&& ground.Cell_Terrain(false) == NULL && !ground.IsUnderBridge && !ground.IsBridgeDeck);
}


// The generator's trees. One the rules do not know is left out.
std::vector<TerrainTypeClass *> Find_Trees(void)
{
	std::vector<TerrainTypeClass *> trees;
	for (int tree = 1; tree <= RMGUndergrowth::TREES; tree++) {
		TerrainType const type = TerrainTypeClass::From_Name(((tree < 10 ? "TREE0" : "TREE") + std::to_string(tree)).c_str());
		if (type != TERRAIN_NONE) {
			trees.push_back(TerrainTypes[type]);
		}
	}
	return(trees);
}

}


/*
 * The playable area in cells, as it lies on flat ground.
 */
MapBounds::CellArea RMG_Playable_Cells(void)
{
	return(MapBounds::Play_Cells(Map.PlayRect.Width, Map.LocalRect.X, Map.LocalRect.Y, Map.LocalRect.Width, Map.LocalRect.Height));
}


/*
 * Does the cell belong to the land beyond the edge of the playable area? No map without EdgeScenery has any: its last
 * rows and columns are for the generator as good as the others.
 */
bool RMG_Is_Beyond_Edge(Cell const & cell)
{
	return(Map.IsEdgeScenery && My_In_Radar(cell) && !Map.In_Local_Radar(cell));
}


/*
 * The part of the map, like its LocalSize, that lakes and springs are drawn in: all of it, or the playable area where the
 * land goes on beyond that.
 */
Rect RMG_Seed_Area(void)
{
	return(Map.IsEdgeScenery ? Map.LocalRect : Rect(0, 0, Map.PlayRect.Width, Map.PlayRect.Height));
}


/*
 * How many pixels a plant may rise above its cell: below the playable area none may cover any of that.
 */
int RMG_Plant_Room(Cell const & cell)
{
	return(RMG_Is_Beyond_Edge(cell) ? RMGEdge::Highest(RMGEdge::Past_Of(RMG_Playable_Cells(), cell.X, cell.Y, Map[cell].Height)) : RMGEdge::ANY_RISE);
}


/*
 * Keeps the land beyond the edge from everything the generator builds, strews or grows for the players. Has to run before
 * the starts are drawn, and again whenever the marks of the cells are wiped.
 */
void RMG_Guard_Edge(void)
{
	if (!Map.IsEdgeScenery) {
		return;
	}
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (RMG_Is_Beyond_Edge(cptr->CellID)) {
			MapRegionClass::CellData::Set_Inviolate(cptr->CellID);
		}
	}
}


/*
 * Dresses the land beyond the edge as far as it can be seen: rocks, then woods on their own floor with glades between
 * them. The undergrowth, which comes last of all, finds its ground free after that. Draws from a random stream of its own.
 */
void RMG_Dress_Edge(unsigned terrain_seed)
{
	int const MOSS_FROM = 15;

	if (!Map.IsEdgeScenery) {
		return;
	}
	RMG_Set_Edge_Rocks();

	Random2Class stream(terrain_seed ^ 0x574F4F44u);
	unsigned const wood_salt = (unsigned)stream(0, 0x7FFFFFFE);
	unsigned const moss_salt = (unsigned)stream(0, 0x7FFFFFFE);
	std::vector<TerrainTypeClass *> const trees = Find_Trees();
	MapBounds::CellArea const area = RMG_Playable_Cells();
	int const top_reach = MapBounds::Scenery_Reach_For_Margin(MapBounds::SIDE_TOP, Map.LocalRect.Y * MapBounds::TILE_H);
	std::vector<Cell> floor;
	int bare = 0;
	int planted = 0;
	int hidden = 0;
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!RMG_Is_Beyond_Edge(cell) || !Is_Bare(*cptr)) {
			continue;
		}
		RMGEdge::Past const past = RMGEdge::Past_Of(area, cell.X, cell.Y, cptr->Height);
		if (!RMGEdge::Is_Seen(past, RMGEdge::TREE_RISE, top_reach)) {
			continue;
		}
		if (Is_Hidden(cell)) {
			hidden++;
			continue;
		}
		bare++;
		MapRegionClass::CellData::Clear_Inviolate(cell);

		int const noise = RMGUndergrowth::Slow_Noise(cell.X, cell.Y, wood_salt);
		bool const is_moss = noise < RMGEdge::WOOD_FROM && RMGUndergrowth::Slow_Noise(cell.X, cell.Y, moss_salt) >= MOSS_FROM;
		bool const has_floor = is_moss || (noise >= RMGEdge::WOOD_FROM && RMGEdge::Has_Floor(past, RMGUndergrowth::Slow_Noise(3 * cell.X, 3 * cell.Y, moss_salt)));
		IsometricTileType const tile = is_moss ? IsometricTileTypeClass::GreenTile : IsometricTileTypeClass::RoughTile;
		if (has_floor && tile != ISOTILE_INVALID) {
			cptr->ITType = tile;
			cptr->SubTile = 0;
			floor.push_back(cell);
		}
		if (!trees.empty() && !RMG_Peak_Suppresses_Tree(cell, past.Above) && stream(0, 99) < RMGEdge::Tree_Chance(past, noise)) {
			new TerrainClass(trees[stream(0, (int)trees.size() - 1)], cell);
			planted++;
		}
	}
	for (Cell const & cell : floor) {
		for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell const beside = Adjacent_Cell(cell, (FacingType)dir);
			if (My_In_Radar(beside)) {
				Map[beside].Fixup_LAT();
			}
		}
		Map[cell].Fixup_LAT();
	}
	DebugString("[EDGE] generated map: %d bare cells beyond the edge, floor=%d trees=%d, %d more cells lie hidden\n", bare, (int)floor.size(), planted, hidden);
}
