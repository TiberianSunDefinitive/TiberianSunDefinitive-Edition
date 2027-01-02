/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's slopes: when a map is finished, parts of its cliffs and half cliffs become slopes of fallen rock,
// gravel, forest or low plants (rmgslopes.h), some with a landslide in them (rmgslides.h), and others stepped escarpments
// (rmgsteps.h). Every other thing on the map stands by then, and all of them keep off it. The forest gets its trees (rmgslopetrees.h).

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "cell.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "hdterrain.h"
#include "inline.h"
#include "isotype.h"
#include "random.h"
#include "rmgplace.h"
#include "rmgslides.h"
#include "rmgslopes.h"
#include "rmgslopetrees.h"
#include "rmgsteps.h"
#include "rmgtravel.h"
#include "rmgtunnels.h"
#include "rmgundergrowth.h"
#include "scenario.h"
#include "session.h"
#include "terrain.h"
#include "terrtype.h"
#include "theater.hh"
#include "tube.h"

#include "isotype.hh"
#include "overlay.hh"
#include "ramp.hh"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>


namespace {

using HalfCliff::SlopeKind;
using RMGSlopes::Kind_Bit;
using RMGSlopes::Stock;

int const START_ROOM = 12;			// Cells round a start that keep their cliffs.
int const STEP_START_ROOM = 20;		// And that keep their ground: a stepped escarpment lies outside a base.
int const OUTSIDE = -100;			// The height of a cell beyond the map: no line of cliff goes on there.
int const FIELD_ROCKS = 5;
int const ROUGH_TILES = 10;
int const TUNNEL_TILES = 4;
int const TUNNEL_ROOM = 3;			// Cells before a tunnel that stay as they are: units wait there for the lane.

Random2Class Stream;


struct CellSnapshot
{
	Cell At;
	IsometricTileType Tile = ISOTILE_NONE;
	unsigned char SubTile = 0;
	char Height = 0;
	unsigned char Ramp = 0;
	OverlayType Overlay = OVERLAY_NONE;
	unsigned char OverlayData = 0;
	SmudgeType Smudge = SMUDGE_NONE;
	unsigned char SmudgeData = 0;
	std::vector<TerrainType> Terrains;
};

struct SlopeRunSnapshot
{
	std::vector<CellSnapshot> Cells;
	std::vector<Cell> PlantedTrees;
	bool NeedsNeighborhoodRecalc = false;
	bool NeedsLatMend = false;
};

std::vector<SlopeRunSnapshot> SlopeRuns;


void Snapshot_Cell(SlopeRunSnapshot * run, Cell const & at)
{
	if (run == NULL || !My_In_Radar(at)) {
		return;
	}
	for (CellSnapshot const & existing : run->Cells) {
		if (existing.At == at) {
			return;
		}
	}
	CellClass const & cell = Map[at];
	CellSnapshot snap;
	snap.At = at;
	snap.Tile = cell.ITType;
	snap.SubTile = cell.SubTile;
	snap.Height = cell.Height;
	snap.Ramp = cell.Ramp;
	snap.Overlay = cell.Overlay;
	snap.OverlayData = cell.OverlayData;
	snap.Smudge = cell.Smudge;
	snap.SmudgeData = cell.SmudgeData;
	for (ObjectClass const * object = cell.Cell_Occupier(); object != NULL; object = object->Next) {
		if (object->RTTI == RTTI_TERRAIN) {
			TerrainClass const * const terrain = (TerrainClass const *)object;
			if (terrain->Class != NULL) {
				snap.Terrains.push_back(terrain->Class->HeapID);
			}
		}
	}
	run->Cells.push_back(std::move(snap));
}


void Snapshot_With_Lat_Neighbors(SlopeRunSnapshot * run, Cell const & at)
{
	if (run == NULL) {
		return;
	}
	Snapshot_Cell(run, at);
	for (int side = 0; side < RMGRoads::SIDES; side++) {
		RMGRoads::Offset const step = RMGRoads::Step(side);
		Snapshot_Cell(run, Cell(at.X + step.X, at.Y + step.Y));
	}
}


int Roll(int low, int high)
{
	return(Stream(low, high));
}


/*
 * Are all pieces of a set there, with rock on every cell they need? A cell laid with one that is not would become clear ground
 * and open a way through the cliff. The match check covers the tile files, so every machine of a game answers alike.
 */
bool Is_Loaded(int set, int count)
{
	if (IsometricTileTypeClass::FurtherSetCounts[set] < count) {
		return(false);
	}
	for (int piece = 0; piece < count; piece++) {
		int const tile = HalfCliff::FURTHER_SETS[set].FirstTile + piece;
		IsometricTileTypeClass * const type = IsometricTileTypes[tile];
		unsigned cells = piece < RMGSlopes::LONG_FEET ? 1 : 3;
		if (HalfCliff::Is_Full_Slope(set) || HalfCliff::Is_Half_Slope(set)) {
			RMGSlopes::Shape const & shape = RMGSlopes::SHAPES[HalfCliff::Plain_Piece(set, piece).Piece];
			cells = shape.High | shape.Low;
		}
		for (int sub = 0; cells >> sub != 0; sub++) {
			if ((cells >> sub & 1) != 0 && (!type->Is_Tile_Index_Valid(sub, true) || type->Land_Type(sub) != LAND_ROCK || type->Ramp_Type(sub) != RAMP_NONE)) {
				DebugString("[SLOPES] ERROR tile %d has no rock on cell %d: nothing is laid of set %d\n", tile, sub, HalfCliff::FURTHER_SETS[set].Set);
				return(false);
			}
		}
	}
	return(true);
}


/*
 * The kinds of slope the theater has all pieces of, by a bit for each.
 */
struct Kinds
{
	unsigned Full = 0;
	unsigned Half = 0;
	unsigned Feet = 0;
};


Kinds Loaded_Kinds(void)
{
	Kinds kinds;
	for (int number = 1; number < HalfCliff::SLOPE_KINDS; number++) {
		SlopeKind const kind = static_cast<SlopeKind>(number);
		HalfCliff::SlopeSets const & sets = HalfCliff::Sets_Of(kind);
		if (IsometricTileTypeClass::CliffSet != ISOTILE_INVALID && Is_Loaded(sets.Full, HalfCliff::SLOPE_SET_COUNT)) {
			kinds.Full |= Kind_Bit(kind);
		}
		if (IsometricTileTypeClass::HalfCliffSet != ISOTILE_INVALID && Is_Loaded(sets.Half, HalfCliff::SLOPE_SET_COUNT)) {
			kinds.Half |= Kind_Bit(kind);
		}
		if (Is_Loaded(sets.Feet, RMGSlopes::FOOT_COUNT)) {
			kinds.Feet |= Kind_Bit(kind);
		}
	}
	return(kinds);
}


/*
 * The landslides whose tiles are as they should be, for the forest slopes the theater has.
 */
std::vector<RMGSlopes::SlidePiece> Loaded_Slides(Kinds const & kinds)
{
	std::vector<RMGSlopes::SlidePiece> slides;
	unsigned const forest = Kind_Bit(SlopeKind::FOREST);
	for (int const set : {HalfCliff::FURTHER_LANDSLIDES, HalfCliff::FURTHER_EAST_LANDSLIDES}) {
		for (int number = 0; number < IsometricTileTypeClass::FurtherSetCounts[set]; number++) {
			RMGSlopes::SlidePiece piece;
			piece.IsEast = set == HalfCliff::FURTHER_EAST_LANDSLIDES;
			piece.Piece = number;
			if ((kinds.Feet & forest) == 0 || ((piece.Set() == Stock::FULL ? kinds.Full : kinds.Half) & forest) == 0) {
				continue;
			}
			int const tile = HalfCliff::FURTHER_SETS[set].FirstTile + number;
			IsometricTileTypeClass * const type = IsometricTileTypes[tile];
			int const width = piece.IsEast ? HalfCliff::SLIDE_ROWS : piece.Length();
			int const height = piece.IsEast ? piece.Length() : HalfCliff::SLIDE_ROWS;
			bool is_whole = type->Load_Tile_Image() && type->Width == width && type->Height == height;
			for (int sub = 0; is_whole && sub < width * height; sub++) {
				if (!type->Is_Tile_Index_Valid(sub, true)) {
					continue;
				}
				is_whole = type->Ramp_Type(sub) == RAMP_NONE;
				piece.Cells[(std::size_t)sub] = type->Land_Type(sub) == LAND_ROCK ? RMGSlopes::SlideCell::ROCK : RMGSlopes::SlideCell::OPEN;
			}
			if (is_whole && piece.Is_Whole()) {
				slides.push_back(piece);
			} else {
				DebugString("[SLOPES] ERROR tile %d is not the landslide it should be, left out\n", tile);
			}
		}
	}
	return(slides);
}


/*
 * The number of the tree in a cell, whatever Tiberium has made of it. 0 when there is none.
 */
int Tree_In(CellClass const & cell)
{
	TerrainClass const * const terrain = cell.Cell_Terrain(false);
	std::string_view const name = terrain != NULL ? std::string_view(terrain->Class->Name()) : std::string_view();
	if (name.size() < 6 || name.substr(0, 4) != "TREE") {
		return(0);
	}
	int const number = (name[4] - '0') * 10 + name[5] - '0';
	return(number > 0 && number <= RMGSlopes::TREE_NUMBERS ? number : 0);
}


/*
 * A plain piece of the cliff set or the half cliff set.
 */
void Read_Cliff(CellClass const & cell, RMGSlopes::Spot & spot)
{
	int const tile = (int)cell.ITType;
	if (RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::CliffSet, RMGSlopes::PIECES)) {
		spot.Set = Stock::FULL;
		spot.Piece = tile - (int)IsometricTileTypeClass::CliffSet;
	} else if (RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::HalfCliffSet, std::min(IsometricTileTypeClass::HalfCliffSetCount, RMGSlopes::PIECES))) {
		spot.Set = Stock::HALF;
		spot.Piece = tile - (int)IsometricTileTypeClass::HalfCliffSet;
	}
	spot.Sub = cell.SubTile;
}


/*
 * Ground a foot may take the place of.
 */
bool Is_Plain_Ground(CellClass const & cell)
{
	typedef IsometricTileTypeClass Set;
	int const tile = (int)cell.ITType;
	auto is_tile = [&](IsometricTileType other) { return(other != ISOTILE_INVALID && tile == (int)other); };
	return(cell.ITType == ISOTILE_NONE || tile == ISOTILE_CLEAR || is_tile(Set::RoughTile) || is_tile(Set::SandTile) || is_tile(Set::GreenTile)
		|| RMGPlace::Is_In_Tiles(cell, Set::ClearToRoughLat, RMGPlace::LAT_TILES) || RMGPlace::Is_In_Tiles(cell, Set::ClearToSandLat, RMGPlace::LAT_TILES)
		|| RMGPlace::Is_In_Tiles(cell, Set::ClearToGreenLat, RMGPlace::LAT_TILES) || RMGPlace::Is_In_Tiles(cell, Set::RoughGround, ROUGH_TILES));
}


bool Is_Field_Rock(OverlayType overlay)
{
	return((overlay >= OVERLAY_SAND_ROCK_01 && overlay < OVERLAY_SAND_ROCK_01 + FIELD_ROCKS) || (overlay >= OVERLAY_CLEAR_ROCK_01 && overlay < OVERLAY_CLEAR_ROCK_01 + FIELD_ROCKS));
}


