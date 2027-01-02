/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Engine integration for Pacific Northwest walk paths (wave 8700, sets 200 to 204).
// Runs between RMG_Place_Roadside and RMG_Plant_Undergrowth, gated behind
// Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT and loaded sets 200..204.
// Uses its own Random2Class stream (terrain_seed ^ 0x50415448u), never touching Scen->RandomNumber.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "building.h"
#include "builtype.h"
#include "cell.h"
#include "dbgprint.h"
#include "elevrail.h"
#include "gamemode.h"
#include "globals.h"
#include "halfcliff.h"
#include "inline.h"
#include "isotype.h"
#include "isotype.hh"
#include "narrowhigh.h"
#include "overlay.hh"
#include "overtype.h"
#include "random.h"
#include "rmgpaths.h"
#include "rmgplace.h"
#include "rmgsymmetry.h"
#include "session.h"
#include "smudtype.h"
#include "terrain.h"
#include "terrtype.h"

#include "ramp.hh"

#include <cstring>
#include <vector>


namespace {

bool Are_Path_Sets_Loaded(void)
{
	for (int s = HalfCliff::FURTHER_PATH_CLEAR; s <= HalfCliff::FURTHER_PATH_RIM; s++) {
		if (IsometricTileTypeClass::FurtherSetCounts[s] < HalfCliff::PATH_PIECES) {
			return(false);
		}
	}
	return(true);
}


bool Starts_With(char const * text, char const * prefix)
{
	return(text != NULL && std::strncmp(text, prefix, std::strlen(prefix)) == 0);
}


bool Is_Base_Set(int tile_base, IsometricTileType first)
{
	return(first != ISOTILE_INVALID && tile_base == int(first));
}


uint8_t High_Of_Ramp(int ramp)
{
	switch (ramp) {
	case RAMP_NONE: return(4);
	case RAMP_SOUTH: return(RMGPaths::NORTH);
	case RAMP_WEST: return(RMGPaths::EAST);
	case RAMP_NORTH: return(RMGPaths::SOUTH);
	case RAMP_EAST: return(RMGPaths::WEST);
	default: return(9);
	}
}


int Ramp_Of_High(uint8_t high)
{
	switch (high) {
	case RMGPaths::NORTH: return(RAMP_SOUTH);
	case RMGPaths::EAST: return(RAMP_WEST);
	case RMGPaths::SOUTH: return(RAMP_NORTH);
	case RMGPaths::WEST: return(RAMP_EAST);
	default: return(RAMP_NONE);
	}
}


bool Is_Rail_Overlay(OverlayType ov)
{
	return((ov >= OVERLAY_TRAIN_01 && ov <= OVERLAY_TRAIN_LAST) || ElevRail::Is_Elevated_Rail(ov));
}


uint8_t Family_Of(CellClass const & cell, int fset)
{
	if (fset == HalfCliff::FURTHER_BEACH) {
		return(RMGPaths::OTHER);
	}
	if (cell.Is_Tile_Clear()) {
		return(RMGPaths::CLEAR);
	}
	int const t = int(cell.ITType);
	if (t >= 0 && t < IsometricTileTypes.Count() && IsometricTileTypes[t] != NULL) {
		int const sb = IsometricTileTypes[t]->TileSetBaseID;
		if (Is_Base_Set(sb, IsometricTileTypeClass::ClearTile)
			|| Is_Base_Set(sb, IsometricTileTypeClass::RampStart)
			|| Is_Base_Set(sb, IsometricTileTypeClass::RampSmooth)) {
			return(RMGPaths::CLEAR);
		}
		if (Is_Base_Set(sb, IsometricTileTypeClass::RoughTile) || Is_Base_Set(sb, IsometricTileTypeClass::ClearToRoughLat)) {
			return(RMGPaths::ROUGH);
		}
		if (Is_Base_Set(sb, IsometricTileTypeClass::GreenTile) || Is_Base_Set(sb, IsometricTileTypeClass::ClearToGreenLat)) {
			return(RMGPaths::GREEN);
		}
		if (Is_Base_Set(sb, IsometricTileTypeClass::SandTile) || Is_Base_Set(sb, IsometricTileTypeClass::ClearToSandLat)) {
			return(RMGPaths::SAND);
		}
	}
	return(RMGPaths::OTHER);
}


IsometricTileType Ground_Tile_For(int ground)
{
	switch (ground) {
	case RMGPaths::ROUGH:
		return(IsometricTileTypeClass::RoughTile != ISOTILE_INVALID ? IsometricTileTypeClass::RoughTile : IsometricTileTypeClass::ClearTile);
	case RMGPaths::GREEN:
		return(IsometricTileTypeClass::GreenTile != ISOTILE_INVALID ? IsometricTileTypeClass::GreenTile : IsometricTileTypeClass::ClearTile);
	case RMGPaths::SAND:
		return(IsometricTileTypeClass::SandTile != ISOTILE_INVALID ? IsometricTileTypeClass::SandTile : IsometricTileTypeClass::ClearTile);
	default:
		return(IsometricTileTypeClass::ClearTile);
	}
}


void Set_Cell_Tile(Cell const & c, IsometricTileType tile, int subtile)
{
	if (tile == ISOTILE_INVALID || int(tile) < 0 || int(tile) >= IsometricTileTypes.Count()) {
		return;
	}
	IsometricTileTypeClass * ttype = IsometricTileTypes[tile];
	if (ttype != NULL && ttype->Get_Image_Data() == NULL) {
		ttype->Load_Tile_Image();
	}
	CellClass & ground = Map[c];
	ground.ITType = tile;
	ground.SubTile = subtile;
	ground.Recalc_Attributes();
}


void Place_Terrain_Thing(Cell const & c, TerrainType type)
{
	if (type == TERRAIN_NONE || type >= TerrainTypes.Count() || TerrainTypes[type] == NULL) {
		return;
	}
	CellClass const & cell = Map[c];
	if (cell.Cell_Occupier() != NULL || cell.Cell_Terrain(false) != NULL) {
		return;
	}
	if (!RMGPlace::Is_Way_Left(c, RMGPlace::Single_Rock(), false)) {
		return;
	}
	new TerrainClass(TerrainTypes[type], c);
}

}


