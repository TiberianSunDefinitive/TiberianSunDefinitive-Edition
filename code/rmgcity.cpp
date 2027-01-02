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
#include "rmgcoast.h"
#include "rmgfarm.h"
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
			e.ZHeight = BuildingTypes[stype]->ZHeight;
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
std::vector<uint8_t> _CityCrossingCornerMask;
std::vector<uint8_t> _CityRailLotMask;
std::vector<RMG_Tokyo_Rail_Lot> _CityReservedRailLots;
std::vector<uint8_t> _CitySetback;
std::vector<Cell> _DeferredSidewalks;

// Avenue-aware WayWindow check for dense Tokyo city blocks: planned urban avenues remain
// passable roadways even flush beside buildings (including 1-cell NRD1 streets), while
// non-avenue ground around cliffs, shores, parks, walls, and gates retains 2-cell clearance.
bool Is_Tokyo_City_Way_Left(std::vector<RMGHouse> const & houses, std::vector<uint8_t> const & avenue_mask, int stride)
{
	constexpr int WAY_MARGIN = 5;
	for (size_t h = 0; h < houses.size(); ++h) {
		RMGHouse const & house = houses[h];
		int const bw = BuildingTypes[house.Type]->Width();
		int const bh = BuildingTypes[house.Type]->Height();
		RMGCoast::WayWindow window(bw + 2 * WAY_MARGIN, bh + 2 * WAY_MARGIN);
		for (int y = -WAY_MARGIN; y < bh + WAY_MARGIN; ++y) {
			for (int x = -WAY_MARGIN; x < bw + WAY_MARGIN; ++x) {
				Cell const c = house.At + Cell(x, y);
				if (!RMGPlace::Is_Way(c)) {
					continue;
				}
				bool closed_by_peer = false;
				for (size_t p = 0; p < h; ++p) {
					RMGHouse const & peer = houses[p];
					int const pw = BuildingTypes[peer.Type]->Width();
					int const ph = BuildingTypes[peer.Type]->Height();
					if (c.X >= peer.At.X && c.Y >= peer.At.Y && c.X < peer.At.X + pw && c.Y < peer.At.Y + ph) {
						closed_by_peer = true;
						break;
					}
				}
				if (closed_by_peer) {
					continue;
				}
				int const wx = x + WAY_MARGIN;
				int const wy = y + WAY_MARGIN;
				if (x >= 0 && y >= 0 && x < bw && y < bh) {
					window.Set_Closing(wx, wy);
				} else if (c.X >= 0 && c.Y >= 0 && c.X < stride && c.Y < stride) {
					size_t const ak = size_t(c.Y) * size_t(stride) + size_t(c.X);
					if (ak < avenue_mask.size() && avenue_mask[ak] != 0) {
						window.Set_Road(wx, wy);
					} else {
						window.Set_Open(wx, wy);
					}
				} else {
					window.Set_Open(wx, wy);
				}
			}
		}
		if (!window.Is_Way_Left()) {
			return(false);
		}
	}
	return(true);
}

} // namespace