/*
 * Ground a stepped escarpment may take the place of: plain ground, level or on a slope, with grass, a tree or a field rock on it.
 */
bool Is_Soft_Ground(CellClass const & cell)
{
	if (cell.IsWaypoint || (cell.Overlay != OVERLAY_NONE && !Is_Field_Rock(cell.Overlay))) {
		return(false);
	}
	if (cell.ITType != ISOTILE_NONE && !Is_Plain_Ground(cell)) {
		if (cell.ITType >= IsometricTileTypes.Count()) {
			return(false);
		}
		IsometricTileTypeClass const & tile = *IsometricTileTypes[cell.ITType];
		if (!tile.IsMorphable || tile.Width != 1 || tile.Height != 1) {
			return(false);
		}
	}
	for (ObjectClass const * object = cell.Cell_Occupier(); object != NULL; object = object->Next) {
		if (object->RTTI != RTTI_TERRAIN) {
			return(false);
		}
		TerrainClass const * const tree = (TerrainClass const *)object;
		Cell const * const covers = tree->Class->Occupy_List();
		if (tree->Class->IsTiberiumSpawn || tree->Class->IsRailPillar || (covers != NULL && covers[0] != REFRESH_EOL && (covers[0] != Cell(0, 0) || covers[1] != REFRESH_EOL))) {
			return(false);
		}
	}
	return(true);
}


/*
 * Opening kind of a cell belonging to a full/half ramp or a tunnel mouth.
 */
RMGSlopes::OpeningKind Opening_Kind_Of(CellClass const & cell)
{
	typedef IsometricTileTypeClass Set;
	if (RMGPlace::Is_In_Tiles(cell, Set::SlopeSetPieces, SLOPE_COUNT)
		|| RMGPlace::Is_In_Tiles(cell, Set::HalfCliffRamps, Set::HalfCliffRampsCount)) {
		return(RMGSlopes::OpeningKind::RAMP);
	}
	if (RMGPlace::Is_In_Tiles(cell, Set::Tunnels, TUNNEL_TILES) || RMGPlace::Is_In_Tiles(cell, Set::TrackTunnels, TUNNEL_TILES)
		|| RMGPlace::Is_In_Tiles(cell, Set::DirtTunnels, TUNNEL_TILES) || RMGPlace::Is_In_Tiles(cell, Set::DirtTrackTunnels, TUNNEL_TILES)) {
		return(RMGSlopes::OpeningKind::MOUTH);
	}
	int const further = Set::Further_Set(cell.ITType);
	if (further == HalfCliff::FURTHER_LIT_ROAD_TUNNELS || further == HalfCliff::FURTHER_ROCK_ROAD_TUNNELS
		|| further == HalfCliff::FURTHER_STONE_RAIL_TUNNELS || further == HalfCliff::FURTHER_LIT_RAIL_TUNNELS
		|| HalfCliff::Is_ElevRail_Tunnel(further)) {
		return(RMGSlopes::OpeningKind::MOUTH);
	}
	return(RMGSlopes::OpeningKind::NONE);
}


/*
 * Something no slope may touch: a way up, a bridge, a fall, a tunnel, a wall, a road, a building or a field.
 * When ignore_openings is true, ramp and tunnel-mouth tiles themselves do not mark the cell firm (their Opening field tracks them).
 */
bool Is_Firm(Cell const & at, std::vector<Cell> const & starts, bool ignore_openings = false)
{
	typedef IsometricTileTypeClass Set;
	CellClass const & cell = Map[at];
	bool const is_cliff_ramp = RMGPlace::Is_In_Tiles(cell, Set::CliffRamps, CLIFF_RAMPS_COUNT)
		&& !(ignore_openings && RMGPlace::Is_In_Tiles(cell, Set::SlopeSetPieces, SLOPE_COUNT));
	if (cell.IsUnderBridge || cell.IsBridgeDeck || cell.Is_Tile_High_Bridge() || cell.Is_Tile_Train_Bridge() || cell.Is_Tile_Destroyable_Cliff() || RMGPlace::Is_Road(at)
		|| cell.Land_Type() == LAND_RAILROAD
		|| RMGPlace::Is_In_Tiles(cell, Set::MonorailSlopes, 4)
		|| RMGPlace::Is_In_Tiles(cell, Set::WaterfallNorth, WATERFALL_EAST_COUNT) || RMGPlace::Is_In_Tiles(cell, Set::WaterfallEast, WATERFALL_EAST_COUNT)
		|| RMGPlace::Is_In_Tiles(cell, Set::WaterfallSouth, WATERFALL_EAST_COUNT) || RMGPlace::Is_In_Tiles(cell, Set::WaterfallWest, WATERFALL_EAST_COUNT)
		|| RMGPlace::Is_In_Tiles(cell, Set::WaterCaves, WATER_CAVES_COUNT) || is_cliff_ramp) {
		return(true);
	}
	if (!ignore_openings && (RMGPlace::Is_In_Tiles(cell, Set::HalfCliffRamps, Set::HalfCliffRampsCount)
		|| RMGPlace::Is_In_Tiles(cell, Set::Tunnels, TUNNEL_TILES) || RMGPlace::Is_In_Tiles(cell, Set::TrackTunnels, TUNNEL_TILES)
		|| RMGPlace::Is_In_Tiles(cell, Set::DirtTunnels, TUNNEL_TILES) || RMGPlace::Is_In_Tiles(cell, Set::DirtTrackTunnels, TUNNEL_TILES))) {
		return(true);
	}
	int const further = Set::Further_Set(cell.ITType);
	bool const is_tunnel_further = further == HalfCliff::FURTHER_LIT_ROAD_TUNNELS || further == HalfCliff::FURTHER_ROCK_ROAD_TUNNELS
		|| further == HalfCliff::FURTHER_STONE_RAIL_TUNNELS || further == HalfCliff::FURTHER_LIT_RAIL_TUNNELS
		|| HalfCliff::Is_ElevRail_Tunnel(further);
	// Includes walk paths (sets 200 to 204): every further set except beaches (and tunnel mouths when ignoring openings) stays firm.
	if ((further >= 0 && further != HalfCliff::FURTHER_BEACH && !(ignore_openings && is_tunnel_further))
		|| RMG_Is_On_Airport(at) || cell.Cell_Building() != NULL || (cell.Overlay != OVERLAY_NONE && !Is_Field_Rock(cell.Overlay))) {
		return(true);
	}
	TerrainClass const * const any_terrain = cell.Cell_Terrain(false);
	if (any_terrain != NULL && any_terrain->Class != NULL && any_terrain->Class->IsRailPillar) {
		return(true);
	}
	TerrainClass const * const tree = cell.Cell_Solid_Terrain();
	if (tree != NULL && (tree->Class->IsTiberiumSpawn || cell.Is_Tile_Cliff() || cell.Is_Half_Cliff_Rock())) {
		return(true);
	}
	return(RMGPlace::Nearest(at, starts) <= START_ROOM);
}


/*
 * The mouths of the tunnels, the hill over them and the ground before them stay as they are.
 * When allow_openings is true, they are marked IsFootless so slope rock may meet a mouth while feet/steps/falling pieces stay off.
 */
void Keep_Tunnels(RMGSlopes::Ground & ground, bool allow_openings)
{
	std::vector<Cell> cells = RMG_Ground_Of_Tunnels();
	for (int i = 0; i < Tubes.Count(); i++) {
		TubeClass const & tube = *Tubes[i];
		if (tube.Count == 0 || IsometricTileTypeClass::Further_Set(Map[tube.Enter].ITType) < 0) {
			continue;
		}
		Cell before = tube.Enter;
		for (int step = 0; step < TUNNEL_ROOM && IsometricTileTypeClass::Tunnel_At(Map[before].ITType).Is_Tunnel(); step++) {
			before = Adjacent_Cell(before, (FacingType)((tube.Dirs[0] + FACING_COUNT / 2) % FACING_COUNT));
		}
		for (int y = -TUNNEL_ROOM; y <= TUNNEL_ROOM; y++) {
			for (int x = -TUNNEL_ROOM; x <= TUNNEL_ROOM; x++) {
				cells.push_back(before + Cell(x, y));
			}
		}
	}
	// Keep soft slopes, stepped escarpments, and landslides >= 3 cells clear of rail tunnel mouths (Sets 117/118) and MonorailSlopes.
	for (int y = 0; y < ground.Height; y++) {
		for (int x = 0; x < ground.Width; x++) {
			Cell const at(x, y);
			if (!My_In_Radar(at)) {
				continue;
			}
			CellClass const & cell = Map[at];
			int const further = IsometricTileTypeClass::Further_Set(cell.ITType);
			bool const is_rail_feature = RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::MonorailSlopes, 4)
				|| further == HalfCliff::FURTHER_STONE_RAIL_TUNNELS || further == HalfCliff::FURTHER_LIT_RAIL_TUNNELS
				|| HalfCliff::Is_ElevRail_Tunnel(further);
			if (!is_rail_feature) {
				continue;
			}
			for (int dy = -TUNNEL_ROOM; dy <= TUNNEL_ROOM; dy++) {
				for (int dx = -TUNNEL_ROOM; dx <= TUNNEL_ROOM; dx++) {
					cells.push_back(at + Cell(dx, dy));
				}
			}
		}
	}
	// Keep slopes and stepped escarpments clear of curved ramps (plus a 1-cell ring so two cells of plain cliff remain).
	for (int y = 0; y < ground.Height; y++) {
		for (int x = 0; x < ground.Width; x++) {
			Cell const at(x, y);
			if (!My_In_Radar(at) || !HalfCliff::Is_Curved_Ramp(IsometricTileTypeClass::Further_Set(Map[at].ITType))) {
				continue;
			}
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					if (ground.Is_Inside(x + dx, y + dy)) {
						RMGSlopes::Spot & spot = ground.At(x + dx, y + dy);
						spot.IsKept = true;
						spot.IsFirm = true;
					}
				}
			}
		}
	}
	for (Cell const & cell : cells) {
		if (ground.Is_Inside(cell.X, cell.Y)) {
			RMGSlopes::Spot & spot = ground.At(cell.X, cell.Y);
			if (allow_openings) {
				spot.IsFootless = true;
			} else {
				spot.IsKept = true;
			}
			spot.IsFirm = true;
		}
	}
}