void RMG_Lay_Paths(unsigned terrain_seed)
{
	if (!Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		return;
	}
	if (!Are_Path_Sets_Loaded()) {
		return;
	}

	int const stride = int(MapCellStride);
	if (stride <= 0) {
		return;
	}

	RMGPaths::Input input;
	input.Stride = stride;
	input.Width = stride;
	input.Height = stride;
	input.LocalWidth = RandomMapGen.LocalWidth;
	input.LocalHeight = RandomMapGen.LocalHeight;
	input.CenterSum = RMGPlace::Symmetry_Sum();
	input.Symmetry = RMGPlace::Symmetry();
	input.Cells.resize(size_t(stride * stride));

	for (Cell const & s : RMGPlace::Start_Cells()) {
		input.Starts.push_back(RMGSymmetry::Point{ s.X, s.Y });
	}

	for (int y = 0; y < stride; y++) {
		for (int x = 0; x < stride; x++) {
			Cell const c(x, y);
			if (!Map.Is_Valid(c)) {
				continue;
			}
			CellClass const & cell = Map[c];
			RMGPaths::CellInfo & out = input.Cells[size_t(y * stride + x)];
			bool const in_local = Map.In_Radar(c) && Map.In_Local_Radar(c);
			if (in_local) {
				out.Flags |= RMGPaths::FLAG_THERE;
			}

			int const fset = IsometricTileTypeClass::Further_Set(cell.ITType);
			LandType const land = cell.Land_Type();
			out.Level = int8_t(cell.Height);
			out.High = High_Of_Ramp(cell.Ramp);
			out.Family = Family_Of(cell, fset);

			bool const is_narrow_bridge = IsometricTileTypeClass::NarrowBridgeSet != ISOTILE_INVALID
				&& int(cell.ITType) >= int(IsometricTileTypeClass::NarrowBridgeSet)
				&& int(cell.ITType) < int(IsometricTileTypeClass::NarrowBridgeSet) + NarrowHigh::SET_COUNT;
			bool const is_bridge = cell.IsUnderBridge || cell.IsBridgeDeck || cell.Is_Bridge_Here()
				|| cell.Is_Tile_High_Bridge() || cell.Is_Tile_Train_Bridge() || is_narrow_bridge
				|| fset == HalfCliff::FURTHER_SUSPENSION_BRIDGES
				|| Overlay_Is_Any_Low_Bridge(cell.Overlay);
			bool const is_rail = (land == LAND_RAILROAD) || Is_Rail_Overlay(cell.Overlay)
				|| cell.Is_Tile_Train_Bridge() || RMG_Is_Planned_Rail(c);

			bool const is_overlay = (cell.Overlay != OVERLAY_NONE);
			if (is_overlay && int(cell.Overlay) >= 0 && int(cell.Overlay) < OverlayTypes.Count()
				&& OverlayTypes[cell.Overlay] != NULL && OverlayTypes[cell.Overlay]->IsTiberium) {
				out.Flags |= RMGPaths::FLAG_TIB;
			}

			BuildingClass const * bld = cell.Cell_Building();
			if (bld != NULL && bld->Class != NULL && !Starts_With(bld->Class->Name(), "CABHUT")) {
				out.Flags |= RMGPaths::FLAG_HOUSE;
			}

			TerrainClass const * ter = cell.Cell_Terrain(false);
			if (ter != NULL && ter->Class != NULL) {
				char const * const name = ter->Class->Name();
				if (Starts_With(name, "TREE")) {
					out.Flags |= RMGPaths::FLAG_TREE;
				} else if (Starts_With(name, "PFUNG06") || Starts_With(name, "PFUNG09")
					|| Starts_With(name, "PFUNG11") || Starts_With(name, "PWRAK04")) {
					out.Flags |= RMGPaths::FLAG_TRUNK;
				} else if (Starts_With(name, "PNWKIOS") || Starts_With(name, "PNWTABL") || Starts_With(name, "PNWBNCH")) {
					out.Flags |= RMGPaths::FLAG_BOARD;
				}
			}

			bool const is_harbor = (fset == HalfCliff::FURTHER_QUAYS || fset == HalfCliff::FURTHER_WHARVES
				|| fset == HalfCliff::FURTHER_FLOATS || fset == HalfCliff::FURTHER_BREAKWATERS);
			bool const is_farm = HalfCliff::Is_Farm_Ground(fset);
			bool const is_airport = RMG_Is_On_Airport(c) || HalfCliff::Is_Airport_Ground(fset);
			bool const is_tunnel = (fset == HalfCliff::FURTHER_LIT_ROAD_TUNNELS || fset == HalfCliff::FURTHER_ROCK_ROAD_TUNNELS
				|| fset == HalfCliff::FURTHER_STONE_RAIL_TUNNELS || fset == HalfCliff::FURTHER_LIT_RAIL_TUNNELS
				|| HalfCliff::Is_ElevRail_Tunnel(fset)) || cell.Has_Tunnel();

			if (is_overlay || ter != NULL || bld != NULL || is_bridge || is_rail || is_harbor || is_farm || is_airport || is_tunnel || cell.Cell_Occupier() != NULL) {
				out.Flags |= RMGPaths::FLAG_TAKEN;
			}

			// Old set 105 ways: reopened and relaid (never touching cells now taken by rails/bridges/buildings).
			if (fset == HalfCliff::FURTHER_FOOTPATHS && (out.Flags & RMGPaths::FLAG_TAKEN) == 0) {
				int const piece = int(cell.ITType) - HalfCliff::FURTHER_SETS[fset].FirstTile;
				if (piece >= 0 && piece < RMGPaths::OLD_PATH_PIECES) {
					out.OldOpen = RMGPaths::OLD_OPEN[piece];
				}
			}

			// Straight vehicular road candidates for meet pieces (never 102, 105, 108, 110, 111, 168, bridges, rails, or road slopes).
			bool const is_dirt_slope = IsometricTileTypeClass::DirtRoadSlopes != ISOTILE_INVALID
				&& cell.ITType >= IsometricTileTypeClass::DirtRoadSlopes
				&& cell.ITType < IsometricTileTypeClass::DirtRoadSlopes + DIRT_ROAD_SLOPES_COUNT;
			if (land == LAND_ROAD && !is_bridge && !is_rail && !is_dirt_slope && !cell.Is_Tile_Paved_Road_Slope()
				&& !is_airport && !HalfCliff::Is_Crosswalk_Set(fset) && !HalfCliff::Is_Curved_Ramp(fset)
				&& fset != HalfCliff::FURTHER_FOOTPATHS && fset != HalfCliff::FURTHER_SEA_WALLS
				&& fset != HalfCliff::FURTHER_SMALL_BRIDGES && fset != HalfCliff::FURTHER_SEA_PATHS
				&& fset != HalfCliff::FURTHER_FARM_TRACKS) {
				out.Flags |= RMGPaths::FLAG_ROAD;
			}

			// Features for end reasons and bridge/sea-path necks.
			if (fset == HalfCliff::FURTHER_SMALL_BRIDGES || fset == HalfCliff::FURTHER_SEA_PATHS) {
				out.Feature = RMGPaths::FEAT_NECK_JOINT;
			} else if (land == LAND_WATER) {
				out.Feature = RMGPaths::FEAT_WATER;
			} else if (fset == HalfCliff::FURTHER_CREEKS || RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::SwampPatchSet, IsometricTileTypeClass::SwampPatchCount)) {
				out.Feature = RMGPaths::FEAT_CREEK;
			} else if (fset == HalfCliff::FURTHER_BEACH) {
				out.Feature = RMGPaths::FEAT_SHORE;
			} else {
				int const t = int(cell.ITType);
				int const sb = (t >= 0 && t < IsometricTileTypes.Count() && IsometricTileTypes[t] != NULL) ? IsometricTileTypes[t]->TileSetBaseID : -1;
				if (Is_Base_Set(sb, IsometricTileTypeClass::ShorePieces)) {
					out.Feature = RMGPaths::FEAT_SHORE;
				} else if ((land == LAND_ROCK || land == LAND_TUNNEL || land == LAND_WALL) && ter == NULL) {
					bool const is_rock_face = Is_Base_Set(sb, IsometricTileTypeClass::CliffSet)
						|| Is_Base_Set(sb, IsometricTileTypeClass::HalfCliffSet)
						|| fset == HalfCliff::FURTHER_SLOPES || fset == HalfCliff::FURTHER_HALF_SLOPES
						|| fset == HalfCliff::FURTHER_SLOPE_FEET || fset == HalfCliff::FURTHER_STEPS
						|| fset == HalfCliff::FURTHER_SHELVES
						|| RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::MountainSet, IsometricTileTypeClass::MountainCount);
					out.Feature = is_rock_face ? RMGPaths::FEAT_ROCK : RMGPaths::FEAT_CLIFF;
				}
			}
		}
	}

	Random2Class stream(uint32_t(terrain_seed) ^ RMGPaths::SALT);
	RMGPaths::Result const result = RMGPaths::Lay(input, uint32_t(terrain_seed), [&stream](int lo, int hi) { return(stream(lo, hi)); });

	std::vector<Cell> fixup_cells;
	fixup_cells.reserve(result.Cells.size() + result.Vacated.size());

	// Vacate old set 105 cells left empty by the new walk paths.
	for (RMGPaths::VacatedCell const & v : result.Vacated) {
		Cell const c(v.X, v.Y);
		if (!Map.Is_Valid(c)) continue;
		if (v.High < 4 && IsometricTileTypeClass::RampStart != ISOTILE_INVALID) {
			int const ramp = Ramp_Of_High(v.High);
			Set_Cell_Tile(c, IsometricTileType(IsometricTileTypeClass::RampStart + ramp - 1), 0);
		} else {
			Set_Cell_Tile(c, Ground_Tile_For(v.Ground), 0);
		}
		MapRegionClass::CellData::Clear_Inviolate(c);
		MapRegionClass::Get_Cell_Data(c).HillFlat = false;
		fixup_cells.push_back(c);
	}

	// Lay new walk-path cells (sets 200..204) and mark them inviolate.
	for (RMGPaths::PlacedCell const & p : result.Cells) {
		Cell const c(p.X, p.Y);
		if (!Map.Is_Valid(c)) continue;
		IsometricTileType const tile = IsometricTileType(HalfCliff::FURTHER_SETS[p.FurtherSet].FirstTile + p.Piece);
		Set_Cell_Tile(c, tile, 0);
		MapRegionClass::CellData::Set_Inviolate(c);
		fixup_cells.push_back(c);
	}

	// Refresh LAT borders around all touched cells.
	for (Cell const & c : fixup_cells) {
		Map[c].Fixup_LAT();
		for (int dir = 0; dir < FACING_COUNT; dir += 2) {
			Cell const nb = Adjacent_Cell(c, (FacingType)dir);
			if (Map.Is_Valid(nb)) {
				Map[nb].Fixup_LAT();
			}
		}
	}

	// Place optional clearing furnishings (fire ring smudge, bench, table) only if present in rules/art.
	SmudgeType const fire_smudge = SmudgeTypeClass::From_Name("WPFIRE01");
	TerrainType const bench_type = TerrainTypeClass::From_Name("PNWBNCH01");
	TerrainType const table_type = TerrainTypeClass::From_Name("PNWTABL01");
	for (RMGPaths::PlacedThing const & th : result.Things) {
		Cell const c(th.X, th.Y);
		if (!Map.Is_Valid(c)) continue;
		if (th.Kind == RMGPaths::ThingKind::FIRE) {
			if (fire_smudge != SMUDGE_NONE && int(fire_smudge) >= 0 && int(fire_smudge) < SmudgeTypes.Count()
				&& SmudgeTypes[fire_smudge] != NULL
				&& SmudgeTypes[fire_smudge]->Get_Image_Data() != NULL
				&& SmudgeTypes[fire_smudge]->Can_Place_Here(c, false)) {
				SmudgeTypes[fire_smudge]->Create_And_Place(c, NULL);
			}
		} else if (th.Kind == RMGPaths::ThingKind::BENCH) {
			Place_Terrain_Thing(c, bench_type);
		} else if (th.Kind == RMGPaths::ThingKind::TABLE) {
			Place_Terrain_Thing(c, table_type);
		}
	}

	DebugString("[PATHS] systems=%d/%d cells=%d vacated=%d old_relaid=%d old_kept=%d loops=%d glades=%d things=%d\n",
		result.SystemsMade, result.SystemsWanted, int(result.Cells.size()), int(result.Vacated.size()),
		result.OldRelaid, result.OldKept, result.Loops, result.Glades, int(result.Things.size()));
}
