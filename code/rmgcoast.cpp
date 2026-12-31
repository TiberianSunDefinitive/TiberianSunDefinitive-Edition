/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's dry rivers, beaches and swamp pools: puts the rules of rmgcoast.h onto the map.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "rmgcoast.h"
#include "rmgplace.h"
#include "rmgsymmetry.h"
#include "terrain.h"
#include "terrtype.h"

#include "ramp.hh"

#include <algorithm>
#include <climits>
#include <cstdio>
#include <vector>

unsigned int Pick_Random_UInt(unsigned int minval, unsigned int maxval);


namespace {

using RMGCoast::Coast;
using RMGCoast::Landmark;
using RMGCoast::Lie;
using RMGCoast::PoolBox;
using RMGCoast::ShoreCell;
using namespace RMGPlace;

int const STILL_WATER = 9;		// How far a swamp pool may lie from a lake or the sea to count as being by it.

// The dry cells along the lakes and the sea, in the order Split_Shore left them in.
std::vector<ShoreCell> Shores;

// Ground that is spoken for: what the passes before the hills keep clear, and the pieces laid here.
std::vector<unsigned char> Kept;

// The landmarks laid on the beaches, copies counted.
std::vector<Landmark> Landmarks;

struct Tally
{
	int DryCells = 0;
	int BedStones = 0;
	int BedTrees = 0;
	int Stretches = 0;
	int BeachPieces = 0;
	int BeachStones = 0;
	int PoolPlaces = 0;
	int Pools = 0;
	int Refused = 0;		// Would have closed a way.
};
Tally Tallied;


bool Is_In_Range(int tile, int first, int count)
{
	return(first >= 0 && tile >= first && tile < first + count);
}


bool Is_Sand(int tile)
{
	return(tile == IsometricTileTypeClass::SandTile || Is_In_Range(tile, IsometricTileTypeClass::ClearToSandLat, 16));
}


bool Is_Rough(int tile)
{
	return(tile == IsometricTileTypeClass::RoughTile || Is_In_Range(tile, IsometricTileTypeClass::ClearToRoughLat, 16));
}


void Keep_Clear(Cell const & cell)
{
	Kept[Index(cell)] = 1;
	MapRegionClass::CellData::Set_Inviolate(cell);
}


void Lay_Piece(Cell const & at, Piece const & piece)
{
	for (int y = 0; y < piece.Height; y++) {
		for (int x = 0; x < piece.Width; x++) {
			if (piece.At(x, y) != LAND_NONE) {
				Set_Tile(at + Cell(x, y), piece.Tile, IsometricTileTypes[piece.Tile]->SubTile_Index(x, y));
				Keep_Clear(at + Cell(x, y));
			}
		}
	}
}


bool Is_Way_Left_At(Places const & places, Piece const & piece, bool is_all)
{
	for (int i = 0; i < places.Count; i++) {
		if (!Is_Way_Left(places.At[i], piece, is_all)) {
			Tallied.Refused++;
			return(false);
		}
	}
	return(true);
}


WaterBodyType Water_Body(Cell const & cell)
{
	return(MapRegionClass::Get_Cell_Data(cell).WaterBody);
}


bool Is_Still_Shore(Cell const & cell)
{
	return(My_In_Radar(cell) && Map[cell].Is_Tile_Shore() && (Water_Body(cell) == WATER_BODY_LAKE || Water_Body(cell) == WATER_BODY_SEA));
}


bool Is_Bare(CellClass const & ground)
{
	return(ground.Overlay == OVERLAY_NONE || ground.Tiberium_Type_Here() != TIBERIUM_NONE);
}


// Plain level ground a beach may cover. What stands or grows there may stay.
bool Is_Beach_Ground(Cell const & cell)
{
	if (!My_In_Radar(cell)) {
		return(false);
	}
	CellClass const & ground = Map[cell];
	return(ground.Is_Tile_Clear() && ground.Ramp == RAMP_NONE && Is_Bare(ground) && !ground.IsUnderBridge && !ground.IsBridgeDeck);
}


// Level ground with nothing on it, plain or part of a beach.
bool Is_Free(Cell const & cell)
{
	if (!My_In_Radar(cell) || Kept[Index(cell)]) {
		return(false);
	}
	CellClass const & ground = Map[cell];
	return((ground.Is_Tile_Clear() || Is_Sand(ground.ITType) || Is_Rough(ground.ITType)) && ground.Ramp == RAMP_NONE && ground.Overlay == OVERLAY_NONE
		&& ground.Cell_Occupier() == NULL && !ground.IsUnderBridge && !ground.IsBridgeDeck);
}


// Has the theater a second set of beach pieces, behind the one the rules know?
bool Has_Both_Beach_Sets(void)
{
	return(IsometricTileTypeClass::BeachPieceCount == RMGCoast::FIRST_BEACH_PIECES && IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_BEACH] > 0);
}


