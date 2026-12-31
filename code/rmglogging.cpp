/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's logged forests and slash piles: builds a pure planning board from the map after
// Generate_Vegetation, runs RMGLogging::Plan_Map with its own integer RNG stream, and applies verified patches.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "overlay.hh"
#include "rmglogging.h"
#include "rmgplace.h"
#include "rmgsymmetry.h"
#include "session.h"
#include "smudge.hh"
#include "terrain.h"
#include "terrtype.h"

#include "ramp.hh"

#include <array>
#include <string>
#include <vector>


namespace {

using namespace RMGLogging;

struct SavedCell
{
	Cell At;
	IsometricTileType Tile = ISOTILE_NONE;
	unsigned char SubTile = 0;
	bool Inviolate = false;
	bool Forested = false;
	bool TilePlaced = false;
};

struct SavedTree
{
	TerrainType Type = TERRAIN_NONE;
	Cell At;
};

bool Are_Logging_Tiles_Loaded(void)
{
	return(IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_LOG_CUT] >= LGCUT_MIN_TILES
		&& IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_LOG_MUD] >= LGMUD_MIN_TILES
		&& IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_LOG_RUT] >= LGRUT_MIN_TILES);
}

Availability Read_Piece_Types(std::array<TerrainType, PIECE_COUNT> & types)
{
	Availability avail;
	types.fill(TERRAIN_NONE);
	for (std::size_t i = 0; i < PIECE_COUNT; ++i) {
		std::string const name(PIECES[i].Name);
		TerrainType const type = TerrainTypeClass::From_Name(name.c_str());
		if (type != TERRAIN_NONE && type >= 0 && type < TerrainTypes.Count() && TerrainTypes[type] != NULL) {
			types[i] = type;
			avail.Present[i] = true;
		}
	}
	return(avail);
}

bool Is_Wood_Cell(CellClass const & cell)
{
	if (cell.ITType == IsometricTileTypeClass::RoughTile
		|| RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::ClearToRoughLat, RMGPlace::LAT_TILES)) {
		return(true);
	}
	TerrainClass const * const terrain = cell.Cell_Terrain(false);
	return(terrain != NULL && terrain->Class != NULL && !terrain->Class->IsTiberiumSpawn);
}

struct AppliedPatch
{
	std::vector<SavedCell> SavedCells;
	std::vector<SavedTree> RemovedTrees;
	std::vector<TerrainClass *> Placed;
};

bool Is_Firm_Cell(Cell const & at, CellClass const & cell, bool is_dirt_road)
{
	if (!Map.In_Local_Radar(at) || cell.Ramp != RAMP_NONE || cell.Overlay != OVERLAY_NONE || cell.Smudge != SMUDGE_NONE
		|| cell.IsUnderBridge || cell.IsBridgeDeck || cell.Is_Bridge_Here() || cell.Is_Tile_High_Bridge()
		|| cell.Has_Tunnel() || cell.Is_Tile_With_Water() || cell.Is_Tile_Cliff() || cell.Is_Half_Cliff_Rock()
		|| cell.Is_Tile_Rock_Slope() || cell.Is_Tile_Dry_River() || cell.Is_Tile_Shore()
		|| RMG_Is_On_Farm(at) || RMG_Is_On_Airport(at) || RMG_Is_Planned_Rail(at)
		|| (!is_dirt_road && !MapRegionClass::CellData::Is_Not_Inviolate(at))) {
		return(true);
	}
	int const further = IsometricTileTypeClass::Further_Set(cell.ITType);
	if (further >= 0 && (HalfCliff::Is_Farm_Ground(further) || HalfCliff::Is_Logging_Ground(further)
		|| HalfCliff::Is_Airport_Ground(further) || HalfCliff::Is_Crosswalk_Set(further)
		|| HalfCliff::Is_Closed_To_Building(further) || HalfCliff::Is_Slope_Rock(further)
		|| further == HalfCliff::FURTHER_WIDE_ROADS || further == HalfCliff::FURTHER_NARROW_ROADS
		|| further == HalfCliff::FURTHER_FOOTPATHS)) {
		return(true);
	}
	LandType const land = cell.Land_Type();
	if (land == LAND_WATER || land == LAND_BEACH || land == LAND_ROCK || land == LAND_WALL || land == LAND_RAILROAD) {
		return(true);
	}
	if (cell.Cell_Building() != NULL) {
		return(true);
	}
	ObjectClass const * const occ = cell.Cell_Occupier();
	if (occ != NULL) {
		TerrainClass const * const terrain = cell.Cell_Terrain(false);
		if (occ->RTTI != RTTI_TERRAIN || terrain == NULL || terrain->Class == NULL || terrain->Class->IsTiberiumSpawn
			|| terrain->Class->IsVeinhole || terrain->Class->IsWaterBased) {
			return(true);
		}
		if (occ->Next != NULL) {
			return(true);
		}
	}
	return(false);
}