void Read_Ground(RMGSlopes::Ground & ground, bool allow_openings)
{
	std::vector<Cell> const starts = RMGPlace::Start_Cells();
	int const side = std::min((int)MapCellStride, Map.PlayRect.Width + Map.PlayRect.Height + 2);
	ground.Set_Size(side, side);
	ground.Symmetry = RMGPlace::Symmetry();
	ground.Sum = RMGPlace::Symmetry_Sum();
	for (int y = 0; y < side; y++) {
		for (int x = 0; x < side; x++) {
			Cell const at(x, y);
			RMGSlopes::Spot & spot = ground.At(x, y);
			if (!My_In_Radar(at)) {
				spot.Height = OUTSIDE;
				spot.IsKept = true;
				spot.IsFirm = true;
				spot.IsClosed = true;
				continue;
			}
			CellClass const & cell = Map[at];
			spot.Height = cell.Height;
			spot.Ramp = cell.Ramp;
			Read_Cliff(cell, spot);
			spot.Opening = allow_openings ? Opening_Kind_Of(cell) : RMGSlopes::OpeningKind::NONE;
			if (allow_openings && spot.Opening != RMGSlopes::OpeningKind::NONE) {
				spot.IsKept = Is_Firm(at, starts, true);
			} else {
				spot.IsKept = cell.Ramp != RAMP_NONE || Is_Firm(at, starts, false);
			}
			spot.IsClosed = RMGPlace::Is_Land_Closed(cell.Land_Type());
			spot.IsWet = cell.Land_Type() == LAND_WATER
				|| (IsometricTileTypeClass::SwampPatchSet != ISOTILE_INVALID && RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::SwampPatchSet, IsometricTileTypeClass::SwampPatchCount));
			spot.IsCoast = cell.Land_Type() == LAND_BEACH;
			spot.Tree = Tree_In(cell);
			spot.IsOpen = !spot.IsClosed && Map.In_Local_Radar(at) && cell.Cell_Building() == NULL && cell.Cell_Solid_Terrain() == NULL;
			spot.IsFree = spot.IsOpen && !cell.IsWaypoint && cell.Overlay == OVERLAY_NONE && cell.Cell_Solid_Occupier() == NULL && Is_Plain_Ground(cell);
			spot.IsSoft = Map.In_Local_Radar(at) && spot.Set == Stock::NONE && Is_Soft_Ground(cell);
			spot.IsFirm = cell.IsWaypoint || cell.Land_Type() == LAND_WATER || cell.Land_Type() == LAND_BEACH || (cell.Ramp != RAMP_NONE && !spot.IsSoft)
				|| RMGPlace::Nearest(at, starts) <= STEP_START_ROOM || Is_Firm(at, starts, false);
		}
	}
	Keep_Tunnels(ground, allow_openings);
}


/*
 * What grows or lies on the ground goes with it.
 */
void Lay_Tile(Cell const & at, int tile, int subtile)
{
	CellClass & cell = Map[at];
	for (ObjectClass * object = cell.Cell_Occupier(); object != NULL;) {
		ObjectClass * const next = object->Next;
		if (Is_Ground_Cover(object)
			&& (object->RTTI != RTTI_TERRAIN || ((TerrainClass const *)object)->Class == NULL || !((TerrainClass const *)object)->Class->IsRailPillar)) {
			delete object;
		}
		object = next;
	}
	cell.Smudge = SMUDGE_NONE;
	cell.SmudgeData = 0;
	RMGPlace::Set_Tile(at, tile, subtile);
}


/*
 * Takes the trees and the rocks in the field from a cell.
 */
void Clear_Ground(CellClass & cell)
{
	for (ObjectClass * object = cell.Cell_Occupier(); object != NULL;) {
		ObjectClass * const next = object->Next;
		if (object->RTTI == RTTI_TERRAIN
			&& (((TerrainClass const *)object)->Class == NULL || !((TerrainClass const *)object)->Class->IsRailPillar)) {
			delete object;
		}
		object = next;
	}
	cell.Overlay = OVERLAY_NONE;
	cell.OverlayData = 0;
}


void Lay_Cell(RMGSlopes::LaidCell const & laid)
{
	bool const is_full = laid.Set == Stock::FULL;
	HalfCliff::SlopeSets const & sets = HalfCliff::Sets_Of(laid.Kind);
	int const first = laid.IsSlope ? HalfCliff::FURTHER_SETS[is_full ? sets.Full : sets.Half].FirstTile
		: (int)(is_full ? IsometricTileTypeClass::CliffSet : IsometricTileTypeClass::HalfCliffSet);
	Lay_Tile(Cell(laid.X, laid.Y), first + laid.Piece, laid.Sub);
}


/*
 * Is this cell of a tile rock with that ramp?
 */
bool Is_Rock(int tile, int subtile, int ramp)
{
	IsometricTileTypeClass * const type = IsometricTileTypes[tile];
	return(type->Is_Tile_Index_Valid(subtile, true) && type->Land_Type(subtile) == LAND_ROCK && type->Ramp_Type(subtile) == ramp);
}


/*
 * Are all steps and ends there, each with the ramps the rules count on? One that is not would leave an open cell in an escarpment.
 */
bool Are_Steps_Whole(void)
{
	int const first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_STEPS].FirstTile;
	bool is_whole = IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_STEPS] >= HalfCliff::STEP_SET_COUNT;
	for (int piece = 0; is_whole && piece < HalfCliff::STEP_SET_COUNT; piece++) {
		int const tile = first + piece;
		if (piece < HalfCliff::STEP_SHAPES) {
			// The last two kinds of ramp have the corners of the two before them, so nothing asks for their steps.
			is_whole = piece >= RAMP_DOUBLE_UP_NW_SE - 1 || Is_Rock(tile, 0, piece + 1);
		} else {
			int const kind = (piece - HalfCliff::STEP_ENDS) % 4;
			for (int place = 0; is_whole && place < RMGSteps::END; place++) {
				is_whole = Is_Rock(tile, kind < 2 ? place : place * 2, RAMP_NONE) && Is_Rock(tile, RMGSteps::End_Slot(kind, place), RMGSteps::END_RAMPS[kind][place]);
			}
		}
		if (!is_whole) {
			DebugString("[STEPS] ERROR tile %d is not the step or end it should be: no stepped escarpments\n", tile);
		}
	}
	return(is_whole);
}


/*
 * The ends there are pieces for. A set without the diagonal ones, or with a wrong one, still makes bands between straight ends.
 */
unsigned Loaded_Tails(void)
{
	int const first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_STEPS].FirstTile;
	if (IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_STEPS] < HalfCliff::STEP_FULL_COUNT) {
		return(RMGSteps::STRAIGHT_TAILS);
	}
	for (int piece = HalfCliff::STEP_DIAGONAL_ENDS; piece < HalfCliff::STEP_FULL_COUNT; piece++) {
		if (!Is_Rock(first + piece, 0, RMGSteps::DIAGONAL_RAMPS[(piece - HalfCliff::STEP_DIAGONAL_ENDS) % 6])) {
			DebugString("[STEPS] ERROR tile %d is not the diagonal end it should be: escarpments have straight ends alone\n", first + piece);
			return(RMGSteps::STRAIGHT_TAILS);
		}
	}
	return(RMGSteps::ALL_TAILS);
}


/*
 * The loaded shelves by their shape, in the order of RMGSteps::Rock::SHELF. The set may have several of one shape.
 */
struct Shelves
{
	std::vector<int> Tiles[4];

	Shelves(void)
	{
		int const first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SHELVES].FirstTile;
		for (int tile = first; tile < first + IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_SHELVES]; tile++) {
			IsometricTileTypeClass * const type = IsometricTileTypes[tile];
			if (!type->Load_Tile_Image()) {
				continue;
			}
			for (int shape = 0; shape < 4; shape++) {
				bool is_whole = type->Width == RMGSteps::SHELF_WIDTHS[shape] && type->Height == RMGSteps::SHELF_HEIGHTS[shape];
				for (int sub = 0; is_whole && sub < type->Width * type->Height; sub++) {
					is_whole = Is_Rock(tile, sub, RAMP_NONE);
				}
				if (is_whole) {
					Tiles[shape].push_back(tile);
				}
			}
		}
	}

	bool Is_Whole(void) const { return(!Tiles[0].empty() && !Tiles[1].empty() && !Tiles[2].empty() && !Tiles[3].empty()); }
};


/*
 * Lays the stepped escarpments. The ground changes its height there, and what stood on it goes.
 */
void Lay_Steps(std::vector<RMGSteps::LaidCell> const & laid, Shelves const & shelves, std::vector<std::size_t> const & run_ends, bool record_runs)
{
	int shelf = 0;
	std::size_t run_idx = 0;
	SlopeRunSnapshot * cur_run = NULL;
	for (std::size_t idx = 0; idx < laid.size(); idx++) {
		if (record_runs) {
			while (run_idx < run_ends.size() && idx >= run_ends[run_idx]) {
				run_idx++;
				cur_run = NULL;
			}
			if (cur_run == NULL) {
				SlopeRuns.push_back(SlopeRunSnapshot());
				cur_run = &SlopeRuns.back();
				cur_run->NeedsNeighborhoodRecalc = true;
			}
		}
		RMGSteps::LaidCell const & part = laid[idx];
		int tile = 0;
		switch (part.Is) {
			case RMGSteps::Rock::STEP:
				tile = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_STEPS].FirstTile + part.Piece;
				break;
			case RMGSteps::Rock::SHELF: {
				// The cells of a piece come one after the other, the first one first.
				std::vector<int> const & tiles = shelves.Tiles[part.Piece];
				if (part.Sub == 0) {
					shelf = tiles[(std::size_t)Roll(0, (int)tiles.size() - 1)];
				}
				tile = shelf;
				break;
			}
			case RMGSteps::Rock::HALF_CLIFF:
				tile = (int)IsometricTileTypeClass::HalfCliffSet + part.Piece;
				break;
			default:
				tile = (int)IsometricTileTypeClass::CliffSet + part.Piece;
				break;
		}
		Cell const at(part.X, part.Y);
		Snapshot_Cell(cur_run, at);
		CellClass & cell = Map[at];
		Clear_Ground(cell);
		cell.Height = part.Height;
		Lay_Tile(at, tile, part.Sub);
	}
	// The ground behind a cliff is closed by the heights before it (CliffBackImpassability), up to two cells away.
	for (RMGSteps::LaidCell const & part : laid) {
		for (int y = part.Y - 2; y <= part.Y + 2; y++) {
			for (int x = part.X - 2; x <= part.X + 2; x++) {
				if (My_In_Radar(Cell(x, y))) {
					Map[Cell(x, y)].Recalc_Attributes();
				}
			}
		}
	}
}


/*
 * The ground beside a cell gets the edges it needs there.
 */
void Mend_Beside(Cell const & at)
{
	for (int side = 0; side < RMGRoads::SIDES; side++) {
		RMGRoads::Offset const step = RMGRoads::Step(side);
		Cell const beside(at.X + step.X, at.Y + step.Y);
		if (My_In_Radar(beside)) {
			Map[beside].Fixup_LAT();
		}
	}
}


void Lay_Foot(RMGSlopes::Foot const & foot, SlopeRunSnapshot * run = NULL)
{
	Cell const at(foot.X, foot.Y);
	Snapshot_With_Lat_Neighbors(run, at);
	Lay_Tile(at, HalfCliff::FURTHER_SETS[HalfCliff::Sets_Of(foot.Kind).Feet].FirstTile + foot.Piece, foot.Sub);
	Mend_Beside(at);
}


void Lay_Slide(RMGSlopes::LaidSlide const & slide, RMGSlopes::SlidePiece const & piece, SlopeRunSnapshot * run = NULL)
{
	int const tile = HalfCliff::FURTHER_SETS[piece.Further()].FirstTile + piece.Piece;
	std::vector<Cell> cells;
	for (int along = 0; along < piece.Length(); along++) {
		for (int row = 0; row < HalfCliff::SLIDE_ROWS; row++) {
			if (piece.At(along, row) == RMGSlopes::SlideCell::NONE) {
				continue;
			}
			Cell const at(slide.X + (piece.IsEast ? row : along), slide.Y + (piece.IsEast ? along : row));
			Snapshot_With_Lat_Neighbors(run, at);
			Clear_Ground(Map[at]);
			Lay_Tile(at, tile, piece.Slot(along, row));
			cells.push_back(at);
		}
	}
	for (Cell const & at : cells) {
		Mend_Beside(at);
	}
}