bool Is_Beach_Piece(IsometricTileType tile)
{
	return(Is_In_Range(tile, IsometricTileTypeClass::BeachPieceSet, IsometricTileTypeClass::BeachPieceCount)
		|| IsometricTileTypeClass::Further_Set(tile) == HalfCliff::FURTHER_BEACH);
}


// Is there room for a piece of the beach set? One cell round it is needed as well, but that may be the shore.
bool Is_Room_On_Beach(Cell const & at, Piece const & piece)
{
	if (!My_In_Radar(at)) {
		return(false);
	}
	int const level = Map[at].Height;
	for (int y = -1; y <= piece.Height; y++) {
		for (int x = -1; x <= piece.Width; x++) {
			Cell const cell = at + Cell(x, y);
			if (!My_In_Radar(cell) || Map[cell].Height != level || Map[cell].Ramp != RAMP_NONE) {
				return(false);
			}
			bool const is_inside = (x >= 0 && y >= 0 && x < piece.Width && y < piece.Height);
			if (is_inside ? !Is_Free(cell) : Is_Beach_Piece(Map[cell].ITType)) {
				return(false);
			}
		}
	}
	return(true);
}


// Which way does the shore beside this cell run? On a symmetric map the water lies on another side of the copies, so none counts as its side.
Lie Find_Lie(Cell const & at)
{
	bool is_north = false;
	bool is_south = false;
	bool is_along_y = false;
	for (int d = 1; d <= 2; d++) {
		is_north = is_north || Is_Still_Shore(at - Cell(0, d));
		is_south = is_south || Is_Still_Shore(at + Cell(0, d));
		is_along_y = is_along_y || Is_Still_Shore(at + Cell(d, 0)) || Is_Still_Shore(at - Cell(d, 0));
	}
	if ((is_north || is_south) == is_along_y) {
		return(Lie::ANY);
	}
	return(is_along_y ? Lie::Y : is_north || RMGSymmetry::Copy_Count(Symmetry()) > 1 ? Lie::X : Lie::SOUTH);
}


// Would a landmark be seen together with one of its own copies?
bool Is_Seen_Twice(int number, Places const & places)
{
	for (int i = 1; i < places.Count; i++) {
		for (int k = 0; k < i; k++) {
			if (Landmark{number, places.At[i].X, places.At[i].Y}.Is_In_View(places.At[k].X, places.At[k].Y)) {
				return(true);
			}
		}
	}
	return(false);
}


bool Lay_Beach_Piece(ShoreCell const & shore)
{
	Cell const at(shore.X, shore.Y);
	bool const has_both = Has_Both_Beach_Sets();
	int const first = IsometricTileTypeClass::BeachPieceCount;
	int const pieces = has_both ? first + IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_BEACH] : first;
	std::vector<int> barred;
	for (Landmark const & other : Landmarks) {
		if (other.Is_In_View(at.X, at.Y)) {
			barred.push_back(other.Piece);
		}
	}
	int const number = RMGCoast::Pick_Beach_Piece(pieces, shore.Kind, Find_Lie(at), Pick_Random_UInt, has_both, barred);
	if (number == RMGCoast::NO_TILE) {
		return(false);
	}
	bool const is_landmark = RMGCoast::Beach_Row(number, has_both).IsLandmark;
	Piece piece;
	if (!Read_Piece(number < first ? IsometricTileTypeClass::BeachPieceSet + number : HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_BEACH].FirstTile + number - first, piece)) {
		return(false);
	}

	std::vector<Cell> anchors;
	for (int y = 0; y < piece.Height; y++) {
		for (int x = 0; x < piece.Width; x++) {
			anchors.push_back(at - Cell(x, y));
		}
	}
	while (!anchors.empty()) {
		int const pick = (int)Pick_Random_UInt(0, (int)anchors.size() - 1);
		Places const places = Find_Places(anchors[pick], piece.Width, piece.Height);
		anchors.erase(anchors.begin() + pick);

		bool is_room = Are_Places_Apart(places, piece.Width, piece.Height) && !(is_landmark && Is_Seen_Twice(number, places));
		for (int i = 0; i < places.Count && is_room; i++) {
			is_room = Is_Room_On_Beach(places.At[i], piece);
		}
		if (!is_room || !Is_Way_Left_At(places, piece, false)) {
			continue;
		}

		for (int i = 0; i < places.Count; i++) {
			// The pieces are drawn for sand, so they get some round them where the coast has none.
			for (int y = -1; y <= piece.Height; y++) {
				for (int x = -1; x <= piece.Width; x++) {
					Cell const cell = places.At[i] + Cell(x, y);
					if (Is_Beach_Ground(cell) || Is_Rough(Map[cell].ITType)) {
						Set_Tile(cell, IsometricTileTypeClass::SandTile, 0);
					}
					Keep_Clear(cell);
				}
			}
			Lay_Piece(places.At[i], piece);
			if (is_landmark) {
				Landmarks.push_back({number, places.At[i].X, places.At[i].Y});
			}
			Tallied.BeachPieces++;
		}
		return(true);
	}
	return(false);
}