int First_Tile_Of(TileSet set)
{
	switch (set) {
		case TileSet::CUT: return(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_LOG_CUT].FirstTile);
		case TileSet::MUD: return(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_LOG_MUD].FirstTile);
		case TileSet::RUT: return(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_LOG_RUT].FirstTile);
	}
	return(-1);
}

void Rollback_Patch(AppliedPatch & applied)
{
	for (TerrainClass * obj : applied.Placed) {
		if (obj != NULL && obj->IsActive) {
			delete obj;
		}
	}
	applied.Placed.clear();
	for (std::size_t i = applied.SavedCells.size(); i > 0; --i) {
		SavedCell const & sc = applied.SavedCells[i - 1];
		RMGPlace::Set_Tile(sc.At, (int)sc.Tile, sc.SubTile);
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(sc.At);
		data.Inviolate = sc.Inviolate;
		data.Forested = sc.Forested;
		data.TilePlaced = sc.TilePlaced;
	}
	applied.SavedCells.clear();
	for (SavedTree const & tree : applied.RemovedTrees) {
		if (tree.Type != TERRAIN_NONE && tree.Type < TerrainTypes.Count() && TerrainTypes[tree.Type] != NULL
			&& Map[tree.At].Cell_Occupier() == NULL) {
			new TerrainClass(TerrainTypes[tree.Type], tree.At);
		}
	}
	applied.RemovedTrees.clear();
}

bool Apply_Patch(Patch const & patch, std::array<TerrainType, PIECE_COUNT> const & types, AppliedPatch & applied)
{
	// Verify every object's loaded foundation fits inside its planned footprint before mutating the map.
	for (ObjectPut const & obj : patch.Objects) {
		std::size_t const oi = static_cast<std::size_t>(obj.Id);
		if (oi >= PIECE_COUNT) {
			return(false);
		}
		TerrainType const type = types[oi];
		if (type == TERRAIN_NONE || TerrainTypes[type] == NULL) {
			return(false);
		}
		BSizeType const fnd = TerrainTypes[type]->Foundation;
		if (fnd < BSIZE_FIRST || fnd >= BSIZE_COUNT) {
			return(false);
		}
		int const fw = std::max(BuildingTypeClass::SizeWidth[fnd], 1);
		int const fh = std::max(BuildingTypeClass::SizeHeight[fnd], 1);
		if (fw != static_cast<int>(obj.Width) || fh != static_cast<int>(obj.Height)) {
			DebugString("[LOGGING] %s foundation %dx%d differs from planned %dx%d: patch skipped\n",
				std::string(Spec_Of(obj.Id).Name).c_str(), fw, fh, (int)obj.Width, (int)obj.Height);
			return(false);
		}
	}

	applied.SavedCells.reserve(patch.All.size());
	for (Point const & p : patch.All) {
		Cell const at(p.X, p.Y);
		CellClass const & cell = Map[at];
		MapRegionClass::CellData const & data = MapRegionClass::Get_Cell_Data(at);
		applied.SavedCells.push_back({at, cell.ITType, (unsigned char)cell.SubTile, data.Inviolate, data.Forested, data.TilePlaced});
	}

	// Clear existing trees inside felled, gap, edge, and rut corridor cells.
	for (Point const & p : patch.ClearCells) {
		Cell const at(p.X, p.Y);
		TerrainClass * const terrain = Map[at].Cell_Terrain(false);
		if (terrain != NULL && terrain->Class != NULL && !terrain->Class->IsTiberiumSpawn) {
			applied.RemovedTrees.push_back({terrain->Class->HeapID, at});
			delete terrain;
		}
	}

	// Stamp LGCUT, LGMUD (3x3) and LGRUT tiles.
	for (TilePut const & tp : patch.Tiles) {
		int const first = First_Tile_Of(tp.Set);
		if (first < 0) {
			Rollback_Patch(applied);
			return(false);
		}
		RMGPlace::Set_Tile(Cell(tp.X, tp.Y), first + static_cast<int>(tp.Piece), static_cast<int>(tp.SubTile));
	}

	// Guard every cell in the patch against later RMG passes (creeks, roadside props, undergrowth, edge dressing, xeno flora).
	for (Point const & p : patch.All) {
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(Cell(p.X, p.Y));
		data.Inviolate = true;
		data.Forested = true;
		data.TilePlaced = true;
	}

	// Spawn planned edge trees, closed pieces, seedling rows and low pieces.
	for (ObjectPut const & obj : patch.Objects) {
		TerrainType const type = types[static_cast<std::size_t>(obj.Id)];
		Cell const at(obj.X, obj.Y);
		for (int j = 0; j < static_cast<int>(obj.Height); ++j) {
			for (int i = 0; i < static_cast<int>(obj.Width); ++i) {
				if (Map[Cell(obj.X + i, obj.Y + j)].Cell_Occupier() != NULL) {
					Rollback_Patch(applied);
					return(false);
				}
			}
		}
		TerrainClass * const created = new TerrainClass(TerrainTypes[type], at);
		if (Map[at].Cell_Terrain(false) != created) {
			Rollback_Patch(applied);
			return(false);
		}
		applied.Placed.push_back(created);
	}
	return(true);
}

} // namespace


