/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's last look for bare places: reads the finished ground into the grid of rmgholes.h, and
// writes back the cells that were mended.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "building.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "isotype.h"
#include "mapdigest.h"
#include "narrowhigh.h"
#include "rmgholes.h"
#include "rmgramps.h"
#include "rmgsymmetry.h"
#include "scenario.h"
#include "terrain.h"
#include "terrtype.h"

#include "isotype.hh"
#include "overlay.hh"
#include "ramp.hh"

#include <algorithm>
#include <memory>
#include <utility>
#include <vector>


RMGHoleReport RMGHoleCount;
std::vector<RMGBankCell> RMGBankCells;

namespace {

using RMGHoles::Ground;

int const FIXED_ROUND_START = 4;		// Cells round a start whose ground stays as it is.
int const CRYSTAL_CLIFF_TILES = 6;
int const SLOPE_SET_TILES = 10;
int const FIELD_ROCKS = 5;

struct Level
{
	int Height = 0;
	int Ramp = 0;
	int Tile = 0;
	unsigned char Sub = 0;
};

// The ground before its hills, by the cells of a square GridSide wide.
std::vector<Level> Levels;
int GridSide = 0;

// Over the tile pictures the last search read. Logs of players whose maps came out different show whether their tile files are.
unsigned PictureSum = 0;


bool Is_In_Set(int tile, int first, int count)
{
	return(first >= 0 && tile >= first && tile < first + count);
}


int Tile_Of(CellClass const & cell)
{
	return(cell.ITType == ISOTILE_NONE ? (int)ISOTILE_CLEAR : (int)cell.ITType);
}


IsoTileSet const * Art_Of(int tile)
{
	if (tile < 0 || tile >= IsometricTileTypes.Count()) {
		return(NULL);
	}
	return((IsoTileSet const *)IsometricTileTypes[tile]->Get_Image_Data());
}


IsoTileRecord const * Record_Of(int tile, int sub)
{
	IsoTileSet const * art = Art_Of(tile);
	return(art != NULL && sub >= 0 && sub < art->Tile_Count() ? art->Record(sub) : NULL);
}


/*
 * Where a tile's tall picture lies, and the stretches of rows it fills in each column. Index 0 is see-through.
 */
RMGHoles::Picture Picture_Of(IsoTileRecord const * record)
{
	RMGHoles::Picture picture;
	if (record == NULL || !record->IsHasExtraData || record->ExtraOffset <= 0 || record->ExtraWidth <= 0 || record->ExtraHeight <= 0) {
		return(picture);
	}
	picture.X = (short)(record->ExtraX - record->X);
	picture.Y = (short)(record->ExtraY - record->Y);
	picture.W = (short)record->ExtraWidth;
	picture.H = (short)record->ExtraHeight;
	picture.Runs.resize(picture.W);
	unsigned char const * pixels = (unsigned char const *)record + record->ExtraOffset;
	PictureSum += MapDigest::Fnv1a(pixels, (size_t)picture.W * picture.H);
	for (int x = 0; x < picture.W; x++) {
		for (int y = 0; y < picture.H; y++) {
			if (pixels[y * picture.W + x] == 0) {
				continue;
			}
			if (y == 0 || pixels[(y - 1) * picture.W + x] == 0) {
				picture.Runs[x].push_back({(short)y, (short)y});
			} else {
				picture.Runs[x].back().second = (short)y;
			}
		}
	}
	return(picture);
}


/*
 * A piece of a mountain, a creek, a wall and the like: laid as a whole, so none of it can go for a piece of rock.
 */
bool Is_Of_A_Whole(int tile)
{
	typedef IsometricTileTypeClass Set;
	return(Is_In_Set(tile, Set::MountainSet, Set::MountainCount) || Set::Further_Set((IsometricTileType)tile) >= 0 || Set::Plain_Twin((IsometricTileType)tile) != tile);
}


bool Is_Plain(int tile)
{
	typedef IsometricTileTypeClass Set;
	return(tile == ISOTILE_CLEAR || tile == Set::RoughTile || tile == Set::SandTile || tile == Set::GreenTile
		|| (Set::CrystalTile >= 0 && tile == Set::CrystalTile) || (Set::BlueMoldTile >= 0 && tile == Set::BlueMoldTile)
		|| Is_In_Set(tile, Set::ClearToRoughLat, 16) || Is_In_Set(tile, Set::ClearToSandLat, 16) || Is_In_Set(tile, Set::ClearToGreenLat, 16)
		|| Is_In_Set(tile, Set::ClearToCrystalLat, 16) || Is_In_Set(tile, Set::ClearToBlueMoldLat, 16)
		|| Is_In_Set(tile, Set::RampStart, RAMP_BASE_COUNT) || Is_In_Set(tile, Set::RampSmooth, RAMP_SMOOTH_COUNT)
		|| Is_In_Set(tile, Set::RoughGround, 10));
}


/*
 * The level at the foot of a way up, found by walking down it. Follows curved ramps down their lane cells too.
 */
int Foot_Of_Way(int x, int y)
{
	static int const _down[4][2] = { {-1, 0}, {0, -1}, {1, 0}, {0, 1} };
	Level here = Levels[y * GridSide + x];
	if (IsometricTileTypeClass::Further_Set((IsometricTileType)here.Tile) == HalfCliff::FURTHER_CURVED_RAMPS) {
		int const piece = here.Tile - HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CURVED_RAMPS].FirstTile;
		return(RMGRamps::Walk_To_Foot_Height(piece, here.Sub, here.Height));
	}
	for (int step = 0; step < 8 && here.Ramp >= 1 && here.Ramp <= 4; step++) {
		x += _down[here.Ramp - 1][0];
		y += _down[here.Ramp - 1][1];
		if (x < 0 || y < 0 || x >= GridSide || y >= GridSide || !My_In_Radar(Cell(x, y))) {
			break;
		}
		Level const next = Levels[y * GridSide + x];
		if (IsometricTileTypeClass::Further_Set((IsometricTileType)next.Tile) == HalfCliff::FURTHER_CURVED_RAMPS) {
			int const piece = next.Tile - HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CURVED_RAMPS].FirstTile;
			return(RMGRamps::Walk_To_Foot_Height(piece, next.Sub, next.Height));
		}
		if (abs(next.Height - here.Height) > 1) {
			break;
		}
		here = next;
	}
	return(here.Height);
}