// Strews stones over a beach: rock, so none may close a way.
void Strew_Beach_Stones(void)
{
	Piece const rock = Single_Rock();
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell) || !Is_Own_Half(cell)) {
			continue;
		}
		Coast const kind = MapRegionClass::Get_Cell_Data(cell).Beach;
		int const one_in = kind == Coast::STONY ? 7 : kind == Coast::ROCK ? 9 : 0;
		if (one_in == 0 || Pick_Random_UInt(1, one_in) != 1) {
			continue;
		}
		Places const places = Find_Places(cell, 1, 1);
		bool is_free = true;
		for (int i = 0; i < places.Count; i++) {
			is_free = is_free && Is_Free(places.At[i]);
		}
		if (!is_free || !Is_Way_Left_At(places, rock, false)) {
			continue;
		}
		int const variant = (int)Pick_Random_UInt(0, 4);
		for (int i = 0; i < places.Count; i++) {
			CellClass & ground = Map[places.At[i]];
			ground.Overlay = OverlayType((Is_Sand(ground.ITType) ? OVERLAY_SAND_ROCK_01 : OVERLAY_CLEAR_ROCK_01) + variant);
			ground.OverlayData = 0;
			ground.Recalc_Attributes();
			Tallied.BeachStones++;
		}
	}
}


bool Is_Dry_Bed(Cell const & cell)
{
	return(My_In_Radar(cell) && Is_In_Range(Map[cell].ITType, IsometricTileTypeClass::DryRiverSet, WATER_COUNT));
}


// The bed is drawn as blocks of two by two cells; what is left over at its sides gets the single pieces.
int const BED_BLOCKS = 6;
int const BED_STONES = 6;		// The two blocks with stones begin here,
int const BED_SINGLES = 8;		// the single cells here.
int const BED_SINGLE_COUNT = 5;

/*
 * Lays the bed of the dry rivers anew, with a few stones in it that never close it.
 */
void Lay_Dry_Bed(std::vector<Cell> const & bed)
{
	int const first = IsometricTileTypeClass::DryRiverSet;
	auto is_block = [](Cell const & corner) {
		return(Is_Dry_Bed(corner) && Is_Dry_Bed(corner + Cell(1, 0)) && Is_Dry_Bed(corner + Cell(0, 1)) && Is_Dry_Bed(corner + Cell(1, 1)));
	};

	std::vector<unsigned char> is_laid((size_t)MapCellStride * MapCellStride, 0);
	Piece stones[2];
	bool const has_stones = Read_Piece(first + BED_STONES, stones[0]) && Read_Piece(first + BED_STONES + 1, stones[1])
		&& stones[0].Width == 2 && stones[0].Height == 2 && stones[1].Width == 2 && stones[1].Height == 2;
	for (Cell const & cell : bed) {
		if (!has_stones || Pick_Random_UInt(0, 59) != 0 || !Is_Own_Half(cell)) {
			continue;
		}
		Cell const corner(cell.X & ~1, cell.Y & ~1);
		Piece const & piece = stones[Pick_Random_UInt(0, 1)];
		Places const places = Find_Places(corner, 2, 2);
		bool is_room = Are_Places_Apart(places, 2, 2);
		for (int i = 0; i < places.Count && is_room; i++) {
			is_room = is_block(places.At[i]);
			for (int k = 0; k < 4 && is_room; k++) {
				Cell const part = places.At[i] + Cell(k & 1, k >> 1);
				is_room = Map[part].Overlay == OVERLAY_NONE && !is_laid[Index(part)];
			}
		}
		if (!is_room || !Is_Way_Left_At(places, piece, false)) {
			continue;
		}
		for (int i = 0; i < places.Count; i++) {
			for (int k = 0; k < 4; k++) {
				Cell const part = places.At[i] + Cell(k & 1, k >> 1);
				Set_Tile(part, piece.Tile, k);
				is_laid[Index(part)] = 1;
			}
			Tallied.BedStones++;
		}
	}

	for (Cell const & cell : bed) {
		if (is_laid[Index(cell)]) {
			continue;
		}
		Cell const corner(cell.X & ~1, cell.Y & ~1);
		bool is_whole = is_block(corner);
		for (int k = 0; k < 4 && is_whole; k++) {
			is_whole = !is_laid[Index(corner + Cell(k & 1, k >> 1))];
		}
		if (is_whole) {
			int const tile = first + (int)Pick_Random_UInt(0, BED_BLOCKS - 1);
			for (int k = 0; k < 4; k++) {
				Cell const part = corner + Cell(k & 1, k >> 1);
				Set_Tile(part, tile, k);
				is_laid[Index(part)] = 1;
			}
		} else {
			Set_Tile(cell, first + BED_SINGLES + (int)Pick_Random_UInt(0, BED_SINGLE_COUNT - 1), 0);
			is_laid[Index(cell)] = 1;
		}
	}
}