/*
 * Lays logged forest patches with felled ground, landings, ruts, cut-edge trees, slash piles, log decks, derelict
 * machines (non-symmetric maps only), stumps and regenerating seedlings/fireweed.
 *
 * Runs right after Generate_Vegetation and before the creeks. Draws solely from its own integer stream
 * (terrain_seed ^ 0x4C4F4753u), so skipping when disabled or missing art leaves every other pass untouched.
 */
void RMG_Lay_Logging(unsigned terrain_seed)
{
	if (!Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		return;
	}
	if (!Are_Logging_Tiles_Loaded()) {
		return;
	}
	std::array<TerrainType, PIECE_COUNT> types;
	Availability const avail = Read_Piece_Types(types);
	if (!avail.Has_All_Required()) {
		return;
	}

	int const stride = static_cast<int>(MapCellStride);
	if (stride < 16) {
		return;
	}
	Board board;
	board.Reset(stride, stride);

	for (Cell const & start : RMGPlace::Start_Cells()) {
		if (board.In_Bounds(start.X, start.Y)) {
			board.Starts.push_back({start.X, start.Y});
		}
	}
	for (Cell const & mill : RMG_Sawmills()) {
		if (board.In_Bounds(mill.X, mill.Y)) {
			board.Sawmills.push_back({mill.X, mill.Y});
		}
	}

	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!board.In_Bounds(cell.X, cell.Y) || !My_In_Radar(cell)) {
			continue;
		}
		std::size_t const idx = board.Index(cell.X, cell.Y);
		uint8_t flags = Map.In_Local_Radar(cell) ? CELL_VALID : 0u;
		board.Heights[idx] = static_cast<int16_t>(cptr->Height);

		TerrainClass const * const terrain = cptr->Cell_Terrain(false);
		bool const is_tib_tree = terrain != NULL && terrain->Class != NULL && terrain->Class->IsTiberiumSpawn;
		if (cptr->Tiberium_Type_Here() != TIBERIUM_NONE || is_tib_tree) {
			flags |= CELL_TIB | CELL_FIRM;
			board.Tiberium.push_back({cell.X, cell.Y});
		}
		bool const is_dirt_road = cptr->Is_Tile_Dirt_Road() && !cptr->IsUnderBridge && !cptr->IsBridgeDeck && cptr->Ramp == RAMP_NONE;
		if (is_dirt_road) {
			flags |= CELL_ROAD;
		}
		if (Is_Firm_Cell(cell, *cptr, is_dirt_road)) {
			flags |= CELL_FIRM;
		} else if (terrain != NULL && !is_tib_tree) {
			flags |= CELL_TREE;
		}
		if (Is_Wood_Cell(*cptr)) {
			flags |= CELL_WOOD;
		}
		board.Flags[idx] = flags;
	}

	RMGSymmetry::Mode const sym = RMGPlace::Symmetry();
	int const center_sum = RMGPlace::Symmetry_Sum();
	PlanReport const report = Plan_Map(board, terrain_seed, sym, center_sum, avail, false);

	int applied = 0;
	int const copies = RMGSymmetry::Copy_Count(sym);
	for (std::size_t i = 0; i + static_cast<std::size_t>(copies) <= report.Patches.size(); i += static_cast<std::size_t>(copies)) {
		std::vector<AppliedPatch> group_applied(static_cast<std::size_t>(copies));
		bool ok = true;
		for (int c = 0; c < copies; ++c) {
			if (!Apply_Patch(report.Patches[i + static_cast<std::size_t>(c)], types, group_applied[static_cast<std::size_t>(c)])) {
				ok = false;
				break;
			}
		}
		if (ok) {
			applied += copies;
		} else {
			for (int c = copies - 1; c >= 0; --c) {
				Rollback_Patch(group_applied[static_cast<std::size_t>(c)]);
			}
		}
	}

	int woods = 0;
	int firm = 0;
	for (uint8_t const flags : board.Flags) {
		woods += (flags & CELL_WOOD) != 0u ? 1 : 0;
		firm += (flags & CELL_VALID) != 0u && (flags & CELL_FIRM) != 0u ? 1 : 0;
	}
	DebugString("[LOGGING] %d groups wanted, %d looks, %d cells of wood, %d closed; %d even places in the woods, %d too near to a start, %d to Tiberium\n",
		report.WantedGroups, report.Looks, woods, firm, report.FlatPlaces, report.NearStarts, report.NearTiberium);
	DebugString("[LOGGING] applied=%d/%d groups=%d (mill=%d road=%d edge=%d older=%d) closed=%d low=%d seed=%d edge_trees=%d proof_rejected=%d\n",
		applied, report.PatchesLaid, report.GroupsLaid, report.SawmillPatches, report.RoadPatches, report.EdgePatches,
		report.OlderPatches, report.ClosedObjects, report.LowObjects, report.SeedlingObjects, report.EdgeTrees, report.RejectedByProof);
}