/*
 * Plants the trees of the forest slopes and the woods beside them. Near a field they are what Tiberium has made of them. The
 * cells of a slope are rock, where a tree could not be put at any other time.
 */
int Plant_Forest(RMGSlopes::Ground & ground, unsigned terrain_seed, SlopeRunSnapshot * run = NULL)
{
	static char const * const ENDINGS[RMGUndergrowth::STAGES] = {"", "TI", "TC"};
	auto name_of = [](int number, int stage) { return((number < 10 ? "TREE0" : "TREE") + std::to_string(number) + ENDINGS[stage]); };

	unsigned loaded = 0;
	for (int number = 1; number <= RMGSlopes::TREE_NUMBERS; number++) {
		loaded |= TerrainTypeClass::From_Name(name_of(number, 0).c_str()) != TERRAIN_NONE ? 1u << number : 0;
	}
	std::uint32_t const salt = HdTerrain::Mix_Hash(terrain_seed ^ 0x57534C50u) >> 8;
	// The picture the game shows of a tree here, where the theater has the usual three (picturerow.h).
	auto const form_of = [](int x, int y) { return((int)(HdTerrain::Mix_Hash(HdTerrain::Place_Hash(x, y)) % (unsigned)RMGSlopes::TREE_FORMS)); };
	RMGSlopes::Stand stand(ground, loaded, salt, form_of);
	RMGSlopes::Plant_Slopes(ground, stand, salt);
	RMGSlopes::Plant_Woods(ground, stand, salt);

	int const FAR_AWAY = 9900;
	bool const is_changed = RMG_Has_Undergrowth();
	ScenarioInit++;
	for (RMGSlopes::PlantedTree const & tree : stand.Trees) {
		Cell const at(tree.X, tree.Y);
		int stage = 0;
		if (is_changed) {
			int distance = FAR_AWAY;
			for (int y = -RMGUndergrowth::TREE_REACH; y <= RMGUndergrowth::TREE_REACH; y++) {
				for (int x = -RMGUndergrowth::TREE_REACH; x <= RMGUndergrowth::TREE_REACH; x++) {
					Cell const other = at + Cell(x, y);
					if (My_In_Radar(other) && Map[other].Tiberium_Type_Here() != TIBERIUM_NONE) {
						distance = std::min(distance, RMGUndergrowth::Distance(x, y));
					}
				}
			}
			stage = RMGUndergrowth::Tree_Stage(distance, RMGUndergrowth::Slow_Noise(at.X, at.Y, salt), Roll);
		}
		TerrainType type = TERRAIN_NONE;
		for (; type == TERRAIN_NONE && stage >= 0; stage--) {
			type = TerrainTypeClass::From_Name(name_of(tree.Number, stage).c_str());
		}
		if (type != TERRAIN_NONE) {
			Snapshot_Cell(run, at);
			CellClass & cell = Map[at];
			for (ObjectClass * object = cell.Cell_Occupier(); object != NULL;) {
				ObjectClass * const next = object->Next;
				if (Is_Ground_Cover(object)
					&& (object->RTTI != RTTI_TERRAIN || ((TerrainClass const *)object)->Class == NULL || !((TerrainClass const *)object)->Class->IsRailPillar)) {
					delete object;
				}
				object = next;
			}
			new TerrainClass(TerrainTypes[type], at);
			if (run != NULL) {
				run->PlantedTrees.push_back(at);
			}
		}
	}
	ScenarioInit--;
	return((int)stand.Trees.size());
}


// ---- Collapsible slopes (set 129) and ramp flanks (set 130) ----

int const BREAKABLE_START_ROOM = 18;
int const BREAKABLE_TUNNEL_ROOM = 24;
int const BREAKABLE_APART = 24;
int const BREAKABLE_PIECE_WIDTH = 5;
int const BREAKABLE_RUN_LEAST = 7;
int const BREAKABLE_RUN_MOST = 18;
int const BREAKABLE_MAX_TRAVEL_CHECKS = 40;

constexpr int Breakable_Dir_Of_Side(int side)
{
	constexpr int MAP[RMGRoads::SIDES] = {2, 1, 0, 3};	// N->2, E->1, S->0, W->3
	return(side >= 0 && side < RMGRoads::SIDES ? MAP[side] : -1);
}

struct LoadedBreakableKind
{
	SlopeKind Kind = SlopeKind::NONE;
	int Intact[4] = {-1, -1, -1, -1};	// dir: 0=S, 1=E, 2=N, 3=W
};

std::vector<LoadedBreakableKind> Loaded_Breakable_Kinds(Kinds const & kinds, bool need_all_dirs)
{
	std::vector<LoadedBreakableKind> result;
	if (IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_BREAKABLE_SLOPES] <= 0) {
		return(result);
	}
	constexpr SlopeKind ORDER[3] = {SlopeKind::ROCK, SlopeKind::GRAVEL, SlopeKind::PALE_GRAVEL};
	for (SlopeKind const kind : ORDER) {
		// Native sandstone may occupy the first CSLOPE bank while BAND is the only available wrap.
		bool const sandstone = RandomMapGen.SeedData.Biome == BIOME_BADLANDS && kind == SlopeKind::ROCK
			&& (kinds.Full & Kind_Bit(SlopeKind::PALE_GRAVEL)) != 0 && (kinds.Full & Kind_Bit(kind)) == 0;
		if (!sandstone && (kinds.Full & Kind_Bit(kind)) == 0) {
			continue;
		}
		LoadedBreakableKind entry;
		entry.Kind = sandstone ? SlopeKind::PALE_GRAVEL : kind;
		for (int dir = 0; dir < 4; dir++) {
			int const piece = HalfCliff::Breakable_Index(kind, true, dir, false);
			if (piece < 0) {
				continue;
			}
			int const tile = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_BREAKABLE_SLOPES].FirstTile + piece;
			IsometricTileType const partner = IsometricTileTypeClass::Breakable_Partner((IsometricTileType)tile);
			if (partner == ISOTILE_INVALID) {
				continue;
			}
			int const expected_w = (dir == 0 || dir == 2) ? 5 : 4;
			int const expected_h = (dir == 0 || dir == 2) ? 4 : 5;
			IsometricTileTypeClass * const itype = IsometricTileTypes[tile];
			IsometricTileTypeClass * const ptype = IsometricTileTypes[partner];
			IsoTileSet const * const iimg = itype != nullptr ? (IsoTileSet const *)itype->Get_Image_Data() : nullptr;
			IsoTileSet const * const pimg = ptype != nullptr ? (IsoTileSet const *)ptype->Get_Image_Data() : nullptr;
			if (iimg == nullptr || pimg == nullptr || itype->Width != expected_w || itype->Height != expected_h
				|| ptype->Width != expected_w || ptype->Height != expected_h) {
				continue;
			}
			bool ok = true;
			for (int sub = 0; ok && sub < expected_w * expected_h; sub++) {
				IsoTileRecord const * const ir = iimg->Fetch_Record_Pointer_Unsafe(sub);
				IsoTileRecord const * const pr = pimg->Fetch_Record_Pointer_Unsafe(sub);
				if (ir == nullptr || pr == nullptr) {
					ok = false;
					break;
				}
				if (itype->Land_Type(sub) != LAND_ROCK || itype->Ramp_Type(sub) != RAMP_NONE) {
					ok = false;
				}
			}
			if (ok) {
				entry.Intact[dir] = tile;
			}
		}
		bool const usable = need_all_dirs
			? (entry.Intact[0] >= 0 && entry.Intact[1] >= 0 && entry.Intact[2] >= 0 && entry.Intact[3] >= 0)
			: (entry.Intact[0] >= 0 && entry.Intact[1] >= 0);
		if (usable) {
			result.push_back(entry);
		}
	}
	return(result);
}

std::vector<RMGTravel::Link> Tunnel_Links(void)
{
	std::vector<RMGTravel::Link> links;
	for (int i = 0; i < Tubes.Count(); i++) {
		TubeClass const * const tube = Tubes[i];
		if (tube == NULL || tube->Count <= 0) {
			continue;
		}
		Cell exit = tube->Enter;
		for (int step = 0; step < tube->Count; step++) {
			exit = Adjacent_Cell(exit, tube->Dirs[step]);
		}
		if (My_In_Radar(tube->Enter) && My_In_Radar(exit)) {
			links.push_back({tube->Enter, exit, tube->Count * 5});
		}
	}
	return(links);
}

struct PlacedBreakable
{
	Cell Corner;
	int Width = 0;
	int Height = 0;
	int IntactTile = -1;
	int Low = 0;
	SlopeKind Kind = SlopeKind::ROCK;
	std::vector<Cell> ClearCells;
	std::vector<RMGSlopes::LaidCell> WrapCells;
};

bool Is_Breakable_Free_Cell(RMGSlopes::Ground const & ground, Cell const & at, int expected_height)
{
	if (!My_In_Radar(at) || !Map.In_Local_Radar(at) || !ground.Is_Inside(at.X, at.Y)) {
		return(false);
	}
	RMGSlopes::Spot const & spot = ground.At(at.X, at.Y);
	if (spot.Height != expected_height || spot.IsKept || spot.IsFootless || spot.IsFirm || spot.IsBand || spot.IsSlide || spot.IsTaken
		|| spot.Opening != RMGSlopes::OpeningKind::NONE || spot.IsClosed || spot.Ramp != RAMP_NONE || spot.Set != Stock::NONE || spot.Face != Stock::NONE) {
		return(false);
	}
	CellClass const & cell = Map[at];
	if (cell.IsWaypoint || cell.Overlay != OVERLAY_NONE || cell.Cell_Building() != NULL || !Is_Plain_Ground(cell)) {
		return(false);
	}
	if (cell.Cell_Solid_Occupier() != NULL && cell.Cell_Solid_Occupier() != cell.Cell_Solid_Terrain()) {
		return(false);
	}
	TerrainClass const * const any_t = cell.Cell_Terrain(false);
	if (any_t != NULL && any_t->Class != NULL && any_t->Class->IsRailPillar) {
		return(false);
	}
	TerrainClass const * const tree = cell.Cell_Solid_Terrain();
	if (tree != NULL && tree->Class->IsTiberiumSpawn) {
		return(false);
	}
	return(true);
}

struct BreakableCandidate
{
	int From = 0;
	int To = 0;
	int Side = 0;
	int Left = 0;
	int Top = 0;
	int W = 0;
	int H = 0;
	int Low = 0;
	Cell HighProbe;
	Cell LowProbe;
	std::vector<Cell> ClearCells;
	std::vector<int> Closing;
	int RunFrom = 0;
	int RunTo = 0;
	std::vector<RMGSlopes::LaidCell> WrapCells;
};

