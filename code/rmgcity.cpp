/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "rmgcity.h"

#include "_map.h"
#include "_theater.h"
#include "building.h"
#include "builtype.h"
#include "ccfile.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "halfcliff.h"
#include "house.h"
#include "houstype.h"
#include "isotype.h"
#include "mapgen.h"
#include "overlay.h"
#include "overtype.h"
#include "quarantine.h"
#include "random.h"
#include "rmgplace.h"
#include "rmgroads.h"
#include "session.h"
#include "tiberium.h"

#include <algorithm>
#include <string>
#include <vector>

namespace {

RMGCity::Catalog Load_Tokyo_City_Catalog(void)
{
	RMGCity::Catalog cat;
	CCINIClass ini;

	// Prefer the theater control INI's [City] table, falling back to standalone TOKYO_CITY_RMG.INI.
	char ini_name[64];
	std::snprintf(ini_name, sizeof(ini_name), "%s.INI", Theaters[THEATER_TOKYO].Root);
	CCFileClass ctrl_file(ini_name);
	if (ctrl_file.Is_Available() && ini.Load(ctrl_file, false) && ini.Is_Present("City")) {
		// loaded
	} else {
		CCFileClass side_file("TOKYO_CITY_RMG.INI");
		if (!side_file.Is_Available() || !ini.Load(side_file, false) || !ini.Is_Present("City")) {
			DebugString("[RMGCITY] No [City] section found in %s or TOKYO_CITY_RMG.INI\n", ini_name);
			return(cat);
		}
	}

	int const count = ini.Entry_Count("City");
	char buf[256];
	for (int i = 0; i < count; ++i) {
		char const * const entry_name = ini.Get_Entry("City", i);
		if (entry_name == NULL) continue;
		if (ini.Get_String("City", entry_name, "", buf, sizeof(buf)) <= 0) continue;
		RMGCity::Entry e;
		if (!RMGCity::Read_Entry(buf, e)) {
			DebugString("[RMGCITY] Refused invalid [City] line %s=%s\n", entry_name, buf);
			continue;
		}
		StructType const stype = BuildingTypeClass::From_Name(e.Name.c_str());
		if (stype != STRUCT_NONE && stype < BuildingTypes.Count() && BuildingTypes[stype] != NULL) {
			e.FootW = BuildingTypes[stype]->Width();
			e.FootH = BuildingTypes[stype]->Height();
		}
		cat.push_back(std::move(e));
	}
	return(cat);
}

int _CityStride = 0;
std::vector<uint8_t> _CityParkMask;
std::vector<uint8_t> _CitySiloPadMask;
std::vector<uint8_t> _CityPlazaMask;
std::vector<uint8_t> _CityReservedMask;

} // namespace


void RMG_Clear_Tokyo_City_State(void)
{
	_CityStride = 0;
	_CityParkMask.clear();
	_CitySiloPadMask.clear();
	_CityPlazaMask.clear();
	_CityReservedMask.clear();
}


bool RMG_Is_Tokyo_Park_Cell(int x, int y)
{
	if (_CityStride <= 0 || x < 0 || y < 0 || x >= _CityStride || y >= _CityStride) return(false);
	size_t const k = size_t(y) * size_t(_CityStride) + size_t(x);
	return(k < _CityParkMask.size() && _CityParkMask[k] != 0);
}


bool RMG_Is_Tokyo_Silo_Pad_Cell(int x, int y)
{
	if (_CityStride <= 0 || x < 0 || y < 0 || x >= _CityStride || y >= _CityStride) return(false);
	size_t const k = size_t(y) * size_t(_CityStride) + size_t(x);
	return(k < _CitySiloPadMask.size() && _CitySiloPadMask[k] != 0);
}


bool RMG_Is_Tokyo_Plaza_Cell(int x, int y)
{
	if (_CityStride <= 0 || x < 0 || y < 0 || x >= _CityStride || y >= _CityStride) return(false);
	size_t const k = size_t(y) * size_t(_CityStride) + size_t(x);
	return(k < _CityPlazaMask.size() && _CityPlazaMask[k] != 0);
}