void Read_Spot(RMGHoles::Spot & spot, CellClass const & cell)
{
	int const x = cell.CellID.X;
	int const y = cell.CellID.Y;
	Level const & before = Levels[y * GridSide + x];

	spot.Tile = Tile_Of(cell);
	spot.Sub = cell.SubTile;
	spot.Height = cell.Height;
	spot.Ramp = cell.Ramp;

	IsoTileRecord const * record = Record_Of(spot.Tile, spot.Sub);
	int const rise = record != NULL ? record->Height : 0;
	spot.Base = (short)(before.Height - rise);
	if (Is_In_Set(spot.Tile, IsometricTileTypeClass::CliffSet, CLIFF_COUNT) || Is_In_Set(spot.Tile, IsometricTileTypeClass::CrystalCliff, CRYSTAL_CLIFF_TILES)) {
		spot.What = Ground::ROCK;
	} else if (Is_In_Set(spot.Tile, IsometricTileTypeClass::SlopeSetPieces, SLOPE_SET_TILES)) {
		spot.What = Ground::SLOPE;
	} else if (IsometricTileTypeClass::Further_Set((IsometricTileType)before.Tile) == HalfCliff::FURTHER_CURVED_RAMPS
		&& RMGRamps::Is_Lane_Cell(before.Tile - HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CURVED_RAMPS].FirstTile, before.Sub)) {
		spot.What = Ground::SLOPE;
		spot.Base = (short)Foot_Of_Way(x, y);
	} else if (before.Ramp != RAMP_NONE) {
		spot.What = Ground::SLOPE;
		spot.Base = (short)Foot_Of_Way(x, y);
	} else {
		spot.What = Is_Plain(spot.Tile) ? Ground::PLAIN : Ground::KEPT;
	}

	LandType const land = record != NULL ? IsometricTileTypes[spot.Tile]->Land_Type(spot.Sub) : LAND_CLEAR;
	bool const low_bridge = Overlay_Is_Any_Low_Bridge(cell.Overlay);
	bool const building = cell.Cell_Building() != NULL;
	spot.Walk = low_bridge || (land != LAND_ROCK && land != LAND_WATER && spot.What != Ground::ROCK && !building);

	// Of an elevated bridge the solid end and the road behind it; the rest of the piece goes down to the ground below.
	NarrowHigh::PieceType const piece = NarrowHigh::Piece(cell);
	spot.Holds = low_bridge || building || piece == NarrowHigh::PIECE_ROAD
		|| (piece != NarrowHigh::PIECE_NONE && piece != NarrowHigh::PIECE_PIER_EW && piece != NarrowHigh::PIECE_PIER_NS && rise >= RMGHoles::CLIFF);

	TerrainClass const * tree = cell.Cell_Solid_Terrain();
	bool const loose = cell.Tiberium_Type_Here() != TIBERIUM_NONE || (cell.Overlay >= OVERLAY_SAND_ROCK_01 && cell.Overlay < OVERLAY_SAND_ROCK_01 + FIELD_ROCKS)
		|| (cell.Overlay >= OVERLAY_CLEAR_ROCK_01 && cell.Overlay < OVERLAY_CLEAR_ROCK_01 + FIELD_ROCKS);
	spot.Whole = Is_Of_A_Whole(spot.Tile);
	spot.Fixed = cell.IsUnderBridge || cell.IsBridgeDeck || building || spot.Whole || (cell.Overlay != OVERLAY_NONE && !loose);
	spot.Stands = cell.IsWaypoint || (tree != NULL && tree->Class->IsTiberiumSpawn) || (cell.Cell_Solid_Occupier() != NULL && tree == NULL);
}