bool Is_Pool_Ground(Cell const & cell)
{
	return(Is_Free(cell) && Map[cell].Is_Tile_Clear() && MapRegionClass::CellData::Is_Not_Inviolate(cell));
}


// Is there level ground for a pool and its copies, away from the starts? A cell round it is needed as well.
bool Is_Room_For_Pool(Places const & places, Piece const & piece, std::vector<Cell> const & starts)
{
	if (!Are_Places_Apart(places, piece.Width, piece.Height)) {
		return(false);
	}
	for (int i = 0; i < places.Count; i++) {
		Cell const & place = places.At[i];
		if (!My_In_Radar(place)) {
			return(false);
		}
		int const level = Map[place].Height;
		for (int y = -1; y <= piece.Height; y++) {
			for (int x = -1; x <= piece.Width; x++) {
				Cell const cell = place + Cell(x, y);
				if (!Is_Pool_Ground(cell) || Map[cell].Height != level) {
					return(false);
				}
				for (Cell const & start : starts) {
					if (std::max(abs(cell.X - start.X), abs(cell.Y - start.Y)) <= RMGCoast::SWAMP_START_DISTANCE) {
						return(false);
					}
				}
			}
		}
	}
	return(true);
}


bool Lay_Pool(Cell const & at, Piece const & piece, std::vector<Cell> const & starts)
{
	Places const places = Find_Places(at, piece.Width, piece.Height);
	if (!Is_Room_For_Pool(places, piece, starts) || !Is_Way_Left_At(places, piece, true)) {
		return(false);
	}
	for (int i = 0; i < places.Count; i++) {
		Lay_Piece(places.At[i], piece);
		Tallied.Pools++;
	}
	return(true);
}


// Turns the ground round the pools of a place and between them to moss, so that they make one wet hollow.
void Soak_Ground(std::vector<PoolBox> const & pools)
{
	if (IsometricTileTypeClass::GreenTile == ISOTILE_INVALID) {
		return;
	}
	int left = INT_MAX;
	int top = INT_MAX;
	int right = INT_MIN;
	int bottom = INT_MIN;
	for (PoolBox const & pool : pools) {
		left = std::min(left, pool.X - RMGCoast::SOAKED_REACH);
		top = std::min(top, pool.Y - RMGCoast::SOAKED_REACH);
		right = std::max(right, pool.X + pool.Width - 1 + RMGCoast::SOAKED_REACH);
		bottom = std::max(bottom, pool.Y + pool.Height - 1 + RMGCoast::SOAKED_REACH);
	}
	for (int y = top; y <= bottom; y++) {
		for (int x = left; x <= right; x++) {
			if (!RMGCoast::Is_Soaked(pools, x, y, Pick_Random_UInt)) {
				continue;
			}
			Places const places = Find_Places(Cell(x, y), 1, 1);
			for (int i = 0; i < places.Count; i++) {
				if (Is_Pool_Ground(places.At[i])) {
					Set_Tile(places.At[i], IsometricTileTypeClass::GreenTile, 0);
				}
			}
		}
	}
}