bool RMG_Is_Tokyo_Reserved_Cell(int x, int y)
{
	if (_CityStride <= 0 || x < 0 || y < 0 || x >= _CityStride || y >= _CityStride) return(false);
	size_t const k = size_t(y) * size_t(_CityStride) + size_t(x);
	return(k < _CityReservedMask.size() && _CityReservedMask[k] != 0);
}


bool RMG_Generate_Tokyo_City(int terrain_seed)
{
	RMG_Clear_Tokyo_City_State();

	RMGCity::Catalog const catalog = Load_Tokyo_City_Catalog();
	if (catalog.empty()) {
		DebugString("[RMGCITY] Empty city catalog; skipping Tokyo city pass\n");
		return(false);
	}

	int const W = (int)MapCellStride;
	int const H = (int)MapCellStride;
	if (W <= 0 || H <= 0) {
		return(false);
	}

	RMGCity::PlanInput in;
	in.Width = W;
	in.Height = H;
	in.LocalX = Map.LocalRect.X;
	in.LocalY = Map.LocalRect.Y;
	in.LocalW = Map.LocalRect.Width;
	in.LocalH = Map.LocalRect.Height;
	in.Symmetry = RMGPlace::Symmetry();
	in.CenterSum = RMGPlace::Symmetry_Sum();
	in.StartParkRadius = 8;
	in.BlockSize = 8;
	in.MaxPaletteKinds = 56;
	in.AlikeRoom = RMGCity::ALIKE_ROOM_DEFAULT;

	std::vector<Cell> const starts = RMGPlace::Start_Cells();
	for (Cell const & s : starts) {
		in.Starts.push_back(RMGSymmetry::Point{ s.X, s.Y });
	}

	size_t const N = size_t(W) * size_t(H);
	in.ValidMask.assign(N, 0);
	in.WaterMask.assign(N, 0);
	in.HillMask.assign(N, 0);
	in.BlockedMask.assign(N, 0);
	in.TiberiumMask.assign(N, 0);
	in.RailMask.assign(N, 0);
	in.ReserveAirport = Rulesets::Is_Definitive()
		&& RandomMapGen.SeedData.Is_Mended()
		&& !Session.IsWDT
		&& RandomMapGen.SeedData.Cities > 0
		&& IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_AIRPORT_RUNWAY] >= 8;

	int min_x = W, min_y = H, max_x = -1, max_y = -1;
	int playable_cells = 0;
	for (int y = 0; y < H; ++y) {
		for (int x = 0; x < W; ++x) {
			Cell const c(x, y);
			if (!Map.In_Radar(c)) continue;
			size_t const k = size_t(y) * size_t(W) + size_t(x);
			in.ValidMask[k] = 1;
			++playable_cells;
			min_x = std::min(min_x, x);
			min_y = std::min(min_y, y);
			max_x = std::max(max_x, x);
			max_y = std::max(max_y, y);
			CellClass const & cell = Map[c];
			LandType const land = cell.Land_Type();
			if (land == LAND_WATER || land == LAND_ICE || land == LAND_BEACH) {
				in.WaterMask[k] = 1;
			} else if (cell.Is_Tile_Cliff() || cell.Ramp != 0 || cell.Is_Bridge_Here() || cell.WasUnderBridge) {
				in.HillMask[k] = 1;
			}
			TiberiumType const tib = cell.Tiberium_Type_Here();
			if (tib != TIBERIUM_NONE) {
				in.TiberiumMask[k] = (tib == TIBERIUM_VINIFERA || tib == TIBERIUM_CRUENTUS) ? 2 : 1;
				in.BlockedMask[k] = 1;
			} else if (land == LAND_TIBERIUM || land == LAND_BEACH || cell.Cell_Occupier() != NULL
				|| RMG_Is_On_Farm(c) || RMG_Is_On_Airport(c)) {
				in.BlockedMask[k] = 1;
			}
			if (RMG_Is_Planned_Rail(c)) {
				bool const ns_road_ok = RMG_Can_Road_Cross_Rail(c, RMGRoads::NORTH);
				bool const ew_road_ok = RMG_Can_Road_Cross_Rail(c, RMGRoads::EAST);
				in.RailMask[k] = (ns_road_ok && !ew_road_ok) ? 2 : ((ew_road_ok && !ns_road_ok) ? 3 : 1);
			}
		}
	}
	if (max_x < min_x || max_y < min_y) {
		DebugString("[RMGCITY] No playable radar cells found; skipping Tokyo city pass\n");
		return(false);
	}
	in.LocalX = min_x;
	in.LocalY = min_y;
	in.LocalW = max_x - min_x + 1;
	in.LocalH = max_y - min_y + 1;
	if (playable_cells > RMGSize::REFERENCE_CELLS) {
		in.MaxPaletteKinds = 72;
	}

	Random2Class stream(static_cast<unsigned>(terrain_seed ^ 0x544B5943u));
	auto roll = [&stream](int lo, int hi) {
		return(lo >= hi ? lo : stream(lo, hi));
	};

	RMGCity::PlanResult const result = RMGCity::Plan_City_With_Palette(in, catalog, roll);
	RMGCity::PlanOutput const & plan = result.Plan;

	_CityStride = W;
	_CityParkMask = plan.ParkMask;
	_CitySiloPadMask = plan.SiloApronMask;
	_CityPlazaMask = plan.PlazaMask;
	_CityReservedMask.assign(N, 0);
	for (size_t k = 0; k < N; ++k) {
		if (plan.RailReserveMask[k] || plan.AirportMask[k] || plan.HarborReserveMask[k]) {
			_CityReservedMask[k] = 1;
		}
	}

	// Stamp terrain tiles: clear parks, riverbanks/harbors, rail corridors, airport pads, walled Tiberium interiors,
	// and SiloAprons stay untouched; containment pads (TileSet0215) surround engineered Tiberium basins;
	// urban avenues use modern NRD2 (2-lane) + NRD1 (1-lane) road tilesets when loaded.
	IsometricTileType const pave_tile = IsometricTileTypeClass::PaveTile;
	IsometricTileType const road_tile = IsometricTileTypeClass::PavedRoads;
	int const pad_count = IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_QUARANTINE_PAD];
	int const pad_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_QUARANTINE_PAD].FirstTile;
	bool const has_nrd2 = IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_WIDE_ROADS] >= 15;
	bool const has_nrd1 = IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_NARROW_ROADS] >= 15;
	int const nrd2_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_WIDE_ROADS].FirstTile;
	int const nrd1_first = HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_NARROW_ROADS].FirstTile;
	for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
		for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
			size_t const k = size_t(y) * size_t(W) + size_t(x);
			if (!in.ValidMask[k] || in.TiberiumMask[k] != 0) continue;
			Cell const c(x, y);
			if (!Map.In_Radar(c)) continue;
			RMGCity::RoadTileStamp const rt = plan.RoadTiles[k];
			if (plan.PadTile[k] != Quarantine::PAD_NONE && int(plan.PadTile[k]) < pad_count) {
				RMGPlace::Set_Tile(c, IsometricTileType(pad_first + int(plan.PadTile[k])), 0);
			} else if (rt.Kind == 2 && has_nrd2) {
				RMGPlace::Set_Tile(c, nrd2_first + rt.Piece, rt.SubTile);
			} else if (rt.Kind == 1 && has_nrd1) {
				RMGPlace::Set_Tile(c, nrd1_first + rt.Piece, 0);
			} else if (plan.AvenueMask[k] && has_nrd1) {
				RMGPlace::Set_Tile(c, nrd1_first, 0);
			} else if (plan.AvenueMask[k] && road_tile != ISOTILE_INVALID) {
				RMGPlace::Set_Tile(c, road_tile, 0);
			} else if (plan.PaveMask[k] && pave_tile != ISOTILE_INVALID) {
				RMGPlace::Set_Tile(c, pave_tile, 0);
			}
		}
	}

	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));

	// Stamp GAWALL concrete containment walls around Tiberium remediation compounds, leaving wide harvester gates open.
	int walls_placed = 0;
	OverlayType const ov_wall = OverlayTypeClass::From_Name("GAWALL");
	if (neutral != NULL && ov_wall != OVERLAY_NONE && OverlayTypes[ov_wall] != NULL) {
		std::vector<Cell> wall_cells;
		for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
			for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
				size_t const k = size_t(y) * size_t(W) + size_t(x);
				if (!in.ValidMask[k] || !plan.WallMask[k]) continue;
				Cell const c(x, y);
				if (!Map.In_Local_Radar(c) || !MapRegionClass::CellData::Is_Not_Inviolate(c)) continue;
				CellClass & cell = Map[c];
				if (cell.Overlay != OVERLAY_NONE || cell.Cell_Occupier() != NULL || cell.Ramp != 0 || cell.Land_Type() == LAND_WATER) continue;
				cell.Overlay = ov_wall;
				cell.OverlayData = 0;
				cell.Owner = neutral->HeapID;
				MapRegionClass::CellData::Set_Inviolate(c);
				wall_cells.push_back(c);
				++walls_placed;
			}
		}
		for (Cell const & wc : wall_cells) {
			Map[wc].Wall_Update();
			Map[wc].Recalc_Attributes();
		}
	}

	int placed = 0;
	if (neutral != NULL) {
		for (RMGCity::Placement const & p : plan.Placements) {
			if (p.EntryIndex < 0 || p.EntryIndex >= int(result.Palette.size())) continue;
			RMGCity::Entry const & e = result.Palette[size_t(p.EntryIndex)];
			StructType const stype = BuildingTypeClass::From_Name(e.Name.c_str());
			if (stype == STRUCT_NONE || stype >= BuildingTypes.Count() || BuildingTypes[stype] == NULL) continue;
			BuildingClass * b = new BuildingClass(BuildingTypes[stype], neutral);
			if (b != NULL) {
				Cell const anchor(p.X, p.Y);
				if (b->Unlimbo(Coord(anchor, 0))) {
					b->Strength = b->Class->MaxStrength;
					b->Mark(MARK_CHANGE);
					++placed;
				} else {
					delete b;
				}
			}
		}
	}

	DebugString("[RMGCITY] Tokyo city generated: playable=%d cap=%d planned=%d placed=%d kinds=%d ave=%d (nrd2=%d nrd1=%d junc=%d) pave=%d park=%d plazas=%d district_parks=%d harbor_res=%d rail_res=%d airport_res=%d compounds=%d walls=%d gates=%d silo_pads=%d qpads=%d qthroats=%d qshoulders=%d qplace=%d min_start_park=%d connected=%d\n",
		plan.Stats.PlayableCells, plan.Stats.MaxPlacementsCap, plan.Stats.TotalPlacements, placed, plan.Stats.UniqueKindsUsed,
		plan.Stats.AvenueCells, plan.Stats.WideRoadCells, plan.Stats.NarrowRoadCells, plan.Stats.RoadJunctionPieces,
		plan.Stats.PaveCells, plan.Stats.ParkCells, plan.Stats.PlazaCells,
		plan.Stats.DistrictParksPlaced, plan.Stats.HarborReserveCells, plan.Stats.RailReserveCells, plan.Stats.AirportReserveCells,
		plan.Stats.ContainmentCompounds, walls_placed, plan.Stats.GateCells,
		plan.Stats.SiloApronCells, plan.Stats.QuarantinePadCells, plan.Stats.QuarantineThroatCells,
		plan.Stats.QuarantineShoulderCells, plan.Stats.QuarantinePlacements,
		plan.Stats.MinStartParkCells, plan.Stats.StartsConnected ? 1 : 0);
	return(placed > 0);
}