/*
 * What stood on a mended cell goes; it was there for the ground as it had been. Tiberium trees and units stay and go up
 * or down with it.
 */
void Write_Spot(CellClass & cell, RMGHoles::Spot const & spot)
{
	for (ObjectClass * object = cell.Cell_Occupier(); object != NULL; ) {
		ObjectClass * const next = object->Next;
		if (object->RTTI == RTTI_TERRAIN && (!spot.Stands || Is_Ground_Cover(object))) {
			delete object;
		}
		object = next;
	}
	if (spot.What == Ground::ROCK || spot.Ramp != RAMP_NONE) {
		cell.Overlay = OVERLAY_NONE;
		cell.OverlayData = 0;
		cell.Smudge = SMUDGE_NONE;
		cell.SmudgeData = 0;
	}
	cell.ITType = (IsometricTileType)spot.Tile;
	cell.SubTile = (unsigned char)spot.Sub;
	cell.Height = (char)spot.Height;
	cell.Ramp = spot.Ramp;
	if (spot.Stands) {
		std::vector<ObjectClass *> standing;
		for (ObjectClass * object = cell.Cell_Occupier(); object != NULL; object = object->Next) {
			standing.push_back(object);
		}
		for (ObjectClass * object : standing) {
			object->Set_Height(Map.Get_Height_GL(object->Center_Coord()));
		}
	}
}


/*
 * The head of a narrow bridge was stamped over the edge of its bank. Where that left a hole the bank's own cells come back.
 */