bool Build_Breakable_Candidate(
	RMGSlopes::Ground const & ground,
	RMGSlopes::Lines const & lines,
	int from,
	int to,
	std::vector<Cell> const & starts,
	std::vector<Cell> const & mouths,
	std::vector<Cell> const & existing,
	bool allow_far,
	int preferred_run,
	BreakableCandidate & out)
{
	if (from < 0 || to >= (int)lines.Faces.size() || to - from + 1 != BREAKABLE_PIECE_WIDTH || lines.Lasts[from] != lines.Lasts[to]) {
		return(false);
	}
	int const side = lines.Faces[from].Side;
	if (!allow_far && side != RMGRoads::SOUTH && side != RMGRoads::EAST) {
		return(false);
	}
	int const rim_h = ground.At(lines.Faces[from].X, lines.Faces[from].Y).Height;
	int const low = rim_h - 4;
	int min_x = lines.Faces[from].X;
	int max_x = min_x;
	int min_y = lines.Faces[from].Y;
	int max_y = min_y;
	for (int f = from; f <= to; f++) {
		RMGSlopes::Face const & face = lines.Faces[f];
		if (face.Side != side || !lines.Is_Rock(f) || !lines.Is_Clear(f)) {
			return(false);
		}
		int cx = 0;
		int cy = 0;
		if (lines.Straight_At(f, cx, cy) < 0) {
			return(false);
		}
		RMGSlopes::Spot const & spot = ground.At(face.X, face.Y);
		if (spot.Height != rim_h || spot.IsTaken || spot.IsBand || spot.IsSlide || spot.IsFootless || spot.Opening != RMGSlopes::OpeningKind::NONE) {
			return(false);
		}
		min_x = std::min(min_x, face.X);
		max_x = std::max(max_x, face.X);
		min_y = std::min(min_y, face.Y);
		max_y = std::max(max_y, face.Y);
	}
	bool const horiz = (side == RMGRoads::SOUTH || side == RMGRoads::NORTH);
	if (horiz ? (max_x - min_x != 4 || min_y != max_y) : (max_y - min_y != 4 || min_x != max_x)) {
		return(false);
	}
	int const w = horiz ? 5 : 4;
	int const h = horiz ? 4 : 5;
	int const left = side == RMGRoads::EAST ? min_x - 1 : side == RMGRoads::WEST ? min_x - 2 : min_x;
	int const top = side == RMGRoads::SOUTH ? min_y - 1 : side == RMGRoads::NORTH ? min_y - 2 : min_y;

	// Distance checks on every cell of the footprint.
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			Cell const c(left + x, top + y);
			if (!My_In_Radar(c) || !ground.Is_Inside(c.X, c.Y)) {
				return(false);
			}
			if (RMGPlace::Nearest(c, starts) < BREAKABLE_START_ROOM) {
				return(false);
			}
			if (!mouths.empty() && RMGPlace::Nearest(c, mouths) < BREAKABLE_TUNNEL_ROOM) {
				return(false);
			}
			if (!existing.empty() && RMGPlace::Nearest(c, existing) < BREAKABLE_APART) {
				return(false);
			}
		}
	}

	// Check outer rows of piece and 2 rows above/below before the 3 middle lanes.
	std::vector<Cell> clear_cells;
	std::vector<int> closing;
	auto check_cell = [&](int x, int y, int expected_h, bool closes) {
		Cell const c(x, y);
		if (!Is_Breakable_Free_Cell(ground, c, expected_h)) {
			return(false);
		}
		clear_cells.push_back(c);
		if (closes) {
			closing.push_back(ground.Index(c.X, c.Y));
		}
		return(true);
	};
	if (side == RMGRoads::SOUTH) {
		for (int x = 0; x < 5; x++) {
			if (!check_cell(left + x, top, low + 4, true) || !check_cell(left + x, top + 3, low, true)) return(false);
		}
		for (int x = 1; x <= 3; x++) {
			if (!check_cell(left + x, top - 1, low + 4, false) || !check_cell(left + x, top - 2, low + 4, false)) return(false);
			if (!check_cell(left + x, top + 4, low, false) || !check_cell(left + x, top + 5, low, false)) return(false);
		}
		out.HighProbe = Cell(left + 2, top - 1);
		out.LowProbe = Cell(left + 2, top + 4);
	} else if (side == RMGRoads::NORTH) {
		for (int x = 0; x < 5; x++) {
			if (!check_cell(left + x, top + 3, low + 4, true) || !check_cell(left + x, top, low, true)) return(false);
		}
		for (int x = 1; x <= 3; x++) {
			if (!check_cell(left + x, top + 4, low + 4, false) || !check_cell(left + x, top + 5, low + 4, false)) return(false);
			if (!check_cell(left + x, top - 1, low, false) || !check_cell(left + x, top - 2, low, false)) return(false);
		}
		out.HighProbe = Cell(left + 2, top + 4);
		out.LowProbe = Cell(left + 2, top - 1);
	} else if (side == RMGRoads::EAST) {
		for (int y = 0; y < 5; y++) {
			if (!check_cell(left, top + y, low + 4, true) || !check_cell(left + 3, top + y, low, true)) return(false);
		}
		for (int y = 1; y <= 3; y++) {
			if (!check_cell(left - 1, top + y, low + 4, false) || !check_cell(left - 2, top + y, low + 4, false)) return(false);
			if (!check_cell(left + 4, top + y, low, false) || !check_cell(left + 5, top + y, low, false)) return(false);
		}
		out.HighProbe = Cell(left - 1, top + 2);
		out.LowProbe = Cell(left + 4, top + 2);
	} else {
		for (int y = 0; y < 5; y++) {
			if (!check_cell(left + 3, top + y, low + 4, true) || !check_cell(left, top + y, low, true)) return(false);
		}
		for (int y = 1; y <= 3; y++) {
			if (!check_cell(left + 4, top + y, low + 4, false) || !check_cell(left + 5, top + y, low + 4, false)) return(false);
			if (!check_cell(left - 1, top + y, low, false) || !check_cell(left - 2, top + y, low, false)) return(false);
		}
		out.HighProbe = Cell(left + 4, top + 2);
		out.LowProbe = Cell(left - 1, top + 2);
	}

	// Verify the piece can be wrapped in a valid 7..18 cell slope run (>= 1 cell on each side).
	int const line_last = lines.Lasts[from];
	int line_first = from;
	while (line_first > 0 && lines.Lasts[line_first - 1] == line_last) line_first--;
	if (from - line_first < 1 || line_last - to < 1) {
		return(false);
	}
	bool found_run = false;
	for (int attempt = 0; attempt < (BREAKABLE_RUN_MOST - BREAKABLE_RUN_LEAST + 1) && !found_run; attempt++) {
		int const want_len = BREAKABLE_RUN_LEAST + ((preferred_run - BREAKABLE_RUN_LEAST + attempt) % (BREAKABLE_RUN_MOST - BREAKABLE_RUN_LEAST + 1));
		int const extra = want_len - BREAKABLE_PIECE_WIDTH;
		int const left_ext = std::min(from - line_first, std::max(1, extra / 2));
		int const right_ext = extra - left_ext;
		if (right_ext < 1 || to + right_ext > line_last) {
			continue;
		}
		int const rf = from - left_ext;
		int const rt = to + right_ext;
		bool run_ok = true;
		for (int f = rf; f <= rt && run_ok; f++) {
			RMGSlopes::Spot const & s = ground.At(lines.Faces[f].X, lines.Faces[f].Y);
			run_ok = !s.IsTaken && !s.IsBand && !s.IsSlide && !s.IsFootless;
		}
		if (!run_ok) {
			continue;
		}
		std::vector<RMGSlopes::LaidCell> wrap = lines.Cells_Of(rf, rt);
		if (wrap.empty()) {
			continue;
		}
		for (RMGSlopes::LaidCell const & wc : wrap) {
			RMGSlopes::Spot const & s = ground.At(wc.X, wc.Y);
			if (s.IsFootless || s.IsBand || s.IsSlide) {
				run_ok = false;
				break;
			}
		}
		if (!run_ok) {
			continue;
		}
		out.RunFrom = rf;
		out.RunTo = rt;
		out.WrapCells = std::move(wrap);
		found_run = true;
	}
	if (!found_run) {
		return(false);
	}
	out.From = from;
	out.To = to;
	out.Side = side;
	out.Left = left;
	out.Top = top;
	out.W = w;
	out.H = h;
	out.Low = low;
	out.ClearCells = std::move(clear_cells);
	out.Closing = std::move(closing);
	return(true);
}

void Apply_Fallen_Footing(std::vector<RMGTravel::Footing> & footing, BreakableCandidate const & cand, int intact_tile)
{
	IsometricTileType const partner = IsometricTileTypeClass::Breakable_Partner((IsometricTileType)intact_tile);
	if (partner == ISOTILE_INVALID) {
		return;
	}
	IsometricTileTypeClass * const ptype = IsometricTileTypes[partner];
	IsoTileSet const * const pimg = (IsoTileSet const *)ptype->Get_Image_Data();
	if (pimg == nullptr) {
		return;
	}
	for (int y = 0; y < cand.H; y++) {
		for (int x = 0; x < cand.W; x++) {
			int const sub = x + y * cand.W;
			IsoTileRecord const * const pr = pimg->Fetch_Record_Pointer_Unsafe(sub);
			Cell const c(cand.Left + x, cand.Top + y);
			if (pr == nullptr || !My_In_Radar(c)) {
				continue;
			}
			RMGTravel::Footing & f = footing[RMGPlace::Index(c)];
			f.IsOpen = ptype->Land_Type(sub) != LAND_ROCK;
			f.IsBridge = false;
			f.IsSteep = pr->RampType > RAMP_SOUTH;
			f.Height = cand.Low + pr->Height;
		}
	}
}