// A cell up to six away each way. The draws are two statements, as a compiler may take the arguments of a call in any order.
Cell Pick_Near(Cell const & cell)
{
	int const y = (int)Pick_Random_UInt(0, 12) - 6;
	int const x = (int)Pick_Random_UInt(0, 12) - 6;
	return(cell + Cell(x, y));
}


/*
 * Lays the pools of one place, two or three different ones close together, and sows rough and green ground and a wood
 * round them, which grow when Generate_Vegetation walks the map. Unless one pool alone is good enough, a place without
 * room for two gets none.
 */
bool Lay_Swamp(Cell const & centre, std::vector<Piece> const & pieces, std::vector<Cell> const & starts, bool is_one_enough)
{
	int const TRIES = 24;

	int const wanted = std::min(RMGCoast::Swamp_Pools(Pick_Random_UInt), (int)pieces.size());
	std::vector<PoolBox> pools;
	std::vector<int> kinds;
	for (int tries = 0; tries < TRIES && (int)pools.size() < wanted; tries++) {
		int const kind = (int)Pick_Random_UInt(0, (int)pieces.size() - 1);
		if (std::find(kinds.begin(), kinds.end(), kind) != kinds.end()) {
			continue;
		}
		PoolBox pool;
		pool.Width = pieces[kind].Width;
		pool.Height = pieces[kind].Height;
		if (!pools.empty()) {
			RMGCoast::Place_Pool(pools[Pick_Random_UInt(0, (int)pools.size() - 1)], pool, Pick_Random_UInt);
		} else if (tries >= 4) {
			return(false);
		} else {
			pool.X = centre.X - pool.Width / 2;
			pool.Y = centre.Y - pool.Height / 2;
		}
		if (std::all_of(pools.begin(), pools.end(), [&](PoolBox const & other) { return(RMGCoast::Pool_Gap(other, pool) > 0); })
			&& Is_Room_For_Pool(Find_Places(Cell(pool.X, pool.Y), pool.Width, pool.Height), pieces[kind], starts)) {
			pools.push_back(pool);
			kinds.push_back(kind);
		}
	}
	if (pools.empty() || (pools.size() == 1 && !is_one_enough)) {
		return(false);
	}

	std::vector<PoolBox> laid;
	for (std::size_t i = 0; i < pools.size(); i++) {
		if (Lay_Pool(Cell(pools[i].X, pools[i].Y), pieces[kinds[i]], starts)) {
			laid.push_back(pools[i]);
		}
	}
	if (laid.empty()) {
		return(false);
	}
	Soak_Ground(laid);

	for (int n = 0; n < 5 + (int)laid.size(); n++) {
		Cell const spot = Pick_Near(centre);
		if (!Is_Pool_Ground(spot)) {
			continue;
		}
		RMGSymmetry::Point const own = RMGSymmetry::Canonical_Cell({spot.X, spot.Y}, Symmetry_Sum(), Symmetry());
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(Cell(own.X, own.Y));
		if (n % 3 == 0) {
			data.ForestChance = 1.0;
		} else {
			data.GreenTileChance = (n % 3 == 1) ? 1.0 : 0.0;
			data.RoughTileChance = 1.0;
		}
	}
	return(true);
}

}


/*
 * Does the theater hold a dry twin for every shore and water tile?
 */
bool RMG_Has_Dry_River_Tiles(void)
{
	return(IsometricTileTypeClass::DryShoreSet != ISOTILE_INVALID && IsometricTileTypeClass::DryRiverSet != ISOTILE_INVALID);
}


/*
 * Turns the rivers marked dry from water to cobbles, so that everything after this finds ground units can cross.
 * A river that holds anything the dry sets have no twin for keeps its water as a whole.
 */