void RMG_Clear_Tokyo_City_State(void)
{
	_CityStride = 0;
	_CityParkMask.clear();
	_CitySiloPadMask.clear();
	_CityPlazaMask.clear();
	_CityReservedMask.clear();
	_CityCrossingCornerMask.clear();
	_CityRailLotMask.clear();
	_CityReservedRailLots.clear();
	_CitySetback.clear();
	_DeferredSidewalks.clear();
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


bool RMG_Is_Tokyo_Crossing_Corner(int x, int y)
{
	if (_CityStride <= 0 || x < 0 || y < 0 || x >= _CityStride || y >= _CityStride) return(false);
	size_t const k = size_t(y) * size_t(_CityStride) + size_t(x);
	return(k < _CityCrossingCornerMask.size() && _CityCrossingCornerMask[k] != 0);
}


bool RMG_Is_Tokyo_Rail_Lot_Cell(int x, int y)
{
	if (_CityStride <= 0 || x < 0 || y < 0 || x >= _CityStride || y >= _CityStride) return(false);
	size_t const k = size_t(y) * size_t(_CityStride) + size_t(x);
	return(k < _CityRailLotMask.size() && _CityRailLotMask[k] != 0);
}


std::vector<RMG_Tokyo_Rail_Lot> const & RMG_Tokyo_Reserved_Rail_Lots(void)
{
	return(_CityReservedRailLots);
}


void RMG_Prepare_PNW_Setback(void)
{
	_CityStride = int(MapCellStride);
	_CitySetback = RMGCity::Cliff_Setback(_CityStride, _CityStride,
		[](int x, int y) { return x >= 0 && y >= 0 && x < _CityStride && y < _CityStride && Map.In_Radar(Cell(x, y)); },
		[](int x, int y) { return Map[Cell(x, y)].Is_Tile_Cliff(); },
		[](int x, int y) { return Map[Cell(x, y)].Ramp != 0; },
		[](int x, int y) { return int(Map[Cell(x, y)].Height); });
}


bool RMG_Is_Urban_Setback(int x, int y)
{
	if (_CityStride <= 0 || x < 0 || y < 0 || x >= _CityStride || y >= _CityStride) return false;
	size_t const k = size_t(y) * size_t(_CityStride) + size_t(x);
	return k < _CitySetback.size() && _CitySetback[k] != 0;
}


void RMG_Finish_Tokyo_Sidewalks(void)
{
	if (_DeferredSidewalks.empty() || IsometricTileTypeClass::PaveTile == ISOTILE_INVALID) return;
	std::vector<Cell> fill;
	for (Cell const & c : _DeferredSidewalks) {
		CellClass const & cell = Map[c];
		if (!cell.Is_Tile_Clear() || cell.Ramp || cell.Is_Tile_Cliff() || cell.Is_Bridge_Here() || cell.WasUnderBridge
			|| cell.Overlay != OVERLAY_NONE || cell.Cell_Occupier() || !MapRegionClass::CellData::Is_Not_Inviolate(c)) continue;
		for (Cell const step : {Cell(1, 0), Cell(-1, 0), Cell(0, 1), Cell(0, -1)}) {
			if (!Map.In_Radar(c + step)) continue;
			CellClass const & next = Map[c + step];
			if (next.Height == cell.Height && (next.Is_Tile_Pavement() || next.Cell_Building()
				|| RMGPlace::Is_In_Tiles(next, IsometricTileTypeClass::ClearToPaveLat, RMGPlace::LAT_TILES))) {
				fill.push_back(c);
				break;
			}
		}
	}
	for (Cell const & c : fill) RMGPlace::Set_Tile(c, IsometricTileTypeClass::PaveTile, 0);
	for (Cell const & c : fill) {
		for (Cell const step : {Cell(0, 0), Cell(1, 0), Cell(-1, 0), Cell(0, 1), Cell(0, -1)}) {
			if (!Map.In_Radar(c + step)) continue;
			CellClass & cell = Map[c + step];
			if (cell.Is_Tile_Pavement() || RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::ClearToPaveLat, RMGPlace::LAT_TILES)) {
				cell.Fixup_LAT();
				cell.Recalc_Attributes();
			}
		}
	}
	_DeferredSidewalks.clear();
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
	in.MaxPaletteKinds = 64;
	in.AlikeRoom = RMGCity::ALIKE_ROOM_DEFAULT;

	std::vector<Cell> const starts = RMGPlace::Start_Cells();
	for (Cell const & s : starts) {
		in.Starts.push_back(RMGSymmetry::Point{ s.X, s.Y });
	}

	size_t const N = size_t(W) * size_t(H);
	in.ValidMask.assign(N, 0);
	in.WaterMask.assign(N, 0);
	in.HillMask.assign(N, 0);
	std::vector<int> levels(N);
	std::vector<uint8_t> ramps(N);
	in.GroundHeight = levels.data();
	in.RampMask = ramps.data();
	in.BlockedMask.assign(N, 0);
	in.TiberiumMask.assign(N, 0);
	in.RailMask.assign(N, 0);
	in.ReserveFarm = RMG_Wants_Farms();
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
			levels[k] = cell.Height;
			ramps[k] = cell.Ramp != 0;
			LandType const land = cell.Land_Type();
			if (land == LAND_WATER || land == LAND_ICE || land == LAND_BEACH) {
				in.WaterMask[k] = 1;
			}
			if (cell.Is_Tile_Cliff() && !ramps[k]) {
				in.HillMask[k] = 1;
			}
			TiberiumType const tib = cell.Tiberium_Type_Here();
			if (tib != TIBERIUM_NONE) {
				in.TiberiumMask[k] = (tib == TIBERIUM_VINIFERA || tib == TIBERIUM_CRUENTUS) ? 2 : 1;
				in.BlockedMask[k] = 1;
			} else if (land == LAND_TIBERIUM || land == LAND_BEACH || cell.Cell_Occupier() != NULL
				|| cell.Is_Bridge_Here() || cell.WasUnderBridge || RMG_Is_On_Farm(c) || RMG_Is_On_Airport(c)) {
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
		in.MaxPaletteKinds = 80;
	}

	Random2Class stream(static_cast<unsigned>(terrain_seed ^ 0x544B5943u));
	auto roll = [&stream](int lo, int hi) {
		return(lo >= hi ? lo : stream(lo, hi));
	};

	RMGCity::PlanResult const result = RMGCity::Plan_City_With_Palette(in, catalog, roll);
	RMGCity::PlanOutput const & plan = result.Plan;

	_CityStride = W;
	_CityParkMask = plan.ParkMask;
	_CitySetback = plan.SetbackMask;
	_CitySiloPadMask = plan.SiloApronMask;
	_CityPlazaMask = plan.PlazaMask;
	_CityCrossingCornerMask = plan.CrossingCornerMask;
	_CityRailLotMask = plan.RailLotMask;
	_CityReservedRailLots.clear();
	_CityReservedRailLots.reserve(plan.ReservedRailLots.size());
	for (RMGCity::RailLot const & rl : plan.ReservedRailLots) {
		RMG_Tokyo_Rail_Lot lot;
		lot.X = rl.X;
		lot.Y = rl.Y;
		lot.W = rl.W;
		lot.H = rl.H;
		lot.TrackX = rl.TrackX;
		lot.TrackY = rl.TrackY;
		lot.TrackLen = rl.TrackLen;
		lot.Apron = rl.Apron;
		lot.IsEastWest = (rl.Facing == RMGCity::Front::S);
		lot.IsYard = (rl.Kind == RMGCity::RailLotKind::YARD);
		lot.Group = rl.Group;
		_CityReservedRailLots.push_back(lot);
	}
	_CityReservedMask.assign(N, 0);
	for (size_t k = 0; k < N; ++k) {
		if (!plan.RailReserveMask[k] && plan.PadTile[k] >= Quarantine::PAD_SHOULDER_0 && plan.PadTile[k] < Quarantine::PAD_SHOULDER_0 + Quarantine::PAD_SHOULDER_CNT) {
			_CitySiloPadMask[k] = 1;
		}
		if (plan.RailReserveMask[k] || plan.CrossingCornerMask[k] || plan.RailLotMask[k]
			|| plan.AirportMask[k] || plan.FarmMask[k] || plan.HarborReserveMask[k]) {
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
			if (plan.SetbackMask[k]) {
				if (!in.BlockedMask[k] && !in.WaterMask[k] && !in.HillMask[k] && !ramps[k]
					&& !_CityReservedMask[k] && !plan.ParkMask[k] && !plan.ContainmentMask[k]
					&& !plan.QuarantineZone[k] && !plan.RiverbankMask[k]) _DeferredSidewalks.push_back(c);
				continue;
			}
			if (levels[k] > RandomMapGen.CellHeight && (plan.PaveMask[k] || plan.AvenueMask[k] || (!plan.RailReserveMask[k] && plan.PadTile[k] != Quarantine::PAD_NONE))) {
				MapRegionClass::Get_Cell_Data(c).HillFlat = true;
			}
			RMGCity::RoadTileStamp const rt = plan.RoadTiles[k];
			if (!plan.RailReserveMask[k] && plan.PadTile[k] != Quarantine::PAD_NONE && int(plan.PadTile[k]) < pad_count) {
				RMGPlace::Set_Tile(c, IsometricTileType(pad_first + int(plan.PadTile[k])), 0);
			} else if (rt.Kind == 2 && has_nrd2) {
				RMGPlace::Set_Tile(c, nrd2_first + rt.Piece, rt.SubTile);
			} else if (rt.Kind == 1 && has_nrd1) {
				RMGPlace::Set_Tile(c, nrd1_first + rt.Piece, 0);
			} else if (plan.AvenueMask[k] && has_nrd1) {
				auto avenue = [&](int ax, int ay) {
					return ax >= 0 && ax < W && ay >= 0 && ay < H && plan.AvenueMask[size_t(ay) * W + ax];
				};
				int const ns = avenue(x, y - 1) + avenue(x, y + 1);
				int const ew = avenue(x - 1, y) + avenue(x + 1, y);
				RMGPlace::Set_Tile(c, nrd1_first + (ns > ew ? 1 : 0), 0);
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
		RMGPlace::Piece const wall = RMGPlace::Single_Rock();
		auto can_wall = [&](Cell const & c) {
			if (c.X < 0 || c.Y < 0 || c.X >= W || c.Y >= H) return false;
			if (!Map.In_Local_Radar(c) || !MapRegionClass::CellData::Is_Not_Inviolate(c)) return false;
			size_t const k = size_t(c.Y) * W + c.X;
			if (!in.ValidMask[k] || !plan.WallMask[k] || plan.SetbackMask[k]) return false;
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					if (c.X + dx < 0 || c.Y + dy < 0 || c.X + dx >= W || c.Y + dy >= H) continue;
					size_t const next = size_t(c.Y + dy) * W + c.X + dx;
					if (plan.AvenueMask[next] || plan.GateMask[next]) return false;
				}
			}
			CellClass const & cell = Map[c];
			return cell.Overlay == OVERLAY_NONE && cell.Cell_Occupier() == NULL && cell.Ramp == 0
				&& cell.Land_Type() != LAND_WATER && RMGPlace::Is_Way_Left(c, wall, true);
		};
		for (int y = in.LocalY; y < in.LocalY + in.LocalH; ++y) {
			for (int x = in.LocalX; x < in.LocalX + in.LocalW; ++x) {
				if (!plan.WallMask[size_t(y) * W + x] || !RMGPlace::Is_Own_Half(Cell(x, y))) continue;
				RMGPlace::Places orbit;
				for (int copy = 0; copy < RMGSymmetry::Copy_Count(in.Symmetry); ++copy) {
					auto const p = RMGSymmetry::Transform_Cell({x, y}, in.CenterSum, in.Symmetry, copy);
					Cell const c(p.X, p.Y);
					if (std::find(orbit.At, orbit.At + orbit.Count, c) == orbit.At + orbit.Count) orbit.At[orbit.Count++] = c;
				}
				if (!std::all_of(orbit.At, orbit.At + orbit.Count, can_wall)) continue;
				for (int i = 0; i < orbit.Count; ++i) {
					Cell const c = orbit.At[i];
					CellClass & cell = Map[c];
					cell.Overlay = ov_wall;
					cell.OverlayData = 0;
					cell.Owner = neutral->HeapID;
					MapRegionClass::CellData::Set_Inviolate(c);
					wall_cells.push_back(c);
					++walls_placed;
				}
			}
		}
		for (Cell const & wc : wall_cells) {
			Map[wc].Wall_Update();
			Map[wc].Recalc_Attributes();
		}
	}

	int placed = 0;
	if (neutral != NULL) {
		auto prepare = [&](RMGCity::Placement const & p, std::vector<RMGHouse> & group) {
			if (p.EntryIndex < 0 || p.EntryIndex >= int(result.Palette.size())) return false;
			RMGCity::Entry const & e = result.Palette[size_t(p.EntryIndex)];
			StructType const type = BuildingTypeClass::From_Name(e.Name.c_str());
			if (type == STRUCT_NONE || type >= BuildingTypes.Count() || !BuildingTypes[type]) return false;
			Cell const anchor(p.X, p.Y);
			for (Cell const * part = BuildingTypes[type]->Occupy_List(true); *part != REFRESH_EOL; ++part) {
				Cell const c = anchor + *part;
				if (!Map.In_Local_Radar(c)) return false;
				size_t const k = size_t(c.Y) * W + c.X;
				if (plan.SetbackMask[k] || plan.AvenueMask[k] || plan.GateMask[k] || plan.RoadTiles[k].Kind != 0
					|| plan.PlazaMask[k] || plan.CrossingCornerMask[k] || plan.RailLotMask[k] || plan.RailReserveMask[k]
					|| plan.PadTile[k] != Quarantine::PAD_NONE || in.TiberiumMask[k]) return false;
			}
			group.push_back({type, anchor});
			return true;
		};
		std::vector<RMGHouse> group;
		for (size_t start = 0; start < plan.Placements.size();) {
			group.clear();
			size_t const first = start;
			bool fits = true;
			do {
				if (!prepare(plan.Placements[start], group)) fits = false;
				++start;
			} while (start < plan.Placements.size() && plan.Placements[start].Group == plan.Placements[first].Group);
			if (fits && Is_Tokyo_City_Way_Left(group, plan.AvenueMask, W) && RMG_Raise_Houses(group)) {
				placed += int(group.size());
			}
		}
	}

	DebugString("[RMGCITY] Tokyo city generated: playable=%d cap=%d planned=%d placed=%d kinds=%d ave=%d (nrd2=%d nrd1=%d junc=%d) pave=%d park=%d plazas=%d district_parks=%d harbor_res=%d rail_res=%d airport_res=%d compounds=%d walls=%d gates=%d silo_pads=%d qpads=%d qthroats=%d qshoulders=%d qplace=%d xing_corners=%d rail_lots=%d min_start_park=%d connected=%d\n",
		plan.Stats.PlayableCells, plan.Stats.MaxPlacementsCap, plan.Stats.TotalPlacements, placed, plan.Stats.UniqueKindsUsed,
		plan.Stats.AvenueCells, plan.Stats.WideRoadCells, plan.Stats.NarrowRoadCells, plan.Stats.RoadJunctionPieces,
		plan.Stats.PaveCells, plan.Stats.ParkCells, plan.Stats.PlazaCells,
		plan.Stats.DistrictParksPlaced, plan.Stats.HarborReserveCells, plan.Stats.RailReserveCells, plan.Stats.AirportReserveCells,
		plan.Stats.ContainmentCompounds, walls_placed, plan.Stats.GateCells,
		plan.Stats.SiloApronCells, plan.Stats.QuarantinePadCells, plan.Stats.QuarantineThroatCells,
		plan.Stats.QuarantineShoulderCells, plan.Stats.QuarantinePlacements,
		plan.Stats.CrossingCornerCells, plan.Stats.ReservedRailLotCount,
		plan.Stats.MinStartParkCells, plan.Stats.StartsConnected ? 1 : 0);
	return(placed > 0);
}