void Put_Banks_Back(RMGHoles::Grid & grid, std::vector<RMGHoles::Hole> const & holes, std::vector<Cell> & changed)
{
	int const reach = 2;
	for (RMGBankCell const & bank : RMGBankCells) {
		bool const bare = std::any_of(holes.begin(), holes.end(), [&](RMGHoles::Hole const & hole) {
			return(std::any_of(hole.Cells.begin(), hole.Cells.end(), [&](RMGHoles::Point at) {
				return(abs(at.X - bank.At.X) <= reach && abs(at.Y - bank.At.Y) <= reach);
			}));
		});
		CellClass & cell = Map[bank.At];
		if (!bare || cell.Cell_Occupier() != NULL) {
			continue;
		}
		cell.ITType = bank.Tile;
		cell.SubTile = bank.SubTile;
		cell.Height = bank.Height;
		cell.Ramp = bank.Ramp;
		Levels[bank.At.Y * GridSide + bank.At.X] = Level{cell.Height, cell.Ramp, Tile_Of(cell), cell.SubTile};
		RMGHoles::Spot & spot = grid.At(bank.At.X, bank.At.Y);
		spot = RMGHoles::Spot();
		Read_Spot(spot, cell);
		changed.push_back(bank.At);
	}
}

}


void RMG_Remember_Levels(void)
{
	GridSide = std::min((int)MapCellStride, Map.PlayRect.Width + Map.PlayRect.Height + 2);
	Levels.assign((size_t)GridSide * GridSide, Level());
	for (int y = 0; y < GridSide; y++) {
		for (int x = 0; x < GridSide; x++) {
			if (My_In_Radar(Cell(x, y))) {
				CellClass const & cell = Map[Cell(x, y)];
				Levels[y * GridSide + x] = Level{cell.Height, cell.Ramp, Tile_Of(cell), cell.SubTile};
			}
		}
	}
}


/*
 * Finds the bare places of the finished map and mends them. It draws no random numbers and touches a map without holes
 * nowhere, so such a map is the one it was without this pass.
 */