std::vector<PlacedBreakable> Place_Breakable_Slopes(
	RMGSlopes::Ground & ground,
	unsigned terrain_seed,
	std::vector<LoadedBreakableKind> const & loaded,
	std::vector<RMGSlopes::LaidCell> & laid,
	std::vector<std::size_t> & run_ends)
{
	std::vector<PlacedBreakable> placed;
	if (loaded.empty()) {
		return(placed);
	}
	Random2Class bstream(terrain_seed ^ 0x43534C50u);
	auto broll = [&](int lo, int hi) { return(bstream(lo, hi)); };

	std::vector<Cell> const starts = RMGPlace::Start_Cells();
	std::vector<Cell> mouths;
	for (int y = 0; y < ground.Height; y++) {
		for (int x = 0; x < ground.Width; x++) {
			if (ground.At(x, y).Opening == RMGSlopes::OpeningKind::MOUTH) {
				mouths.push_back(Cell(x, y));
			}
		}
	}

	int const copies = ground.Copies();
	bool const allow_far = copies > 1;
	int const max_groups = (copies > 1 || RandomMapGen.LocalWidth * RandomMapGen.LocalHeight < 11000) ? 1 : 2;
	RMGSlopes::Lines const lines(ground, Stock::FULL);

	std::vector<int> starts_of_five;
	for (int f = 0; f + BREAKABLE_PIECE_WIDTH <= (int)lines.Faces.size(); f++) {
		int const to = f + BREAKABLE_PIECE_WIDTH - 1;
		if (lines.Lasts[f] != lines.Lasts[to]) {
			continue;
		}
		int const side = lines.Faces[f].Side;
		if (!allow_far && side != RMGRoads::SOUTH && side != RMGRoads::EAST) {
			continue;
		}
		bool ok = true;
		for (int k = f; k <= to && ok; k++) {
			RMGSlopes::Face const & face = lines.Faces[k];
			ok = face.Side == side && lines.Is_Rock(k) && lines.Is_Clear(k) && !ground.At(face.X, face.Y).IsTaken && !ground.At(face.X, face.Y).IsBand;
		}
		if (ok) {
			starts_of_five.push_back(f);
		}
	}
	if (starts_of_five.empty()) {
		return(placed);
	}
	for (int i = (int)starts_of_five.size() - 1; i > 0; i--) {
		int const j = broll(0, i);
		std::swap(starts_of_five[(std::size_t)i], starts_of_five[(std::size_t)j]);
	}

	std::vector<RMGTravel::Footing> base_footing;
	std::vector<RMGTravel::Link> links;
	RMGTravel::Travel before_travel;
	bool travel_ready = false;
	std::vector<Cell> used_cells;
	int groups_placed = 0;
	int travel_checks = 0;

	for (int const from : starts_of_five) {
		if (groups_placed >= max_groups || travel_checks >= BREAKABLE_MAX_TRAVEL_CHECKS) {
			break;
		}
		int const preferred_run = broll(BREAKABLE_RUN_LEAST, BREAKABLE_RUN_MOST);
		std::vector<BreakableCandidate> group;
		std::vector<Cell> group_cells = used_cells;
		bool group_ok = true;
		for (int copy = 0; copy < copies && group_ok; copy++) {
			int const cfrom = copy == 0 ? from : lines.Copy_Of(from, copy);
			int const cto = copy == 0 ? from + BREAKABLE_PIECE_WIDTH - 1 : lines.Copy_Of(from + BREAKABLE_PIECE_WIDTH - 1, copy);
			if (cfrom < 0 || cto < 0) {
				group_ok = false;
				break;
			}
			int const lo = std::min(cfrom, cto);
			int const hi = std::max(cfrom, cto);
			BreakableCandidate cand;
			if (!Build_Breakable_Candidate(ground, lines, lo, hi, starts, mouths, group_cells, allow_far, preferred_run, cand)) {
				group_ok = false;
				break;
			}
			// Standing, it cuts off nothing.
			if (!RMGSlopes::Is_Way_Left(ground, cand.Closing)) {
				group_ok = false;
				break;
			}
			for (int y = 0; y < cand.H; y++) {
				for (int x = 0; x < cand.W; x++) {
					group_cells.push_back(Cell(cand.Left + x, cand.Top + y));
				}
			}
			group.push_back(std::move(cand));
		}
		if (!group_ok) {
			continue;
		}

		// Pick a loaded kind matching the wrapping run's surroundings.
		unsigned allowed_bits = 0;
		for (LoadedBreakableKind const & lk : loaded) {
			allowed_bits |= Kind_Bit(lk.Kind);
		}
		SlopeKind const chosen_kind = RMGSlopes::Draw_Kind(allowed_bits, RMGSlopes::Look_Round(ground, group[0].WrapCells), broll);
		LoadedBreakableKind const * chosen = nullptr;
		for (LoadedBreakableKind const & lk : loaded) {
			if (lk.Kind == chosen_kind) {
				chosen = &lk;
				break;
			}
		}
		if (chosen == nullptr) {
			continue;
		}

		if (!travel_ready) {
			base_footing = RMGTravel::Look_At_Footing();
			links = Tunnel_Links();
			before_travel.Measure(base_footing, links, true);
			travel_ready = true;
		}
		travel_checks++;

		// Verify each copy saves >= 15 cells over an existing route (never opens unreachable ground).
		bool shortcut_ok = true;
		std::vector<RMGTravel::Footing> fallen_all = base_footing;
		for (BreakableCandidate const & cand : group) {
			int const dir = Breakable_Dir_Of_Side(cand.Side);
			int const intact_tile = dir >= 0 ? chosen->Intact[dir] : -1;
			if (intact_tile < 0) {
				shortcut_ok = false;
				break;
			}
			// Approach/exit cells outside the footprint will have trees felled, so treat them as open for probing.
			auto open_approaches = [&](std::vector<RMGTravel::Footing> & ft) {
				for (Cell const & c : cand.ClearCells) {
					bool const inside_piece = c.X >= cand.Left && c.X < cand.Left + cand.W && c.Y >= cand.Top && c.Y < cand.Top + cand.H;
					if (!inside_piece && My_In_Radar(c)) {
						ft[RMGPlace::Index(c)].IsOpen = true;
					}
				}
			};
			std::vector<RMGTravel::Footing> probe_base = base_footing;
			open_approaches(probe_base);
			int const round = RMGTravel::Distances_From(cand.LowProbe, probe_base, links)[RMGPlace::Index(cand.HighProbe)];
			if (round < 0) {
				shortcut_ok = false;
				break;
			}
			std::vector<RMGTravel::Footing> fallen_one = probe_base;
			Apply_Fallen_Footing(fallen_one, cand, intact_tile);
			int const through = RMGTravel::Distances_From(cand.LowProbe, fallen_one, links)[RMGPlace::Index(cand.HighProbe)];
			if (through < 0 || round - through < 5 * RMGTunnels::WAY_SAVED) {
				shortcut_ok = false;
				break;
			}
			open_approaches(fallen_all);
			Apply_Fallen_Footing(fallen_all, cand, intact_tile);
		}
		if (!shortcut_ok) {
			continue;
		}

		// Fairness checks with all copies fallen.
		RMGTravel::Travel after_travel;
		after_travel.Measure(fallen_all, links, true);
		bool fair = true;
		for (int i = 0; i < (int)before_travel.Starts.size() && fair; i++) {
			for (int j = i + 1; j < (int)before_travel.Starts.size() && fair; j++) {
				fair = RMGTunnels::Is_Fair_Way(before_travel.Between(i, j), after_travel.Between(i, j));
			}
		}
		if (!fair || !RMGTunnels::Are_Fair_Shares(before_travel.Nearest, after_travel.Nearest)) {
			continue;
		}

		// Commit group: wrapping slope run + intact breakable piece footprint.
		for (BreakableCandidate & cand : group) {
			int const dir = Breakable_Dir_Of_Side(cand.Side);
			int const intact_tile = chosen->Intact[dir];
			PlacedBreakable pb;
			pb.Corner = Cell(cand.Left, cand.Top);
			pb.Width = cand.W;
			pb.Height = cand.H;
			pb.IntactTile = intact_tile;
			pb.Low = cand.Low;
			pb.Kind = chosen_kind;
			pb.ClearCells = std::move(cand.ClearCells);

			std::vector<RMGSlopes::LaidCell> flank_wrap;
			for (RMGSlopes::LaidCell & wc : cand.WrapCells) {
				bool const inside_piece = wc.X >= cand.Left && wc.X < cand.Left + cand.W && wc.Y >= cand.Top && wc.Y < cand.Top + cand.H;
				if (!inside_piece) {
					wc.Kind = chosen_kind;
					flank_wrap.push_back(wc);
					laid.push_back(wc);
				}
			}
			RMGSlopes::Take_Cells(ground, flank_wrap);
			pb.WrapCells = std::move(flank_wrap);

			for (int f = cand.RunFrom; f <= cand.RunTo; f++) {
				RMGSlopes::Face const & face = lines.Faces[f];
				if (ground.Is_Inside(face.X, face.Y)) {
					ground.At(face.X, face.Y).IsTaken = true;
				}
			}
			for (int y = 0; y < cand.H; y++) {
				for (int x = 0; x < cand.W; x++) {
					int const cx = cand.Left + x;
					int const cy = cand.Top + y;
					if (ground.Is_Inside(cx, cy)) {
						RMGSlopes::Spot & spot = ground.At(cx, cy);
						spot.IsTaken = true;
						spot.IsFree = false;
						spot.IsOpen = false;
						spot.IsClosed = true;
						spot.Set = Stock::NONE;
						spot.Slope = Stock::NONE;
						spot.Face = Stock::NONE;
					}
					used_cells.push_back(Cell(cx, cy));
				}
			}
			placed.push_back(std::move(pb));
		}
		run_ends.push_back(laid.size());
		groups_placed++;
	}
	return(placed);
}

void Lay_Breakable_Piece(PlacedBreakable const & pb, SlopeRunSnapshot * run = NULL)
{
	IsometricTileTypeClass * const itype = IsometricTileTypes[pb.IntactTile];
	IsoTileSet const * const image = itype != nullptr ? (IsoTileSet const *)itype->Get_Image_Data() : nullptr;
	if (image == nullptr) {
		return;
	}
	for (Cell const & c : pb.ClearCells) {
		if (My_In_Radar(c)) {
			Snapshot_Cell(run, c);
			Clear_Ground(Map[c]);
		}
	}
	for (int y = 0; y < pb.Height; y++) {
		for (int x = 0; x < pb.Width; x++) {
			int const sub = x + y * pb.Width;
			IsoTileRecord const * const rec = image->Fetch_Record_Pointer_Unsafe(sub);
			Cell const at(pb.Corner.X + x, pb.Corner.Y + y);
			if (rec == nullptr || !My_In_Radar(at)) {
				continue;
			}
			Snapshot_With_Lat_Neighbors(run, at);
			CellClass & cell = Map[at];
			Clear_Ground(cell);
			cell.Smudge = SMUDGE_NONE;
			cell.SmudgeData = 0;
			cell.ITType = (IsometricTileType)pb.IntactTile;
			cell.SubTile = (unsigned char)sub;
			cell.Height = (char)(pb.Low + rec->Height);
			cell.Ramp = RAMP_NONE;
		}
	}
	for (int y = -2; y < pb.Height + 2; y++) {
		for (int x = -2; x < pb.Width + 2; x++) {
			Cell const at(pb.Corner.X + x, pb.Corner.Y + y);
			if (My_In_Radar(at)) {
				Map[at].Fixup_LAT();
				Map[at].Recalc_Attributes();
			}
		}
	}
}

bool Is_Flank_Loaded(int flank_tile, IsometricTileTypeClass const * twin_type, IsoTileSet const * twin_image)
{
	if (IsometricTileTypeClass::Further_Set((IsometricTileType)flank_tile) != HalfCliff::FURTHER_SLOPE_FLANKS) {
		return(false);
	}
	IsometricTileTypeClass * const ftype = IsometricTileTypes[flank_tile];
	if (ftype == nullptr || (ftype->IsFileLoaded && ftype->Filename[0] == '\0')) {
		return(false);
	}
	IsoTileSet const * const fimg = (IsoTileSet const *)ftype->Get_Image_Data();
	if (fimg == nullptr || ftype->Width != twin_type->Width || ftype->Height != twin_type->Height) {
		return(false);
	}
	int const total = twin_type->Width * twin_type->Height;
	for (int sub = 0; sub < total; sub++) {
		IsoTileRecord const * const trec = twin_image->Fetch_Record_Pointer_Unsafe(sub);
		if (trec == nullptr) {
			continue;
		}
		IsoTileRecord const * const frec = fimg->Fetch_Record_Pointer_Unsafe(sub);
		if (frec == nullptr || frec->Height != trec->Height || frec->RampType != trec->RampType || ftype->Land_Type(sub) != twin_type->Land_Type(sub)) {
			return(false);
		}
	}
	return(true);
}