void RMG_Turn_Dry_Rivers(void)
{
	Tallied = Tally();
	Shores.clear();
	if (!RandomMapGen.Uses_River_Beds() || !RMG_Has_Dry_River_Tiles()) {
		return;
	}

	RMGCoast::TileSet const shore = {(int)IsometricTileTypeClass::ShorePieces, SHORE_PIECES_COUNT};
	RMGCoast::TileSet const water = {(int)IsometricTileTypeClass::WaterSet, WATER_COUNT};
	RMGCoast::TileSet const banks = {(int)IsometricTileTypeClass::DryShoreSet, SHORE_PIECES_COUNT};
	RMGCoast::TileSet const bed = {(int)IsometricTileTypeClass::DryRiverSet, WATER_COUNT};

	std::vector<Cell> cells;
	bool is_whole = true;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cptr->CellID);
		if (!data.IsDryRiver) {
			continue;
		}
		if (cptr->Is_Tile_Clear()) {
			data.IsDryRiver = false;
			data.WaterBody = WATER_BODY_NONE;
			continue;
		}
		int const twin = RMGCoast::Dry_Twin(cptr->ITType, shore, water, banks, bed);
		if (twin == RMGCoast::NO_TILE || twin >= IsometricTileTypes.Count() || !IsometricTileTypes[twin]->Is_Tile_Index_Valid(cptr->SubTile, true)) {
			if (is_whole) {
				DebugString("[COAST] generated map: tile %d,%d at %d,%d has no dry twin, the river keeps its water\n", (int)cptr->ITType, (int)cptr->SubTile, cptr->CellID.X, cptr->CellID.Y);
			}
			is_whole = false;
		}
		cells.push_back(cptr->CellID);
	}

	std::vector<Cell> bed_cells;
	for (Cell const & cell : cells) {
		if (!is_whole) {
			MapRegionClass::Get_Cell_Data(cell).IsDryRiver = false;
			continue;
		}
		CellClass const & ground = Map[cell];
		int const twin = RMGCoast::Dry_Twin(ground.ITType, shore, water, banks, bed);
		Set_Tile(cell, twin, ground.SubTile);
		if (Is_Dry_Bed(cell)) {
			bed_cells.push_back(cell);
		}
		Tallied.DryCells++;
	}
	Lay_Dry_Bed(bed_cells);
}


/*
 * Settles where the beaches of the lakes and the sea lie and what they are made of. Runs before the hills, so
 * that the ground there stays level.
 */
void RMG_Plan_Beaches(void)
{
	if (!RandomMapGen.Has_Coasts()) {
		return;
	}
	Shores.clear();
	Landmarks.clear();
	Kept.assign((size_t)MapCellStride * MapCellStride, 0);

	bool const has_ground = IsometricTileTypeClass::SandTile != ISOTILE_INVALID && IsometricTileTypeClass::RoughTile != ISOTILE_INVALID;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell)) {
			continue;
		}
		Kept[Index(cell)] = MapRegionClass::CellData::Is_Not_Inviolate(cell) ? 0 : 1;
		if (!has_ground || !Is_Own_Half(cell) || !Is_Beach_Ground(cell)) {
			continue;
		}
		bool is_by_water = false;
		for (int dir = FACING_FIRST; dir < FACING_COUNT && !is_by_water; dir++) {
			Cell const next = Adjacent_Cell(cell, (FacingType)dir);
			is_by_water = Is_Still_Shore(next) && Map[next].Height == cptr->Height;
		}
		if (is_by_water) {
			ShoreCell shore;
			shore.X = cell.X;
			shore.Y = cell.Y;
			Shores.push_back(shore);
		}
	}
	Tallied.Stretches = RMGCoast::Split_Shore(Shores, Pick_Random_UInt);

	/*
	 * The beach spreads inland from every cell of the shore as far as its width allows, two for a step to the side
	 * and three for one across a corner, the widest first.
	 */
	std::vector<int> reach(Kept.size(), -1);
	std::vector<std::vector<Cell>> waiting(2 * RMGCoast::Band_Max(Coast::SAND));
	for (ShoreCell const & shore : Shores) {
		Cell const cell(shore.X, shore.Y);
		int const far_off = std::min(2 * (shore.Width - 1) + (int)Pick_Random_UInt(0, 1), (int)waiting.size() - 1);
		reach[Index(cell)] = far_off;
		waiting[far_off].push_back(cell);
		MapRegionClass::Get_Cell_Data(cell).Beach = shore.Kind;
	}
	std::vector<Cell> band;
	for (int left = (int)waiting.size() - 1; left >= 0; left--) {
		for (size_t i = 0; i < waiting[left].size(); i++) {
			Cell const cell = waiting[left][i];
			if (reach[Index(cell)] != left) {
				continue;
			}
			band.push_back(cell);
			for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const next = Adjacent_Cell(cell, (FacingType)dir);
				int const rest = left - ((dir & 1) != 0 ? 3 : 2);
				if (rest >= 0 && Is_Beach_Ground(next) && Map[next].Height == Map[cell].Height && rest > reach[Index(next)]) {
					reach[Index(next)] = rest;
					waiting[rest].push_back(next);
					MapRegionClass::Get_Cell_Data(next).Beach = MapRegionClass::Get_Cell_Data(cell).Beach;
				}
			}
		}
	}

	for (Cell const & cell : band) {
		Coast const kind = MapRegionClass::Get_Cell_Data(cell).Beach;
		Places const places = Find_Places(cell, 1, 1);
		for (int i = 0; i < places.Count; i++) {
			if (!Is_Beach_Ground(places.At[i])) {
				continue;
			}
			MapRegionClass::Get_Cell_Data(places.At[i]).Beach = kind;
			for (int y = -1; y <= 1; y++) {
				for (int x = -1; x <= 1; x++) {
					Cell const level = places.At[i] + Cell(x, y);
					if (My_In_Radar(level)) {
						MapRegionClass::Get_Cell_Data(level).HillFlat = true;
					}
				}
			}
		}
	}
}