void RMG_Mend_Holes(void)
{
	if (Levels.empty()) {
		return;
	}

	RMGHoles::Grid grid;
	grid.Set_Size(GridSide, GridSide);
	for (int y = 0; y < GridSide; y++) {
		for (int x = 0; x < GridSide; x++) {
			if (My_In_Radar(Cell(x, y))) {
				Read_Spot(grid.At(x, y), Map[Cell(x, y)]);
			}
		}
	}

	RMGHoles::Tiles tiles;
	tiles.CliffFirst = IsometricTileTypeClass::CliffSet;
	tiles.SlopeFirst = IsometricTileTypeClass::RampStart;
	std::vector<std::vector<std::unique_ptr<RMGHoles::Picture>>> pictures(IsometricTileTypes.Count());
	RMGHoles::Picture const no_picture;
	PictureSum = 0;
	tiles.Tall = [&](int tile, int sub) -> RMGHoles::Picture const & {
		if (tile < 0 || tile >= (int)pictures.size() || sub < 0) {
			return(no_picture);
		}
		if (sub >= (int)pictures[tile].size()) {
			pictures[tile].resize(sub + 1);
		}
		std::unique_ptr<RMGHoles::Picture> & picture = pictures[tile][sub];
		if (picture == NULL) {
			picture = std::make_unique<RMGHoles::Picture>(Picture_Of(Record_Of(tile, sub)));
		}
		return(*picture);
	};
	tiles.Rise = [](int tile, int sub) { IsoTileRecord const * record = Record_Of(tile, sub); return(record != NULL ? (int)record->Height : 0); };
	tiles.Has = [](int tile, int sub) { return(Record_Of(tile, sub) != NULL); };
	tiles.Width = [](int tile) { IsoTileSet const * art = Art_Of(tile); return(art != NULL ? art->Map_Width() : 1); };

	// The two outermost half columns hold only every other cell, so the map's edge is jagged there by nature.
	RMGHoles::Mender mender(grid, tiles, 2 - Map.PlayRect.Width, Map.PlayRect.Width - 1);
	mender.Mode = (RMGSymmetry::Mode)RMGSymmetry::Clamp_Mode(RandomMapGen.SeedData.Symmetry);
	mender.CenterSum = RMGSymmetry::Center_Sum(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight, Map.LocalRect.X, Map.LocalRect.Y);
	for (int index = 0; index < RandomMapGen.SeedData.Start_Count(); index++) {
		if (!Scen->Is_Valid_Waypoint((WAYPOINT)index)) {
			continue;
		}
		Cell const start = Scen->Get_Waypoint_Cell((WAYPOINT)index);
		mender.Starts.push_back(RMGHoles::Point{start.X, start.Y});
		for (int y = std::max(0, start.Y - FIXED_ROUND_START); y <= std::min(GridSide - 1, start.Y + FIXED_ROUND_START); y++) {
			for (int x = std::max(0, start.X - FIXED_ROUND_START); x <= std::min(GridSide - 1, start.X + FIXED_ROUND_START); x++) {
				grid.At(x, y).Fixed = true;
			}
		}
	}

	for (int y = 0; y < GridSide; y++) {
		for (int x = 0; x < GridSide; x++) {
			NarrowHigh::SpanStruct span;
			if (My_In_Radar(Cell(x, y)) && NarrowHigh::Span_From(Map[Cell(x, y)], span)) {
				mender.Decks.push_back({RMGHoles::Point{span.From.X, span.From.Y}, RMGHoles::Point{span.To.X, span.To.Y}});
			}
		}
	}

	// The ground of the tunnels stays, and under the roofs of their mouths, which are no part of the tiles, there is no hole.
	for (Cell const & cell : RMG_Ground_Of_Tunnels()) {
		if (cell.X < 0 || cell.Y < 0 || cell.X >= GridSide || cell.Y >= GridSide) {
			continue;
		}
		RMGHoles::Spot & spot = grid.At(cell.X, cell.Y);
		spot.Fixed = true;
		RMGGroundStruct ground;
		if (RMG_Ground_Before_Mouth(cell, ground)) {
			spot.Tile = ground.Tile == ISOTILE_NONE ? 0 : (int)ground.Tile;
			spot.Sub = (short)ground.SubTile;
			spot.Height = (short)ground.Height;
			spot.Base = (short)ground.Foot;
			spot.What = ground.IsCliff ? Ground::ROCK : Ground::PLAIN;
		}
	}

	std::vector<RMGHoles::Hole> const holes = mender.Search();
	std::vector<Cell> changed;
	if (!holes.empty()) {
		Put_Banks_Back(grid, holes, changed);
		for (Cell const & at : changed) {
			mender.Renew(at.X, at.Y);
		}
	}
	std::vector<RMGHoles::Spot> const before = grid.Spots;
	RMGHoles::Mender::Result result;
	if (!holes.empty()) {
		result = mender.Run();
		result.Found = (int)holes.size();
		result.Mended = std::max(0, result.Found - result.Left);
	}
	RMGHoleCount = RMGHoleReport{result.Found, result.Mended, result.Left, result.LeftPixels, result.LargestPixels};

	for (int y = 0; y < GridSide; y++) {
		for (int x = 0; x < GridSide; x++) {
			RMGHoles::Spot const & was = before[grid.Index(x, y)];
			RMGHoles::Spot const & now = grid.Look(x, y);
			if (now.Tile != was.Tile || now.Sub != was.Sub || now.Height != was.Height || now.Ramp != was.Ramp) {
				Write_Spot(Map[Cell(x, y)], now);
				changed.push_back(Cell(x, y));
			}
		}
	}
	for (Cell const & at : changed) {
		for (int y = -1; y <= 1; y++) {
			for (int x = -1; x <= 1; x++) {
				Cell const near_cell = at + Cell(x, y);
				if (My_In_Radar(near_cell)) {
					Map[near_cell].Fixup_LAT();
				}
			}
		}
	}

	DebugString("[RMG] holes found=%d mended=%d left=%d left_px=%d largest=%d cells=%d pictures=%08X\n", result.Found, result.Mended, result.Left, result.LeftPixels, result.LargestPixels, (int)changed.size(), PictureSum);
	Levels.clear();
}