int Swap_Slope_Flanks(RMGSlopes::Ground const & ground, bool record_runs)
{
	if (IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_SLOPE_FLANKS] <= 0) {
		return(0);
	}
	struct FlankKey { int Tile; int Left; int Top; };
	std::vector<FlankKey> seen;
	int swapped = 0;

	for (int y = 0; y < ground.Height; y++) {
		for (int x = 0; x < ground.Width; x++) {
			RMGSlopes::Spot const & spot = ground.At(x, y);
			if (spot.Opening != RMGSlopes::OpeningKind::RAMP) {
				continue;
			}
			Cell const at(x, y);
			if (!My_In_Radar(at)) {
				continue;
			}
			CellClass const & cell = Map[at];
			bool is_full = false;
			int twin_piece = -1;
			int twin_base = -1;
			if (RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::SlopeSetPieces, 4)) {
				is_full = true;
				twin_base = (int)IsometricTileTypeClass::SlopeSetPieces;
				twin_piece = (int)cell.ITType - twin_base;
			} else if (RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::HalfCliffRamps, std::min(IsometricTileTypeClass::HalfCliffRampsCount, 4))) {
				is_full = false;
				twin_base = (int)IsometricTileTypeClass::HalfCliffRamps;
				twin_piece = (int)cell.ITType - twin_base;
			} else {
				continue;
			}
			int const twin_tile = twin_base + twin_piece;
			IsometricTileTypeClass * const ttype = IsometricTileTypes[twin_tile];
			IsoTileSet const * const timg = ttype != nullptr ? (IsoTileSet const *)ttype->Get_Image_Data() : nullptr;
			if (timg == nullptr || ttype->Width <= 0 || ttype->Height <= 0) {
				continue;
			}
			int const left = x - cell.SubTile % ttype->Width;
			int const top = y - cell.SubTile / ttype->Width;
			bool dup = false;
			for (FlankKey const & k : seen) {
				if (k.Tile == twin_tile && k.Left == left && k.Top == top) {
					dup = true;
					break;
				}
			}
			if (dup) {
				continue;
			}
			seen.push_back({twin_tile, left, top});

			// Adjacent outer rim cell holding a slope of the same height class.
			int adj_x = left;
			int adj_y = top;
			if (is_full) {
				if (twin_piece == 0) { adj_x = left - 1; adj_y = top + 1; }		// RAMP01 (S, W flank)
				else if (twin_piece == 1) { adj_x = left + 3; adj_y = top + 1; }	// RAMP02 (S, E flank)
				else if (twin_piece == 3) { adj_x = left + 1; adj_y = top - 1; }	// RAMP04 (E, N flank)
				else { adj_x = left + 1; adj_y = top + 3; }							// RAMP03 (E, S flank)
			} else {
				if (twin_piece == 2) { adj_x = left - 1; adj_y = top; }				// HRAMP03 (S, W flank)
				else if (twin_piece == 3) { adj_x = left + 2; adj_y = top; }		// HRAMP04 (S, E flank)
				else if (twin_piece == 0) { adj_x = left; adj_y = top - 1; }		// HRAMP01 (E, N flank)
				else { adj_x = left; adj_y = top + 2; }								// HRAMP02 (E, S flank)
			}
			Stock const want_stock = is_full ? Stock::FULL : Stock::HALF;
			RMGSlopes::Spot const & beside = ground.Seen(adj_x, adj_y);
			if (beside.Face != want_stock || beside.Kind == SlopeKind::NONE) {
				continue;
			}
			int const flank_piece = HalfCliff::Flank_For_Twin(beside.Kind, is_full, twin_piece);
			if (flank_piece < 0) {
				continue;
			}
			int const first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SLOPE_FLANKS].FirstTile;
			int flank_tile = first + flank_piece;
			if (RandomMapGen.SeedData.Biome == BIOME_BADLANDS && !Is_Flank_Loaded(flank_tile, ttype, timg)) {
				flank_tile = first + HalfCliff::Flank_For_Twin(SlopeKind::ROCK, is_full, twin_piece);
			}
			if (!Is_Flank_Loaded(flank_tile, ttype, timg)) {
				continue;
			}
			bool all_rock_present = true;
			int const total = ttype->Width * ttype->Height;
			for (int sub = 0; sub < total && all_rock_present; sub++) {
				if (timg->Fetch_Record_Pointer_Unsafe(sub) == nullptr) {
					continue;
				}
				if (ttype->Land_Type(sub) != LAND_ROCK) {
					continue;
				}
				Cell const c(left + sub % ttype->Width, top + sub / ttype->Width);
				all_rock_present = My_In_Radar(c) && (int)Map[c].ITType == twin_tile && Map[c].SubTile == sub;
			}
			if (!all_rock_present) {
				continue;
			}
			SlopeRunSnapshot * run = NULL;
			if (record_runs) {
				SlopeRuns.push_back(SlopeRunSnapshot());
				run = &SlopeRuns.back();
			}
			for (int sub = 0; sub < total; sub++) {
				if (timg->Fetch_Record_Pointer_Unsafe(sub) == nullptr) {
					continue;
				}
				Cell const c(left + sub % ttype->Width, top + sub / ttype->Width);
				if (!My_In_Radar(c) || (int)Map[c].ITType != twin_tile || Map[c].SubTile != sub) {
					continue;
				}
				Snapshot_Cell(run, c);
				Map[c].ITType = (IsometricTileType)flank_tile;
			}
			if (record_runs && run->Cells.empty()) {
				SlopeRuns.pop_back();
			} else {
				swapped++;
			}
		}
	}
	return(swapped);
}

}


/*
 * Turns parts of the cliffs of a finished map into stepped escarpments and into slopes with their feet. A theater without the slope
 * sets keeps its map; one without the step sets gets slopes alone. A kind of slope whose sets are not all there is left out.
 */