// Keeps the beach off a cell that a pass before RMG_Lay_Beaches has laid something on or beside.
void RMG_Clear_Beach(Cell const & cell)
{
	if (My_In_Radar(cell) && Index(cell) < (int)Kept.size()) {
		Kept[Index(cell)] = 1;
		MapRegionClass::Get_Cell_Data(cell).Beach = Coast::NONE;
	}
}


// Keeps the stones and pieces of the beaches off a cell, which can still become sand.
void RMG_Keep_Beach_Bare(Cell const & cell)
{
	if (My_In_Radar(cell) && Index(cell) < (int)Kept.size()) {
		Keep_Clear(cell);
	}
}


/*
 * Lays the beaches RMG_Plan_Beaches settled: sand, or rough ground on a rocky coast, and the pieces and stones on it.
 */
void RMG_Lay_Beaches(void)
{
	if (!RandomMapGen.Has_Coasts() || Shores.empty()) {
		return;
	}

	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell)) {
			continue;
		}
		Coast & kind = MapRegionClass::Get_Cell_Data(cell).Beach;
		if (kind != Coast::NONE && !Is_Beach_Ground(cell)) {
			kind = Coast::NONE;
		}
		if (kind != Coast::NONE) {
			Set_Tile(cell, kind == Coast::ROCK ? IsometricTileTypeClass::RoughTile : IsometricTileTypeClass::SandTile, 0);
		}
	}

	if (IsometricTileTypeClass::BeachPieceCount > 0) {
		int wait = (int)Pick_Random_UInt(1, 8);
		for (ShoreCell const & shore : Shores) {
			if (--wait <= 0 && Lay_Beach_Piece(shore)) {
				wait = RMGCoast::Piece_Gap(shore.Kind, Pick_Random_UInt);
			}
		}
	}
	Strew_Beach_Stones();
}


/*
 * Sets a few trees into the dry beds near Tiberium.
 */
void RMG_Plant_Dry_Rivers(void)
{
	int const FIELD_REACH = 4;
	int const TREES = 20;

	if (!RandomMapGen.Has_Coasts() || Tallied.DryCells == 0) {
		return;
	}
	Piece const trunk = Single_Rock();
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!Is_Dry_Bed(cell) || !Is_Own_Half(cell)) {
			continue;
		}
		bool is_by_field = false;
		for (int y = -FIELD_REACH; y <= FIELD_REACH && !is_by_field; y++) {
			for (int x = -FIELD_REACH; x <= FIELD_REACH && !is_by_field; x++) {
				is_by_field = My_In_Radar(cell + Cell(x, y)) && Map[cell + Cell(x, y)].Tiberium_Type_Here() != TIBERIUM_NONE;
			}
		}
		if (!is_by_field || Pick_Random_UInt(0, 24) != 0) {
			continue;
		}

		Places const places = Find_Places(cell, 1, 1);
		bool is_free = true;
		for (int i = 0; i < places.Count; i++) {
			CellClass const & ground = Map[places.At[i]];
			is_free = is_free && Is_Dry_Bed(places.At[i]) && Is_Way(places.At[i]) && ground.Overlay == OVERLAY_NONE
				&& MapRegionClass::CellData::Is_Not_Inviolate(places.At[i]);
		}
		char name[16];
		sprintf(name, "TREE%02d", (int)Pick_Random_UInt(1, TREES));
		TerrainType const type = TerrainTypeClass::From_Name(name);
		if (!is_free || type == TERRAIN_NONE || !Is_Way_Left_At(places, trunk, false)) {
			continue;
		}
		for (int i = 0; i < places.Count; i++) {
			new TerrainClass(TerrainTypes[type], places.At[i]);
			Tallied.BedTrees++;
		}
	}
}