void RMG_Lay_Slopes(unsigned terrain_seed)
{
	SlopeRuns.clear();
	if (Session.IsWDT) {
		return;
	}
	Kinds const kinds = Loaded_Kinds();
	if (kinds.Full == 0 && kinds.Half == 0) {
		return;
	}
	bool const record_runs = Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT;
	bool const badlands = RandomMapGen.SeedData.Biome == BIOME_BADLANDS;
	bool const allow_openings = badlands || (record_runs && Scen != nullptr && Scen->Theater == THEATER_PACIFICNW);
	Stream = Random2Class(terrain_seed ^ 0x534C4F50u);
	RMGSlopes::Ground ground;
	Read_Ground(ground, allow_openings);

	// Lay landslides on asymmetric maps before stepped escarpments run Keep_Off and consume straight cliffs.
	std::vector<RMGSlopes::LaidCell> laid;
	std::vector<RMGSlopes::SlidePiece> const pieces = Loaded_Slides(kinds);
	std::vector<RMGSlopes::LaidSlide> slides;
	std::vector<int> felled;
	std::vector<std::size_t> slide_laid_ends;
	std::vector<std::size_t> slide_felled_ends;
	if (!pieces.empty() && ground.Copies() == 1) {
		Stream = Random2Class(terrain_seed ^ 0x534C4944u);
		int const wanted = RMGSlopes::Slides_Wanted(Map.PlayRect.Width + Map.PlayRect.Height, Roll);
		slides = RMGSlopes::Lay_Slides(ground, pieces, wanted, laid, felled, Roll, &slide_laid_ends, &slide_felled_ends);
		Stream = Random2Class(terrain_seed ^ 0x534C4F50u);
		for (RMGSlopes::LaidSlide const & slide : slides) {
			RMGSlopes::SlidePiece const & piece = pieces[(std::size_t)slide.Which];
			for (int along = 0; along < piece.Length(); along++) {
				for (int row = 0; row < HalfCliff::SLIDE_ROWS; row++) {
					if (piece.At(along, row) == RMGSlopes::SlideCell::NONE) continue;
					int const x = slide.X + (piece.IsEast ? row : along);
					int const y = slide.Y + (piece.IsEast ? along : row);
					if (ground.Is_Inside(x, y)) ground.At(x, y).IsFirm = true;
				}
			}
		}
		for (RMGSlopes::LaidCell const & cell : laid) {
			if (ground.Is_Inside(cell.X, cell.Y)) ground.At(cell.X, cell.Y).IsFirm = true;
		}
		for (RMGSlopes::Spot & spot : ground.Spots) {
			if (spot.IsFixedFoot) spot.IsFirm = true;
		}
	}
	std::size_t const slide_laid_count = laid.size();

	RMGSteps::Count bands[2];
	std::vector<RMGSteps::LaidCell> steps;
	std::vector<std::size_t> step_run_ends;
	bool has_steps = (kinds.Full & kinds.Half & RMGSlopes::ROCK_ALONE) != 0 && IsometricTileTypeClass::HalfCliffSetCount >= RMGSlopes::PIECES && Are_Steps_Whole();
	if (has_steps) {
		Shelves const shelves;
		has_steps = shelves.Is_Whole();
		if (has_steps) {
			RMGSteps::Keep_Off(ground);
			Stream = Random2Class(terrain_seed ^ 0x53544550u);
			unsigned const tails = Loaded_Tails();
			bands[0] = RMGSteps::Lay_Bands(ground, Stock::FULL, steps, Roll, tails, &step_run_ends);
			bands[1] = RMGSteps::Lay_Bands(ground, Stock::HALF, steps, Roll, tails, &step_run_ends);
			Lay_Steps(steps, shelves, step_run_ends, record_runs);
			for (RMGSteps::LaidCell const & cell : steps) {
				ground.At(cell.X, cell.Y).Tree = 0;
			}
			Stream = Random2Class(terrain_seed ^ 0x534C4F50u);
		}
	}

	RMGSlopes::Count within;
	RMGSlopes::Count counts[2];
	std::vector<RMGSlopes::Foot> feet;
	std::vector<std::size_t> slope_run_ends;
	std::vector<PlacedBreakable> breakables;
	std::size_t const breakable_laid_start = laid.size();
	if (allow_openings) {
		std::vector<LoadedBreakableKind> const bkinds = Loaded_Breakable_Kinds(kinds, ground.Copies() > 1);
		if (!bkinds.empty()) {
			breakables = Place_Breakable_Slopes(ground, terrain_seed, bkinds, laid, slope_run_ends);
		}
	}
	std::size_t const breakable_laid_end = laid.size();
	if (!steps.empty()) {
		// Fallen rock before parts of the faces the escarpments keep.
		within = RMGSlopes::Lay_Slopes(ground, Stock::HALF, laid, Roll, RMGSlopes::SHARE_WITHIN, true, RMGSlopes::ROCK_ALONE, &slope_run_ends, allow_openings);
		RMGSteps::Close_Bands(ground);
	}
	bool const has_kinds = ((kinds.Full | kinds.Half) & ~RMGSlopes::ROCK_ALONE) != 0;
	// BAND/HBAND occupy the pale-gravel slots. Lay_Slopes splits long straights for the eight tapered ends.
	int const share = badlands ? 26 : has_kinds ? (has_steps ? RMGSlopes::SHARE_KINDS_BESIDE : RMGSlopes::SHARE_KINDS) : has_steps ? RMGSlopes::SHARE_BESIDE : RMGSlopes::SHARE;
	for (int half = 0; half < 2; half++) {
		unsigned const own = half == 0 ? kinds.Full : kinds.Half;
		if (own != 0) {
			counts[half] = RMGSlopes::Lay_Slopes(ground, half == 0 ? Stock::FULL : Stock::HALF, laid, Roll, share, false, own, &slope_run_ends, allow_openings);
		}
	}
	if (kinds.Feet != 0) {
		for (Stock const set : {Stock::FULL, Stock::HALF}) {
			std::vector<RMGSlopes::Foot> const part = RMGSlopes::Lay_Feet(ground, set, Roll, kinds.Feet);
			feet.insert(feet.end(), part.begin(), part.end());
		}
	}

	// Stamp landslides (each with its felled trees and forest flanks as one rollbackable run).
	if (record_runs && !slides.empty()) {
		std::size_t prev_laid = 0;
		std::size_t prev_felled = 0;
		for (std::size_t s = 0; s < slides.size(); s++) {
			SlopeRuns.push_back(SlopeRunSnapshot());
			SlopeRunSnapshot * run = &SlopeRuns.back();
			run->NeedsLatMend = true;
			std::size_t const end_felled = s < slide_felled_ends.size() ? slide_felled_ends[s] : felled.size();
			for (std::size_t i = prev_felled; i < end_felled; i++) {
				Cell const at(felled[i] % ground.Width, felled[i] / ground.Width);
				Snapshot_Cell(run, at);
				Clear_Ground(Map[at]);
			}
			prev_felled = end_felled;
			Lay_Slide(slides[s], pieces[(std::size_t)slides[s].Which], run);
			std::size_t const end_laid = s < slide_laid_ends.size() ? slide_laid_ends[s] : slide_laid_count;
			for (std::size_t i = prev_laid; i < end_laid; i++) {
				Snapshot_Cell(run, Cell(laid[i].X, laid[i].Y));
				Lay_Cell(laid[i]);
			}
			prev_laid = end_laid;
		}
	} else {
		for (int const cell : felled) {
			Clear_Ground(Map[Cell(cell % ground.Width, cell / ground.Width)]);
		}
		for (RMGSlopes::LaidSlide const & slide : slides) {
			Lay_Slide(slide, pieces[(std::size_t)slide.Which]);
		}
		for (std::size_t i = 0; i < slide_laid_count; i++) {
			Lay_Cell(laid[i]);
		}
	}

	// Stamp collapsible slopes and their wrapping runs first (one rollbackable run per symmetry group).
	if (!breakables.empty()) {
		if (record_runs) {
			std::size_t prev = breakable_laid_start;
			std::size_t b_idx = 0;
			int const copies = std::max(1, ground.Copies());
			for (std::size_t const end : slope_run_ends) {
				if (end <= breakable_laid_start || end > breakable_laid_end) {
					continue;
				}
				SlopeRuns.push_back(SlopeRunSnapshot());
				SlopeRunSnapshot * run = &SlopeRuns.back();
				run->NeedsNeighborhoodRecalc = true;
				run->NeedsLatMend = true;
				for (std::size_t i = prev; i < end; i++) {
					Snapshot_Cell(run, Cell(laid[i].X, laid[i].Y));
					Lay_Cell(laid[i]);
				}
				for (int c = 0; c < copies && b_idx < breakables.size(); c++, b_idx++) {
					Lay_Breakable_Piece(breakables[b_idx], run);
				}
				prev = end;
			}
		} else {
			for (std::size_t i = breakable_laid_start; i < breakable_laid_end; i++) {
				Lay_Cell(laid[i]);
			}
			for (PlacedBreakable const & pb : breakables) {
				Lay_Breakable_Piece(pb);
			}
		}
	}

	// Stamp slope runs (each symmetry-grouped slope run recorded as one rollbackable run).
	if (record_runs && breakable_laid_end < laid.size()) {
		std::size_t prev = breakable_laid_end;
		for (std::size_t const end : slope_run_ends) {
			if (end <= prev) continue;
			SlopeRuns.push_back(SlopeRunSnapshot());
			SlopeRunSnapshot * run = &SlopeRuns.back();
			for (std::size_t i = prev; i < end && i < laid.size(); i++) {
				Snapshot_Cell(run, Cell(laid[i].X, laid[i].Y));
				Lay_Cell(laid[i]);
			}
			prev = end;
		}
		if (prev < laid.size()) {
			SlopeRuns.push_back(SlopeRunSnapshot());
			SlopeRunSnapshot * run = &SlopeRuns.back();
			for (std::size_t i = prev; i < laid.size(); i++) {
				Snapshot_Cell(run, Cell(laid[i].X, laid[i].Y));
				Lay_Cell(laid[i]);
			}
		}
	} else {
		for (std::size_t i = breakable_laid_end; i < laid.size(); i++) {
			Lay_Cell(laid[i]);
		}
	}

	int const flanks_swapped = allow_openings ? Swap_Slope_Flanks(ground, record_runs) : 0;

	// Stamp feet, grouped by connected + symmetry-orbit strips so rollback preserves symmetry.
	if (record_runs && !feet.empty()) {
		std::vector<unsigned char> visited(feet.size(), 0);
		for (std::size_t start = 0; start < feet.size(); start++) {
			if (visited[start] != 0) continue;
			std::vector<std::size_t> group(1, start);
			visited[start] = 1;
			for (std::size_t q = 0; q < group.size(); q++) {
				RMGSlopes::Foot const & cur = feet[group[q]];
				for (std::size_t other = 0; other < feet.size(); other++) {
					if (visited[other] != 0) continue;
					RMGSlopes::Foot const & cand = feet[other];
					bool related = std::abs(cand.X - cur.X) <= 2 && std::abs(cand.Y - cur.Y) <= 2;
					for (int copy = 1; copy < ground.Copies() && !related; copy++) {
						RMGSymmetry::Point const cp = ground.Copy_Of(cur.X, cur.Y, copy);
						if (std::abs(cand.X - cp.X) <= 2 && std::abs(cand.Y - cp.Y) <= 2) {
							related = true;
						}
					}
					if (related) {
						visited[other] = 1;
						group.push_back(other);
					}
				}
			}
			SlopeRuns.push_back(SlopeRunSnapshot());
			SlopeRunSnapshot * run = &SlopeRuns.back();
			run->NeedsLatMend = true;
			for (std::size_t const idx : group) {
				Lay_Foot(feet[idx], run);
			}
		}
	} else {
		for (RMGSlopes::Foot const & foot : feet) {
			Lay_Foot(foot);
		}
	}

	int faces[HalfCliff::SLOPE_KINDS] = {};
	for (RMGSlopes::LaidCell const & cell : laid) {
		faces[static_cast<int>(cell.Kind)] += cell.IsSlope ? 1 : 0;
	}
	int trees = 0;
	if (faces[static_cast<int>(SlopeKind::FOREST)] > 0 || !slides.empty()) {
		SlopeRunSnapshot * forest_run = NULL;
		if (record_runs) {
			SlopeRuns.push_back(SlopeRunSnapshot());
			forest_run = &SlopeRuns.back();
		}
		trees = Plant_Forest(ground, terrain_seed, forest_run);
		if (record_runs && forest_run->PlantedTrees.empty() && forest_run->Cells.empty()) {
			SlopeRuns.pop_back();
		}
	}
	if (!laid.empty() || !steps.empty() || !breakables.empty() || flanks_swapped > 0) {
		RMG_Renew_Half_Cliffs();
	}
	if (!feet.empty() || !steps.empty() || !slides.empty() || !breakables.empty() || trees > 0) {
		Map.Zone_Reset();
	}
	if (allow_openings && (!breakables.empty() || flanks_swapped > 0)) {
		DebugString("[SLOPES] %d collapsible slope(s), %d ramp flank(s) swapped\n", (int)breakables.size(), flanks_swapped);
	}
	DebugString("[SLOPES] %d full slopes on %d of %d cells of cliff, %d half slopes on %d of %d; %d feet\n",
		counts[0].Runs, counts[0].Faces, counts[0].All, counts[1].Runs, counts[1].Faces, counts[1].All, (int)feet.size());
	if (has_kinds) {
		DebugString("[SLOPES] cells of rock %d, gravel %d, pale gravel %d, forest %d, plants %d; %d landslides, %d trees felled, %d planted\n",
			faces[static_cast<int>(SlopeKind::ROCK)], faces[static_cast<int>(SlopeKind::GRAVEL)], faces[static_cast<int>(SlopeKind::PALE_GRAVEL)],
			faces[static_cast<int>(SlopeKind::FOREST)], faces[static_cast<int>(SlopeKind::GROWTH)], (int)slides.size(), (int)felled.size(), trees);
		for (RMGSlopes::LaidSlide const & slide : slides) {
			DebugString("[SLOPES] landslide tile %d at %d,%d\n", HalfCliff::FURTHER_SETS[pieces[(std::size_t)slide.Which].Further()].FirstTile + pieces[(std::size_t)slide.Which].Piece, slide.X, slide.Y);
		}
	}
	if (has_steps) {
		DebugString("[STEPS] %d full bands on %d cells of cliff, room for one on %d of %d; %d half bands on %d, room on %d of %d; %d cells of ground, %d slopes on %d of %d cells of face\n",
			bands[0].Bands, bands[0].Faces, bands[0].Room, bands[0].All, bands[1].Bands, bands[1].Faces, bands[1].Room, bands[1].All,
			bands[0].Taken + bands[1].Taken, within.Runs, within.Faces, within.All);
	}
}


bool RMG_Rollback_Last_Slope_Run(void)
{
	if (SlopeRuns.empty()) {
		return(false);
	}
	SlopeRunSnapshot run = std::move(SlopeRuns.back());
	SlopeRuns.pop_back();

	for (Cell const & at : run.PlantedTrees) {
		if (!My_In_Radar(at)) continue;
		CellClass & cell = Map[at];
		for (ObjectClass * object = cell.Cell_Occupier(); object != NULL;) {
			ObjectClass * const next = object->Next;
			if (object->RTTI == RTTI_TERRAIN) {
				delete object;
			}
			object = next;
		}
	}

	ScenarioInit++;
	for (CellSnapshot const & snap : run.Cells) {
		if (!My_In_Radar(snap.At)) continue;
		CellClass & cell = Map[snap.At];
		for (ObjectClass * object = cell.Cell_Occupier(); object != NULL;) {
			ObjectClass * const next = object->Next;
			if (object->RTTI == RTTI_TERRAIN) {
				delete object;
			}
			object = next;
		}
		cell.ITType = snap.Tile;
		cell.SubTile = snap.SubTile;
		cell.Height = snap.Height;
		cell.Ramp = snap.Ramp;
		cell.Overlay = snap.Overlay;
		cell.OverlayData = snap.OverlayData;
		cell.Smudge = snap.Smudge;
		cell.SmudgeData = snap.SmudgeData;
		for (TerrainType const type : snap.Terrains) {
			if (type != TERRAIN_NONE && type < TerrainTypes.Count()) {
				new TerrainClass(TerrainTypes[type], snap.At);
			}
		}
	}
	ScenarioInit--;

	int const radius = run.NeedsNeighborhoodRecalc ? 2 : 1;
	for (CellSnapshot const & snap : run.Cells) {
		for (int dy = -radius; dy <= radius; dy++) {
			for (int dx = -radius; dx <= radius; dx++) {
				Cell const c(snap.At.X + dx, snap.At.Y + dy);
				if (My_In_Radar(c)) {
					Map[c].Recalc_Attributes();
				}
			}
		}
	}
	for (Cell const & at : run.PlantedTrees) {
		if (My_In_Radar(at)) {
			Map[at].Recalc_Attributes();
		}
	}
	if (run.NeedsLatMend) {
		for (CellSnapshot const & snap : run.Cells) {
			Mend_Beside(snap.At);
		}
	}
	Map.Zone_Reset();
	return(true);
}


void RMG_Clear_Slope_Snapshots(void)
{
	SlopeRuns.clear();
	SlopeRuns.shrink_to_fit();
}