/*
 * Lays the pools of the swamps in low places by still water and in the woods.
 */
void RMG_Place_Swamp_Pools(void)
{
	if (!RandomMapGen.Has_Coasts() || IsometricTileTypeClass::SwampPatchCount <= 0 || Kept.empty()) {
		return;
	}

	std::vector<Piece> pieces;
	for (int i = 0; i < std::min(IsometricTileTypeClass::SwampPatchCount, 99); i++) {
		Piece piece;
		if (Read_Piece(IsometricTileTypeClass::SwampPatchSet + i, piece)) {
			pieces.push_back(piece);
		}
	}
	if (pieces.empty()) {
		return;
	}

	MapSeedClass const & settings = RandomMapGen.SeedData;
	std::vector<Cell> const starts = Start_Cells();

	int cells = 0;
	int lowest = 0;
	std::vector<unsigned char> is_by_water(Kept.size(), 0);
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell)) {
			continue;
		}
		lowest = cells == 0 ? cptr->Height : std::min(lowest, (int)cptr->Height);
		cells++;
		if (Is_Still_Shore(cell)) {
			for (int y = std::max(cell.Y - STILL_WATER, 0); y <= std::min(cell.Y + STILL_WATER, (int)MapCellStride - 1); y++) {
				for (int x = std::max(cell.X - STILL_WATER, 0); x <= std::min(cell.X + STILL_WATER, (int)MapCellStride - 1); x++) {
					is_by_water[Index(Cell(x, y))] = 1;
				}
			}
		}
	}

	std::vector<Cell> by_water;
	std::vector<Cell> elsewhere;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (My_In_Radar(cell) && Is_Own_Half(cell) && cptr->Height <= lowest + 1 && Is_Pool_Ground(cell)) {
			(is_by_water[Index(cell)] ? by_water : elsewhere).push_back(cell);
		}
	}

	int const wanted = RMGCoast::Swamp_Places(cells, settings.WaterAmount, settings.Vegetation, RMGSymmetry::Copy_Count(Symmetry()));
	int const last_tries = wanted * 5;
	for (int tries = wanted * 25; tries > 0 && Tallied.PoolPlaces < wanted; tries--) {
		std::vector<Cell> const & sites = (!by_water.empty() && (elsewhere.empty() || Pick_Random_UInt(0, 99) < 65)) ? by_water : elsewhere;
		if (sites.empty()) {
			break;
		}
		if (Lay_Swamp(sites[Pick_Random_UInt(0, (int)sites.size() - 1)], pieces, starts, tries <= last_tries)) {
			Tallied.PoolPlaces++;
		}
	}
}


/*
 * Writes what waters and shores the finished map has.
 */
void RMG_Log_Coasts(void)
{
	if (!RandomMapGen.Has_Coasts()) {
		return;
	}

	int bodies[WATER_BODY_SEA + 1] = {};
	int beach[(int)Coast::ROCK + 1] = {};
	int cells = 0;
	int dry = 0;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (!My_In_Radar(cptr->CellID)) {
			continue;
		}
		MapRegionClass::CellData const & data = MapRegionClass::Get_Cell_Data(cptr->CellID);
		cells++;
		dry += cptr->Is_Tile_Dry_River() ? 1 : 0;
		bodies[data.WaterBody] += cptr->Is_Tile_With_Water() ? 1 : 0;
		beach[(int)data.Beach]++;
	}

	RMGCoast::WaterPlan const & plan = RandomMapGen.Waters;
	DebugString("[COAST] generated map: cells=%d sea=%d lake=%d river=%d dry=%d other_water=%d plan(river=%d dry=%d sea=%d,%d) shore=%d stretches=%d sand=%d stony=%d rock=%d pieces=%d stones=%d bed_stones=%d bed_trees=%d pools=%d/%d refused=%d objects=%d\n",
		cells, bodies[WATER_BODY_SEA], bodies[WATER_BODY_LAKE], bodies[WATER_BODY_RIVER], dry, bodies[WATER_BODY_NONE],
		plan.HasRiver, plan.IsDry, plan.SeaEdge, plan.SeaEdge2, (int)Shores.size(), Tallied.Stretches,
		beach[(int)Coast::SAND], beach[(int)Coast::STONY], beach[(int)Coast::ROCK], Tallied.BeachPieces, Tallied.BeachStones,
		Tallied.BedStones, Tallied.BedTrees, Tallied.Pools, Tallied.PoolPlaces, Tallied.Refused, Terrains.Count());
	Shores.clear();
	Kept.clear();
}
