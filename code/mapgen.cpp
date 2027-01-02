/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2025 Electronic Arts Inc.
 * Copyright 2026 OpenTS contributors
 *
 * Contains material derived from Electronic Arts source code.
 * Modified by OpenTS contributors, 2026.
 * EA's GPLv3 Section 7 additional terms and supplemental warranty
 * disclaimers apply; see LICENSE.md.
 ******************************************************************************/

#include "always.h"
#include "badlandsfloodruntime.h"
#include "mapgenhouses.h"

#include "mapgen.h"
#include "gamemode.h"

#include "_astar.h"
#include "_logic.h"
#include "_map.h"
#include "_palette.h"
#include "_rect.h"
#include "_rules.h"
#include "_tactica.h"
#include "_theater.h"
#include "addon.h"
#include "aimemory.h"
#include "alphashp.h"
#include "anim.h"
#include "animtype.h"
#include "astar.h"
#include "blight.h"
#include "building.h"
#include "builtype.h"
#include "bullet.h"
#include "ccrand.h"
#include "cell.h"
#include "conquer.h"
#include "coord.h"
#include "crc.h"
#include "data.h"
#include "dbgprint.h"
#include "ebolt.h"
#include "empulse.h"
#include "fog.h"
#include "gamedirs.h"
#include "house.h"
#include "houstype.h"
#include "incdec.h"
#include "infantry.h"
#include "infatype.h"
#include "init.h"
#include "inline.h"
#include "isotype.h"
#include "language/language.h"
#include "laser.h"
#include "light.h"
#include "lowbridge.h"
#include "modemaps.h"
#include "halfcliff.h"
#include "narrowhigh.h"
#include "suspension_math.h"
#include "netshare.h"
#include "nodes.h"
#include "overlay.h"
#include "overtype.h"
#include "ovrlight.h"
#include "ownrdraw.h"
#include "partsys.h"
#include "pcx.h"
#include "progress.h"
#include "quarantine.h"
#include "rmgdigest.h"
#include "rmgcity.h"
#include "rmgedge.h"
#include "rmgheights.h"
#include "rmghut.h"
#include "rmgplace.h"
#include "rmgroad.h"
#include "rmgroadlay.h"
#include "rmgroadnet.h"
#include "rmgshore.h"
#include "rmgspeed.h"
#include "rmgspread.h"
#include "rmgstarts.h"
#include "rmgsymmetry.h"
#include "rmgtech.h"
#include "rmgtopo.h"
#include "rmgregions.h"
#include "rmgtown.h"
#include "rmgway.h"
#include "rmgveinhole.h"
#include "rules.h"
#include "session.h"
#include "simcache.h"
#include "smartdeform.h"
#include "smudge.h"
#include "smudtype.h"
#include "stormlight.h"
#include "tactical.h"
#include "tag.h"
#include "tagtype.h"
#include "teamtype.h"
#include "terrain.h"
#include "terrtype.h"
#include "theatertraits.h"
#include "tiberium.h"
#include "tracker.h"
#include "trigger.h"
#include "trigtype.h"
#include "tube.h"
#include "unit.h"
#include "unittype.h"
#include "vector.h"
#include "vein.h"
#include "wallsight.h"
#include "wdtnet.h"
#include "winfix.h"
#include "worlddom.h"
#include "zoneids.h"

#include "ramp.hh"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdio>
#include <deque>
#include <map>
#include <new>
#include <set>
#include <utility>
#include <vector>


bool (*RMGCallback)() = MapGen_Call_Back;
bool RMGQuietProgress = false;
int RMGProgressPercent = 0;
static int RMGProgressBase = 0;
static int RMGProgressSpan = 100;
static int RMGProgressHighWater = 0;
static int RMGProgressFloor = 0;		// How far the builds before this one of the same press had come.
static int RMGProgressPresses = 0;
static bool RMGProgressDialogOpen = false;
bool RMGCacheHit = false;
bool RMGBenchNoCache = false;

INT_PTR CALLBACK Map_Seed_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam);


double Random_Fraction(void);
unsigned int Pick_Random_UInt(unsigned int minval, unsigned int maxval);
DynamicVectorClass<Cell> * Pick_Spread_Cells(DynamicVectorClass<Cell> & cells);
bool RMG_Near_Contamination(Cell const & cell);
namespace { bool Is_Tech_Structure_Type(BuildingTypeClass const * type); }
namespace {
	void Generate_Narrow_High_Bridges(void);
	bool Is_Way_Round_Left(std::vector<Cell> const & closed);
}

MapGeneratorClass RandomMapGen;


/// <summary>
/// Finds the theater the random maps of a biome lie in.
/// </summary>
TheaterType Biome_Theater(int biome)
{
	static TheaterType const _theaters[] = {
		THEATER_SNOW,			/// Tundra
		THEATER_SNOW,			/// Taiga
		THEATER_TEMPERATE,		/// Temperate
		THEATER_TEMPERATE,		/// Desert
		THEATER_TEMPERATE,		/// Mutated
		THEATER_PACIFICNW,		/// Pacific Northwest
		THEATER_TOKYO,			/// Tokyo
		THEATER_BADLANDS
	};
	static_assert(ARRAY_SIZE(_theaters) == BIOME_COUNT);
	static_assert((int)BIOME_COUNT == (int)Atmosphere::ENV_COUNT, "a map's biome number picks its environment (atmosphere.h)");

	return(_theaters[std::clamp(biome, (int)BIOME_FIRST, BIOME_COUNT - 1)]);
}


/// <summary>
/// Can random maps of a biome be made here?
/// The mutated biome came with Firestorm, and a biome needs the files of its theater.
/// </summary>
bool Biome_Is_Offered(int biome)
{
	if (biome < BIOME_FIRST || biome >= BIOME_COUNT || (biome == BIOME_MUTATED && !Addon_Enabled(ADDON_FIRESTORM))) {
		return(false);
	}
	return(Theater_Is_Installed(Biome_Theater(biome)));
}


Random2Class RMGRandom;
#define RMG_RANDOM_DOUBLE(max_value) ((unsigned int)RMGRandom() * (double)(max_value)) * (1.0 / UINT_MAX)
#define RMG_RANDOM_DOUBLE2(max_value) ((unsigned int)RMGRandom() * (1.0 / UINT_MAX)) * (double)(max_value)

double Sample_Normal(double mean, double standard_dev);

namespace {

int Cell_Distance_Squared(Cell const & a, Cell const & b)
{
	int const dx = a.X - b.X;
	int const dy = a.Y - b.Y;
	return(dx * dx + dy * dy);
}

RMGSymmetry::Mode Symmetry_Mode()
{
	return((RMGSymmetry::Mode)RMGSymmetry::Clamp_Mode(RandomMapGen.SeedData.Symmetry));
}

int Symmetry_Center_Sum()
{
	return(RMGSymmetry::Center_Sum(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight, Map.LocalRect.X, Map.LocalRect.Y));
}

Cell Symmetry_Transform(Cell const & cell, RMGSymmetry::Mode mode, int copy)
{
	RMGSymmetry::Point const pt = RMGSymmetry::Transform_Cell(
		RMGSymmetry::Point{cell.X, cell.Y}, Symmetry_Center_Sum(), mode, copy);
	return(Cell(pt.X, pt.Y));
}

Cell Symmetry_Transform_Footprint(Cell const & anchor, int w, int h, RMGSymmetry::Mode mode, int copy)
{
	RMGSymmetry::Point const pt = RMGSymmetry::Transform_Footprint(
		RMGSymmetry::Point{anchor.X, anchor.Y}, w, h, Symmetry_Center_Sum(), mode, copy);
	return(Cell(pt.X, pt.Y));
}

int Symmetry_Orbit_Cells(Cell const & cell, RMGSymmetry::Mode mode, Cell out[4])
{
	int const total = RMGSymmetry::Copy_Count(mode);
	int count = 0;
	for (int copy = 0; copy < total; copy++) {
		Cell const mapped = Symmetry_Transform(cell, mode, copy);
		bool seen = false;
		for (int i = 0; i < count; i++) {
			if (out[i] == mapped) {
				seen = true;
				break;
			}
		}
		if (!seen) {
			out[count++] = mapped;
		}
	}
	return(count);
}

bool Has_Symmetric_Footprint(BuildingTypeClass const * btype)
{
	return(btype != NULL && btype->Width() == btype->Height());
}

Cell Symmetry_Transform_Building(BuildingTypeClass const * btype, Cell const & anchor, RMGSymmetry::Mode mode, int copy)
{
	int const w = (btype != NULL) ? btype->Width() : 1;
	int const h = (btype != NULL) ? btype->Height() : 1;
	return(Symmetry_Transform_Footprint(anchor, w, h, mode, copy));
}

int Symmetry_Building_Orbit(BuildingTypeClass const * btype, Cell const & anchor, RMGSymmetry::Mode mode, Cell out[4], bool const copy_mask[4] = NULL)
{
	if (btype == NULL) {
		return(0);
	}
	int const total = RMGSymmetry::Copy_Count(mode);
	int count = 0;
	for (int copy = 0; copy < total; copy++) {
		if (copy_mask != NULL && !copy_mask[copy]) {
			continue;
		}
		if (mode == RMGSymmetry::Mode::FourWay && copy >= 2 && !Has_Symmetric_Footprint(btype)) {
			return(0);
		}
		Cell const mapped = Symmetry_Transform_Building(btype, anchor, mode, copy);
		bool seen = false;
		for (int i = 0; i < count; i++) {
			if (out[i] == mapped) {
				seen = true;
				break;
			}
		}
		if (!seen) {
			out[count++] = mapped;
		}
	}
	return(count);
}

bool Is_Symmetry_Active()
{
	return(Symmetry_Mode() != RMGSymmetry::Mode::None);
}

bool Is_Canonical_Symmetry_Cell(Cell const & cell, RMGSymmetry::Mode mode)
{
	if (mode == RMGSymmetry::Mode::None) {
		return(true);
	}
	return(RMGSymmetry::Is_Canonical_Cell(RMGSymmetry::Point{cell.X, cell.Y}, Symmetry_Center_Sum(), mode));
}

Cell Symmetry_Canonical_Cell(Cell const & cell, RMGSymmetry::Mode mode)
{
	if (mode == RMGSymmetry::Mode::None) {
		return(cell);
	}
	RMGSymmetry::Point const pt = RMGSymmetry::Canonical_Cell(RMGSymmetry::Point{cell.X, cell.Y}, Symmetry_Center_Sum(), mode);
	return(Cell(pt.X, pt.Y));
}

FacingType Symmetry_Facing(FacingType facing, RMGSymmetry::Mode mode, int copy)
{
	return((FacingType)RMGSymmetry::Transform_Facing((int)facing, mode, copy));
}

bool Is_Building_Orbit_Distinct(BuildingTypeClass const * btype, Cell const out_cells[], int count)
{
	if (btype == NULL || count <= 1) {
		return(count == 1);
	}
	Cell const * occ_a = btype->Occupy_List(true);
	if (occ_a == NULL) {
		return(false);
	}
	for (int i = 0; i < count; i++) {
		for (int j = i + 1; j < count; j++) {
			for (Cell const * a = occ_a; *a != REFRESH_EOL; a++) {
				Cell const ca = out_cells[i] + *a;
				for (Cell const * b = occ_a; *b != REFRESH_EOL; b++) {
					if (ca == out_cells[j] + *b) {
						return(false);
					}
				}
			}
		}
	}
	return(true);
}

void Mark_Building_And_Ring_Inviolate(BuildingClass const * building, Cell const & anchor, bool mark_ring)
{
	if (building == NULL || building->Class == NULL || !mark_ring) {
		return;
	}
	Cell const * occ_list = building->Class->Occupy_List(true);
	while (*occ_list != REFRESH_EOL) {
		Cell const occ = anchor + *occ_list;
		MapRegionClass::CellData::Set_Inviolate(occ);
		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell const adj = Adjacent_Cell(occ, dir);
			if (Map.In_Local_Radar(adj)) {
				CellClass * adj_cptr = &Map[adj];
				if (adj_cptr->Is_Tile_Clear() && adj_cptr->Cell_Occupier() == NULL) {
					if (!Overlay_Is_Any_Low_Bridge(adj_cptr->Overlay)) {
						adj_cptr->Overlay = OVERLAY_NONE;
						adj_cptr->OverlayData = 0;
					}
					MapRegionClass::CellData::Set_Inviolate(adj);
				}
			}
		}
		occ_list++;
	}
}

// Is there room for a tree on every part of a mirrored map? Unmended, each part takes its own tree if it can.
bool Can_Plant_Orbit(Cell const orbit[4], int count, bool keep_off_inviolate)
{
	if (count <= 1 || !RandomMapGen.SeedData.Is_Mended()) {
		return(true);
	}
	for (int k = 0; k < count; k++) {
		if (!My_In_Radar(orbit[k])) {
			return(false);
		}
		CellClass const & cell = Map[orbit[k]];
		if (cell.Cell_Occupier() != NULL || cell.Cell_Terrain(false) != NULL || cell.Overlay != OVERLAY_NONE || cell.Land_Type() == LAND_ROCK
			|| (keep_off_inviolate && MapRegionClass::Get_Cell_Data(orbit[k]).Inviolate)) {
			return(false);
		}
	}
	return(true);
}

OverlayType Narrow_Bridge_Overlay(Rect const & bridge, bool horizontal, int x, int y)
{
	int const lanes = horizontal ? bridge.Height : bridge.Width;
	LowBridgeFamily const family = lanes == 1 ? LowBridgeFamily::Single : LowBridgeFamily::Narrow;
	int const along = horizontal ? x - bridge.X : y - bridge.Y;
	int const length = horizontal ? bridge.Width : bridge.Height;
	if (along == 0) return Low_Bridge_Piece_Overlay(family, horizontal ? 21 : 23);
	if (along == length - 1) return Low_Bridge_Piece_Overlay(family, horizontal ? 19 : 25);
	return Low_Bridge_Piece_Overlay(family, horizontal ? 1 + x % 4 : 10 + y % 4);
}


bool Can_Place_Linked_Bridge_Hut(Cell const & cell, Rect const * bridge, bool planned = false, bool horizontal = false)
{
	if (!My_In_Radar(cell)) {
		return(false);
	}
	CellClass const & c = Map[cell];
	if (c.Ramp != RAMP_NONE || c.Land_Type() == LAND_ROCK) {
		return(false);
	}
	LowBridge::Box box{};
	LowBridge::Box const * target = NULL;
	if (bridge != NULL && bridge->Width > 0 && bridge->Height > 0) {
		box = LowBridge::Box{bridge->X, bridge->Y, bridge->Width, bridge->Height};
		target = &box;
	}
	return(RMGHut::Linked_To_Destroyable_Low_Bridge(
		cell.X, cell.Y, c.Height,
		[](int px, int py) { return(My_In_Radar(Cell(px, py))); },
		[&](int px, int py) {
			if (planned && target != nullptr && RMGHut::In_Box(px, py, *target)) {
				return Narrow_Bridge_Overlay(*bridge, horizontal, px, py);
			}
			return Map[Cell(px, py)].Overlay;
		},
		[](int px, int py) { return(Map[Cell(px, py)].Height); },
		target,
		0));
}

void Restore_Bridge_And_Building_Inviolates(bool mark_ring)
{
	if (!mark_ring) {
		return;
	}
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (Overlay_Is_Any_Low_Bridge(cptr->Overlay)) {
			MapRegionClass::CellData::Set_Inviolate(cptr->CellID);
		}
	}
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * bld = Buildings[i];
		if (bld != NULL && !bld->IsInLimbo) {
			Mark_Building_And_Ring_Inviolate(bld, bld->Get_Cell(), true);
		}
	}
}

template<class SiteOk>
bool Place_Building_Orbit(StructType bindex, HouseClass * house, Cell const & anchor, double health_ratio, RMGSymmetry::Mode mode, bool mark_ring, SiteOk && site_ok, std::vector<BuildingClass *> * out_placed = NULL, bool const copy_mask[4] = NULL)
{
	if (bindex == STRUCT_NONE || house == NULL) {
		return(false);
	}
	BuildingTypeClass * btype = BuildingTypes[bindex];
	if (btype == NULL) {
		return(false);
	}

	Cell out_cells[4];
	int const count = Symmetry_Building_Orbit(btype, anchor, mode, out_cells, copy_mask);
	if (count <= 0 || !Is_Building_Orbit_Distinct(btype, out_cells, count)) {
		return(false);
	}
	for (int i = 0; i < count; i++) {
		if (!site_ok(out_cells[i])) {
			return(false);
		}
	}

	BuildingClass * created[4] = {NULL, NULL, NULL, NULL};
	for (int i = 0; i < count; i++) {
		created[i] = new BuildingClass(btype, house);
		if (created[i] == NULL || !created[i]->Unlimbo(Coord(out_cells[i], 0))) {
			if (created[i] != NULL) {
				delete created[i];
				created[i] = NULL;
			}
			for (int j = i - 1; j >= 0; j--) {
				created[j]->Limbo();
				delete created[j];
			}
			return(false);
		}
	}

	for (int i = 0; i < count; i++) {
		created[i]->Strength = (int)((double)created[i]->Class->MaxStrength * health_ratio);
		created[i]->Mark(MARK_CHANGE);
		if (RandomMapGen.SeedData.Is_Mended()) {
			for (Cell const * list = btype->Occupy_List(true); *list != REFRESH_EOL; list++) {
				CellClass & under = Map[out_cells[i] + *list];
				if (under.Tiberium_Type_Here() != TIBERIUM_NONE) {
					under.Overlay = OVERLAY_NONE;
					under.OverlayData = 0;
				}
			}
		}
		Mark_Building_And_Ring_Inviolate(created[i], out_cells[i], mark_ring);
		if (out_placed != NULL) {
			out_placed->push_back(created[i]);
		}
	}
	return(true);
}

void Mirror_Water_Or_Ice_Region(int source_region, int dest_region, bool is_ice, RMGSymmetry::Mode mode)
{
	if (mode == RMGSymmetry::Mode::None) {
		return;
	}
	struct RawTile {
		Cell Pos;
		IsometricTileType Tile;
		unsigned char SubTile;
		WaterBodyType Body;
	};
	std::vector<RawTile> cells;
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const c = cptr->CellID;
		if (MapRegionClass::CellData::Get_Region(c) == source_region) {
			cells.push_back(RawTile{c, cptr->ITType, cptr->SubTile, MapRegionClass::Get_Cell_Data(c).WaterBody});
			MapRegionClass::CellData::Set_Region(c, dest_region);
			if (is_ice) {
				cptr->IsIceGrowthAllowed = true;
			}
		}
	}

	int const copy_count = RMGSymmetry::Copy_Count(mode);
	for (RawTile const & src : cells) {
		for (int copy = 1; copy < copy_count; copy++) {
			Cell const tc = Symmetry_Transform(src.Pos, mode, copy);
			if (My_In_Radar(tc)) {
				CellClass & dst = Map[tc];
				dst.ITType = src.Tile;
				dst.SubTile = src.SubTile;
				if (is_ice) {
					dst.IsIceGrowthAllowed = true;
				}
				MapRegionClass::CellData::Set_Region(tc, dest_region);
				MapRegionClass::Get_Cell_Data(tc).WaterBody = src.Body;
			}
		}
	}
}

bool Symmetrize_Cell_Heights(RMGSymmetry::Mode mode, bool merge_max)
{
	if (mode == RMGSymmetry::Mode::None) {
		return(false);
	}
	bool changed = false;
	int const copy_count = RMGSymmetry::Copy_Count(mode);
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const c = cptr->CellID;
		if (!My_In_Radar(c) || !Is_Canonical_Symmetry_Cell(c, mode)) {
			continue;
		}
		Cell orb[4];
		int n = 0;
		bool has_water = false;
		for (int copy = 0; copy < copy_count; copy++) {
			Cell const tc = Symmetry_Transform(c, mode, copy);
			if (!My_In_Radar(tc)) {
				continue;
			}
			bool seen = false;
			for (int i = 0; i < n; i++) {
				if (orb[i] == tc) {
					seen = true;
					break;
				}
			}
			if (!seen) {
				orb[n++] = tc;
				if (Map[tc].Is_Tile_With_Water() || Map[tc].Is_Tile_Swamp()) {
					has_water = true;
				}
			}
		}
		if (has_water || n <= 1) {
			continue;
		}
		char target_h = Map[orb[0]].Height;
		if (merge_max) {
			for (int i = 1; i < n; i++) {
				if (Map[orb[i]].Height > target_h) {
					target_h = Map[orb[i]].Height;
				}
			}
		}
		for (int i = 0; i < n; i++) {
			if (Map[orb[i]].Height != target_h) {
				Map[orb[i]].Height = target_h;
				changed = true;
			}
		}
	}
	return(changed);
}


// Populates an RMGHeights::Grid from the current map heights and water/swamp flags.
void Load_Height_Grid(RMGHeights::Grid & grid)
{
	int const extent = Map.Cell_Extent();
	grid.Set_Size(extent, extent);
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const c = cptr->CellID;
		if (!My_In_Radar(c) || !grid.In(c.X, c.Y)) continue;
		int const idx = grid.Index(c.X, c.Y);
		grid.Valid[idx] = 1;
		grid.Height[idx] = cptr->Height;
		if (cptr->Is_Tile_With_Water() || cptr->Is_Tile_Swamp()) {
			grid.Fixed[idx] = 1;
		}
	}
}


bool Apply_Height_Grid(RMGHeights::Grid const & grid)
{
	bool changed = false;
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const c = cptr->CellID;
		if (!My_In_Radar(c) || !grid.In(c.X, c.Y)) continue;
		char const h = (char)grid.Height[grid.Index(c.X, c.Y)];
		if (cptr->Height != h) {
			cptr->Height = h;
			changed = true;
		}
	}
	return(changed);
}


// Steps down any >= 2-cliff height jump into a clean terrace so Build_All_Cliffs can wall
// both tiers without leaving holes.
bool Separate_Steep_Heights(RMGSymmetry::Mode mode)
{
	static constexpr int FORWARD[4][2] = {{1, 0}, {0, 1}, {1, 1}, {-1, 1}};
	bool steep = false;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL && !steep; cptr = Map.Iterate()) {
		Cell const c = cptr->CellID;
		if (!My_In_Radar(c)) continue;
		int const h0 = cptr->Height;
		for (auto const & step : FORWARD) {
			Cell const n(c.X + step[0], c.Y + step[1]);
			if (My_In_Radar(n) && abs(h0 - (int)Map[n].Height) > RMGHeights::CLIFF_STEP) {
				steep = true;
				break;
			}
		}
	}
	if (!steep) {
		return(false);
	}

	RMGHeights::Grid grid;
	Load_Height_Grid(grid);
	if (!RMGHeights::Separate_Steep(grid, mode, Symmetry_Center_Sum())) {
		return(false);
	}
	return(Apply_Height_Grid(grid));
}


// Breaks long screen-vertical and screen-horizontal diagonal cliff staircases into short
// cardinal faces so single-variant corner cliff tiles do not repeat in long spines.
bool Break_Staircase_Heights(RMGSymmetry::Mode mode)
{
	RMGHeights::Grid grid;
	Load_Height_Grid(grid);
	if (!RMGHeights::Break_Staircase_Cliffs(grid, mode, Symmetry_Center_Sum())) {
		return(false);
	}
	return(Apply_Height_Grid(grid));
}


void Symmetrize_Hill_Heights(RMGSymmetry::Mode mode)
{
	if (mode == RMGSymmetry::Mode::None) {
		return;
	}
	int const copy_count = RMGSymmetry::Copy_Count(mode);
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const c = cptr->CellID;
		if (!My_In_Radar(c) || !Is_Canonical_Symmetry_Cell(c, mode)) {
			continue;
		}
		char const h = MapRegionClass::Get_Cell_Data(c).HillHeight;
		for (int copy = 1; copy < copy_count; copy++) {
			Cell const tc = Symmetry_Transform(c, mode, copy);
			if (My_In_Radar(tc)) {
				MapRegionClass::CellData & tdata = MapRegionClass::Get_Cell_Data(tc);
				tdata.HillHeight = (tdata.Inviolate || tdata.HillFlat) ? 0 : h;
			}
		}
	}
}

Rect Ramp_Bounds_For_Spec(RMGSymmetry::RampSpec const & spec)
{
	Cell const c1(spec.C1.X, spec.C1.Y);
	Cell const c2(spec.C2.X, spec.C2.Y);
	switch (spec.Kind) {
		case RMGSymmetry::RampKind::South:
			return(Rect(c1.X - 5, std::min(c1.Y, c2.Y) - 3, c2.X - c1.X + 9, std::max(c1.Y, c2.Y) - std::min(c1.Y, c2.Y) + 11));
		case RMGSymmetry::RampKind::East:
			return(Rect(std::min(c1.X, c2.X) - 3, c2.Y - 4, std::max(c1.X, c2.X) - std::min(c1.X, c2.X) + 11, c1.Y - c2.Y + 9));
		case RMGSymmetry::RampKind::North:
			return(Rect(c2.X - 4, std::min(c1.Y, c2.Y) - 7, c1.X - c2.X + 8, std::max(c1.Y, c2.Y) - std::min(c1.Y, c2.Y) + 11));
		case RMGSymmetry::RampKind::West:
			return(Rect(std::min(c1.X, c2.X) - 7, c1.Y - 4, std::max(c1.X, c2.X) - std::min(c1.X, c2.X) + 11, c2.Y - c1.Y + 9));
		case RMGSymmetry::RampKind::CornerSE:
			if (c2.X - c1.X < 3 || c1.Y - c2.Y < 3) return(Rect());
			return(Rect(c1.X - 2, c2.Y - 2, (c2.X - c1.X) + 10, (c1.Y - c2.Y) + 10));
		case RMGSymmetry::RampKind::CornerNE:
			if (c1.X - c2.X < 3 || c1.Y - c2.Y < 3) return(Rect());
			return(Rect(c2.X - 2, c2.Y - 7, (c1.X - c2.X) + 10, (c1.Y - c2.Y) + 10));
		case RMGSymmetry::RampKind::CornerNW:
			if (c1.X - c2.X < 3 || c2.Y - c1.Y < 3) return(Rect());
			return(Rect(c2.X - 7, c1.Y - 7, (c1.X - c2.X) + 10, (c2.Y - c1.Y) + 10));
		case RMGSymmetry::RampKind::CornerSW:
			if (c2.X - c1.X < 3 || c2.Y - c1.Y < 3) return(Rect());
			return(Rect(c1.X - 7, c1.Y - 4, (c2.X - c1.X) + 10, (c2.Y - c1.Y) + 10));
	}
	return(Rect());
}

bool Rects_Overlap(Rect const & a, Rect const & b)
{
	return(a.X < b.X + b.Width && a.X + a.Width > b.X && a.Y < b.Y + b.Height && a.Y + a.Height > b.Y);
}

void Transform_Footprint_Dims(int w, int h, RMGSymmetry::Mode mode, int copy, int & out_w, int & out_h)
{
	if (mode == RMGSymmetry::Mode::FourWay && (copy == 2 || copy == 3)) {
		out_w = h;
		out_h = w;
	} else {
		out_w = w;
		out_h = h;
	}
}

bool Transform_Paved_Road_Tile(IsometricTileType ittype, Cell const & origin, RMGSymmetry::Mode mode, int copy, IsometricTileType & out_tile, Cell & out_origin)
{
	if (ittype < 0 || ittype >= IsometricTileTypes.Count() || IsometricTileTypes[ittype] == NULL) {
		return(false);
	}
	IsometricTileTypeClass const * itype = IsometricTileTypes[ittype];
	int const w = itype->Width;
	int const h = itype->Height;
	int tw = w;
	int th = h;
	Transform_Footprint_Dims(w, h, mode, copy, tw, th);
	out_origin = Symmetry_Transform_Footprint(origin, w, h, mode, copy);
	if (mode == RMGSymmetry::Mode::None || copy == 0) {
		out_tile = ittype;
		return(true);
	}

	int const pr = IsometricTileTypeClass::PavedRoads;
	int const pre = IsometricTileTypeClass::PavedRoadEnds;
	int const med = IsometricTileTypeClass::Medians;

	auto map_180 = [&](IsometricTileType t) -> IsometricTileType {
		if (pr != ISOTILE_INVALID) {
			if (t == pr + 5) return((IsometricTileType)(pr + 7));
			if (t == pr + 7) return((IsometricTileType)(pr + 5));
			if (t == pr + 6) return((IsometricTileType)(pr + 8));
			if (t == pr + 8) return((IsometricTileType)(pr + 6));
			if (t == pr + 9) return((IsometricTileType)(pr + 10));
			if (t == pr + 10) return((IsometricTileType)(pr + 9));
			if (t == pr + 12) return((IsometricTileType)(pr + 13));
			if (t == pr + 13) return((IsometricTileType)(pr + 12));
		}
		if (pre != ISOTILE_INVALID) {
			if (t == pre + 0) return((IsometricTileType)(pre + 2));
			if (t == pre + 2) return((IsometricTileType)(pre + 0));
			if (t == pre + 1) return((IsometricTileType)(pre + 3));
			if (t == pre + 3) return((IsometricTileType)(pre + 1));
		}
		if (med != ISOTILE_INVALID) {
			if (t == med + 0) return((IsometricTileType)(med + 2));
			if (t == med + 2) return((IsometricTileType)(med + 0));
			if (t == med + 3) return((IsometricTileType)(med + 5));
			if (t == med + 5) return((IsometricTileType)(med + 3));
			if (t == med + 6) return((IsometricTileType)(med + 8));
			if (t == med + 8) return((IsometricTileType)(med + 6));
			if (t == med + 9) return((IsometricTileType)(med + 11));
			if (t == med + 11) return((IsometricTileType)(med + 9));
		}
		return(t);
	};

	auto map_swap = [&](IsometricTileType t) -> IsometricTileType {
		if (pr != ISOTILE_INVALID) {
			if (t == pr + 0) return((IsometricTileType)(pr + 1));
			if (t == pr + 1) return((IsometricTileType)(pr + 0));
			if (t == pr + 3) return((IsometricTileType)(pr + 3));
			// Reversible T-junction transpose: (x,y)->(y,x) swaps N(y=0)<->W(x=0) (pr+5<->pr+8) and S(y=2)<->E(x=2) (pr+7<->pr+6).
			if (t == pr + 5) return((IsometricTileType)(pr + 8));
			if (t == pr + 8) return((IsometricTileType)(pr + 5));
			if (t == pr + 7) return((IsometricTileType)(pr + 6));
			if (t == pr + 6) return((IsometricTileType)(pr + 7));
			if (t == pr + 9) return((IsometricTileType)(pr + 13));
			if (t == pr + 13) return((IsometricTileType)(pr + 9));
			if (t == pr + 10) return((IsometricTileType)(pr + 12));
			if (t == pr + 12) return((IsometricTileType)(pr + 10));
		}
		if (pre != ISOTILE_INVALID) {
			if (t == pre + 0) return((IsometricTileType)(pre + 3));
			if (t == pre + 3) return((IsometricTileType)(pre + 0));
			if (t == pre + 2) return((IsometricTileType)(pre + 1));
			if (t == pre + 1) return((IsometricTileType)(pre + 2));
		}
		if (med != ISOTILE_INVALID && t >= med && t < med + 14) {
			static int const swap_med[14] = { 5, 4, 3, 2, 1, 0, 11, 10, 9, 8, 7, 6, 13, 12 };
			return((IsometricTileType)(med + swap_med[t - med]));
		}
		return(t);
	};

	IsometricTileType result = ittype;
	if (copy == 1) {
		result = map_180(result);
	} else if (copy == 2) {
		result = map_swap(result);
	} else if (copy == 3) {
		result = map_180(map_swap(result));
	}

	if (result < 0 || result >= IsometricTileTypes.Count() || IsometricTileTypes[result] == NULL) {
		return(false);
	}
	if (IsometricTileTypes[result]->Width != tw || IsometricTileTypes[result]->Height != th) {
		if (w == h && tw == th && result != IsometricTileTypeClass::PaveTile) {
			return(false);
		}
		if (IsometricTileTypes[result]->Width != tw || IsometricTileTypes[result]->Height != th) {
			return(false);
		}
	}
	out_tile = result;
	return(true);
}

// May a town road piece lie on every part of a mirrored map? The ground of an image has to be like the ground of the
// piece itself, and nothing may stand on either. Fills in the images.
bool Can_Mirror_Paved_Tile(IsometricTileType ittype, Cell const & base, RMGSymmetry::Mode mode, IsometricTileType tiles[4], Cell cells[4])
{
	auto is_road_ground = [](CellClass const & cell) {
		return(cell.Is_Tile_Clear() || cell.Is_Tile_Pavement() || cell.Is_Tile_Misc_Pavement()
			|| cell.Is_Tile_Paved_Road() || cell.Is_Tile_Paved_Road_End() || cell.Is_Tile_Road_Median());
	};
	auto is_built_on = [](CellClass const & cell) {
		return(cell.Cell_Terrain(false) != NULL || cell.Cell_Building() != NULL || Overlay_Is_Any_Low_Bridge(cell.Overlay));
	};

	tiles[0] = ittype;
	cells[0] = base;
	int const w = IsometricTileTypes[ittype]->Width;
	int const h = IsometricTileTypes[ittype]->Height;
	Rect areas[4] = {Rect(base.X, base.Y, w, h)};
	for (int copy = 1; copy < RMGSymmetry::Copy_Count(mode); copy++) {
		if (!Transform_Paved_Road_Tile(ittype, base, mode, copy, tiles[copy], cells[copy])) {
			return(false);
		}
		areas[copy] = Rect(cells[copy].X, cells[copy].Y, IsometricTileTypes[tiles[copy]]->Width, IsometricTileTypes[tiles[copy]]->Height);
		for (int other = 0; other < copy; other++) {
			if (Rects_Overlap(areas[copy], areas[other])) {
				return(false);
			}
		}
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				Cell const own = base + Cell(x, y);
				Cell const image = Symmetry_Transform(own, mode, copy);
				if (!My_In_Radar(own) || !My_In_Radar(image) || !is_road_ground(Map[image]) || Map[image].Height != Map[own].Height
					|| is_built_on(Map[own]) || is_built_on(Map[image])) {
					return(false);
				}
			}
		}
	}
	return(true);
}


void Place_Symmetric_Paved_Tile(IsometricTileType ittype, Cell const & base, RMGSymmetry::Mode mode)
{
	if (mode != RMGSymmetry::Mode::None && RandomMapGen.SeedData.Is_Mended()) {
		IsometricTileType tiles[4];
		Cell cells[4];
		if (Can_Mirror_Paved_Tile(ittype, base, mode, tiles, cells)) {
			for (int copy = 0; copy < RMGSymmetry::Copy_Count(mode); copy++) {
				MapGeneratorClass::Place_Tile(tiles[copy], cells[copy]);
			}
		}
		return;
	}
	MapGeneratorClass::Place_Tile(ittype, base);
	if (mode == RMGSymmetry::Mode::None) {
		return;
	}
	int const copies = RMGSymmetry::Copy_Count(mode);
	for (int copy = 1; copy < copies; copy++) {
		IsometricTileType mapped = ISOTILE_NONE;
		Cell mapped_cell;
		if (Transform_Paved_Road_Tile(ittype, base, mode, copy, mapped, mapped_cell)) {
			IsometricTileTypeClass const * mt = IsometricTileTypes[mapped];
			if (mt != NULL && MapGeneratorClass::Is_Cell_Area_Clear(Rect(mapped_cell.X, mapped_cell.Y, mt->Width, mt->Height), false)) {
				MapGeneratorClass::Place_Tile(mapped, mapped_cell);
			} else if (mt != NULL && My_In_Radar(mapped_cell)) {
				bool ok = true;
				for (int y = 0; y < mt->Height && ok; y++) {
					for (int x = 0; x < mt->Width && ok; x++) {
						Cell const c = mapped_cell + Cell(x, y);
						if (!My_In_Radar(c) || Map[c].Is_Tile_With_Water() || Map[c].Is_Tile_Cliff()
							|| Map[c].Overlay != OVERLAY_NONE || Map[c].Cell_Occupier() != NULL
							|| Map[c].Height != Map[base].Height) {
							ok = false;
						}
					}
				}
				if (ok) {
					MapGeneratorClass::Place_Tile(mapped, mapped_cell);
				}
			}
		}
	}
}

std::set<std::pair<int, int>> * ActiveBridgedPairs = NULL;
std::map<std::pair<int, int>, int> * ActiveRampCounts = NULL;

// The pairs of regions a ramp or a bridge joins, kept only for a map that joins its cut off regions.
std::set<std::pair<int, int>> * ActiveJoins = NULL;

void Note_Join(int id1, int id2)
{
	if (ActiveJoins != NULL) {
		ActiveJoins->insert(std::make_pair(std::min(id1, id2), std::max(id1, id2)));
	}
}

bool Carve_Ramp_Spec(MapRegionClass * hi_region, RMGSymmetry::RampSpec const & spec, int lo_id)
{
	if (hi_region == NULL) {
		return(false);
	}
	Cell const c1(spec.C1.X, spec.C1.Y);
	Cell const c2(spec.C2.X, spec.C2.Y);
	switch (spec.Kind) {
		case RMGSymmetry::RampKind::South:    return(hi_region->Build_South_Ramp(c1, c2, lo_id));
		case RMGSymmetry::RampKind::East:     return(hi_region->Build_East_Ramp(c1, c2, lo_id));
		case RMGSymmetry::RampKind::North:    return(hi_region->Build_North_Ramp(c1, c2, lo_id));
		case RMGSymmetry::RampKind::West:     return(hi_region->Build_West_Ramp(c1, c2, lo_id));
		case RMGSymmetry::RampKind::CornerSE: return(hi_region->Build_Corner_Ramp_SE(c1, c2, lo_id));
		case RMGSymmetry::RampKind::CornerNE: return(hi_region->Build_Corner_Ramp_NE(c1, c2, lo_id));
		case RMGSymmetry::RampKind::CornerNW: return(hi_region->Build_Corner_Ramp_NW(c1, c2, lo_id));
		case RMGSymmetry::RampKind::CornerSW: return(hi_region->Build_Corner_Ramp_SW(c1, c2, lo_id));
	}
	return(false);
}

// The cells the last tiberium field was laid on, each once, and its tree. The field's spread marks do not serve: a
// field that starts over wipes them.
std::vector<Cell> TiberiumPatchCells;
Cell TiberiumPatchTree = CELL_NONE;


// The offsets of the cells up to five away, nearest first.
std::vector<Cell> const & Near_Offsets(void)
{
	static std::vector<Cell> const offsets = [] {
		std::vector<Cell> list;
		for (int y = -5; y <= 5; y++) {
			for (int x = -5; x <= 5; x++) {
				if (x * x + y * y <= 5 * 5) {
					list.push_back(Cell(x, y));
				}
			}
		}
		std::stable_sort(list.begin(), list.end(), [](Cell const & a, Cell const & b) {
			return(a.X * a.X + a.Y * a.Y < b.X * b.X + b.Y * b.Y);
		});
		return(list);
	}();
	return(offsets);
}


// The free ground nearest a cell, for a tiberium tree whose mirrored cell cannot take it, or CELL_NONE.
Cell Nearest_Tree_Cell(Cell const & cell)
{
	for (Cell const & offset : Near_Offsets()) {
		Cell const c = cell + offset;
		if (!Map.In_Local_Radar(c, true) || !MapRegionClass::CellData::Is_Not_Inviolate(c)) {
			continue;
		}
		CellClass & cellref = Map[c];
		if (cellref.Is_Tile_Clear() && cellref.Cell_Terrain(false) == NULL && cellref.Cell_Occupier() == NULL
			&& !Overlay_Is_Any_Low_Bridge(cellref.Overlay)) {
			return(c);
		}
	}
	return(CELL_NONE);
}


void Mirror_Tiberium_Patch(int patch_id, RMGSymmetry::Mode mode, bool const copy_mask[4] = NULL)
{
	bool const mended = RandomMapGen.SeedData.Is_Mended();
	if (mode == RMGSymmetry::Mode::None) {
		return;
	}
	struct TibCellInfo {
		Cell Pos;
		OverlayType Overlay;
		unsigned char OverlayData;
		TerrainTypeClass const * Terrain;
		UnitTypeClass const * Unit;
		InfantryTypeClass const * Infantry;
	};
	std::vector<TibCellInfo> src_cells;
	auto note_cell = [&](CellClass * cptr) {
		Cell const c = cptr->CellID;
		TibCellInfo info{};
		info.Pos = c;
		info.Overlay = (cptr->Tiberium_Type_Here() != TIBERIUM_NONE) ? cptr->Overlay : OVERLAY_NONE;
		info.OverlayData = cptr->OverlayData;
		TerrainClass * terr = cptr->Cell_Terrain(false);
		info.Terrain = (terr != NULL && (!mended || c == TiberiumPatchTree)) ? terr->Class : NULL;
		ObjectClass * occ = cptr->Cell_Occupier();
		if (occ != NULL && occ->What_Am_I() == RTTI_UNIT) {
			info.Unit = ((UnitClass *)occ)->Class;
		} else if (occ != NULL && occ->What_Am_I() == RTTI_INFANTRY) {
			info.Infantry = ((InfantryClass *)occ)->Class;
		}
		if (info.Overlay != OVERLAY_NONE || info.Terrain != NULL || info.Unit != NULL || info.Infantry != NULL) {
			src_cells.push_back(info);
		}
	};
	if (mended) {
		for (Cell const & c : TiberiumPatchCells) {
			note_cell(&Map[c]);
		}
	} else {
		Map.Reset_Iterator();
		for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			if (RandomMapGen.Get_Cell_Data_Spread(cptr->CellID) == patch_id) {
				note_cell(cptr);
			}
		}
	}

	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	int const total_copies = RMGSymmetry::Copy_Count(mode);
	for (TibCellInfo const & src : src_cells) {
		for (int copy = 1; copy < total_copies; copy++) {
			if (copy_mask != NULL && !copy_mask[copy]) {
				continue;
			}
			Cell tc = Symmetry_Transform(src.Pos, mode, copy);
			if (tc == src.Pos) {
				continue;
			}
			if (mended && src.Terrain != NULL) {
				tc = Nearest_Tree_Cell(tc);
				if (tc == CELL_NONE) {
					continue;
				}
			}
			if (!Map.In_Local_Radar(tc, true)) {
				continue;
			}
			CellClass * dst = &Map[tc];
			if (!dst->Is_Tile_Clear() || !MapRegionClass::CellData::Is_Not_Inviolate(tc)) {
				continue;
			}
			if (src.Terrain != NULL) {
				if (dst->Cell_Terrain(false) == NULL && dst->Cell_Occupier() == NULL && !Overlay_Is_Any_Low_Bridge(dst->Overlay)) {
					dst->Overlay = OVERLAY_NONE;
					dst->OverlayData = 0;
					new TerrainClass(src.Terrain, tc);
				}
			} else if (src.Overlay != OVERLAY_NONE) {
				if (dst->Overlay == OVERLAY_NONE && dst->Cell_Terrain(false) == NULL) {
					dst->Overlay = src.Overlay;
					dst->OverlayData = src.OverlayData;
				} else if (mended && dst->Tiberium_Type_Here() != TIBERIUM_NONE) {
					// The field thickened an older one, or meets its own mirror image.
					dst->OverlayData = std::max(dst->OverlayData, src.OverlayData);
				}
			}
			if (neutral != NULL && dst->Cell_Occupier() == NULL) {
				if (src.Unit != NULL) {
					UnitClass * u = new UnitClass(src.Unit, neutral);
					if (!u->Unlimbo(tc.As_Coord(), (Dir256)(Symmetry_Facing(FACING_N, mode, copy) * DIR_STEP_8))) {
						delete u;
					}
				} else if (src.Infantry != NULL) {
					InfantryClass * inf = new InfantryClass(src.Infantry, neutral);
					if (!inf->Unlimbo(tc.As_Coord(), (Dir256)(Symmetry_Facing(FACING_N, mode, copy) * DIR_STEP_8))) {
						delete inf;
					}
				}
			}
		}
	}
}

} // namespace



struct DirtRoadLink {
	DirtRoadLink(void);
	DirtRoadLink(Cell const & cell, FacingType dir);
	DirtRoadLink(DirtRoadLink const & that);

	Cell Offset;
	FacingType Facing;
};


struct DirtRoadTile {
	DirtRoadTile(DirtRoadLink const & link1);
	DirtRoadTile(DirtRoadLink const & link1, DirtRoadLink const & link2);
	DirtRoadTile(DirtRoadLink const & link1, DirtRoadLink const & link2, DirtRoadLink const & link3);
	DirtRoadTile(DirtRoadLink const & link1, DirtRoadLink const & link2, DirtRoadLink const & link3, DirtRoadLink const & link4);
	DirtRoadTile(void);
	~DirtRoadTile(void);

	int Count;
	DirtRoadLink * Links;
	IsometricTileType ITType;
};


struct DirtRoadNode {
	DirtRoadNode(void);
	DirtRoadNode(IsometricTileType road_tile, Cell const & origin, IsometricTileType cap_tile, Cell const & cap_origin, int link_index);
	DirtRoadNode(DirtRoadNode const & that);

	IsometricTileType Tile;
	Cell Origin;
	IsometricTileType CapTile;
	Cell CapOrigin;
	int BackLinkIndex;
};


extern DirtRoadTile DirtRoadTiles[];


/// Gaussian (normal) random number generator using the Marsaglia polar form of the Box-Muller transform.
class NormalDistribution
{
	public:
		NormalDistribution(double (*function)(void));
		double operator() (void);

		bool HasSpare;
		double Spare;
		double (*Rand)(void);
};


NormalDistribution RMGGaussian(Random_Fraction);

int MapRegionClass::MapStartDiagonal;
int MapRegionClass::MapEndDiagonal;

MapRegionClass::CellData *RMGCellData;

int MapRegionClass::TotalCount;

DynamicVectorClass<MapRegionClass *> MapRegionClass::MapRegions;
DynamicVectorClass<Cell> * TiberiumLayoutCells;

// The live regions by their number, for From_ID; a destroyed region leaves NULL.
static std::vector<MapRegionClass *> RegionsByID;

// While the regions are being joined: the cells each region owns, by its number. A list may still hold cells the
// region has lost since, and holds the cells it won at its end, out of order and possibly twice.
struct RegionCellList
{
	std::vector<Cell> Cells;
	bool Sorted = true;
};
static std::vector<RegionCellList> * ActiveRegionCells = NULL;


// Adds a cell to a list of any length without copying the list each time a fixed step fills up.
static void Add_Region_Cell(DynamicVectorClass<Cell> & cells, Cell const & cell)
{
	if (cells.Count() >= cells.Length()) {
		cells.Set_Growth_Step(std::max(64, cells.Length()));
	}
	cells.Add(cell);
}


/// <summary>
/// Creates a cleared working record for a map cell.
/// This routine puts the cell into the state the random map generator expects to find it in
/// before any region has laid claim to it -- unowned, flat, unforested and with no tile
/// placed on it yet.
/// </summary>
MapRegionClass::CellData::CellData(void) :
	CellID(0,0),
	HillHeight(0),
	HillVolatility(0),
	GreenTileChance(0),
	SandTileChance(0),
	RoughTileChance(0),
	ForestChance(0),
	RegionID(0),
	SpreadID(0),
	WaterMask(-1),
	Interior(false),
	Inviolate(false),
	StartGround(false),
	HillFlat(false),
	TilePlaced(false),
	Forested(false),
	Iced(false),
	InFillArea(false),
	InFillReach(true),
	CanExpand(false),
	WaterBody(WATER_BODY_NONE),
	IsDryRiver(false),
	Beach(RMGCoast::Coast::NONE),
	CliffStretch(0)
{
	//nothing
}

void Init_Dirt_Roads(void);
int Dirt_Road_Tile_Index(IsometricTileType ittype);


/// <summary>
/// Fetches a random cell from anywhere on the map.
/// Slots the generator never filled in are passed over, so the cell handed back is
/// always a real one.
/// </summary>
/// <returns>Returns with the cell picked, chosen uniformly from the mapped cells.</returns>
Cell MapRegionClass::Pick_Random_Map_Cell(void)
{
	int grid_size = MapCellStride * MapCellStride;
	unsigned int index;
	do {
		index = Pick_Random_UInt(0, grid_size - 1);
	} while (RMGCellData[index].CellID == Cell(0,0) || RMG_Is_Beyond_Edge(RMGCellData[index].CellID));
	return(RMGCellData[index].CellID);
}


/// <summary>
/// Fetches a random clear cell from anywhere on the map.
/// This is the map wide counterpart of Pick_Random_Clear_Cell, for callers that do not
/// care which region the cell falls in. The search gives up rather than blocking if the
/// map is congested.
/// </summary>
/// <returns>Returns with the clear cell found, or Cell(0,0) if the map has none to
/// spare.</returns>
Cell MapRegionClass::Pick_Random_Clear_Map_Cell(void)
{
	int tries = 0;
	while (true) {
		Cell cell = Pick_Random_Map_Cell();
		if (++tries > 200) {
			return(Cell(0,0));
		}
		if (Map[cell].Is_Tile_Clear()) {
			return(cell);
		}
	}
}


/// <summary>
/// Constructs a map region grown from a seed cell.
/// The region takes its terrain from the seed and joins the generator's list of regions,
/// which is what the map generator later grows, merges and scores.
/// </summary>
/// <param name="cell">The seed cell the region starts out from.</param>
MapRegionClass::MapRegionClass(Cell cell) :
	NeighborRegions(0),
	ID(TotalCount),
	CellCount(0),
	CellHeight(Map[cell].Height),
	ContainsWater(Map[cell].Is_Tile_With_Water()),
	Position(cell),
	Unsplittable(false),
	HasConnections(true),
	SplitCount(0),
	Discardable(false),
	Cells(),
	RegionBounds(0,0,0,0)
{
	if ((int)RegionsByID.size() <= ID) {
		RegionsByID.resize(ID + 1, NULL);
	}
	RegionsByID[ID] = this;

	TotalCount++;
	MapRegions.Add(this);
}


/// <summary>
/// Destructor. Removes this region from the global MapRegions list.
/// </summary>
MapRegionClass::~MapRegionClass(void)
{
	if (From_ID(ID) == this) {
		RegionsByID[ID] = NULL;
	}
	MapRegions.Delete(this);
}


/// <summary>
/// Removes every map region the generator has built.
/// This routine wipes the slate between generation attempts, so that a fresh run starts
/// with no regions at all and its region numbering back at zero.
/// </summary>
void MapRegionClass::Delete_All_Regions(void)
{
	MapRegionClass::TotalCount = 0;

	if (TiberiumLayoutCells != NULL) {
		delete TiberiumLayoutCells;
		TiberiumLayoutCells = NULL;
	}

	for (int i = MapRegionClass::MapRegions.Count() - 1; i >= 0; i--) {
		MapRegionClass * region = MapRegionClass::MapRegions[i];
		if (region != NULL) {
			delete region;
		}
	}
}


// Town placement consults Is_Not_Inviolate. Keep its temporary exclusion separate
// from the permanent reservations that the mender and slope pass must respect.
static bool ProtectTownSlopes = false;

/// <summary>
/// Determines if the generator may still alter this cell.
/// </summary>
/// <returns>bool; Is the cell still unprotected?</returns>
bool MapRegionClass::CellData::Is_Not_Inviolate(Cell const &cell)
{
	return !MapRegionClass::Get_Cell_Data(cell).Inviolate && !(ProtectTownSlopes && RMG_Is_Urban_Setback(cell.X, cell.Y));
}


/// <summary>
/// Determines if the cell lies well in from the edge of its region.
/// The interior flag is what keeps lake seeding off the fringe of the ground it grows on.
/// </summary>
/// <returns>bool; Does the cell lie in the interior?</returns>
bool MapRegionClass::CellData::Is_Interior(Cell const &cell)
{
	return(MapRegionClass::Get_Cell_Data(cell).Interior);
}


/// <summary>
/// Protects a cell from further alteration.
/// This routine is used to pin down a cell the generator has finished with, so that a
/// later pass leaves it alone.
/// </summary>
void MapRegionClass::CellData::Set_Inviolate(Cell const &cell)
{
	MapRegionClass::Get_Cell_Data(cell).Inviolate = true;
}


/// <summary>
/// Lifts the protection from a cell.
/// This routine is the counterpart of Set_Inviolate, and hands a pinned down cell back to
/// the passes that follow.
/// </summary>
void MapRegionClass::CellData::Clear_Inviolate(Cell const &cell)
{
	MapRegionClass::Get_Cell_Data(cell).Inviolate = false;
}


/// <summary>
/// Lifts the protection from every cell on the map.
/// This routine is used between generator passes, when cells that an earlier pass pinned
/// down are meant to become fair game again.
/// </summary>
void MapRegionClass::CellData::Clear_Inviolates(void)
{
	int grid_size = MapCellStride * MapCellStride;
	for (int i = 0; i < grid_size; i++) {
		MapRegionClass::Get_Cell_Data(i).Inviolate = false;
	}
}


/// <summary>
/// Fetches the generator's working record for a cell.
/// Every cell carries one of these records for as long as the random map generator is
/// running. It is where region ownership, the terrain chances and the protection flag
/// live, and every other routine here reaches its cell through this one.
/// </summary>
/// <returns>Returns with a reference to the cell's working record.</returns>
MapRegionClass::CellData & MapRegionClass::Get_Cell_Data(Cell const & cell)
{
	return(RMGCellData[cell.X + cell.Y * MapCellStride]);
}


/// <summary>
/// Fetches the generator's working record for a grid slot.
/// This is the raw index overload, for callers that are already walking the cell data
/// grid rather than holding a cell.
/// </summary>
/// <param name="index">The slot within the cell data grid.</param>
/// <returns>Returns with a reference to the working record at that slot.</returns>
MapRegionClass::CellData & MapRegionClass::Get_Cell_Data(int index)
{
	return(RMGCellData[index]);
}


/// <summary>
/// Brings every region's cell tally back in step with the grid.
/// Regions hand cells back and forth as they grow, merge and split, which leaves the
/// running counts stale. Use this routine to re-establish them.
/// </summary>
void MapRegionClass::Recount_All_Cells(void)
{
	for (int r = 0; r < MapRegions.Count(); r++) {
		MapRegions[r]->CellCount = 0;
	}

	int grid_size = MapCellStride * MapCellStride;
	for (int i = 0; i < grid_size; i++) {
		if (RMGCellData[i].CellID != Cell(0,0)) {
			MapRegionClass * region = From_ID(RMGCellData[i].RegionID);
			if (region != NULL) {
				region->CellCount++;
			}
		}
	}
}


/// <summary>
/// Fetches a random cell belonging to this region.
/// </summary>
/// <returns>Returns with the cell picked, chosen uniformly from the region's cells.</returns>
Cell MapRegionClass::Pick_Random_Cell(void)
{
	int grid_size = MapCellStride * MapCellStride;
	unsigned int index = 0;
	do {
		index = Pick_Random_UInt(0, grid_size - 1);
	} while (RMGCellData[index].RegionID != ID || RMGCellData[index].CellID == Cell(0,0));

	return(RMGCellData[index].CellID);
}


/// <summary>
/// Fetches a random clear cell from this region.
/// This routine is used when the generator needs somewhere unobstructed to place
/// something. The search gives up rather than blocking if the region is congested.
/// </summary>
/// <returns>Returns with the clear cell found, or Cell(0,0) if the region has none to
/// spare.</returns>
Cell MapRegionClass::Pick_Random_Clear_Cell(void)
{
	int tries = 0;
	while (true) {
		Cell cell = Pick_Random_Cell();
		if (++tries > 200) {
			return(Cell(0,0));
		}
		if (Map[cell].Is_Tile_Clear()) {
			return(cell);
		}
	}
}


/// <summary>
/// Fetches a random clear cell from the interior of this region.
/// This routine is used where the generator must keep well away from the region's edges.
/// The search gives up rather than blocking if the interior is congested.
/// </summary>
/// <returns>Returns with the clear interior cell found, or Cell(0,0) if the region has
/// none to spare.</returns>
Cell MapRegionClass::Pick_Random_Clear_Interior_Cell(void)
{
	int grid_size = MapCellStride * MapCellStride;
	int tries = 0;
	while (true) {
		MapRegionClass::CellData const & data = RMGCellData[Pick_Random_UInt(0, grid_size - 1)];
		if (++tries >= 100) {
			return(Cell(0,0));
		}
		if (data.RegionID == ID && data.CellID != Cell(0, 0) && data.Interior) {
			if (Map[data.CellID].Is_Tile_Clear()) {
				return(data.CellID);
			}
		}
	}
}


/// <summary>
/// Fetches a random clear cell lying within a movement zone.
/// This routine is used when the generator needs somewhere unobstructed that is also
/// reachable -- a starting point, or anything that would be useless marooned. The search
/// gives up rather than blocking if nothing suitable turns up.
/// </summary>
/// <param name="zone">The movement zone the cell must lie within.</param>
/// <param name="region_id">The region the cell must belong to, or -1 to accept any region.</param>
/// <returns>Returns with the cell found, or Cell(0,0) if the zone has none to spare.</returns>
Cell MapRegionClass::Pick_Random_Clear_Cell_In_Zone(int zone, int region_id)
{
	int grid_size = MapCellStride * MapCellStride;
	int tries = 0;
	Cell c(0,0);
	while (true) {
		MapRegionClass::CellData const & data = RMGCellData[Pick_Random_UInt(0, grid_size - 1)];
		if (++tries >= 100) {
			return(c);
		}
		CellClass & cellref = Map[data.CellID];
		if (data.CellID != c
				&& Map.Get_Cell_Zone(cellref.CellID, MZONE_NORMAL, false) == zone
				&& cellref.Is_Tile_Clear()
				&& (region_id == -1 || data.RegionID == region_id)) {
			return(data.CellID);
		}
	}
	return(c);
}


/// <summary>
/// Clears the spread markers on every cell, back to -1.
/// Every routine that spreads out from a seed cell stamps its own id here to remember which
/// cells it has already reached. This routine wipes the grid clean for the next one.
/// Note that Clear_Cell_Data_Spreads clears to zero rather than to -1.
/// </summary>
void MapRegionClass::CellData::Reset_Spreads(bool)
{
	int grid_size = MapCellStride * MapCellStride;
	for (int i = 0; i < grid_size; i++) {
		RMGCellData[i].SpreadID = -1;
	}
}


/// <summary>
/// Scores a step against a preferred direction.
/// This routine is used to steer the wandering boundary that Split_Region grows. A dash
/// of randomness is mixed into the score so that the boundary does not come out looking
/// ruler-drawn.
/// </summary>
/// <param name="cell1">The cell the step starts from.</param>
/// <param name="cell2">The cell the step ends at.</param>
/// <param name="ref_angle">The preferred direction, in radians.</param>
/// <returns>Returns with the score. It rises with both the length of the step and how
/// far the step strays from the preferred direction, so the lowest-scoring step is the
/// one that suits best.</returns>
double MapRegionClass::Get_Angle_Score(const Cell & cell1, const Cell & cell2, double ref_angle)
{
	static const double _angle_weight = 1.5;
	static const double _length_weight = 0.15;

	int dx = cell2.X - cell1.X;
	int dy = cell2.Y - cell1.Y;

	double length = std::sqrt((double)(dx * dx + dy * dy));

	double angle = (dx != 0) ? std::atan(-((double)dy / (double)dx)) : M_PI_2;
	if (dx < 0) {
		angle += M_PI;
	}

	double angle_diff = fabs(angle - ref_angle);
	while (angle_diff >= M_PI * 2) {
		angle_diff -= M_PI * 2;
	}
	if (angle_diff > M_PI) {
		angle_diff = M_PI * 2 - angle_diff;
	}

	return(RMG_RANDOM_DOUBLE2(2.5) + _length_weight * length + _angle_weight * angle_diff);
}


/// <summary>
/// Creates a region grown out from a seed cell.
/// This routine gathers up every cell reachable from the seed that shares its height and
/// its wet or dry character, and makes a region of them. A dry patch too small to be
/// worth keeping is dissolved into its surroundings instead of becoming a region, and
/// the ground under it is flattened to match.
/// </summary>
/// <param name="cptr">The cell to grow the region out from.</param>
/// <returns>Returns with the region created. NULL is returned when the patch was
/// dissolved rather than kept.</returns>
MapRegionClass *MapRegionClass::Create_Region_From_Cell(CellClass *cptr)
{
	int i;
	int region_id = MapRegionClass::TotalCount;

	std::vector<Cell> cells;
	cells.push_back(cptr->Fetch_CellID());

	bool has_water = cptr->Is_Tile_With_Water() || cptr->Is_Tile_Swamp();
	int cell_height = cptr->Height;

	// Every cell the region takes. No other cell carries its number yet.
	std::vector<Cell> taken;

	while (!cells.empty()) {
		Cell cell = cells.back();
		cells.pop_back();
		taken.push_back(cell);

		CellData::Set_Spread(cell, region_id);
		CellData::Set_Region(cell, region_id);

		Cell ncell;
		for (i = 0; i < FACING_COUNT; i++) {
			ncell = Adjacent_Cell(cell, (FacingType)i);
			CellData & ndata = MapRegionClass::Get_Cell_Data(ncell);
			if (My_In_Radar(ncell)) {
				if (ndata.RegionID == -1 && ndata.SpreadID != region_id) {
					ndata.SpreadID = region_id;
					if (Map[ncell].Height == cell_height) {
						int n_has_water = Map[ncell].Is_Tile_With_Water() || Map[ncell].Is_Tile_Swamp();
						if (!(has_water ^ n_has_water)) {
							cells.push_back(ncell);
						}
					}
				}
			}
		}
	}

	auto dissolve = [&taken](int new_id, int height) {
		for (Cell const & cell : taken) {
			CellData & data = MapRegionClass::Get_Cell_Data(cell);
			if (data.CellID == Cell(0,0)) continue;
			CellClass & ground = Map[cell];
			data.RegionID = new_id;
			data.CanExpand = false;
			ground.ITType = ISOTILE_CLEAR;
			ground.SubTile = 0;
			ground.Height = (height == -1) ? RandomMapGen.CellHeight : height;
		}
	};

	if (taken.size() < 75 && !has_water) {
		bool reset_done = false;

		if (region_id == 0) {
			DynamicVectorClass<Cell> * region_cells = RandomMapGen.Build_Region_Border_Cell_List(0);
			Cell region_cell = (*region_cells)[Pick_Random_UInt(0, region_cells->Count() - 1)];

			Cell ncell;
			for (i = 0; i < FACING_COUNT; i++) {
				ncell = Adjacent_Cell(region_cell, (FacingType)i);
				if (My_In_Radar(ncell)) {
					if (Map[ncell].Height != Map[region_cell].Height && !Map[ncell].Is_Tile_With_Water()) {
						dissolve(-1, Map[ncell].Height);
						reset_done = true;
						break;
					}
				}
			}

			delete region_cells;
		} else {
			Cell seed = cptr->Fetch_CellID();
			Cell side_cell;
			side_cell = Cell(seed.X - 1, seed.Y);
			if (!My_In_Radar(side_cell)) {
				side_cell = Cell(seed.X, seed.Y - 1);
			}

			if (My_In_Radar(side_cell)) {
				dissolve(CellData::Get_Region(side_cell), Map[side_cell].Height);
				reset_done = true;
			}
		}

		if (reset_done) {
			return(NULL);
		}
	}

	MapRegionClass * region = new MapRegionClass(cptr->Fetch_CellID());
	region->CellHeight = cell_height;
	region->ContainsWater = has_water;
	region->CellCount = 0;
	for (Cell const & cell : taken) {
		region->CellCount += (MapRegionClass::Get_Cell_Data(cell).CellID != Cell(0,0)) ? 1 : 0;
	}
	return(region);
}


/// <summary>
/// Discards every region on the map.
/// This routine strips the region assignments out of the generator's cell grid and
/// destroys the regions themselves. Use it before rebuilding the regions from scratch.
/// </summary>
void MapRegionClass::Destroy_Cell_Regions(void)
{
	if (RMGCellData != NULL) {
		int grid_size = MapCellStride * MapCellStride;
		for (int i = 0; i < grid_size; i++) {
			RMGCellData[i].RegionID = -1;
			RMGCellData[i].SpreadID = -1;
		}
	}

	for (int i = MapRegionClass::MapRegions.Count() - 1; i >= 0; i--) {
		MapRegionClass * region = MapRegionClass::MapRegions[i];
		if (region != NULL) {
			delete region;
		}
	}

	MapRegionClass::TotalCount = 0;
}


/// <summary>
/// Creates a region for every stretch of water.
/// This routine is run ahead of the land pass so that water and swamp are gathered up
/// first, leaving Create_Land_Regions to mop up whatever is left over.
/// </summary>
void MapRegionClass::Create_Water_Regions(void)
{
	int grid_size = MapCellStride * MapCellStride;

	for (int i = 0; i < grid_size; i++) {
		Cell cell = RMGCellData[i].CellID;
		CellClass *cptr = &Map[cell];
		if (RMGCellData[i].RegionID == -1 && RMGCellData[i].CellID != Cell(0,0)) {
			if (cptr->Is_Tile_With_Water() || cptr->Is_Tile_Swamp()) {
				Create_Region_From_Cell(cptr);
			}
		}
	}
}


/// <summary>
/// Creates regions out of the remaining land cells.
/// This routine is the companion to Create_Water_Regions and is run after it, so that
/// every cell the water pass left over ends up belonging to some region of land.
/// </summary>
/// <param name="unsplittable">Should the regions created be exempt from later splitting?</param>
void MapRegionClass::Create_Land_Regions(bool unsplittable)
{
	int grid_size = MapCellStride * MapCellStride;

	for (int i = 0; i < grid_size; i++) {
		if (RMGCellData[i].RegionID == -1 && RMGCellData[i].CellID != Cell(0,0)) {
			CellClass *cptr = &Map[RMGCellData[i].CellID];
			MapRegionClass *rgn = Create_Region_From_Cell(cptr);
			if (rgn != NULL) {
				rgn->Unsplittable = unsplittable;
			}
		}
	}
}


/// <summary>
/// Assigns a cell to a region.
/// This routine quietly does nothing when the generator's cell grid has not been
/// allocated.
/// </summary>
/// <param name="region_id">The region id to store.</param>
void MapRegionClass::CellData::Set_Region(Cell const &cell, int region_id)
{
	if (RMGCellData != NULL) {
		CellData & data = MapRegionClass::Get_Cell_Data(cell);
		if (ActiveRegionCells != NULL && data.RegionID != region_id && region_id >= 0 && region_id < (int)ActiveRegionCells->size()
				&& data.CellID != Cell(0,0)) {
			(*ActiveRegionCells)[region_id].Cells.push_back(cell);
			(*ActiveRegionCells)[region_id].Sorted = false;
		}
		data.RegionID = region_id;
	}
}


/// <summary>
/// Fetches the region that a cell belongs to.
/// </summary>
/// <returns>Returns with the cell's region id. -1 is returned if the generator's cell
/// grid has not been allocated.</returns>
int MapRegionClass::CellData::Get_Region(Cell const &cell)
{
	if (RMGCellData == NULL) {
		return(-1);
	}
	return(MapRegionClass::Get_Cell_Data(cell).RegionID);
}


/// <summary>
/// Marks a cell as reached by the spread currently running.
/// </summary>
/// <param name="cell">The cell to mark.</param>
/// <param name="patch_id">The id the spreading routine knows itself by.</param>
void MapRegionClass::CellData::Set_Spread(Cell const &cell, int patch_id)
{
	MapRegionClass::Get_Cell_Data(cell).SpreadID = patch_id;
}


/// <summary>
/// Fetches the spread marker for a cell.
/// A spreading routine tests this against its own id to tell whether it has already been over
/// the cell, so that it cannot double back on itself.
/// </summary>
/// <returns>Returns with the id of the spread that last reached the cell.</returns>
int MapRegionClass::CellData::Get_Spread(Cell const &cell)
{
	return(MapRegionClass::Get_Cell_Data(cell).SpreadID);
}


/// <summary>
/// Wipes this region's cells back to bare ground.
/// This routine hands every cell of the region over to another region and flattens the
/// tile underneath it, optionally setting a new height as it goes. Use it when a region
/// is being dissolved or merged away.
/// </summary>
/// <param name="new_id">The region the freed cells are handed to.</param>
/// <param name="cell_height">Height to set on each cell, or -1 to leave heights alone.</param>
void MapRegionClass::Clear_Cells(int new_id, int cell_height)
{
	int grid_size = MapCellStride * MapCellStride;

	for (int i = 0; i < grid_size; i++) {
		if (RMGCellData[i].RegionID == ID) {
			RMGCellData[i].RegionID = new_id;
			RMGCellData[i].CanExpand = false;
			Cell cell = RMGCellData[i].CellID;
			CellClass *cptr = &Map[cell];
			cptr->ITType = ISOTILE_CLEAR;
			cptr->SubTile = 0;
			if (cell_height != -1) {
				cptr->Height = cell_height;
			}
		}
	}
	CellCount = 0;
}


/// <summary>
/// Hands this region's outer cells over to another region.
/// This routine peels the region inward, a ring at a time, stamping every cell it takes
/// with the region id given. It is used both to shave a region back and, with a scratch
/// id, to work out how far in from the border a cell lies.
/// </summary>
/// <param name="rings">How many rings deep to peel.</param>
/// <param name="region_id">The region id stamped onto each cell taken.</param>
void MapRegionClass::Reassign_Border_Cells(int rings, unsigned int region_id)
{
	DynamicVectorClass<Cell> * cells = Build_Border_Cell_List();
	if (rings > 1) {
		CellData::Reset_Spreads(false);
	}

	for (int i = 0; i < rings; i++) {

		for (int j = cells->Count() - 1; j >= 0; j--) {
			Cell c = (*cells)[j];
			CellData::Set_Region(c, region_id);
		}

		if (i < rings - 1) {
			DynamicVectorClass<Cell> * ncells = new DynamicVectorClass<Cell>;
			ncells->Set_Growth_Step(cells->Count());

			for (int k = cells->Count() - 1; k >= 0; k--) {
				Cell cell = (*cells)[k];
				for (int dir = 0; dir < FACING_COUNT; dir++) {
					Cell ncell = Adjacent_Cell(cell, (FacingType)dir);
					if (My_In_Radar(ncell)) {
						MapRegionClass::CellData * data = &MapRegionClass::Get_Cell_Data(ncell);
						if (data->RegionID == ID && data->SpreadID != i + 1) {
							ncells->Add(ncell);
							data->SpreadID = i + 1;
						}
					}
				}
			}
			delete cells;
			cells = ncells;
		}
	}

	delete cells;

	if (rings > 1) {
		CellData::Reset_Spreads(false);
	}
}


/// <summary>
/// Fetches the cells along this region's edge.
/// This routine sweeps the whole map looking for cells of this region that touch some
/// other region. Build_Border_Cell_List2 does the same job from the region's own cell
/// list and is the cheaper of the two when that list can be trusted.
/// </summary>
/// <returns>Returns with a newly allocated vector of the region's edge cells. The caller
/// owns it and must delete it.</returns>
DynamicVectorClass<Cell> *MapRegionClass::Build_Border_Cell_List(void)
{
	DynamicVectorClass<Cell> *cells = new DynamicVectorClass<Cell>;

	if (ActiveRegionCells != NULL && ID < (int)ActiveRegionCells->size()) {
		RegionCellList & own = (*ActiveRegionCells)[ID];
		std::erase_if(own.Cells, [this](Cell const & cell) { return(CellData::Get_Region(cell) != ID); });
		if (!own.Sorted) {
			// The order of MapClass::Iterate: a pick from the list depends on it.
			auto before = [](Cell const & a, Cell const & b) {
				return(a.X + a.Y != b.X + b.Y ? a.X + a.Y < b.X + b.Y : a.X < b.X);
			};
			std::sort(own.Cells.begin(), own.Cells.end(), before);
			own.Cells.erase(std::unique(own.Cells.begin(), own.Cells.end()), own.Cells.end());
			own.Sorted = true;
		}
		for (Cell const & cell : own.Cells) {
			for (int facing = FACING_FIRST; facing < FACING_COUNT; facing++) {
				Cell const ncell = Adjacent_Cell(cell, (FacingType)facing);
				if (My_In_Radar(ncell) && CellData::Get_Region(ncell) != ID) {
					Add_Region_Cell(*cells, cell);
					break;
				}
			}
		}
		return(cells);
	}

	Map.Reset_Iterator();
	CellClass *cptr = Map.Iterate();

	while (cptr != NULL) {

		if (CellData::Get_Region(cptr->Fetch_CellID()) == ID) {
			bool add = false;

			for (int facing = FACING_FIRST; facing < FACING_COUNT; facing++) {
				Cell ncell = cptr->Adjacent_Cell((FacingType)facing).Fetch_CellID();
				if (My_In_Radar(ncell)) {
					if (CellData::Get_Region(ncell) != ID) {
						add = true;
					}
				}
			}

			if (add) {
				Add_Region_Cell(*cells, cptr->Fetch_CellID());
			}
		}

		cptr = Map.Iterate();
	}

	return(cells);
}


/// <summary>
/// Raises or lowers every cell in this region.
/// </summary>
/// <param name="cell_height">The signed amount to add to each cell's height.</param>
void MapRegionClass::Increase_Height(char cell_height)
{
	Map.Reset_Iterator();
	CellClass *cptr = Map.Iterate();
	while (cptr != NULL) {
		int rid = CellData::Get_Region(cptr->Fetch_CellID());
		if (rid == ID) {
			cptr->Height += cell_height;
		}
		cptr = Map.Iterate();
	}
}


/// <summary>
/// Splits this region into two smaller regions.
/// This routine is how the generator turns a large flat expanse into varied ground. A
/// wandering boundary is grown out from a random cell until it has taken a fair share of
/// the region, and each half then becomes a region in its own right, one of them at a
/// new height. Fragments too small to stand on their own are folded into the largest
/// neighbor instead. A region marked unsplittable is left well alone.
/// </summary>
/// <returns>bool; Was the region split?</returns>
bool MapRegionClass::Split_Region(void)
{
	int i, j;

	if (Unsplittable) {
		return(false);
	}

	int heap_size = (2 * CellCount) + 10;
	CellNode * nodes = new CellNode[heap_size];
	PriorityQueueClass<CellNode> * queue = new PriorityQueueClass<CellNode>((2 * CellCount) + 10);
	queue->Clear();

	CellData::Reset_Spreads(false);

	int spread_count = 0;
	for (i = Cells.Count() - 1; i >= 0; i--) {
		MapRegionClass::Get_Cell_Data(Cells[i]).RegionID = -2;
	}

	unsigned int target_count = Pick_Random_UInt(CellCount / 8, CellCount / 3);
	unsigned int seed_index = Pick_Random_UInt(0, Cells.Count() - 1);

	int node_count = 1;
	Cell seed = Cells[seed_index];
	nodes[0].Element = seed;
	nodes[0].Score = 0.0f;
	MapRegionClass::Get_Cell_Data(seed).SpreadID = -3;
	queue->Insert(nodes[0]);

	CellNode * node = queue->Extract_Min();
	double dist = (unsigned int)RMGRandom() * (DEG_TO_RAD(360) / UINT_MAX);

	while (node != NULL) {
		if (spread_count >= (int)target_count) {
			break;
		}

		CellData::Set_Region(node->Element, -3);

		int cell_index = node->Element.X + MapCellStride * node->Element.Y;
		CellNode * newnode = &nodes[node_count];

		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir = (FacingType)(dir + FACING_90)) {
			Cell ncell = Adjacent_Cell(node->Element, dir);
			if (My_In_Radar(ncell)) {
				if (CellData::Get_Region(ncell) == -2 && CellData::Get_Spread(ncell) != -3 && Map[ncell].Is_Tile_Clear() && node_count < heap_size) {
					newnode->Element = ncell;
					newnode->Score = Get_Angle_Score(seed, ncell, dist);
					MapRegionClass::Get_Cell_Data(cell_index + AStarFacingToOffset[dir]).SpreadID = -3;
					node_count++;
					queue->Insert(*newnode++);
				}
			}
		}

		spread_count++;
		dist += Sample_Normal(0, DEG_TO_RAD(22.5));
		node = queue->Extract_Min();
	}

	CellData::Reset_Spreads(false);

	CellNode * remaining = queue->Extract_Min();
	DynamicVectorClass<Cell> ncells;

	while (remaining != NULL) {
		Cell c = remaining->Element;
		MapRegionClass::Get_Cell_Data(c).RegionID = -3;
		remaining = queue->Extract_Min();
	}

	delete[] nodes;
	delete queue;

	DynamicVectorClass<MapRegionClass *> new_regions;
	for (i = Cells.Count() - 1; i >= 0; i--) {
		Cell cell = Cells[i];
		int cell_index = cell.X + MapCellStride * cell.Y;
		if (MapRegionClass::Get_Cell_Data(cell_index).RegionID < -1) {
			int old_id = MapRegionClass::Get_Cell_Data(cell_index).RegionID;

			MapRegionClass * region = new MapRegionClass(cell);
			Add_Region_Cell(region->Cells, cell);
			region->CellCount++;
			new_regions.Add(region);
			MapRegionClass::Get_Cell_Data(cell_index).RegionID = region->ID;

			std::vector<Cell> open;
			open.push_back(cell);

			while (!open.empty()) {
				Cell c = open.back();
				open.pop_back();

				for (int m = 0; m < FACING_COUNT; m++) {
					Cell ncell = Adjacent_Cell(c, (FacingType)m);
					if (My_In_Radar(ncell)) {
						CellData & ndata = MapRegionClass::Get_Cell_Data(ncell);
						if (ndata.RegionID == old_id) {
							Add_Region_Cell(region->Cells, ncell);
							region->CellCount++;
							ndata.RegionID = region->ID;
							open.push_back(ncell);
						}
					}
				}
			}
		}
	}

	for (i = new_regions.Count() - 1; i >= 0; i--) {
		MapRegionClass * region = new_regions[i];
		if (region->Discardable) {
			continue;
		}

		DynamicVectorClass<Cell> * cells = region->Build_Border_Cell_List2();
		bool * adjacent = new bool[MapRegionClass::TotalCount];
		for (j = 0; j < MapRegionClass::TotalCount; j++) {
			adjacent[j] = false;
		}

		for (j = cells->Count() - 1; j >= 0; j--) {
			Cell c = (*cells)[j];
			for (int m = 0; m < FACING_COUNT; m++) {
				Cell ncell = Adjacent_Cell(c, (FacingType)m);
				if (My_In_Radar(ncell)) {
					int id = MapRegionClass::Get_Cell_Data(ncell).RegionID;
					if (id >= 0 && id != region->ID) {
						adjacent[id] = true;
					}
				}
			}
		}

		delete cells;

		MapRegionClass * merge_target = NULL;
		int min_height = -1;
		int max_height = -1;
		int merge_height = -1;
		int max_count = -1;

		for (j = 0; j < MapRegionClass::TotalCount; j++) {
			if (adjacent[j]) {
				MapRegionClass * other = From_ID(j);

				if (!other->Discardable) {
					if (other->CellCount > max_count && !other->ContainsWater) {
						max_count = other->CellCount;
						merge_height = other->CellHeight;
						merge_target = other;
					}

					if (min_height == -1) {
						min_height = other->CellHeight;
						max_height = other->CellHeight;
					} else {
						if (other->CellHeight > max_height) {
							max_height = other->CellHeight;
						}
						if (other->CellHeight < min_height) {
							min_height = other->CellHeight;
						}
					}
				}
			}
		}

		DynamicVectorClass<int> heights;
		int diff = max_height - min_height;
		if (diff != 0) {
			if (diff != 4) {
				if (diff == 8) {
					heights.Add((max_height + min_height) / 2);
				}
			} else {
				heights.Add(max_height);
				heights.Add(min_height);
			}
		} else {
			if (min_height >= 4) {
				heights.Add(min_height - 4);
			}
			if (max_height <= 7) {
				heights.Add(max_height + 4);
			}
		}

		delete[] adjacent;

		if (region->CellCount > 100) {
			int old_height = region->CellHeight;
			unsigned int max_index = (unsigned int)heights.Count() - 1;
			unsigned int index = Pick_Random_UInt(0, max_index);

			region->CellHeight = heights[index];
			int height_diff = region->CellHeight - old_height;

			for (int k = 0; k < region->Cells.Count(); k++) {
				Map[region->Cells[k]].Height += height_diff;
			}
		} else {
			if (merge_target != NULL) {
				int old_height = region->CellHeight;
				region->CellHeight = merge_height;
				int height_diff = region->CellHeight - old_height;

				for (int k = 0; k < region->Cells.Count(); k++) {
					Map[region->Cells[k]].Height += height_diff;
				}

				for (int j = region->Cells.Count() - 1; j >= 0; j--) {
					Cell c = region->Cells[j];
					Add_Region_Cell(merge_target->Cells, c);
					merge_target->CellCount++;
					MapRegionClass::Get_Cell_Data(c).RegionID = merge_target->ID;
				}

				region->Discardable = true;
			}
		}
	}

	for (i = MapRegionClass::MapRegions.Count() - 1; i >= 0; i--) {
		MapRegionClass * region = MapRegionClass::MapRegions[i];
		if (region != this && region->Discardable) {
			delete region;
		}
	}

	SplitCount++;
	return(true);
}


/// <summary>
/// Fetches the cells along this region's edge.
/// This routine works from the region's own cell list rather than sweeping the whole
/// map, so it is the cheaper of the two border builders. Use it whenever that list can
/// be trusted to be current.
/// </summary>
/// <returns>Returns with a newly allocated vector of the region's edge cells. The caller
/// owns it and must delete it.</returns>
DynamicVectorClass<Cell> *MapRegionClass::Build_Border_Cell_List2(void)
{
	DynamicVectorClass<Cell> *cells = new DynamicVectorClass<Cell>;
	cells->Set_Growth_Step(std::max(10, CellCount / 2));

	for (int i = Cells.Count() - 1; i >= 0; i--) {
		Cell cell = Cells[i];
		bool add = false;
		for (int facing = FACING_FIRST; facing < FACING_COUNT; facing++) {
			Cell ncell = Adjacent_Cell(cell, (FacingType)facing);
			if (My_In_Radar(ncell)) {
				if (CellData::Get_Region(ncell) != ID) {
					add = true;
					break;
				}
			}
		}

		if (add) {
			cells->Add(cell);
		}
	}

	return(cells);
}


/// <summary>
/// Grows this region outward into unclaimed ground.
/// This routine takes clear, unowned cells that lie at the region's own height, working
/// outward a ring at a time. Running into ground owned by another region abandons the
/// whole attempt, so a caller may use this to find out whether there is room to grow.
/// </summary>
/// <param name="rings">How far out to grow, in rings.</param>
/// <returns>bool; Did the region grow without running into a neighbor?</returns>
bool MapRegionClass::Grow(int rings)
{
	DynamicVectorClass<Cell> * cells = Build_Border_Cell_List();

	for (int i = 0; i < rings; i++) {
		DynamicVectorClass<Cell> * ncells = new DynamicVectorClass<Cell>;
		ncells->Set_Growth_Step(3 * cells->Count());

		for (int j = 0; j < cells->Count(); j++) {
			for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell ncell = Adjacent_Cell((*cells)[j], dir);
				if (My_In_Radar(ncell)) {
					if (Map[ncell].Height == CellHeight) {
						MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(ncell);
						int id = data.RegionID;
						if (id == -1 && Map[ncell].Is_Tile_Clear()) {
							ncells->Add(ncell);
							data.RegionID = ID;
							Map[ncell].Height = CellHeight;
						} else if (id != ID) {
							delete cells;
							delete ncells;
							return(false);
						}
					}
				}
			}
		}

		delete cells;
		cells = ncells;
	}

	delete cells;
	return(true);
}


/// <summary>
/// Claims every expandable cell this region can reach.
/// This routine spreads out from the region's border through ground that is still
/// unowned and marked as expandable, taking all of it for this region.
/// </summary>
/// <returns>bool; Always true.</returns>
bool MapRegionClass::Claim_Expandable_Cells(void)
{
	int i;

	DynamicVectorClass<Cell> * cells = Build_Border_Cell_List();

	std::vector<Cell> ncells;
	for (i = 0; i < cells->Count(); i++) {
		ncells.push_back((*cells)[i]);
	}

	delete cells;

	while (!ncells.empty()) {
		Cell c = ncells.back();
		ncells.pop_back();
		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell ncell = Adjacent_Cell(c, dir);
			if (My_In_Radar(ncell)) {
				MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(ncell);
				int id = data.RegionID;
				if (id == -1 && data.CanExpand) {
					data.RegionID = ID;
					ncells.push_back(ncell);
				}
			}
		}
	}

	return(true);
}


/// <summary>
/// Breaks the map's oversized regions down into smaller ones.
/// This routine first brings every region's cell list and bounding rectangle back in
/// step with the cell grid, then keeps splitting any dry region larger than the map's
/// cliff setting allows until nothing oversized is left. Regions small enough to keep
/// are marked unsplittable so that they are not picked over again.
/// </summary>
void MapRegionClass::Make_Ice_Regions(void)
{
	int i;
	for (i = 0; i < MapRegionClass::MapRegions.Count(); i++) {
		MapRegionClass::MapRegions[i]->Cells.Clear();
		MapRegionClass::MapRegions[i]->CellCount = 0;
		MapRegionClass::MapRegions[i]->RegionBounds = Rect(9999, 9999, 0, 0);
	}

	int grid_size = MapCellStride * MapCellStride;
	for (i = grid_size - 1; i >= 0; i--) {
		CellData & data = MapRegionClass::Get_Cell_Data(i);
		Cell cell = data.CellID;
		int y = cell.Y;
		int x = cell.X;
		if (My_In_Radar(cell)) {
			int id = data.RegionID;
			if (id >= 0 && id < MapRegionClass::MapRegions.Count()) {
				MapRegionClass::MapRegions[id]->CellCount++;
				Add_Region_Cell(MapRegionClass::MapRegions[id]->Cells, cell);

				Rect & rect = MapRegionClass::MapRegions[id]->RegionBounds;
				if (!rect.Width) {
					rect.X = x;
					rect.Y = y;
					rect.Width = 1;
					rect.Height = 1;
				}

				int old_x = rect.X;
				if (x >= rect.X + rect.Width) {
					rect.Width = x - old_x + 1;
				}
				if (x < old_x) {
					int old_width = rect.Width;
					rect.X = x;
					rect.Width = old_x - x + old_width;
				}

				int old_y = rect.Y;
				if (y >= rect.Y + rect.Height) {
					rect.Height = y - old_y + 1;
				}
				if (y < old_y) {
					int old_height = rect.Height;
					rect.Y = y;
					rect.Height = old_y - y + old_height;
				}
			}
		}
	}

	// The smaller a region may be, the more full cliffs there are. Unmended, the slider sets the size, not the cliffs.
	int const region_size = RandomMapGen.SeedData.Is_Mended() ? 100 - RandomMapGen.SeedData.Cliffs : RandomMapGen.SeedData.Cliffs;
	double size_limit = ((double)region_size * 0.005 + 0.05) * (double)(int)RandomMapGen.LocalWidth * (double)(int)RandomMapGen.LocalHeight;
	if (RandomMapGen.SeedData.Biome == BIOME_PACIFICNW) {
		// Smaller regions have more cliffs between them.
		size_limit *= 0.5;
	}
	int limit = (int)(size_limit + size_limit);

	while (true) {
		bool restart = false;

		for (int i = 0; i < MapRegionClass::MapRegions.Count(); i++) {
			MapRegionClass * region = MapRegionClass::MapRegions[i];
			if (!region->Unsplittable && !region->ContainsWater) {
				if (region->CellCount > limit) {
					if (region->Split_Region()) {
						delete region;
						restart = true;
						break;
					}
				} else {
					region->Unsplittable = true;
				}
			}
		}

		if (!restart) {
			break;
		}
	}
}


/// <summary>
/// Marks the cells lying deep inside this region.
/// This routine flags every cell of the region that sits well in from its border,
/// leaving the fringe unmarked. The region itself is left owning all of its cells.
/// </summary>
void MapRegionClass::Mark_Interior_Cells(void)
{
	int grid_size = MapCellStride * MapCellStride;
	for (int i = 0; i < grid_size; i++) {
		MapRegionClass::Get_Cell_Data(i).Interior = false;
	}

	Reassign_Border_Cells(8, -2);

	for (int j = 0; j < grid_size; j++) {
		CellData & data = RMGCellData[j];
		if (data.RegionID == ID) {
			RMGCellData[j].Interior = true;
		} else if (data.RegionID == -2) {
			RMGCellData[j].RegionID = ID;
		}
	}
}


static void Apply_Organic_Cliff_Topography(RMGSymmetry::Mode sym)
{
	int const stride = (int)MapCellStride;
	RMGTopo::Grid grid;
	grid.Resize(stride, stride);
	grid.Symmetry = sym;
	grid.CenterSum = Symmetry_Center_Sum();

	for (int y = 0; y < stride; y++) {
		for (int x = 0; x < stride; x++) {
			Cell const c(x, y);
			std::size_t const idx = (std::size_t)grid.Index(x, y);
			if (!My_In_Radar(c)) {
				grid.InRadar[idx] = 0;
				grid.Locked[idx] = 1;
				continue;
			}
			grid.InRadar[idx] = 1;
			CellClass const & cell = Map[c];
			grid.Elevation[idx] = cell.Height;

			int const rid = MapRegionClass::CellData::Get_Region(c);
			MapRegionClass const * region = MapRegionClass::From_ID(rid);
			bool const in_water_region = (region != NULL && region->ContainsWater);
			bool const border_radar = !My_In_Radar(Cell(x - 1, y)) || !My_In_Radar(Cell(x + 1, y))
				|| !My_In_Radar(Cell(x, y - 1)) || !My_In_Radar(Cell(x, y + 1));
			if (!cell.Is_Tile_Clear() || in_water_region || border_radar || RMG_Is_On_Sea_Cliff(Rect(x, y, 1, 1)) || RMG_Is_Beyond_Edge(c)) {
				grid.Locked[idx] = 1;
			}
		}
	}

	// Preserve Grow(4) water collar and 3-cell edge-mountain claim margins unconditionally.
	for (int y = 0; y < stride; y++) {
		for (int x = 0; x < stride; x++) {
			Cell const c(x, y);
			if (!My_In_Radar(c)) continue;
			CellClass const & cell = Map[c];
			bool const ice = cell.Land_Type() == LAND_ICE
				|| RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::Ice1Set, ICE1_COUNT)
				|| RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::Ice2Set, ICE2_COUNT)
				|| RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::Ice3Set, ICE3_COUNT)
				|| RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::IceShoreSet, ICE_SHORE_COUNT);
			if (cell.Is_Tile_With_Water() || cell.Is_Tile_Swamp() || cell.Is_Tile_Shore() || ice) {
				for (int dy = -RMGTopo::WATER_MARGIN; dy <= RMGTopo::WATER_MARGIN; dy++) {
					for (int dx = -RMGTopo::WATER_MARGIN; dx <= RMGTopo::WATER_MARGIN; dx++) {
						if (grid.In(x + dx, y + dy)) {
							grid.Locked[(std::size_t)grid.Index(x + dx, y + dy)] = 1;
						}
					}
				}
			}
			if (RMG_Is_Beyond_Edge(c)) {
				for (int dy = -3; dy <= 3; dy++) {
					for (int dx = -3; dx <= 3; dx++) {
						if (grid.In(x + dx, y + dy)) {
							grid.Locked[(std::size_t)grid.Index(x + dx, y + dy)] = 1;
						}
					}
				}
			}
		}
	}

	unsigned const seed = RMG_Terrain_Seed() ^ 0x544F504Fu;
	RMGRegions::Draw(grid, seed);
	RMGTopo::Shape_Elevation(grid, seed);

	for (int y = 0; y < stride; y++) {
		for (int x = 0; x < stride; x++) {
			std::size_t const idx = (std::size_t)grid.Index(x, y);
			if (grid.InRadar[idx] == 0) continue;
			Cell const c(x, y);
			if (grid.Locked[idx] == 0) {
				Map[c].Height = (char)grid.Elevation[idx];
			}
			MapRegionClass::Get_Cell_Data(c).CliffStretch = grid.Stretch[idx];
		}
	}
}


/// <summary>
/// Divides the finished terrain up into regions.
/// This routine is the top level of the region pass. The height regions are expanded,
/// the map is carved up afresh, and every region then works out which regions it borders
/// and connects itself to them with bridges and ramps.
/// </summary>
/// <returns>bool; Always true.</returns>
bool MapRegionClass::Make_Regions(void)
{
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	if (sym != RMGSymmetry::Mode::None) {
		Symmetrize_Cell_Heights(sym, false);
	}
	if (Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT) {
		Apply_Organic_Cliff_Topography(sym);
	}
	Separate_Steep_Heights(sym);
	bool success = RandomMapGen.Expand_All_High_Ground();
	if (success && RandomMapGen.SeedData.Is_Mended() && Break_Staircase_Heights(sym)) {
		Separate_Steep_Heights(sym);
		success = RandomMapGen.Expand_All_High_Ground();
	}
	if (success) {
		for (int pass = 0; pass < 4; pass++) {
			bool const sym_changed = (sym != RMGSymmetry::Mode::None) && Symmetrize_Cell_Heights(sym, true);
			bool const sep_changed = Separate_Steep_Heights(sym);
			if (!sym_changed && !sep_changed) {
				break;
			}
			if (!RandomMapGen.Expand_All_High_Ground()) {
				success = false;
				break;
			}
		}
	}
	Destroy_Cell_Regions();
	RMG_Clear_Straight_Ramps();
	Create_Land_Regions(false);
	if (success) {
		std::set<std::pair<int, int>> bridged_pairs;
		std::map<std::pair<int, int>, int> ramp_counts;
		if (sym != RMGSymmetry::Mode::None) {
			ActiveBridgedPairs = &bridged_pairs;
			ActiveRampCounts = &ramp_counts;
		}
		int i;
		std::set<std::pair<int, int>> joins;
		if (RandomMapGen.SeedData.Is_Mended()) {
			ActiveJoins = &joins;
		}
		std::vector<RegionCellList> region_cells;
		Build_Neighbor_Regions(region_cells);
		ActiveRegionCells = &region_cells;
		for (i = 0; i < MapRegions.Count(); i++) {
			MapRegions[i]->Make_Region_Connections();
		}
		if (ActiveJoins != NULL) {
			Join_Cut_Off_Regions();
			ActiveJoins = NULL;
		}
		ActiveRegionCells = NULL;
		for (i = 0; i < MapRegions.Count(); i++) {
			delete MapRegions[i]->NeighborRegions;
			MapRegions[i]->NeighborRegions = NULL;
		}
		ActiveBridgedPairs = NULL;
		ActiveRampCounts = NULL;
		RMG_Lay_Curved_Ramps(RMG_Terrain_Seed());
	}
	return(true);
}


/// <summary>
/// Builds every region's list of the regions bordering it.
/// This routine is called by Make_Regions before any connections are laid out, since
/// deciding where a bridge or a ramp should go means knowing which regions touch. The
/// regions' cell tallies are brought back up to date on the way through.
/// </summary>
/// <param name="region_cells">Receives the cells of every region, by its number, in the order the map is walked in.</param>
void MapRegionClass::Build_Neighbor_Regions(std::vector<RegionCellList> & region_cells)
{
	region_cells.clear();
	region_cells.resize(TotalCount);
	std::vector<std::vector<int>> adjacent(TotalCount);

	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		int const id = CellData::Get_Region(cell);
		if (From_ID(id) == NULL) {
			continue;
		}
		region_cells[id].Cells.push_back(cell);
		for (int facing = 0; facing < FACING_COUNT; facing++) {
			Cell const ncell = Adjacent_Cell(cell, (FacingType)facing);
			if (My_In_Radar(ncell)) {
				int const nid = CellData::Get_Region(ncell);
				if (nid >= 0 && nid != id && (adjacent[id].empty() || adjacent[id].back() != nid)) {
					adjacent[id].push_back(nid);
				}
			}
		}
	}

	for (int i = 0; i < MapRegions.Count(); i++) {
		MapRegionClass * region = MapRegions[i];
		std::vector<int> & ids = adjacent[region->ID];
		std::sort(ids.begin(), ids.end());
		ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
		region->NeighborRegions = new DynamicVectorClass<int>;
		for (int id : ids) {
			region->NeighborRegions->Add(id);
		}
		region->CellCount = (int)region_cells[region->ID].Cells.size();
	}
}


// Under the Definitive rules the generator keeps buildings reachable and their surroundings clear and
// adds the newer neutral types; the Classic and CnCNet rules generate the original map for a seed.
static inline bool Definitive_Map_Dressing(void) { return(Rulesets::Is_Definitive()); }


// Do both ends of a bridge lie in the playable area, with the room the road and the repair hut take?
static bool Is_Bridge_In_View(Rect const & bridge, bool horizontal)
{
	int const along = horizontal ? 3 : 1;
	int const across = horizontal ? 1 : 3;
	Cell const low(bridge.X - along, bridge.Y - across);
	Cell const high(bridge.X + bridge.Width - 1 + along, bridge.Y + bridge.Height - 1 + across);
	return(Map.In_Local_Radar(low) && Map.In_Local_Radar(high) && Map.In_Local_Radar(Cell(low.X, high.Y)) && Map.In_Local_Radar(Cell(high.X, low.Y)));
}


// Does a rectangle come within this many cells of another?
static bool Is_Rect_Near(Rect const & a, Rect const & b, int apart)
{
	return(a.X - apart < b.X + b.Width && b.X - apart < a.X + a.Width && a.Y - apart < b.Y + b.Height && b.Y - apart < a.Y + a.Height);
}


/// <summary>
/// Connects two regions with a bridge over the water.
/// This routine is used when a stretch of water separates two pieces of land. It hunts
/// for a straight span whose ends land in the two regions given, lays a low bridge and
/// its approach roads along it, and drops a repair hut at either end. The search gives
/// up rather than blocking if the water proves too awkward to cross.
/// </summary>
/// <param name="region1">First region to connect.</param>
/// <param name="region2">Second region to connect.</param>
/// <returns>bool; Was a bridge placed?</returns>
bool MapRegionClass::Connect_Regions_With_Bridge(MapRegionClass * region1, MapRegionClass * region2)
{
	int id1 = region1->ID;
	int id2 = region2->ID;
	if (ActiveBridgedPairs != NULL) {
		std::pair<int, int> const key(std::min(id1, id2), std::max(id1, id2));
		if (ActiveBridgedPairs->count(key) != 0) {
			return(true);
		}
	}

	int tries = 0;
	bool result = false;

	do {
		if (result) {
			break;
		}

		Cell cell = Pick_Random_Cell();
		if (RandomMapGen.Has_Coasts()) {
			// Nobody bridges the open sea, which holds most cells of the region a river shares with it.
			for (int again = 0; again < 12 && Get_Cell_Data(cell).WaterBody == WATER_BODY_SEA; again++) {
				cell = Pick_Random_Cell();
			}
		}

		Rect rect1(cell.X - 1, cell.Y, 3, 1);
		Rect rect2(rect1.X, rect1.Y, 3, 1);
		Rect rect4(cell.X, cell.Y - 1, 1, 3);
		Rect rect3(rect4.X, rect4.Y, 1, 3);

		bool allow_rect3 = true;
		bool allow_rect1 = true;

		while (!MapGeneratorClass::Can_Place_Paved_Road(rect1, false, false)) {
			Cell cell1;
			Cell cell2;
			cell1.X = rect1.X;
			cell2.X = rect1.X + 2;
			rect1.Y--;
			cell1.Y = rect1.Y;
			cell2.Y = rect1.Y;
			CellClass * cptr1 = &Map[cell1];
			CellClass * cptr2 = &Map[cell2];
			if (!Map.In_Local_Radar(cell1) || !Map.In_Local_Radar(cell2) || cptr1->Is_Tile_Cliff() || cptr2->Is_Tile_Cliff()) {
				allow_rect1 = false;
				break;
			}
		}

		if (allow_rect1) {
			if (MapGeneratorClass::Can_Place_Paved_Road(Rect(rect1.X, rect1.Y - 3, 3, 3), false, false)) {
				while (!MapGeneratorClass::Can_Place_Paved_Road(rect2, false, false)) {
					Cell cell1;
					Cell cell2;
					cell1.X = rect2.X;
					cell2.X = rect2.X + 2;
					rect2.Y++;
					cell1.Y = rect2.Y;
					cell2.Y = rect2.Y;
					CellClass * cptr1 = &Map[cell1];
					CellClass * cptr2 = &Map[cell2];
					if (!Map.In_Local_Radar(cell1) || !Map.In_Local_Radar(cell2) || cptr1->Is_Tile_Cliff() || cptr2->Is_Tile_Cliff()) {
						allow_rect1 = false;
						break;
					}
				}

				if (allow_rect1) {
					if (!MapGeneratorClass::Can_Place_Paved_Road(Rect(rect2.X, rect2.Y + 1, 3, 3), false, false)) {
						allow_rect1 = false;
					}
				}
			} else {
				allow_rect1 = false;
			}
		}

		while (!MapGeneratorClass::Can_Place_Paved_Road(rect3, false, false)) {
			Cell cell1;
			Cell cell2;
			cell1.Y = rect3.Y;
			cell2.Y = rect3.Y + 2;
			rect3.X--;
			cell1.X = rect3.X;
			cell2.X = rect3.X;
			CellClass * cptr1 = &Map[cell1];
			CellClass * cptr2 = &Map[cell2];
			if (!Map.In_Local_Radar(cell1) || !Map.In_Local_Radar(cell2) || cptr1->Is_Tile_Cliff() || cptr2->Is_Tile_Cliff()) {
				allow_rect3 = false;
				break;
			}
		}

		if (allow_rect3) {
			if (MapGeneratorClass::Can_Place_Paved_Road(Rect(rect3.X - 3, rect3.Y, 3, 3), false, false)) {
				while (!MapGeneratorClass::Can_Place_Paved_Road(rect4, false, false)) {
					Cell cell1;
					Cell cell2;
					cell1.Y = rect4.Y;
					cell2.Y = rect4.Y + 2;
					rect4.X++;
					cell1.X = rect4.X;
					cell2.X = rect4.X;
					CellClass * cptr1 = &Map[cell1];
					CellClass * cptr2 = &Map[cell2];
					if (!Map.In_Local_Radar(cell1) || !Map.In_Local_Radar(cell2) || cptr1->Is_Tile_Cliff() || cptr2->Is_Tile_Cliff()) {
						allow_rect3 = false;
						break;
					}
				}

				if (allow_rect3) {
					if (!MapGeneratorClass::Can_Place_Paved_Road(Rect(rect4.X + 1, rect4.Y, 3, 3), false, false)) {
						allow_rect3 = false;
					}
				}
			} else {
				allow_rect3 = false;
			}
		}

		int len1 = 999;
		int len2 = 999;
		int region_a = -1;
		int region_b = -1;
		int region_c = -1;
		int region_d = -1;

		if (allow_rect1) {
			len1 = abs(rect2.Y - rect1.Y);
			if (RMGCellData != NULL) {
				region_a = MapRegionClass::Get_Cell_Data(Cell(rect1.X, rect1.Y)).RegionID;
				region_b = MapRegionClass::Get_Cell_Data(Cell(rect2.X, rect2.Y)).RegionID;
			} else {
				region_a = -1;
				region_b = -1;
			}
		}

		if (allow_rect3) {
			len2 = abs(rect4.X - rect3.X);
			if (RMGCellData == NULL) {
				region_c = -1;
				region_d = -1;
			} else {
				region_c = MapRegionClass::Get_Cell_Data(Cell(rect4.X, rect4.Y)).RegionID;
				region_d = MapRegionClass::Get_Cell_Data(Cell(rect3.X, rect3.Y)).RegionID;
			}
		}

		if (allow_rect1) {
			if ((region_a != id1 || region_b != id2) && (region_a != id2 || region_b != id1)) {
				allow_rect1 = false;
			}
		}

		if (allow_rect3) {
			if (region_c == id1 && region_d == id2 || region_c == id2 && region_d == id1) {
				if (allow_rect1) {
					if (len1 < len2) {
						allow_rect3 = false;
					} else {
						allow_rect1 = false;
					}
				}
			} else {
				allow_rect3 = false;
			}
		}

		Rect bridge(0, 0, 0, 0);
		int max_len = tries / 25 + 8;

		if (allow_rect3 && len2 < max_len) {
			bridge = Rect(rect3.X, rect3.Y, rect4.X - rect3.X + 1, 3);
		} else if (allow_rect1 && len1 < max_len) {
			bridge = Rect(rect1.X, rect1.Y, 3, rect2.Y - rect1.Y + 1);
		}

		if (bridge.Is_Valid()) {
			RMGSymmetry::Mode const sym = Symmetry_Mode();
			// Is there ground for the longer road piece at the bridge's east or north end, or at its west or south end?
			auto can_cap = [](Rect const & b, bool horizontal, bool east_or_north) {
				Rect const ground = horizontal ? Rect(east_or_north ? b.X + b.Width : b.X - 6, b.Y - 2, 6, 6)
					: Rect(b.X - 2, east_or_north ? b.Y - 6 : b.Y + b.Height, 7, 6);
				return(MapGeneratorClass::Can_Place_Paved_Road_End(ground, false));
			};
			auto stamp_single_bridge = [&](Rect const & b, bool horizontal, bool cap_a, bool cap_b) {
				if (horizontal) {
					for (int y = b.Y; y < b.Y + b.Height; y++) {
						for (int x = b.X; x < b.X + b.Width; x++) {
							if (x == b.X) {
								Map[Cell(x, y)].Overlay = OVERLAY_LOWBRIDGE_21;
							} else if (x == b.X + b.Width - 1) {
								Map[Cell(x, y)].Overlay = OVERLAY_LOWBRIDGE_19;
							} else {
								Map[Cell(x, y)].Overlay = (OverlayType)(OVERLAY_LOWBRIDGE_01 + (x % 4));
							}
							Map[Cell(x, y)].OverlayData = y - b.Y;
							if (Definitive_Map_Dressing()) {
								MapRegionClass::CellData::Set_Inviolate(Cell(x, y));
							}
						}
					}

					if (RandomMapGen.SeedData.Biome != BIOME_BADLANDS) {
						if (MapGeneratorClass::Can_Place_Paved_Road_End(Rect(b.X + b.Width, b.Y - 2, 6, 6), false) && cap_a) {
							MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::PavedRoads + 10), Cell(b.X + b.Width, b.Y));
						} else {
							MapGeneratorClass::Place_Tile(IsometricTileTypeClass::PavedRoadEnds, Cell(b.X + b.Width, b.Y));
						}

						if (MapGeneratorClass::Can_Place_Paved_Road_End(Rect(b.X - 6, b.Y - 2, 6, 6), false) && cap_b) {
							MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::PavedRoads + 9), Cell(b.X - 4, b.Y));
						} else {
							MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::PavedRoadEnds + 2), Cell(b.X - 1, b.Y));
						}
					}

					if (!Place_Bridge_Hut(Rect(b.X, b.Y - 1, 2, 5), &b)) {
						Place_Bridge_Hut(Rect(b.X - 1, b.Y - 2, 3, 7), &b);
					}

					if (!Place_Bridge_Hut(Rect(b.X + b.Width - 2, b.Y - 1, 2, 5), &b)) {
						Place_Bridge_Hut(Rect(b.X + b.Width - 2, b.Y - 2, 3, 7), &b);
					}
				} else {
					for (int y = b.Y; y < b.Y + b.Height; y++) {
						for (int x = b.X; x < b.X + b.Width; x++) {
							if (y == b.Y) {
								Map[Cell(x, y)].Overlay = OVERLAY_LOWBRIDGE_23;
							} else if (y == b.Y + b.Height - 1) {
								Map[Cell(x, y)].Overlay = OVERLAY_LOWBRIDGE_25;
							} else {
								Map[Cell(x, y)].Overlay = (OverlayType)(OVERLAY_LOWBRIDGE_10 + (y % 4));
							}
							Map[Cell(x, y)].OverlayData = x - b.X;
							if (Definitive_Map_Dressing()) {
								MapRegionClass::CellData::Set_Inviolate(Cell(x, y));
							}
						}
					}

					if (RandomMapGen.SeedData.Biome != BIOME_BADLANDS) {
						if (MapGeneratorClass::Can_Place_Paved_Road_End(Rect(b.X - 2, b.Y - 6, 7, 6), false) && cap_a) {
							MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::PavedRoads + 13), Cell(b.X, b.Y - 4));
						} else {
							MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::PavedRoadEnds + 1), Cell(b.X, b.Y - 1));
						}

						if (MapGeneratorClass::Can_Place_Paved_Road_End(Rect(b.X - 2, b.Y + b.Height, 7, 6), false) && cap_b) {
							MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::PavedRoads + 12), Cell(b.X, b.Y + b.Height));
						} else {
							MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::PavedRoadEnds + 3), Cell(b.X, b.Y + b.Height));
						}
					}

					if (!Place_Bridge_Hut(Rect(b.X - 1, b.Y, 5, 2), &b)) {
						Place_Bridge_Hut(Rect(b.X - 2, b.Y - 1, 7, 3), &b);
					}

					if (!Place_Bridge_Hut(Rect(b.X - 1, b.Y + b.Height - 2, 5, 2), &b)) {
						Place_Bridge_Hut(Rect(b.X - 2, b.Y + b.Height - 2, 7, 3), &b);
					}
				}
			};

			bool const is_horiz = allow_rect3;
			bool base_ok = (is_horiz || (bridge.Height > 0 && allow_rect1)) && Is_Bridge_Allowed(bridge);
			if (base_ok && RandomMapGen.SeedData.Is_Mended()) {
				base_ok = Is_Bridge_In_View(bridge, is_horiz);
			}
			if (base_ok && sym == RMGSymmetry::Mode::None) {
				bool const cap_a = Pick_Random_UInt(0, 1) != 0;
				bool const cap_b = Pick_Random_UInt(0, 1) != 0;
				stamp_single_bridge(bridge, is_horiz, cap_a, cap_b);
				result = true;
			} else if (base_ok) {
				Rect copy_rects[4];
				bool copy_horiz[4];
				bool copy_turned[4];
				int n = 0;
				bool all_ok = true;
				int const total_copies = RMGSymmetry::Copy_Count(sym);
				for (int copy = 0; copy < total_copies; copy++) {
					int tw = bridge.Width;
					int th = bridge.Height;
					Transform_Footprint_Dims(bridge.Width, bridge.Height, sym, copy, tw, th);
					Cell const pt = Symmetry_Transform_Footprint(Cell(bridge.X, bridge.Y), bridge.Width, bridge.Height, sym, copy);
					Rect const rk(pt.X, pt.Y, tw, th);
					bool const hk = (sym == RMGSymmetry::Mode::FourWay && copy >= 2) ? !is_horiz : is_horiz;
					bool seen = false;
					for (int j = 0; j < n; j++) {
						if (copy_rects[j].X == rk.X && copy_rects[j].Y == rk.Y && copy_rects[j].Width == rk.Width && copy_rects[j].Height == rk.Height) {
							seen = true;
							break;
						}
						if (Rects_Overlap(copy_rects[j], rk)) {
							all_ok = false;
							break;
						}
					}
					if (!all_ok) break;
					if (!seen) {
						if (!Is_Bridge_Allowed(rk) || (RandomMapGen.SeedData.Is_Mended() && !Is_Bridge_In_View(rk, hk))) {
							all_ok = false;
							break;
						}
						Rect const app_a = hk ? Rect(rk.X - 3, rk.Y, 3, 3) : Rect(rk.X, rk.Y - 3, 3, 3);
						Rect const app_b = hk ? Rect(rk.X + rk.Width, rk.Y, 3, 3) : Rect(rk.X, rk.Y + rk.Height, 3, 3);
						if (!MapGeneratorClass::Can_Place_Paved_Road(app_a, false, false) || !MapGeneratorClass::Can_Place_Paved_Road(app_b, false, false)) {
							all_ok = false;
							break;
						}
						copy_rects[n] = rk;
						copy_horiz[n] = hk;
						// The image of the first end is the second end, but for the copy that is both turned and flipped.
						copy_turned[n] = copy == 1 || copy == 2;
						n++;
					}
				}
				if (all_ok && n > 0) {
					bool cap_a = Pick_Random_UInt(0, 1) != 0;
					bool cap_b = Pick_Random_UInt(0, 1) != 0;
					bool const mended = RandomMapGen.SeedData.Is_Mended();
					for (int k = 0; k < n && mended; k++) {
						cap_a = cap_a && can_cap(copy_rects[k], copy_horiz[k], !copy_turned[k]);
						cap_b = cap_b && can_cap(copy_rects[k], copy_horiz[k], copy_turned[k]);
					}
					for (int k = 0; k < n; k++) {
						if (ActiveBridgedPairs != NULL) {
							Rect const & rk = copy_rects[k];
							Cell const e1 = copy_horiz[k] ? Cell(rk.X - 1, rk.Y + 1) : Cell(rk.X + 1, rk.Y - 1);
							Cell const e2 = copy_horiz[k] ? Cell(rk.X + rk.Width, rk.Y + 1) : Cell(rk.X + 1, rk.Y + rk.Height);
							int const r_a = CellData::Get_Region(e1);
							int const r_b = CellData::Get_Region(e2);
							if (r_a >= 0 && r_b >= 0) {
								ActiveBridgedPairs->insert(std::make_pair(std::min(r_a, r_b), std::max(r_a, r_b)));
								Note_Join(r_a, r_b);
							}
						}
						bool const turned = mended && copy_turned[k];
						stamp_single_bridge(copy_rects[k], copy_horiz[k], turned ? cap_b : cap_a, turned ? cap_a : cap_b);
					}
					result = true;
				}
			}
		}

	} while (++tries < 200);

	return(result);
}


/// <summary>
/// Determines if a bridge may be built here.
/// This routine is used by the bridge layer to vet a candidate span before committing to
/// it. The ground must lie on the map, and be unobstructed, level, and either clear or
/// water throughout.
/// </summary>
/// <param name="rect">The candidate bridge footprint.</param>
/// <returns>bool; May the bridge be built?</returns>
bool MapRegionClass::Is_Bridge_Allowed(Rect const & rect) const
{
	int height = Map[Cell(rect.X, rect.Y)].Height;

	if (My_In_Radar(Cell(rect.X, rect.Y)) &&
		My_In_Radar(Cell(rect.X + rect.Width - 1, rect.Y)) &&
		My_In_Radar(Cell(rect.X, rect.Y + rect.Height - 1)) &&
		My_In_Radar(Cell(rect.X + rect.Width - 1,rect.Y + rect.Height - 1))) {
		for (int y = rect.Y; y < rect.Y + rect.Height + 1; y++) {
			for (int x = rect.X; x < rect.X + rect.Width + 1; x++) {
				CellClass *cptr = &Map[Cell(x,y)];
				if (cptr->Overlay != OVERLAY_NONE) {
					return(false);
				}
				if (cptr->Height != height) {
					return(false);
				}
				if (!cptr->Is_Tile_Clear() && !cptr->Is_Tile_With_Water()) {
					return(false);
				}
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Places a repair hut at the end of a bridge.
/// This routine hunts within the given area for somewhere the hut will actually fit and
/// builds it there for the neutral house. Only the one hut is placed.
/// </summary>
/// <param name="rect">The area to search for a buildable cell.</param>
/// <returns>bool; Was a hut placed?</returns>
bool MapRegionClass::Place_Bridge_Hut(Rect const & rect, Rect const * bridge) const
{
	for (int y = rect.Y; y < rect.Y + rect.Height + 1; y++) {
		for (int x = rect.X; x < rect.X + rect.Width + 1; x++) {
			if (!My_In_Radar(Cell(x, y)) || (RandomMapGen.SeedData.Is_Mended() && !Map.In_Local_Radar(Cell(x, y)))) {
				continue;
			}
			CellClass *cptr = &Map[Cell(x,y)];
			if (cptr->Overlay == OVERLAY_NONE && cptr->Is_Tile_Clear() && cptr->Cell_Occupier() == NULL) {
				if (Definitive_Map_Dressing() && !Can_Place_Linked_Bridge_Hut(Cell(x, y), bridge)) {
					continue;
				}
				HouseClass *hptr = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
				if (hptr == NULL) {
					return(false);
				}
				StructType caba = BuildingTypeClass::From_Name("CABHUT");
				if (caba != STRUCT_NONE) {
					BuildingClass *thehut = new BuildingClass(BuildingTypes[caba], hptr);
					if (!Definitive_Map_Dressing()) {
						// The original takes the first clear cell, placed or not.
						if (!thehut->Unlimbo(cptr->CellID)) {
							delete thehut;
						}
						return(true);
					}
					if (thehut->Unlimbo(cptr->CellID)) {
						MapRegionClass::CellData::Set_Inviolate(cptr->CellID);
						for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
							Cell adj = Adjacent_Cell(cptr->CellID, dir);
							if (Map.In_Local_Radar(adj)) {
								CellClass *adj_cptr = &Map[adj];
								if (adj_cptr->Is_Tile_Clear() && adj_cptr->Cell_Occupier() == NULL) {
									if (!Overlay_Is_Any_Low_Bridge(adj_cptr->Overlay)) {
										adj_cptr->Overlay = OVERLAY_NONE;
										adj_cptr->OverlayData = 0;
									}
									MapRegionClass::CellData::Set_Inviolate(adj);
								}
							}
						}
						return(true);
					} else {
						delete thehut;
					}
				}
			}
		}
	}
	return(false);
}


// Is there a river in this region that is to run dry?
static bool Is_River_Dry(int region_id)
{
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		MapRegionClass::CellData const & data = MapRegionClass::Get_Cell_Data(cptr->CellID);
		if (data.RegionID == region_id && data.IsDryRiver) {
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Creates the connections from this region to its neighbors.
/// This routine is called once per region by Make_Regions. A water region spans itself
/// with bridges to link the dry land on either side; dry land instead carves ramps down
/// to each lower neighbor, as many of them as the map's accessibility setting will bear.
/// A river that is to run dry is crossed on foot, so only some of its bridges are built.
/// A region that ends up with nothing joining it to its neighbors is flagged as
/// unconnected.
/// </summary>
void MapRegionClass::Make_Region_Connections(void)
{
	if (ContainsWater) {
		bool const is_dry = RandomMapGen.Uses_River_Beds() && Is_River_Dry(ID);
		for (int i = 0; i < NeighborRegions->Count() - 1; i++) {
			MapRegionClass * region = From_ID((*NeighborRegions)[i]);
			if (region->NeighborRegions->Count() > 1 || region->CellCount > 50) {
				for (int k = i + 1; k < NeighborRegions->Count(); k++) {
					MapRegionClass * region2 = From_ID((*NeighborRegions)[k]);
					if ((region2->NeighborRegions->Count() > 1 || region2->CellCount > 50) && !region2->ContainsWater) {
						if (region2->CellHeight == region->CellHeight && region->CellHeight == CellHeight) {
							bool const is_spanned = (!is_dry || (RandomMapGen.Has_Coasts() && Pick_Random_UInt(0, 2) == 0)) && Connect_Regions_With_Bridge(region, region2);
							if (is_spanned || is_dry) {
								Note_Join(region->ID, region2->ID);
							}
						}
					}
				}
			}
		}
	} else {
		for (int i = 0; i < NeighborRegions->Count(); i++) {
			MapRegionClass * region = From_ID((*NeighborRegions)[i]);
			if (region->ID > ID && region->CellHeight != CellHeight) {
				std::pair<int, int> const pair_key(std::min(ID, region->ID), std::max(ID, region->ID));
				int total = (ActiveRampCounts != NULL) ? (*ActiveRampCounts)[pair_key] : 0;
				int target = ((int)Pick_Random_UInt(0, 100) < RandomMapGen.SeedData.Accessibility ? Pick_Random_UInt(1, 2) : 0) + 1;

				int tries = 0;

				int id1 = region->CellHeight > CellHeight ? region->ID : ID;
				int id2 = region->CellHeight > CellHeight ? ID : region->ID;

				MapRegionClass * region2 = From_ID(id1);
				DynamicVectorClass<Cell> * cells = region2->Build_Border_Cell_List();

				while (total < target && tries < 100) {
					Cell cell = (*cells)[Pick_Random_UInt(0, cells->Count() - 1)];
					if (Map.In_Local_Radar(cell)) {
						if (region2->Connect_Regions_With_Ramp(cell, id2, (tries > 50))) {
							Note_Join(id1, id2);
							total++;
							if (ActiveRampCounts != NULL) {
								total = (*ActiveRampCounts)[pair_key];
							}
						}
					}
					tries++;
				}
				if (total == 0) {
					HasConnections = false;
				}

				delete cells;
			}
		}
	}
}


/// <summary>
/// Joins large pieces of land that no ramp or bridge leads to.
/// Make_Region_Connections picks a hundred cells along a border at random; this looks at every
/// cell of it, for a piece of more than a hundredth of the map only, and tries its bridges again.
/// </summary>
void MapRegionClass::Join_Cut_Off_Regions(void)
{
	Recount_All_Cells();
	// Shelves of 30-150 cells are worth a ramp as well: a threshold of a hundredth of the map left them cut off.
	int const play_area = RandomMapGen.LocalWidth * RandomMapGen.LocalHeight;
	int const least = std::clamp(play_area / 260, 24, 48);
	std::set<std::pair<int, int>> failed;

	while (true) {
		// Pieces are numbered by their lowest region.
		std::vector<int> piece(TotalCount);
		for (int id = 0; id < TotalCount; id++) {
			piece[id] = id;
		}
		for (bool changed = true; changed; ) {
			changed = false;
			for (std::pair<int, int> const & join : *ActiveJoins) {
				int const low = std::min(piece[join.first], piece[join.second]);
				changed = changed || piece[join.first] != low || piece[join.second] != low;
				piece[join.first] = piece[join.second] = low;
			}
		}

		std::vector<int> cells(TotalCount, 0);
		for (int i = 0; i < MapRegions.Count(); i++) {
			if (!MapRegions[i]->ContainsWater) {
				cells[piece[MapRegions[i]->ID]] += MapRegions[i]->CellCount;
			}
		}
		int const main = (int)(std::max_element(cells.begin(), cells.end()) - cells.begin());

		bool joined = false;
		for (int i = 0; i < MapRegions.Count() && !joined; i++) {
			MapRegionClass * region = MapRegions[i];
			int const own = piece[region->ID];
			if (region->ContainsWater || own == main || cells[own] <= least) {
				continue;
			}
			for (int k = 0; k < region->NeighborRegions->Count() && !joined; k++) {
				MapRegionClass * other = From_ID((*region->NeighborRegions)[k]);
				if (other == NULL || (!other->ContainsWater && piece[other->ID] == own)) {
					continue;
				}
				if (!other->ContainsWater) {
					if (other->CellHeight == region->CellHeight || !failed.emplace(region->ID, other->ID).second) {
						continue;
					}
					MapRegionClass * high = other->CellHeight > region->CellHeight ? other : region;
					MapRegionClass * low = high == other ? region : other;
					DynamicVectorClass<Cell> * border = high->Build_Border_Cell_List();
					for (int c = 0; c < border->Count() && !joined; c++) {
						joined = Map.In_Local_Radar((*border)[c]) && high->Connect_Regions_With_Ramp((*border)[c], low->ID, true);
					}
					delete border;
					if (joined) {
						Note_Join(high->ID, low->ID);
						DebugString("RMG: Joined region %d (%d cells) to region %d with a ramp\n", region->ID, region->CellCount, other->ID);
					}
					continue;
				}
				for (int n = 0; n < other->NeighborRegions->Count() && !joined; n++) {
					MapRegionClass * shore = From_ID((*other->NeighborRegions)[n]);
					if (shore == NULL || shore->ContainsWater || piece[shore->ID] == own || cells[piece[shore->ID]] <= least
						|| shore->CellHeight != region->CellHeight || other->CellHeight != region->CellHeight
						|| !failed.emplace(region->ID, shore->ID).second) {
						continue;
					}
					joined = other->Connect_Regions_With_Bridge(region, shore);
					if (joined) {
						Note_Join(region->ID, shore->ID);
						DebugString("RMG: Joined region %d (%d cells) to region %d with a bridge\n", region->ID, region->CellCount, shore->ID);
					}
				}
			}
		}
		if (!joined) {
			break;
		}
	}
}


/// <summary>
/// Carves a ramp joining this region to a lower neighbor.
/// This routine is called by the region connector for each candidate cell along the
/// boundary. It looks at which way the region continues around the cell, picks the ramp
/// orientation that suits -- corner ramps first, then the straight ones -- and hands the
/// digging to the matching builder. A caller that has run out of patience may ask for
/// the fallback, which tries the four straight ramps at default endpoints instead.
/// </summary>
/// <param name="cell">The cell around which to attempt the ramp.</param>
/// <param name="region_id">The region on the far side of the height change.</param>
/// <param name="allow_fallback">Should default ramp placements be tried if nothing suits?</param>
/// <returns>bool; Was a ramp carved?</returns>
bool MapRegionClass::Connect_Regions_With_Ramp(Cell const & cell, int region_id, bool allow_fallback)
{
	bool valid = true;
	unsigned mask = Build_Neighbor_Region_Mask(cell, valid, region_id);
	if (!valid) {
		return(false);
	}

	bool result = false;

	if (mask == (MG_FACINGF_N | MG_FACINGF_NE | MG_FACINGF_E | MG_FACINGF_SE | MG_FACINGF_S | MG_FACINGF_SW | MG_FACINGF_W | MG_FACINGF_NW)) {
		return(false);
	}

	{
		Cell c1;
		Cell c2;
		RMGSymmetry::Mode const sym = Symmetry_Mode();
		auto try_ramp = [&](RMGSymmetry::RampKind kind, Cell const & rc1, Cell const & rc2) -> bool {
			RMGSymmetry::RampSpec const base{kind, RMGSymmetry::Point{rc1.X, rc1.Y}, RMGSymmetry::Point{rc2.X, rc2.Y}};
			// Mountains planned by the water keep their ground, as long as there may be another way up.
			auto is_kept = [&](Rect const & area) { return(!allow_fallback && RMG_Is_On_Sea_Cliff(area)); };
			if (sym == RMGSymmetry::Mode::None) {
				Rect const old_rect = Ramp_Bounds_For_Spec(base);
				if (!is_kept(old_rect) && Carve_Ramp_Spec(this, base, region_id)) {
					RMG_Note_Region_Ramp(ID, region_id);
					if (base.Kind == RMGSymmetry::RampKind::South || base.Kind == RMGSymmetry::RampKind::East
						|| base.Kind == RMGSymmetry::RampKind::North || base.Kind == RMGSymmetry::RampKind::West) {
						int const hi_id = ID;
						int const lo_id = region_id;
						RMG_Record_Straight_Ramp_Group(&base, &old_rect, &hi_id, &lo_id, 1);
					}
					return(true);
				}
				return(false);
			}
			MapRegionClass * lo_base = From_ID(region_id);
			if (lo_base == NULL || lo_base->CellHeight >= CellHeight) {
				return(false);
			}
			int const total_copies = RMGSymmetry::Copy_Count(sym);
			RMGSymmetry::RampSpec specs[4];
			Rect bounds[4];
			int hi_ids[4];
			int lo_ids[4];
			int n = 0;
			int const csum = Symmetry_Center_Sum();
			for (int copy = 0; copy < total_copies; copy++) {
				RMGSymmetry::RampSpec const sk = RMGSymmetry::Transform_Ramp(base, csum, sym, copy);
				Rect const rk = Ramp_Bounds_For_Spec(sk);
				if (!rk.Is_Valid() || is_kept(rk)) {
					return(false);
				}
				bool seen = false;
				for (int j = 0; j < n; j++) {
					if (bounds[j].X == rk.X && bounds[j].Y == rk.Y && bounds[j].Width == rk.Width && bounds[j].Height == rk.Height && specs[j].Kind == sk.Kind) {
						seen = true;
						break;
					}
					if (Rects_Overlap(bounds[j], rk)) {
						return(false);
					}
				}
				if (seen) continue;
				if (!Map.In_Local_Radar(Cell(rk.X, rk.Y)) ||
					!Map.In_Local_Radar(Cell(rk.X + rk.Width - 1, rk.Y)) ||
					!Map.In_Local_Radar(Cell(rk.X, rk.Y + rk.Height - 1)) ||
					!Map.In_Local_Radar(Cell(rk.X + rk.Width - 1, rk.Y + rk.Height - 1))) {
					return(false);
				}
				int hk = -1;
				int lk = -1;
				for (int y = rk.Y; y < rk.Y + rk.Height; y++) {
					for (int x = rk.X; x < rk.X + rk.Width; x++) {
						Cell const tc(x, y);
						if (!Map[tc].Is_Tile_Clear()) {
							return(false);
						}
						int const rid = CellData::Get_Region(tc);
						MapRegionClass * reg = From_ID(rid);
						if (reg == NULL || reg->ContainsWater) {
							return(false);
						}
						if (reg->CellHeight == CellHeight) {
							if (hk != -1 && hk != rid) return(false);
							hk = rid;
						} else if (reg->CellHeight == lo_base->CellHeight) {
							if (lk != -1 && lk != rid) return(false);
							lk = rid;
						} else {
							return(false);
						}
					}
				}
				if (hk < 0 || lk < 0 || (copy == 0 && (hk != ID || lk != region_id))) {
					return(false);
				}
				specs[n] = sk;
				bounds[n] = rk;
				hi_ids[n] = hk;
				lo_ids[n] = lk;
				n++;
			}
			if (n <= 0) {
				return(false);
			}
			for (int k = 0; k < n; k++) {
				MapRegionClass * hi_k = From_ID(hi_ids[k]);
				if (!Carve_Ramp_Spec(hi_k, specs[k], lo_ids[k])) {
					return(k > 0);
				}
				if (ActiveRampCounts != NULL) {
					std::pair<int, int> const key(std::min(hi_ids[k], lo_ids[k]), std::max(hi_ids[k], lo_ids[k]));
					(*ActiveRampCounts)[key]++;
				}
				RMG_Note_Region_Ramp(hi_ids[k], lo_ids[k]);
				Note_Join(hi_ids[k], lo_ids[k]);
			}
			if (n == total_copies
				&& (specs[0].Kind == RMGSymmetry::RampKind::South || specs[0].Kind == RMGSymmetry::RampKind::East
					|| specs[0].Kind == RMGSymmetry::RampKind::North || specs[0].Kind == RMGSymmetry::RampKind::West)) {
				RMG_Record_Straight_Ramp_Group(specs, bounds, hi_ids, lo_ids, n);
			}
			return(true);
		};

		/*
		 * Try each of the four corner ramp orientations that matches the
		 * neighbor mask, then the four straight ramp orientations.
		 */
		if ((mask & (MG_FACINGF_N | MG_FACINGF_E)) == (MG_FACINGF_N | MG_FACINGF_E)
			&& (mask & (MG_FACINGF_S | MG_FACINGF_SW | MG_FACINGF_W)) == 0) {
			c1.X = cell.X - 1;
			c1.Y = cell.Y - 5;
			c2.X = cell.X + 5;
			c2.Y = cell.Y + 1;
			if ((mask & MG_FACINGF_NW) != 0) {
				++c1.Y;
			}
			if ((mask & MG_FACINGF_SE) != 0) {
				--c2.X;
			}
			result = try_ramp(RMGSymmetry::RampKind::CornerSW, c1, c2);
		}

		if (!result && (mask & (MG_FACINGF_E | MG_FACINGF_S)) == (MG_FACINGF_E | MG_FACINGF_S)
			&& (mask & (MG_FACINGF_NE | MG_FACINGF_SW)) == 0) {
			c1.X = cell.X + 5;
			c1.Y = cell.Y - 1;
			c2.X = cell.X - 1;
			c2.Y = cell.Y + 5;
			if ((mask & MG_FACINGF_SW) != 0) {
				--c2.Y;
			}
			if ((mask & MG_FACINGF_NE) != 0) {
				--c1.X;
			}
			result = try_ramp(RMGSymmetry::RampKind::CornerNW, c1, c2);
		}

		if (!result && (mask & (MG_FACINGF_S | MG_FACINGF_W)) == (MG_FACINGF_S | MG_FACINGF_W)
			&& (mask & (MG_FACINGF_N | MG_FACINGF_NE | MG_FACINGF_E)) == 0) {
			c1.X = cell.X + 1;
			c1.Y = cell.Y + 5;
			c2.X = cell.X - 5;
			c2.Y = cell.Y - 1;
			if ((mask & MG_FACINGF_NW) != 0) {
				--c2.X;
			}
			if ((mask & MG_FACINGF_SE) != 0) {
				--c1.Y;
			}
			result = try_ramp(RMGSymmetry::RampKind::CornerNE, c1, c2);
		}

		if (!result && (mask & (MG_FACINGF_N | MG_FACINGF_W)) == (MG_FACINGF_N | MG_FACINGF_W)
			&& (mask & (MG_FACINGF_E | MG_FACINGF_SE | MG_FACINGF_S)) == 0) {
			c1.X = cell.X - 5;
			c1.Y = cell.Y + 1;
			c2.X = cell.X + 1;
			c2.Y = cell.Y - 5;
			if ((mask & MG_FACINGF_NE) != 0) {
				++c2.Y;
			}
			if ((mask & MG_FACINGF_SW) != 0) {
				++c1.X;
			}
			result = try_ramp(RMGSymmetry::RampKind::CornerSE, c1, c2);
		}

		if (!result && (mask & (MG_FACINGF_SW | MG_FACINGF_W | MG_FACINGF_NW)) == 0
			&& (mask & (MG_FACINGF_N | MG_FACINGF_S)) != 0) {
			c1.X = cell.X - 1;
			c1.Y = cell.Y - 4;
			c2.X = c1.X;
			c2.Y = cell.Y + 4;
			if ((mask & MG_FACINGF_N) != 0) {
				++c1.Y;
				++c2.Y;
			}
			if ((mask & MG_FACINGF_S) != 0) {
				--c2.Y;
				--c1.Y;
			}

			c1.X += Pick_Random_UInt(0, 1);
			c2.X += Pick_Random_UInt(0, 1);

			result = try_ramp(RMGSymmetry::RampKind::West, c1, c2);
		}

		if (!result && (mask & (MG_FACINGF_NE | MG_FACINGF_E | MG_FACINGF_SE)) == 0
			&& (mask & (MG_FACINGF_N | MG_FACINGF_S)) != 0) {
			c1.X = cell.X + 1;
			c1.Y = cell.Y + 4;
			c2.X = c1.X;
			c2.Y = cell.Y - 4;
			if ((mask & MG_FACINGF_N) != 0) {
				++c2.Y;
				++c1.Y;
			}
			if ((mask & MG_FACINGF_S) != 0) {
				--c1.Y;
				--c2.Y;
			}

			c1.X += Pick_Random_UInt(0, 1) - 1;
			c2.X += Pick_Random_UInt(0, 1) - 1;

			result = try_ramp(RMGSymmetry::RampKind::East, c1, c2);
		}

		if (!result && (mask & (MG_FACINGF_N | MG_FACINGF_NE | MG_FACINGF_NW)) == 0
			&& (mask & (MG_FACINGF_E | MG_FACINGF_W)) != 0) {
			c1.X = cell.X + 4;
			c1.Y = cell.Y - 1;
			c2.X = cell.X - 4;
			c2.Y = c1.Y;
			if ((mask & MG_FACINGF_W) != 0) {
				++c2.X;
				++c1.X;
			}
			if ((mask & MG_FACINGF_E) != 0) {
				--c1.X;
				--c2.X;
			}

			c1.Y += Pick_Random_UInt(0, 1);
			c2.Y += Pick_Random_UInt(0, 1);

			result = try_ramp(RMGSymmetry::RampKind::North, c1, c2);
		}

		if (!result && (mask & (MG_FACINGF_SE | MG_FACINGF_S | MG_FACINGF_SW)) == 0
			&& (mask & (MG_FACINGF_E | MG_FACINGF_W)) != 0) {
			c1.X = cell.X - 4;
			c1.Y = cell.Y + 1;
			c2.X = cell.X + 4;
			c2.Y = c1.Y;
			if ((mask & MG_FACINGF_W) != 0) {
				++c1.X;
				++c2.X;
			}
			if ((mask & MG_FACINGF_E) != 0) {
				--c2.X;
				--c1.X;
			}

			c1.Y += Pick_Random_UInt(0, 1) - 1;
			c2.Y += Pick_Random_UInt(0, 1) - 1;

			result = try_ramp(RMGSymmetry::RampKind::South, c1, c2);
		}

		/*
		 * If nothing fit the mask, optionally force a default straight ramp
		 * in whatever direction isn't blocked by a diagonal neighbor.
		 */
		if (allow_fallback) {
			if (!result) {

				if ((mask & MG_FACINGF_S) == 0) {
					result = try_ramp(RMGSymmetry::RampKind::South, Cell(cell.X - 4, cell.Y + 1), Cell(cell.X + 4, cell.Y + 1));
				}

				if (!result && (mask & MG_FACINGF_E) == 0) {
					result = try_ramp(RMGSymmetry::RampKind::East, Cell(cell.X + 1, cell.Y + 4), Cell(cell.X + 1, cell.Y - 4));
				}

				if (!result && (mask & MG_FACINGF_N) == 0) {
					result = try_ramp(RMGSymmetry::RampKind::North, Cell(cell.X + 4, cell.Y - 1), Cell(cell.X - 4, cell.Y - 1));
				}

				if (!result && (mask & MG_FACINGF_W) == 0) {
					return(try_ramp(RMGSymmetry::RampKind::West, Cell(cell.X - 1, cell.Y - 4), Cell(cell.X - 1, cell.Y + 4)));
				}
			}
		}
	}

	return(result);
}


/// <summary>
/// Determines which way this region continues around a cell.
/// This routine samples the eight patches of ground surrounding the cell and reports
/// which of them still belong to this region. Connect_Regions_With_Ramp uses the answer
/// to pick a ramp orientation, and the site is refused outright when the ground under
/// the cell itself is barely part of the region at all.
/// </summary>
/// <param name="cell">The cell at the center of the area to sample.</param>
/// <param name="valid">Cleared when the site is unsuitable for a ramp.</param>
/// <returns>Returns with a mask of the facings in which the region continues, or zero
/// if the site was refused.</returns>
unsigned MapRegionClass::Build_Neighbor_Region_Mask(Cell const & cell, bool & valid, int unknown)
{
	Cell c = (cell - Cell(2, 2));
	int ox = c.X;
	int oy = c.Y;

	if (!MapGeneratorClass::Region_Cell_Count_At_Least(Rect(ox, oy, 5, 5), ID, unknown, 6)) {
		valid = false;
		return(0);
	}

	unsigned mask = 0;
	for (int y = 0; y < 3; y++) {
		for (int x = 0; x < 3; x++) {
			if (y != 1 || x != 1) {
				if (MapGeneratorClass::Region_Cell_Count_At_Least(Rect(ox + 5 * (x - 1), oy + 5 * (y - 1), 5, 5), ID, unknown, 6)) {
					/// One bit per neighboring direction, clockwise from the northeast, laid out
					/// as a 3x3 grid so that it can be indexed by the offsets of the scan below.
					static int _facing_bits[3][3] = {
						MG_FACINGF_NW, MG_FACINGF_N, MG_FACINGF_NE,
						MG_FACINGF_W, 0, MG_FACINGF_E,
						MG_FACINGF_SW, MG_FACINGF_S, MG_FACINGF_SE
					};
					mask |= _facing_bits[y][x];
				}
			}
		}
	}

	return(mask);
}


/// <summary>
/// Carves a south-facing transition ramp between two cells.
/// This routine cuts one of the four straight ramps the region connector uses to join
/// ground at differing heights. The ramp runs west to east with the low ground lying to
/// the south of it. The east, north and west builders are this same routine turned a
/// quarter at a time.
/// </summary>
/// <param name="cell1">Left endpoint of the ramp.</param>
/// <param name="cell2">Right endpoint of the ramp.</param>
/// <param name="region_id">The region whose height the leveled ground adopts.</param>
/// <returns>bool; Was the ramp carved?</returns>
bool MapRegionClass::Build_South_Ramp(Cell const & cell1, Cell const & cell2, int region_id)
{
	/*
	 * Compute a bounding rect around the ramp area and validate it.
	 */
	Rect rect(cell1.X - 5, std::min(cell1.Y, cell2.Y) - 3, cell2.X - cell1.X + 9, std::max(cell1.Y, cell2.Y) - std::min(cell1.Y, cell2.Y) + 11);
	if (!Is_Ramp_Area_Clear(rect, region_id)) {
		return(false);
	}

	/*
	 * The ramp body drifts sideways as it runs; reject if the drift is too
	 * large to fit within the horizontal span.
	 */
	int dy = cell2.Y - cell1.Y;
	int abs_dy = abs(dy);
	int dx = cell2.X - cell1.X;
	if (abs_dy > dx - 5) {
		return(false);
	}

	int half = (dx + 1) / 2 + 3;

	/*
	 * Level the left and right halves on either side of the ramp, the far
	 * side to the target region's height and the near side to ours.
	 */
	Flatten_Area(Rect(rect.X, cell1.Y + 1, half + 2, rect.Height - cell1.Y + rect.Y + 1), region_id);
	Flatten_Area(Rect(cell2.X - (dx + 1) / 2, cell2.Y + 1, half + 2, rect.Height - cell2.Y + rect.Y + 1), region_id);
	Flatten_Area(Rect(rect.X + 4, rect.Y + 2, half - 2, cell1.Y - rect.Y - 1));
	Flatten_Area(Rect(cell2.X - half + 2, rect.Y + 2, half - 1, cell2.Y - rect.Y - 1));

	/*
	 * Place the two slope set pieces at the ramp ends.
	 */
	MapGeneratorClass::Place_Tile(IsometricTileTypeClass::SlopeSetPieces, cell1, region_id, CellHeight);
	MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 1), cell2 - Cell(2, 0), region_id, CellHeight);

	/*
	 * Carve the diagonal jog that absorbs the vertical drift between the two
	 * endpoints. A random pick decides whether the jog sits at the near or the
	 * far end of the ramp; the straight remainder is offset accordingly.
	 */
	Cell cell;
	Cell tail(0, 0);

	if (dy != 0) {
		int rsel = Pick_Random_UInt(0, 1);

		Cell bias;
		bias.X = 0;
		int down = dy > 0;
		bias.Y = (dy >= 0) - 1;

		if (rsel == 1) {
			tail.X = abs_dy;
			tail.Y = dy;
		} else {
			bias.X = cell2.X - abs_dy - cell1.X - 5;
		}

		int forward = 0;
		if (abs_dy > 0) {
			int backward = 0;
			do {
				static int _heights[] = {3, 2, 1, 0, 0};
				static int _ramps[] = {11, 15, 15, 15, 7, 12, 16, 16, 16, 8};

				for (int row = 0; row < 5; row++) {
					int add_y = down ? forward : backward;

					Cell pos = Cell(cell1.X + 3, cell1.Y) + Cell(forward, row) + bias;
					cell = Cell(pos.X, pos.Y + add_y);

					CellClass * cellptr = &Map[cell];

					unsigned char height = (unsigned char)_heights[row];
					cellptr->Height = CellHeight + height - 4;

					unsigned char ramp = (unsigned char)_ramps[5 * down + row];
					cellptr->Ramp = ramp;
					cellptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + ramp - 1);
					cellptr->SubTile = 0;
				}

				forward++;
				backward--;
			} while (forward < abs_dy);
		}
	}

	/*
	 * Extend the straight ramp over whatever horizontal span the jog didn't use.
	 */
	for (int x = 0; x < cell2.X - cell1.X - abs_dy - 5; x++) {
		for (int i = 0; i < 4; i++) {
			cell = Cell(cell1.X + 3, cell1.Y) + Cell(x, i) + tail;
			CellData::Set_Region(cell, region_id);
			CellClass * cellptr = &Map[cell];
			cellptr->Height = CellHeight - i - 1;
			cellptr->Ramp = 4;
			cellptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 3);
			cellptr->SubTile = 0;
		}
	}

	return(true);
}


/// <summary>
/// Carves an east-facing transition ramp between two cells.
/// This routine cuts one of the four straight ramps the region connector uses to join
/// ground at differing heights. The ramp runs south to north with the low ground lying
/// to the east of it. See Build_South_Ramp for the rest of the family.
/// </summary>
/// <param name="cell1">Bottom endpoint of the ramp.</param>
/// <param name="cell2">Top endpoint of the ramp.</param>
/// <param name="region_id">The region whose height the leveled ground adopts.</param>
/// <returns>bool; Was the ramp carved?</returns>
bool MapRegionClass::Build_East_Ramp(Cell const & cell1, Cell const & cell2, int region_id)
{
	/*
	 * Compute a bounding rect around the ramp area and validate it.
	 */
	int x_max = std::max(cell1.X, cell2.X);
	int x_min = std::min(cell1.X, cell2.X);

	Rect rect;
	rect.X      = x_min - 3;
	rect.Y      = cell2.Y - 4;
	rect.Height = cell1.Y - cell2.Y + 9;
	rect.Width  = x_max - x_min + 11;

	if (!Is_Ramp_Area_Clear(rect, region_id)) {
		return(false);
	}

	/*
	 * The ramp body drifts sideways as it runs; reject if the drift is too
	 * large to fit within the vertical span.
	 */
	int dx = cell2.X - cell1.X;
	int dy = cell1.Y - cell2.Y;
	int abs_dx = abs(dx);
	if (abs_dx > dy - 5) {
		return(false);
	}

	int half = (dy + 1) / 2 + 2;

	/*
	 * Level the top and bottom halves on either side of the ramp, the far
	 * side to the target region's height and the near side to ours.
	 */
	Flatten_Area(Rect(cell1.X + 1, cell1.Y - (dy + 1) / 2, 7, half + 3), region_id);
	Flatten_Area(Rect(cell2.X + 1, rect.Y, 7, half + 2), region_id);
	Flatten_Area(Rect(rect.X + 2, cell1.Y - (dy + 1) / 2, cell1.X - rect.X - 1, (dy + 1) / 2 + 1));
	Flatten_Area(Rect(rect.X + 2, cell2.Y, cell2.X - rect.X - 1, (dy + 1) / 2));

	/*
	 * Place the two slope set pieces at the ramp ends.
	 */
	MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 2), cell1 - Cell(0, 2), region_id, CellHeight);
	MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 3), cell2, region_id, CellHeight);

	/*
	 * Carve the diagonal jog that absorbs the horizontal drift between the two
	 * endpoints. A random pick decides whether the jog sits at the near or the
	 * far end of the ramp; the straight remainder is offset accordingly.
	 */
	Cell cell;
	Cell tail(0, 0);

	if (dx != 0) {
		int rsel = Pick_Random_UInt(0, 1);

		int right = dx > 0;
		Cell bias((dx >= 0) - 1, 0);

		if (rsel == 1) {
			tail.X = dx;
			tail.Y = -abs_dx;
		} else {
			bias = Cell((dx >= 0) - 1, -(short)(cell1.Y - abs_dx - cell2.Y - 5));
		}

		int forward = 0;
		if (abs_dx > 0) {
			int backward = 0;
			do {
				static int _heights[] = {3, 2, 1, 0, 0};
				static int _ramps[] = {10, 14, 14, 14, 6, 11, 15, 15, 15, 7};

				for (int row = 0; row < 5; row++) {
					int add_x = right ? forward : backward;

					Cell pos = Cell(cell1.X, cell1.Y - 3) + Cell(row, -forward) + bias;
					cell = Cell(pos.X + add_x, pos.Y);

					CellClass * cellptr = &Map[cell];

					unsigned char height = (unsigned char)_heights[row];
					cellptr->Height = CellHeight + height - 4;

					unsigned char ramp = (unsigned char)_ramps[5 * right + row];
					cellptr->Ramp = ramp;
					cellptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + ramp - 1);
					cellptr->SubTile = 0;
				}

				forward++;
				backward--;
			} while (forward < abs_dx);
		}
	}

	/*
	 * Extend the straight ramp over whatever vertical span the jog didn't use.
	 */
	for (int y = 0; y < cell1.Y - cell2.Y - abs_dx - 5; y++) {
		for (int i = 0; i < 4; i++) {
			cell = Cell(cell1.X, cell1.Y - 3) + Cell(i, -y) + tail;
			CellData::Set_Region(cell, region_id);
			CellClass * cellptr = &Map[cell];
			cellptr->Height = CellHeight - i - 1;
			cellptr->Ramp = 3;
			cellptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 2);
			cellptr->SubTile = 0;
		}
	}

	return(true);
}


/// <summary>
/// Carves a north-facing transition ramp between two cells.
/// This routine cuts one of the four straight ramps the region connector uses to join
/// ground at differing heights. The ramp runs east to west with the low ground lying to
/// the north of it. See Build_South_Ramp for the rest of the family.
/// </summary>
/// <param name="cell1">East endpoint of the ramp.</param>
/// <param name="cell2">West endpoint of the ramp.</param>
/// <param name="region_id">The region whose height the leveled ground adopts.</param>
/// <returns>bool; Was the ramp carved?</returns>
bool MapRegionClass::Build_North_Ramp(Cell const & cell1, Cell const & cell2, int region_id)
{
	/*
	 * Compute a bounding rect around the ramp area and validate it.
	 */
	Rect rect(cell2.X - 4, std::min(cell1.Y, cell2.Y) - 7, cell1.X - cell2.X + 8, std::max(cell1.Y, cell2.Y) - std::min(cell1.Y, cell2.Y) + 11);
	if (!Is_Ramp_Area_Clear(rect, region_id)) {
		return(false);
	}

	/*
	 * The ramp body drifts sideways as it runs; reject if the drift is too
	 * large to fit within the horizontal span.
	 */
	int dy = cell2.Y - cell1.Y;
	int dx = cell1.X - cell2.X;
	int abs_dy = abs(dy);
	if (abs_dy > dx - 5) {
		return(false);
	}

	int half = (dx + 1) / 2 + 3;

	/*
	 * Level the left and right halves on either side of the ramp, the far
	 * side to the target region's height and the near side to ours.
	 */
	Flatten_Area(Rect(rect.X, rect.Y, half + 2, cell2.Y - rect.Y), region_id);
	Flatten_Area(Rect(cell1.X - half + 2, rect.Y, half + 3, cell1.Y - rect.Y), region_id);
	Flatten_Area(Rect(cell2.X, cell2.Y, half - 2, rect.Height + rect.Y - cell2.Y - 2));
	Flatten_Area(Rect(cell1.X - half + 2, cell1.Y, half - 1, rect.Height + rect.Y - cell1.Y - 2));

	/*
	 * Place the three slope set pieces at the ramp ends.
	 */
	MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 4), cell2 - Cell(0, 3), region_id, CellHeight);
	MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 5), cell1 - Cell(2, 3), region_id, CellHeight);
	MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 6), cell1 - Cell(1, 1), region_id, CellHeight);

	/*
	 * Carve the diagonal jog that absorbs the vertical drift between the two
	 * endpoints. A random pick decides whether the jog sits at the near or the
	 * far end of the ramp; the straight remainder is offset accordingly.
	 */
	Cell cell;
	Cell tail(0, 0);

	if (dy != 0) {
		int rsel = Pick_Random_UInt(0, 1);

		Cell bias;
		bias.X = 0;
		int down = dy > 0;
		bias.Y = dy < 0;

		if (rsel == 1) {
			tail.X = abs_dy;
			tail.Y = -dy;
		} else {
			bias.X = cell1.X - abs_dy - cell2.X - 5;
		}

		int forward = 0;
		if (abs_dy > 0) {
			int backward = 0;
			do {
				static int _heights[] = {3, 2, 1, 0, 0};
				static int _ramps[] = {10, 14, 14, 14, 6, 9, 13, 13, 13, 5};

				for (int row = 0; row < 5; row++) {
					int add_y = down ? backward : forward;

					Cell pos = Cell(cell2.X + 3, cell2.Y) + Cell(forward, -row) + bias;
					cell = Cell(pos.X, pos.Y + add_y);

					CellClass * cellptr = &Map[cell];

					unsigned char height = (unsigned char)_heights[row];
					cellptr->Height = CellHeight + height - 4;

					unsigned char ramp = (unsigned char)_ramps[5 * down + row];
					cellptr->Ramp = ramp;
					cellptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + ramp - 1);
					cellptr->SubTile = 0;
				}

				forward++;
				backward--;
			} while (forward < abs_dy);
		}
	}

	/*
	 * Extend the straight ramp over whatever horizontal span the jog didn't use.
	 */
	for (int x = 0; x < cell1.X - cell2.X - abs_dy - 5; x++) {
		for (int i = 0; i < 4; i++) {
			cell = Cell(cell2.X + 3, cell2.Y) + Cell(x, -i) + tail;
			CellData::Set_Region(cell, region_id);
			CellClass * cellptr = &Map[cell];
			cellptr->Height = CellHeight - i - 1;
			cellptr->Ramp = 2;
			cellptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 1);
			cellptr->SubTile = 0;
		}
	}

	return(true);
}


/// <summary>
/// Carves a west facing ramp between two regions.
/// One of the four straight ramp builders, each a duplicate of the same algorithm turned a
/// quarter circle. This routine runs the slope north to south with the low ground off to its
/// west, levels the ground either side of it, and jogs sideways as far as it must to meet
/// both endpoints.
/// </summary>
/// <param name="cell1">The northern endpoint of the ramp.</param>
/// <param name="cell2">The southern endpoint of the ramp.</param>
/// <param name="region_id">The region on the low side, whose height the leveled ground
/// takes.</param>
/// <returns>bool; Was the ramp carved?</returns>
bool MapRegionClass::Build_West_Ramp(Cell const & cell1, Cell const & cell2, int region_id)
{
	/*
	 * Compute a bounding rect around the ramp area and validate it.
	 */
	int x_max = std::max(cell1.X, cell2.X);
	int x_min = std::min(cell1.X, cell2.X);

	Rect rect;
	rect.X      = x_min - 7;
	rect.Y      = cell1.Y - 4;
	rect.Height = cell2.Y - cell1.Y + 9;
	rect.Width  = x_max - x_min + 11;

	if (!Is_Ramp_Area_Clear(rect, region_id)) {
		return(false);
	}

	/*
	 * The ramp body drifts sideways as it runs; reject if the drift is too
	 * large to fit within the vertical span.
	 */
	int dx = cell2.X - cell1.X;
	int dy = cell2.Y - cell1.Y;
	int abs_dx = abs(dx);
	if (abs_dx > dy - 5) {
		return(false);
	}

	int half = (dy + 1) / 2 + 2;

	/*
	 * Level the top and bottom halves on either side of the ramp, the far
	 * side to the target region's height and the near side to ours.
	 */
	Flatten_Area(Rect(rect.X, rect.Y, cell1.X - rect.X, half + 2), region_id);
	Flatten_Area(Rect(rect.X, cell2.Y - half + 3, cell2.X - rect.X, half + 2), region_id);
	Flatten_Area(Rect(cell1.X, cell1.Y, rect.X + rect.Width - cell1.X - 1, half - 1));
	Flatten_Area(Rect(cell2.X, cell2.Y - half + 3, rect.X + rect.Width - cell2.X - 1, half - 2));

	/*
	 * Place the three slope set pieces at the ramp ends.
	 */
	MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 7), cell1 - Cell(3, 0), region_id, CellHeight);
	MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 8), cell2 - Cell(3, 2), region_id, CellHeight);
	MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 9), cell2 - Cell(1, 1), region_id, CellHeight);

	/*
	 * Carve the diagonal jog that absorbs the horizontal drift between the two
	 * endpoints. A random pick decides whether the jog sits at the near or the
	 * far end of the ramp; the straight remainder is offset accordingly.
	 */
	Cell cell;
	Cell tail(0, 0);

	if (dx != 0) {
		int rsel = Pick_Random_UInt(0, 1);

		int right = dx > 0;
		Cell bias(dx > 0, 0);

		if (rsel == 1) {
			tail.X = dx;
			tail.Y = abs_dx;
		} else {
			bias.Y = cell2.Y - abs_dx - cell1.Y - 5;
		}

		int forward = 0;
		if (abs_dx > 0) {
			int backward = 0;
			do {
				static int _heights[] = {3, 2, 1, 0, 0};
				static int _ramps[] = {9, 13, 13, 13, 5, 12, 16, 16, 16, 8};

				for (int row = 0; row < 5; row++) {
					int add_x = right ? forward : backward;

					Cell pos = Cell(cell1.X, cell1.Y + 3) + Cell(-row, forward) + bias;
					cell = Cell(pos.X + add_x, pos.Y);

					CellClass * cellptr = &Map[cell];

					unsigned char height = (unsigned char)_heights[row];
					cellptr->Height = CellHeight + height - 4;

					unsigned char ramp = (unsigned char)_ramps[5 * right + row];
					cellptr->Ramp = ramp;
					cellptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + ramp - 1);
					cellptr->SubTile = 0;
				}

				forward++;
				backward--;
			} while (forward < abs_dx);
		}
	}

	/*
	 * Extend the straight ramp over whatever vertical span the jog didn't use.
	 */
	for (int y = 0; y < cell2.Y - cell1.Y - abs_dx - 5; y++) {
		for (int i = 0; i < 4; i++) {
			cell = Cell(cell1.X, cell1.Y + 3) + Cell(-i, y) + tail;
			CellData::Set_Region(cell, region_id);
			CellClass * cellptr = &Map[cell];
			cellptr->Height = CellHeight - i - 1;
			cellptr->Ramp = 1;
			cellptr->ITType = IsometricTileTypeClass::RampStart;
			cellptr->SubTile = 0;
		}
	}

	return(true);
}


/// <summary>
/// Carves a ramp around the southeast corner of the high ground.
/// One of the four corner ramp builders. This routine joins the high ground to the low
/// ground lying off to its south and east, with a diagonal slope turning the corner between
/// the two straight faces. The corner must measure at least three cells on either arm.
/// </summary>
/// <param name="cell1">The west endpoint of the corner, upon the south facing arm.</param>
/// <param name="cell2">The north endpoint of the corner, upon the east facing arm.</param>
/// <param name="region_id">The region on the low side, whose height the leveled ground
/// takes.</param>
/// <returns>bool; Was the corner ramp carved?</returns>
bool MapRegionClass::Build_Corner_Ramp_SE(Cell const & cell1, Cell const & cell2, int region_id)
{
	int dx = cell2.X - cell1.X;
	if (dx >= 3) {
		int dy = cell1.Y - cell2.Y;
		if (dy >= 3) {
			Rect rect(cell1.X - 2, cell2.Y - 2, dx + 10, dy + 10);
			if (Is_Ramp_Area_Clear(rect, region_id)) {

				Flatten_Area(Rect(rect.X, cell1.Y + 1, rect.Width, 7), region_id);
				Flatten_Area(Rect(cell2.X + 1, rect.Y, 7, rect.Height), region_id);
				Flatten_Area(Rect(cell1.X, cell1.Y - 1, 1, 2));
				Flatten_Area(Rect(cell2.X - 1, Is_Symmetry_Active() ? cell2.Y : cell2.X, 2, 1));
				Flatten_Area(Rect(cell1.X + 1, cell2.Y + 1, cell2.X - cell1.X - 1, cell1.Y - cell2.Y - 1));

				MapGeneratorClass::Place_Tile(IsometricTileTypeClass::SlopeSetPieces, cell1, region_id, CellHeight);
				MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 3), cell2, region_id, CellHeight);

				for (int i = 0; i < 4; ++i) {
					CellClass * cptr = &Map[Cell(cell2.X + i, cell1.Y + i)];
					cptr->Height = CellHeight - (char)i - 1;
					cptr->Ramp = 7;
					cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 6);
					cptr->SubTile = 0;
				}

				for (int j = 0; j < 4; ++j) {
					for (int k = 0; k < cell2.X - cell1.X + j - 3; ++k) {
						CellClass * cptr = &Map[Cell(cell1.X + k + 3, cell1.Y + j)];
						cptr->Height = CellHeight - (char)j - 1;
						cptr->Ramp = 4;
						cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 3);
						cptr->SubTile = 0;
					}
				}

				for (int m = 0; m < 4; ++m) {
					for (int n = 0; n < cell1.Y - cell2.Y + m - 3; ++n) {
						CellClass * cptr = &Map[Cell(cell2.X + m, cell2.Y + n + 3)];
						cptr->Height = CellHeight - (char)m - 1;
						cptr->Ramp = 3;
						cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 2);
						cptr->SubTile = 0;
					}
				}

				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Carves a ramp around the northeast corner of the high ground.
/// One of the four corner ramp builders. This routine joins the high ground to the low
/// ground lying off to its north and east, with a diagonal slope turning the corner between
/// the two straight faces. The corner must measure at least three cells on either arm.
/// </summary>
/// <param name="cell1">The lower right endpoint of the corner.</param>
/// <param name="cell2">The upper left endpoint of the corner.</param>
/// <param name="region_id">The region on the low side, whose height the leveled ground
/// takes.</param>
/// <returns>bool; Was the corner ramp carved?</returns>
bool MapRegionClass::Build_Corner_Ramp_NE(Cell const & cell1, Cell const & cell2, int region_id)
{
	int dx = cell1.X - cell2.X;
	if (dx >= 3) {
		int dy = cell1.Y - cell2.Y;
		if (dy >= 3) {
			Rect rect(cell2.X - 2, cell2.Y - 7, dx + 10, dy + 10);
			if (Is_Ramp_Area_Clear(rect, region_id)) {

				Flatten_Area(Rect(rect.X, rect.Y, rect.Width, 7), region_id);
				Flatten_Area(Rect(cell1.X + 1, rect.Y, 7, rect.Height), region_id);
				Flatten_Area(Rect(cell2.X, cell2.Y, 1, 2));
				Flatten_Area(Rect(cell1.X - 1, cell1.Y, 2, 1));
				Flatten_Area(Rect(cell2.X + 1, cell2.Y + 1, cell1.X - cell2.X - 1, cell1.Y - cell2.Y - 1));

				MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 2), Cell(cell1.X, cell1.Y - 2), region_id, CellHeight);
				MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 4), Cell(cell2.X, cell2.Y - 3), region_id, CellHeight);

				for (int i = 0; i < 4; ++i) {
					CellClass * cptr = &Map[Cell(cell1.X + i, cell2.Y - i)];
					cptr->Height = CellHeight - (char)i - 1;
					cptr->Ramp = 6;
					cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 5);
					cptr->SubTile = 0;
				}

				for (int j = 0; j < 4; ++j) {
					for (int k = 0; k < cell1.Y - cell2.Y + j - 3; ++k) {
						CellClass * cptr = &Map[Cell(cell1.X + j, cell1.Y - k - 3)];
						cptr->Height = CellHeight - (char)j - 1;
						cptr->Ramp = 3;
						cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 2);
						cptr->SubTile = 0;
					}
				}

				for (int m = 0; m < 4; ++m) {
					for (int n = 0; n < cell1.X - cell2.X + m - 3; ++n) {
						CellClass * cptr = &Map[Cell(cell2.X + n + 3, cell2.Y - m)];
						cptr->Height = CellHeight - (char)m - 1;
						cptr->Ramp = 2;
						cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 1);
						cptr->SubTile = 0;
					}
				}

				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Carves a ramp around the northwest corner of the high ground.
/// One of the four corner ramp builders. This routine joins the high ground to the low
/// ground lying off to its north and west, with a diagonal slope turning the corner between
/// the two straight faces. The corner must measure at least three cells on either arm.
/// </summary>
/// <param name="cell2">The upper right endpoint of the corner.</param>
/// <param name="cell1">The lower left endpoint of the corner.</param>
/// <param name="region_id">The region on the low side, whose height the leveled ground
/// takes.</param>
/// <returns>bool; Was the corner ramp carved?</returns>
bool MapRegionClass::Build_Corner_Ramp_NW(Cell const & cell2, Cell const & cell1, int region_id)
{
	int dx = cell2.X - cell1.X;
	if (dx >= 3) {
		int dy = cell1.Y - cell2.Y;
		if (dy >= 3) {
			Rect rect(cell1.X - 7, cell2.Y - 7, dx + 10, dy + 10);
			if (Is_Ramp_Area_Clear(rect, region_id)) {

				Flatten_Area(Rect(rect.X, rect.Y, rect.Width, 7), region_id);
				Flatten_Area(Rect(rect.X, rect.Y, 7, rect.Height), region_id);
				Flatten_Area(Rect(cell2.X, cell2.Y, 1, 2));
				Flatten_Area(Rect(cell1.X, cell1.Y, 2, 1));
				Flatten_Area(Rect(cell1.X + 1, cell2.Y + 1, cell2.X - cell1.X - 1, cell1.Y - cell2.Y - 1));

				MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 5), cell2 - Cell(2, 3), region_id, CellHeight);
				MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 6), cell2 - Cell(1, 1), region_id, CellHeight);
				MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 8), cell1 - Cell(3, 2), region_id, CellHeight);
				MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 9), cell1 - Cell(1, 1), region_id, CellHeight);

				for (int i = 0; i < 4; ++i) {
					CellClass * cptr = &Map[Cell(cell1.X - i, cell2.Y - i)];
					cptr->Height = CellHeight - (char)i - 1;
					cptr->Ramp = 5;
					cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 4);
					cptr->SubTile = 0;
				}

				for (int j = 0; j < 4; ++j) {
					for (int k = 0; k < cell2.X - cell1.X + j - 3; ++k) {
						CellClass * cptr = &Map[cell2 - Cell(k + 3, j)];
						cptr->Height = CellHeight - (char)j - 1;
						cptr->Ramp = 2;
						cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 1);
						cptr->SubTile = 0;
					}
				}

				for (int m = 0; m < 4; ++m) {
					for (int n = 0; n < cell1.Y - cell2.Y + m - 3; ++n) {
						CellClass * cptr = &Map[cell1 - Cell(m, n + 3)];
						cptr->Height = CellHeight - (char)m - 1;
						cptr->Ramp = 1;
						cptr->ITType = IsometricTileTypeClass::RampStart;
						cptr->SubTile = 0;
					}
				}

				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Carves a ramp around the southwest corner of the high ground.
/// One of the four corner ramp builders. This routine joins the high ground to the low
/// ground lying off to its south and west, with a diagonal slope turning the corner between
/// the two straight faces. The corner must measure at least three cells on either arm.
/// </summary>
/// <param name="cell1">The upper left endpoint of the corner.</param>
/// <param name="cell2">The lower right endpoint of the corner.</param>
/// <param name="region_id">The region on the low side, whose height the leveled ground
/// takes.</param>
/// <returns>bool; Was the corner ramp carved?</returns>
bool MapRegionClass::Build_Corner_Ramp_SW(Cell const & cell1, Cell const & cell2, int region_id)
{
	int dx = cell2.X - cell1.X;
	if (dx >= 3) {
		int dy = cell2.Y - cell1.Y;
		if (dy >= 3) {
			Rect rect(cell1.X - 7, cell1.Y - 4, dx + 10, dy + 10);
			if (Is_Ramp_Area_Clear(rect, region_id)) {
				Flatten_Area(Rect(rect.X, rect.Y, 7, rect.Height), region_id);
				Flatten_Area(Rect(rect.X, cell2.Y + 1, rect.Width, 7), region_id);
				Flatten_Area(Rect(cell1.X, cell1.Y, 2, 1));
				Flatten_Area(Rect(cell2.X, cell2.Y - 1, 1, 2));
				Flatten_Area(Rect(cell1.X + 1, cell1.Y + 1, cell2.X - cell1.X - 1, cell2.Y - cell1.Y - 1));

				MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 7), Cell(cell1.X - 3, cell1.Y), region_id, CellHeight);
				MapGeneratorClass::Place_Tile((IsometricTileType)(IsometricTileTypeClass::SlopeSetPieces + 1), Cell(cell2.X - 2, cell2.Y), region_id, CellHeight);

				for (int i = 0; i < 4; ++i) {
					CellClass * cptr = &Map[Cell(cell1.X - i, cell2.Y + i)];
					cptr->Height = CellHeight - (char)i - 1;
					cptr->Ramp = 8;
					cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 7);
					cptr->SubTile = 0;
				}

				for (int j = 0; j < 4; ++j) {
					for (int k = 0; k < cell2.Y - cell1.Y + j - 3; ++k) {
						CellClass * cptr = &Map[Cell(cell1.X - j, cell1.Y + k + 3)];
						cptr->Height = CellHeight - (char)j - 1;
						cptr->Ramp = 1;
						cptr->ITType = IsometricTileTypeClass::RampStart;
						cptr->SubTile = 0;
					}
				}

				for (int m = 0; m < 4; ++m) {
					for (int n = 0; n < cell2.X - cell1.X + m - 3; ++n) {
						CellClass * cptr = &Map[Cell(cell2.X - n - 3, cell2.Y + m)];
						cptr->Height = CellHeight - (char)m - 1;
						cptr->Ramp = 4;
						cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::RampStart + 3);
						cptr->SubTile = 0;
					}
				}

				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Is there room upon the map to carve a ramp here?
/// Every ramp builder asks this routine before it disturbs a single cell, so that a ramp is
/// never left half carved. The area must lie on the playable map, be clear of anything
/// already laid down, and belong to no region but the two being joined.
/// </summary>
/// <param name="rect">The area the ramp would occupy.</param>
/// <param name="id">The other region allowed to hold cells here, besides this one.</param>
/// <returns>bool; Is the area free for the ramp?</returns>
bool MapRegionClass::Is_Ramp_Area_Clear(Rect & rect, int id)
{
	if (Map.In_Local_Radar(Cell(rect.X, rect.Y)) &&
		Map.In_Local_Radar(Cell(rect.X + rect.Width - 1, rect.Y)) &&
		Map.In_Local_Radar(Cell(rect.X, rect.Y + rect.Height - 1)) &&
		Map.In_Local_Radar(Cell(rect.X + rect.Width - 1,rect.Y + rect.Height - 1))) {

		for (int y = rect.Y; y < rect.Y + rect.Height; y++) {
			for (int x = rect.X; x < rect.X + rect.Width; x++) {
				Cell cell(x, y);
				int rid = CellData::Get_Region(cell);
				if (rid != ID && rid != id) {
					return(false);
				}
				CellClass * cptr = &Map[cell];
				if (!cptr->Is_Tile_Clear()) {
					return(false);
				}
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Levels an area of ground into another region.
/// This is the counterpart of the one argument version, used by the ramp builders to prepare
/// the ground on the far side of a slope -- the side belonging to the region being joined to
/// rather than to this one.
/// </summary>
/// <param name="rect">The area of cells to level.</param>
/// <param name="region_id">The region to claim the cells for, and to take the height from.</param>
void MapRegionClass::Flatten_Area(Rect const & rect, int region_id)
{
	for (int y = rect.Y; y < rect.Y + rect.Height; y++) {
		for (int x = rect.X; x < rect.X + rect.Width; x++) {
			Cell cell(x, y);
			if (My_In_Radar(cell)) {
				CellData::Set_Region(cell, region_id);
				CellClass * cellptr = &Map[cell];
				cellptr->Height = From_ID(region_id)->CellHeight;
			}
		}
	}
}


/// <summary>
/// Levels an area of ground into this region.
/// The cells are claimed by this region and dragged to its height. This routine is used by
/// the ramp builders to prepare the flat ground on the near side of a slope.
/// </summary>
/// <param name="rect">The area of cells to level.</param>
void MapRegionClass::Flatten_Area(Rect const & rect)
{
	for (int y = rect.Y; y < rect.Y + rect.Height; y++) {
		for (int x = rect.X; x < rect.X + rect.Width; x++) {
			Cell cell(x, y);
			if (My_In_Radar(cell)) {
				CellData::Set_Region(cell, ID);
				Map[cell].Height = CellHeight;
			}
		}
	}
}


/// <summary>
/// Fetches a region by the number it is known by.
/// The cell data grid records nothing but region numbers, so every routine that works from
/// the grid comes back through here to reach the region itself.
/// </summary>
/// <param name="id">The region number to look up.</param>
/// <returns>Returns with a pointer to the region. Otherwise, NULL is returned if no region
/// carries that number.</returns>
MapRegionClass * MapRegionClass::From_ID(int id)
{
	return((id >= 0 && id < (int)RegionsByID.size()) ? RegionsByID[id] : NULL);
}


// Counts the starts, in order, that share the main land's movement zone and keep the least spacing the map
// size asks for; on an unmended map the first start's zone. Needs the zones Generate_Starting_Points has just reset.
static int Acceptable_Start_Count(std::vector<Cell> const & starts, int main_zone, int attempt)
{
	RMGStarts::Point points[MAX_START_POSITIONS];
	int zones[MAX_START_POSITIONS];
	int const count = std::min((int)starts.size(), (int)MAX_START_POSITIONS);
	for (int i = 0; i < count; i++) {
		points[i].X = starts[i].X;
		points[i].Y = starts[i].Y;
		zones[i] = Map.Get_Cell_Zone(starts[i], MZONE_NORMAL, false);
	}
	int const spacing = RandomMapGen.SeedData.Is_Mended()
		? RMGStarts::Wide_Spacing(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight, RandomMapGen.SeedData.Start_Count(), attempt)
		: RMGStarts::Min_Spacing(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight, RandomMapGen.SeedData.Start_Count());
	int const accepted = RandomMapGen.SeedData.Is_Mended()
		? RMGStarts::Count_Acceptable(points, zones, count, spacing, main_zone)
		: RMGStarts::Count_Acceptable(points, zones, count, spacing);
	if (accepted < RandomMapGen.SeedData.Start_Count()) {
		DebugString("RMG: %d of %d starts share a zone and keep %d cells apart\n", accepted, RandomMapGen.SeedData.Start_Count(), spacing);
	}
	return(accepted);
}


// How many starts of the finished map can ground units reach from the first one, itself included?
int RMG_Joined_Starts(void)
{
	Map.Zone_Reset();
	int joined = 0;
	int first = -1;
	for (int index = 0; index < RandomMapGen.SeedData.Start_Count(); index++) {
		if (!Scen->Is_Valid_Waypoint((WAYPOINT)index)) {
			continue;
		}
		int const zone = Map.Get_Cell_Zone(Scen->Get_Waypoint_Cell((WAYPOINT)index), MZONE_NORMAL, false);
		first = (first == -1) ? zone : first;
		joined += (zone == first) ? 1 : 0;
	}
	return(joined);
}


// The playable ground a vehicle can drive on, sorted by movement zone. Needs the zones up to date.
struct OpenGround
{
	int Cells = 0;
	int MainZone = -1;		// The zone holding most of it. Zone_Reset's answer may be the water.
	int MainCells = 0;
	std::vector<int> MainByRegion;
};


static OpenGround Survey_Open_Ground(void)
{
	OpenGround ground;
	std::map<int, int> zone_cells;
	std::vector<std::pair<int, int>> places;

	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (!Map.In_Local_Radar(cptr->CellID, true)) {
			continue;
		}
		// Zone 1 holds everything a vehicle cannot enter.
		int const zone = Map.Get_Cell_Zone(cptr->CellID, MZONE_NORMAL, false);
		if (zone <= 1 || zone == ZoneIds::Void_Answer) {
			continue;
		}
		ground.Cells++;
		zone_cells[zone]++;
		places.emplace_back(zone, MapRegionClass::CellData::Get_Region(cptr->CellID));
	}

	for (auto const & [zone, cells] : zone_cells) {
		if (cells > ground.MainCells) {
			ground.MainZone = zone;
			ground.MainCells = cells;
		}
	}

	ground.MainByRegion.resize(MapRegionClass::TotalCount, 0);
	for (auto const & [zone, region] : places) {
		if (zone == ground.MainZone && region >= 0 && region < (int)ground.MainByRegion.size()) {
			ground.MainByRegion[region]++;
		}
	}
	return(ground);
}


// How many cells Pick_Spread_Cells chooses: a start for every player and the tiberium fields after them.
static int Spread_Cell_Count(void)
{
	double const layout_fraction = (double)RandomMapGen.SeedData.TiberiumLayout / 100.0;
	int const starts = RandomMapGen.SeedData.Start_Count();
	int const neutral = RandomMapGen.SeedData.Is_Large_Map() ? RMGSize::Extra_Field_Starts(starts) : 0;
	return(starts + RandomMapGen.Scaled_Content((int)(layout_fraction * 10.0 + (double)(starts + 3)) - starts + neutral));
}


/// <summary>
/// Picks the player start locations for a random map.
/// This routine hunts for open buildable ground on the larger land masses, and only on the
/// ones the players can actually reach one another across. The starts are then spread as far
/// apart as the candidates allow, and whatever candidates are left over are handed on as the
/// layout for the tiberium fields.
/// </summary>
/// <param name="placed">Set to the number of starts found that pass the spacing and zone checks.</param>
/// <param name="attempt">How many attempts this terrain has seen; each asks for a little less spacing.</param>
/// <returns>bool; Was a start location found for every player?</returns>
bool Generate_Starting_Points(int & placed, int attempt)
{
	placed = 0;
	int zone = Map.Zone_Reset();

	int region_size_threshold = std::max(600.0, ((double)RandomMapGen.LocalHeight * (double)RandomMapGen.LocalWidth * 0.06));

	DynamicVectorClass<Cell> *cells = new DynamicVectorClass<Cell>;
	cells->Set_Growth_Step(200);

	DynamicVectorClass<int> *regions = new DynamicVectorClass<int>;

	int i;
	MapRegionClass::Recount_All_Cells();

	bool const mended = RandomMapGen.SeedData.Is_Mended();
	OpenGround ground;
	if (mended) {
		ground = Survey_Open_Ground();
		zone = ground.MainZone;
	}

	for (i = 0; i < MapRegionClass::MapRegions.Count(); i++) {
		MapRegionClass *region = MapRegionClass::MapRegions[i];
		if (region->CellCount > region_size_threshold) {
			// The draw is made either way, so a map whose regions all count stays the map it was.
			bool usable = Map.Get_Cell_Zone(region->Pick_Random_Clear_Cell(), MZONE_NORMAL, false) == zone;
			if (mended) {
				usable = ground.MainByRegion[region->ID] * 2 > region_size_threshold;
			}
			if (usable) {
				regions->Add(region->ID);
			}
		}
	}

	if (mended && regions->Count() == 0) {
		regions->Add(-1);
	}

	if (RandomMapGen.SeedData.Is_Large_Map()) {
		// A large map draws its candidates from all of the ground the players can walk, not only from its largest regions.
		regions->Clear();
		regions->Add(-1);
	}

	Rect bounds(Map.LocalRect.X + 4, Map.LocalRect.Y + 4, Map.LocalRect.Width - 8, Map.LocalRect.Height - 8);
	RMGSymmetry::Mode const sym = Symmetry_Mode();

	if (sym == RMGSymmetry::Mode::None) {
		int candidate_tries = 0;
		int const candidates_wanted = RandomMapGen.SeedData.Is_Large_Map()
			? std::max(15 * RandomMapGen.SeedData.Start_Count(), 4 * Spread_Cell_Count())
			: 15 * RandomMapGen.SeedData.Start_Count();
		while (cells->Count() < candidates_wanted && candidate_tries < RandomMapGen.Scaled_Content(4000)) {
			candidate_tries++;
			Cell c(0, 0);

			if (regions->Count() > 0) {
				c = MapRegionClass::Pick_Random_Clear_Cell_In_Zone(zone, (*regions)[Pick_Random_UInt(0, regions->Count() - 1)]);
			} else {
				c = MapRegionClass::Pick_Random_Clear_Map_Cell();
			}

			if (c != Cell(0, 0)) {
				Rect rect(c.X - 5, c.Y - 5, 10, 10);
				if (MapGeneratorClass::Can_Place_Paved_Road(rect, false, false) && Map.In_Area_Radar(bounds, c, true) && !RMG_Is_Near_Sea_Cliff(c)) {
					cells->Add(c);
				}
			}
		}

		if (cells->Count() < RandomMapGen.SeedData.Start_Count()) {
			placed = cells->Count();
			delete cells;
			delete regions;
			return(false);
		}

		DynamicVectorClass<Cell> * layout = Pick_Spread_Cells(*cells);

		std::vector<Cell> chosen;
		for (i = 0; i < RandomMapGen.SeedData.Start_Count(); i++) {
			chosen.push_back((*layout)[i]);
		}
		placed = Acceptable_Start_Count(chosen, zone, attempt);
		if (placed < RandomMapGen.SeedData.Start_Count()) {
			delete layout;
			delete cells;
			delete regions;
			return(false);
		}

		for (i = 0; i < RandomMapGen.SeedData.Start_Count(); i++) {
			Scen->Set_Waypoint(i, (*layout)[i]);
			Map[Scen->Get_Waypoint_Cell(i)].IsWaypoint = true;
		}

		for (i = 0; i < RandomMapGen.SeedData.Start_Count(); i++) {
			if (layout->Count() > 0) {
				layout->Delete_Index(0);
			}
		}

		delete TiberiumLayoutCells;
		TiberiumLayoutCells = layout;

		delete cells;
		delete regions;
		return(true);
	}

	int const copy_count = RMGSymmetry::Copy_Count(sym);
	auto valid_start_orbit = [&](Cell const & c, int pad, bool check_zone, Cell out_orb[4], int & out_n) -> bool {
		if (c == Cell(0, 0)) {
			return(false);
		}
		out_n = Symmetry_Orbit_Cells(c, sym, out_orb);
		for (int k = 0; k < out_n; k++) {
			Cell const & tc = out_orb[k];
			if (!Map.In_Area_Radar(bounds, tc, true)) {
				return(false);
			}
			Rect const rect(tc.X - pad, tc.Y - pad, pad * 2, pad * 2);
			if (!MapGeneratorClass::Can_Place_Paved_Road(rect, false, false)) {
				return(false);
			}
			if (check_zone && regions->Count() > 0 && Map.Get_Cell_Zone(tc, MZONE_NORMAL, false) != zone) {
				return(false);
			}
			if (check_zone && RMG_Is_Near_Sea_Cliff(tc)) {
				return(false);
			}
		}
		return(true);
	};

	std::vector<Cell> pool;
	int const pool_target = RandomMapGen.Scaled_Content(24 * RandomMapGen.SeedData.Start_Count());
	for (int pass = 0; pass < 3 && (int)pool.size() < RandomMapGen.SeedData.Start_Count(); pass++) {
		int const pad = (pass == 0) ? 5 : 3;
		bool const check_zone = (pass < 2) || mended;
		for (int tries = 0; tries < RandomMapGen.Scaled_Content(2500) && (int)pool.size() < pool_target; tries++) {
			Cell c(0, 0);
			if (pass == 2 && mended) {
				c = MapRegionClass::Pick_Random_Clear_Cell_In_Zone(zone, -1);
			} else if (regions->Count() > 0 && check_zone) {
				c = MapRegionClass::Pick_Random_Clear_Cell_In_Zone(zone, (*regions)[Pick_Random_UInt(0, regions->Count() - 1)]);
			} else {
				c = MapRegionClass::Pick_Random_Clear_Map_Cell();
			}
			if (c == Cell(0, 0) || !Is_Canonical_Symmetry_Cell(c, sym)) {
				continue;
			}
			Cell orb[4];
			int n = 0;
			if (valid_start_orbit(c, pad, check_zone, orb, n)) {
				bool dup = false;
				for (Cell const & ex : pool) {
					if (ex == c) {
						dup = true;
						break;
					}
				}
				if (!dup) {
					pool.push_back(c);
				}
			}
		}
	}

	if (pool.empty()) {
		delete cells;
		delete regions;
		return(false);
	}

	std::vector<Cell> starts;
	int const num_players = RandomMapGen.SeedData.Start_Count();
	auto min_dist_to = [&](Cell const & c, std::vector<Cell> const & list) -> int {
		if (list.empty()) {
			return(999999);
		}
		int best = 999999;
		for (Cell const & other : list) {
			int const d2 = Cell_Distance_Squared(c, other);
			if (d2 < best) best = d2;
		}
		return(best);
	};
	auto eval_group_score = [&](Cell const g[], int gn, int min_internal_d2) -> int {
		int score = 999999;
		for (int a = 0; a < gn; a++) {
			if (min_internal_d2 > 0) {
				for (int b = a + 1; b < gn; b++) {
					int const d2 = Cell_Distance_Squared(g[a], g[b]);
					if (d2 < min_internal_d2) return(-1);
					if (d2 < score) score = d2;
				}
			}
			int const ext = min_dist_to(g[a], starts);
			if (ext < score) score = ext;
		}
		return(score);
	};

	while ((int)starts.size() < num_players) {
		int const remaining = num_players - (int)starts.size();
		int const wanted_group = (sym == RMGSymmetry::Mode::FourWay && remaining >= 4) ? 4 : (remaining >= 2 ? 2 : 1);
		int best_idx = -1;
		int best_score = -1;
		Cell best_group[4];

		for (int relax = 0; relax < 2 && best_idx < 0; relax++) {
			int const min_d2 = (relax == 0) ? 16 * 16 : 6 * 6;
			for (int idx = 0; idx < (int)pool.size(); idx++) {
				Cell cand[4];
				int gn = 0;
				if (wanted_group == 4) {
					gn = Symmetry_Orbit_Cells(pool[idx], RMGSymmetry::Mode::FourWay, cand);
					if (gn != 4) continue;
				} else if (wanted_group == 2) {
					Cell const twin = Symmetry_Transform(pool[idx], RMGSymmetry::Mode::Rot180, 1);
					if (twin == pool[idx] || !Map.In_Area_Radar(bounds, twin, true)) continue;
					cand[0] = pool[idx];
					cand[1] = twin;
					gn = 2;
				} else {
					cand[0] = pool[idx];
					gn = 1;
				}

				bool unique = true;
				for (int k = 0; k < gn; k++) {
					if (min_dist_to(cand[k], starts) < min_d2) {
						unique = false;
						break;
					}
				}
				if (!unique) continue;

				int score = eval_group_score(cand, gn, min_d2);
				if (wanted_group == 1 && starts.size() > 0) {
					// Keep the odd player near the center or equidistant from existing starts.
					int const csum = Symmetry_Center_Sum() / 2;
					int const dc = Cell_Distance_Squared(cand[0], Cell(csum, csum));
					score = score - dc / 8;
				}
				if (score > best_score) {
					best_score = score;
					best_idx = idx;
					for (int k = 0; k < gn; k++) {
						best_group[k] = cand[k];
					}
				}
			}
		}

		if (best_idx < 0) {
			break;
		}
		for (int k = 0; k < wanted_group && (int)starts.size() < num_players; k++) {
			starts.push_back(best_group[k]);
		}
	}

	placed = Acceptable_Start_Count(starts, zone, attempt);
	if (placed < num_players) {
		delete cells;
		delete regions;
		return(false);
	}

	for (i = 0; i < num_players; i++) {
		Scen->Set_Waypoint(i, starts[i]);
		Map[Scen->Get_Waypoint_Cell(i)].IsWaypoint = true;
	}

	double const layout_fraction = (double)RandomMapGen.SeedData.TiberiumLayout / 100.0;
	int const neutral = RandomMapGen.SeedData.Is_Large_Map() ? RMGSize::Extra_Field_Starts(num_players) : 0;
	int const total_fields = RandomMapGen.Scaled_Content((int)(layout_fraction * 10.0 + 3.0) + neutral);
	int const orbit_fields = std::max(1, (total_fields + copy_count - 1) / copy_count);

	DynamicVectorClass<Cell> * layout = new DynamicVectorClass<Cell>;
	std::vector<Cell> field_centers;
	for (int f = 0; f < orbit_fields; f++) {
		Cell best_cell = CELL_NONE;
		int best_d2 = -1;
		for (int tries = 0; tries < 300; tries++) {
			Cell cand(0, 0);
			if (regions->Count() > 0) {
				cand = MapRegionClass::Pick_Random_Clear_Cell_In_Zone(zone, (*regions)[Pick_Random_UInt(0, regions->Count() - 1)]);
			} else {
				cand = MapRegionClass::Pick_Random_Clear_Map_Cell();
			}
			if (cand == Cell(0, 0) || !Is_Canonical_Symmetry_Cell(cand, sym)) {
				continue;
			}
			Cell orb[4];
			int const n = Symmetry_Orbit_Cells(cand, sym, orb);
			bool ok_field = true;
			int min_d = 999999;
			for (int k = 0; k < n; k++) {
				if (!Map.In_Local_Radar(orb[k], true) || !Map[orb[k]].Is_Tile_Clear() || RMG_Is_Near_Sea_Cliff(orb[k])) {
					ok_field = false;
					break;
				}
				int const d_start = min_dist_to(orb[k], starts);
				int const d_field = min_dist_to(orb[k], field_centers);
				int const dm = std::min(d_start, d_field);
				if (dm < min_d) min_d = dm;
			}
			if (ok_field && min_d > best_d2) {
				best_d2 = min_d;
				best_cell = cand;
			}
		}
		if (best_cell == CELL_NONE) {
			break;
		}
		layout->Add(best_cell);
		Cell orb[4];
		int const n = Symmetry_Orbit_Cells(best_cell, sym, orb);
		for (int k = 0; k < n; k++) {
			field_centers.push_back(orb[k]);
		}
	}

	delete TiberiumLayoutCells;
	TiberiumLayoutCells = layout;

	delete cells;
	delete regions;

	return(true);
}


/// <summary>
/// Chooses a well spread out subset of the candidate cells.
/// This routine is used to place the things that must not end up bunched together -- the
/// player start points and the tiberium fields. Cells in different regions are reckoned
/// further apart than they really are, so the picks favor separate pieces of ground.
/// </summary>
/// <param name="cells">The candidate cells to choose from.</param>
/// <returns>Returns with a newly allocated list of the cells chosen. The caller owns it.</returns>
DynamicVectorClass<Cell> * Pick_Spread_Cells(DynamicVectorClass<Cell> & cells)
{
	double max_distance = -1.0;
	int max_cell_index = -1;
	int target_count = Spread_Cell_Count();

	DynamicVectorClass<Cell> *layout = new DynamicVectorClass<Cell>;

	int current = 0;
	int current_pos = 0;
	int first = 0;
	if (cells.Count() - 1 > 0) {
		do {
			current = first;
			Cell c1 = cells[current];
			int region1 = MapRegionClass::CellData::Get_Region(c1);

			current_pos = ++current;
			if (current < cells.Count()) {
				int c1x = c1.X;
				int c1y = c1.Y;
				do {
					Cell c2 = cells[current];
					int dx = c1x - c2.X;
					int dy = c1y - c2.Y;
					int region2 = MapRegionClass::CellData::Get_Region(c2);

					double score = std::sqrt((double)(dy * dy + dx * dx)) + (double)(region2 != region1 ? 20 : 0);

					/*
					 * The check against zero here is always true; the inner cursor
					 * starts past the first cell.
					 */
					if (current) {
						if (score > max_distance) {
							max_distance = score;
							max_cell_index = first;
						}
					}

					++current;
				} while (current < cells.Count());

				current = current_pos;
			}
			first = current;
		} while (current < cells.Count() - 1);
	}

	layout->Add(cells[max_cell_index]);

	while (layout->Count() < target_count) {
		double best_score = -1.0;
		int best_index = -1;

		for (first = 0; first < cells.Count(); first++) {
			Cell c1 = cells[first];
			int region1 = MapRegionClass::CellData::Get_Region(c1);

			double min_score = 9999999.0;
			for (int j = 0; j < layout->Count(); j++) {
				Cell c2 = (*layout)[j];
				int dx = c1.X - c2.X;
				int dy = c1.Y - c2.Y;
				int region2 = MapRegionClass::CellData::Get_Region(c2);

				double score = std::sqrt((double)(dy * dy + dx * dx)) + (double)(region2 != region1 ? 20 : 0);
				if (score < min_score) {
					min_score = score;
				}
			}

			if (min_score > best_score) {
				best_score = min_score;
				best_index = first;
			}
		}

		layout->Add(cells[best_index]);
	}

	return(layout);
}


int MapSeedClass::Default_Symmetry_For_Players(int num_players)
{
	return((int)RMGSymmetry::Default_For_Players(num_players));
}


// Sole Survivor starts every player on open ground, not at the map's start positions
// (Assign_Start_Positions, scenario.cpp), so there the map may be set for as many as the mode seats.
int MapSeedClass::Player_Limit(void)
{
	GameModeType const & mode = GameModes::Active();
	return(RMGStarts::Player_Limit(Session.Type != GAME_NORMAL && mode.SoleSurvivor, mode.MaxPlayers));
}


int MapSeedClass::Start_Count(void) const
{
	return(RMGStarts::Start_Count(NumPlayers));
}


bool MapSeedClass::Is_Large_Map(void) const
{
	return(RMGSize::Is_Fixed(Width) || RMGSize::Is_Fixed(Height));
}


bool MapSeedClass::Is_Mended(void) const
{
	return(RMGSize::Mended(Width, Height));
}


int MapGeneratorClass::Scaled_Content(int count) const
{
	return(RMGSize::Scaled(count, LocalWidth * LocalHeight));
}


void MapSeedClass::Copy_Settings(MapSeedClass const & source)
{
	// Every setting lies between Biome and UseTransitions: 18 ints, the description and 4 bools.
	static_assert(
		offsetof(MapSeedClass, UseTransitions) == offsetof(MapSeedClass, Biome) + 18 * sizeof(int) + sizeof(MapDescription) + 3 * sizeof(bool),
		"Copy_Settings expects the settings from Biome to UseTransitions packed with nothing else between them");
	size_t const first = offsetof(MapSeedClass, Biome);
	size_t const end = offsetof(MapSeedClass, UseTransitions) + sizeof(UseTransitions);
	memcpy((char *)this + first, (char const *)&source + first, end - first);
}


/// <summary>
/// Creates a random map seed with the default settings.
/// This routine establishes the map parameters the random map dialog offers the player
/// before anything has been chosen, and gives the seed the file extension and description
/// that the load and save dialogs list it under.
/// </summary>
MapSeedClass::MapSeedClass(void) :
	Biome(BIOME_TUNDRA),
	Hills(0),
	Time(TIME_OF_DAY_AFTERNOON),
	WaterAmount(0),
	NumPlayers(2),
	Tiberium(0),
	TiberiumLayout(0),
	Vegetation(0),
	Cities(0),
	Width(0),
	Height(0),
	Accessibility(0),
	Cliffs(0),
	Seed(-1),
	TiberiumWildlife(0),
	VeinholeMonsters(0),
	TechStructures(4),
	Symmetry(SYMMETRY_ROT180),
	UseTechStructures(true),
	UseIonStorms(0),
	UseBlueTiberium(0),
	UseTransitions(0)
{
	Extension = "SED";
	memset(MapDescription, 0, sizeof(MapDescription));
	strcpy(MapDescription, Fetch_String(TXT_RANDOM_MAP_DESCRIPTION));
	Description = MapDescription;
}


/// <summary>
/// Constructs the random map generator.
/// The game keeps a single generator for its whole run; this routine merely puts it into the
/// idle state it must be in before the first map is asked of it.
/// </summary>
MapGeneratorClass::MapGeneratorClass(void) :
	SeedData(),
	MapSeeder(NULL),
	MapPreview(NULL),
	LocalWidth(0),
	LocalHeight(0),
	SeededWaterAmount(0),
	StartsPlaced(0),
	PlaceWaterfall(0),
	CellHeight(4),
	SeaRegionID(0)
{
	//nothing
}


/// <summary>
/// Destroys the random map generator.
/// This routine gives back the regions, the cell data grid, and the preview and seed objects
/// the generator accumulated while it was building maps.
/// </summary>
MapGeneratorClass::~MapGeneratorClass(void)
{
	MapRegionClass::Destroy_Cell_Regions();

	if (RMGCellData != NULL) {
		delete [] RMGCellData;
		RMGCellData = NULL;
	}

	if (MapSeeder != NULL) {
		delete MapSeeder;
		MapSeeder = NULL;
	}

	if (MapPreview != NULL) {
		delete MapPreview;
		MapPreview = NULL;
	}
}


/*
 * The legacy dialog's last build: did it place a start for every player, and for which settings
 * (CalcRandomMapDigest)? A map that did not is not drawn, not accepted and not written for the lobby.
 */
static bool RMGDialogBuilt = false;
static char RMGDialogDigest[24] = "";


/// <summary>
/// Builds the map the legacy dialog is set to. A failed build is reported in a message box. A tour
/// territory's map (Session.IsWDT) that fails tries the seeds RMGStarts::Fallback_Seed derives
/// from its seed, as the tour screen does (worlddom.cpp WDT_Build_Territory_Map), and shows the
/// seed that built.
/// </summary>
/// <returns>bool; Was a start found for every player?</returns>
static bool Dialog_Build(HWND window, bool full_init)
{
	MapSeedClass & seed = RandomMapGen.SeedData;
	int const first = seed.Seed;
	int const tries = Session.IsWDT ? RMGStarts::FALLBACK_TRIES : 1;
	bool built = false;
	RMGProgressPress const press;
	for (int attempt = 0; attempt < tries && !built; attempt++) {
		if (attempt > 0) {
			seed.Seed = RMGStarts::Fallback_Seed(first, attempt);
		}
		built = RandomMapGen.Generate_Random_Map(full_init, window);
	}

	RMGDialogBuilt = built;
	RMGDialogDigest[0] = '\0';
	if (built) {
		char * digest = CalcRandomMapDigest();
		strncpy(RMGDialogDigest, digest, sizeof(RMGDialogDigest) - 1);
		RMGDialogDigest[sizeof(RMGDialogDigest) - 1] = '\0';
		delete [] digest;
		if (seed.Seed != first) {
			seed.Set_Settings(window);
		}
		return(true);
	}

	seed.Seed = first;
	char text[96];
	_snprintf(text, sizeof(text), "Only %d of %d starts fit. Try another seed.", RandomMapGen.StartsPlaced, seed.Start_Count());
	text[sizeof(text) - 1] = '\0';
	ODMessageBox(text, MB_OK, RMGCallback);
	return(false);
}


/// <summary>
/// Is the map the legacy dialog last built the one its settings now describe?
/// </summary>
static bool Dialog_Built_Current(void)
{
	if (!RMGDialogBuilt || RandomMapGen.MapPreview == NULL || RandomMapGen.MapPreview->Get_Preview_Surface() == NULL) {
		return(false);
	}
	char * digest = CalcRandomMapDigest();
	bool const same = strcmp(digest, RMGDialogDigest) == 0;
	delete [] digest;
	return(same);
}


/// <summary>
/// Runs the random map generator dialog.
/// Use this routine to let the player lay out and preview a random battlefield before a
/// skirmish or multiplayer game begins. It does not return until the player accepts the map
/// or gives up on it, and the title screen behind is kept alive in the meantime.
/// </summary>
/// <param name="callback">Progress callback to run while the dialog is up.</param>
/// <returns>Returns with the dialog result -- 1 if the player accepted the map, 2 if the
/// dialog was canceled, and 0 if it could not be opened at all.</returns>
int Do_Random_Map_Dialog(bool (*callback)())
{
	WDTTerritory *wdt = NULL;
	LONG res = 0;

	if (Session.IsWDT) {
		wdt = WDT_Get_Territory(Session.WDTTerritory);
	}

	HWND dialog;
	if (Addon_Enabled(ADDON_FIRESTORM)) {
		dialog = OwnerDraw::Begin_Dialog(wdt != NULL ? IDD_MAPGEN_WDT : IDD_MAPGEN_FS, Map_Seed_Dialog_Proc);
	} else {
		dialog = OwnerDraw::Begin_Dialog(IDD_MAPGEN, Map_Seed_Dialog_Proc);
	}

	if (dialog) {
		RMGCallback = callback;
		RandomMapGen.SeedData.Callback = callback;
		SetWindowLongPtrA(dialog, DWLP_USER, (LONG_PTR)&res);
		OwnerDraw::Display_Dialog(dialog);
		while (res == 0) {
			if (OwnerDraw::Dialog_Message_Handler() == 1) {
				break;
			}
			if (callback != NULL) {
				callback();
			}
			Title_Screen_Restore(false);
		}
		OwnerDraw::End_Dialog(dialog);
	}

	RMGCallback = MapGen_Call_Back;
	RandomMapGen.SeedData.Callback = NULL;

	if (RandomMapGen.MapPreview != NULL) {
		// The picture of a map that could not place every start is not left for the lobby.
		if (RMGDialogBuilt && RandomMapGen.MapPreview->Get_Preview_Surface() != NULL) {
			RawFileClass file("RandMap.img");
			Write_PCX_File(file, *RandomMapGen.MapPreview->Get_Preview_Surface(), &GamePalette);
			RandomMapGen.MapPreview->Write_Raw("RandMap.img.pv4");
		}
		delete RandomMapGen.MapPreview;
		RandomMapGen.MapPreview = NULL;
	}

	if (RandomMapGen.MapSeeder != NULL) {
		delete RandomMapGen.MapSeeder;
		RandomMapGen.MapSeeder = NULL;
	}

	return(res);
}


bool RMG_Ion_Storms_Applied(MapSeedClass const & seed)
{
	return((Session.Options.IonStorms > 0)
		|| (Session.Options.IonStorms != 0 && seed.UseIonStorms
			&& (seed.Biome == BIOME_MUTATED || seed.Biome == BIOME_PACIFICNW || Session.IsWDT)));
}


static unsigned long long Map_Checksum(bool with_looks)
{
	unsigned long long hash = 14695981039346656037ull;
	auto mix = [&hash](long long value) {
		for (int byte = 0; byte < 8; byte++) {
			hash = (hash ^ (unsigned long long)((value >> (byte * 8)) & 0xFF)) * 1099511628211ull;
		}
	};
	auto mix_text = [&mix](char const * text) {
		for (; text != NULL && *text != '\0'; text++) mix(*text);
		mix(0);
	};

	// Every cell's tile counts as it is, ice tile sets included: they follow the seed (Smooth_Ice).
	mix(Map.MapRect.X); mix(Map.MapRect.Y); mix(Map.MapRect.Width); mix(Map.MapRect.Height);
	mix(Map.LocalRect.X); mix(Map.LocalRect.Y); mix(Map.LocalRect.Width); mix(Map.LocalRect.Height);
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		mix(cptr->CellID.X); mix(cptr->CellID.Y);
		mix(cptr->ITType); mix(cptr->SubTile); mix(cptr->Height); mix(cptr->Ramp); mix(cptr->Land_Type());
		mix(cptr->Overlay);
		mix((with_looks || cptr->Overlay != OVERLAY_VEINS) ? cptr->OverlayData : 0);
		mix(cptr->Smudge); mix(cptr->SmudgeData);
		if (with_looks) mix(cptr->Intensity);
	}

	std::vector<std::pair<long long, std::string>> things;
	for (int index = 0; index < Terrains.Count(); index++) {
		TerrainClass const * terrain = Terrains[index];
		if (terrain == NULL || terrain->Class == NULL) continue;
		Cell const cell = terrain->Get_Cell();
		things.emplace_back((long long)cell.X * 100000 + cell.Y, (char const *)terrain->Class->IniName);
	}
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || building->Class == NULL || building->House == NULL) continue;
		Cell const cell = building->Get_Cell();
		things.emplace_back((long long)cell.X * 100000 + cell.Y + 1000000000000ll,
			std::string((char const *)building->House->Class->IniName) + "," + (char const *)building->Class->IniName);
	}
	std::sort(things.begin(), things.end());
	mix((long long)things.size());
	for (auto const & thing : things) {
		mix(thing.first);
		mix_text(thing.second.c_str());
	}
	mix(Units.Count()); mix(Infantry.Count());

	for (int index = 0; index < WAYPT_COUNT; index++) {
		if (Scen->Is_Valid_Waypoint((WAYPOINT)index)) {
			Cell const cell = Scen->Get_Waypoint_Cell((WAYPOINT)index);
			mix(index); mix(cell.X); mix(cell.Y);
		}
	}
	if (with_looks) {
		mix(Scen->AmbientLight); mix(Scen->LevelLight); mix(Scen->IonAmbientLight); mix(Scen->IonRedTint);
	}
	return(hash);
}


unsigned long long RMG_Map_Checksum(void)
{
	return(Map_Checksum(true));
}


unsigned long long RMG_Ground_Checksum(void)
{
	return(Map_Checksum(false));
}


void RMG_Log_Vein_Cells(int case_number)
{
	std::vector<std::pair<CellClass *, unsigned char>> veins;
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (cptr->Overlay == OVERLAY_VEINS) {
			veins.emplace_back(cptr, cptr->OverlayData);
		}
	}

	// Twenty-four cells to a line keeps each line well inside the debug log's message buffer.
	for (size_t first = 0; first < veins.size(); first += 24) {
		char text[24 * 20 + 1] = "";
		size_t used = 0;
		for (size_t index = first; index < veins.size() && index < first + 24; index++) {
			Cell const cell = veins[index].first->CellID;
			int const wrote = _snprintf(text + used, sizeof(text) - used, " %d,%d=%d", cell.X, cell.Y, veins[index].second);
			if (wrote < 0) break;
			used += (size_t)wrote;
		}
		text[sizeof(text) - 1] = '\0';
		DebugString("[RMGSWEEP] veincells n=%d%s\n", case_number, text);
	}

	for (auto const & vein : veins) {
		vein.first->OverlayData = 0;
	}
	unsigned long long const masked = RMG_Map_Checksum();
	for (auto const & vein : veins) {
		vein.first->OverlayData = vein.second;
	}
	DebugString("[RMGSWEEP] veins n=%d cells=%d masked=%016llX\n", case_number, (int)veins.size(), masked);
}


RMGHutAudit RMG_Audit_Bridge_Huts(bool test_repair_round_trip)
{
	RMGHutAudit out{};
	auto in_bounds = [](int px, int py) { return(Map.Is_Valid(Cell(px, py))); };
	auto get_overlay = [](int px, int py) { return(Map[Cell(px, py)].Overlay); };
	auto get_height = [](int px, int py) { return(Map[Cell(px, py)].Height); };

	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || building->IsInLimbo || building->Class == NULL || !building->Class->IsBridgeRepairHut) {
			continue;
		}
		out.Huts++;
		Cell const hut = building->Get_Cell();
		bool const linked = RMGHut::Linked_To_Destroyable_Low_Bridge(
			hut.X, hut.Y, Map[hut].Height, in_bounds, get_overlay, get_height, nullptr, 2);
		NarrowHigh::SpanStruct elevated;
		if (!linked && NarrowHigh::First_Span_Near(hut, elevated)) {
			out.Linked++;
			if (test_repair_round_trip) {
				for (int hit = 0; hit < 3 && !Map.Can_Repair_Bridge(hut); hit++) {
					Map.Damage_Bridge(elevated.Deck_Cell(0));
				}
				if (Map.Can_Repair_Bridge(hut)) {
					Map.Repair_Bridge(hut);
					out.RoundTripOk += Map.Can_Repair_Bridge(hut) ? 0 : 1;
				}
			}
			continue;
		}
		if (!linked && IsometricTileTypeClass::TrainBridgeSet != ISOTILE_INVALID) {
			bool near_train_bridge = false;
			for (int dy = -2; dy <= 2 && !near_train_bridge; dy++) {
				for (int dx = -2; dx <= 2 && !near_train_bridge; dx++) {
					Cell const probe = hut + Cell(dx, dy);
					if (Map.Is_Valid(probe) && Map[probe].Is_Tile_Train_Bridge()) {
						near_train_bridge = true;
					}
				}
			}
			if (near_train_bridge) {
				out.Linked++;
				continue;
			}
		}
		if (!linked) {
			out.Unlinked++;
			continue;
		}
		out.Linked++;
		if (!test_repair_round_trip) {
			continue;
		}

		LowBridge::Box span_box{};
		bool have_span = false;
		for (int dy = -RMGHut::REPAIR_REACH; dy <= RMGHut::REPAIR_REACH && !have_span; dy++) {
			for (int dx = -RMGHut::REPAIR_REACH; dx <= RMGHut::REPAIR_REACH && !have_span; dx++) {
				Cell const probe(hut.X + dx, hut.Y + dy);
				if (Map.Is_Valid(probe) && Overlay_Is_Any_Low_Bridge(Map[probe].Overlay)) {
					have_span = RMGHut::Span_Box_And_Destroyable(probe.X, probe.Y, in_bounds, get_overlay, span_box);
				}
			}
		}
		if (!have_span) {
			continue;
		}

		Cell deck_cell(0, 0);
		bool found_deck = false;
		for (int y = span_box.Y; y < span_box.Y + span_box.Height && !found_deck; y++) {
			for (int x = span_box.X; x < span_box.X + span_box.Width && !found_deck; x++) {
				if (RMGHut::Piece_Is_Destroyable_Deck(Map[Cell(x, y)].Overlay)) {
					deck_cell = Cell(x, y);
					found_deck = true;
				}
			}
		}
		if (!found_deck) {
			continue;
		}

		for (int hit = 0; hit < 3 && !Map.Can_Repair_Bridge(hut); hit++) {
			Map.Damage_Bridge(deck_cell);
		}
		if (!Map.Can_Repair_Bridge(hut)) {
			continue;
		}
		Map.Repair_Bridge(hut);
		if (!Map.Can_Repair_Bridge(hut)
			&& RMGHut::Linked_To_Destroyable_Low_Bridge(hut.X, hut.Y, Map[hut].Height, in_bounds, get_overlay, get_height, nullptr, 2)) {
			out.RoundTripOk++;
		}
	}
	return(out);
}


/// <summary>
/// Prunes the random map preview cache.
/// This routine is called after a fresh preview has been cached. Entries of an older generator
/// revision or naming can never be served again and go first; then the previews that have gone
/// longest untouched are thrown away, so that the cache directory cannot grow forever.
/// </summary>
void Clean_Up_RMCache(void)
{
	WIN32_FIND_DATA *ff;

	DynamicVectorClass<WIN32_FIND_DATA *> files;

	ff = new WIN32_FIND_DATA;
	HANDLE handle = FindFirstFile("rmcache\\*.mmp", ff);

	if (handle != INVALID_HANDLE_VALUE) {
		do {
			if (RMGDigest::Is_Current_Cache_Name(ff->cFileName, RMG_OUTPUT_REVISION)) {
				files.Add(ff);
				ff = new WIN32_FIND_DATA;
			} else {
				char stale[MAX_PATH];
				_snprintf(stale, sizeof(stale), "rmcache\\%s", ff->cFileName);
				stale[sizeof(stale) - 1] = '\0';
				DeleteFile(stale);
				DeleteFile((std::string(stale) + ".num").c_str());
				strncat(stale, ".pv4", sizeof(stale) - strlen(stale) - 1);
				DeleteFile(stale);
			}
		} while (FindNextFile(handle, ff) != 0);
		FindClose(handle);
	}

	/*
	 * The last record was allocated but never added to the list (the
	 * enumeration ended). Free it here.
	 */
	delete ff;

	/*
	 * Limit the cache to a fixed number of entries. While there are too many
	 * cached maps, repeatedly find the oldest file and delete it.
	 */
	while (files.Count() > 70) {
		FILETIME oldesttime;
		oldesttime.dwLowDateTime = 0xFFFFFFFF;
		oldesttime.dwHighDateTime = 0x7FFFFFFF;

		int oldest = -1;
		for (int index = 0; index < files.Count(); index++) {
			WIN32_FIND_DATA * file = files[index];

			if (file->ftLastAccessTime.dwHighDateTime != 0) {
				if (CompareFileTime(&file->ftLastAccessTime, &oldesttime) == -1) {
					oldest = index;
					oldesttime.dwLowDateTime = files[index]->ftLastAccessTime.dwLowDateTime;
					oldesttime.dwHighDateTime = files[index]->ftLastAccessTime.dwHighDateTime;
				}
			} else if (file->ftCreationTime.dwHighDateTime != 0) {
				if (CompareFileTime(&file->ftCreationTime, &oldesttime) == -1) {
					oldest = index;
					oldesttime.dwLowDateTime = files[index]->ftCreationTime.dwLowDateTime;
					oldesttime.dwHighDateTime = files[index]->ftCreationTime.dwHighDateTime;
				}
			} else if (file->ftLastWriteTime.dwHighDateTime != 0) {
				if (CompareFileTime(&file->ftLastWriteTime, &oldesttime) == -1) {
					oldest = index;
					oldesttime.dwLowDateTime = files[index]->ftLastWriteTime.dwLowDateTime;
					oldesttime.dwHighDateTime = files[index]->ftLastWriteTime.dwHighDateTime;
				}
			}
		}

		if (oldest == -1) {
			break;
		}

		char fullname[MAX_PATH];
		_snprintf(fullname, sizeof(fullname), "rmcache\\%s", files[oldest]->cFileName);
		fullname[sizeof(fullname) - 1] = '\0';
		if (!DeleteFile(fullname)) {
			break;
		}
		DeleteFile((std::string(fullname) + ".num").c_str());
		strncat(fullname, ".pv4", sizeof(fullname) - strlen(fullname) - 1);
		DeleteFile(fullname);

		delete files[oldest];
		files.Delete_Index(oldest);
	}

	while (files.Count()) {
		delete files[0];
		files.Delete_Index(0);
	}
}


namespace {

using SeedSettings = std::array<int, 28>;

SeedSettings Settings_Of(MapSeedClass const & s)
{
	// Create_Tiberium lets no creatures loose in a blue zone, so there the lifeforms choice changes nothing on the map.
	int const wildlife = Theater_Traits(Biome_Theater(s.Biome)).IsBlueZone ? 0 : s.TiberiumWildlife;
	return {s.Biome, s.Hills, s.Time, s.WaterAmount, s.NumPlayers, s.Tiberium, s.TiberiumLayout, s.Vegetation,
		s.Cities, s.Width, s.Height, s.Accessibility, s.Cliffs, s.Seed, wildlife, s.VeinholeMonsters,
		s.TechStructures, s.Symmetry, s.UseTechStructures, s.UseIonStorms, s.UseBlueTiberium, s.UseTransitions,
		Rulesets::Active(), Addon_Enabled(ADDON_FIRESTORM) ? 1 : 0, Session.IsWDT ? 1 : 0,
		Session.IsWDT ? Session.WDTTerritory : -1, RMG_Ion_Storms_Applied(s) ? 1 : 0, RMG_OUTPUT_REVISION};
}


struct TerrainChoice {
	SeedSettings Settings{};
	int Retry = -1;
	bool Clean = false;

	std::string Context() const
	{
		uint64_t hash = 14695981039346656037ull;
		uint32_t tag = 0;
		for (int value : Settings) hash = RMGDigest::Mix(hash, tag++, value);
		hash = RMGDigest::Mix(hash, tag++, Retry);
		hash = RMGDigest::Mix(hash, tag, Clean ? 1 : 0);
		char text[17];
		RMGDigest::Format(hash, text, sizeof(text));
		return text;
	}

	int For(MapSeedClass const & seed) const
	{
		return Retry >= 0 && Retry <= RMGStarts::TERRAIN_RETRIES && Settings == Settings_Of(seed) ? Retry : -1;
	}
};


TerrainChoice Read_Terrain(MapSeedClass const & seed, int retry, int clean, char const * context)
{
	if (retry < 0 || retry > RMGStarts::TERRAIN_RETRIES || (clean != 0 && clean != 1)) return {};
	TerrainChoice const choice{Settings_Of(seed), retry, clean != 0};
	return choice.Context() == context ? choice : TerrainChoice{};
}


bool Is_Clean_Terrain(RMGStarts::Verdict const & verdict, int retry, int cells)
{
	// A fault-free incumbent prevents Is_Taken from relaxing its gates on the last retry.
	return RMGStarts::Is_Taken(verdict, RMGStarts::Verdict{true}, retry, cells);
}


TerrainChoice PreviewTerrain;
TerrainChoice LoadedTerrain;
bool ScenarioRetry = false;

}

void RMG_Begin_Progress(void)
{
	if (RMGProgressPresses > 0) {
		RMGProgressFloor = RMGProgressHighWater;
		return;
	}
	RMGProgressFloor = 0;
	RMGProgressHighWater = 0;
	RMGProgressPercent = 0;
}


RMGProgressPress::RMGProgressPress(void)
{
	if (RMGProgressPresses == 0) RMG_Begin_Progress();
	RMGProgressPresses++;
}


RMGProgressPress::~RMGProgressPress(void)
{
	RMGProgressPresses--;
	if (RMGProgressPresses == 0) RMGProgressFloor = 0;
}


static void Show_Percent(int percent)
{
	RMGProgressPercent = RMGProgressPresses > 0 ? std::max(RMGProgressPercent, percent) : percent;
}


// The last stretch of a build (the preview and the files) moves the shell's progress ring on too.
static void Ring_Progress(int percent)
{
	Show_Percent(percent);
	if (RMGCallback != NULL) RMGCallback();
}


/// <summary>
/// Generates the random map the player has asked for.
/// This routine is what the map generator dialog's preview and generate buttons come down
/// to. A map that has been built for these exact settings before is kept in a cache and
/// merely fetched back, so flipping between two seeds costs nothing the second time. The
/// finished preview is left in RandMap.img for the lobby to show.
/// </summary>
/// <param name="dialog">The dialog to show generation progress within.</param>
/// <param name="callback">Progress callback to run while the map is being built.</param>
/// <returns>bool; Was the map built? A map without a start for every player is not cached or written.</returns>
bool Do_Random_Map(HWND dialog, bool (*callback)())
{
	if (!ModeMaps::Is_Worker()) ModeMaps::Stop_Worker();
	// The generator names the houses, which a caller ahead of any lobby has not had read yet.
	if (HouseTypes.Count() == 0) {
		Prepare_Side_Roster();
	}

	if (Session.IsWDT) {
		WDTTerritory const * wdt = WDT_Get_Territory(Session.WDTTerritory);
		if (wdt != NULL) {
			RandomMapGen.SeedData.NumPlayers = (wdt->NumPlayers >= 4) ? 4 : 2;
		}
	}
	RMGCacheHit = false;
	char *digest = CalcRandomMapDigest(true);
	char name[128];
	memset(name, 0, sizeof(name));
	strncpy(name, "rmcache\\", sizeof(name));
	strncat(name, digest, sizeof(name) - strlen(name) - 1);
	delete [] digest;
	char revision[16];
	_snprintf(revision, sizeof(revision), "-r%d%s.mmp", RMG_OUTPUT_REVISION, Definitive_Map_Dressing() ? "" : "c");
	revision[sizeof(revision) - 1] = '\0';
	strncat(name, revision, sizeof(name) - strlen(name) - 1);
	DebugString("Cache filename is %s\n", name);
	CCFileClass cfile(name);

	// Each cached picture has a full-color copy with its start markers beside it; one without is rebuilt.
	char sidename[160];
	_snprintf(sidename, sizeof(sidename), "%s.pv4", name);
	sidename[sizeof(sidename) - 1] = '\0';

	// How many tech structures and veinholes the map got stands beside the picture as well.
	std::string const countname = std::string(name) + ".num";

	// The cached files are the very files a build writes (see below), so a hit copies them back as they are.
	if (!RMGBenchNoCache && cfile.Is_Available() && GetFileAttributesA(sidename) != INVALID_FILE_ATTRIBUTES) {
		char counts[128] = {};
		RawFileClass countfile(countname.c_str());
		if (countfile.Is_Available()) countfile.Read(counts, sizeof(counts) - 1);
		int retry = -1;
		int clean = -1;
		char context[18] = {};
		TerrainChoice choice;
		if (std::sscanf(counts, "tech=%*d veinholes=%*d retry=%d clean=%d context=%17s", &retry, &clean, context) == 3) {
			choice = Read_Terrain(RandomMapGen.SeedData, retry, clean, context);
		}
		if (choice.Retry >= 0 && CopyFileA(name, "RandMap.img", FALSE) && CopyFileA(sidename, "RandMap.img.pv4", FALSE)) {
			PreviewTerrain = choice;
			RMGCacheHit = true;
			RandomMapGen.Placed = RMGPlaced::Parse(counts);
			return(true);
		}
	}

	RMGCallback = callback;
	RandomMapGen.SeedData.Callback = callback;
	if (RandomMapGen.SeedData.Seed == -1) {
		RandomMapGen.SeedData.Seed = Sim_Random_Pick(0U, 65535U);
	}
	bool const built = RandomMapGen.Generate_Random_Map(true, dialog);
	if (built) {
		Ring_Progress(RMGSpeed::RING_PREVIEW);
		RandomMapGen.MapPreview->Create_Preview();
		Ring_Progress(RMGSpeed::RING_FILES);
	}

	if (RandomMapGen.MapSeeder != NULL) {
		delete RandomMapGen.MapSeeder;
	}

	RandomMapGen.MapSeeder = new MapSeedClass;
	RandomMapGen.MapSeeder->Copy_Settings(RandomMapGen.SeedData);

	Scen->Set_Scenario_Name(Fetch_String(TXT_RANDOM_MAP_DESCRIPTION));
	Title_Screen_Restore();

	if (RandomMapGen.MapPreview != NULL) {
		if (built && RandomMapGen.MapPreview->Get_Preview_Surface() != NULL) {
			RawFileClass file("RandMap.img");
			Write_PCX_File(file, *RandomMapGen.MapPreview->Get_Preview_Surface(), &GamePalette);
			CreateDirectoryA("rmcache", NULL);
			RandomMapGen.MapPreview->Write_Raw("RandMap.img.pv4");
			// Different contexts share a filename, so retire the old context before replacing either picture.
			int const retry = PreviewTerrain.For(RandomMapGen.SeedData);
			if (retry >= 0 && (DeleteFileA(countname.c_str()) || GetLastError() == ERROR_FILE_NOT_FOUND)
				&& CopyFileA("RandMap.img", name, FALSE) && CopyFileA("RandMap.img.pv4", sidename, FALSE)) {
				std::string const counts = RMGPlaced::Text(RandomMapGen.Placed) + " retry=" + std::to_string(retry)
					+ " clean=" + std::to_string(PreviewTerrain.Clean) + " context=" + PreviewTerrain.Context();
				RawFileClass countfile(countname.c_str());
				countfile.Write(counts.c_str(), (int)counts.size());
			}
			Clean_Up_RMCache();
		}
		delete RandomMapGen.MapPreview;
		RandomMapGen.MapPreview = NULL;
	}
	if (built) {
		Ring_Progress(RMGSpeed::RING_DONE);
	}
	return(built);
}


bool Render_Random_Map_Preview(char const * path, bool (*callback)())
{
	if (!ModeMaps::Is_Worker()) ModeMaps::Stop_Worker();
	if (path == NULL || path[0] == '\0' || RandomMapGen.SeedData.Seed < 0) {
		return(false);
	}
	if (HouseTypes.Count() == 0) {
		Prepare_Side_Roster();
	}

	bool const quiet = RMGQuietProgress;
	RMGQuietProgress = true;
	RMG_Begin_Progress();
	RMGCallback = callback;
	RandomMapGen.SeedData.Callback = callback;
	bool const built = RandomMapGen.Generate_Random_Map(true, NULL);
	RMGCallback = MapGen_Call_Back;
	RandomMapGen.SeedData.Callback = NULL;
	RMGQuietProgress = quiet;

	if (built) {
		if (RandomMapGen.MapSeeder != NULL) {
			delete RandomMapGen.MapSeeder;
		}
		RandomMapGen.MapSeeder = new MapSeedClass;
		RandomMapGen.MapSeeder->Copy_Settings(RandomMapGen.SeedData);
	}

	bool written = false;
	if (built && RandomMapGen.MapPreview != NULL) {
		// The last stretch moves the progress ring on to its end, as in Do_Random_Map.
		Show_Percent(RMGSpeed::RING_PREVIEW);
		if (callback != NULL) callback();
		RandomMapGen.MapPreview->Create_Preview();
		Show_Percent(RMGSpeed::RING_DONE);
		written = RandomMapGen.MapPreview->Write_Raw(path);
		delete RandomMapGen.MapPreview;
		RandomMapGen.MapPreview = NULL;
	}
	return(written);
}


/// <summary>
/// Dialog procedure for the random map generator ("Map Seed") dialog.
/// Handles previewing, generating, saving, loading and deleting random maps, and randomizing
/// the generator settings. The dialog's result code is written through the DWLP_USER pointer set
/// up by Do_Random_Map_Dialog so that writing it ends that dialog's modal message loop.
/// </summary>
/// <param name="window">Handle to the dialog window.</param>
/// <param name="message">Window message identifier.</param>
/// <param name="wparam">Message-specific first parameter.</param>
/// <param name="lparam">Message-specific second parameter.</param>
/// <returns>TRUE if the message was processed, FALSE otherwise.</returns>
INT_PTR CALLBACK Map_Seed_Dialog_Proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
	static int _unused = -1;
	static bool _symmetry_custom = false;

	INT_PTR result = OwnerDraw::Default_Dialog_Proc(window, message, wparam, lparam);
	if (result) {
		return(result);
	}

	int * state = (int *)GetWindowLongPtrA(window, DWLP_USER);

	switch (message) {

		/*
		 * Repaint the map preview, if one exists.
		 */
		case WM_PAINT:
			if (RandomMapGen.MapPreview != NULL) {
				RandomMapGen.MapPreview->Blit_Preview(window);
			}
			ValidateRect(window, NULL);
			return(0);

		/*
		 * Initialize the dialog controls from the current seed settings.
		 */
		case WM_INITDIALOG: {
			_unused = -1;
			RMGDialogBuilt = false;
			HWND handle = GetDlgItem(window, IDC_MAPGEN_PREVIEW);
			if (Debug_Map) {
				EnableWindow(handle, false);
			} else {
				EnableWindow(handle, true);
			}
			if (RandomMapGen.SeedData.Seed == -1) {
				RandomMapGen.SeedData.Seed = Sim_Random_Pick(0U, 65535U);
			}
			RandomMapGen.SeedData.Set_Settings(window);
			_symmetry_custom = (RandomMapGen.SeedData.Symmetry != MapSeedClass::Default_Symmetry_For_Players(RandomMapGen.SeedData.NumPlayers));

			bool enable = RandomMapGen.SeedData.Files_Present();
			handle = GetDlgItem(window, IDC_MAPGEN_LOAD_MAP);
			if (handle != NULL) {
				EnableWindow(handle, enable);
			}
			handle = GetDlgItem(window, IDC_MAPGEN_DELETE_MAP);
			if (handle == NULL) {
				return(0);
			}
			EnableWindow(handle, enable);
			return(0);
		}

		case WM_COMMAND:
			switch (LOWORD(wparam)) {

				/*
				 * Generate the map and accept the dialog.
				 */
				case IDOK:
					RandomMapGen.SeedData.Get_Settings(window);
					if (Debug_Map) {
						RandomMapGen.Generate_Random_Map(false, window);
						Scen->Set_Scenario_Name(Fetch_String(TXT_RANDOM_MAP_DESCRIPTION));
						Write_Scenario_INI("RandMap.Map", true);
					} else {
						// A map not built for these settings is built now; one without every start is not accepted.
						if (!Dialog_Built_Current()) {
							if (!Dialog_Build(window, true)) {
								return(1);
							}
							if (Debug_Map) {
								Scen->Set_Scenario_Name(Fetch_String(TXT_RANDOM_MAP_DESCRIPTION));
								Write_Scenario_INI("RandMap.Map", true);
							}
						}
					}
					*state = 1;
					return(1);

				/*
				 * Cancel the dialog.
				 */
				case IDCANCEL:
					*state = 2;
					return(1);

				/*
				 * Load a saved map seed.
				 */
				case IDC_MAPGEN_LOAD_MAP:
					RandomMapGen.SeedData.Get_Settings(window);
					if (RandomMapGen.SeedData.LoadOptionsClass::Load() == true) {
						_symmetry_custom = true;
						PostMessageA(window, WM_COMMAND, MAKEWPARAM(IDC_MAPGEN_PREVIEW, BN_CLICKED), (LPARAM)GetDlgItem(window, IDC_MAPGEN_PREVIEW));
					}
					RandomMapGen.SeedData.Set_Settings(window);
					return(0);

				/*
				 * Save the current map seed.
				 */
				case IDC_MAPGEN_SAVE_MAP: {
					RandomMapGen.SeedData.Get_Settings(window);
					RandomMapGen.SeedData.MapDescription[0] = '\0';
					RandomMapGen.SeedData.LoadOptionsClass::Save(RandomMapGen.SeedData.MapDescription);

					bool enable = RandomMapGen.SeedData.Files_Present();
					HWND handle = GetDlgItem(window, IDC_MAPGEN_LOAD_MAP);
					if (handle != NULL) {
						EnableWindow(handle, enable);
					}
					handle = GetDlgItem(window, IDC_MAPGEN_DELETE_MAP);
					if (handle == NULL) {
						return(0);
					}
					EnableWindow(handle, enable);
					return(0);
				}

				/*
				 * Delete the saved map seed.
				 */
				case IDC_MAPGEN_DELETE_MAP: {
					RandomMapGen.SeedData.Get_Settings(window);
					RandomMapGen.SeedData.LoadOptionsClass::Delete();

					bool enable = RandomMapGen.SeedData.Files_Present();
					HWND handle = GetDlgItem(window, IDC_MAPGEN_LOAD_MAP);
					if (handle != NULL) {
						EnableWindow(handle, enable);
					}
					handle = GetDlgItem(window, IDC_MAPGEN_DELETE_MAP);
					if (handle == NULL) {
						return(0);
					}
					EnableWindow(handle, enable);
					return(0);
				}

				/*
				 * Build and display a preview of the current map seed.
				 */
				case IDC_MAPGEN_PREVIEW:
					RandomMapGen.SeedData.Get_Settings(window);
					if (!Dialog_Build(window, true)) {
						return(0);
					}
					RandomMapGen.MapPreview->Create_Preview();
					if (RandomMapGen.MapSeeder != NULL) {
						delete RandomMapGen.MapSeeder;
					}
					RandomMapGen.MapSeeder = new MapSeedClass;
					RandomMapGen.MapSeeder->Copy_Settings(RandomMapGen.SeedData);
					PostMessageA(window, WM_PAINT, 0, 0);
					return(0);

				/*
				 * Randomize the generator settings.
				 */
				case IDC_MAPGEN_SURPRISE:
					RandomMapGen.SeedData.Get_Settings(window);
					RandomMapGen.SeedData.Randomize();
					_symmetry_custom = false;
					RandomMapGen.SeedData.Set_Settings(window);
					return(0);

				case IDC_MAPGEN_SYMMETRY:
					if (HIWORD(wparam) == CBN_SELCHANGE) {
						_symmetry_custom = true;
					}
					return(0);

				default:
					return(0);
			}

		case WM_HSCROLL:
			if (!Session.IsWDT && !_symmetry_custom && (HWND)lparam == GetDlgItem(window, IDC_MAPGEN_PLAYERS)) {
				HWND sym = GetDlgItem(window, IDC_MAPGEN_SYMMETRY);
				if (sym != NULL) {
					int const players = Slider_GetPos((HWND)lparam);
					int const def_sym = MapSeedClass::Default_Symmetry_For_Players(players);
					SendMessageA(sym, CB_SETCURSEL, def_sym, 0);
				}
			}
			return(0);

		default:
			return(0);
	}
}


/// <summary>
/// Reads the map generator dialog into these settings.
/// This routine is called before a preview or a generate, so that whatever the player has
/// dialed in on the controls becomes the seed the generator works from. The settings taken
/// off the dialog are run through Fixup_Settings, so an impossible combination can never
/// reach the generator. The Firestorm settings are cleared away when that addon is absent.
/// </summary>
/// <param name="dialog">The map generator dialog to read.</param>
void MapSeedClass::Get_Settings(HWND dialog)
{
	WDTTerritory * wdt = NULL;
	if (Session.IsWDT) {
		wdt = WDT_Get_Territory(Session.WDTTerritory);
	}

	HWND handle;
	char str[30];

	handle = GetDlgItem(dialog, IDC_MAPGEN_ENVIRONMENT);
	Biome = ComboBox_GetItemData(handle, ComboBox_GetCurSel(handle));

	handle = GetDlgItem(dialog, IDC_MAPGEN_TIME_OF_DAY);
	Time = ComboBox_GetItemData(handle, ComboBox_GetCurSel(handle));

	handle = GetDlgItem(dialog, IDC_MAPGEN_MAP_WIDTH);
	Width = ComboBox_GetItemData(handle, ComboBox_GetCurSel(handle));

	handle = GetDlgItem(dialog, IDC_MAPGEN_MAP_HEIGHT);
	Height = ComboBox_GetItemData(handle, ComboBox_GetCurSel(handle));

	handle = GetDlgItem(dialog, IDC_MAPGEN_SYMMETRY);
	if (handle != NULL) {
		LRESULT sel = ComboBox_GetCurSel(handle);
		if (sel != CB_ERR) {
			Symmetry = (int)ComboBox_GetItemData(handle, sel);
		}
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_DIMENSION_EDIT);
	GetWindowText(handle, str, ARRAY_SIZE(str));
	Seed = atoi(str);

	handle = GetDlgItem(dialog, IDC_MAPGEN_TIBERIUM_AMOUNT);
	Tiberium = Slider_GetPos(handle);

	if (wdt != NULL) {
		NumPlayers = (wdt->NumPlayers >= 4) ? 4 : 2;
	} else {
		handle = GetDlgItem(dialog, IDC_MAPGEN_PLAYERS);
		NumPlayers = Slider_GetPos(handle);
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_HILLS);
	Hills = Slider_GetPos(handle);

	handle = GetDlgItem(dialog, IDC_MAPGEN_WATER);
	WaterAmount = Slider_GetPos(handle);

	handle = GetDlgItem(dialog, IDC_MAPGEN_CLIFFS);
	Cliffs = Slider_GetPos(handle);

	handle = GetDlgItem(dialog, IDC_MAPGEN_VEGETATION);
	Vegetation = Slider_GetPos(handle);

	handle = GetDlgItem(dialog, IDC_MAPGEN_CITIES);
	Cities = Slider_GetPos(handle);

	handle = GetDlgItem(dialog, IDC_MAPGEN_ACCESSIBILITY);
	Accessibility = Slider_GetPos(handle);

	handle = GetDlgItem(dialog, IDC_MAPGEN_TIBERIUM_FIELDS);
	TiberiumLayout = Slider_GetPos(handle);

	TiberiumWildlife = 0;
	VeinholeMonsters = 0;
	UseIonStorms = false;
	UseTransitions = false;
	UseBlueTiberium = false;

	if (Addon_Enabled(ADDON_FIRESTORM)) {
		handle = GetDlgItem(dialog, IDC_MAPGEN_LIFEFORMS);
		if (handle != NULL) {
			TiberiumWildlife = Button_GetCheck(handle) == BST_CHECKED ? 30 : 0;
		}

		handle = GetDlgItem(dialog, IDC_MAPGEN_VEINHOLES);
		if (handle != NULL) {
			VeinholeMonsters = Slider_GetPos(handle);
		}

		handle = GetDlgItem(dialog, IDC_MAPGEN_ION_STORMS);
		if (handle != NULL) {
			UseIonStorms = Button_GetCheck(handle) == BST_CHECKED;
		}

		handle = GetDlgItem(dialog, IDC_MAPGEN_TRANSITIONS);
		if (handle != NULL) {
			UseTransitions = Button_GetCheck(handle) == BST_CHECKED;
		}

		UseBlueTiberium = (double)Tiberium > 0.75;
	}

	Fixup_Settings();
}


/// <summary>
/// Fills the map generator dialog in from these settings.
/// This routine is the counterpart of Get_Settings, and is called whenever the dialog must
/// show a different set of options -- when it first appears, after a randomize, and after a
/// load. In a tournament game the controls are further restricted, or locked outright, to
/// whatever the territory permits the player to meddle with.
/// </summary>
/// <param name="dialog">The map generator dialog to fill in.</param>
void MapSeedClass::Set_Settings(HWND dialog)
{
	static char _win_name[24];

	static int _biome_names[BIOME_COUNT] = {
		TXT_BIOME_TUNDRA,
		TXT_BIOME_TAIGA,
		TXT_BIOME_TEMPERATE,
		TXT_BIOME_DESERT,
		TXT_BIOME_MUTATED,
		TXT_BIOME_PACIFICNW,
		TXT_BIOME_TOKYO,
		TXT_BIOME_BADLANDS
	};

	static int _time_names[TIME_OF_DAY_COUNT] = {
		TXT_TIME_MORNING,
		TXT_TIME_AFTERNOON,
		TXT_TIME_DUSK,
		TXT_TIME_NIGHT
	};

	static int _map_size_names[MAPSIZE_COUNT] = {
		TXT_MAPSIZE_SMALL,
		TXT_MAPSIZE_MEDIUM,
		TXT_MAPSIZE_LARGE,
		TXT_MAPSIZE_VERY_LARGE,
		TXT_MAPSIZE_HUGE,
		TXT_MAPSIZE_GIGANTIC,
		TXT_MAPSIZE_COLOSSAL
	};

	WDTTerritory *wdt = NULL;
	if (Session.IsWDT) {
		wdt = WDT_Get_Territory(Session.WDTTerritory);
	}

	Fixup_Settings();

	HWND handle;
	LRESULT item;
	int i;

	handle = GetDlgItem(dialog, IDC_MAPGEN_ENVIRONMENT);
	while (SendMessageA(handle, CB_GETCOUNT, 0, 0) > 0) {
		SendMessageA(handle, CB_DELETESTRING, 0, 0);
	}
	for (i = BIOME_FIRST; i < BIOME_COUNT; i++) {
		if (Biome_Is_Offered(i)) {
			item = SendMessageA(handle, CB_ADDSTRING, 0, (LPARAM)Fetch_String(_biome_names[i]));
			SendMessageA(handle, CB_SETITEMDATA, item, i);
		}
	}
	item = SendMessageA(handle, CB_FINDSTRING, 0, (LPARAM)Fetch_String(_biome_names[Biome]));
	SendMessageA(handle, CB_SETCURSEL, item, 0);

	handle = GetDlgItem(dialog, IDC_MAPGEN_TIME_OF_DAY);
	while (SendMessageA(handle, CB_GETCOUNT, 0, 0) > 0) {
		SendMessageA(handle, CB_DELETESTRING, 0, 0);
	}
	for (i = TIME_OF_DAY_FIRST; i < TIME_OF_DAY_COUNT; i++) {
		item = SendMessageA(handle, CB_ADDSTRING, 0, (LPARAM)Fetch_String(_time_names[i]));
		SendMessageA(handle, CB_SETITEMDATA, item, i);
	}
	item = SendMessageA(handle, CB_FINDSTRING, 0, (LPARAM)Fetch_String(_time_names[Time]));
	SendMessageA(handle, CB_SETCURSEL, item, 0);

	handle = GetDlgItem(dialog, IDC_MAPGEN_MAP_WIDTH);
	while (SendMessageA(handle, CB_GETCOUNT, 0, 0) > 0) {
		SendMessageA(handle, CB_DELETESTRING, 0, 0);
	}
	for (i = 0; i < MAPSIZE_OFFERED; i++) {
		item = SendMessageA(handle, CB_ADDSTRING, 0, (LPARAM)Fetch_String(_map_size_names[i]));
		SendMessageA(handle, CB_SETITEMDATA, item, i);
	}
	item = SendMessageA(handle, CB_FINDSTRING, 0, (LPARAM)Fetch_String(_map_size_names[Width]));
	SendMessageA(handle, CB_SETCURSEL, item, 0);

	handle = GetDlgItem(dialog, IDC_MAPGEN_MAP_HEIGHT);
	while (SendMessageA(handle, CB_GETCOUNT, 0, 0) > 0) {
		SendMessageA(handle, CB_DELETESTRING, 0, 0);
	}
	for (i = 0; i < MAPSIZE_OFFERED; i++) {
		item = SendMessageA(handle, CB_ADDSTRING, 0, (LPARAM)Fetch_String(_map_size_names[i]));
		SendMessageA(handle, CB_SETITEMDATA, item, i);
	}
	item = SendMessageA(handle, CB_FINDSTRING, 0, (LPARAM)Fetch_String(_map_size_names[Height]));
	SendMessageA(handle, CB_SETCURSEL, item, 0);

	handle = GetDlgItem(dialog, IDC_MAPGEN_SYMMETRY);
	if (handle != NULL) {
		static char const * const _symmetry_names[SYMMETRY_COUNT] = {
			"Off",
			"180\xB0",
			"4-Way"
		};
		while (SendMessageA(handle, CB_GETCOUNT, 0, 0) > 0) {
			SendMessageA(handle, CB_DELETESTRING, 0, 0);
		}
		for (i = 0; i < SYMMETRY_COUNT; i++) {
			item = SendMessageA(handle, CB_ADDSTRING, 0, (LPARAM)_symmetry_names[i]);
			SendMessageA(handle, CB_SETITEMDATA, item, i);
		}
		SendMessageA(handle, CB_SETCURSEL, (WPARAM)(int)RMGSymmetry::Clamp_Mode(Symmetry), 0);
		if (wdt != NULL) {
			EnableWindow(handle, FALSE);
		}
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_DIMENSION_EDIT);
	sprintf(_win_name, "%d", Seed);
	SetWindowTextA(handle, _win_name);
	if (wdt != NULL) {
		EnableWindow(handle, wdt->UserModSeed ? TRUE : FALSE);
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_TIBERIUM_AMOUNT);
	if (wdt != NULL) {
		Set_Scroll_Bar(handle, wdt->TiberiumAmountMin, wdt->TiberiumAmountMax, Tiberium, wdt->UserModTiberiumAmount);

		bool const paired = wdt->NumPlayers >= 4;
		CheckDlgButton(dialog, IDC_WDT_1ON1, paired ? FALSE : TRUE);
		CheckDlgButton(dialog, IDC_WDT_2ON2, paired ? TRUE : FALSE);
		EnableWindow(GetDlgItem(dialog, IDC_WDT_1ON1), FALSE);
		EnableWindow(GetDlgItem(dialog, IDC_WDT_2ON2), FALSE);
	} else {
		Set_Scroll_Bar(handle, 1, 100, Tiberium, TRUE);

		handle = GetDlgItem(dialog, IDC_MAPGEN_PLAYERS);
		Set_Scroll_Bar(handle, 2, MAX_START_POSITIONS, NumPlayers, TRUE);
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_HILLS);
	if (wdt != NULL) {
		Set_Scroll_Bar(handle, wdt->HillsMin, wdt->HillsMax, Hills, wdt->UserModHills);
	} else {
		Set_Scroll_Bar(handle, 0, 100, Hills, TRUE);
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_WATER);
	if (wdt != NULL) {
		Set_Scroll_Bar(handle, wdt->WaterMin, wdt->WaterMax, WaterAmount, wdt->UserModWater);
	} else {
		Set_Scroll_Bar(handle, 0, 100, WaterAmount, TRUE);
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_CLIFFS);
	if (wdt != NULL) {
		Set_Scroll_Bar(handle, wdt->CliffsMin, wdt->CliffsMax, Cliffs, wdt->UserModCliffs);
	} else {
		Set_Scroll_Bar(handle, 0, 100, Cliffs, TRUE);
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_VEGETATION);
	if (wdt != NULL) {
		Set_Scroll_Bar(handle, wdt->VegetationMin, wdt->VegetationMax, Vegetation, wdt->UserModVegetation);
	} else {
		Set_Scroll_Bar(handle, 0, 100, Vegetation, TRUE);
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_CITIES);
	if (wdt != NULL) {
		Set_Scroll_Bar(handle, wdt->CitiesMin, wdt->CitiesMax, Cities, wdt->UserModCities);
	} else {
		Set_Scroll_Bar(handle, 0, 100, Cities, TRUE);
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_TIBERIUM_FIELDS);
	if (wdt != NULL) {
		Set_Scroll_Bar(handle, wdt->TiberiumFieldsMin, wdt->TiberiumFieldsMax, TiberiumLayout, wdt->UserModTiberiumFields);
	} else {
		Set_Scroll_Bar(handle, 0, 100, TiberiumLayout, TRUE);
	}

	handle = GetDlgItem(dialog, IDC_MAPGEN_ACCESSIBILITY);
	if (wdt != NULL) {
		Set_Scroll_Bar(handle, wdt->AccessibilityMin, wdt->AccessibilityMax, Accessibility, wdt->UserModAccessability);

		EnableWindow(GetDlgItem(dialog, IDC_MAPGEN_ENVIRONMENT), wdt->UserModBiome ? TRUE : FALSE);
		EnableWindow(GetDlgItem(dialog, IDC_MAPGEN_TIME_OF_DAY), wdt->UserModTime ? TRUE : FALSE);
		EnableWindow(GetDlgItem(dialog, IDC_MAPGEN_MAP_WIDTH), wdt->UserModWidth ? TRUE : FALSE);
		EnableWindow(GetDlgItem(dialog, IDC_MAPGEN_MAP_HEIGHT), wdt->UserModHeight ? TRUE : FALSE);

		Set_Checkbox(GetDlgItem(dialog, IDC_MAPGEN_LIFEFORMS), TiberiumWildlife > 0, wdt->UserModTiberiumCreatures);

		Set_Scroll_Bar(GetDlgItem(dialog, IDC_MAPGEN_VEINHOLES), 0, 5, VeinholeMonsters, wdt->UserModVeinholeMonsters);

		Set_Checkbox(GetDlgItem(dialog, IDC_MAPGEN_TRANSITIONS), UseTransitions, wdt->UserModTimeTransitions);

		Set_Checkbox(GetDlgItem(dialog, IDC_MAPGEN_ION_STORMS), UseIonStorms, wdt->UserModBooleans != 0);

		if (!wdt->UserModBiome && !wdt->UserModTime && !wdt->UserModCliffs && !wdt->UserModAccessability &&
			!wdt->UserModHills && !wdt->UserModTiberiumAmount && !wdt->UserModTiberiumFields && !wdt->UserModWater &&
			!wdt->UserModVegetation && !wdt->UserModCities && !wdt->UserModWidth && !wdt->UserModHeight &&
			!wdt->UserModVeinholeMonsters) {
			EnableWindow(GetDlgItem(dialog, IDC_MAPGEN_SURPRISE), FALSE);
		}

	} else {

		Set_Scroll_Bar(handle, 0, 100, Accessibility, TRUE);

		Set_Checkbox(GetDlgItem(dialog, IDC_MAPGEN_LIFEFORMS), TiberiumWildlife > 0, TRUE);

		Set_Scroll_Bar(GetDlgItem(dialog, IDC_MAPGEN_VEINHOLES), 0, 5, VeinholeMonsters, TRUE);

		Set_Checkbox(GetDlgItem(dialog, IDC_MAPGEN_TRANSITIONS), UseTransitions, TRUE);

		Set_Checkbox(GetDlgItem(dialog, IDC_MAPGEN_ION_STORMS), UseIonStorms, TRUE);
	}

	InvalidateRect(dialog, 0, 0);
}


/// <summary>
/// Sets up one of the map generation sliders.
/// This routine is used by Set_Settings to point a slider at the span of values its setting
/// is permitted to take. A setting with nothing left to choose between is shown disabled
/// rather than hidden, so the dialog keeps its shape.
/// </summary>
/// <param name="handle">The slider control to set up.</param>
/// <param name="min">The lowest value the slider may be dragged to.</param>
/// <param name="max">The highest value the slider may be dragged to.</param>
/// <param name="position">Where the thumb should sit.</param>
/// <param name="enable">Should the player be allowed to move this slider?</param>
void MapSeedClass::Set_Scroll_Bar(HWND handle, unsigned int min, unsigned int max, int position, bool enable)
{
	if (max <= min) {
		EnableWindow(handle, FALSE);
		Slider_SetRange(handle, 0, 100);
		Slider_SetPos(handle, position);
	} else {
		EnableWindow(handle, enable);
		Slider_SetRange(handle, min, max);
		Slider_SetPos(handle, position);
	}
}


/// <summary>
/// Sets up one of the map generation checkboxes.
/// This routine is the companion of Set_Scroll_Bar, and is used by Set_Settings to show a
/// setting the dialog offers as a simple yes or no. A setting the player is not allowed to
/// touch is shown disabled rather than hidden, so the dialog keeps its shape.
/// </summary>
/// <param name="handle">The checkbox control to set up.</param>
/// <param name="state">Should the box be shown checked?</param>
/// <param name="enable">Should the player be allowed to change this setting?</param>
void MapSeedClass::Set_Checkbox(HWND handle, bool state, bool enable)
{
	Button_SetCheck(handle, state != 0);
	Button_Enable(handle, enable);
}


/// <summary>
/// Rolls a fresh set of map generation settings.
/// This routine is what the dialog's randomize button calls, handing the player a whole new
/// map to consider for the price of one click. A tournament territory may forbid the player
/// to touch some of the settings; those are left alone, and the rest are rolled within
/// whatever range the territory allows.
/// </summary>
void MapSeedClass::Randomize(void)
{
	WDTTerritory *wdt = NULL;

	int last_biome = BIOME_COUNT - 1;
	while (last_biome > BIOME_MUTATED && !Biome_Is_Offered(last_biome)) --last_biome;
	if (Session.IsWDT) {

		wdt = WDT_Get_Territory(Session.WDTTerritory);
		if (wdt == NULL || wdt->UserModBiome) {
			Biome = Sim_Random_Pick<unsigned int>(BIOME_FIRST, last_biome);
		}

	} else {
		Biome = Sim_Random_Pick<unsigned int>(BIOME_FIRST, last_biome);
	}

	if (!Biome_Is_Offered(Biome)) {
		Biome = BIOME_TEMPERATE;
	}

	if (wdt == NULL || wdt->UserModTime) {
		Time = Sim_Random_Pick<unsigned int>(TIME_OF_DAY_FIRST, TIME_OF_DAY_COUNT - 1);
	}

	if (wdt != NULL) {
		Hills = Sim_Random_Pick(wdt->HillsMin, wdt->HillsMax);
		WaterAmount = Sim_Random_Pick(wdt->WaterMin, wdt->WaterMax);
		Tiberium = Sim_Random_Pick(wdt->TiberiumAmountMin, wdt->TiberiumAmountMax);
		TiberiumLayout = Sim_Random_Pick(wdt->TiberiumFieldsMin, wdt->TiberiumFieldsMax);
		Vegetation = Sim_Random_Pick(wdt->VegetationMin, wdt->VegetationMax);
		Cities = Sim_Random_Pick(wdt->CitiesMin, wdt->CitiesMax);
		Accessibility = Sim_Random_Pick(wdt->AccessibilityMin, wdt->AccessibilityMax);
		Cliffs = Sim_Random_Pick(wdt->CliffsMin, wdt->CliffsMax);
	} else {
		Hills = Sim_Random_Pick(0U, 100U);
		WaterAmount = Sim_Random_Pick(0U, 100U);
		Tiberium = Sim_Random_Pick(0U, 100U);
		TiberiumLayout = Sim_Random_Pick(0U, 100U);
		Vegetation = Sim_Random_Pick(0U, 100U);
		Cities = Sim_Random_Pick(0U, 100U);
		Accessibility = Sim_Random_Pick(0U, 100U);
		Cliffs = Sim_Random_Pick(0U, 100U);
	}

	if (wdt == NULL || wdt->UserModWidth) {
		Width = Sim_Random_Pick(0U, 3U);
	}

	if (wdt == NULL || wdt->UserModHeight) {
		Height = Sim_Random_Pick(0U, 3U);
	}

	if (wdt == NULL || wdt->UserModVeinholeMonsters) {
		VeinholeMonsters = Sim_Random_Pick(0U, 5U);
	}

	if (wdt == NULL || wdt->UserModTiberiumCreatures) {
		// The page has a box for this, not a slider: off, or the amount the box stands for.
		TiberiumWildlife = Sim_Random_Pick(0U, 1000U) >= 500U ? 30 : 0;
	}

	UseIonStorms = Addon_Enabled(ADDON_FIRESTORM)
		&& (Session.Options.IonStorms > 0 || (Biome == BIOME_MUTATED && Session.Options.IonStorms != 0));

	if (wdt == NULL || wdt->UserModBlueTiberium) {
		UseBlueTiberium = Sim_Random_Pick(0U, 1000U) >= 500;
	}

	if (wdt == NULL || wdt->UserModTimeTransitions) {
		UseTransitions = (Sim_Random_Pick(0U, 1000U) < 500U && Addon_Enabled(ADDON_FIRESTORM)) ? true : false;
	}

	UseTechStructures = Sim_Random_Pick(0U, 1000U) >= 200U;
	TechStructures = (int)Sim_Random_Pick(1U, 8U);
	Symmetry = Default_Symmetry_For_Players(NumPlayers);

	if (wdt == NULL || wdt->UserModSeed) {
		Seed = Sim_Random_Pick(0U, 65535U);
	}
	Fixup_Settings();
}


/// <summary>
/// Imposes the tournament territory's map settings.
/// A Worldwide Domination Tournament game does not let the players design the battlefield --
/// the territory being fought over dictates what it looks like. This routine replaces the
/// generator settings with that territory's own, and does nothing at all in any other game.
/// </summary>
void MapSeedClass::Fixup_WDT_Settings(void)
{
	if (Session.IsWDT) {
		WDTTerritory *wdt = WDT_Get_Territory(Session.WDTTerritory);
		if (wdt != NULL) {

			UseTransitions = wdt->TimeTransitions;

			if (wdt->Seed == 0) {
				Seed = Sim_Random_Pick(0U, 65535U);
			} else {
				Seed = wdt->Seed;
			}

			switch (wdt->Width) {
				case 0:
					Width = 0;
					break;
				case 1:
					Width = 1;
					break;
				case 2:
					Width = 2;
					break;
				case 3:
					Width = 3;
					break;
				default:
					Width = 1;
					break;

			}

			switch (wdt->Height) {
				case 0:
					Height = 0;
					break;
				case 1:
					Height = 1;
					break;
				case 2:
					Height = 2;
					break;
				case 3:
					Height = 3;
					break;
				default:
					Height = 1;
					break;
			}

			NumPlayers = (wdt->NumPlayers >= 4) ? 4 : 2;

			switch (wdt->Biome) {
				case 1:
					Biome = BIOME_DESERT;
					break;
				case 3:
					Biome = BIOME_TEMPERATE;
					break;
				case 2:
					Biome = BIOME_TAIGA;
					break;
				case 0:
					Biome = BIOME_TUNDRA;
					break;
				case 4:
					Biome = BIOME_MUTATED;
					break;
				case 5:
					Biome = BIOME_PACIFICNW;
					break;
				case 6:
					Biome = BIOME_TOKYO;
					break;
				case 7:
					Biome = BIOME_BADLANDS;
					break;
				default:
					Biome = BIOME_TEMPERATE;
					break;
			}

			switch (wdt->Time) {
				case 2:
					Time = TIME_OF_DAY_MORNING;
					break;
				case 0:
					Time = TIME_OF_DAY_AFTERNOON;
					break;
				case 1:
					Time = TIME_OF_DAY_DUSK;
					break;
				case 3:
					Time = TIME_OF_DAY_NIGHT;
					break;
				default:
					Time = TIME_OF_DAY_AFTERNOON;
					break;
			}

			Cliffs = wdt->CliffsDefault;
			Accessibility = wdt->AccessibilityDefault;
			Hills = wdt->HillsDefault;
			WaterAmount = wdt->WaterDefault;
			Tiberium = wdt->TiberiumAmountDefault;
			TiberiumLayout = wdt->TiberiumFieldsDefault;
			Vegetation = wdt->VegetationDefault;
			Cities = wdt->CitiesDefault;
			TiberiumWildlife = wdt->TiberiumCreatures ? 30 : 0;
			VeinholeMonsters = wdt->Veinholes;
			UseIonStorms = WDT_Territory_Uses_Ion_Storms(Session.WDTTerritory);
			UseBlueTiberium = wdt->BlueTiberium ? true : false;
			// The territory record has no tech structure fields, so every battle uses the generator's defaults.
			UseTechStructures = true;
			TechStructures = 4;
			Symmetry = SYMMETRY_NONE;
		}
	}
}


/// <summary>
/// Forces every map generation setting within its legal range.
/// This routine is called whenever the settings may have been tampered with -- after the
/// dialog is read, after a randomize, and after a load -- so that the generator itself never
/// has to defend against a nonsensical value. A tournament territory gets to narrow the
/// limits further, and the mutated biome is only allowed when the Firestorm addon is here.
/// </summary>
void MapSeedClass::Fixup_Settings(void)
{
	if (Session.IsWDT) {
		WDTTerritory *wdt = WDT_Get_Territory(Session.WDTTerritory);
		if (wdt != NULL) {
			Clamp_Setting(Cliffs, wdt->CliffsMin, wdt->CliffsMax, true);
			Clamp_Setting(Accessibility, wdt->AccessibilityMin, wdt->AccessibilityMax, true);
			Clamp_Setting(Hills, wdt->HillsMin, wdt->HillsMax, true);
			Clamp_Setting(WaterAmount, wdt->WaterMin, wdt->WaterMax, true);
			Clamp_Setting(Tiberium, wdt->TiberiumAmountMin, wdt->TiberiumAmountMax, true);
			Clamp_Setting(TiberiumLayout, wdt->TiberiumFieldsMin, wdt->TiberiumFieldsMax, true);
			Clamp_Setting(Vegetation, wdt->VegetationMin, wdt->VegetationMax, true);
			Clamp_Setting(Cities, wdt->CitiesMin, wdt->CitiesMax, true);
		}
	}

	if (Biome >= BIOME_COUNT) {
		Biome = BIOME_COUNT - 1;
	} else if (Biome < BIOME_FIRST) {
		Biome = BIOME_FIRST;
	}

	if (!Biome_Is_Offered(Biome)) {
		Biome = BIOME_TEMPERATE;
	}

	if (Time >= TIME_OF_DAY_COUNT) {
		Time = TIME_OF_DAY_COUNT - 1;
	} else if (Time < TIME_OF_DAY_FIRST) {
		Time = TIME_OF_DAY_FIRST;
	}

	if (Hills > 100) {
		Hills = 100;
	} else if (Hills < 0) {
		Hills = 0;
	}

	if (WaterAmount > 100) {
		WaterAmount = 100;
	} else if (WaterAmount < 0) {
		WaterAmount = 0;
	}

	int const player_limit = Player_Limit();
	if (NumPlayers > player_limit) {
		NumPlayers = player_limit;
	} else if (NumPlayers < 2) {
		NumPlayers = 2;
	}

	if (Tiberium > 100) {
		Tiberium = 100;
	} else if (Tiberium < 1) {
		Tiberium = 1;
	}

	if (TiberiumLayout > 100) {
		TiberiumLayout = 100;
	} else if (TiberiumLayout < 0) {
		TiberiumLayout = 0;
	}

	if (Vegetation > 100) {
		Vegetation = 100;
	} else if (Vegetation < 0) {
		Vegetation = 0;
	}

	if (Cities > 100) {
		Cities = 100;
	} else if (Cities < 0) {
		Cities = 0;
	}

	int const size_steps = Session.IsWDT ? RMGSize::CLASSIC_STEPS : MAPSIZE_OFFERED;
	Width = RMGSize::Clamp_Step(Width, size_steps);
	Height = RMGSize::Clamp_Step(Height, size_steps);

	if (Accessibility > 100) {
		Accessibility = 100;
	} else if (Accessibility < 0) {
		Accessibility = 0;
	}

	if (Cliffs > 100) {
		Cliffs = 100;
	} else if (Cliffs < 0) {
		Cliffs = 0;
	}

	if (Seed > 65535) {
		Seed = 65535;
	} else if (Seed < 0) {
		Seed = 0;
	}

	if (VeinholeMonsters < 0) {
		VeinholeMonsters = 0;
	} else if (VeinholeMonsters > 5) {
		VeinholeMonsters = 5;
	}

	if (TiberiumWildlife < 0) {
		TiberiumWildlife = 0;
	} else if (TiberiumWildlife > 100) {
		TiberiumWildlife = 100;
	}

	if (TechStructures < 1) {
		TechStructures = 1;
	} else if (TechStructures > 8) {
		TechStructures = 8;
	}

	if (Session.IsWDT) {
		Symmetry = SYMMETRY_NONE;
	} else {
		Symmetry = (int)RMGSymmetry::Clamp_Mode(Symmetry);
	}
}


/// <summary>
/// Forces a setting back within its legal range.
/// This routine is used to hold a single map generation setting to the limits imposed upon
/// it. A setting that is already legal is left exactly as it is.
/// </summary>
/// <param name="setting">The setting to police. It is only written when found out of range.</param>
/// <param name="min">The lowest legal value.</param>
/// <param name="max">The highest legal value.</param>
/// <param name="use_midpoint">Should an illegal value land in the middle of the range rather
/// than on the boundary it broke?</param>
void MapSeedClass::Clamp_Setting(int & setting, int min, int max, bool use_midpoint) const
{
	int value = setting;

	if (value > max) {
		if (use_midpoint) {
			value = (max + min) >> 1;
		} else {
			value = max;
		}
		setting = value;
	} else if (value < min) {
		if (use_midpoint) {
			value = (max + min) >> 1;
		} else {
			value = min;
		}
		setting = value;
	}
}


/// <summary>
/// Saves the current map generator settings.
/// Name a file to write it directly. Pass NULL instead and the standard save dialog asks the
/// player where to put it and what to call it.
/// </summary>
/// <param name="name">Name of the settings file, or NULL to ask the player.</param>
/// <returns>bool; Were the settings saved?</returns>
bool MapSeedClass::Save(const char * name)
{
	if (name) {
		return(Save_File(name, MapDescription));
	}

	MapDescription[0] = 0;
	if (BASECLASS::Save(MapDescription)) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Is this the generator's own map rather than settings a player saved? The map travels to
/// the other machines with the match, so it is kept where the game's own files are.
/// </summary>
bool Is_Shared_Map_File(char const * file_name)
{
	return(stricmp(file_name, RANDOM_MAP_FILE_NAME) == 0);
}


/// <summary>
/// Writes the map generator settings to a file.
/// This routine records everything the random map dialog offers, so that loading the file
/// back and generating again lays down the very same terrain.
/// </summary>
/// <param name="file_name">Name of the settings file to write.</param>
/// <param name="descr">Description to keep with the settings. This is the text the load
/// dialog lists the map under.</param>
/// <returns>bool; Were the settings written?</returns>
static void Ensure_Parent_Directories(std::string const & filepath)
{
	for (size_t pos = 0; (pos = filepath.find_first_of("\\/", pos)) != std::string::npos; pos++) {
		if (pos > 0 && filepath[pos - 1] != ':') {
			CreateDirectoryA(filepath.substr(0, pos).c_str(), NULL);
		}
	}
}


bool MapSeedClass::Save_File(const char * file_name, const char * descr)
{
	if (file_name != NULL) {
		DebugString("Saving random map: %s - %s\n", file_name, descr);
		std::string const owned_name = Saved_Game_Name(file_name);
		bool const is_shared = Is_Shared_Map_File(file_name);
		Ensure_Parent_Directories(is_shared ? std::string(file_name) : owned_name);
		CCFileClass shared(file_name);
		RawFileClass owned(owned_name.c_str());
		FileClass & file = is_shared ? (FileClass &)shared : (FileClass &)owned;
		INIClass ini;
		ini.Put_String("RandomMap", "Description", descr);
		ini.Put_Int("RandomMap", "Width", Width, 0);
		ini.Put_Int("RandomMap", "Height", Height, 0);
		ini.Put_Int("RandomMap", "NumPlayers", NumPlayers, 0);
		ini.Put_Int("RandomMap", "Seed", Seed, 0);
		ini.Put_Int("RandomMap", "Biome", Biome, BIOME_FIRST);
		ini.Put_Int("RandomMap", "Time", Time, TIME_OF_DAY_FIRST);
		ini.Put_Int("RandomMap", "RegionSize", Cliffs, 0);
		ini.Put_Int("RandomMap", "Ruggedness", Hills, 0);
		ini.Put_Int("RandomMap", "Accessibility", Accessibility, 0);
		ini.Put_Int("RandomMap", "WaterAmount", WaterAmount, 0);
		ini.Put_Int("RandomMap", "Tiberium", Tiberium, 0);
		ini.Put_Int("RandomMap", "TiberiumLayout", TiberiumLayout, 0);
		ini.Put_Int("RandomMap", "Vegetation", Vegetation, 0);
		ini.Put_Int("RandomMap", "UrbanPresence", Cities, 0);
		ini.Put_Int("RandomMap", "VeinholeMonsters", VeinholeMonsters, 0);
		ini.Put_Int("RandomMap", "TiberiumWildlife", TiberiumWildlife, 0);
		ini.Put_Int("RandomMap", "TechStructures", TechStructures, 0);
		ini.Put_Int("RandomMap", "Symmetry", Symmetry, 0);
		ini.Put_Bool("RandomMap", "UseTechStructures", UseTechStructures);
		ini.Put_Bool("RandomMap", "UseIonStorms", UseIonStorms);
		ini.Put_Bool("RandomMap", "UseBlueTiberium", UseBlueTiberium);
		ini.Put_Bool("RandomMap", "UseTransitions", UseTransitions);
		ini.Put_String("Basic", "TiberiumDeathToVisceroid", TiberiumWildlife > 0 ? "yes" : "no");
		int const retry = PreviewTerrain.For(*this);
		if (is_shared && retry >= 0) {
			ini.Put_Int("MapSeed", "Retry", retry, 0);
			ini.Put_Int("MapSeed", "RetryClean", PreviewTerrain.Clean ? 1 : 0, 0);
			ini.Put_String("MapSeed", "RetryContext", PreviewTerrain.Context().c_str());
		}
		return(ini.Save(file) > 0);
	}
	return(false);
}


/// <summary>
/// Loads a saved set of map generator settings.
/// Name a file to read it directly. Pass NULL instead and the standard load dialog asks the
/// player which of the saved maps to bring back.
/// </summary>
/// <param name="name">Name of the settings file, or NULL to ask the player.</param>
/// <returns>bool; Were the settings loaded?</returns>
bool MapSeedClass::Load(const char * name)
{
	if (name) {
		return(Load_File(name));
	}

	if (BASECLASS::Load()) {
		return(true);
	}
	return(false);
}


/// <summary>
/// Reads the map generator settings from a file.
/// This routine restores a set of options saved earlier, so that a map the player liked can
/// be generated all over again. Any setting the file leaves out keeps the value it has.
/// </summary>
/// <param name="file_name">Name of the settings file to read.</param>
/// <returns>bool; Were the settings read?</returns>
bool MapSeedClass::Load_File(const char * file_name)
{
	if (file_name != NULL) {
		DebugString("Loading random map: %s\n", file_name);
		std::string const owned_name = Saved_Game_Name(file_name);
		CCFileClass shared(file_name);
		RawFileClass owned(owned_name.c_str());
		FileClass & file = Is_Shared_Map_File(file_name) ? (FileClass &)shared : (FileClass &)owned;
		INIClass ini;

		// A file that was only just written has been seen unreadable for a moment, so a failed
		// read is tried again a few times before it is given up on. Each failure is logged.
		bool loaded = ini.Load(file);
		for (int attempt = 1; !loaded && attempt <= 3; attempt++) {
			DebugString("Load random map: read of %s failed, retry %d\n", file_name, attempt);
			Sleep(60);
			file.Close();
			loaded = ini.Load(file);
		}

		if (loaded) {
			memset(MapDescription, 0, sizeof(MapDescription));
			ini.Get_String("RandomMap", "Description", Fetch_String(TXT_RANDOM_MAP_DESCRIPTION), MapDescription, sizeof(MapDescription));
			Width = ini.Get_Int("RandomMap", "Width", Width);
			Height = ini.Get_Int("RandomMap", "Height", Height);
			NumPlayers = ini.Get_Int("RandomMap", "NumPlayers", NumPlayers);
			Seed = ini.Get_Int("RandomMap", "Seed", Seed);
			Biome = ini.Get_Int("RandomMap", "Biome", Biome);
			Time = ini.Get_Int("RandomMap", "Time", Time);
			Cliffs = ini.Get_Int("RandomMap", "RegionSize", Cliffs);
			Hills = ini.Get_Int("RandomMap", "Ruggedness", Hills);
			Accessibility = ini.Get_Int("RandomMap", "Accessibility", Accessibility);
			WaterAmount = ini.Get_Int("RandomMap", "WaterAmount", WaterAmount);
			Tiberium = ini.Get_Int("RandomMap", "Tiberium", Tiberium);
			TiberiumLayout = ini.Get_Int("RandomMap", "TiberiumLayout", TiberiumLayout);
			Vegetation = ini.Get_Int("RandomMap", "Vegetation", Vegetation);
			Cities = ini.Get_Int("RandomMap", "UrbanPresence", Cities);
			VeinholeMonsters = ini.Get_Int("RandomMap", "VeinholeMonsters", VeinholeMonsters);
			TiberiumWildlife = ini.Get_Int("RandomMap", "TiberiumWildlife", TiberiumWildlife);
			// Maps saved before the option existed had tech structures, so a file that leaves
			// them out means on, whatever the settings were set to before it was read.
			TechStructures = ini.Get_Int("RandomMap", "TechStructures", 4);
			Symmetry = ini.Get_Int("RandomMap", "Symmetry", SYMMETRY_NONE);
			UseTechStructures = ini.Get_Bool("RandomMap", "UseTechStructures", true);
			UseIonStorms = ini.Get_Bool("RandomMap", "UseIonStorms", UseIonStorms);
			UseBlueTiberium = ini.Get_Bool("RandomMap", "UseBlueTiberium", UseBlueTiberium);
			UseTransitions = ini.Get_Bool("RandomMap", "UseTransitions", UseTransitions);

			// A file is not trusted to be in range: a guest reads the host's file at game start.
			int const seed = Seed;
			Fixup_Settings();
			if (seed == -1) {
				Seed = -1;
			}
			if (this == &RandomMapGen.SeedData) {
				char context[18] = {};
				ini.Get_String("MapSeed", "RetryContext", "", context, sizeof(context));
				LoadedTerrain = Read_Terrain(*this, ini.Get_Int("MapSeed", "Retry", -1), ini.Get_Int("MapSeed", "RetryClean", -1), context);
			}
			return(true);
		}

		// Say why the file could not be read, so an intermittent failure can be traced.
		std::string path = Saved_Game_Name(file_name);
		DWORD attributes = GetFileAttributes(path.c_str());
		HANDLE probe = CreateFile(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
		DWORD error = probe == INVALID_HANDLE_VALUE ? GetLastError() : 0;
		DWORD size = probe != INVALID_HANDLE_VALUE ? GetFileSize(probe, NULL) : 0;
		if (probe != INVALID_HANDLE_VALUE) CloseHandle(probe);
		DebugString("Load random map failed: %s (shared %d, attributes %08X, open error %lu, size %lu, handle open %d)\n",
			path.c_str(), Is_Shared_Map_File(file_name) ? 1 : 0, attributes, error, size, file.Is_Open() ? 1 : 0);
	}
	return(false);
}


/// <summary>
/// Discards a saved set of map generator settings.
/// The standard delete dialog asks the player which of the saved maps to throw away.
/// </summary>
/// <returns>bool; Were the settings deleted?</returns>
bool MapSeedClass::Delete(void)
{
	return(BASECLASS::Delete());
}


/// <summary>
/// Removes a saved settings file from the disk.
/// This routine is what the delete dialog calls once the player has settled on which of the
/// saved maps is to go.
/// </summary>
/// <param name="file_name">Name of the settings file to remove.</param>
/// <returns>bool; Was the file removed?</returns>
bool MapSeedClass::Delete_File(const char * file_name)
{
	return(BASECLASS::Delete_File(file_name));
}


/// <summary>
/// Fills in a list entry for a saved random map.
/// This routine is called once per candidate file as the load and save dialogs build their
/// lists. The description stored inside the map becomes the text the player picks from; a
/// map that carries no description is listed as unusable. The generator's own scratch file
/// is passed over.
/// </summary>
/// <param name="entry">The list entry to fill in.</param>
/// <param name="ff">The file the directory search turned up.</param>
/// <returns>bool; Was the entry filled in from a readable random map file?</returns>
bool MapSeedClass::Read_File(FileEntryClass * entry, WIN32_FIND_DATAA * ff)
{
	char buffer[128];

	if (entry != NULL && ff != NULL) {
		if (stricmp(ff->cFileName, RANDOM_MAP_FILE_NAME)) {
			std::string const owned_name = Saved_Game_Name(ff->cFileName);
			RawFileClass file(owned_name.c_str());
			INIClass ini;
			if (ini.Load(file)) {
				if (ini.Get_String("RandomMap", "Description", 0, buffer, sizeof(buffer)) > 0 )
				{
					strncpy(entry->Descr, buffer, sizeof(buffer));
					entry->Valid = true;
				} else {
					entry->Descr[0] = 0;
					entry->Valid = false;
				}
				entry->Scenario = 0;
				entry->House = HOUSE_FIRST;
				strncpy(entry->Filename, ff->cFileName, sizeof(entry->Filename));
				if (!strlen(entry->Filename)) {
					strncpy(entry->Filename, ff->cAlternateFileName, sizeof(entry->Filename));
				}
				entry->DateTime.dwHighDateTime = ff->ftLastWriteTime.dwHighDateTime;
				entry->DateTime.dwLowDateTime = ff->ftLastWriteTime.dwLowDateTime;
				return(true);
			}
		}
	}
	return(false);
}


/// <summary>
/// Fetches a random fraction from the map generator.
/// This routine is the uniform source that every other random pick in the generator is
/// built upon. It draws from the generator's own stream rather than the game's, so the
/// terrain a given map seed produces never varies.
/// </summary>
/// <returns>Returns with a fraction from zero up to, but never reaching, one.</returns>
double Random_Fraction(void)
{
	return RMG_RANDOM_DOUBLE(1);
}


/// <summary>
/// Fetches a random number within the specified range.
/// This is the workhorse random pick of the map generator. Use this routine wherever a
/// count, an index, or an offset must be chosen at random. Both bounds are legal picks.
/// </summary>
/// <param name="minval">The lowest number that may be picked.</param>
/// <param name="maxval">The highest number that may be picked.</param>
/// <returns>Returns with the number picked, somewhere from minval to maxval inclusive.</returns>
unsigned int Pick_Random_UInt(unsigned int minval, unsigned int maxval)
{
	unsigned int value = 0;
	while (true) {
		value = ((Random_Fraction() * (maxval - minval + 1)) + (double)minval);
		if (value <= maxval) {
			break;
		}
	}
	return(value);
}


/// <summary>
/// Constructs a normal distribution sampler.
/// This routine builds a bell curve source on top of whatever uniform random generator the
/// caller supplies. The map generator uses it wherever a value should cluster about a mean
/// rather than land anywhere in a range with equal chance.
/// </summary>
/// <param name="function">The uniform random source to draw upon. It must return a fraction
/// from zero up to one.</param>
NormalDistribution::NormalDistribution(double (*function)(void))
{
	HasSpare = false;
	Spare = 0;
	Rand = function;
}


/// <summary>
/// Draws a value from the standard normal distribution.
/// Values come out of the polar method two at a time, so every other call is served from the one
/// held over from the call before it and consumes nothing from the random source.
/// </summary>
/// <returns>Returns with a sample of mean zero and unit standard deviation.</returns>
double NormalDistribution::operator ()(void)
{
	if (HasSpare) {
		HasSpare = false;
		/*
		 * The parentheses are deliberately left off here; adding them swaps the
		 * order of the generated instructions.
		 */
		return Spare;
	}

	double u = 0.0;
	double v = 0.0;
	double s = 0.0;

	do {
		u = 2.0 * Rand() - 1.0;
		v = 2.0 * Rand() - 1.0;
		s = v * v + u * u;
	} while (s >= 1.0 || s == 0.0);

	double l = log(s);
	s = std::sqrt((-l - l) / s);
	Spare = s * v;
	HasSpare = true;
	return(s * u);
}


/// <summary>
/// Draws a normally distributed value.
/// The map generator reaches for this routine wherever it wants a quantity that clusters about a
/// preferred value rather than being spread evenly across a range.
/// </summary>
/// <param name="mean">The center of the distribution.</param>
/// <param name="standard_dev">The spread of the distribution.</param>
/// <returns>Returns with the sample drawn.</returns>
double Sample_Normal(double mean, double standard_dev)
{
	return(standard_dev * RMGGaussian() + mean);
}


/// <summary>
/// Draws a normally distributed value that keeps within bounds.
/// Samples that stray outside the bounds are thrown away and drawn again. A distribution that
/// sits outside the bounds altogether is recentered on them first, so that the draw does have
/// something to land on.
/// </summary>
/// <param name="mean">The center of the distribution to draw from.</param>
/// <param name="scale">The spread of the distribution to draw from.</param>
/// <param name="lower_bound">The lowest value that may be returned.</param>
/// <param name="upper_bound">The highest value that may be returned.</param>
/// <returns>Returns with the sample drawn, which always lies within the bounds.</returns>
double Sample_Truncated_Normal(double mean, double scale, double lower_bound, double upper_bound)
{
	double value;

	if (mean - scale > upper_bound || mean + scale < lower_bound) {
		scale = (upper_bound - lower_bound) * 0.5;
		mean = scale + lower_bound;
	}
	do {
		do {
			//value = scale * RMGGaussian() + mean;
			value = Sample_Normal(mean, scale);
		}
		while (value < lower_bound);
	}
	while (value > upper_bound);
	return(value);
}


// Takes the waypoint mark off the start cells of a rejected attempt, so a retry does not keep them.
static void Clear_Start_Waypoint_Flags(int num_players)
{
	for (int i = 0; i < num_players; i++) {
		if (Scen->Is_Valid_Waypoint(i)) {
			Scen->Get_Waypoint_CellClass(i)->IsWaypoint = false;
		}
	}
	if (Scen->Is_Valid_Waypoint(Scen->Home)) {
		Scen->Get_Waypoint_CellClass(Scen->Home)->IsWaypoint = true;
	}
}


/// <summary>
/// Generates a complete random map.
/// This is the top level of the random map generator. Working from the seed data the player
/// settled on, it lays down the water, carves the terrain into regions, finds somewhere for each
/// player to start, and then dresses the result with veinholes, tiberium, towns, hills and
/// vegetation, reporting its progress as it goes.
/// </summary>
/// <param name="full_init">Should the scenario be rebuilt from scratch and the preview redrawn
/// between phases?</param>
/// <param name="dialog">The map generator dialog to repaint as the preview is refreshed.</param>
/// <returns>bool; Was a start found for every player? If not, the map is left undressed and
/// StartsPlaced says how many starts the best attempt managed.</returns>
bool MapGeneratorClass::Generate_Random_Map(bool full_init, HWND dialog)
{
	// The preview process makes the tour's battlefields itself, and must not close its own handles here.
	if (!ModeMaps::Is_Worker()) ModeMaps::Stop_Worker();
	ScenarioRetry = false;
	RMGProgressBase = 0;
	RMGProgressSpan = 85;
	RMG_Begin_Progress();
	RMGProgressDialogOpen = false;
	if (!Scen->IsReadingScenario && !RMGQuietProgress) {
		Progress.Initialize(100, 1, true);
		Progress.Set_Graphic_Data("PROGBAR2.SHP");
		Progress.Display_Progress();
		RMGProgressDialogOpen = true;
	}
	struct ProgressDialogGuard {
		ProgressScreenClass & Screen;
		~ProgressDialogGuard(void) {
			if (RMGProgressDialogOpen) {
				Screen.End_Dialog();
				RMGProgressDialogOpen = false;
			}
			RMGProgressBase = 0;
			RMGProgressSpan = 100;
		}
	} progress_guard{Progress};

	TerrainChoice const loaded = std::exchange(LoadedTerrain, TerrainChoice{});
	int const saved = !full_init && Scen->IsReadingScenario ? loaded.For(SeedData) : -1;
	if (saved >= 0) {
		RMGProgressBase = 0;
		RMGProgressSpan = 85;
		RMGStarts::Verdict verdict;
		auto valid = [&]() {
			return loaded.Clean ? Is_Clean_Terrain(verdict, saved, LocalWidth * LocalHeight) : verdict.HasStarts;
		};
		if (Build_Random_Map(false, dialog, saved, valid, verdict)) return true;
	}
	auto accept = [&](int retry, bool clean) {
		if (!Scen->IsReadingScenario) PreviewTerrain = {Settings_Of(SeedData), retry, clean};
		return true;
	};
	/*
	 * A terrain on which the starts do not all fit, a start or much of the ground is cut off, or a hole
	 * anyone would see stays open is laid out again from a seed derived from the map's seed by fixed
	 * arithmetic (RMGStarts::Terrain_Seed), so every machine builds the same map from the same settings.
	 * The first build uses the map's seed itself. RMGStarts::Verdict holds the rule.
	 */
	// Partition 0..85% monotonically across retry attempts; post-acceptance slopes/sidewalks finish 88..100% once.
	static int const ATTEMPT_BOUNDS[RMGStarts::TERRAIN_RETRIES + 2] = { 0, 58, 67, 73, 78, 82 };
	int placed = 0;
	int tried = 0;
	RMGStarts::Verdict verdicts[RMGStarts::TERRAIN_RETRIES + 1];
	RMGStarts::Verdict best;
	for (int retry = 0; retry <= RMGStarts::TERRAIN_RETRIES; retry++) {
		if (retry > 0) {
			DebugString("RMG: Laying out fresh terrain (retry %d of %d)\n", retry, RMGStarts::TERRAIN_RETRIES);
		}
		RMGProgressBase = ATTEMPT_BOUNDS[retry];
		RMGProgressSpan = ATTEMPT_BOUNDS[retry + 1] - ATTEMPT_BOUNDS[retry];
		RMGStarts::Verdict & verdict = verdicts[retry];
		if (Build_Random_Map(full_init, dialog, retry, [&](void) { return(RMGStarts::Is_Taken(verdict, best, retry, LocalWidth * LocalHeight)); }, verdict)) {
			if (retry > 0) {
				DebugString("RMG: Built on terrain retry %d\n", retry);
			}
			return accept(retry, Is_Clean_Terrain(verdict, retry, LocalWidth * LocalHeight));
		}
		tried++;
		placed = std::max(placed, StartsPlaced);
		if (RMGStarts::Is_Better(verdict, best)) {
			best = verdict;
		}
		if (RMGStarts::Is_Last(best, retry, LocalWidth * LocalHeight)) {
			break;
		}
	}

	for (int retry = RMGStarts::Best_Of(verdicts, tried); retry >= 0; retry = RMGStarts::Best_Of(verdicts, tried)) {
		best = verdicts[retry];
		DebugString("RMG: No terrain is without a fault; the one of retry %d is built as it is (%d starts cut off, %d.%02d%% of the land lost, %d px bare)\n",
			retry, best.StartsOff, best.LandLost / 100, best.LandLost % 100, best.BarePixels);
		RMGProgressBase = 82;
		RMGProgressSpan = 3;
		RMGStarts::Verdict verdict;
		if (Build_Random_Map(full_init, dialog, retry, [&](void) { return(RMGStarts::Is_Kept(verdict, verdicts, tried, retry)); }, verdict)) {
			return accept(retry, false);
		}
		placed = std::max(placed, StartsPlaced);
		verdicts[retry] = verdict;
	}
	StartsPlaced = placed;
	return(false);
}


/*
 * The seed the terrain of the build under way was laid out from (RMGStarts::Terrain_Seed). The
 * generators of their own (ice tile sets, vein frames) are seeded from it too.
 */
static unsigned RMGTerrainSeed = 0;


unsigned RMG_Terrain_Seed(void)
{
	return(RMGTerrainSeed);
}


static bool Is_Water_On_Map(void)
{
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (cptr->Is_Tile_With_Water() && !MapRegionClass::Get_Cell_Data(cptr->CellID).IsDryRiver && !RMG_Is_Beyond_Edge(cptr->CellID)) {
			return(true);
		}
	}
	return(false);
}


// Gives the map back its bare ground, as Init_Map leaves it, so that its waters can be laid out again.
static void Wipe_Waters(void)
{
	RandomMapGen.CellHeight = 4;
	RandomMapGen.SeededWaterAmount = 0;
	RandomMapGen.WorkingRegionID = 0;

	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cptr->CellID);
		data.RegionID = 0;
		data.CanExpand = false;
		data.WaterBody = WATER_BODY_NONE;
		data.IsDryRiver = false;
		cptr->ITType = ISOTILE_CLEAR;
		cptr->SubTile = 0;
		cptr->Height = RandomMapGen.CellHeight;
	}
}


// Finds how much of the ground, and which of the starts already placed, are out of reach of the main land. A building
// counts as closed ground here: the zones leave it out, but nothing removes a bridge repair hut that fills a passage.
static void Judge_Land(bool check_starts, RMGStarts::Verdict & verdict)
{
	bool const wash = check_starts && RandomMapGen.SeedData.Biome == BIOME_BADLANDS && RandomMapGen.SeedData.WaterAmount < 65;
	if (!RandomMapGen.SeedData.Is_Mended() && !wash) return;
	std::vector<CellZoneStruct *> built;
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		CellZoneStruct & zone = Map.CellZones[Map.Get_Cell_Zone_Index(cptr->CellID)];
		// Leave the elevated zone connections intact while closing only the underlying bed.
		if (zone.Passability == PASSABLE_LAND && (cptr->Cell_Building() != NULL || (wash && !cptr->Is_Overlay_Low_Bridge() && BadlandsFlood::Wet_Twin(*cptr) >= 0))) {
			zone.Passability = PASSABLE_NO;
			built.push_back(&zone);
		}
	}
	Map.Zone_Reset();
	OpenGround const ground = Survey_Open_Ground();
	verdict.StartsOff = 0;
	if (check_starts) {
		for (int i = 0; i < RandomMapGen.SeedData.Start_Count(); i++) {
			if ((wash && !ground.MainCells) || Map.Get_Cell_Zone(Scen->Get_Waypoint_Cell(i), MZONE_NORMAL, false) != ground.MainZone) {
				DebugString("RMG: Start %d does not lie on the main land\n", i + 1);
				verdict.StartsOff++;
			}
		}
	}
	verdict.LandLost = RMGStarts::Land_Lost(ground.Cells, ground.MainCells);
	DebugString("RMG: %d of %d ground cells cannot be driven to%s\n", ground.Cells - ground.MainCells, ground.Cells, verdict.LandLost > 0 ? "; that is too much" : "");

	if (!built.empty()) {
		for (CellZoneStruct * zone : built) {
			zone->Passability = PASSABLE_LAND;
		}
		Map.Zone_Reset();
	}
}


static void Recalc_Every_Cell(void)
{
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		cptr->Recalc_Attributes();
	}
}


/*
 * Builds the map on the terrain of one retry. The verdict tells the faults found so far; the map is given up as soon as
 * is_taken, asked after each look, does not take it with them.
 */
bool MapGeneratorClass::Build_Random_Map(bool full_init, HWND dialog, int retry, std::function<bool(void)> const & is_taken, RMGStarts::Verdict & verdict)
{
	auto give_up = [this](void) {
		Cleanup();
		return(false);
	};
	unsigned const terrain_seed = RMGStarts::Terrain_Seed(SeedData.Seed, retry);

	if (RMGCallback != NULL) RMGCallback();

	RMGTerrainSeed = terrain_seed;
	RMGHoleCount = RMGHoleReport();
	RMGBankCells.clear();
	RMG_Clear_Planned_Rails();
	RMG_Forget_Towns();
	RMG_Clear_Tokyo_City_State();
	RMGRandom = Random2Class(terrain_seed);
	RMGGaussian = NormalDistribution(Random_Fraction);

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Init random map\n");

	BadlandsFlood::Reset();
	Init_Map(full_init);

	if (RMGCallback != NULL) RMGCallback();

	ScenarioInit++;

	if (full_init && dialog != NULL) {
		RandomMapGen.MapPreview->Create_Preview(MapPreviewClass::PREVIEW_SCALE, false);
		SendMessage(dialog, WM_PAINT, 0, 0);
	}

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Seeding water\n");

	RMG_Prepare_Mountains(terrain_seed);
	Waters = RMGCoast::WaterPlan();
	bool const badlands = SeedData.Biome == BIOME_BADLANDS;
	if (SeedData.WaterAmount != 0) {
		if (badlands) {
			// An inland basin. At high water the wash gives way to a perennial river.
			Waters.HasRiver = true;
			Waters.IsDry = SeedData.WaterAmount < 65 && RMG_Has_Dry_River_Tiles();
		} else if (Has_Coasts()) {
			Waters = RMGCoast::Plan_Water(SeedData.WaterAmount, Is_Symmetry_Active(), RMG_Has_Dry_River_Tiles(), Pick_Random_UInt);
		}
		Seed_Water();

		// The Pacific Northwest is a wet land: water that found no room, or whose shores did not close, is tried again.
		for (int attempt = 0; attempt < 12 && Has_Coasts() && !Is_Water_On_Map(); attempt++) {
			if (attempt == 6) {
				Waters.IsDry = false;
				Waters.RiverEdge = Waters.SeaEdge;
			}
			Wipe_Waters();
			Seed_Water();
		}
		if (SeedData.Is_Mended()) {
			RMG_Mend_Shores();
		}
	}

	Update_Progress(55);

	if (RMGCallback != NULL) RMGCallback();

	if (full_init && dialog != NULL) {
		RandomMapGen.MapPreview->Create_Preview(MapPreviewClass::PREVIEW_SCALE, false);
		SendMessage(dialog, WM_PAINT, 0, 0);
	}

	if (RMGCallback != NULL) RMGCallback();

	if (SeedData.Biome == BIOME_TUNDRA) {
		DebugString("RMG: Smooting ice\n");
		Smooth_Ice();
	}

	Update_Progress(60);

	if (RMGCallback != NULL) RMGCallback();

	if (full_init && dialog != NULL) {
		RandomMapGen.MapPreview->Create_Preview(MapPreviewClass::PREVIEW_SCALE, false);
		SendMessage(dialog, WM_PAINT, 0, 0);
	}

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Init regions\n");

	Init_Regions();
	RMG_Plan_Edge_Mountains();

	Update_Progress(65);

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Making regions\n");

	if (SeedData.Biome != BIOME_TUNDRA) {
		MapRegionClass::Make_Ice_Regions();
	}
	MapRegionClass::Make_Regions();
	Map.Build_All_Cliffs(0, -1);
	RMG_Turn_Dry_Rivers();
	RMG_Guard_Edge();

	Update_Progress(70);

	if (RMGCallback != NULL) RMGCallback();

	if (full_init && dialog != NULL) {
		RandomMapGen.MapPreview->Create_Preview(MapPreviewClass::PREVIEW_SCALE, false);
		SendMessage(dialog, WM_PAINT, 0, 0);
	}

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Recalculating cell attributes\n");
	Map.Reset_Iterator();
	CellClass *cptr = Map.Iterate();
	while (cptr != NULL) {
		cptr->Recalc_Attributes();
		cptr = Map.Iterate();
	}

	if (RMGCallback != NULL) RMGCallback();

	Update_Progress(75);

	DebugString("RMG: Creating starting points\n");

	bool ok = false;
	int sp_attempts = 0;
	StartsPlaced = 0;

	// Land cut off shows before the starts are placed. A terrain refused for it here is thought to have its starts joined.
	verdict = RMGStarts::Verdict();
	verdict.HasStarts = true;
	Judge_Land(false, verdict);
	bool const is_tried = is_taken();
	if (is_tried) {
		verdict.HasStarts = false;
	}
	while (is_tried && !ok && sp_attempts < 20) {
		int placed = 0;
		ok = Generate_Starting_Points(placed, sp_attempts);
		if (ok) {
			ok = Init_Start_Points(placed);
			if (!ok) {
				Clear_Start_Waypoint_Flags(SeedData.Start_Count());
			}
		}
		StartsPlaced = std::max(StartsPlaced, placed);
		sp_attempts++;
	}

	if (!ok) {
		if (is_tried) {
			DebugString("RMG: Could not place the starts: at best %d of %d after %d attempts\n", StartsPlaced, SeedData.Start_Count(), sp_attempts);
		}
		if (TiberiumLayoutCells != NULL) {
			delete TiberiumLayoutCells;
			TiberiumLayoutCells = NULL;
		}
		ScenarioInit--;
		return(give_up());
	}
	StartsPlaced = SeedData.Start_Count();
	verdict.HasStarts = true;
	Placed.Tech = 0;
	Placed.Veinholes = 0;

	std::vector<Cell> fields;
	for (int i = 0; TiberiumLayoutCells != NULL && i < TiberiumLayoutCells->Count(); i++) {
		fields.push_back((*TiberiumLayoutCells)[i]);
	}
	RMG_Raise_Edge_Mountains(fields);
	RMG_Raise_Mountains(fields);

	DebugString("RMG: Adding veinholes\n");
	if (IsometricTileTypeClass::IsGenerateVeinholesInRMG) {
		Generate_Veinholes();
	}

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Creating tiberium\n");
	Create_Tiberium();
	if (SeedData.Is_Mended()) {
		Raise_Poor_Starts();
	}

	if (RMGCallback != NULL) RMGCallback();

	if (TiberiumLayoutCells != NULL) {
		delete TiberiumLayoutCells;
		TiberiumLayoutCells = NULL;
	}

	DebugString("RMG: Recalculating cell attributes\n");
	Map.Reset_Iterator();
	cptr = Map.Iterate();
	while (cptr != NULL) {
		cptr->Recalc_Attributes();
		cptr = Map.Iterate();
	}

	if (badlands && SeedData.Cliffs > 0) {
		RMG_Raise_Badlands(terrain_seed);
	}

	Update_Progress(80);

	if (RMGCallback != NULL) RMGCallback();

	if (full_init && dialog != NULL) {
		RandomMapGen.MapPreview->Create_Preview(MapPreviewClass::PREVIEW_SCALE, false);
		SendMessage(dialog, WM_PAINT, 0, 0);
	}

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Generating urban areas\n");

	RMG_Prepare_Farms(terrain_seed);
	RMG_Prepare_Airports();
	RMG_Plan_Rail_Corridor(terrain_seed);
	if (SeedData.Biome != BIOME_TOKYO) {
		RMG_Hold_Rail_Ground(true);		// The city plans round the railway by itself.
	}
	if (SeedData.Biome == BIOME_TOKYO) {
		RMG_Generate_Tokyo_City(terrain_seed);
		// Re-enable rail ground protection before tech structures and half-cliffs,
		// skipping crossing road cells so Tokyo roadways stay untouched by HeldGround.
		std::vector<Cell> crossing_roads;
		Map.Reset_Iterator();
		for (CellClass const * rc = Map.Iterate(); rc != NULL; rc = Map.Iterate()) {
			Cell const cell = rc->CellID;
			if (RMG_Is_By_Planned_Rail(cell) && rc->Land_Type() == LAND_ROAD
				&& !rc->Is_Tile_Pavement() && !rc->Is_Tile_Misc_Pavement()
				&& !MapRegionClass::Get_Cell_Data(cell).Inviolate) {
				MapRegionClass::CellData::Set_Inviolate(cell);
				crossing_roads.push_back(cell);
			}
		}
		RMG_Hold_Rail_Ground(true);
		for (Cell const & cell : crossing_roads) {
			MapRegionClass::CellData::Clear_Inviolate(cell);
		}
	} else if (SeedData.Biome == BIOME_TEMPERATE || SeedData.Biome == BIOME_DESERT || SeedData.Biome == BIOME_MUTATED || SeedData.Biome == BIOME_PACIFICNW) {
		ProtectTownSlopes = SeedData.Is_Mended();
		if (ProtectTownSlopes) RMG_Prepare_PNW_Setback();
		RMG_Prepare_Towns(terrain_seed);
		Generate_Urban_Areas();
		ProtectTownSlopes = false;
	} else {
		Generate_Rural_Areas();
	}

	// Tech structures are Definitive buildings; the other rulesets have no such types to place.
	if (SeedData.UseTechStructures && Rulesets::Is_Definitive()) {
		DebugString("RMG: Generating tech structures\n");
		Generate_Tech_Structures();
	}

	RMG_Generate_Half_Cliffs(terrain_seed);

	Update_Progress(85);

	if (RMGCallback != NULL) RMGCallback();

	if (full_init && dialog != NULL) {
		RandomMapGen.MapPreview->Create_Preview(MapPreviewClass::PREVIEW_SCALE, false);
		SendMessage(dialog, WM_PAINT, 0, 0);
	}

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Recalculating cell attributes\n");
	Map.Reset_Iterator();
	cptr = Map.Iterate();
	while (cptr != NULL) {
		cptr->Recalc_Attributes();
		cptr = Map.Iterate();
	}

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Generating elevated bridges\n");
	Generate_Narrow_High_Bridges();

	RMG_Hold_Rail_Ground(false);
	if (badlands) {
		RMG_Lay_Ways(terrain_seed);
	} else {
		RMG_Plan_Beaches();
		RMG_Build_Lonely_Houses();
		bool const modern = Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT;
		RMG_Lay_Ways(terrain_seed);
		if (modern) {
			RMG_Lay_Harbors(terrain_seed);
			RMG_Lay_Airports(terrain_seed);
		}
		RMG_Lay_Road_Creeks(terrain_seed);
		if (Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT) {
			RMG_Lay_Farms();
		}
	}

	// All that can bar a way stands now, so a map that is refused for it is refused before its hills and plants are made.
	if (SeedData.Is_Mended()) {
		Recalc_Every_Cell();
		Judge_Land(true, verdict);
		if (!is_taken()) {
			RMG_Clear_Planned_Rails();
			ScenarioInit--;
			return(give_up());
		}
	}

	// Between two cliffs that stand for good, and never closing a way, so the verdict above holds for the tunnels as well.
	RMG_Lay_Tunnels(terrain_seed);
	if (Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT) {
		RMG_Stitch_Tunnel_Roads(terrain_seed);
		RMG_Stamp_Dirt_Road_Slopes(terrain_seed);
		RMG_Mend_Vehicular_Road_Ends(terrain_seed);
	}
	RMG_Lay_Rails(terrain_seed);

	DebugString("RMG: Creating hills\n");
	RMG_Remember_Levels();
	Generate_Hills();
	if (badlands) RMG_Paint_Badlands(terrain_seed);

	if (SeedData.Is_Mended() && (SeedData.Biome == BIOME_TEMPERATE || SeedData.Biome == BIOME_DESERT || SeedData.Biome == BIOME_MUTATED || SeedData.Biome == BIOME_PACIFICNW)) {
		RMG_Prepare_PNW_Setback();
	}

	Update_Progress(90);

	if (RMGCallback != NULL) RMGCallback();

	if (full_init && dialog != NULL) {
		RandomMapGen.MapPreview->Create_Preview(MapPreviewClass::PREVIEW_SCALE, false);
		SendMessage(dialog, WM_PAINT, 0, 0);
	}

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Creating LATs, rocks etc\n");

	if (badlands) {
		Seed_Vegetation();
		Generate_Vegetation();
		RMG_Lay_Paths(terrain_seed);
	} else if (SeedData.Biome == BIOME_DESERT || SeedData.Biome == BIOME_TEMPERATE || SeedData.Biome == BIOME_MUTATED || SeedData.Biome == BIOME_PACIFICNW || SeedData.Biome == BIOME_TOKYO) {
		Seed_Vegetation();
		RMG_Lay_Beaches();
		RMG_Plant_Dry_Rivers();
		RMG_Place_Swamp_Pools();
		RMG_Finish_Towns();
		Generate_Vegetation();
		if (Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT) {
			RMG_Lay_Logging(terrain_seed);
		}
		RMG_Lay_Creeks(terrain_seed);
		RMG_Dress_Edge(terrain_seed);
		RMG_Place_Roadside(terrain_seed);
		RMG_Lay_Paths(terrain_seed);
		RMG_Plant_Undergrowth(terrain_seed);
		if (Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT) {
			RMG_Finish_Farms();
		}
	} else {
		Seed_Arctic_Vegetation();
		Generate_Arctic_Vegetation();
	}

	if (RMGCallback != NULL) RMGCallback();

	Update_Progress(95);

	if (RMGCallback != NULL) RMGCallback();

	if (full_init && dialog != NULL) {
		RandomMapGen.MapPreview->Create_Preview(MapPreviewClass::PREVIEW_SCALE, false);
		SendMessage(dialog, WM_PAINT, 0, 0);
	}

	if (!badlands && Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT) {
		RMG_Finish_Harbors();
		RMG_Finish_Airports();
	}
	RMG_Mend_Holes();
	RMG_Plant_Xeno_Flora(terrain_seed);

	ScenarioInit--;

	if (RMGCallback != NULL) RMGCallback();

	DebugString("RMG: Recalculating cell attributes\n");
	Map.Reset_Iterator();
	cptr = Map.Iterate();
	while (cptr != NULL) {
		cptr->Recalc_Attributes();
		cptr = Map.Iterate();
	}

	if (RMGCallback != NULL) RMGCallback();

	// Hills, trees and mended holes close hardly more than a corner; a start behind one is still refused.
	Judge_Land(true, verdict);
	verdict.BarePixels = RMGStarts::Too_Bare(RMGHoleCount.LeftPixels, RMGHoleCount.LargestPixels, LocalWidth * LocalHeight);
	verdict.ShoreCuts = RMGStarts::Too_Cut((int)RMG_Shore_Cuts().size());
	if (!is_taken()) {
		return(give_up());
	}

	// Accepted terrain: advance strictly monotonically through slopes, sidewalks, and finalization to 100% once.
	RMGProgressBase = 0;
	RMGProgressSpan = 100;
	Update_Progress(88);

	RMG_Lay_Slopes(terrain_seed);

	if (Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT) {
		RMGStarts::Verdict after_slopes = verdict;
		Judge_Land(true, after_slopes);
		int rolled_back = 0;
		while ((after_slopes.StartsOff > verdict.StartsOff || after_slopes.LandLost > verdict.LandLost) && RMG_Rollback_Last_Slope_Run()) {
			rolled_back++;
			after_slopes = verdict;
			Judge_Land(true, after_slopes);
		}
		if (rolled_back > 0) {
			RMG_Renew_Half_Cliffs();
			Map.Zone_Reset();
			DebugString("[SLOPES] rolled back %d run(s) to preserve reachability (starts_off=%d, land_lost=%d)\n",
				rolled_back, after_slopes.StartsOff, after_slopes.LandLost);
		}
		RMG_Clear_Slope_Snapshots();
	}

	// Even the best-effort retry must connect every start with the wash shut.
	if (badlands && SeedData.WaterAmount < 65) {
		Judge_Land(true, verdict);
		if (verdict.StartsOff != 0) {
			verdict.HasStarts = false;
			return(give_up());
		}
	}

	Update_Progress(94);
	RMG_Finish_Tokyo_Sidewalks();
	Update_Progress(97);
	VeinholeMonsterClass::Init_Vein_Growth_System(true);
	TiberiumClass::Init_Tiberium_Growth_System();
	TiberiumClass::Init_Tiberium_Spread_System();

	RMG_Audit_Half_Cliffs();
	RMG_Log_Mountains();
	RMG_Log_Coasts();

	DebugString("RMG: Cleanup\n");

	SeededWaterAmount = 0;
	WorkingRegionID = 0;

	if (RMGCellData != NULL) {
		delete [] RMGCellData;
		RMGCellData = NULL;
	}

	for (int i = MapRegionClass::MapRegions.Count() - 1; i >= 0; i--) {
		MapRegionClass * region = MapRegionClass::MapRegions[i];
		if (region != NULL) {
			delete region;
		}
	}

	MapRegionClass::TotalCount = 0;
	Map.Overpass();
	DebugString("RMG: Compute Radar Image\n");
	Map.Set_Local_Dimensions(Map.LocalRect);
	if (badlands) BadlandsFlood::Rebuild_Channel_Map();
	Map.Compute_Radar_Image();

	Update_Progress(100);

	DebugString("RMG: Done\n");

	return(true);
}


namespace {

struct RmgInitCache {
	bool Valid = false;
	TheaterType Theater = THEATER_NONE;
	int Ruleset = -1;
	bool Firestorm = false;
	bool HadIonRule = false;
	bool Scenario = false;
	Random2Class BeforeHouses;
	Random2Class AfterLoad;
	int NextID = 0;
};

RmgInitCache _RmgInitCache;

}


void MapGeneratorClass::Invalidate_Init_Cache(void)
{
	_RmgInitCache = RmgInitCache{};
}


void MapGeneratorClass::Forget_Kept_Map(void)
{
	Invalidate_Init_Cache();
	if (MapSeeder != NULL) {
		delete MapSeeder;
		MapSeeder = NULL;
	}
}


/// <summary>
/// Releases the working state generation leaves behind.
/// The per-cell bookkeeping and the region objects are thrown away, and the finished map is
/// handed back to the game proper with its overpass, its dimensions and its radar image all
/// brought up to date.
/// </summary>
void MapGeneratorClass::Cleanup(void)
{
	SeededWaterAmount = 0;
	WorkingRegionID = 0;

	if (RMGCellData != NULL) {
		delete [] RMGCellData;
		RMGCellData = NULL;
	}

	for (int i = MapRegionClass::MapRegions.Count() - 1; i >= 0; i--) {
		MapRegionClass * region = MapRegionClass::MapRegions[i];
		if (region != NULL) {
			delete region;
		}
	}

	MapRegionClass::TotalCount = 0;
	Map.Overpass();
	DebugString("RMG: Compute Radar Image\n");
	Map.Set_Local_Dimensions(Map.LocalRect);
	Map.Compute_Radar_Image();
}


/// <summary>
/// Prepares a blank map for the generator to work on.
/// The biome, size and time of day the player chose are written out as a scenario the engine can
/// swallow, and the map comes back sized, cleared to its fill terrain and lit to suit the hour.
/// A full initialization goes further and tears down the previous scenario altogether -- its
/// objects, houses and theater data -- which is what the generator dialog does between previews.
/// </summary>
/// <param name="full_init">Should the whole scenario and theater be rebuilt from scratch?</param>
void MapGeneratorClass::Init_Map(bool full_init)
{
	int biome = SeedData.Biome;

	char const *_fills[BIOME_COUNT] = {
		"Clear",
		"Clear",
		"Clear",
		"Clear",
		"Clear",
		"Clear",
		"Clear",
		"Clear"
	};

	double _tod_values[TIME_OF_DAY_COUNT] = {
		0.75,
		1.0,
		0.75,
		0.5
	};

	double tod = _tod_values[SeedData.Time];

	double scale = Theater_Traits(Biome_Theater(biome)).RandomMapLight;

	/*
	 * Interpolate the local map dimensions between the minimum and maximum size
	 * tables (indexed by player count) by the requested Width/Height fraction.
	 */
	static const int _width_min[] = {50, 65, 75, 85, 100, 120, 135};
	static const int _width_max[] = {100, 115, 128, 140, 160, 170, 175};
	static const int _height_min[] = {50, 65, 75, 85, 100, 120, 135};
	static const int _height_max[] = {100, 115, 128, 140, 160, 170, 175};

	int size_index = std::clamp(SeedData.NumPlayers - 2, 0, (int)ARRAY_SIZE(_width_min) - 1);
	float width_frac = SeedData.Width * (1.0f / 3.0f);
	float height_frac = SeedData.Height * (1.0f / 3.0f);
	LocalWidth = (int)std::lerp((double)_width_min[size_index], (double)_width_max[size_index], (double)width_frac);
	LocalHeight = (int)std::lerp((double)_height_min[size_index], (double)_height_max[size_index], (double)height_frac);

	int const width_step = RMGSize::Clamp_Step(SeedData.Width, MAPSIZE_OFFERED);
	int const height_step = RMGSize::Clamp_Step(SeedData.Height, MAPSIZE_OFFERED);
	if (RMGSize::Is_Fixed(width_step)) {
		LocalWidth = RMGSize::Fixed_Side(width_step);
	}
	if (RMGSize::Is_Fixed(height_step)) {
		LocalHeight = RMGSize::Fixed_Side(height_step);
	}

	CCINIClass ini;

	// The land of the Pacific Northwest goes on beyond the edge of the playable area (edgescenery.h).
	bool const has_edge = biome == BIOME_PACIFICNW;
	bool const allow_peaks = has_edge && Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT && !Is_Symmetry_Active();
	RMGEdge::Margins margins = has_edge ? RMGEdge::Margins_For(LocalWidth, LocalHeight, MAP_SIZE_SUM_MAX) : RMGEdge::LEAST;
	if (!full_init) {
		int peak_top = margins.Top;
		if (RMG_Choose_Peak_Massif(RMGTerrainSeed, allow_peaks, LocalWidth, LocalHeight, MAP_SIZE_SUM_MAX, peak_top)) {
			margins.Top = peak_top;
		}
	}
	Rect size(0, 0, LocalWidth + 2 * margins.Side, LocalHeight + margins.Top + margins.Bottom);
	Rect lsize(margins.Side, margins.Top, LocalWidth, LocalHeight);

	ini.Clear();

	CellHeight = 4;

	ini.Put_String("Map", "Theater", Theaters[Biome_Theater(biome)].Name);
	ini.Put_Rect("Map", "Size", size);
	ini.Put_Rect("Map", "LocalSize", lsize);
	if (has_edge) {
		ini.Put_Bool("Map", "EdgeScenery", true);
	}
	ini.Put_Int("Map", "Level", CellHeight, 0);
	ini.Put_String("Map", "Fill", _fills[biome]);
	ini.Put_Int("RandomMap", "Biome", biome, 0);
	ini.Put_String("Basic", "TiberiumDeathToVisceroid", SeedData.TiberiumWildlife > 0 ? "yes" : "no");
	int const player_type = MapGenHouses::Default_Player_Index(
		HouseTypes.Count() > 0 ? &HouseTypes[0] : nullptr,
		HouseTypes.Count(),
		HOUSE_GOOD);
	if (player_type >= 0) {
		ini.Put_String(HouseTypes[player_type]->IniName, "TechLevel", "0");
		ini.Put_String("Basic", "Player", HouseTypes[player_type]->IniName);
	}
	char const * territory_name = WDT_Battle_Name();
	if (territory_name != NULL) {
		ini.Put_String("Basic", "Name", territory_name);
	}
	ini.Put_Float("Lighting", "Ambient", tod * scale);
	ini.Put_Float("Lighting", "RedTint", 1.0);
	ini.Put_Float("Lighting", "GreenTint", 1.0);
	ini.Put_Float("Lighting", "BlueTint", 1.0);
	ini.Put_Float("Lighting", "Ground", 0.0);
	ini.Put_Float("Lighting", "Level", 0.01);

	Update_Progress(1);

	if (RMGCallback != NULL) RMGCallback();

	TiberiumClass::Deinit_Tiberium_Spread_System();
	TiberiumClass::Deinit_Tiberium_Growth_System();
	TheaterType const theater = Biome_Theater(SeedData.Biome);
	bool const rules_reusable = _RmgInitCache.Valid && Rule && RuleINI
		&& _RmgInitCache.Scenario == !full_init
		&& _RmgInitCache.Theater == theater && LastTheater == theater
		&& _RmgInitCache.Ruleset == Rulesets::Active()
		&& _RmgInitCache.Firestorm == Addon_Enabled(ADDON_FIRESTORM)
		&& _RmgInitCache.HadIonRule == RMG_Ion_Storms_Applied(SeedData)
		&& BuildingTypes.Count() && TerrainTypes.Count() && IsometricTileTypes.Count() && HouseTypes.Count();
	// Only a first scenario load installs match rules, AI definitions and lobby state.
	bool const retry = !full_init && ScenarioRetry && rules_reusable && Scen->Theater == theater;
	if (!full_init && !retry) {
		ScenarioInit++;
		Scen->Set_Scenario_Name("");
		Random2Class const before = Scen->RandomNumber;
		ScenarioRetry = Read_Scenario_INI(ini, true) == ScenarioState::Ok;
		if (!ScenarioRetry) {
			DebugString("The generated scenario did not read back cleanly.\n");
		} else {
			_RmgInitCache.BeforeHouses = before;
			_RmgInitCache.AfterLoad = Scen->RandomNumber;
			_RmgInitCache.NextID = Scen->UniqueID;
		}
		Fill_In_Data();
		Cell c;
		c.Y = Map.PlayRect.Width / 2 + Map.PlayRect.Height / 2;
		c.X = c.Y + 1;
		Scen->Set_Waypoint(WAYPT_REINF, c);
		Scen->Set_Waypoint(Scen->Home, Scen->Get_Waypoint_Cell(WAYPT_REINF));
		Map[Scen->Get_Waypoint_Cell(Scen->Home)].IsWaypoint = true;
		Map.Set_Tactical_Position(Scen->Get_Waypoint_Coord(Scen->Home));
	} else {

		auto const difficulty = Scen->Difficulty;
		auto const computer = Scen->CDifficulty;
		auto const addon = Scen->RequiredAddOn;
		auto const speech = Scen->SpeechSide;
		auto const sidebar = Scen->SidebarSide;
		bool const gdi = Scen->IsGDI;
		auto const flags = Scen->Special;
		auto const options = Special;
		Scen->Reset();
		if (rules_reusable) Scen->Theater = theater;
		if (retry) {
			Scen->Difficulty = difficulty;
			Scen->CDifficulty = computer;
			Scen->RequiredAddOn = addon;
			Scen->SpeechSide = speech;
			Scen->SidebarSide = sidebar;
			Scen->IsGDI = gdi;
			Scen->Special = flags;
			Special = options;
			for (int i = 0; i < SCEN_GLOBAL_COUNT; ++i) Scen->Set_Global_To(i, false);
			Scen->IsGlobalChanged = false;
			ScenarioMapDigest = static_cast<unsigned int>(ini.Get_Fresh_Unique_ID());
		} else if (MapPreview == NULL) {
			MapPreview = new MapPreviewClass;
		}

		Update_Progress(2);
		bool const rules_changed = !rules_reusable;
		bool const dims_changed = rules_changed
			|| Map.PlayRect.Width != size.Width || Map.PlayRect.Height != size.Height
			|| Map.LocalRect.X != lsize.X || Map.LocalRect.Y != lsize.Y
			|| Map.LocalRect.Width != lsize.Width || Map.LocalRect.Height != lsize.Height;

		if (RMGCallback != NULL) RMGCallback();

		/*
		 * On a theater/ruleset/ion change strip the isometric tile types from the
		 * AbstractTypes list, tear down all existing objects, then re-add the
		 * (possibly reloaded) isometric tile types.
		 */
		if (rules_changed) {
			for (int index = AbstractTypes.Count() - 1; index >= 0; index--) {
				if (AbstractTypes[index]->What_Am_I() == RTTI_ISOTILETYPE) {
					AbstractTypes.Delete_Index(index);
				}
			}

			if (RMGCallback != NULL) RMGCallback();

			AIMemory::Reset();	// The computers' memory is kept by house, so it goes before the houses do.
			Delete_All_Objects();

			if (RMGCallback != NULL) RMGCallback();

			for (int tile_index = 0; tile_index < IsometricTileTypes.Count(); tile_index++) {
				AbstractTypes.Add(IsometricTileTypes[tile_index]);
			}
		} else {
			AIMemory::Reset();
		}

		Update_Progress(5);

		if (RMGCallback != NULL) RMGCallback();

		struct TeamBinding {
			HousesType Type;
			int CRC;
		};
		std::vector<TeamBinding> saved_team_houses;
		int const first_house_id = retry && Houses.Count() > 0 ? Houses[0]->Fetch_ID() : -1;
		auto team_crc = [](TeamTypeClass const & team) {
			CRCEngine crc;
			team.Compute_CRC(crc);
			return crc();
		};
		if (retry) {
			saved_team_houses.reserve(TeamTypes.Count());
			for (int i = 0; i < TeamTypes.Count(); ++i) {
				TeamTypeClass const & team = *TeamTypes[i];
				saved_team_houses.push_back({team.House ? team.House->Class->House : HOUSE_NONE, team_crc(team)});
			}
		}

		ScenarioInit++;
		while (Units.Count() > 0) {
			delete Units[Units.Count() - 1];
		}

		while (Infantry.Count() > 0) {
			delete Infantry[Infantry.Count() - 1];
		}

		while (Buildings.Count() > 0) {
			delete Buildings[Buildings.Count() - 1];
		}

		while (Terrains.Count() > 0) {
			delete Terrains[Terrains.Count() - 1];
		}

		// The tunnels of the map before, and what its tiles carried: roofs, waterfalls.
		while (Tubes.Count() > 0) {
			delete Tubes[Tubes.Count() - 1];
		}

		while (Anims.Count() > 0) {
			delete Anims[Anims.Count() - 1];
		}

		if (!rules_changed) {
			while (Bullets.Count() > 0) {
				Bullets[0]->Release();
			}
			while (Overlays.Count() > 0) {
				delete Overlays[Overlays.Count() - 1];
			}
			while (Smudges.Count() > 0) {
				delete Smudges[Smudges.Count() - 1];
			}
			while (BuildingLights.Count() > 0) {
				delete BuildingLights[BuildingLights.Count() - 1];
			}
			while (ParticleSystems.Count() > 0) {
				delete ParticleSystems[ParticleSystems.Count() - 1];
			}
			while (EMPulseClass::EMPulses.Count() > 0) {
				delete EMPulseClass::EMPulses[EMPulseClass::EMPulses.Count() - 1];
			}
			while (SpotLights.Count() > 0) {
				delete SpotLights[SpotLights.Count() - 1];
			}
			while (FoggedObjectClass::FoggyObjects.Count() > 0) {
				delete FoggedObjectClass::FoggyObjects[FoggedObjectClass::FoggyObjects.Count() - 1];
			}
			while (AlphaShapes.Count() > 0) {
				delete AlphaShapes[AlphaShapes.Count() - 1];
			}
			LightSourceClass::Recalc = false;
			while (Objects.Count() > 0) {
				if (Objects[0]->RTTI == RTTI_BULLET) {
					Objects[0]->Release();
				} else {
					delete Objects[0];
				}
			}
			LaserDrawClass::All_Clear();
			EBoltDrawClass::All_Clear();
			LightSourceClass::Reset();
			LightSourceClass::Recalc = true;
			while (Tags.Count() > 0) {
				delete Tags[Tags.Count() - 1];
			}
			while (Triggers.Count() > 0) {
				delete Triggers[Triggers.Count() - 1];
			}
			while (TagTypes.Count() > 0) {
				delete TagTypes[TagTypes.Count() - 1];
			}
			while (TriggerTypes.Count() > 0) {
				delete TriggerTypes[TriggerTypes.Count() - 1];
			}
			MapTags.Clear();
			LogicTags.Clear();
			PlayerPtr = NULL;
			// Team types survive retries and are not registered with HousePtrTracker.
			if (retry) {
				for (int i = 0; i < TeamTypes.Count(); ++i) TeamTypes[i]->House = nullptr;
			}
			while (Houses.Count() > 0) {
				delete Houses[0];
			}
			Process_Deferred_Deletion();
			if (retry) {
				Logic.Init();
				CurrentObject.Clear();
				Map.Clear_Background_Stack();
				Map.ZoneConnections.Clear();
				Scen->RandomNumber = _RmgInitCache.BeforeHouses;
			}
			Scen->UniqueID = 1000 * 1000;
			IsometricTileTypeClass::Clear_Use_Counts();
		}

		VeinholeMonsterClass::Reset();
		VeinholeMonsterClass::Clear_Global_Data();

		auto reset_blank_cells = []() {
			Map.Reset_Iterator();
			CellClass * cptr = Map.Iterate();
			while (cptr != NULL) {
				Cell const id = cptr->CellID;
				cptr->~CellClass();
				new (cptr) CellClass;
				cptr->Set_CellID(id);
				cptr->Height = 4;
				cptr->ITType = ISOTILE_CLEAR;
				cptr = Map.Iterate();
			}
		};
		// Callbacks can inspect the old cells before the map is resized.
		if (!rules_changed) {
			reset_blank_cells();
		}
		ScenarioInit--;

		Update_Progress(10);

		if (RMGCallback != NULL) RMGCallback();

		if (dims_changed) {
			if (!rules_changed) {
				Map.Free_Cells();
			}
			Map.Init_Clear();
			Map.Set_Map_Dimensions(size, true, 0, true);
			Map.Set_Edge_Scenery(has_edge);
			Map.Set_Local_Dimensions(lsize);
			if (TacticalMap != NULL) {
				delete TacticalMap;
			}
			TacticalMap = new Tactical;
			if (retry && TacticalRect.Width > 0 && TacticalRect.Height > 0) Map.Set_View_Dimensions(TacticalRect);
			TacticalMap->Reset_Dirty_Rectangles();
		} else {
			Map.Init_Clear();
		}
		if (retry) {
			Map.Set_Edge_Scenery(has_edge);
			Map.Set_Local_Dimensions(lsize);
			TacticalMap->Reset_Dirty_Rectangles();
		}
		WallSight::Reset();
		SimCache::Reset_All();
		Search.Invalidate_Walk_Memo();

		if (RMGCallback != NULL) RMGCallback();

		if (dims_changed) {
			reset_blank_cells();
		}

		if (RMGCallback != NULL) RMGCallback();

		Update_Progress(15);

		Map.Compute_Zone_Connections();
		Map.Zone_Reset();
		Map.Reset_All_Subzones();

		Update_Progress(20);

		if (RMGCallback != NULL) RMGCallback();

		if (retry) {
			ScenarioInit++;
			Scen->Set_Scenario_Name("");
			// House IDs enter team CRCs and the first load allocated rules objects before the houses.
			if (first_house_id > 0) Scen->UniqueID = first_house_id - 1;
			if (Session.Type == GAME_NORMAL) HouseClass::Read_All(ini);
			bool restored = Scen->Read_INI(ini) && saved_team_houses.size() == size_t(TeamTypes.Count());
			if (restored) {
				for (int i = 0; i < TeamTypes.Count(); ++i) {
					TeamBinding const & saved = saved_team_houses[i];
					if (saved.Type != HOUSE_NONE) TeamTypes[i]->House = House_From_HousesType(saved.Type);
					if (team_crc(*TeamTypes[i]) != saved.CRC) restored = false;
				}
			}
			if (!restored) {
				DebugString("RMG: Reloading generated scenario or restoring team CRCs failed.\n");
				ScenarioInit--;
				ScenarioRetry = false;
				Scen->RandomNumber = _RmgInitCache.BeforeHouses;
				Init_Map(false);
				return;
			}
			Scen->Special = flags;
			Special = options;
			Special.Apply_To_Game();
			Scen->Read_Waypoints(ini);
			Scen->RandomNumber = _RmgInitCache.AfterLoad;
			Scen->UniqueID = _RmgInitCache.NextID;
			if (Scen->Special.IsFogOfWar) Map.Init_Fog_System();
			if (!Scen->Special.IsShroud) Map.Reveal_The_Map(false);
			if (PlayerPtr && PlayerPtr->IsObserver) PlayerPtr->Become_ObiWan();
			Fill_In_Data();
			ScenarioInit--;
		}
		Scen->Clear_All_Waypoints();
		Cell c;
		c.Y = Map.PlayRect.Width / 2 + Map.PlayRect.Height / 2;
		c.X = c.Y + 1;
		Scen->Set_Waypoint(WAYPT_REINF, c);
		Scen->Set_Waypoint(Scen->Home, Scen->Get_Waypoint_Cell(WAYPT_REINF));
		Map[Scen->Get_Waypoint_Cell(Scen->Home)].IsWaypoint = true;
		Map.Set_Tactical_Position(Scen->Get_Waypoint_Coord(Scen->Home));

		Update_Progress(25);

		if (RMGCallback != NULL) RMGCallback();

		ScenarioInit++;

		if (theater != Scen->Theater) {
			Init_Theater(theater);
			Scen->Theater = theater;
		}

		Update_Progress(30);

		if (RMGCallback != NULL) RMGCallback();

		if (rules_changed) {
			Rulesets::Activate();
			Rule->Initialize(*RuleINI);
			Scen->Read_Global_INI(*RuleINI);
		}

		Update_Progress(35);

		if (RMGCallback != NULL) RMGCallback();

		if (full_init && Houses.Count() == 0) {
			std::vector<int> const house_indices = MapGenHouses::Declared_Indices_To_Create(
				Houses.Count(),
				HouseTypes.Count() > 0 ? &HouseTypes[0] : nullptr,
				HouseTypes.Count());
			for (int index : house_indices) {
				HouseClass * hptr = new HouseClass(HouseTypes[index]);
				hptr->Read_INI(ini);
			}
		}

		if (rules_changed) {

			if (RMGCallback != NULL) RMGCallback();

			TerrainTypeClass::Init(Scen->Theater);
			if (Scen->Theater != LastTheater) {
				IsometricTileTypeClass::Read_Control_File(Scen->Theater, true);
			} else {
				IsometricTileTypeClass::Clear_Use_Counts();
			}

			OverlayTypeClass::Init(Scen->Theater);

			if (RMGCallback != NULL) RMGCallback();
			if (RMGCallback != NULL) RMGCallback();
			if (RMGCallback != NULL) RMGCallback();

			BuildingTypeClass::Init(Scen->Theater);

			if (RMGCallback != NULL) RMGCallback();

			AnimTypeClass::Init(Scen->Theater);

			if (RMGCallback != NULL) RMGCallback();

			SmudgeTypeClass::Init(Scen->Theater);

			if (RMGCallback != NULL) RMGCallback();

			IsometricTileTypeClass::Load_Tiles(0, 1);
		}
		LastTheater = Scen->Theater;

		// Decide high mountain massif after the theater control file and tiles are resident so
		// PeakChance, family weights, and sparse MountainSet tiles are known before sizing the map.
		int peak_top = margins.Top;
		if (full_init && RMG_Choose_Peak_Massif(RMGTerrainSeed, allow_peaks, LocalWidth, LocalHeight, MAP_SIZE_SUM_MAX, peak_top)
			&& peak_top != margins.Top) {
			margins.Top = peak_top;
			size = Rect(0, 0, LocalWidth + 2 * margins.Side, LocalHeight + margins.Top + margins.Bottom);
			lsize = Rect(margins.Side, margins.Top, LocalWidth, LocalHeight);
			Map.Free_Cells();
			Map.Init_Clear();
			Map.Set_Map_Dimensions(size, true, 0, true);
			Map.Set_Edge_Scenery(has_edge);
			Map.Set_Local_Dimensions(lsize);
			if (TacticalMap != NULL) {
				delete TacticalMap;
			}
			TacticalMap = new Tactical;
			TacticalMap->Reset_Dirty_Rectangles();
			reset_blank_cells();
			Map.Compute_Zone_Connections();
			Map.Zone_Reset();
			Map.Reset_All_Subzones();
			Scen->Clear_All_Waypoints();
			Cell home;
			home.Y = Map.PlayRect.Width / 2 + Map.PlayRect.Height / 2;
			home.X = home.Y + 1;
			Scen->Set_Waypoint(WAYPT_REINF, home);
			Scen->Set_Waypoint(Scen->Home, Scen->Get_Waypoint_Cell(WAYPT_REINF));
			Map[Scen->Get_Waypoint_Cell(Scen->Home)].IsWaypoint = true;
			Map.Set_Tactical_Position(Scen->Get_Waypoint_Coord(Scen->Home));
		}
	}

	ScenarioInit--;
	Update_Progress(40);

	if (RMGCallback != NULL) RMGCallback();

	delete [] RMGCellData;

	RMGCellData = new MapRegionClass::CellData[MapCellStride * MapCellStride];

	Map.Reset_Iterator();
	CellClass *cptr = Map.Iterate();
	while (cptr != NULL) {
		Cell c = cptr->CellID;
		MapRegionClass::Get_Cell_Data(c).CellID = c;
		cptr->Height = CellHeight;
		cptr = Map.Iterate();
	}

	Update_Progress(45);

	if (RMGCallback != NULL) RMGCallback();

	MapRegionClass::Delete_All_Regions();

	SeededWaterAmount = 0;
	WorkingRegionID = 0;
	PlaceWaterfall = (Symmetry_Mode() == RMGSymmetry::Mode::None) && ((float)Random_Fraction() < (biome == BIOME_PACIFICNW ? 0.5f : 0.25f));
	Map.Clear_Radar();
	Map.Set_Local_Dimensions(lsize);
	Map.Init_Radar();
	Map.Compute_Radar_Image();

	Scen->AmbientLight = tod * 100.0;
	Scen->LevelLight = 1;

	if (SeedData.UseTransitions) {
		CCINIClass ini;
		switch (SeedData.Time) {
		case TIME_OF_DAY_MORNING: {
			CCFileClass file("MORNING.INI");
			ini.Load(file, false);
		} break;
		case TIME_OF_DAY_AFTERNOON: {
			CCFileClass file("DAY.INI");
			ini.Load(file, false);
		} break;
		case TIME_OF_DAY_DUSK: {
			CCFileClass file("DUSK.INI");
			ini.Load(file, false);
		} break;
		case TIME_OF_DAY_NIGHT: {
			CCFileClass file("NIGHT.INI");
			ini.Load(file, false);
		} break;
		}
		Scen->Read_Local_INI(ini);
		TriggerTypeClass::Read_All(ini);
		TagTypeClass::Read_All(ini);
	}

	bool const allow_rmg_ion = RMG_Ion_Storms_Applied(SeedData);
	if (allow_rmg_ion) {
		CCFileClass file("ION.INI");
		CCINIClass ini;
		ini.Load(file, false);
		Rule->General(ini);
		char const * const LIGHTING = "Lighting";
		Scen->IonAmbientLight= (int) (100.0 * ini.Get_Float(LIGHTING, "IonAmbient", Scen->AmbientLight / 100.0));
		Scen->IonRedTint     = (int) (100.0 * ini.Get_Float(LIGHTING, "IonRed",  Scen->RedTint / 100.0));
		Scen->IonGreenTint   = (int) (100.0 * ini.Get_Float(LIGHTING, "IonGreen",Scen->GreenTint / 100.0));
		Scen->IonBlueTint    = (int) (100.0 * ini.Get_Float(LIGHTING, "IonBlue", Scen->BlueTint / 100.0));
		Scen->IonGroundLight = (int) (NORMAL_LIGHT * ini.Get_Float(LIGHTING, "IonGround", Scen->GroundLight / NORMAL_LIGHT));
		Scen->IonLevelLight  = (int) (NORMAL_LIGHT * ini.Get_Float(LIGHTING, "IonLevel", Scen->LevelLight / NORMAL_LIGHT));
		TriggerTypeClass::Read_All(ini);
		TagTypeClass::Read_All(ini);
	}
	if (StormLight::Tint const * const storm = StormLight::For_Theater(Scen->Theater); storm != NULL) {
		// ION.INI holds the amber storm of the other theaters, and the weather may raise a storm without it.
		Scen->IonAmbientLight = StormLight::Ambient(Scen->AmbientLight);
		Scen->IonRedTint = storm->Red;
		Scen->IonGreenTint = storm->Green;
		Scen->IonBlueTint = storm->Blue;
	}

	Scen->IsTiberiumDeathToVisceroid = SeedData.TiberiumWildlife > 0;
	Scen->Special.IsVisceroid = Scen->IsTiberiumDeathToVisceroid;
	Special.IsVisceroid = Scen->IsTiberiumDeathToVisceroid;

	if (full_init || ScenarioRetry) {
		_RmgInitCache.Valid = true;
		_RmgInitCache.Scenario = !full_init;
		_RmgInitCache.Theater = Biome_Theater(SeedData.Biome);
		_RmgInitCache.Ruleset = Rulesets::Active();
		_RmgInitCache.Firestorm = Addon_Enabled(ADDON_FIRESTORM);
		_RmgInitCache.HadIonRule = allow_rmg_ion;
	}

	Update_Progress(50);
}


/// <summary>
/// Reports how far generation has come.
/// The word goes to the loading screen when a scenario is being read, and to the map generator
/// dialog's own progress bar otherwise.
/// </summary>
/// <param name="percent_progress">How far along generation is, from 0 to 100.</param>
void MapGeneratorClass::Update_Progress(int percent_progress)
{
	int const mapped = RMGProgressBase + (std::clamp(percent_progress, 0, 100) * RMGProgressSpan) / 100;
	int const raised = RMGProgressFloor + std::clamp(mapped, 0, 100) * (100 - RMGProgressFloor) / 100;
	int const clamped = std::max(RMGProgressHighWater, raised);
	RMGProgressHighWater = clamped;
	// The shell's ring also covers drawing the preview and writing the files (Do_Random_Map).
	Show_Percent(RMGSpeed::Ring_Percent(clamped));
	if (Scen->IsReadingScenario) {
		Session.Update_Progress(clamped + 99);
	} else if (!RMGQuietProgress) {
		Progress.Set_Progress_Percent(0, clamped);
	}
}


static void Mark_Shore_Bodies(void);


/// <summary>
/// Puts the map's water onto the terrain.
/// This routine is the water phase of generation. A river is attempted first on any map wet
/// enough to carry one, then a lake, each of them retried a few times before the generator
/// gives up and settles for a drier map than was asked for.
/// </summary>
void MapGeneratorClass::Seed_Water(void)
{
	if (Uses_River_Beds()) {
		Seed_Coast_Water();
		return;
	}

	WorkingRegionID++;

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	bool river_seeded = false;
	bool lake_seeded = false;
	int i;
	int j;

	int rivers = (SeedData.Biome != BIOME_DESERT && SeedData.WaterAmount > 20) ? RMGSize::Rivers(LocalWidth, LocalHeight) : 0;
	bool any_river = false;
	for (; rivers > 0; rivers--) {
		int const first_region = WorkingRegionID;
		i = 0;
		river_seeded = false;
		while (!river_seeded && i < 10) {
			if (SeedData.Biome <= BIOME_TUNDRA) {
				river_seeded = Seed_Arctic_River(Cell(0, 0), 0.0);
			} else {
				river_seeded = Seed_River(Cell(0, 0), 0.0, 0);
			}
			i++;
		}
		if (river_seeded) {
			any_river = true;
			if (symmetric) {
				Mirror_Water_Or_Ice_Region(WorkingRegionID, 1, SeedData.Biome <= BIOME_TUNDRA, sym);
				if (WorkingRegionID == 1) {
					WorkingRegionID++;
				}
			}
			WorkingRegionID++;
		}
		// A waterfall puts the ground on two levels, which no second river crosses.
		if (PlaceWaterfall && WorkingRegionID - first_region > 1) {
			break;
		}
		PlaceWaterfall = false;
	}

	bool any_lake = false;
	for (int lakes = RMGSize::Lakes(LocalWidth, LocalHeight); lakes > 0; lakes--) {
		j = 0;
		lake_seeded = false;
		while (!lake_seeded && j < 10) {
			if (SeedData.Biome <= BIOME_TUNDRA) {
				lake_seeded = Seed_Arctic_Lake(Cell(0, 0));
			} else {
				lake_seeded = Seed_Lake(Cell(0, 0), j > 0);
			}
			j++;
		}
		if (!lake_seeded) {
			break;
		}
		any_lake = true;
		if (symmetric) {
			Mirror_Water_Or_Ice_Region(WorkingRegionID, 1, SeedData.Biome <= BIOME_TUNDRA, sym);
		}
		WorkingRegionID++;
	}

	if (symmetric && (any_river || any_lake)) {
		if (SeedData.Biome <= BIOME_TUNDRA) {
			DynamicVectorClass<Cell> ice_cells;
			ice_cells.Set_Growth_Step(5000);
			Map.Reset_Iterator();
			for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
				if (cptr->ITType == IsometricTileTypeClass::Ice1Set) {
					ice_cells.Add(cptr->CellID);
				}
			}
			if (ice_cells.Count() > 0) {
				Seed_Ice(ice_cells, (IsometricTileType)(IsometricTileTypeClass::Ice1Set + ICE_CRACKED));
				Seed_Ice(ice_cells, (IsometricTileType)(IsometricTileTypeClass::Ice1Set + ICE_EDGE));
			}
		} else {
			int const saved_wid = std::max(2, WorkingRegionID);
			WorkingRegionID = 1;
			bool shore_ok = Map.Build_All_Shores(1);
			if (shore_ok) {
				shore_ok = Grow_Region(1, 1, Rect(0, 0, MAP_CELL_W, MAP_CELL_H), 0, 0);
			}
			if (!shore_ok) {
				Clear_Region_Cells(1, 0, -1);
			} else if (SeedData.Biome == BIOME_MUTATED) {
				DynamicVectorClass<Cell> water_cells;
				water_cells.Set_Growth_Step(5000);
				Map.Reset_Iterator();
				for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
					if (MapRegionClass::CellData::Get_Region(cptr->CellID) == 1 && cptr->Is_Tile_With_Water()) {
						water_cells.Add(cptr->CellID);
					}
				}
				if (water_cells.Count() > 0) {
					int const heap_size = std::max(water_cells.Count() * 2 + 16, 128);
					CellNode * nodes = new CellNode[heap_size];
					PriorityQueueClass<CellNode> * queue = new PriorityQueueClass<CellNode>(heap_size);
					int const swamp_count = (int)Pick_Random_UInt(0, 2);
					for (int s = 0; s < swamp_count; s++) {
						Generate_Swamp(water_cells, water_cells.Count(), nodes, queue);
					}
					delete queue;
					delete[] nodes;
				}
			}
			WorkingRegionID = saved_wid;
		}
	}
	if (Notes_Waters()) {
		Mark_Shore_Bodies();
	}
}


// Marks the water and the shores of a region as those of a river without water.
static void Mark_Dry_River(int region_id)
{
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cptr->CellID);
		if (data.RegionID == region_id && cptr->Is_Tile_With_Water()) {
			data.IsDryRiver = true;
		}
	}
}


// A shore lies partly on ground nobody painted. Such cells go to the body of water nearest to them.
static void Mark_Shore_Bodies(void)
{
	int const REACH = 3;

	std::vector<std::pair<Cell, WaterBodyType>> shores;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!cptr->Is_Tile_With_Water() || MapRegionClass::Get_Cell_Data(cell).WaterBody != WATER_BODY_NONE) {
			continue;
		}
		WaterBodyType body = WATER_BODY_NONE;
		for (int reach = 1; reach <= REACH && body == WATER_BODY_NONE; reach++) {
			for (int y = -reach; y <= reach && body == WATER_BODY_NONE; y++) {
				for (int x = -reach; x <= reach && body == WATER_BODY_NONE; x++) {
					Cell const beside = cell + Cell(x, y);
					if (std::max(abs(x), abs(y)) == reach && My_In_Radar(beside) && Map[beside].Is_Tile_With_Water()) {
						body = MapRegionClass::Get_Cell_Data(beside).WaterBody;
					}
				}
			}
		}
		shores.emplace_back(cell, body);
	}
	for (auto const & [cell, body] : shores) {
		MapRegionClass::Get_Cell_Data(cell).WaterBody = body;
	}
}


// Is there a cell of any body of water but the one being drawn within reach of a cell?
static bool Is_Other_Region_Near(Cell const & cell, int region_id, int reach)
{
	for (int y = cell.Y - reach; y <= cell.Y + reach; y++) {
		for (int x = cell.X - reach; x <= cell.X + reach; x++) {
			if (My_In_Radar(Cell(x, y))) {
				int const id = MapRegionClass::CellData::Get_Region(Cell(x, y));
				if (id > 0 && id != region_id) {
					return(true);
				}
			}
		}
	}
	return(false);
}


/// <summary>
/// Puts the waters of a map with coasts onto the terrain, as MapGeneratorClass::Waters has them: the sea
/// along the map's edge, one river whatever the size, and with what is left of the water a lake or several.
/// A river with water in it is drawn from the sea inland and shares its region, so the mouth gets its shores
/// with the coast. A dry one is drawn towards the finished sea and ends before it.
/// </summary>
void MapGeneratorClass::Seed_Coast_Water(void)
{
	int const TRIES = 10;

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	bool const has_sea = (Waters.SeaEdge != RMGCoast::NO_TILE);
	bool const river_from_sea = Waters.Is_River_From_Sea();

	SeaRegionID = 0;
	WorkingRegionID++;

	auto lay_sea = [&](bool is_sinking) {
		for (int i = 0; i < TRIES; i++) {
			int const amount = Paint_Sea(WorkingRegionID);
			if (Build_Shores(WorkingRegionID) && Settle_Water(WorkingRegionID, is_sinking)) {
				SeededWaterAmount += amount;
				return(true);
			}
			Clear_Region_Cells(WorkingRegionID, 0, -1);
		}
		return(false);
	};

	if (has_sea && !river_from_sea && lay_sea(!Waters.HasRiver)) {
		SeaRegionID = Waters.HasRiver ? WorkingRegionID : 0;
		WorkingRegionID++;
	}

	if (Waters.HasRiver) {
		bool river_seeded = false;
		for (int i = 0; i < TRIES && !river_seeded; i++) {
			int const amount = river_from_sea ? Paint_Sea(WorkingRegionID) : 0;

			// It may come down a mountain, if there is room for one.
			double angle = 0.0;
			Cell const head = (Waters.IsDry || i >= TRIES / 2) ? Cell(0, 0) : RMG_Shape_Fall(WorkingRegionID, angle);
			river_seeded = Seed_River(head, angle, false);
			if (river_seeded && symmetric) {
				Mirror_Water_Or_Ice_Region(WorkingRegionID, WorkingRegionID, false, sym);
				river_seeded = Build_Shores(WorkingRegionID) && Settle_Water(WorkingRegionID, false);
				if (!river_seeded) {
					Clear_Region_Cells(WorkingRegionID, 0, -1);
				} else if (Waters.IsDry) {
					Mark_Dry_River(WorkingRegionID);
				}
			}
			if (river_seeded) {
				SeededWaterAmount += amount;
			}
		}
		if (river_seeded) {
			WorkingRegionID++;
		} else if (river_from_sea) {
			if (lay_sea(true)) {
				WorkingRegionID++;
			}
		} else if (SeaRegionID != 0) {
			Settle_Water(SeaRegionID, true);
		}
		SeaRegionID = 0;
	}

	int const basins = SeedData.Biome == BIOME_BADLANDS ? (SeedData.WaterAmount >= 80 ? 1 : 0) : RMGSize::Lakes(LocalWidth, LocalHeight);
	for (int lakes = basins; lakes > 0; lakes--) {
		bool lake_seeded = false;
		for (int i = 0; i < TRIES && !lake_seeded; i++) {
			int const amount = SeededWaterAmount;
			lake_seeded = Seed_Lake(Cell(0, 0));
			if (lake_seeded && symmetric) {
				Mirror_Water_Or_Ice_Region(WorkingRegionID, WorkingRegionID, false, sym);
				lake_seeded = Build_Shores(WorkingRegionID) && Settle_Water(WorkingRegionID, false);
				if (!lake_seeded) {
					Clear_Region_Cells(WorkingRegionID, 0, -1);
					SeededWaterAmount = amount;
				}
			}
		}
		if (!lake_seeded) {
			break;
		}
		WorkingRegionID++;
	}

	Mark_Shore_Bodies();
}


/// <summary>
/// Builds the shores of a body of water. Where mountains are to stand in it, its coast is straightened first.
/// </summary>
/// <param name="region_id">The region of the body.</param>
/// <returns>bool; Did all the shore pieces fit?</returns>
bool MapGeneratorClass::Build_Shores(int region_id, Rect const * area)
{
	RMG_Shape_Sea_Cliffs(region_id);
	if (!Map.Build_All_Shores(region_id, area)) {
		return(false);
	}
	RMG_Claim_Cliff_Ground(region_id);
	return(true);
}


/// <summary>
/// Paints the open sea of MapGeneratorClass::Waters, without its shores.
/// </summary>
/// <param name="region_id">The region its cells are given to.</param>
/// <returns>Returns with the number of cells painted.</returns>
int MapGeneratorClass::Paint_Sea(int region_id)
{
	struct Side
	{
		int Edge;
		RMGCoast::SeaLine Line;
	};

	int const edges = (Waters.SeaEdge2 != RMGCoast::NO_TILE || Is_Symmetry_Active()) ? 2 : 1;
	std::vector<Side> sides;
	for (int edge : {Waters.SeaEdge, Waters.SeaEdge2}) {
		if (edge == RMGCoast::NO_TILE) {
			continue;
		}
		bool const runs_across = (edge == RMGCoast::EDGE_TOP || edge == RMGCoast::EDGE_BOTTOM);
		int const depth = RMGCoast::Sea_Depth(runs_across ? LocalHeight : LocalWidth, SeedData.WaterAmount, edges);
		sides.push_back(Side{edge, RMGCoast::SeaLine(runs_across ? LocalWidth : LocalHeight, depth, Pick_Random_UInt)});
	}

	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cell);
		if (!My_In_Radar(cell) || data.RegionID != 0) {
			continue;
		}

		// Half columns and rows from the left and the top edge of the visible map.
		int const column = cell.X - cell.Y + Map.PlayRect.Width - 1 - 2 * Map.LocalRect.X;
		int const row = cell.X + cell.Y - Map.PlayRect.Width - 1 - 2 * Map.LocalRect.Y;
		for (Side const & side : sides) {
			int depth = 0;
			switch (side.Edge) {
				case RMGCoast::EDGE_TOP: depth = row; break;
				case RMGCoast::EDGE_RIGHT: depth = 2 * LocalWidth - column; break;
				case RMGCoast::EDGE_BOTTOM: depth = 2 * LocalHeight - row; break;
				default: depth = column; break;
			}
			bool const runs_across = (side.Edge == RMGCoast::EDGE_TOP || side.Edge == RMGCoast::EDGE_BOTTOM);
			if (depth < side.Line.Half_Depth((runs_across ? column : row) / 2)) {
				data.RegionID = region_id;
				data.WaterBody = WATER_BODY_SEA;
				cptr->ITType = (IsometricTileType)(IsometricTileTypeClass::WaterSet + Pick_Random_UInt(0, 5));
				cptr->SubTile = Pick_Random_UInt(0, 3);
				break;
			}
		}
	}
	Mirror_Water_Or_Ice_Region(region_id, region_id, false, Symmetry_Mode());

	int painted = 0;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (MapRegionClass::CellData::Get_Region(cptr->CellID) == region_id && !RMG_Is_Beyond_Edge(cptr->CellID)) {
			painted++;
		}
	}
	return(painted);
}


/// <summary>
/// Gives a body of water that has its shores the ground it needs round it.
/// </summary>
/// <param name="region_id">The region of the body.</param>
/// <param name="is_sinking">May the land further out rise above it? As with the rivers, it mostly does then.</param>
/// <returns>bool; Was there room? If not, the caller has to take the body away again.</returns>
bool MapGeneratorClass::Settle_Water(int region_id, bool is_sinking)
{
	Rect const all(0, 0, MAP_CELL_W, MAP_CELL_H);
	if (Is_Symmetry_Active()) {
		return(Grow_Region(region_id, 1, all, 0, 0));
	}
	if (is_sinking && CellHeight == 4 && Random_Fraction() < 0.9) {
		if (!Raise_Land_Round_Water(region_id, Cell(1, Map.PlayRect.Width))) {
			return(false);
		}
		CellHeight += 4;
		return(true);
	}
	return(Grow_Region(region_id, 2, all, 0, 0));
}


/// <summary>
/// Raises the land by one cliff, all but the ground close to a body of water.
/// </summary>
/// <param name="region_id">The region of the body, which takes in the ground that stays low.</param>
/// <param name="origin">The cell Grow_Water_Region measures its angles from.</param>
/// <returns>bool; Was there room? If not, no height has been changed.</returns>
bool MapGeneratorClass::Raise_Land_Round_Water(int region_id, Cell const & origin)
{
	Rect const all(0, 0, MAP_CELL_W, MAP_CELL_H);
	if (!Grow_Water_Region(region_id, 0.01f, all, origin, true) || !Grow_Region(region_id, 6, all, 0, 0)) {
		return(false);
	}
	Increase_Height_Except_ID(4, region_id);
	return(true);
}


/// <summary>
/// Wipes out a region and hands its cells to another.
/// This routine is used when the generator abandons something it has already laid down. The
/// cells are flattened back to clear terrain at a single height, are barred from expanding
/// again, and become the property of the region named by the caller.
/// </summary>
/// <param name="id">The region whose cells are to be wiped out.</param>
/// <param name="new_id">The region that is to inherit the wiped cells.</param>
/// <param name="cell_height">The height to flatten the cells to, or -1 to use the
/// generator's own working height.</param>
/// <param name="area">The cells to look through when the region is known to lie inside them; NULL for the
/// whole map.</param>
void MapGeneratorClass::Clear_Region_Cells(int id, int new_id, int cell_height, Rect const * area)
{
	RMG_Forget_Sea_Cliffs(id);

	auto clear = [&](CellClass * cptr) {
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cptr->Fetch_CellID());
		if (data.RegionID == id) {
			data.RegionID = new_id;
			data.CanExpand = false;
			data.WaterBody = WATER_BODY_NONE;
			data.IsDryRiver = false;
			cptr->ITType = ISOTILE_CLEAR;
			cptr->SubTile = 0;
			cptr->Height = cell_height == -1 ? CellHeight : cell_height;
		}
	};
	if (area != NULL) {
		for (int y = area->Y; y < area->Y + area->Height; y++) {
			for (int x = area->X; x < area->X + area->Width; x++) {
				if (My_In_Radar(Cell(x, y))) {
					clear(&Map[Cell(x, y)]);
				}
			}
		}
		return;
	}
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		clear(cptr);
	}
}


/// <summary>
/// Seeds a lake on a map outside the tundra.
/// The water spreads out from a seed cell until the map's water budget is spent, and is then
/// handed to the water region builder -- on a mutated map it may be soured into swamp along the
/// way. A lake that comes out too small to be worth keeping is rolled back and the ground
/// restored.
/// </summary>
/// <param name="cell">The cell to grow the lake from, or Cell(0,0) to let the routine choose
/// one.</param>
/// <param name="again">Is this the next try after one that failed? The ground a lake may take is the
/// same then, and is not looked up over the whole grid once more.</param>
/// <returns>bool; Was a lake of usable size seeded?</returns>
bool MapGeneratorClass::Seed_Lake(const Cell & cell, bool again)
{
	bool success = true;

	float ratios[BIOME_COUNT] = {
		0.40f,
		0.35f,
		0.35f,
		0.10f,
		0.30f,
		0.42f,
		0.24f,
		0.17f,
	};

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	int const copy_count = RMGSymmetry::Copy_Count(sym);

	int water_value = SeedData.WaterAmount;
	if (water_value != 0) {
		water_value = (int)(ratios[SeedData.Biome] * (double)LocalWidth * (double)LocalHeight * (double)water_value * 0.02 + 100.0);
		if (symmetric) {
			water_value = std::max(100, water_value / copy_count);
		}
	}

	int spread_limit = std::min(water_value - SeededWaterAmount, water_value / RMGSize::Lakes(LocalWidth, LocalHeight));
	int const min_spread = symmetric ? std::max(25, 75 / copy_count) : 75;
	if (spread_limit <= min_spread) {
		return(false);
	}

	CellNode *nodes = new CellNode[RMGSpread::Lake_Nodes(spread_limit)];
	PriorityQueueClass<CellNode> *queue = new PriorityQueueClass<CellNode>(std::max((2 * spread_limit) + 2, 100));

	Map.Reset_Iterator();
	CellClass *iter = Map.Iterate();
	while (iter != NULL) {
		Set_Cell_Data_Spread(iter->Fetch_CellID(), 0);
		iter = Map.Iterate();
	}

	int grid_size = MapCellStride * MapCellStride;

	if (cell == Cell(0, 0) && again) {
		// Interior still holds what the try before found.
	} else if (cell == Cell(0, 0)) {
		int i;
		for (i = 0; i < grid_size; i++) {
			MapRegionClass::Get_Cell_Data(i).Interior = false;
		}

		Clear_Region_Border(0, 2, -2);

		for (i = 0; i < grid_size; i++) {
			MapRegionClass::CellData &data = MapRegionClass::Get_Cell_Data(i);
			if (data.RegionID == 0 || data.RegionID == WorkingRegionID) {
				MapRegionClass::Get_Cell_Data(i).Interior = true;
			} else if (data.RegionID == -2) {
				data.RegionID = 0;
			}
		}
	} else {
		for (int i = 0; i < grid_size; i++) {
			MapRegionClass::Get_Cell_Data(i).Interior = true;
		}
	}

	int tries = 0;
	Cell seed_cell;
	if (cell == Cell(0, 0)) {
		Rect const area = RMG_Seed_Area();
		while (true) {
			unsigned int x = area.X + Pick_Random_UInt(0, area.Width - 1);
			unsigned int y = area.Y + Pick_Random_UInt(0, area.Height - 1);

			seed_cell = Cell(1, Map.PlayRect.Width) + Cell(x, -x) + Cell(y, y);

			if (++tries >= 200) {
				delete queue;
				delete[] nodes;
				return(false);
			}

			if (MapRegionClass::CellData::Get_Region(seed_cell) == 0 && Map[seed_cell].Is_Tile_Clear() && MapRegionClass::Get_Cell_Data(seed_cell).Interior) {
				break;
			}
		}
	} else {
		seed_cell = cell;
	}

	int seeded_count = 0;

	int max_spread = 76;
	if (spread_limit >= 76) {
		max_spread = spread_limit;
	}
	double scale = (double)(spread_limit / 6);
	double mean = (double)(spread_limit / 3);
	int spread_count = (int)Sample_Truncated_Normal(mean, scale, 75.0, (double)max_spread);

	queue->Clear();

	int marker_index = 1;
	nodes[0].Element = seed_cell;
	nodes[0].Score = 0.0f;
	Set_Cell_Data_Spread(seed_cell, WorkingRegionID);
	queue->Insert(nodes[0]);

	DynamicVectorClass<Cell> cells;
	cells.Set_Growth_Step(2000);

	// The lake with room to spare: its shores, its rim and its removal need no look at the rest of the grid.
	int const ROOM = 16;
	int west = seed_cell.X;
	int east = seed_cell.X;
	int north = seed_cell.Y;
	int south = seed_cell.Y;
	auto widen = [&](Cell const & c) {
		west = std::min(west, (int)c.X);
		east = std::max(east, (int)c.X);
		north = std::min(north, (int)c.Y);
		south = std::max(south, (int)c.Y);
	};

	CellNode *node = queue->Extract_Min();
	if (spread_count > 0) {
		do {
			if (node == NULL) {
				break;
			}
			if (!success) {
				break;
			}

			widen(node->Element);
			Set_Cell_Data_Region(node->Element, WorkingRegionID);
			if (Notes_Waters()) {
				MapRegionClass::Get_Cell_Data(node->Element).WaterBody = WATER_BODY_LAKE;
			}

			CellClass *cellptr = &Map[node->Element];
			int tile_index = Pick_Random_UInt(0, 5);
			cellptr->ITType = (IsometricTileType)(IsometricTileTypeClass::WaterSet + tile_index);

			int subtile = Pick_Random_UInt(0, 3);
			cellptr->SubTile = subtile;

			cells.Add(cellptr->CellID);

			CellNode *newnode = &nodes[marker_index];
			for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir = FacingType(dir + FACING_90)) {
				Cell newcell = Adjacent_Cell(node->Element, dir);
				if (My_In_Radar(newcell)) {
					MapRegionClass::CellData &data = MapRegionClass::Get_Cell_Data(newcell);
					if (data.RegionID || data.SpreadID == WorkingRegionID || !Map[newcell].Is_Tile_Clear() || !data.Interior) {
						if (data.RegionID && data.RegionID != WorkingRegionID) {
							success = false;
						}
					} else {
						newnode->Element = newcell;
						newnode->Score = Get_Spread_Score(seed_cell, newcell, seeded_count);
						Set_Cell_Data_Spread(newcell, WorkingRegionID);
						marker_index++;
						queue->Insert(*newnode++);
					}
				}
			}

			seeded_count++;
			node = queue->Extract_Min();
		} while (seeded_count < spread_count);
	}

	CellNode *remaining = queue->Extract_Min();
	while (remaining != NULL) {
		if (!success) {
			break;
		}

		CellClass *cellptr = &Map[remaining->Element];
		MapRegionClass::CellData &data = MapRegionClass::Get_Cell_Data(remaining->Element);
		if (!data.RegionID && cellptr->Is_Tile_Clear() && data.Interior) {
			int tile_index = Pick_Random_UInt(0, 5);
			cellptr->ITType = (IsometricTileType)(IsometricTileTypeClass::WaterSet + tile_index);

			int subtile = Pick_Random_UInt(0, 3);
			cellptr->SubTile = subtile;

			widen(remaining->Element);
			Set_Cell_Data_Region(remaining->Element, WorkingRegionID);
			if (Notes_Waters()) {
				data.WaterBody = WATER_BODY_LAKE;
			}
		} else {
			success = false;
		}

		remaining = queue->Extract_Min();
		seeded_count++;
	}

	Rect lake(west - ROOM, north - ROOM, east - west + 1 + 2 * ROOM, south - north + 1 + 2 * ROOM);
	lake = Intersect(lake, Rect(0, 0, MapCellStride, MapCellStride));
	// The rocks along a coast may reach further out than that.
	Rect const * const area = (SeedData.Is_Mended() && cell == Cell(0, 0) && !symmetric && !Has_Coasts()) ? &lake : NULL;

	if (success) {
		int const min_keep = (Symmetry_Mode() != RMGSymmetry::Mode::None) ? std::max(25, 75 / RMGSymmetry::Copy_Count(Symmetry_Mode())) : 75;
		if (seeded_count <= min_keep || seeded_count <= spread_count / 4) {
			success = false;
		} else {
			success = true;
			if (cell == Cell(0, 0) && !Is_Symmetry_Active()) {
				success = Build_Shores(WorkingRegionID, area);
			}
			if (success && cell == Cell(0, 0) && !Is_Symmetry_Active()) {
				success = Grow_Region(WorkingRegionID, 1, Rect(0, 0, MAP_CELL_W, MAP_CELL_H), 0, 0, area);
				if (success) {
					if (SeedData.Biome == BIOME_MUTATED) {
						int swamp_count = Pick_Random_UInt(0, 2);

						for (int i = 0; i < swamp_count; i++) {
							Generate_Swamp(cells, seeded_count, nodes, queue);
						}
					}
				}
			}
		}
	}

	delete queue;
	delete[] nodes;

	if (success) {
		SeededWaterAmount += seeded_count;
		cells.Clear();
		return(true);
	}

	Clear_Region_Cells(WorkingRegionID, 0, -1, area);
	return(false);
}


/// <summary>
/// Turns part of a water body into swamp.
/// This routine is used on a mutated map to spoil an otherwise respectable lake. The water is
/// soured out from a seed cell, the transitions along the new shore are tidied, and a little
/// foliage is dropped on top to finish the job.
/// </summary>
/// <param name="cells">The water cells the swamp may claim.</param>
/// <param name="last">The size of the water body, which decides how far the swamp may
/// spread.</param>
/// <param name="nodes">Scratch storage for the spread.</param>
/// <param name="queue">The queue that orders the spread.</param>
void MapGeneratorClass::Generate_Swamp(DynamicVectorClass<Cell> &cells, int last, CellNode *nodes, PriorityQueueClass<CellNode> *queue)
{
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	int const copy_count = RMGSymmetry::Copy_Count(sym);

	Cell swamp_origin = CELL_NONE;
	int tries = 0;

	DebugString("Generating swamp\n");

	while (swamp_origin == CELL_NONE) {
		Cell c = cells[Pick_Random_UInt(0, cells.Count() - 1)];
		if (!Map[c].Is_Tile_Swamp() && (!symmetric || Is_Canonical_Symmetry_Cell(c, sym))) {
			swamp_origin = c;
		}

		tries++;
		if (tries >= 200) {
			break;
		}
	}

	if (swamp_origin == CELL_NONE) {
		return;
	}

	DynamicVectorClass<Cell> swamp_cells;
	swamp_cells.Set_Growth_Step(500);

	int max_spread = std::min(last / 2, 200);
	int min_spread = std::min(last / 8, 50);
	if (symmetric) {
		max_spread = std::max(8, max_spread / copy_count);
		min_spread = std::max(4, std::min(min_spread / copy_count, max_spread));
	}

	int spread_count = Pick_Random_UInt(min_spread, max_spread);
	queue->Clear();

	int marker_index = 1;
	nodes[0].Element = swamp_origin;
	nodes[0].Score = 0;
	queue->Insert(nodes[0]);

	CellNode * node = queue->Extract_Min();
	int spread_step = 0;
	while (spread_step < spread_count && node != NULL) {
		CellClass * cptr = &Map[node->Element];
		cptr->ITType = IsometricTileTypeClass::SwampTile;
		cptr->SubTile = 0;
		swamp_cells.Add(cptr->CellID);

		CellNode * newnode = &nodes[marker_index];
		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir = FacingType(dir + FACING_90)) {
			Cell newcell = Adjacent_Cell(node->Element, dir);
			if (My_In_Radar(newcell)) {
				MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(newcell);
				CellClass * newcellptr = &Map[newcell];
				if (newcellptr->ITType >= IsometricTileTypeClass::WaterSet && newcellptr->ITType < IsometricTileTypeClass::WaterSet + WATER_COUNT) {
					newnode->Element = newcell;
					newnode->Score = Get_Spread_Score(swamp_origin, newcell, spread_step);
					data.SpreadID = WorkingRegionID;
					marker_index++;
					queue->Insert(*newnode++);
				}
			}
		}

		spread_step++;
		node = queue->Extract_Min();
	}

	if (symmetric) {
		int const base_count = swamp_cells.Count();
		for (int s = 0; s < base_count; s++) {
			Cell const sc = swamp_cells[s];
			for (int copy = 1; copy < copy_count; copy++) {
				Cell const tc = Symmetry_Transform(sc, sym, copy);
				if (My_In_Radar(tc) && Map[tc].Is_Tile_With_Water() && Map[tc].ITType != IsometricTileTypeClass::SwampTile) {
					Map[tc].ITType = IsometricTileTypeClass::SwampTile;
					Map[tc].SubTile = 0;
					swamp_cells.Add(tc);
				}
			}
		}
	}

	int i;
	for (i = 0; i < swamp_cells.Count(); i++) {
		Map[swamp_cells[i]].Fixup_LAT();
	}

	DynamicVectorClass<unsigned short> swamp_tiles;

	for (i = 0; i < SWAMP_COUNT - 1; i++) {
		swamp_tiles.Add((unsigned short)(IsometricTileTypeClass::SwampTile + i + 1));
	}

	int patch_count = Pick_Random_UInt(1, 8);
	for (i = 0; i < patch_count; i++) {
		int patch_index = Pick_Random_UInt(0, swamp_tiles.Count() - 1);
		IsometricTileTypeClass * itype = IsometricTileTypes[swamp_tiles[patch_index]];
		int width = itype->Width;
		int height = itype->Height;

		if (sym == RMGSymmetry::Mode::FourWay && width != height) {
			swamp_tiles.Delete_Index(patch_index);
			continue;
		}

		Cell patch_cell = CELL_NONE;
		int patch_tries = 0;
		while (patch_cell == CELL_NONE) {
			Cell base = swamp_cells[Pick_Random_UInt(0, swamp_cells.Count() - 1)];
			patch_cell = base;
			for (int copy = 0; copy < copy_count && patch_cell != CELL_NONE; copy++) {
				Cell const pt = Symmetry_Transform_Footprint(base, width, height, sym, copy);
				for (int y = 0; y < height && patch_cell != CELL_NONE; y++) {
					for (int x = 0; x < width; x++) {
						Cell const c(pt.X + x, pt.Y + y);
						if (!My_In_Radar(c) || Map[c].ITType != IsometricTileTypeClass::SwampTile) {
							patch_cell = CELL_NONE;
							break;
						}
					}
				}
			}

			patch_tries++;
			if (patch_tries >= 200) {
				break;
			}
		}

		if (patch_cell == CELL_NONE) {
			break;
		}

		for (int copy = 0; copy < copy_count; copy++) {
			Cell const pt = Symmetry_Transform_Footprint(patch_cell, width, height, sym, copy);
			for (int y = 0; y < height; y++) {
				char subtile = width * y;
				for (int x = 0; x < width; x++) {
					Cell c(pt.X + x, pt.Y + y);
					Map[c].ITType = (IsometricTileType)swamp_tiles[patch_index];
					Map[c].SubTile = subtile + x;
				}
			}
		}

		swamp_tiles.Delete_Index(patch_index);
	}

	int foliage_count = Pick_Random_UInt(0, 4);
	for (i = 0; i < foliage_count; i++) {
		Cell c = swamp_cells[Pick_Random_UInt(0, swamp_cells.Count() - 1)];
		char terrain_name[8];
		int terrain_index = Pick_Random_UInt(1, 5);
		sprintf(terrain_name, "FONA0%d", terrain_index);
		TerrainType const ttype = TerrainTypeClass::From_Name(terrain_name);
		if (ttype != TERRAIN_NONE) {
			Cell orb[4];
			int const n = Symmetry_Orbit_Cells(c, sym, orb);
			bool const room = Can_Plant_Orbit(orb, n, false);
			for (int k = 0; k < n && room; k++) {
				if (My_In_Radar(orb[k]) && Map[orb[k]].Cell_Terrain(false) == NULL && Map[orb[k]].Overlay == OVERLAY_NONE) {
					new TerrainClass(TerrainTypes[ttype], orb[k]);
				}
			}
		}
	}

	DebugString("Swamp heap size:?? -- Marker Index:%d\n", marker_index);
}


/// <summary>
/// Seeds a frozen lake on an arctic map.
/// This is the tundra counterpart of Seed_Lake. The sheet spreads out from a seed cell until the
/// map's water budget is spent and is then given its edge variants. A lake that cannot be grown
/// to a worthwhile size is abandoned and the ground put back the way it was found.
/// </summary>
/// <param name="cell">The cell to grow the lake from, or Cell(0,0) to let the routine choose
/// one.</param>
/// <returns>bool; Was a lake of usable size seeded?</returns>
bool MapGeneratorClass::Seed_Arctic_Lake(const Cell & cell)
{
	float ratios[BIOME_COUNT] = {
		0.40f,
		0.35f,
		0.35f,
		0.10f,
		0.30f,
		0.42f,
		0.24f,
		0.17f,
	};

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	int const copy_count = RMGSymmetry::Copy_Count(sym);

	int water_value;
	if (SeedData.WaterAmount == 0) {
		water_value = 0;
	} else {
		water_value = (int)(ratios[SeedData.Biome] * (double)LocalWidth * (double)LocalHeight * (double)SeedData.WaterAmount * 0.02 + 100.0);
		if (symmetric) {
			water_value = std::max(100, water_value / copy_count);
		}
	}

	int spread_limit = std::min(water_value - SeededWaterAmount, water_value / RMGSize::Lakes(LocalWidth, LocalHeight));
	IsometricTileType ice1 = IsometricTileTypeClass::Ice1Set;
	if (spread_limit <= 0) {
		return(false);
	}

	CellNode *nodes = new CellNode[RMGSpread::Arctic_Lake_Nodes(spread_limit)];
	PriorityQueueClass<CellNode> *queue = new PriorityQueueClass<CellNode>(std::max((2 * spread_limit) + 2, 100));

	Map.Reset_Iterator();
	CellClass *cptr = Map.Iterate();
	while (cptr != NULL) {
		Set_Cell_Data_Spread(cptr->Fetch_CellID(), 0);
		cptr = Map.Iterate();
	}

	Cell seed_cell;
	if (cell == Cell(0, 0)) {
		int tries = 0;
		while (true) {
			unsigned int x = Pick_Random_UInt(0, Map.PlayRect.Width - 1);
			unsigned int y = Pick_Random_UInt(0, Map.PlayRect.Height - 1);

			seed_cell = Cell(1, Map.PlayRect.Width) + Cell(x, -x) + Cell(y, y);

			tries++;
			if (tries >= 200) {
				delete queue;
				delete[] nodes;
				return(false);
			}

			if (MapRegionClass::CellData::Get_Region(seed_cell) == 0 && Map[seed_cell].Is_Tile_Clear()) {
				break;
			}
		}
	} else {
		seed_cell = cell;
	}

	bool success = true;
	int seeded_count = 0;

	int min_spread_ice = (Symmetry_Mode() != RMGSymmetry::Mode::None) ? std::max(25, 75 / RMGSymmetry::Copy_Count(Symmetry_Mode())) : 75;
	int max_spread = std::max(spread_limit, min_spread_ice + 1);
	double scale = (double)(spread_limit / 6);
	double mean = (double)(spread_limit / 4);

	int spread_count = (int)Sample_Truncated_Normal(mean, scale, (double)min_spread_ice, (double)max_spread);

	queue->Clear();

	int marker_index = 1;
	nodes[0].Element = seed_cell;
	nodes[0].Score = 0.0f;
	Set_Cell_Data_Spread(seed_cell, WorkingRegionID);
	queue->Insert(nodes[0]);

	CellNode *node = queue->Extract_Min();

	DynamicVectorClass<Cell> *ice_cells = new DynamicVectorClass<Cell>();
	ice_cells->Set_Growth_Step(spread_count + 1);

	while (seeded_count < spread_count && node != NULL) {
		Set_Cell_Data_Region(node->Element, WorkingRegionID);

		CellClass *node_cellptr = &Map[node->Element];
		node_cellptr->ITType = ice1;
		node_cellptr->SubTile = 0;
		node_cellptr->IsIceGrowthAllowed = true;
		ice_cells->Add(node_cellptr->Fetch_CellID());

		CellNode *newnode = &nodes[marker_index];
		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir = FacingType(dir + FACING_90)) {
			Cell newcell = Adjacent_Cell(node->Element, dir);

			if (My_In_Radar(newcell)) {

				if (RMGCellData != NULL) {
					MapRegionClass::CellData &data = MapRegionClass::Get_Cell_Data(newcell);
					if (!data.RegionID && data.SpreadID != WorkingRegionID) {
						CellClass *newcellptr = &Map[newcell];
						if (newcellptr->Is_Tile_Clear()) {
							newnode->Element = newcell;
							newnode->Score = Get_Spread_Score(seed_cell, newcell, seeded_count);
							Set_Cell_Data_Spread(newcell, WorkingRegionID);
							marker_index++;
							queue->Insert(*newnode++);
						}
					}
				}
			}
		}

		seeded_count++;
		node = queue->Extract_Min();
	}

	CellNode *remaining = queue->Extract_Min();
	while (remaining != NULL) {
		if (!success) {
			break;
		}

		MapRegionClass::CellData &data = MapRegionClass::Get_Cell_Data(remaining->Element);
		if (data.RegionID || !Map[remaining->Element].Is_Tile_Clear()) {
			success = false;
		} else {
			CellClass *cellptr = &Map[remaining->Element];
			cellptr->ITType = IsometricTileTypeClass::Ice1Set;
			cellptr->SubTile = 0;
			cellptr->IsIceGrowthAllowed = true;
			data.RegionID = WorkingRegionID;
			//ice_cells->Add(cellptr->Fetch_CellID());
			ice_cells->Add(cellptr->CellID);
		}

		remaining = queue->Extract_Min();
		seeded_count++;
	}

	if (!Is_Symmetry_Active()) {
		Seed_Ice(*ice_cells, (IsometricTileType)(IsometricTileTypeClass::Ice1Set + ICE_CRACKED));
		Seed_Ice(*ice_cells, (IsometricTileType)(IsometricTileTypeClass::Ice1Set + ICE_EDGE));
	}

	delete queue;
	delete[] nodes;
	delete ice_cells;

	if (success) {
		SeededWaterAmount += seeded_count;
		return(true);
	}

	Clear_Region_Cells(WorkingRegionID, 0, -1);
	return(false);
}


/// <summary>
/// Scatters an edge variant over a sheet of ice.
/// This routine is run over an ice sheet once it has been laid down, dabbing blotches of one of
/// the ice variants here and there so that the sheet does not read as one flat expanse. It is
/// called once per variant.
/// </summary>
/// <param name="cells">The ice cells that may be painted.</param>
/// <param name="last">The ice variant to paint with.</param>
void MapGeneratorClass::Seed_Ice(DynamicVectorClass<Cell> & cells, IsometricTileType last)
{
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	int const copy_count = RMGSymmetry::Copy_Count(sym);

	double rand_scale = last == IsometricTileTypeClass::Ice1Set + ICE_CRACKED ? ICE_CRACKED - 1 : 1;

	int seed_count = Pick_Random_UInt(0, 15);
	std::vector<int> canon_indices;
	if (symmetric) {
		for (int idx = 0; idx < cells.Count(); idx++) {
			if (Is_Canonical_Symmetry_Cell(cells[idx], sym)) {
				canon_indices.push_back(idx);
			}
		}
	}

	CellNode * nodes = new CellNode[std::max(cells.Count() * 2, 64)];
	PriorityQueueClass<CellNode> * queue = new PriorityQueueClass<CellNode>(std::max(cells.Count() * 2, 64));

	for (int i = cells.Count() - 1; i >= 0; i--) {
		MapRegionClass::Get_Cell_Data(cells[i]).Iced = false;
	}

	while (seed_count > 0) {
		int spread_step = 0;
		int spread_limit = std::max(4, cells.Count() / (20 * copy_count));
		int spread_count = Pick_Random_UInt(3, spread_limit);
		queue->Clear();

		int seed_index = (!canon_indices.empty())
			? canon_indices[Pick_Random_UInt(0, (unsigned int)(canon_indices.size() - 1))]
			: (int)Pick_Random_UInt(0, cells.Count() - 1);
		int node_count = 1;
		Cell seed_cell = cells[seed_index];
		nodes[0].Element = seed_cell;
		nodes[0].Score = 0.0f;

		MapRegionClass::Get_Cell_Data(seed_cell).Iced = true;
		queue->Insert(nodes[0]);

		CellNode * node = queue->Extract_Min();
		while (spread_step < spread_count && node != NULL) {
			Cell orb[4];
			int const n = Symmetry_Orbit_Cells(node->Element, sym, orb);
			for (int k = 0; k < n; k++) {
				if (My_In_Radar(orb[k]) && Map[orb[k]].Is_Tile_Ice()) {
					Map[orb[k]].ITType = (IsometricTileType)last;
					MapRegionClass::Get_Cell_Data(orb[k]).Iced = true;
				}
			}

			CellNode * newnode = &nodes[node_count];
			for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir = FacingType(dir + FACING_90)) {
				Cell newcell = Adjacent_Cell(node->Element, dir);
				if (My_In_Radar(newcell)) {
					CellClass * newcellptr = &Map[newcell];
					MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(newcell);
					if (newcellptr->Is_Tile_Ice() && !data.Iced) {
						newnode->Element = newcell;
						newnode->Score = Get_Ice_Score(seed_cell, newcell, rand_scale);
						data.Iced = true;
						node_count++;
						queue->Insert(*newnode++);
					}
				}
			}

			spread_step++;
			node = queue->Extract_Min();
		}

		seed_count--;
	}

	delete[] nodes;

	delete queue;
}


/// <summary>
/// Scores a candidate cell for a spreading patch of ice.
/// This is the ice counterpart of Get_Spread_Score. Ground near the seed is claimed first, and
/// the weight given to the random term decides how ragged the edge of the patch turns out.
/// </summary>
/// <param name="cell1">The cell the patch is spreading from.</param>
/// <param name="cell2">The candidate cell being scored.</param>
/// <param name="random_range">How much randomness to allow into the score.</param>
/// <returns>Returns with the candidate's priority. Lower is claimed first.</returns>
double MapGeneratorClass::Get_Ice_Score(const Cell & cell1, const Cell & cell2, double random_range) const
{
	int x = cell1.X - cell2.X;
	int y = cell1.Y - cell2.Y;
	double dist = std::sqrt(x * x + y * y);
	return(RMG_RANDOM_DOUBLE(random_range) + dist);
}


/// <summary>
/// Fetches how much water this map is meant to hold.
/// The figure follows from the water setting the player chose, the biome, and the size of the
/// playable area. The seeding routines treat it as a budget and stop once they have spent it.
/// </summary>
/// <returns>Returns with the wanted number of water cells, or zero for a map that is to have no
/// water at all.</returns>
int MapGeneratorClass::Get_Target_Water_Amount(void)
{
	float ratios[BIOME_COUNT] = {
		0.40,
		0.35,
		0.35,
		0.10,
		0.30,
		0.42,
		0.24,
		0.17,
	};

	if (SeedData.WaterAmount == 0) {
		return(0);
	}
	return(ratios[SeedData.Biome] * 0.02 * SeedData.WaterAmount * LocalWidth * LocalHeight + 100.0);
}


/// <summary>
/// Scores a candidate cell for a spreading water body.
/// The flood fill takes the lowest scoring candidate first, so ground near the seed is claimed
/// first while a dose of randomness keeps the resulting shore from coming out round. The score
/// also eases off as the spread wears on, which lets the shape reach further out than it
/// otherwise would.
/// </summary>
/// <param name="cell1">The cell the body is spreading from.</param>
/// <param name="cell2">The candidate cell being scored.</param>
/// <param name="spread_step">How far along the spread already is.</param>
/// <returns>Returns with the candidate's priority. Lower is claimed first.</returns>
double MapGeneratorClass::Get_Spread_Score(const Cell & cell1, const Cell & cell2, int spread_step) const
{
	static const float scale = 0.5;
	static const float _random_range = 10.0f;
	static const float _step_weight = 0.02f;

	int x = cell1.X - cell2.X;
	int y = cell1.Y - cell2.Y;
	float dist = std::sqrt(x * x + y * y);

	float random_value = _random_range * (float)Random_Fraction();
	float step_term = (spread_step * _step_weight);
	float dist_term = (dist * scale);

	return(random_value + dist_term - step_term);
}


/// <summary>
/// Draws a wandering river of water tiles across the map, perturbing the heading
/// and brush width at each step, occasionally spawning a branch or a waterfall.
/// On success the painted region is converted into proper water regions and, for
/// elevation-4 maps, an optional raised lake edge is built. This is the temperate
/// sibling of Seed_Arctic_River.
/// </summary>
/// <param name="cell">Seed cell, or Cell(0, 0) to pick a random edge seed.</param>
/// <param name="start_angle">Initial heading angle in radians (used when cell is given).</param>
/// <param name="is_branch">True when invoked recursively as a branch sub-call.</param>
/// <returns>True if enough water was painted, false otherwise.</returns>
/// <remarks>On a map with coasts MapGeneratorClass::Waters settles the edge the river starts from and
/// whether it is dry. A dry one has no falls, no lake at its head, and keeps away from other water. One drawn
/// from the sea has no falls either.</remarks>
bool MapGeneratorClass::Seed_River(const Cell & cell, double start_angle, bool is_branch)
{
	bool orig_subcall = is_branch;
	bool success = true;
	int waterfall_count = 0;
	bool const is_dry = Uses_River_Beds() && Waters.IsDry;

	// A fall lifts all the water before it by a cliff, so a river from the sea has none, nor has one that begins at a mountain's.
	bool const can_fall = PlaceWaterfall && !is_dry && !(Has_Coasts() && (cell != Cell(0, 0) || Waters.Is_River_From_Sea()));

	Cell seed_cell;
	double angle;

	if (cell == Cell(0, 0)) {
		Cell corner(1, Map.PlayRect.Width);
		Cell far_corner = corner + Cell(Map.PlayRect.Width, -Map.PlayRect.Width) + Cell(Map.PlayRect.Height, Map.PlayRect.Height) + Cell(-2, 0);

		int dir4 = (int)Pick_Random_UInt(0, 3);
		int x = (int)Pick_Random_UInt(0, Map.PlayRect.Width - 1);
		int y = (int)Pick_Random_UInt(0, Map.PlayRect.Height - 1);
		if (Has_Coasts() && Waters.RiverEdge != RMGCoast::NO_TILE) {
			dir4 = Waters.RiverEdge;
			// The river of a coast opens towards the middle of its edge, so that it does not leave the map at once.
			x = Map.PlayRect.Width / 4 + x / 2;
			y = Map.PlayRect.Height / 4 + y / 2;
		}

		Cell candidates[4];
		candidates[0] = corner + Cell(x, -x);
		candidates[1] = far_corner - Cell(y, y);
		candidates[2] = far_corner - Cell(x, -x);
		candidates[3] = corner + Cell(y, y);

		double base_angle = DEG_TO_RAD(315) - (double)dir4 * M_PI_2;

		seed_cell = candidates[dir4];
		angle = Sample_Truncated_Normal(base_angle, DEG_TO_RAD(30),
				base_angle - M_PI_4, base_angle + M_PI_4);
	} else {
		seed_cell = cell;
		angle = start_angle;
	}

	if (!My_In_Radar(seed_cell)) {
		return(false);
	}

	int seeded_count = 0;
	int inside_count = 0;		// of them inside the playable area

	double width_d = (double)SeedData.WaterAmount * 0.07;
	if (1.0 > width_d) {
		width_d = 1.0;
	}
	int width_top = (int)width_d;
	double width = (double)Pick_Random_UInt(1, width_top);
	int half = (int)width / 2;
	double width_hi = (double)half + width;
	double width_lo = width - (double)half;

	int length = (int)Pick_Random_UInt(35, 125);

	double cur_angle = angle;
	double cur_x = (double)seed_cell.X + 0.5;
	double cur_y = (double)seed_cell.Y + 0.5;
	double angle_hi = angle + M_PI_2;
	double angle_lo = angle - M_PI_2;

	double const stop_chance = 0.005 / RMGSize::River_Stretch(LocalWidth, LocalHeight);
	double const branch_chance = 0.01 / RMGSize::River_Stretch(LocalWidth, LocalHeight);
	double stop_roll = 1.0;
	while (My_In_Radar(Cell((int)cur_x, (int)cur_y)) && success) {

		if (is_dry && Is_Other_Region_Near(Cell((int)cur_x, (int)cur_y), WorkingRegionID, (int)width / 2 + 4)) {
			break;
		}

		double step_y = std::cos(cur_angle);
		double step_x = std::sin(cur_angle);

		int span = (int)(width + 0.5);
		bool x_run = true;
		bool y_run = true;
		bool any_x = true;
		bool any_y = true;

		double offset_x = (double)(span - 1) * step_x * 0.5;
		double px = cur_x - offset_x;
		double offset_y = (double)(span - 1) * step_y * 0.5;
		double py = cur_y - offset_y;

		if (span > 0) {
			int i = span;
			Cell pcell;
			while (true) {
				if (My_In_Radar(Cell((int)px, (int)py))) {
					pcell = Cell((int)px, (int)py);
					if (Get_Cell_Data_Region(pcell) == 0
							&& Map[pcell].Is_Tile_Clear()
							|| Get_Cell_Data_Region(pcell) == WorkingRegionID) {

						Set_Cell_Data_Region(pcell, WorkingRegionID);
						if (Notes_Waters() && MapRegionClass::Get_Cell_Data(pcell).WaterBody == WATER_BODY_NONE) {
							MapRegionClass::Get_Cell_Data(pcell).WaterBody = WATER_BODY_RIVER;
						}
						CellClass * cellptr = &Map[Cell((int)px, (int)py)];
						int tile_index = Pick_Random_UInt(0, 5);
						cellptr->ITType = (IsometricTileType)(IsometricTileTypeClass::WaterSet + tile_index);
						int subtile = Pick_Random_UInt(0, 3);
						cellptr->SubTile = subtile;
					} else {
						success = false;
					}
				}

				if ((unsigned int)(int)(px + step_x) != (unsigned int)(int)px) {
					x_run = false;
					any_x = false;
				} else {
					x_run = any_x;
				}
				if ((unsigned int)(int)(py + step_y) != (unsigned int)(int)py) {
					any_y = false;
				}

				px += step_x;
				py += step_y;
				i--;
				if (i == 0) {
					y_run = any_y;
					break;
				}
			}
		}

		if (fabs(step_y) > fabs(step_x)) {
			y_run = false;
		} else {
			x_run = false;
		}

		if (!is_branch && (x_run || y_run) && waterfall_count < 1
				&& (double)abs((int)(cur_angle - angle)) < M_PI_4) {

			if (can_fall) {
				if (seeded_count > length) {
					int type;
					if (x_run) {
						type = (step_y > 0.0) ? 2 : 6;
					} else {
						type = (step_x > 0.0) ? 0 : 4;
					}

					bool placed = false;
					Cell from((int)(px - step_x), (int)(py - step_y));
					Cell to((int)(cur_x - offset_x), (int)(cur_y - offset_y));
					Place_Waterfall(WorkingRegionID, to, from, type, placed, cur_x, cur_y);
					if (placed) {
						WorkingRegionID++;
						waterfall_count++;
					}
				}
			}
		}

		cur_x += step_y;
		cur_y -= step_x;

		if (Random_Fraction() < branch_chance) {
			if (success) {
				if (!is_branch && waterfall_count == 0) {
					is_branch = true;
					double branch_base = cur_angle + M_PI_2;
					double branch_angle = Sample_Truncated_Normal(branch_base, DEG_TO_RAD(30),
							cur_angle + DEG_TO_RAD(30), cur_angle + DEG_TO_RAD(150));

					Cell branch_cell((int)px, (int)py);
					success = Seed_River(branch_cell, branch_angle, true);
				}
			}
		}

		if (seeded_count > 5) {
			double delta_angle = Sample_Truncated_Normal(0.0, DEG_TO_RAD(18),
					angle_lo - cur_angle, angle_hi - cur_angle);
			cur_angle += delta_angle;
		}

		if (half > 0) {
			double delta_width = Sample_Truncated_Normal(0.0, 0.5,
					width_lo - width, width_hi - width);
			width += delta_width;
		}

		stop_roll = Random_Fraction();
		if (is_dry) {
			stop_roll = 1.0;
		}
		seeded_count++;
		inside_count += RMG_Is_Beyond_Edge(Cell((int)cur_x, (int)cur_y)) ? 0 : 1;
		if (stop_roll < stop_chance) {
			break;
		}
	}

	// A river has to cross the playable area, not the land beyond its edge.
	if ((orig_subcall ? seeded_count : inside_count) < 40) {
		success = false;
	}

	if (stop_roll < stop_chance) {
		if (My_In_Radar(Cell((int)cur_x, (int)cur_y)) && success) {
			if (!Seed_Lake(Cell((int)cur_x, (int)cur_y))) {
				success = false;
			}
		}
	}

	bool const symmetric = Is_Symmetry_Active();
	if (!orig_subcall && success && !symmetric) {
		success = Build_Shores(WorkingRegionID);
		if (success && is_dry) {
			Mark_Dry_River(WorkingRegionID);
			if (SeaRegionID != 0) {
				// One region from here on, so that the ground by the sea stays as low as that by the river.
				Map.Reset_Iterator();
				for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
					if (Get_Cell_Data_Region(cptr->CellID) == SeaRegionID) {
						Set_Cell_Data_Region(cptr->CellID, WorkingRegionID);
					}
				}
				SeaRegionID = 0;
			}
		}
	}

	bool raised = false;

	if (waterfall_count == 0 && success && CellHeight == 4 && !orig_subcall && !symmetric) {

		if (Random_Fraction() < (SeedData.Biome == BIOME_PACIFICNW ? 0.9 : 0.7) && SeedData.Biome != BIOME_TUNDRA) {

			raised = Raise_Land_Round_Water(WorkingRegionID, seed_cell);
			success = raised;
		}
	}

	if (!orig_subcall && success && waterfall_count == 0 && !symmetric) {
		if (!raised) {
			success = Grow_Region(WorkingRegionID, 2, Rect(0, 0, MAP_CELL_W, MAP_CELL_H), 0, 0);
		}
	} else if (waterfall_count > 0) {
		if (success) {
			success = Grow_Region(WorkingRegionID, 2, Rect(0, 0, MAP_CELL_W, MAP_CELL_H), 1, CellHeight);
		}
	}

	if (success) {
		if (raised) {
			CellHeight += 4;
		}
		SeededWaterAmount += seeded_count;
		return(true);
	}

	Clear_Region_Cells(WorkingRegionID, 0, -1);

	if (waterfall_count > 0) {
		Clear_Region_Cells(WorkingRegionID - 1, 0, -1);
	}

	return(false);
}


/// <summary>
/// Draws a wandering "river of ice" polyline of Ice1Set tiles across the map.
/// Each step perturbs the heading and length, occasionally recurses to spawn a
/// branch, and finally scatters ice-edge variants via Seed_Ice. This is the
/// arctic sibling of Seed_River.
/// </summary>
/// <param name="cell">Seed cell, or Cell(0, 0) to pick a random edge seed.</param>
/// <param name="start_angle">Initial heading angle in radians (used when cell is given).</param>
/// <returns>True if enough ice was painted, false otherwise.</returns>
bool MapGeneratorClass::Seed_Arctic_River(const Cell & cell, double start_angle)
{
	bool success = true;

	Cell seed_cell;
	double angle;

	if (cell == Cell(0, 0)) {
		Cell corner(1, Map.PlayRect.Width);
		Cell far_corner = corner + Cell(Map.PlayRect.Width, -Map.PlayRect.Width) + Cell(Map.PlayRect.Height, Map.PlayRect.Height) + Cell(-2, 0);

		int dir4 = (int)Pick_Random_UInt(0, 3);
		int x = (int)Pick_Random_UInt(0, Map.PlayRect.Width - 1);
		int y = (int)Pick_Random_UInt(0, Map.PlayRect.Height - 1);

		Cell candidates[4];
		candidates[0] = corner + Cell(x, -x);
		candidates[1] = far_corner - Cell(y, y);
		candidates[2] = far_corner - Cell(x, -x);
		candidates[3] = corner + Cell(y, y);

		double base_angle = DEG_TO_RAD(315) - (double)dir4 * M_PI_2;

		seed_cell = candidates[dir4];
		angle = Sample_Truncated_Normal(base_angle, DEG_TO_RAD(60),
				base_angle - M_PI_2, base_angle + M_PI_2);
	} else {
		seed_cell = cell;
		angle = start_angle;
	}

	if (!My_In_Radar(seed_cell)) {
		return(false);
	}

	int seeded_count = 0;

	double length_d = (double)SeedData.WaterAmount * 0.09;
	if (4.0 > length_d) {
		length_d = 4.0;
	}
	int length_top = (int)length_d;
	double length = (double)Pick_Random_UInt(3, length_top);
	int half = (int)length / 2;

	double cur_angle = angle;
	double length_hi = length + (double)half;
	double length_lo = length - (double)half;
	double cur_x = (double)seed_cell.X + 0.5;
	double cur_y = (double)seed_cell.Y + 0.5;
	double angle_hi = angle + M_PI_2;
	double angle_lo = angle - M_PI_2;

	double const stop_chance = 0.005 / RMGSize::River_Stretch(LocalWidth, LocalHeight);
	double const branch_chance = 0.01 / RMGSize::River_Stretch(LocalWidth, LocalHeight);
	double stop_roll = 1.0;

	DynamicVectorClass<Cell> *ice_cells = new DynamicVectorClass<Cell>();
	ice_cells->Set_Growth_Step(5000);

	while (My_In_Radar(Cell((int)cur_x, (int)cur_y)) && success) {

		double step_y = std::cos(cur_angle);
		double step_x = std::sin(cur_angle);

		int span = (int)(length + 0.5);
		double px = cur_x - step_x * (double)(span - 1) * 0.5;
		double py = cur_y - step_y * (double)(span - 1) * 0.5;

		for (int i = span; i > 0; i--) {
			if (My_In_Radar(Cell((int)px, (int)py))) {
				if (RMGCellData != NULL) {
					MapRegionClass::Get_Cell_Data(Cell((int)px, (int)py)).RegionID = WorkingRegionID;
				}

				CellClass *cellptr = &Map[Cell((int)px, (int)py)];
				Cell id = cellptr->CellID;
				cellptr->ITType = IsometricTileTypeClass::Ice1Set;
				cellptr->SubTile = 0;
				ice_cells->Add(id);
			}

			px += step_x;
			py += step_y;
		}

		cur_x += step_y;
		cur_y -= step_x;

		if (Random_Fraction() < branch_chance) {
			double branch_base = cur_angle + M_PI_2;
			double branch_angle = Sample_Truncated_Normal(branch_base, DEG_TO_RAD(30),
					cur_angle + DEG_TO_RAD(30), cur_angle + DEG_TO_RAD(150));

			Cell branch_cell((int)px, (int)py);
			success = Seed_Arctic_River(branch_cell, branch_angle);
		}

		double delta_angle = Sample_Truncated_Normal(0.0, DEG_TO_RAD(18),
				angle_lo - cur_angle, angle_hi - cur_angle);
		cur_angle += delta_angle;

		if (half > 0) {
			double delta_len = Sample_Truncated_Normal(0.0, 0.5,
					length_lo - length, length_hi - length);
			length += delta_len;
		}

		stop_roll = Random_Fraction();
		seeded_count++;
		if (stop_roll < stop_chance) {
			break;
		}
	}

	if (seeded_count < 40) {
		success = false;
	}

	if (stop_roll < stop_chance) {
		if (My_In_Radar(Cell((int)cur_x, (int)cur_y)) && success) {
			Seed_Arctic_Lake(Cell((int)cur_x, (int)cur_y));
		}
	}

	if (success && !Is_Symmetry_Active()) {
		Seed_Ice(*ice_cells, (IsometricTileType)(IsometricTileTypeClass::Ice1Set + ICE_CRACKED));
		Seed_Ice(*ice_cells, (IsometricTileType)(IsometricTileTypeClass::Ice1Set + ICE_EDGE));
	}

	delete ice_cells;

	if (success) {
		SeededWaterAmount += seeded_count;
		return(true);
	}

	Clear_Region_Cells(WorkingRegionID, 0, -1);
	return(false);
}


/// <summary>
/// Levels a region to a single height.
/// Every cell the region owns is forced to the height given, which is how the generator makes a
/// plateau or a basin out of ground that was grown at whatever height it happened to find.
/// </summary>
/// <param name="id">The region to level.</param>
/// <param name="cell_height">The height every one of its cells takes.</param>
void MapGeneratorClass::Set_Height_Of_ID(int id, char cell_height)
{
	Map.Reset_Iterator();
	CellClass *cptr = Map.Iterate();
	while (cptr != NULL) {
		int rid = Get_Cell_Data_Region(cptr->Fetch_CellID());
		if (rid == id) {
			cptr->Height = cell_height;
		}
		cptr = Map.Iterate();
	}
}


/// <summary>
/// Raises the terrain belonging to one region.
/// This routine lifts a region bodily, so that the ground it owns keeps whatever shape it was
/// grown with while rising above its neighbors.
/// </summary>
/// <param name="id">The region to raise.</param>
/// <param name="cell_height">The amount each of its cells is to rise by.</param>
void MapGeneratorClass::Increase_Height_Of_ID(int id, char cell_height)
{
	Map.Reset_Iterator();
	CellClass *cptr = Map.Iterate();
	while (cptr != NULL) {
		int rid = Get_Cell_Data_Region(cptr->Fetch_CellID());
		if (rid == id) {
			cptr->Height += cell_height;
		}
		cptr = Map.Iterate();
	}
}


/// <summary>
/// Places a waterfall where a river spills off a shelf.
/// This routine is used by the river seeding to carry water down a change in height. The ground
/// beyond the drop is examined for room; if there is any, it is painted with water, raised into
/// a shelf of its own, and dressed with the waterfall tiles for the heading given. When there is
/// no room the terrain is left exactly as it was found and the river must go elsewhere.
/// </summary>
/// <param name="region_id">The region the painted spillway cells are given to.</param>
/// <param name="cell1">One end of the river edge the waterfall hangs from.</param>
/// <param name="cell2">The other end of that river edge.</param>
/// <param name="direction">The cardinal heading the water falls toward -- 0 north, 2 east,
/// 4 south, 6 west.</param>
/// <param name="placed">Set to whether the waterfall went in. Mirrors the return value.</param>
/// <param name="head_x">The river head X, carried past the waterfall on success.</param>
/// <param name="head_y">The river head Y, carried past the waterfall on success.</param>
/// <returns>bool; Was the waterfall placed?</returns>
bool MapGeneratorClass::Place_Waterfall(int region_id, Cell const & cell1, Cell const & cell2, int direction, bool & placed, double & head_x, double & head_y)
{
	placed = false;

	int pre_x = 0;
	int pre_y = 0;
	int pre_w = 0;
	int pre_h = 0;

	int seed_x = 0;
	int seed_y = 0;
	int seed_w = 0;
	int seed_h = 0;

	int patch_x = 0;
	int patch_y = 0;
	int patch_w = 0;
	int patch_h = 0;

	Rect bounds_rect(0, 0, 0, 0);
	Cell center(0, 0);

	switch (direction) {
		case FACING_N: {
			int dx = cell2.X - cell1.X;
			int width = dx + 1;
			pre_x = cell1.X - 2;
			pre_y = cell1.Y - 12;
			pre_w = dx + 5;
			pre_h = 12;

			seed_x = cell1.X;
			seed_y = cell1.Y - 4;
			seed_w = width;
			seed_h = 4;

			patch_x = cell1.X;
			patch_y = cell1.Y - 12;
			patch_w = width;
			patch_h = 8;

			bounds_rect = Rect(0, seed_y, MAP_CELL_W, MAP_CELL_H - seed_y);
			center = Cell(cell1.X, seed_y);
			break;
		}
		case FACING_S: {
			int dx = cell1.X - cell2.X;
			int width = dx + 1;
			pre_x = cell2.X - 2;
			pre_y = cell2.Y + 1;
			pre_w = dx + 5;
			pre_h = 12;

			seed_x = cell2.X;
			seed_y = cell2.Y + 1;
			seed_w = width;
			seed_h = 4;

			patch_x = cell2.X;
			patch_y = cell2.Y + 5;
			patch_w = width;
			patch_h = 8;

			bounds_rect = Rect(0, 0, MAP_CELL_W, patch_y - 1);
			center = Cell(cell2.X, cell2.Y + 1);
			break;
		}
		case FACING_E: {
			int dy = cell2.Y - cell1.Y;
			int width = dy + 1;
			pre_x = cell1.X + 1;
			pre_y = cell1.Y - 2;
			pre_w = 12;
			pre_h = dy + 5;

			seed_x = cell1.X + 1;
			seed_y = cell1.Y;
			seed_w = 4;
			seed_h = width;

			patch_x = cell1.X + 5;
			patch_y = cell1.Y;
			patch_w = 8;
			patch_h = width;

			bounds_rect = Rect(0, 0, patch_x - 1, MAP_CELL_H);
			center = Cell(cell1.X + 5, cell1.Y);
			break;
		}
		case FACING_W: {
			int dy = cell1.Y - cell2.Y;
			int width = dy + 1;
			pre_x = cell2.X - 12;
			pre_y = cell2.Y - 2;
			pre_w = 12;
			pre_h = dy + 5;

			seed_x = cell2.X - 4;
			seed_y = cell2.Y;
			seed_w = 4;
			seed_h = width;

			patch_x = cell2.X - 12;
			patch_y = cell2.Y;
			patch_w = 8;
			patch_h = width;

			bounds_rect = Rect(seed_x, 0, MAP_CELL_W - seed_x, MAP_CELL_H);
			center = Cell(seed_x, cell2.Y);
			break;
		}
		default:
			break;
	}

	int yy;
	int xx;

	for (yy = pre_y; yy < pre_y + pre_h; yy++) {
		for (xx = pre_x; xx < pre_x + pre_w; xx++) {
			if (My_In_Radar(Cell(xx, yy))) {
				if (Get_Cell_Data_Region(Cell(xx, yy)) != 0) {
					return(true);
				}

				if (!Map[Cell(xx, yy)].Is_Tile_Clear()) {
					return(true);
				}
			}
		}
	}

	for (yy = seed_y; yy < seed_y + seed_h; yy++) {
		for (xx = seed_x; xx < seed_x + seed_w; xx++) {
			if (My_In_Radar(Cell(xx, yy))) {
				int tile_index = Pick_Random_UInt(0, 5);
				Map[Cell(xx, yy)].ITType = (IsometricTileType)(IsometricTileTypeClass::WaterSet + tile_index);

				int subtile = Pick_Random_UInt(0, 3);
				Map[Cell(xx, yy)].SubTile = subtile;

				Set_Cell_Data_Region(Cell(xx, yy), region_id);
			}
		}
	}

	bool success = Grow_Water_Region(WorkingRegionID, 0.003f, bounds_rect, center, false);
	if (success) {
		success = Map.Build_All_Shores(WorkingRegionID);
		if (success) {
			success = Grow_Region(WorkingRegionID, 2, bounds_rect, 0, 0);
			if (success) {
				int region = WorkingRegionID;
				Map.Reset_Iterator();
				CellClass * cptr = Map.Iterate();
				while (cptr != NULL) {
					Cell c = cptr->CellID;
					int other_region = Get_Cell_Data_Region(c);
					if (other_region == region) {
						cptr->Height += 4;
					}
					cptr = Map.Iterate();
				}

				for (yy = patch_y; yy < patch_y + patch_h; yy++) {
					for (xx = patch_x; xx < patch_x + patch_w; xx++) {
						if (My_In_Radar(Cell(xx, yy))) {
							int tile_index = Pick_Random_UInt(0, 5);
							Map[Cell(xx, yy)].ITType = (IsometricTileType)(IsometricTileTypeClass::WaterSet + tile_index);

							int subtile = Pick_Random_UInt(0, 3);
							Map[Cell(xx, yy)].SubTile = subtile;

							Set_Cell_Data_Region(Cell(xx, yy), region_id);
						}
					}
				}

				bool place_ok = true;
				IsometricTileType tile = ISOTILE_CLEAR;

				switch (direction) {
					case FACING_E: {
						Cell base(patch_x, patch_y + patch_h);
						int height = Map[base + Cell(2, 0)].Height;

						Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallEast];
						Map.Set_Cursor_Pos(base);
						Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);

						Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallEast + WATERFALL_EAST_COUNT - 1];
						Map.Set_Cursor_Pos(base - Cell(0, patch_h + 2));
						Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);

						Cell top = base + Cell(0, 2);
						Cell bottom = base - Cell(0, patch_h + 3);

						if (My_In_Radar(top)) {
							Map[top].ITType = ISOTILE_NONE;
							Map[top].Height += 4;
							Map[top].SubTile = 0;
							Set_Cell_Data_Region(top, WorkingRegionID);
						}

						if (My_In_Radar(bottom)) {
							Map[bottom].ITType = ISOTILE_NONE;
							Map[bottom].Height += 4;
							Map[bottom].SubTile = 0;
							Set_Cell_Data_Region(bottom, WorkingRegionID);
						}

						int seg = 0;
						int remaining = patch_h;
						while (seg < patch_h) {
							if (remaining % 2) {
								Map.Set_Cursor_Pos(base - Cell(0, seg + 1));
								Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallEast + 1];
								seg++;
								remaining--;
							} else {
								Map.Set_Cursor_Pos(base - Cell(0, seg + 2));
								Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallEast + 2];
								seg += 2;
								remaining -= 2;
							}
							Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);
						}
						break;
					}

					case FACING_W: {
						Cell base(seed_x - 2, patch_y + patch_h);
						int height = Map[base - Cell(2, 0)].Height;

						Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallWest];
						Map.Set_Cursor_Pos(base);
						Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);

						Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallWest + WATERFALL_WEST_COUNT - 1];
						Map.Set_Cursor_Pos(base - Cell(0, patch_h + 2));
						Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);

						Map[base - Cell(0, 1)].ITType = ISOTILE_NONE;
						Map[base + Cell(0, patch_w + 2)].ITType = ISOTILE_NONE;

						for (int i = 0; i < patch_h + 2; i++) {
							Map[base - Cell(0, i)].Height -= 4;
						}

						Cell top = base + Cell(1, 2);
						Cell bottom = base - Cell(-1, patch_h + 3);

						if (My_In_Radar(top)) {
							Map[top].ITType = ISOTILE_NONE;
							Map[top].Height += 4;
							Map[top].SubTile = 0;
							Set_Cell_Data_Region(top, WorkingRegionID);
						}

						if (My_In_Radar(bottom)) {
							Map[bottom].ITType = ISOTILE_NONE;
							Map[bottom].Height += 4;
							Map[bottom].SubTile = 0;
							Set_Cell_Data_Region(bottom, WorkingRegionID);
						}

						int seg = 0;
						int remaining = patch_h;
						while (seg < patch_h) {
							if (remaining % 2) {
								Map.Set_Cursor_Pos(base - Cell(-1, seg + 1));
								Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallWest + 1];
								seg++;
								remaining--;
							} else {
								Map.Set_Cursor_Pos(base - Cell(-1, seg + 2));
								Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallWest + 2];
								seg += 2;
								remaining -= 2;
							}
							Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);
						}
						break;
					}

					case FACING_S: {
						Cell base(patch_x - 2, patch_y);
						int height = Map[base + Cell(0, 2)].Height;

						Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallSouth];
						Map.Set_Cursor_Pos(base);
						Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);

						Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallSouth + WATERFALL_SOUTH_COUNT - 1];
						Map.Set_Cursor_Pos(base + Cell(patch_w + 2, 0));
						Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);

						Cell left = base - Cell(1, 0);
						Cell right = base + Cell(patch_w + 4, 0);

						if (My_In_Radar(left)) {
							Map[left].ITType = ISOTILE_NONE;
							Map[left].Height += 4;
							Map[left].SubTile = 0;
							Set_Cell_Data_Region(left, WorkingRegionID);
						}

						if (My_In_Radar(right)) {
							Map[right].ITType = ISOTILE_NONE;
							Map[right].Height += 4;
							Map[right].SubTile = 0;
							Set_Cell_Data_Region(right, WorkingRegionID);
						}

						int seg = 0;
						int remaining = patch_w;
						while (seg < patch_w) {
							if (remaining % 2) {
								Map.Set_Cursor_Pos(base + Cell(seg + 2, 0));
								Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallSouth + 1];
								seg++;
								remaining--;
							} else {
								Map.Set_Cursor_Pos(base + Cell(seg + 2, 0));
								Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallSouth + 2];
								seg += 2;
								remaining -= 2;
							}
							Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);
						}
						break;
					}

					case FACING_N: {
						Cell base(seed_x - 2, seed_y - 2);
						int height = Map[base - Cell(0, 2)].Height;

						Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallNorth];
						Map.Set_Cursor_Pos(base);
						Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);

						Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallNorth + WATERFALL_NORTH_COUNT - 1];
						Map.Set_Cursor_Pos(base + Cell(patch_w + 2, 0));
						Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);

						Map[base + Cell(1, 0)].ITType = ISOTILE_NONE;
						Map[base + Cell(patch_w + 2, 0)].ITType = ISOTILE_NONE;

						for (int i = 0; i < patch_w + 2; i++) {
							Map[base + Cell(i + 1, 0)].Height -= 4;
						}

						Cell left = base + Cell(-1, 1);
						Cell right = base + Cell(patch_w + 4, 1);

						if (My_In_Radar(left)) {
							Map[left].ITType = ISOTILE_NONE;
							Map[left].Height += 4;
							Map[left].SubTile = 0;
							Set_Cell_Data_Region(left, WorkingRegionID);
						}

						if (My_In_Radar(right)) {
							Map[right].ITType = ISOTILE_NONE;
							Map[right].Height += 4;
							Map[right].SubTile = 0;
							Set_Cell_Data_Region(right, WorkingRegionID);
						}

						int seg = 0;
						int remaining = patch_w;
						while (seg < patch_w) {
							int column = seg + 2;
							if (remaining % 2) {
								Map.Set_Cursor_Pos(base + Cell(column, 1));
								Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallNorth + 1];
								seg++;
								remaining--;
							} else {
								Map.Set_Cursor_Pos(base + Cell(column, 1));
								Map.PendingObject = IsometricTileTypes[IsometricTileTypeClass::WaterfallNorth + 2];
								seg += 2;
								remaining -= 2;
							}
							Map.Pick_Random_Tile_Variant(tile, ISOTILE_NONE + 1, height, WorkingRegionID, place_ok);
						}
						break;
					}

					default:
						break;
				}
			}
		}
	}

	int x_offsets[4] = { 0, 12, 0, -12 };
	int y_offsets[4] = { -12, 0, 12, 0 };

	if (success) {
		int index = direction / 2;
		head_x += (double)x_offsets[index];
		head_y += (double)y_offsets[index];
	}

	placed = success;
	return(success);
}


/// <summary>
/// Assigns a cell to a region.
/// This routine is the generator's shorthand for the region data hanging off each cell.
/// </summary>
void MapGeneratorClass::Set_Cell_Data_Region(Cell const &cell, int region_id)
{
	MapRegionClass::CellData::Set_Region(cell, region_id);
}


/// <summary>
/// Fetches the region a cell belongs to.
/// This routine is the generator's shorthand for the region data hanging off each cell.
/// </summary>
int MapGeneratorClass::Get_Cell_Data_Region(Cell const &cell)
{
	return(MapRegionClass::CellData::Get_Region(cell));
}


/// <summary>
/// Marks a cell as reached by the spread currently running.
/// This routine is the generator's shorthand for the region data hanging off each cell.
/// </summary>
void MapGeneratorClass::Set_Cell_Data_Spread(Cell const &cell, int patch_id)
{
	MapRegionClass::CellData::Set_Spread(cell, patch_id);
}


/// <summary>
/// Fetches the id of the spread that last reached a cell.
/// This routine is the generator's shorthand for the region data hanging off each cell.
/// </summary>
int MapGeneratorClass::Get_Cell_Data_Spread(Cell const &cell)
{
	return(MapRegionClass::CellData::Get_Spread(cell));
}


/// <summary>
/// Grows a region outward into the ground around it.
/// The region spreads from its own border, claiming unowned clear ground that lies within the
/// bounding rectangle, and gives up the moment it runs into ground another region already owns.
/// This routine is how the generator turns a seed into a region of usable size.
/// </summary>
/// <param name="id">The region to grow.</param>
/// <param name="rings">How far out from its border the region may spread.</param>
/// <param name="rect">The area the region is confined to.</param>
/// <param name="set_height">Should the claimed ground be flattened to the given height, taking
/// over the preceding region and any water it meets along the way?</param>
/// <param name="height">The height given to newly claimed ground.</param>
/// <param name="area">Where to look for the region's border, NULL for the whole grid.</param>
/// <returns>bool; Did the region grow without running into a neighbor?</returns>
bool MapGeneratorClass::Grow_Region(int id, int rings, Rect rect, char set_height, char height, Rect const * area)
{
	DynamicVectorClass<Cell> * cells = Build_Region_Border_Cell_List(id, area);

	DynamicVectorClass<Cell> * ncells;
	for (int i = 0; i < rings; i++) {
		ncells = new DynamicVectorClass<Cell>;
		ncells->Set_Growth_Step(3 * cells->Count());

		for (int j = 0; j < cells->Count(); j++) {
			for (int dir = 0; dir < FACING_COUNT; dir++) {
				Cell ncell = Adjacent_Cell((*cells)[j], (FacingType)dir);
				if (My_In_Radar(ncell) && rect.Is_Point_Within(Point2D(ncell.X, ncell.Y))) {
					MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(ncell);
					int rid = data.RegionID;
					bool reclaim = set_height && rid == id - 1;
					CellClass * cptr = &Map[ncell];
					if ((rid == 0 || reclaim) && (cptr->Is_Tile_Clear() || (reclaim && cptr->Is_Tile_With_Water()))) {
						ncells->Add(ncell);
						data.RegionID = id;
						if (set_height && cptr->Is_Tile_Clear()) {
							Map[ncell].Height = height;
						}
					} else if (rid != id) {
						delete cells;
						delete ncells;
						return(false);
					}
				}
			}
		}

		delete cells;
		cells = ncells;
	}

	delete cells;
	return(true);
}


/// <summary>
/// Flattens a band of terrain around the edge of a region.
/// The cells along the border are stripped back to plain clear ground at the working height and
/// handed to another region. This routine is used to give a region a clean skirt before
/// anything is grown or placed against it.
/// </summary>
/// <param name="id">The region whose border is to be cleared.</param>
/// <param name="rings">How many cells deep the cleared band should reach.</param>
/// <param name="new_id">The region the cleared cells are handed to.</param>
/// <returns>bool; Always true.</returns>
bool MapGeneratorClass::Clear_Region_Border(int id, int rings, int new_id)
{
	int i;
	int j;

	DynamicVectorClass<Cell> * cells = Build_Region_Border_Cell_List(id);

	if (rings > 1) {
		Map.Reset_Iterator();
		CellClass *cptr = Map.Iterate();
		while (cptr != NULL) {
			MapRegionClass::Get_Cell_Data(cptr->Fetch_CellID()).SpreadID = 0;
			cptr = Map.Iterate();
		}
	}

	for (i = 0; i < rings; i++) {

		for (j = cells->Count() - 1; j >= 0; j--) {
			Cell c = (*cells)[j];
			MapRegionClass::CellData::Set_Region(c, new_id);
			CellClass *cptr = &Map[c];
			cptr->ITType = ISOTILE_CLEAR;
			cptr->SubTile = 0;
			cptr->Height = CellHeight;
		}

		if (i < rings - 1) {
			DynamicVectorClass<Cell> * ncells = new DynamicVectorClass<Cell>;
			ncells->Set_Growth_Step(cells->Count());

			for (j = cells->Count() - 1; j >= 0; j--) {
				Cell c = (*cells)[j];
				for (int dir = 0; dir < FACING_COUNT; dir++) {
					Cell ncell = Adjacent_Cell(c, (FacingType)dir);
					if (My_In_Radar(ncell)) {
						MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(ncell);
						if (data.RegionID == id && data.SpreadID != i + 1) {
							ncells->Add(ncell);
							data.SpreadID = i + 1;
						}
					}
				}
			}

			delete cells;
			cells = ncells;
		}
	}

	delete cells;

	if (rings > 1) {
		Map.Reset_Iterator();
		CellClass *cptr = Map.Iterate();
		while (cptr != NULL) {
			int grid_size = MapCellStride * MapCellStride;
			MapRegionClass::Get_Cell_Data(cptr->Fetch_CellID()).SpreadID = 0;
			cptr = Map.Iterate();
		}
	}

	return(true);
}


/// <summary>
/// Gathers the border cells of a region.
/// A cell counts as border when at least one of its neighbors belongs to somebody else. The
/// growing and clearing routines take this list as the frontier they work outward from.
/// </summary>
/// <param name="id">The region whose boundary is wanted.</param>
/// <param name="area">The cells to look through when the region is known to lie inside them; NULL for the
/// whole grid.</param>
/// <returns>Returns with a pointer to a freshly allocated list of the region's border cells.
/// The caller owns the list and must delete it.</returns>
DynamicVectorClass<Cell> *MapGeneratorClass::Build_Region_Border_Cell_List(int id, Rect const * area)
{
	DynamicVectorClass<Cell> *cells = new DynamicVectorClass<Cell>;

	int const first = area != NULL ? area->Y * MapCellStride : 0;
	int const last = area != NULL ? (area->Y + area->Height) * MapCellStride : MapCellStride * MapCellStride;
	for (int i = first; i < last; i++) {
		Cell cell = RMGCellData[i].CellID;
		if (cell != Cell(0, 0) && MapRegionClass::CellData::Get_Region(cell) == id) {
			bool add = false;
			for (int facing = FACING_FIRST; facing < FACING_COUNT; facing++) {
				Cell ncell = Adjacent_Cell(cell, (FacingType)facing);
				if (My_In_Radar(ncell)) {
					if (MapRegionClass::CellData::Get_Region(ncell) != id) {
						add = true;
						break;
					}
				}
			}

			if (add) {
				Add_Region_Cell(*cells, cell);
			}
		}
	}

	return(cells);
}


/// <summary>
/// Grows the region identified by region_id outward across the map as a
/// priority-queue flood fill, scoring candidate cells by their angle relative
/// to a reference cell. Border cells that abut a different region clear the
/// success flag.
/// </summary>
/// <param name="region_id">Region id written into the cell data of claimed cells.</param>
/// <param name="spread_scale">Scale factor controlling how far the region spreads.</param>
/// <param name="bounds">Bounding rectangle the spread is confined to.</param>
/// <param name="origin">Reference origin used when computing the spread angle.</param>
/// <param name="claim_frontier">When true, drain the remaining frontier into the region.</param>
/// <returns>True if the region grew without colliding with another region.</returns>
bool MapGeneratorClass::Grow_Water_Region(int region_id, float spread_scale, Rect const & bounds, Cell const & origin, bool claim_frontier)
{
	int const node_capacity = std::max(2 * LocalHeight * LocalWidth, 100);
	CellNode * nodes = new CellNode[node_capacity];
	PriorityQueueClass<CellNode> * queue = new PriorityQueueClass<CellNode>(node_capacity);

	int marker_index = 0;
	bool result_flag = true;

	/*
	 * Seed the starting angle from which side of the map the region touches.
	 */
	double angle = 0.0;
	if (bounds.X != 0) {
		angle = 0.0;
	} else if (bounds.Width != MAP_CELL_W) {
		angle = M_PI;
	}
	if (bounds.Y != 0) {
		angle = 3 * M_PI_2;
	} else if (bounds.Height != MAP_CELL_H) {
		angle = M_PI_2;
	}

	Clear_Cell_Data_Spreads();

	/*
	 * Insert the region's border cells as the initial frontier.
	 */
	DynamicVectorClass<Cell> * seed_cells = Build_Region_Border_Cell_List(region_id);
	int seed_count = seed_cells->Count();

	int spread_count = 0;
	if (seed_count > 0) {
		CellNode * newnode = nodes;
		do {
			Cell seed = (*seed_cells)[spread_count];
			if (seed.X >= bounds.X && seed.X < bounds.X + bounds.Width &&
				seed.Y >= bounds.Y && seed.Y < bounds.Y + bounds.Height && marker_index < node_capacity) {

				newnode->Element = seed;
				newnode->Score = Get_Angle_Score(origin, seed, angle);
				marker_index++;
				queue->Insert(*newnode++);
			}
		} while (++spread_count < seed_count);
	}

	delete seed_cells;

	/*
	 * Compute how far to spread.
	 */
	double scale = log((double)seed_count);
	if (1.0 > scale) {
		scale = 1.0;
	}

	spread_count = (int)(1.0f / ((float)(1.0 / scale) * spread_scale) * 0.5f);
	spread_count += Pick_Random_UInt(0, spread_count / 2);

	CellNode * node = queue->Extract_Min();

	int spread_step = 0;
	if (spread_count > 0) {
		while (true) {
			if (!result_flag || node == NULL) {
				break;
			}

			MapRegionClass::CellData & ndata = MapRegionClass::Get_Cell_Data(node->Element);
			if (!ndata.RegionID) {
				if (Map[node->Element].Is_Tile_Clear()) {
					ndata.CanExpand = true;
					ndata.RegionID = region_id;
				}
			}

			CellNode * newnode = &nodes[marker_index];
			for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir = FacingType(dir + FACING_90)) {
				Cell newcell = Adjacent_Cell(node->Element, dir);
				if (My_In_Radar(newcell)) {
					int other_region;
					if (RMGCellData != NULL) {
						MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(newcell);
						if (!data.RegionID && data.SpreadID != region_id &&
							newcell.X >= bounds.X && newcell.X < bounds.X + bounds.Width &&
							newcell.Y >= bounds.Y && newcell.Y < bounds.Y + bounds.Height &&
							Map[newcell].Is_Tile_Clear() && marker_index < node_capacity) {

							newnode->Element = newcell;
							newnode->Score = Get_Angle_Score(origin, newcell, angle);
							Set_Cell_Data_Spread(newcell, region_id);
							marker_index++;
							queue->Insert(*newnode++);
							continue;
						}
						other_region = MapRegionClass::Get_Cell_Data(newcell).RegionID;
						if (!other_region) {
							continue;
						}
					} else {
						other_region = -1;
					}

					if (other_region != region_id) {
						result_flag = false;
					}
				}
			}

			spread_step++;
			angle += Sample_Normal(0, M_PI_4);
			node = queue->Extract_Min();
			if (spread_step >= spread_count) {
				break;
			}
		}
	}

	/*
	 * Optionally drain the remaining frontier and assign it to the region.
	 */
	if (claim_frontier) {
		CellNode * remaining = queue->Extract_Min();
		while (remaining != NULL) {
			if (!result_flag) {
				break;
			}

			int other_region;
			if (RMGCellData != NULL) {
				MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(remaining->Element);
				other_region = data.RegionID;
				if (!other_region) {
					data.RegionID = region_id;
				} else if (other_region != region_id) {
					result_flag = false;
				}
			} else {
				if (-1 != region_id) {
					result_flag = false;
				}
			}

			remaining = queue->Extract_Min();
		}
	}

	delete[] nodes;
	delete queue;

	return(result_flag);
}


/// <summary>
/// Scores how far a step strays from the wanted heading.
/// The generator uses this routine to bias a spread toward a preferred direction -- a low score
/// means the step points the right way. A little randomness is mixed in so that two equally
/// good candidates do not always resolve the same way.
/// </summary>
/// <param name="cell1">The cell being stepped from.</param>
/// <param name="cell2">The cell being stepped to.</param>
/// <param name="ref_angle">The preferred heading, in radians.</param>
/// <returns>Returns with the penalty for this step. Lower is better.</returns>
double MapGeneratorClass::Get_Angle_Score(const Cell & cell1, const Cell & cell2, double ref_angle)
{
	static const double _random_weight = 2.0;
	static const double _angle_weight = 1.5;

	int dx = cell2.X - cell1.X;
	int dy = cell2.Y - cell1.Y;

	double angle = (dx != 0) ? std::atan(-((double)dy / (double)dx)) : M_PI_2;
	if (dx < 0) {
		angle += M_PI;
	}

	double angle_diff = fabs(angle - ref_angle);
	while (angle_diff >= M_PI * 2) {
		angle_diff -= M_PI * 2;
	}
	if (angle_diff > M_PI) {
		angle_diff = M_PI * 2 - angle_diff;
	}

	return(RMG_RANDOM_DOUBLE2(_random_weight) + _angle_weight * angle_diff);
}


/// <summary>
/// Clears the spread marker from every cell, back to zero.
/// This routine wipes the markers so that the next routine to spread out from a seed starts
/// from a clean map. Note that Reset_Spreads clears to -1 rather than to zero.
/// </summary>
void MapGeneratorClass::Clear_Cell_Data_Spreads(void)
{
	Map.Reset_Iterator();
	CellClass *cptr = Map.Iterate();
	while (cptr != NULL) {
		Set_Cell_Data_Spread(cptr->Fetch_CellID(), 0);
		cptr = Map.Iterate();
	}
}


/// <summary>
/// Raises the terrain everywhere outside one region.
/// Use this routine to sink a region relative to the rest of the map; the named region keeps
/// the height it has while the world around it climbs.
/// </summary>
/// <param name="cell_height">The amount every other cell is to rise by.</param>
/// <param name="id">The region to leave alone.</param>
void MapGeneratorClass::Increase_Height_Except_ID(int cell_height, int id)
{
	Map.Reset_Iterator();
	CellClass *cptr = Map.Iterate();
	while (cptr != NULL) {
		int rid = Get_Cell_Data_Region(cptr->Fetch_CellID());
		if (rid != id) {
			cptr->Height += cell_height;
		}
		cptr = Map.Iterate();
	}
}


/// <summary>
/// Rebuilds the generator's regions from scratch.
/// Whatever regions an earlier pass left behind are thrown away and derived afresh from the
/// terrain as it now stands. The water regions are settled first and given room to breathe, so
/// that the land regions fill in around them.
/// </summary>
void MapGeneratorClass::Init_Regions(void)
{
	int i;

	MapRegionClass::Destroy_Cell_Regions();
	MapRegionClass::Create_Water_Regions();

	for (i = 0; i < MapRegionClass::MapRegions.Count(); i++) {
		MapRegionClass *ptr = MapRegionClass::MapRegions[i];
		if (ptr->ContainsWater) {
			ptr->Grow(4);
			ptr->Claim_Expandable_Cells();
		}
	}

	MapRegionClass::Create_Land_Regions(false);
}


/// <summary>
/// Builds the region map for the generated terrain.
/// This routine runs once the ground itself has settled. Ice regions are gathered first on any
/// biome that has ice, then the general regions, and finally the map's own height regions are
/// rebuilt so that placement and pathfinding agree with the new landscape.
/// </summary>
/// <returns>bool; Were the height regions built?</returns>
bool MapGeneratorClass::Make_Regions(void)
{
	if (SeedData.Biome != BIOME_TUNDRA) {
		MapRegionClass::Make_Ice_Regions();
	}
	MapRegionClass::Make_Regions();
	return(Map.Build_All_Cliffs(0, -1));
}


/// <summary>
/// Determines if a region holds enough of an area to count.
/// Build_Neighbor_Region_Mask uses this routine to decide which of the blocks around a cell
/// belong to a region, and so which directions a ramp may be run in. Counting stops as soon as
/// the answer is settled.
/// </summary>
/// <param name="rect">The area of cells to examine.</param>
/// <param name="region_id">The region being looked for.</param>
/// <param name="count">The number of cells the region must own for the test to pass.</param>
/// <returns>bool; Does the region own at least that many cells within the area?</returns>
bool MapGeneratorClass::Region_Cell_Count_At_Least(Rect const & rect, int region_id, int, int count)
{
	Cell cell(rect.X, rect.Y);
	int actual = 0;

	for (int y = 0; y < rect.Height; y++) {
		for (int x = 0; x < rect.Width; x++) {
			if (My_In_Radar(cell + Cell(x, y))) {
				if (MapRegionClass::CellData::Get_Region(cell + Cell(x, y)) == region_id) {
					actual++;
					if (actual >= count) {
						return(true);
					}
				}
			}
		}
	}

	return(false);
}


/// <summary>
/// Expands the high ground over the whole map.
/// This routine is the map wide driver for MapClass::Expand_High_Ground. It stops at the
/// first cell that will not expand, so that the caller can throw the map away and start again.
/// </summary>
/// <returns>bool; Did every cell expand successfully?</returns>
bool MapGeneratorClass::Expand_All_High_Ground(void)
{
	bool success = true;
	Map.Set_Cursor_Shape(NULL);
	Map.Reset_Iterator();
	CellClass *cptr = cptr = Map.Iterate();
	while (cptr != NULL) {
		if (!success) {
			break;
		}
		success = Map.Expand_High_Ground(cptr, -1);
		cptr = Map.Iterate();
	}
	return(success);
}


/// <summary>
/// Floods clear, in-radar cells outward from every player's start waypoint, marking each
/// visited cell Inviolate. A player passes only if the flood reaches exactly 400 cells; if any
/// player's flood runs dry first, the Inviolate flags are cleared and the routine fails so the
/// caller regenerates the map.
/// </summary>
/// <param name="placed">Set to the number of players, from the first on, whose start spreads 400 cells.</param>
/// <returns>True if every player's start point spreads 400 cells; false (after clearing the
/// Inviolate flags) if any player falls short.</returns>
bool MapGeneratorClass::Init_Start_Points(int & placed)
{
	int player_index = 0;
	placed = 0;
	for (int i = 0; i < MapCellStride * MapCellStride; i++) {
		MapRegionClass::Get_Cell_Data(i).StartGround = false;
	}

	if (SeedData.Start_Count() > 0) {
		while (true) {
			Cell seed = Scen->Get_Waypoint_Cell((WAYPOINT)player_index);

			CellNode * nodes = new CellNode[800];
			PriorityQueueClass<CellNode> * queue = new PriorityQueueClass<CellNode>(800);

			Clear_Cell_Data_Spreads();
			queue->Clear();

			int patch_id = player_index + 1;
			int node_count = 1;
			int spread_count = 0;
			nodes[0].Element = seed;
			nodes[0].Score = 0.0f;
			MapRegionClass::Get_Cell_Data(seed).SpreadID = patch_id;
			queue->Insert(nodes[0]);

			CellNode * node = queue->Extract_Min();
			if (node == NULL) {
				delete[] nodes;
				delete queue;
				break;
			}

			while (true) {
				if (spread_count >= 400) {
					break;
				}

				MapRegionClass::Get_Cell_Data(node->Element).Inviolate = true;
				MapRegionClass::Get_Cell_Data(node->Element).StartGround = true;

				CellNode * newnode = &nodes[node_count];
				for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
					Cell ncell = Adjacent_Cell(node->Element, dir);
					if (My_In_Radar(ncell) && MapRegionClass::Get_Cell_Data(ncell).SpreadID == 0 && !RMG_Is_Beyond_Edge(ncell)) {
						if (Map[ncell].Is_Tile_Clear() && node_count < 800) {
							newnode->Element = ncell;
							int dx = ncell.X - seed.X;
							int dy = ncell.Y - seed.Y;
							newnode->Score = std::sqrt((double)(dx * dx + dy * dy));
							MapRegionClass::Get_Cell_Data(ncell).SpreadID = patch_id;
							node_count++;
							queue->Insert(*newnode++);
						}
					}
				}

				spread_count++;
				node = queue->Extract_Min();
				if (node == NULL) {
					break;
				}
			}

			delete[] nodes;
			delete queue;

			if (spread_count != 400) {
				break;
			}

			player_index = patch_id;
			placed = player_index;
			if (patch_id >= SeedData.Start_Count()) {
				return(true);
			}
		}

		MapRegionClass::CellData::Clear_Inviolates();
		Restore_Bridge_And_Building_Inviolates(Definitive_Map_Dressing());
		RMG_Guard_Edge();
		return(false);
	}
	return(true);
}


/// <summary>
/// Distributes tiberium across the map.
/// This routine seeds a field at every point of the map's tiberium layout, then hands out a
/// compensating field to each player's start point -- the further a player sits from the
/// tiberium already placed, the more of it is put on their doorstep, so that nobody begins the
/// game starved.
/// </summary>
void MapGeneratorClass::Create_Tiberium(void)
{
	if (TiberiumLayoutCells == NULL) {
		return;
	}
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	int const copy_count = RMGSymmetry::Copy_Count(sym);
	int const total_layout_fields = std::max(1, TiberiumLayoutCells->Count() * ((sym != RMGSymmetry::Mode::None) ? copy_count : 1));
	int const field_starts = SeedData.Start_Count() + (SeedData.Is_Large_Map() ? RMGSize::Extra_Field_Starts(SeedData.Start_Count()) : 0);
	int tiberium_count = Scaled_Content(field_starts * (30 * SeedData.Tiberium + 2500)) / total_layout_fields;
	bool const is_blue_zone = Theater_Traits(Biome_Theater(SeedData.Biome)).IsBlueZone;
	int tib_index = 0;
	int layout_index = 0;

	if (TiberiumLayoutCells->Count() > 0) {
		do {
			int amount = (int)((double)tiberium_count + Sample_Truncated_Normal(0.0, 50.0, -100.0, 100.0));
			bool use_blue_tiberium;
			bool use_tiberium_tree;
			if (SeedData.UseBlueTiberium) {
				use_blue_tiberium = Pick_Random_UInt(0, 100) < 70;
			} else {
				use_blue_tiberium = true;
			}
			if (is_blue_zone) {
				use_tiberium_tree = true;
			} else if (use_blue_tiberium) {
				use_tiberium_tree = Pick_Random_UInt(0, 100) < 25;
			} else {
				use_tiberium_tree = false;
			}

			if (amount >= 0) {
				int const patch_id = layout_index + 1;
				Create_Tiberium_Patch((*TiberiumLayoutCells)[layout_index], amount, patch_id, use_blue_tiberium, use_tiberium_tree, !is_blue_zone);
				if (sym != RMGSymmetry::Mode::None) {
					Mirror_Tiberium_Patch(patch_id, sym);
				}
			}
		} while (++layout_index < TiberiumLayoutCells->Count());
	}

	std::vector<Cell> all_layout;
	for (int idx = 0; idx < TiberiumLayoutCells->Count(); idx++) {
		Cell orb[4];
		int const n = Symmetry_Orbit_Cells((*TiberiumLayoutCells)[idx], sym, orb);
		for (int k = 0; k < n; k++) {
			all_layout.push_back(orb[k]);
		}
	}

	double *mean_distances = new double[SeedData.Start_Count()];
	double *mean_distances_start = mean_distances;
	int player_index = 0;
	if (SeedData.Start_Count() > 0) {
		double *dptr = mean_distances;
		do {
			double total_distance = 0.0;
			Cell waypoint = Scen->Get_Waypoint_Cell((WAYPOINT)player_index);
			if (!all_layout.empty()) {
				int y = waypoint.Y;
				int x = waypoint.X;
				for (Cell const & c : all_layout) {
					total_distance += std::sqrt((double)((c.X - x) * (c.X - x) + (c.Y - y) * (c.Y - y)));
				}
				*dptr++ = total_distance / (double)all_layout.size();
			} else {
				*dptr++ = 0.0;
			}
			player_index++;
		} while (player_index < SeedData.Start_Count());
	}

	double min_mean_distance = 9999999.0;
	player_index = 0;
	while (player_index < SeedData.Start_Count()) {
		if (mean_distances[player_index] < min_mean_distance) {
			min_mean_distance = mean_distances[player_index];
		}
		player_index++;
	}

	bool use_blue_tiberium = false;
	if (!SeedData.UseBlueTiberium || Pick_Random_UInt(0, 100) < 75) {
		use_blue_tiberium = true;
	}

	static const double _distance_scale = 15.0;

	if (sym == RMGSymmetry::Mode::None) {
		if (SeedData.Start_Count() > 0) {
			do {
				int d = (int)((*mean_distances - min_mean_distance) * _distance_scale) + 500;
				// Unmended, each start's field lies at the next start, and the first start goes without.
				WAYPOINT const home = (WAYPOINT)(SeedData.Is_Mended() ? tib_index : tib_index + 1);
				tib_index++;
				Create_Tiberium_Patch(Scen->Get_Waypoint_Cell(home), d, tib_index, use_blue_tiberium, is_blue_zone ? true : use_blue_tiberium, 0);
				mean_distances++;
			} while (tib_index < SeedData.Start_Count());
			mean_distances = mean_distances_start;
		}
	} else {
		bool start_done[MAX_PLAYERS] = {};
		for (int p = 0; p < SeedData.Start_Count() && p < MAX_PLAYERS; p++) {
			if (start_done[p]) continue;
			Cell const wp_p = Scen->Get_Waypoint_Cell((WAYPOINT)p);
			bool copy_mask[4] = {false, false, false, false};
			for (int q = p; q < SeedData.Start_Count() && q < MAX_PLAYERS; q++) {
				Cell const wp_q = Scen->Get_Waypoint_Cell((WAYPOINT)q);
				for (int copy = 0; copy < copy_count; copy++) {
					if (wp_q == Symmetry_Transform(wp_p, sym, copy)) {
						start_done[q] = true;
						copy_mask[copy] = true;
					}
				}
			}
			int const d = (int)((mean_distances[p] - min_mean_distance) * _distance_scale) + 500;
			int const patch_id = p + 1;
			Create_Tiberium_Patch(wp_p, d, patch_id, use_blue_tiberium, is_blue_zone ? true : use_blue_tiberium, 0);
			Mirror_Tiberium_Patch(patch_id, sym, copy_mask);
		}
	}

	if (is_blue_zone) {
		int riparius_spawners = 0;
		int vinifera_spawners = 0;
		for (int i = 0; i < Terrains.Count(); ++i) {
			TerrainClass const * tr = Terrains[i];
			if (tr == NULL || tr->Class == NULL || !tr->Class->IsTiberiumSpawn) continue;
			if (tr->Class->TiberiumToSpawn == TIBERIUM_VINIFERA) {
				++vinifera_spawners;
			} else {
				++riparius_spawners;
			}
		}
		DebugString("[RMG] Tiberium spawners: riparius=%d vinifera=%d\n", riparius_spawners, vinifera_spawners);
	}

	delete[] mean_distances;
}


/// <summary>
/// Grows one tiberium field outward from a cell.
/// This routine spreads tiberium over open ground, thickening what is already there rather than
/// overwriting it, and will pick a fresh start if the growth stalls early. It can also plant a
/// tiberium tree at the heart of the field and, with the Firestorm addon present, turn a few
/// tiberium creatures loose in it -- which is how wildlife reaches a generated map.
/// </summary>
/// <param name="cell">The cell the field grows out from.</param>
/// <param name="count">The number of cells of tiberium to lay down.</param>
/// <param name="patch_id">Tag marking a cell as claimed by this field, so that the field cannot
/// grow back over itself.</param>
/// <param name="use_primary_tiberium">Should the primary tiberium overlays be used rather than
/// the alternate ones?</param>
/// <param name="place_tree">Should a tiberium tree be planted in the field?</param>
/// <param name="spawn_wildlife">Should tiberium creatures be turned loose in the field?</param>
void MapGeneratorClass::Create_Tiberium_Patch(Cell const &cell, int count, int patch_id, bool use_primary_tiberium, bool place_tree, bool spawn_wildlife)
{
	static char const *_tib_creature_names[] = {
		"JFISH",
		"VISC_SML",
		"VISC_LRG",
		"DOGGIE"
	};

	int placed_count = 0;
	std::set<std::pair<int, int>> listed;
	TiberiumPatchCells.clear();
	TiberiumPatchTree = CELL_NONE;
	CellNode *nodes = new CellNode[10 * count];
	PriorityQueueClass<CellNode> *queue = new PriorityQueueClass<CellNode>(10 * count);

	bool queue_was_reset_for_spread = false;
	Cell spread_origin = cell;
	int restart_count = 0;
	Cell first_placed_cell = CELL_NONE;

	float tib_wildlife_factor = (float)SeedData.TiberiumWildlife * 0.01f;
	unsigned int const wildlife_roll = Pick_Random_UInt(0, 4);
	// Unmended, a roll of 0 or 1 becomes four billion creatures, and most others none.
	int wildlife_count = SeedData.Is_Mended()
		? ((int)wildlife_roll * SeedData.TiberiumWildlife + 50) / 100
		: (int)((double)(wildlife_roll - 2) * tib_wildlife_factor);
	if (!Addon_Enabled(ADDON_FIRESTORM)) {
		wildlife_count = 0;
	}

	int wildlife_trigger = Pick_Random_UInt(0, count);
	HouseClass *neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (neutral == NULL) {
		wildlife_count = 0;
	}

	queue->Clear();
	CellNode *node = NULL;
	int marker_index = 0;
	int visited = 1;

	while (placed_count < count) {
		if (restart_count >= 10) {
			break;
		}

		if (node == NULL) {
			queue->Clear();

			Map.Reset_Iterator();
			CellClass *iter = Map.Iterate();
			while (iter != NULL) {
				Cell c = iter->CellID;
				Set_Cell_Data_Spread(c, 0);
				iter = Map.Iterate();
			}

			marker_index = 1;
			nodes[0].Element = cell;
			nodes[0].Score = 0;
			Set_Cell_Data_Spread(cell, patch_id);
			queue->Insert(nodes[0]);
			node = queue->Extract_Min();
			queue_was_reset_for_spread = false;
			restart_count++;
			spread_origin = cell;
		}

		/*
		 * Every use below reads node->Element THROUGH the node pointer, and the loop
		 * re-reads it on every pass. This is load-bearing: the neighbor writes go
		 * to nodes[marker_index], and marker_index is reset to 0 in the block below
		 * while node still points at nodes[0], so the first neighbor stored OVERWRITES
		 * node->Element and the remaining directions are taken from the new cell.
		 * Caching the cell in a local would silently scan the true 8-neighborhood and
		 * generate different tiberium fields.
		 */
		CellClass *cellptr = &Map[node->Element];
		if (MapRegionClass::CellData::Is_Not_Inviolate(node->Element)) {
			if (!queue_was_reset_for_spread) {
				spread_origin = node->Element;
				queue->Clear();
				marker_index = 0;
				queue_was_reset_for_spread = true;
			}

			if (cellptr->Overlay == OVERLAY_NONE) {
				if (use_primary_tiberium) {
					cellptr->Overlay = OverlayType(Pick_Random_UInt(0, 11) + 102);
				} else {
					cellptr->Overlay = OverlayType(Pick_Random_UInt(0, 11) + 127);
				}
				placed_count++;
				visited++;
			} else {
				if (cellptr->OverlayData < OVERLAYDATA_TIBERIUM_MAX) {
					cellptr->OverlayData++;
					placed_count++;
					visited++;
				}
			}

			if (first_placed_cell == CELL_NONE) {
				first_placed_cell = node->Element;
			}
			if (listed.emplace(node->Element.X, node->Element.Y).second) {
				TiberiumPatchCells.push_back(node->Element);
			}

			if (placed_count == wildlife_trigger && wildlife_count > 0 && spawn_wildlife) {
				int creature_index = Pick_Random_UInt(0, 3);
				FootClass *foot = NULL;
				if (creature_index < 3) {
					foot = new UnitClass(UnitTypes[UnitTypeClass::From_Name(_tib_creature_names[creature_index])], neutral);
				} else {
					foot = new InfantryClass(InfantryTypes[InfantryTypeClass::From_Name(_tib_creature_names[creature_index])], neutral);
				}

				if (foot != NULL) {
					if (!foot->Unlimbo(node->Element.As_Coord(), DIR_N)) {
						delete foot;
					}
				}

				wildlife_count--;
				if (visited < count) {
					wildlife_trigger = Pick_Random_UInt(visited, count);
				}
			}
		}

		CellNode *newnode = &nodes[marker_index];
		for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell newcell = Adjacent_Cell(node->Element, (FacingType)dir);
			if (Map.In_Local_Radar(newcell, true)) {
				CellClass *newcellptr = &Map[newcell];
				if (newcellptr->Is_Tile_Clear() || (newcellptr->Is_Tile_Dry_River() && newcellptr->Land_Type() != LAND_ROCK)) {
					if (marker_index < 10 * count && ((newcellptr->Overlay == OVERLAY_NONE && Get_Cell_Data_Spread(newcell) != patch_id)
							|| (newcellptr->OverlayData < OVERLAYDATA_TIBERIUM_MAX && newcellptr->Tiberium_Type_Here() != TIBERIUM_NONE))) {
						newnode->Element = newcell;
						newnode->Score = Get_Tiberium_Score(spread_origin, newcell);
						Set_Cell_Data_Spread(newcell, patch_id);
						marker_index++;
						queue->Insert(*newnode++);
					}
				}
			}
		}

		node = queue->Extract_Min();
	}

	if (place_tree) {
		if (first_placed_cell != CELL_NONE) {
			int const variant = use_primary_tiberium ? static_cast<int>(Pick_Random_UInt(0, 2)) : 0;
			char const * const spawner_name = Quarantine::Spawner_Name_For_Species(use_primary_tiberium, variant);
			TerrainType const tree_type = TerrainTypeClass::From_Name(spawner_name);
			if (tree_type != TERRAIN_NONE && tree_type < TerrainTypes.Count() && TerrainTypes[tree_type] != NULL) {
				Map[first_placed_cell].Overlay = OVERLAY_NONE;
				new TerrainClass(TerrainTypes[tree_type], first_placed_cell);
				TiberiumPatchTree = first_placed_cell;
			}
		}
	}

	delete[] nodes;
	delete queue;
}


/// <summary>
/// Fetches the spread priority of a candidate tiberium cell.
/// Create_Tiberium_Patch grows in cheapest first order, so this score is what keeps a field
/// gathered about its origin while leaving the edge irregular.
/// </summary>
/// <param name="cell1">The cell the field is growing out from.</param>
/// <param name="cell2">The candidate cell being considered.</param>
/// <returns>Returns with the score, where a lower score means the cell is reached sooner.</returns>
double MapGeneratorClass::Get_Tiberium_Score(const Cell & cell1, const Cell & cell2) const
{
	static const double _random_range = 5.0;

	int x = cell1.X - cell2.X;
	int y = cell1.Y - cell2.Y;
	double dist = std::sqrt(x * x + y * y);
	return(RMG_RANDOM_DOUBLE(_random_range) + dist);
}


/// <summary>
/// Works out how high the hills of the map should stand.
/// This routine sweeps the map giving each cell a height drawn from its already settled
/// neighbors, which is what makes the terrain roll rather than jump. The seed's hills setting
/// governs how far the heights are allowed to wander, and a flat enough setting leaves the map
/// alone entirely. Cells anchored by Seed_Hill_Anchors keep the height they were given.
/// </summary>
void MapGeneratorClass::Seed_Hill_Heights(void)
{
	static const double scale = 0.005;

	int i;
	int grid_size = MapCellStride * MapCellStride;
	double height_step = SeedData.Hills * 0.001 + 0.1;
	double min_volatility = SeedData.Hills * 0.0025;
	double max_volatility = SeedData.Hills * 0.005;

	if (Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT) {
		if (min_volatility >= scale) {
			int const stride = (int)MapCellStride;
			std::vector<unsigned char> in_radar((std::size_t)grid_size, 0);
			std::vector<unsigned char> is_escarpment((std::size_t)grid_size, 0);
			for (i = 0; i < grid_size; i++) {
				MapRegionClass::CellData const & data = MapRegionClass::Get_Cell_Data(i);
				if (data.CellID != Cell(0, 0) && My_In_Radar(data.CellID)) {
					in_radar[(std::size_t)i] = 1;
					CellClass const & cell = Map[data.CellID];
					if (cell.Is_Tile_Cliff() || cell.Is_Half_Cliff_Rock()) {
						is_escarpment[(std::size_t)i] = 1;
					}
				}
			}
			std::vector<int> hill_heights;
			RMGTopo::Compute_Isotropic_Hill_Heights(
				stride,
				stride,
				in_radar,
				is_escarpment,
				SeedData.Hills,
				Symmetry_Mode(),
				Symmetry_Center_Sum(),
				RMGTerrainSeed ^ 0x48494C4Cu,
				hill_heights);

			for (i = 0; i < grid_size; i++) {
				MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(i);
				if (data.CellID == Cell(0, 0)) continue;
				if (data.HillFlat) {
					data.HillHeight = 0.0;
				} else if (!data.Inviolate) {
					data.HillHeight = (double)hill_heights[(std::size_t)i];
				} else {
					if (data.HillHeight < 0) {
						data.HillHeight = (int)(data.HillHeight - 0.5);
					}
					if (data.HillHeight > 0) {
						data.HillHeight = (int)(data.HillHeight + 0.5);
					}
				}
			}
		}
		return;
	}

	if (min_volatility >= scale) {
		for (i = 0; i < grid_size; i++) {
			MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(i);
			Cell cell = data.CellID;
			if (cell != Cell(0, 0)) {
				data.HillVolatility = 0;
				double up_height = 0.0;
				double height_trend = 0.0;

				if (My_In_Radar(cell - Cell(1, 1))) {
					up_height = MapRegionClass::Get_Cell_Data(cell - Cell(1, 1)).HillHeight;
				}

				Cell newcell = cell - Cell(1, 0);
				if (My_In_Radar(newcell)) {
					MapRegionClass::CellData & data2 = MapRegionClass::Get_Cell_Data(newcell);
					data.HillHeight += data2.HillHeight;
					data.HillVolatility = data2.HillVolatility;
					height_trend += data2.HillHeight - up_height;
				} else {
					data.HillHeight = data.HillHeight;
					data.HillVolatility = min_volatility;
				}

				newcell = cell - Cell(0, 1);
				if (My_In_Radar(newcell)) {
					MapRegionClass::CellData & data2 = MapRegionClass::Get_Cell_Data(newcell);
					data.HillHeight += data2.HillHeight;
					data.HillVolatility += data2.HillVolatility;
					height_trend += data2.HillHeight - up_height;
				} else {
					data.HillHeight = data.HillHeight;
					data.HillVolatility += min_volatility;
				}

				data.HillHeight *= 0.5;
				data.HillVolatility *= 0.5;
				if (height_trend > 0.0) {
					height_trend = height_step;
				} else if (height_trend < 0.0) {
					height_trend = -height_step;
				}
				const double mean = 0.0;
				data.HillVolatility += Sample_Truncated_Normal(mean, scale, -data.HillVolatility, max_volatility - data.HillVolatility);

				if (data.HillFlat) {
					data.HillHeight = 0.0;
				} else if (!data.Inviolate) {
					double min_height = -2.0 - data.HillHeight;
					double max_height = 2.0 - data.HillHeight;
					double trend;
					if (height_trend < min_height) {
						trend = min_height;
					} else if (height_trend > max_height) {
						trend = max_height;
					} else {
						trend = height_trend;
					}
					data.HillHeight += Sample_Truncated_Normal(trend, data.HillVolatility, min_height, max_height);
				}
			}
		}

		for (i = 0; i < grid_size; i++) {
			MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(i);
			if (data.HillHeight < 0) {
				data.HillHeight = (int)(data.HillHeight - 0.5);
			}
			if (data.HillHeight > 0) {
				data.HillHeight = (int)(data.HillHeight + 0.5);
			}
		}
	}
}


/// <summary>
/// Pins down the hill heights that must not move.
/// This routine runs ahead of Seed_Hill_Heights and protects the ground beside shorelines and
/// cliffs, so that the random walk which follows cannot raise a hill into the sea or bury an
/// existing cliff face.
/// </summary>
void MapGeneratorClass::Seed_Hill_Anchors(void)
{
	Map.Reset_Iterator();

	CellClass * cptr = Map.Iterate();
	while (cptr != NULL) {
		if (cptr->Is_Tile_Shore() || cptr->Is_Tile_Dry_River()) {
			for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell cell = Adjacent_Cell(cptr->Fetch_CellID(), (FacingType)dir);
				if (My_In_Radar(cell) && Map[cell].Is_Tile_Clear()) {
					MapRegionClass::Get_Cell_Data(cell).HillHeight = 0.5;
					MapRegionClass::Get_Cell_Data(cell).Inviolate = true;
					break;
				}
			}
		} else if (cptr->Is_Tile_Cliff()) {
			for (int dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell cell = Adjacent_Cell(cptr->Fetch_CellID(), (FacingType)dir);
				if (My_In_Radar(cell) && Map[cell].Is_Tile_Clear()) {
					MapRegionClass::Get_Cell_Data(cell).Inviolate = true;
					break;
				}
			}
		}
		cptr = Map.Iterate();
	}
}


/// <summary>
/// Raises the hills of the map.
/// This routine takes the per cell hill heights worked out by the seeding passes and lifts the
/// terrain to meet them one step at a time, letting the smoothing system cut the slopes and
/// ramps in as it goes. Ramp groups that turn out to be redundant are flattened away again.
/// </summary>
void MapGeneratorClass::Generate_Hills(void)
{
	Seed_Hill_Anchors();
	Seed_Hill_Heights();
	Symmetrize_Hill_Heights(Symmetry_Mode());

	Init_Deform_Grid_RMG();

	int grid_size = MapCellStride * MapCellStride;
	for (int i = 0; i < grid_size; i++) {
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(i);
		if (data.CellID != Cell(0, 0)) {
			CellClass * cellptr = &Map[data.CellID];
			int change = cellptr->Height + data.HillHeight - Get_Deformed_Cell_Height(cellptr);
			int steps = abs(change);
			int direction = change < 0 ? -1 : 1;
			while (steps > 0) {
				Deform_Cell_RMG(data.CellID, direction, 0, Get_Deformable_Cell_Corners(cellptr, direction));
				steps--;
			}
		}
	}

	Commit_Deform_Grid_RMG();

	Map.Reset_Iterator();
	CellClass * cptr = Map.Iterate();

	Cell offsets[] = { Cell(0, 0), Cell(1, 0), Cell(1, 1), Cell(0, 1)};
	RampType ramps[] = { RAMP_MID_SE, RAMP_MID_SW, RAMP_MID_NW, RAMP_MID_NE };

	while (cptr != NULL) {
		int height_step = 0;
		bool raise = true;
		if (cptr->Ramp == RAMP_CORNER_NW) {
			for (int i = 0; i < ARRAY_SIZE(offsets); i++) {
				if (Map[cptr->Fetch_CellID() + offsets[i]].Ramp != RAMP_CORNER_NW + i) {
					raise = false;
				}
			}
		} else if (cptr->Ramp == RAMP_MID_SE) {
			height_step += 1;
			for (int i = 0; i < ARRAY_SIZE(offsets); i++) {
				if (Map[cptr->Fetch_CellID() + offsets[i]].Ramp != ramps[i]) {
					raise = false;
				}
			}
		} else {
			raise = false;
		}

		if (raise) {
			for (int i = 0; i < ARRAY_SIZE(offsets); i++) {
				CellClass * cellptr = &Map[cptr->Fetch_CellID() + offsets[i]];
				cellptr->ITType = ISOTILE_NONE;
				cellptr->SubTile = 0;
				cellptr->Ramp = RAMP_NONE;
				cellptr->Height += height_step;
			}
		}

		cptr = Map.Iterate();
	}
}


/// <summary>
/// Seeds the ground cover chances of the map.
/// This routine decides, cell by cell, how likely each kind of ground cover is before
/// Generate_Vegetation does the actual planting. The seed's vegetation setting scales the lot,
/// and the ground along a shoreline is made far greener than the interior.
/// </summary>
void MapGeneratorClass::Seed_Vegetation(void)
{
	Map.Reset_Iterator();
	CellClass * cptr = Map.Iterate();

	int index = std::clamp(int(SeedData.Biome) - 2, 0, 5);
	double density = SeedData.Vegetation * 0.01;

	double chances[6][4] = {
		/// rough, green, sand, forest
		{0.005,   0.02,  0.0,  0.003}, /// Temperate
		{0.01,    0.0,   0.03, 0.001}, /// Desert
		{0.005,   0.02,  0.0,  0.003}, /// Mutated
		{0.003,   0.06,  0.0,  0.022}, /// Pacific Northwest
		{0.001,   0.03,  0.0,  0.014}, /// Tokyo (parks, riverbanks & shrines)
		{0.009,   0.0,   0.018, 0.0}   // Badlands
	};

	while (cptr != NULL) {
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cptr->Fetch_CellID());
		if (cptr->Is_Tile_Shore()) {
			for (int x = cptr->Fetch_CellID().X - 2; x < cptr->Fetch_CellID().X + 3; x++) {
				for (int y = cptr->Fetch_CellID().Y - 2; y < cptr->Fetch_CellID().Y + 3; y++) {
					if (My_In_Radar(Cell(x, y))) {
						data.RoughTileChance = chances[index][0];
						data.GreenTileChance = density * chances[index][1] * 10.0;
						data.SandTileChance = 0;
						data.ForestChance = density * chances[index][3] * 10.0;
					}
				}
			}
		} else if (data.RoughTileChance == 0.0) {
			data.RoughTileChance = chances[index][0];
			data.GreenTileChance = density * chances[index][1];
			data.SandTileChance = chances[index][2];
			data.ForestChance = density * chances[index][3];
		}
		cptr = Map.Iterate();
	}

	if (SeedData.Biome == BIOME_PACIFICNW) {
		// Its sand lies by the rivers, as gravel bars, and as the beaches of rmgcoast.cpp.
		Map.Reset_Iterator();
		for (cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			WaterBodyType const body = MapRegionClass::Get_Cell_Data(cptr->Fetch_CellID()).WaterBody;
			if ((cptr->Is_Tile_Shore() || cptr->Is_Tile_Dry_River()) && body != WATER_BODY_LAKE && body != WATER_BODY_SEA) {
				for (int x = cptr->Fetch_CellID().X - 2; x < cptr->Fetch_CellID().X + 3; x++) {
					for (int y = cptr->Fetch_CellID().Y - 2; y < cptr->Fetch_CellID().Y + 3; y++) {
						if (My_In_Radar(Cell(x, y))) {
							MapRegionClass::Get_Cell_Data(Cell(x, y)).SandTileChance = 0.02;
						}
					}
				}
			}
		}
	}
}


/// <summary>
/// Seeds the ground cover chances of an arctic map.
/// This is the tundra and taiga counterpart of Seed_Vegetation, and like it, it runs ahead of
/// Generate_Arctic_Vegetation, which does the actual planting.
/// </summary>
void MapGeneratorClass::Seed_Arctic_Vegetation(void)
{
	int index = SeedData.Biome;

	double chances[2][3] = {
		/// rough, forest, sand
		{0.005,   0.0005, 0.002}, /// Tundra
		{0.005,   0.0015, 0.001}  /// Taiga
	};

	Map.Reset_Iterator();
	CellClass * cptr = Map.Iterate();

	double density = SeedData.Vegetation * 0.01;
	while (cptr != NULL) {
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cptr->Fetch_CellID());
		data.RoughTileChance = chances[index][0];
		data.ForestChance = density * chances[index][1];
		data.SandTileChance = chances[index][2];
		cptr = Map.Iterate();
	}
}


/// <summary>
/// Dresses a map outside the snow lands with ground cover.
/// This routine walks the map planting green, rough and sand patches and the occasional wood
/// against the chances that Seed_Vegetation left on each cell, then litters the result with
/// rocks. A mutated map is given its mold and crystal growths first, a Pacific Northwest map a few
/// crystal growths and its woods.
/// </summary>
void MapGeneratorClass::Generate_Vegetation(void)
{
	CellClass * cptr;
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	int const copy_count = RMGSymmetry::Copy_Count(sym);

	if (SeedData.Biome == BIOME_MUTATED) {
		int map_size = ((SeedData.Width + 1) * (SeedData.Height + 1));

		int mold_count = Pick_Random_UInt(3, (map_size / 4) + 4);
		if (symmetric) {
			mold_count = std::max(1, mold_count / copy_count);
		}
		while (mold_count > 0) {
			Generate_Mold();
			mold_count--;
		}

		DynamicVectorClass<Cell> crystal_cliffs;
		if (!symmetric) {
			Map.Reset_Iterator();
			cptr = Map.Iterate();
			while (cptr != NULL) {
				if (cptr->Is_Tile_Cliff() && cptr->SubTile == 0) {
					int cliff = cptr->ITType - IsometricTileTypeClass::CliffSet;
					if ((cliff >= 4 && cliff <= 6 || cliff >= 14 && cliff <= 16)) {
						crystal_cliffs.Add(cptr->CellID);
					}
				}
				cptr = Map.Iterate();
			}
		}

		int crystal_count = Pick_Random_UInt(6, (SeedData.Width + 1) * (SeedData.Height + 1) + 8);
		if (symmetric) {
			crystal_count = std::max(2, crystal_count / copy_count);
		}
		while (crystal_count > 0) {
			if (!symmetric && Pick_Random_UInt(0, 1) == 0 && crystal_cliffs.Count() > 0) {
				int cell_index = Pick_Random_UInt(0, crystal_cliffs.Count() - 1);
				Generate_Crystals(crystal_cliffs[cell_index]);
				crystal_cliffs.Delete_Index(cell_index);
			} else {
				Cell cand = MapRegionClass::Pick_Random_Clear_Map_Cell();
				if (cand != Cell(0, 0)) {
					Generate_Crystals(symmetric ? Symmetry_Canonical_Cell(cand, sym) : cand);
				}
			}
			crystal_count--;
		}
	}

	if (SeedData.Biome == BIOME_PACIFICNW && Addon_Enabled(ADDON_FIRESTORM)) {
		int crystal_count = Pick_Random_UInt(1, ((SeedData.Width + 1) * (SeedData.Height + 1)) / 4 + 2);
		if (symmetric) {
			crystal_count = std::max(1, crystal_count / copy_count);
		}
		// Check the mountain sites before sampling open ground.
		Cell cand;
		for (; crystal_count > 0 && RMG_Next_Mountain_Crystal(cand); crystal_count--) {
			Generate_Crystals(symmetric ? Symmetry_Canonical_Cell(cand, sym) : cand);
		}
		for (; crystal_count > 0; crystal_count--) {
			cand = MapRegionClass::Pick_Random_Clear_Map_Cell();
			if (cand != Cell(0, 0) && RMG_Near_Contamination(cand)) {
				Generate_Crystals(symmetric ? Symmetry_Canonical_Cell(cand, sym) : cand);
			}
		}
	}

	if (SeedData.Biome == BIOME_MUTATED || SeedData.Biome == BIOME_DESERT) {
		int rough_count = Pick_Random_UInt(5, 30);
		if (symmetric) {
			rough_count = std::max(2, rough_count / copy_count);
		}
		int placed = 0;
		for (int tries = 0; tries < rough_count * 20 && placed < rough_count; tries++) {
			IsometricTileType rough_tile = IsometricTileType(IsometricTileTypeClass::RoughGround + Pick_Random_UInt(0, 9));
			IsometricTileTypeClass const * rtype = IsometricTileTypes[rough_tile];
			if (sym == RMGSymmetry::Mode::FourWay && (rtype == NULL || rtype->Width != rtype->Height)) {
				continue;
			}
			Cell c = MapRegionClass::Pick_Random_Map_Cell();
			if (rtype != NULL) {
				Cell dest[4];
				int n = 0;
				bool all_ok = true;
				for (int copy = 0; copy < copy_count; copy++) {
					Cell const tc = Symmetry_Transform_Footprint(c, rtype->Width, rtype->Height, sym, copy);
					bool seen = false;
					for (int i = 0; i < n; i++) {
						if (dest[i] == tc) { seen = true; break; }
					}
					if (!seen) {
						if (!Can_Place_Tile(rough_tile, tc, false, false)) {
							all_ok = false;
							break;
						}
						if (SeedData.Is_Mended()) {
							for (int ry = 0; ry < rtype->Height && all_ok; ry++) {
								for (int rx = 0; rx < rtype->Width; rx++) {
									Cell const rc = tc + Cell(rx, ry);
									if (My_In_Radar(rc) && (MapRegionClass::Get_Cell_Data(rc).Inviolate || RMG_Is_Urban_Setback(rc.X, rc.Y))) {
										all_ok = false;
										break;
									}
								}
							}
							if (!all_ok) {
								break;
							}
						}
						dest[n++] = tc;
					}
				}
				if (all_ok) {
					for (int k = 0; k < n; k++) {
						Place_Tile(rough_tile, dest[k]);
					}
					placed++;
				}
			}
		}
	}

	Clear_Cell_Data_Spreads();

	if (SeedData.Biome == BIOME_PACIFICNW) {
		Generate_Rain_Forest();
	}

	Map.Reset_Iterator();
	cptr = Map.Iterate();

	int const mean_index = std::clamp(int(SeedData.Biome) - 2, 0, 5);
	constexpr int means[6][3] = {
		{30, 20, 20}, /// Temperate
		{20, 20, 40}, /// Desert
		{30, 20, 20}, /// Mutated
		{50, 20, 10}, // Pacific Northwest
		{30, 20, 20}, // Tokyo
		{0, 16, 32}   // Badlands
	};

	while (cptr != NULL) {
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cptr->Fetch_CellID());
		Cell cell = cptr->Fetch_CellID();
		if ((!symmetric || Is_Canonical_Symmetry_Cell(cell, sym))
			&& cptr->Is_Tile_Clear() && cptr->Ramp == RAMP_NONE && cptr->Overlay == OVERLAY_NONE && cptr->Cell_Occupier() == NULL
			&& !data.Inviolate && (!SeedData.Is_Mended() || !RMG_Is_Urban_Setback(cell.X, cell.Y))) {
			int origin_id = cell.X + cell.Y * MAP_CELL_W;
			if (Random_Fraction() < data.GreenTileChance) {
				Place_Tile_Patch(cptr, IsometricTileTypeClass::GreenTile, Sample_Truncated_Normal(means[mean_index][0], 20, 4, 80), origin_id, false);
			} else {
				if (Random_Fraction() < data.RoughTileChance) {
					Place_Tile_Patch(cptr, IsometricTileTypeClass::RoughTile, Sample_Truncated_Normal(means[mean_index][1], 20, 4, 80), origin_id, false);
				} else {
					if (Random_Fraction() < data.SandTileChance) {
						Place_Tile_Patch(cptr, IsometricTileTypeClass::SandTile, Sample_Truncated_Normal(means[mean_index][2], 20, 4, 80), origin_id, false);
					} else {
						if (Random_Fraction() < data.ForestChance) {
							Place_Forest(cptr, Sample_Truncated_Normal(25, 10, 10, 35), Sample_Truncated_Normal(0.2, 0.1, 0.05, 0.4));
						}
					}
				}
			}
		}
		cptr = Map.Iterate();
	}

	Map.Reset_Iterator();
	cptr = Map.Iterate();
	while (cptr != NULL) {
		cptr->Fixup_LAT();
		cptr = Map.Iterate();
	}

	if (SeedData.Biome == BIOME_BADLANDS) {
		return;
	}

	int overlay_count = Pick_Random_UInt(0, Map_Cell_Count() / 100);
	if (SeedData.Biome == BIOME_TEMPERATE || SeedData.Biome == BIOME_PACIFICNW) {
		overlay_count /= 2;
	}
	if (symmetric) {
		overlay_count = std::max(1, overlay_count / copy_count);
	}

	int placed = 0;
	for (int tries = 0; tries < overlay_count * 5 && placed < overlay_count; tries++) {
		Cell base = MapRegionClass::Pick_Random_Map_Cell();
		Cell orb[4];
		int const n = Symmetry_Orbit_Cells(base, sym, orb);
		bool const sand_ok = Map[base].Is_Tile_Clear_To_Sand_LAT();
		bool const clear_ok = !sand_ok && (Map[base].Is_Tile_Clear() || Map[base].Is_Tile_Clear_To_Green_LAT());
		if (!sand_ok && !clear_ok) {
			continue;
		}
		bool all_ok = true;
		for (int k = 0; k < n; k++) {
			CellClass * cellptr = &Map[orb[k]];
			if (!My_In_Radar(orb[k]) || cellptr->Overlay != OVERLAY_NONE || cellptr->Cell_Occupier() != NULL || MapRegionClass::Get_Cell_Data(orb[k]).Inviolate) {
				all_ok = false;
				break;
			}
			if (sand_ok ? !cellptr->Is_Tile_Clear_To_Sand_LAT() : (!cellptr->Is_Tile_Clear() && !cellptr->Is_Tile_Clear_To_Green_LAT())) {
				all_ok = false;
				break;
			}
		}
		if (all_ok) {
			OverlayType const ovl = sand_ok
				? OverlayType(Pick_Random_UInt(0, 4) + OVERLAY_SAND_ROCK_01)
				: OverlayType(Pick_Random_UInt(0, 4) + OVERLAY_CLEAR_ROCK_01);
			for (int k = 0; k < n; k++) {
				CellClass * cellptr = &Map[orb[k]];
				cellptr->Overlay = ovl;
				cellptr->OverlayData = 0;
				cellptr->Recalc_Attributes();
			}
			placed++;
		}
	}
}


/// <summary>
/// Dresses an arctic map with ground cover.
/// This is the tundra and taiga counterpart of Generate_Vegetation. It scatters rough ground,
/// then walks the map planting rough patches, woods and rock fields against the chances that
/// Seed_Arctic_Vegetation left on each cell.
/// </summary>
void MapGeneratorClass::Generate_Arctic_Vegetation(void)
{
	CellClass * cptr;
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	int const copy_count = RMGSymmetry::Copy_Count(sym);

	int rough_count = Pick_Random_UInt(5, 30);
	if (symmetric) {
		rough_count = std::max(2, rough_count / copy_count);
	}
	int placed = 0;
	for (int tries = 0; tries < rough_count * 20 && placed < rough_count; tries++) {
		IsometricTileType rough_tile = IsometricTileType(IsometricTileTypeClass::RoughGround + Pick_Random_UInt(0, 9));
		IsometricTileTypeClass const * rtype = IsometricTileTypes[rough_tile];
		if (sym == RMGSymmetry::Mode::FourWay && (rtype == NULL || rtype->Width != rtype->Height)) {
			continue;
		}
		Cell c = MapRegionClass::Pick_Random_Map_Cell();
		if (rtype != NULL) {
			Cell dest[4];
			int n = 0;
			bool all_ok = true;
			for (int copy = 0; copy < copy_count; copy++) {
				Cell const tc = Symmetry_Transform_Footprint(c, rtype->Width, rtype->Height, sym, copy);
				bool seen = false;
				for (int i = 0; i < n; i++) {
					if (dest[i] == tc) { seen = true; break; }
				}
				if (!seen) {
					if (!Can_Place_Tile(rough_tile, tc, false, false)) {
						all_ok = false;
						break;
					}
					dest[n++] = tc;
				}
			}
			if (all_ok) {
				for (int k = 0; k < n; k++) {
					Place_Tile(rough_tile, dest[k]);
				}
				placed++;
			}
		}
	}

	Clear_Cell_Data_Spreads();

	Map.Reset_Iterator();
	cptr = Map.Iterate();

	int mean_index = SeedData.Biome;
	int means[3] = {
		20, /// Tundra
		20, /// Taiga
		0,  /// Temperate
	};

	while (cptr != NULL) {
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cptr->Fetch_CellID());
		Cell cell = cptr->CellID;
		if ((!symmetric || Is_Canonical_Symmetry_Cell(cell, sym))
			&& cptr->Is_Tile_Clear() && cptr->Ramp == RAMP_NONE && !data.Inviolate) {
			int origin_id = cell.X + cell.Y * MAP_CELL_W;
			if (Random_Fraction() < data.RoughTileChance) {
				Place_Tile_Patch(cptr, IsometricTileTypeClass::RoughTile, Sample_Truncated_Normal(means[mean_index], 15, 4, 60), origin_id, false);
			}
			if (Random_Fraction() < data.ForestChance && !data.Forested && !data.Inviolate) {
				Place_Forest(cptr, Sample_Truncated_Normal(30, 10, 10, 45), Sample_Truncated_Normal(0.2, 0.1, 0.05, 0.4));
			}
			if (Random_Fraction() < data.SandTileChance) {
				Place_Tile_Patch(cptr, IsometricTileTypeClass::Rocks, Sample_Truncated_Normal(means[mean_index], 11, 3, 30), origin_id, false);
			}
		}
		cptr = Map.Iterate();
	}

	Map.Reset_Iterator();
	cptr = Map.Iterate();
	while (cptr != NULL) {
		cptr->Fixup_LAT();
		cptr = Map.Iterate();
	}
}


/// <summary>
/// Plants the woods of a Pacific Northwest map.
/// They come before the green patches here, which then fill the ground between them. On other maps the patches come
/// first, and a wood takes only what they left clear. No wood begins near a player's start, so that a base has room.
/// </summary>
void MapGeneratorClass::Generate_Rain_Forest(void)
{
	int const START_GLADE = 15;

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);

	std::vector<Cell> starts;
	for (int index = 0; index < SeedData.Start_Count(); index++) {
		if (Scen->Is_Valid_Waypoint((WAYPOINT)index)) {
			starts.push_back(Scen->Get_Waypoint_Cell((WAYPOINT)index));
		}
	}
	auto near_start = [&starts](Cell const & cell) {
		for (Cell const & start : starts) {
			if (Cell_Distance_Squared(cell, start) < START_GLADE * START_GLADE) {
				return(true);
			}
		}
		return(false);
	};

	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->Fetch_CellID();
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(cell);

		// The patch pass is to plant no more woods.
		double const chance = data.ForestChance;
		data.ForestChance = 0.0;

		if ((!symmetric || Is_Canonical_Symmetry_Cell(cell, sym))
			&& cptr->Is_Tile_Clear() && cptr->Ramp == RAMP_NONE && cptr->Overlay == OVERLAY_NONE && cptr->Cell_Occupier() == NULL
			&& !data.Inviolate && !data.Forested && !near_start(cell) && Random_Fraction() < chance) {
			Place_Forest(cptr, Sample_Truncated_Normal(45, 12, 22, 70), Sample_Truncated_Normal(0.34, 0.08, 0.2, 0.5));
		}
	}
}


/// <summary>
/// Plants a wood outward from a starting cell.
/// This routine spreads over the ground around the seed cell and plants a tree on only some of
/// what it reaches, which is what gives a wood a dense heart and a thinning edge. Ground it has
/// walked over is remembered, so that woods do not pile up on one another. In the Pacific Northwest
/// it turns the ground it walks over to rough ground, the forest floor.
/// </summary>
/// <param name="cellptr">The cell the wood grows out from.</param>
/// <param name="count">The number of cells the wood may spread over.</param>
/// <param name="density">The chance, from 0 to 1, that a cell reached is given a tree.</param>
void MapGeneratorClass::Place_Forest(CellClass const * cellptr, int count, double density)
{
	CellNode * nodes = new CellNode[10 * count];
	PriorityQueueClass<CellNode> * queue = new PriorityQueueClass<CellNode>(10 * count);
	int i = 0;
	queue->Clear();

	int node_count = 1;
	Cell cell = cellptr->Fetch_CellID();
	nodes->Element = cell;
	nodes->Score = 0;

	MapRegionClass::Get_Cell_Data(cellptr->Fetch_CellID()).Forested = true;

	queue->Insert(*nodes);

	CellNode * node = queue->Extract_Min();

	int min_tree = 1;
	int max_tree = 25;
	if (SeedData.Biome != BIOME_DESERT && SeedData.Biome != BIOME_MUTATED) {
		if (SeedData.Biome == BIOME_TEMPERATE || SeedData.Biome == BIOME_PACIFICNW) {
			max_tree = 20;
		}
	} else {
		min_tree = 21;
	}

	bool const forest_floor = (SeedData.Biome == BIOME_PACIFICNW);
	auto takes_trees = [forest_floor](CellClass const & ground) {
		return(ground.Is_Tile_Clear() || (forest_floor && ground.ITType == IsometricTileTypeClass::RoughTile));
	};

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	while (i < count && node != NULL) {
		CellClass * cptr = &Map[node->Element];
		if (forest_floor) {
			Cell orb[4];
			int const n = Symmetry_Orbit_Cells(node->Element, sym, orb);
			for (int k = 0; k < n; k++) {
				CellClass & ground = Map[orb[k]];
				if (My_In_Radar(orb[k]) && !MapRegionClass::Get_Cell_Data(orb[k]).Inviolate && ground.Is_Tile_Clear() && ground.Ramp == RAMP_NONE
					&& ground.Overlay == OVERLAY_NONE && ground.Cell_Occupier() == NULL) {
					ground.ITType = IsometricTileTypeClass::RoughTile;
				}
			}
		}
		if (takes_trees(*cptr) && cptr->Cell_Occupier() == NULL && cptr->Overlay == OVERLAY_NONE && cptr->Land_Type() != LAND_ROCK) {
			if (Random_Fraction() < density) {
				char tree_name[20];
				int tree_index = Pick_Random_UInt(min_tree, max_tree);
				sprintf(tree_name, "TREE%d%d", tree_index / 10, tree_index % 10);
				TerrainType const ttype = TerrainTypeClass::From_Name(tree_name);
				if (ttype != TERRAIN_NONE) {
					Cell orb[4];
					int const n = Symmetry_Orbit_Cells(node->Element, sym, orb);
					bool const room = Can_Plant_Orbit(orb, n, true);
					for (int k = 0; k < n && room; k++) {
						CellClass * tcptr = &Map[orb[k]];
						if (My_In_Radar(orb[k]) && !MapRegionClass::Get_Cell_Data(orb[k]).Inviolate
							&& takes_trees(*tcptr) && tcptr->Cell_Occupier() == NULL && tcptr->Cell_Terrain(false) == NULL
							&& tcptr->Overlay == OVERLAY_NONE && tcptr->Land_Type() != LAND_ROCK) {
							new TerrainClass(TerrainTypes[ttype], orb[k]);
							MapRegionClass::Get_Cell_Data(orb[k]).Forested = true;
						}
					}
				}
			}
		}

		CellNode * newnode = &nodes[node_count];
		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell newcell = Adjacent_Cell(node->Element, dir);
			if (My_In_Radar(newcell)) {
				MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(newcell);
				if (!data.Forested && !data.Inviolate) {
					newnode->Element = newcell;
					newnode->Score = Get_Forest_Score(cellptr->Fetch_CellID(), newcell);
					data.Forested = true;
					node_count++;
					queue->Insert(*newnode++);
				}
			}
		}

		i++;
		node = queue->Extract_Min();
	}

	delete[] nodes;
	delete queue;
}


/// <summary>
/// Fetches the spread priority of a candidate forest cell.
/// Place_Forest plants in cheapest first order, so this score is what gives a wood its rounded
/// shape and its uneven treeline.
/// </summary>
/// <param name="cell1">The cell the forest is growing out from.</param>
/// <param name="cell2">The candidate cell being considered.</param>
/// <returns>Returns with the score, where a lower score means the cell is reached sooner.</returns>
double MapGeneratorClass::Get_Forest_Score(const Cell & cell1, const Cell & cell2) const
{
	static const double _random_range = 5.0;

	int x = cell1.X - cell2.X;
	int y = cell1.Y - cell2.Y;
	double dist = std::sqrt(x * x + y * y);
	return(RMG_RANDOM_DOUBLE(_random_range) + dist);
}


/// <summary>
/// Grows a patch of one isometric tile type across the ground.
/// This is how the vegetation pass lays down its blotches of green, rough and sand ground. The
/// patch spreads outward from the starting cell over open ground alone, and stops once it has
/// claimed its quota of cells.
/// </summary>
/// <param name="cellptr">The cell the patch grows out from.</param>
/// <param name="ittype">The isometric tile type to lay down.</param>
/// <param name="count">The number of cells the patch may claim.</param>
/// <param name="origin_id">Tag marking a cell as claimed by this patch, so that the patch cannot
/// grow back over itself.</param>
/// <param name="on_pavement">May the patch spread over pavement as well as open ground?</param>
void MapGeneratorClass::Place_Tile_Patch(CellClass * cellptr, IsometricTileType ittype, int count, int origin_id, bool on_pavement)
{
	CellNode * nodes = new CellNode[10 * count];
	PriorityQueueClass<CellNode> * queue = new PriorityQueueClass<CellNode>(10 * count);
	int i = 0;
	queue->Clear();

	int node_count = 1;
	Cell cell = cellptr->Fetch_CellID();
	nodes->Element = cell;
	nodes->Score = 0;

	MapRegionClass::Get_Cell_Data(cellptr->Fetch_CellID()).SpreadID = origin_id;

	queue->Insert(*nodes);

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	CellNode * node = queue->Extract_Min();
	while (i < count && node != NULL) {
		CellClass * cptr = &Map[node->Element];
		cptr->ITType = ittype;
		if (sym != RMGSymmetry::Mode::None) {
			Cell orb[4];
			int const n = Symmetry_Orbit_Cells(node->Element, sym, orb);
			for (int k = 1; k < n; k++) {
				Cell const & tc = orb[k];
				if (My_In_Radar(tc)) {
					CellClass * tcptr = &Map[tc];
					if (!MapRegionClass::Get_Cell_Data(tc).Inviolate
						&& (!SeedData.Is_Mended() || on_pavement || !RMG_Is_Urban_Setback(tc.X, tc.Y))
						&& tcptr->Ramp == RAMP_NONE && tcptr->Overlay == OVERLAY_NONE && tcptr->Cell_Occupier() == NULL
						&& (tcptr->Is_Tile_Clear() || (on_pavement && (tcptr->Is_Tile_Pavement() || tcptr->Is_Tile_Misc_Pavement())))) {
						tcptr->ITType = ittype;
					}
				}
			}
		}

		CellNode * newnode = &nodes[node_count];
		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell newcell = Adjacent_Cell(node->Element, dir);
			if (My_In_Radar(newcell)) {
				CellClass * newcellptr = &Map[newcell];
				if (newcellptr->Is_Tile_Clear() || on_pavement && (newcellptr->Is_Tile_Pavement() || newcellptr->Is_Tile_Misc_Pavement())) {
					if (MapRegionClass::Get_Cell_Data(newcell).SpreadID != origin_id
						&& !MapRegionClass::Get_Cell_Data(newcell).Inviolate
						&& (!SeedData.Is_Mended() || on_pavement || !RMG_Is_Urban_Setback(newcell.X, newcell.Y))
						&& newcellptr->Ramp == RAMP_NONE && newcellptr->Overlay == OVERLAY_NONE && newcellptr->Cell_Occupier() == NULL) {
						newnode->Element = newcell;
						newnode->Score = Get_Tile_Patch_Score(cellptr->Fetch_CellID(), newcell);
						MapRegionClass::Get_Cell_Data(newcell).SpreadID = origin_id;
						node_count++;
						queue->Insert(*newnode++);
					}
				}
			}
		}

		i++;
		node = queue->Extract_Min();
	}

	delete[] nodes;
	delete queue;
}


/// <summary>
/// Fetches the spread priority of a candidate patch cell.
/// Place_Tile_Patch fills in cheapest first order, so this score is what keeps a patch roughly
/// round while leaving its edge ragged.
/// </summary>
/// <param name="cell1">The cell the patch is growing out from.</param>
/// <param name="cell2">The candidate cell being considered.</param>
/// <returns>Returns with the score, where a lower score means the cell is filled sooner.</returns>
double MapGeneratorClass::Get_Tile_Patch_Score(const Cell & cell1, const Cell & cell2) const
{
	static const double _random_range = 5.0;

	int x = cell1.X - cell2.X;
	int y = cell1.Y - cell2.Y;
	double dist = std::sqrt(x * x + y * y);
	return(RMG_RANDOM_DOUBLE(_random_range) + dist);
}


/// <summary>
/// Grows one patch of blue mold on a mutated map.
/// This routine hunts for an unobstructed spot, spreads mold outward from it, then blends the
/// patch into the surrounding ground and dresses it with a little foliage. If nowhere suitable
/// turns up it does nothing rather than force a patch into a bad place.
/// </summary>
void MapGeneratorClass::Generate_Mold(void)
{
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	int const copy_count = RMGSymmetry::Copy_Count(sym);

	Cell mold_origin = CELL_NONE;
	int tries = 0;

	DebugString("Generating mold\n");

	while (mold_origin == CELL_NONE) {
		Cell c = MapRegionClass::Pick_Random_Clear_Map_Cell();
		if (c != Cell(0, 0) && (!symmetric || Is_Canonical_Symmetry_Cell(c, sym))
			&& Is_Cell_Area_Clear(Rect(c.X - 1, c.Y - 1, 3, 3), true)) {
			mold_origin = c;
		}
		if (++tries >= 200) {
			break;
		}
	}

	if (mold_origin == CELL_NONE) {
		return;
	}

	DynamicVectorClass<Cell> cells;
	cells.Set_Growth_Step(500);

	int spread_count = Pick_Random_UInt(30, 150);
	if (symmetric) {
		spread_count = std::max(8, spread_count / copy_count);
	}
	int heap_size = std::max(100, 6 * spread_count);

	CellNode * nodes = new CellNode[heap_size];
	PriorityQueueClass<CellNode> * queue = new PriorityQueueClass<CellNode>(heap_size);
	queue->Clear();

	int marker_index = 1;
	nodes[0].Element = mold_origin;
	nodes[0].Score = 0;
	queue->Insert(nodes[0]);

	CellNode * node = queue->Extract_Min();
	int spread_step = 0;
	while (spread_step < spread_count && node != NULL) {
		CellClass * cptr = &Map[node->Element];
		cptr->ITType = IsometricTileTypeClass::BlueMoldTile;
		cptr->SubTile = 0;
		cells.Add(cptr->CellID);

		CellNode * newnode = &nodes[marker_index];
		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir = FacingType(dir + FACING_90)) {
			Cell newcell = Adjacent_Cell(node->Element, dir);
			if (My_In_Radar(newcell)) {
				MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(newcell);

				bool can_spread = true;
				for (FacingType dir2 = FACING_FIRST; dir2 < FACING_COUNT; dir2 = FacingType(dir2 + FACING_90)) {
					Cell adj = Adjacent_Cell(newcell, dir2);
					CellClass * adjptr = &Map[adj];
					if (!adjptr->Is_Tile_Clear() && adjptr->ITType != IsometricTileTypeClass::BlueMoldTile) {
						can_spread = false;
						break;
					}
				}

				if (can_spread && !data.Inviolate && marker_index < heap_size) {
					newnode->Element = newcell;
					newnode->Score = Get_Spread_Score(mold_origin, newcell, spread_step);
					data.SpreadID = WorkingRegionID;
					marker_index++;
					queue->Insert(*newnode++);
				}
			}
		}

		spread_step++;
		node = queue->Extract_Min();
	}

	if (symmetric) {
		int const base_count = cells.Count();
		for (int s = 0; s < base_count; s++) {
			Cell orb[4];
			int const n = Symmetry_Orbit_Cells(cells[s], sym, orb);
			for (int k = 1; k < n; k++) {
				Cell const & tc = orb[k];
				if (My_In_Radar(tc) && !MapRegionClass::Get_Cell_Data(tc).Inviolate && Map[tc].Is_Tile_Clear() && Map[tc].Overlay == OVERLAY_NONE && Map[tc].ITType != IsometricTileTypeClass::BlueMoldTile) {
					Map[tc].ITType = IsometricTileTypeClass::BlueMoldTile;
					Map[tc].SubTile = 0;
					cells.Add(tc);
				}
			}
		}
	}

	int i;
	for (i = 0; i < cells.Count(); i++) {
		Map[cells[i]].Fixup_LAT();
	}

	int foliage_count = Pick_Random_UInt(0, 4);
	for (i = 0; i < foliage_count; i++) {
		Cell c = CELL_NONE;
		int local_tries = 0;
		while (c == CELL_NONE) {
			c = cells[Pick_Random_UInt(0, cells.Count() - 1)];
			if (Map[c].ITType != IsometricTileTypeClass::BlueMoldTile || (symmetric && !Is_Canonical_Symmetry_Cell(c, sym))) {
				c = CELL_NONE;
			}
			if (++local_tries >= 200) {
				break;
			}
		}

		if (c == CELL_NONE) {
			break;
		}

		bool const do_tree = Random_Fraction() < 0.75;
		char terrain_name[8] = {};
		TerrainType ttype = TERRAIN_NONE;
		if (do_tree) {
			int terrain_index = Pick_Random_UInt(1, 5);
			sprintf(terrain_name, "FONA0%d", terrain_index);
			ttype = TerrainTypeClass::From_Name(terrain_name);
		}
		Cell orb[4];
		int const n = Symmetry_Orbit_Cells(c, sym, orb);
		bool const room = Can_Plant_Orbit(orb, n, true);
		for (int k = 0; k < n && room; k++) {
			Cell const & tc = orb[k];
			if (My_In_Radar(tc) && Map[tc].Cell_Terrain(false) == NULL && Map[tc].Overlay == OVERLAY_NONE && !MapRegionClass::Get_Cell_Data(tc).Inviolate) {
				if (do_tree && ttype != TERRAIN_NONE) {
					new TerrainClass(TerrainTypes[ttype], tc);
				} else if (!do_tree) {
					Map[tc].Overlay = OVERLAY_LARGE_TIBERIUM01;
					Map[tc].OverlayData = 0;
				}
			}
		}
	}

	DebugString("Mold heap size: %d -- Marker Index: %d\n", heap_size, marker_index);

	delete queue;
	delete[] nodes;
}


/// <summary>
/// Grows one crystal deposit within its biome.
/// The seed may be open ground or a cliff face; on a cliff the routine hangs a crystal
/// formation off the rock and spreads out from the foot of it. The finished patch is blended
/// into its surroundings and dressed with a little foliage.
/// </summary>
/// <param name="cell">The cell to seed the deposit at.</param>
void MapGeneratorClass::Generate_Crystals(const Cell & cell)
{
	auto can_grow = [&](Cell const & at) {
		if (SeedData.Biome != BIOME_PACIFICNW) return(true);
		if (!My_In_Radar(at) || !Map[at].Is_Tile_Clear() || Map[at].Overlay != OVERLAY_NONE) return(false);
		Cell orbit[4];
		int const count = Symmetry_Orbit_Cells(at, Symmetry_Mode(), orbit);
		for (int i = 0; i < count; ++i) {
			if (!My_In_Radar(orbit[i]) || !MapRegionClass::CellData::Is_Not_Inviolate(orbit[i])
				|| !Map[orbit[i]].Is_Tile_Clear() || Map[orbit[i]].Overlay != OVERLAY_NONE
				|| !RMG_Near_Contamination(orbit[i])) return(false);
		}
		return(true);
	};
	if (!can_grow(cell)) return;
	bool on_cliff = false;

	Cell cliff_seed = CELL_NONE;
	Cell crystal_origin;

	DebugString("Generating crystal\n");

	if (!Map[cell].Is_Tile_Clear()) {
		on_cliff = true;

		int cliff = Map[cell].ITType - IsometricTileTypeClass::CliffSet;
		if (cliff >= 4 && cliff <= 6) {
			if (Is_Cell_Area_Clear(Rect(cell.X, cell.Y - 1, 2, 1), false) && Pick_Random_UInt(0, 1) == 0) {
				Place_Tile((IsometricTileType)(IsometricTileTypeClass::CrystalCliff), cell, -1, Map[Cell(cell.X, cell.Y + 1)].Height + 4);
				crystal_origin = Cell(cell.X, cell.Y - 1);
				cliff_seed = Cell(cell.X + 1, cell.Y - 1);
			} else {
				if (!Is_Cell_Area_Clear(Rect(cell.X, cell.Y + 2, 2, 1), false)) {
					return;
				}
				Place_Tile((IsometricTileType)(IsometricTileTypeClass::CrystalCliff + 1), cell, -1, Map[Cell(cell.X, cell.Y + 1)].Height + 4);
				crystal_origin = Cell(cell.X, cell.Y + 2);
				cliff_seed = Cell(cell.X + 1, cell.Y + 2);
			}
		} else if (cliff >= 14 && cliff <= 16) {
			if (Is_Cell_Area_Clear(Rect(cell.X - 1, cell.Y, 1, 2), false) && Pick_Random_UInt(0, 1) == 0) {
				Place_Tile((IsometricTileType)(IsometricTileTypeClass::CrystalCliff + 4), cell, -1, Map[Cell(cell.X + 1, cell.Y)].Height + 4);
				crystal_origin = Cell(cell.X - 1, cell.Y);
				cliff_seed = Cell(cell.X - 1, cell.Y + 1);
			} else {
				if (!Is_Cell_Area_Clear(Rect(cell.X + 2, cell.Y, 1, 2), false)) {
					return;
				}
				Place_Tile((IsometricTileType)(IsometricTileTypeClass::CrystalCliff + 5), cell, -1, Map[Cell(cell.X + 1, cell.Y)].Height + 4);
				crystal_origin = Cell(cell.X + 2, cell.Y);
				cliff_seed = Cell(cell.X + 2, cell.Y + 1);
			}
		} else {
			return;
		}
	} else {
		crystal_origin = cell;
	}

	if (crystal_origin == CELL_NONE) {
		return;
	}

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	DynamicVectorClass<Cell> cells;
	cells.Set_Growth_Step(500);
	int spread_count = Pick_Random_UInt(30, 150);
	if (symmetric) {
		spread_count = std::max(8, spread_count / RMGSymmetry::Copy_Count(sym));
	}
	int heap_size = 6 * spread_count;
	if (heap_size < 100) {
		heap_size = 100;
	}

	CellNode *nodes = new CellNode[heap_size];
	PriorityQueueClass<CellNode> *queue = new PriorityQueueClass<CellNode>(heap_size);
	queue->Clear();

	int marker_index = 0;
	if (on_cliff) {
		nodes[0].Element = cliff_seed;
		nodes[0].Score = 0;
		marker_index = 1;
		queue->Insert(nodes[0]);
	}

	CellNode *seed = &nodes[marker_index++];
	seed->Element = crystal_origin;
	seed->Score = 0;
	queue->Insert(*seed);

	CellNode *node = queue->Extract_Min();
	int spread_step = 0;
	while (spread_step < spread_count) {
		if (node == NULL) {
			break;
		}
		CellClass *cptr = &Map[node->Element];
		cptr->ITType = IsometricTileTypeClass::CrystalTile;
		cptr->SubTile = 0;
		cells.Add(cptr->CellID);

		CellNode *newnode = &nodes[marker_index];
		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir = FacingType(dir + FACING_90)) {
			Cell newcell = Adjacent_Cell(node->Element, dir);
			if (My_In_Radar(newcell)) {
				MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(newcell);
				if (Map[newcell].Is_Tile_Clear() && Map[newcell].Overlay == OVERLAY_NONE && marker_index < heap_size && can_grow(newcell)) {
					newnode->Element = newcell;
					newnode->Score = Get_Spread_Score(crystal_origin, newcell, spread_step);
					data.SpreadID = WorkingRegionID;
					marker_index++;
					queue->Insert(*newnode++);
				}
			}
		}

		spread_step++;
		node = queue->Extract_Min();
	}

	if (symmetric) {
		int const base_count = cells.Count();
		for (int s = 0; s < base_count; s++) {
			Cell orb[4];
			int const n = Symmetry_Orbit_Cells(cells[s], sym, orb);
			for (int k = 1; k < n; k++) {
				Cell const & tc = orb[k];
				if (My_In_Radar(tc) && !MapRegionClass::Get_Cell_Data(tc).Inviolate && Map[tc].Is_Tile_Clear() && Map[tc].Overlay == OVERLAY_NONE && Map[tc].ITType != IsometricTileTypeClass::CrystalTile) {
					Map[tc].ITType = IsometricTileTypeClass::CrystalTile;
					Map[tc].SubTile = 0;
					cells.Add(tc);
				}
			}
		}
	}

	int i;
	for (i = 0; i < cells.Count(); i++) {
		Map[cells[i]].Fixup_LAT();
	}

	int foliage_count = Pick_Random_UInt(0, 5);
	for (i = 0; i < foliage_count; i++) {
		Cell c = CELL_NONE;
		int local_tries = 0;
		while (c == CELL_NONE) {
			c = cells[Pick_Random_UInt(0, cells.Count() - 1)];
			if (Map[c].ITType != IsometricTileTypeClass::CrystalTile || MapRegionClass::Get_Cell_Data(c).Inviolate || (symmetric && !Is_Canonical_Symmetry_Cell(c, sym))) {
				c = CELL_NONE;
			}
			if (++local_tries >= 200) {
				break;
			}
		}

		if (c == CELL_NONE) {
			break;
		}

		char terrain_name[8];
		int terrain_index = Pick_Random_UInt(6, 15);
		sprintf(terrain_name, "FONA%d%d", terrain_index / 10, terrain_index % 10);
		TerrainType const ttype = TerrainTypeClass::From_Name(terrain_name);
		if (ttype != TERRAIN_NONE) {
			Cell orb[4];
			int const n = Symmetry_Orbit_Cells(c, sym, orb);
			bool const room = Can_Plant_Orbit(orb, n, true);
			for (int k = 0; k < n && room; k++) {
				Cell const & tc = orb[k];
				if (My_In_Radar(tc) && Map[tc].Cell_Terrain(false) == NULL && Map[tc].Overlay == OVERLAY_NONE && !MapRegionClass::Get_Cell_Data(tc).Inviolate) {
					new TerrainClass(TerrainTypes[ttype], tc);
				}
			}
		}
	}

	DebugString("Mold heap size: %d -- Marker Index: %d\n", heap_size, marker_index);

	delete queue;
	delete[] nodes;
}

double ConditionRedChances[BIOME_COUNT] = {0.5, 0.2, 0.2, 0.6, 0.8, 0.3, 0.1, 0.65};
double ConditionYellowChances[BIOME_COUNT] = {0.5, 0.3, 0.2, 0.5, 0.95, 0.4, 0.15, 0.55};


/// <summary>
/// Scatters settlements across the map.
/// This routine is the civilization pass of the generator. It works out how much settlement
/// the seed asked for, then either grows a full urban area with roads, buildings and traffic,
/// or drops a smaller rural cluster instead. The Pacific Northwest has small towns and rural clusters
/// only. It gives up rather than hunt forever for somewhere to build.
/// </summary>
void MapGeneratorClass::Generate_Urban_Areas(void)
{
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	int const copy_count = RMGSymmetry::Copy_Count(sym);

	int count = Scaled_Content(static_cast<int>((SeedData.Cities * 0.01 + 0.32) * 3));
	if (symmetric && count > 0) {
		count = std::max(1, count / copy_count);
	}
	if (symmetric && SeedData.Is_Mended()) {
		count = RMGTown::Mirrored_Groups(Scaled_Content(RMGTown::Town_Hundredths(SeedData.Cities)), copy_count);
	}
	int const max_tries = Scaled_Content(symmetric ? std::max(4, 10 / copy_count) : 10);
	int const max_iters = Scaled_Content(200);
	int tries = 0;
	int placed = 0;
	int total_iters = 0;

	Init_Dirt_Roads();

	while (true) {
		if (placed >= count || ++total_iters > max_iters) {
			break;
		}
		Cell cell(0, 0);
		int tries_here = 0;
		bool const mended = SeedData.Is_Mended();
		while (true) {
			cell = MapRegionClass::Pick_Random_Clear_Map_Cell();
			if (++tries_here >= 20 && (!mended || tries_here > 60)) break;
			if (cell != Cell(0, 0) && (!symmetric || Is_Canonical_Symmetry_Cell(cell, sym))) {
				bool const open = MapRegionClass::CellData::Is_Not_Inviolate(cell);
				if (mended ? open && Is_Area_Cliff_Free(cell) : open || Is_Area_Cliff_Free(cell)) {
					break;
				}
			}
		}
		if (mended) {
			if (tries_here > 60) {
				if (++tries >= max_tries) {
					break;
				}
				continue;
			}
			tries_here = 1;
		}

		if (SeedData.Biome == BIOME_PACIFICNW || Random_Fraction() < (1.0 - SeedData.Cities * 0.01)) {
			bool const modern_roads = Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT
				&& RMGRoads::Sets::From_Theater().Ready();
			if (RMG_Build_Town(placed, cell)) {
				Generate_Rural_Units(cell);
				placed++;
			} else if (modern_roads && !RMG_Is_In_Town(cell)
				&& RMG_Build_Compact_Hamlet(cell, RMGTerrainSeed ^ 0x484D4C54u ^ (unsigned)(placed * 131 + tries))) {
				Generate_Rural_Units(cell);
				placed++;
			} else if (!modern_roads && !RMG_Is_In_Town(cell) && Generate_Rural_Roads(cell)) {
				Generate_Rural_Buildings(cell);
				Generate_Rural_Units(cell);
				placed++;
			} else {
				tries++;
			}
		} else {
			if (tries_here != 20) {
				int mean_size = 2 * Map.PlayRect.Width * Map.PlayRect.Height / 30;
				if (SeedData.Is_Large_Map()) {
					// A mean far past the largest town would be drawn as if it were half of it.
					mean_size = std::min(mean_size, 2000);
				}
				int size = Sample_Truncated_Normal(mean_size, 300, 100, 2000);
				if (symmetric) {
					size = std::max(100, size / copy_count);
				}
				DynamicVectorClass<Cell> * cells = Create_Urban_Area(cell, size);
				if (cells != NULL) {
					Generate_Urban_Roads(*cells);
					Generate_Urban_Buildings(*cells);
					Generate_Urban_Units(*cells);
					Generate_Urban_Pavement(*cells);
					placed++;
					delete cells;
				}
			}
			tries++;
		}

		if (tries >= max_tries) {
			break;
		}
	}
}


/// <summary>
/// Paves an urban area by flood-filling pavement tiles outward from a seed cell
/// using a priority queue, then trims the border cells and scatters miscellaneous
/// pavement tiles across the result.
/// </summary>
/// <param name="cell">The seed cell to grow the urban area from.</param>
/// <param name="size">The maximum number of cells to process during the flood fill.</param>
/// <returns>The collected urban area cells, or NULL if the area is too small or sparse.</returns>
DynamicVectorClass<Cell> * MapGeneratorClass::Create_Urban_Area(Cell const & cell, int size)
{
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const mirrored = sym != RMGSymmetry::Mode::None && SeedData.Is_Mended();
	// On a mirrored map a town takes only ground whose images can be paved as well, and stays off its own images.
	auto can_mirror = [&](Cell const & own) {
		for (int copy = 1; copy < RMGSymmetry::Copy_Count(sym); copy++) {
			Cell const image = Symmetry_Transform(own, sym, copy);
			if (image == own || !My_In_Radar(image)) {
				return(false);
			}
			CellClass const & ground = Map[image];
			MapRegionClass::CellData const & data = MapRegionClass::Get_Cell_Data(image);
			if (!ground.Is_Tile_Clear() || ground.Overlay != OVERLAY_NONE || ground.Height != Map[own].Height || data.Inviolate || data.SpreadID == 1) {
				return(false);
			}
		}
		return(true);
	};

	Map.Reset_Iterator();
	CellClass * cptr = Map.Iterate();
	while (cptr != NULL) {
		Cell c = cptr->CellID;
		Set_Cell_Data_Spread(c, 0);
		cptr = Map.Iterate();
	}

	if (mirrored && !can_mirror(cell)) {
		return(NULL);
	}

	CellNode * nodes = new CellNode[10 * size];
	PriorityQueueClass<CellNode> * queue = new PriorityQueueClass<CellNode>(10 * size);
	queue->Clear();

	int processed = 0;

	nodes[0].Element = (Cell &)cell;
	nodes[0].Score = 0;
	Set_Cell_Data_Spread(cell, 1);
	int node_count = 1;
	queue->Insert(nodes[0]);

	CellNode * node = queue->Extract_Min();

	DynamicVectorClass<Cell> * cells = new DynamicVectorClass<Cell>;
	cells->Set_Growth_Step(size + 2);

	while (size > processed && node != NULL) {
		Map[node->Element].ITType = IsometricTileTypeClass::PaveTile;
		cells->Add(node->Element);

		CellNode * newnode = &nodes[node_count];
		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell newcell = Adjacent_Cell(node->Element, dir);
			if (My_In_Radar(newcell)) {
				CellClass * newcellptr = &Map[newcell];
				if (newcellptr->Is_Tile_Clear() && newcellptr->Overlay == OVERLAY_NONE) {
					MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(newcell);
					if (data.SpreadID != 1 && !data.Inviolate && (!mirrored || can_mirror(newcell))) {
						newnode->Element = newcell;
						newnode->Score = Get_Urban_Score(cell, newcell);
						Set_Cell_Data_Spread(newcell, 1);
						node_count++;
						queue->Insert(*newnode++);
					}
				}
			}
		}

		processed++;
		node = queue->Extract_Min();
	}

	delete[] nodes;
	delete queue;

	Rect bounds = Get_Cell_Bounding_Rect(*cells);

	if (processed <= 100 || (double)(bounds.Width * bounds.Height) >= (double)cells->Count() * 1.6) {
		for (int j = cells->Count() - 1; j >= 0; j--) {
			Map[(*cells)[j]].ITType = ISOTILE_NONE;
		}
		delete cells;
		return(NULL);
	}

	for (int cell_index = cells->Count() - 1; cell_index >= 0; cell_index--) {
		Cell c = (*cells)[cell_index];
		for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
			Cell newcell = Adjacent_Cell(c, dir);
			if (My_In_Radar(newcell) && Map[newcell].ITType != IsometricTileTypeClass::PaveTile) {
				cells->Delete_Index(cell_index);
			}
		}
	}

	for (int k = 0; k < cells->Count(); k++) {
		MapRegionClass::CellData::Set_Inviolate((*cells)[k]);
	}

	if (sym != RMGSymmetry::Mode::None) {
		int const copy_count = RMGSymmetry::Copy_Count(sym);
		// Also mirror the 1-cell border pavement ring left around trimmed interior cells.
		std::vector<Cell> base_paved;
		for (int k = 0; k < cells->Count(); k++) {
			Cell const c = (*cells)[k];
			base_paved.push_back(c);
			for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const adj = Adjacent_Cell(c, dir);
				if (My_In_Radar(adj) && Map[adj].ITType == IsometricTileTypeClass::PaveTile) {
					base_paved.push_back(adj);
				}
			}
		}
		for (Cell const & c : base_paved) {
			for (int copy = 1; copy < copy_count; copy++) {
				Cell const tc = Symmetry_Transform(c, sym, copy);
				if (My_In_Radar(tc)) {
					CellClass & dst = Map[tc];
					if (dst.Is_Tile_Clear() && dst.Overlay == OVERLAY_NONE && !MapRegionClass::Get_Cell_Data(tc).Inviolate) {
						dst.ITType = IsometricTileTypeClass::PaveTile;
						MapRegionClass::CellData::Set_Inviolate(tc);
					}
				}
			}
		}
	}

	int patch_count = cells->Count() / 3;
	for (int i = 0; i < patch_count; i++) {
		Cell base = (*cells)[Pick_Random_UInt(0, cells->Count() - 1)];
		int tile_variant = Pick_Random_UInt(0, 6);
		int const sz = (tile_variant > 3) ? 2 : 1;
		int const copy_count = RMGSymmetry::Copy_Count(sym);

		bool place = true;
		for (int copy = 0; copy < copy_count && place; copy++) {
			Cell const pt = Symmetry_Transform_Footprint(base, sz, sz, sym, copy);
			for (int m = 0; m < sz && place; m++) {
				for (int n = 0; n < sz; n++) {
					Cell const c(pt.X + m, pt.Y + n);
					if (!My_In_Radar(c) || (tile_variant > 3 && (!MapRegionClass::Get_Cell_Data(c).Inviolate || Map[c].ITType != IsometricTileTypeClass::PaveTile))
						|| (tile_variant <= 3 && (!My_In_Radar(c) || Map[c].Is_Tile_With_Water() || Map[c].Is_Tile_Cliff()))) {
						place = false;
						break;
					}
				}
			}
		}

		if (place) {
			for (int copy = 0; copy < copy_count; copy++) {
				Cell const pt = Symmetry_Transform_Footprint(base, sz, sz, sym, copy);
				Place_Tile((IsometricTileType)(IsometricTileTypeClass::MiscPaveTile + tile_variant), pt, -1, -1);
			}
		}
	}

	return(cells);
}


/// <summary>
/// Fetches the spread priority of a candidate urban cell.
/// Create_Urban_Area paves in cheapest first order, so this score is what gives a town its
/// roughly square plan and its ragged outskirts.
/// </summary>
/// <param name="cell1">The cell the area is growing out from.</param>
/// <param name="cell2">The candidate cell being considered.</param>
/// <returns>Returns with the score, where a lower score means the cell is paved sooner.</returns>
double MapGeneratorClass::Get_Urban_Score(const Cell & cell1, const Cell & cell2) const
{
	static const double _random_range = 3.0;

	int x = cell1.X - cell2.X;
	int y = cell1.Y - cell2.Y;
	double dist = std::max(abs(x), abs(y));
	return(RMG_RANDOM_DOUBLE(_random_range) + dist);
}


/// <summary>
/// Lays the road grid of an urban area.
/// This routine rules roads east to west and then north to south across the town, complete
/// with junctions, medians and end caps. It runs before the buildings go in, since
/// Generate_Urban_Buildings will only build on the pavement this leaves behind.
/// </summary>
/// <param name="cells">The cells of the urban area the road grid is fitted to.</param>
void MapGeneratorClass::Generate_Urban_Roads(const DynamicVectorClass<Cell> & cells)
{
	Rect bounds = Get_Cell_Bounding_Rect(cells);
	RMGSymmetry::Mode const sym = Symmetry_Mode();

	std::vector<std::pair<IsometricTileType, Cell>> run;
	auto lay_run = [&]() {
		if (run.empty() || !My_In_Radar(run.front().second)) return false;
		int const level = Map[run.front().second].Height;
		for (auto const & [tile, at] : run) {
			if (tile < 0 || tile >= IsometricTileTypes.Count() || !IsometricTileTypes[tile]) return false;
			auto const * type = IsometricTileTypes[tile];
			for (int y = 0; y < type->Height; ++y) {
				for (int x = 0; x < type->Width; ++x) {
					Cell const c = at + Cell(x, y);
					if (!My_In_Radar(c) || Map[c].Height != level || Map[c].Overlay != OVERLAY_NONE
						|| Map[c].Cell_Occupier() != nullptr || Map[c].Ramp != RAMP_NONE) return false;
				}
			}
			IsometricTileType images[4];
			Cell anchors[4];
			if (sym != RMGSymmetry::Mode::None && !Can_Mirror_Paved_Tile(tile, at, sym, images, anchors)) return false;
		}
		for (auto const & [tile, at] : run) Place_Symmetric_Paved_Tile(tile, at, sym);
		return true;
	};

	/// Horizontal east-west road bands
	if (bounds.Height > 5) {
		Cell start;
		start.Y = bounds.Y + 2;
		start.X = bounds.X;
		int remaining = bounds.Height - 2;

		while (remaining > 3) {

			Cell junction = Plan_Paved_Road_Junction(start, bounds, FACING_E);
			Cell end = Plan_Paved_Road(junction, bounds, FACING_E);

			if (end != Cell(0, 0) && junction != Cell(0, 0) && (end.X - junction.X) >= 6) {
				run.clear();

				/// Left road cap / start piece
				if (Can_Place_Paved_Road(Rect(junction.X - 4, junction.Y, 4, 3), false, false) && Pick_Random_UInt(0, 1)) {
					run.emplace_back((IsometricTileType)(IsometricTileTypeClass::PavedRoads + 9), junction - Cell(3, 0));
				} else {
					run.emplace_back((IsometricTileType)(IsometricTileTypeClass::PavedRoadEnds + 2), junction);
				}

				/// Fill straight horizontal road
				for (int x = 0; x < end.X - junction.X - 1; x++) {
					run.emplace_back(IsometricTileTypeClass::PavedRoads, junction + Cell(x + 1, 0));
				}

				/// Right road cap / end piece
				if (Can_Place_Paved_Road(Rect(end.X, end.Y, 4, 3), false, false) && Pick_Random_UInt(0, 1)) {
					run.emplace_back((IsometricTileType)(IsometricTileTypeClass::PavedRoads + 10), end);
				} else {
					run.emplace_back(IsometricTileTypeClass::PavedRoadEnds, end);
				}

				int const advance = lay_run() ? 10 : 2;
				remaining -= advance;
				start.Y += advance;
			} else {
				start.Y += 2;
				remaining -= 2;
			}
		}
	}

	/// Vertical north-south road bands
	if (bounds.Width > 8) {

		int remaining = bounds.Width - 5;
		Cell start(bounds.X + 5, bounds.Y);

		while (remaining > 3) {

			Cell cursor = Plan_Paved_Road_Junction(start, bounds, FACING_S);
			Cell end = Plan_Paved_Road(cursor, bounds, FACING_S);

			run.clear();
			bool valid = cursor != Cell(0, 0) && end.Y - cursor.Y >= 6;
			bool const allow_medians = IsometricTileTypeClass::Medians != ISOTILE_INVALID;
			auto add_road = [&](int piece, Cell const & at) {
				run.emplace_back(IsometricTileType(IsometricTileTypeClass::PavedRoads + piece), at);
			};
			auto add_median = [&](int piece, Cell const & at) {
				run.emplace_back(IsometricTileType(IsometricTileTypeClass::Medians + piece), at);
			};
			if (valid) {
				Rect approach(cursor.X, cursor.Y - 3, 3, 4);
				if (Can_Place_Paved_Road(approach, false, false) && Pick_Random_UInt(0, 1)) {
					add_road(13, cursor - Cell(0, 3));
				} else if (Can_Place_Paved_Road_Junction(approach)) {
					add_road(5, cursor - Cell(0, 3));
					add_road(1, cursor);
				} else if (Can_Place_Paved_Road(Rect(cursor.X, cursor.Y, 3, 2), false, false)) {
					run.emplace_back(IsometricTileType(IsometricTileTypeClass::PavedRoadEnds + 1), cursor);
				} else {
					valid = false;
				}
			}
			int median_start = -1;
			auto finish_median = [&]() {
				if (median_start >= 0 && cursor.Y - median_start >= 3) {
					for (int y = median_start; y < cursor.Y; ++y) {
						add_median(y == median_start ? 5 : y == cursor.Y - 1 ? 3 : 4, Cell(cursor.X + 1, y));
					}
				}
				median_start = -1;
			};
			bool capped = false;
			for (++cursor.Y; valid && cursor.Y < end.Y; ++cursor.Y) {
				if (Can_Place_Paved_Road(Rect(cursor.X, cursor.Y, 3, 1), false, false)) {
					add_road(1, cursor);
					continue;
				}
				Rect crossing(cursor.X, cursor.Y, 3, 4);
				if (!Can_Place_Paved_Road_Junction(crossing)) {
					valid = false;
					break;
				}
				finish_median();
				if (end.Y - cursor.Y < 4) {
					add_road(7, cursor);
					capped = true;
					break;
				}
				add_road(3, cursor);
				if (allow_medians) {
					median_start = cursor.Y + 3;
					for (int dx : {-1, 3}) {
						bool ew_road = true;
						for (int dy = 0; dy < 3; ++dy) {
							Cell const c(cursor.X + dx, cursor.Y + dy);
							if (!My_In_Radar(c) || Map[c].ITType != IsometricTileTypeClass::PavedRoads) {
								ew_road = false;
								break;
							}
						}
						if (ew_road && Can_Place_Paved_Road(Rect(cursor.X + dx, cursor.Y, 1, 3), true, false)) {
							add_median(12, cursor + Cell(dx, 0));
						}
					}
				}
				cursor.Y += 2;
			}
			if (valid && !capped) {
				finish_median();
				if (Can_Place_Paved_Road(Rect(cursor.X, cursor.Y, 3, 4), false, false) && Pick_Random_UInt(0, 1)) {
					add_road(12, cursor);
				} else if (Can_Place_Paved_Road(Rect(cursor.X, cursor.Y, 3, 1), false, false)) {
					run.emplace_back(IsometricTileType(IsometricTileTypeClass::PavedRoadEnds + 3), cursor);
				} else {
					valid = false;
				}
			}
			int const advance = valid && lay_run() ? 10 : 2;
			start.X += advance;
			remaining -= advance;
		}
	}
}


/// <summary>
/// Places civilian buildings across an urban area.
/// This routine fills the pavement laid down by Generate_Urban_Roads with city blocks, giving
/// each building the worn look the biome calls for. Landmarks that should appear only once are
/// dropped from the pool as soon as they have been placed.
/// </summary>
/// <param name="cells">The cells of the urban area available to build on.</param>
void MapGeneratorClass::Generate_Urban_Buildings(const DynamicVectorClass<Cell> & cells)
{
	static char const * _names[] = {
		"CITY01",
		"CITY02",
		"CITY03",
		"CITY04",
		"CITY05",
		"CITY06",
		"CITY07",
		"CITY08",
		"CITY09",
		"CITY10",
		"CITY11",
		"CITY12",
		"CITY13",
		"CITY14",
		"CITY15",
		"CITY16",
		"CITY17",
		"CITY18",
		"CAHOSP",
		"CAOIILD",
		"CAMACH",
		"CAAIRP"
	};

	int count = Pick_Random_UInt(cells.Count() / 20, cells.Count() / 10) / 2;
	int tries = 0;
	int placed = 0;

	DynamicVectorClass<char *> names;
	for (int i = 0; i < ARRAY_SIZE(_names); i++) {
		// The original list ends with CAHOSP, the nineteenth.
		if (i < 19 || (Definitive_Map_Dressing() && !Rulesets::Is_Definitive())) {
			names.Add((char *&)_names[i]);
		}
	}

	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (neutral == NULL) {
		return;
	}
	RMGSymmetry::Mode const sym = Symmetry_Mode();

	if (count > 0) {
		while (true) {
			if (tries >= 2 * count || names.Count() <= 1) {
				break;
			}
			int name_index = Pick_Random_UInt(0, names.Count() - 1);
			StructType bindex = BuildingTypeClass::From_Name(names[name_index]);
			// Definitive places tech structures and bridge repair huts in their own passes.
			if (bindex == STRUCT_NONE
				|| (Rulesets::Is_Definitive() && !RMGHut::Allowed_In_Town_Dressing(BuildingTypes[bindex]->IsBridgeRepairHut, Is_Tech_Structure_Type(BuildingTypes[bindex])))) {
				names.Delete_Index(name_index);
				tries++;
				continue;
			}
			if (sym == RMGSymmetry::Mode::FourWay && !Has_Symmetric_Footprint(BuildingTypes[bindex])) {
				names.Delete_Index(name_index);
				tries++;
				continue;
			}

			BuildingTypeClass * btype = BuildingTypes[bindex];
			auto site_ok = [&](Cell const & anchor) -> bool {
				Cell const * list = btype->Occupy_List(true);
				while (*list != REFRESH_EOL) {
					CellClass * cellptr = &Map[anchor + *list];
					if ((!cellptr->Is_Tile_Pavement() && !cellptr->Is_Tile_Misc_Pavement())
						|| cellptr->Cell_Occupier() != NULL
						|| cellptr->Land_Type() == LAND_ROCK
						|| !Map.In_Local_Radar(cellptr)) {
						return(false);
					}
					list++;
				}
				return(true);
			};

			double condition_red_chance = ConditionRedChances[SeedData.Biome];
			double condition_yellow_chance = ConditionYellowChances[SeedData.Biome];
			double health_ratio = 1.0;
			if (name_index < 18 || !Definitive_Map_Dressing()) {
				if (Random_Fraction() < condition_red_chance) {
					health_ratio = Rule->ConditionRed;
				} else if (Random_Fraction() < condition_yellow_chance) {
					health_ratio = Rule->ConditionYellow;
				}
			}

			int tries_here = 0;
			bool was_placed = false;
			while (!was_placed && tries_here < 60) {
				Cell building_cell = cells[Pick_Random_UInt(0, cells.Count() - 1)];
				if (Place_Building_Orbit(bindex, neutral, building_cell, health_ratio, sym, Definitive_Map_Dressing(), site_ok)) {
					was_placed = true;
					placed++;
					if (name_index >= 18) {
						names.Delete_Index(name_index);
					}
				}
				tries_here++;
			}

			tries++;
			if (placed >= count) {
				break;
			}
		}
	}
}


/// <summary>
/// Scatters civilian traffic through an urban area.
/// This routine populates a finished town with a handful of neutral pedestrians and vehicles.
/// How many turn up, and how battered they are, follows from the biome -- a mutated map keeps
/// few civilians and most of those are in poor shape.
/// </summary>
/// <param name="cells">The cells of the urban area the civilians may occupy.</param>
void MapGeneratorClass::Generate_Urban_Units(const DynamicVectorClass<Cell> & cells)
{
	static char const * _names[] = {
		"CIV1",
		"CIV2",
		"CIV3",
		"PICK",
		"WINI",
		"BUS",
		"CAR"
	};

	static int _max_counts[BIOME_COUNT] = {
		4, /// Tundra
		6, /// Taiga
		6, /// Temperate
		3, /// Desert
		2, /// Mutated
		4, /// Pacific Northwest
		6, /// Tokyo
		2
	};

	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (neutral == NULL) {
		return;
	}
	int count = Pick_Random_UInt(1, _max_counts[SeedData.Biome]);
	RMGSymmetry::Mode const sym = Symmetry_Mode();

	int tries = 0;
	int placed = 0;

	if (count > 0) {
		while (true) {
			if (tries >= 2 * count) {
				break;
			}

			int unit_index = Pick_Random_UInt(0, ARRAY_SIZE(_names) - 1);
			double condition_red_chance = ConditionRedChances[SeedData.Biome];
			double condition_yellow_chance = ConditionYellowChances[SeedData.Biome];
			double health_ratio = 1.0;
			if (Random_Fraction() < condition_red_chance) {
				health_ratio = Rule->ConditionRed;
			} else if (Random_Fraction() < condition_yellow_chance) {
				health_ratio = Rule->ConditionYellow;
			}
			FacingType const base_facing = (FacingType)Pick_Random_UInt(FACING_FIRST, FACING_COUNT - 1);

			int tries_here = 0;
			bool was_placed = false;
			while (!was_placed && tries_here < 60) {
				Cell unit_cell = cells[Pick_Random_UInt(0, cells.Count() - 1)];
				Cell orb[4];
				int const n = Symmetry_Orbit_Cells(unit_cell, sym, orb);
				bool all_free = true;
				for (int k = 0; k < n; k++) {
					if (!Map.In_Local_Radar(orb[k]) || Map[orb[k]].Cell_Occupier() != NULL) {
						all_free = false;
						break;
					}
				}
				if (all_free) {
					FootClass * spawned[4] = {NULL, NULL, NULL, NULL};
					bool all_unlimbo = true;
					for (int k = 0; k < n; k++) {
						FootClass * foot = NULL;
						if (unit_index <= 2) {
							foot = new InfantryClass(InfantryTypes[InfantryTypeClass::From_Name(_names[unit_index])], neutral);
						} else {
							foot = new UnitClass(UnitTypes[UnitTypeClass::From_Name(_names[unit_index])], neutral);
						}
						Dir256 const dir = (Dir256)(Symmetry_Facing(base_facing, sym, k) * DIR_STEP_8);
						if (!foot->Unlimbo(Coord(orb[k]), dir)) {
							delete foot;
							all_unlimbo = false;
							for (int j = k - 1; j >= 0; j--) {
								spawned[j]->Limbo();
								delete spawned[j];
							}
							break;
						}
						spawned[k] = foot;
					}
					if (all_unlimbo) {
						for (int k = 0; k < n; k++) {
							spawned[k]->Strength = spawned[k]->TClass->MaxStrength * health_ratio;
							spawned[k]->Mark(MARK_CHANGE);
						}
						was_placed = true;
						placed++;
					}
				}
				tries_here++;
			}

			tries++;
			if (placed >= count) {
				break;
			}
		}
	}
}


/// <summary>
/// Determines if the ground around a cell is free of cliffs.
/// This routine is used when the generator is looking for somewhere to drop a settlement -- a
/// town wants a decent patch of open ground, not a cliff face through the middle of it.
/// </summary>
/// <param name="cell">The center of the area to examine.</param>
/// <returns>bool; Is the surrounding ground free of cliffs?</returns>
bool MapGeneratorClass::Is_Area_Cliff_Free(const Cell & cell)
{
	int yy = cell.Y;
	int xx = cell.X;

	int xmin = xx - 7;
	int ymin = yy - 7;
	int xmax = xx + 7;
	int ymax = yy + 7;

	for (int x = xmin; x < xmax; x++) {
		for (int y = ymin; y < ymax; y++) {
			if (Map[Cell(x, y)].Is_Tile_Cliff()) {
				return(false);
			}
		}
	}
	return(true);
}


/// <summary>
/// Stamps an isometric tile onto the map.
/// This routine covers the whole footprint of a multi-cell tile, so the generator can lay down
/// a cliff, a road piece or a block of pavement with one call. Any part of the footprint that
/// falls off the map is quietly skipped.
/// </summary>
/// <param name="ittype">The isometric tile type to stamp down.</param>
/// <param name="cell">The top left cell of the tile's footprint.</param>
/// <param name="region">The generator region the covered cells are credited to.</param>
/// <param name="height">The height to lay the tile at, or -1 to leave heights alone.</param>
void MapGeneratorClass::Place_Tile(IsometricTileType ittype, const Cell & cell, int region, int height)
{
	IsometricTileTypeClass * itype = IsometricTileTypes[ittype];
	IsoTileSet * set = (IsoTileSet *)itype->Get_Image_Data();
	if (set != NULL) {
		for (int y = 0; y < itype->Height; y++) {
			for (int x = 0; x < itype->Width; x++) {
				Cell ncell = cell + Cell(x, y);
				if (My_In_Radar(ncell)) {
					CellClass * cptr = &Map[ncell];
					int subtile = itype->SubTile_Index(x, y);
					IsoTileRecord const * record = set->Fetch_Record_Pointer_Unsafe(subtile);
					if (record != NULL) {
						cptr->ITType = itype->HeapID;
						cptr->SubTile = subtile;
						if (height != -1) {
							cptr->Height = height + record->Height - 4;
						}
						cptr->Ramp = record->RampType;
						MapRegionClass::CellData::Set_Region(ncell, region);
					}
				}
			}
		}
	}
}


/// <summary>
/// Finds the cell a paved road run should start from.
/// This routine walks outward until it reaches paved ground that will take a road, then backs
/// off by a random amount. Generate_Urban_Roads pairs it with Plan_Paved_Road to fix both ends
/// of every road in the grid.
/// </summary>
/// <param name="cell">The cell to start walking from.</param>
/// <param name="rect">The bounding rectangle of the urban area the road must stay inside.</param>
/// <param name="dir">The direction the road runs -- FACING_E or FACING_S.</param>
/// <returns>Returns with the junction cell found. Otherwise, Cell(0,0) is returned if the walk
/// left the area first.</returns>
Cell MapGeneratorClass::Plan_Paved_Road_Junction(Cell const & cell, Rect const & rect, FacingType dir)
{
	Cell wcell = cell;

	int margin_x = 0;
	int margin_y = 0;
	int margin_width = 0;
	int margin_height = 0;
	Rect tile_size(0, 0, 0, 0);

	bool south = dir == FACING_S;

	if (dir == FACING_E) {
		tile_size = Rect(0, 0, 1, 3);
		margin_y = -3;
		margin_height = 6;
	} else {
		tile_size = Rect(0, 0, 3, 1);
		margin_x = -3;
		margin_width = 6;
	}

	while (true) {
		if (!(wcell.X < rect.X + rect.Width && wcell.Y < rect.Y + rect.Height)) return(Cell(0, 0));
		if (Map[wcell].ITType == IsometricTileTypeClass::PaveTile) {
			break;
		}
		wcell = Adjacent_Cell(wcell, dir);
	}

	while (true) {
		if (!(wcell.X < rect.X + rect.Width && wcell.Y < rect.Y + rect.Height)) return(Cell(0, 0));
		if (Can_Place_Paved_Road(Rect(margin_x + wcell.X, margin_y + wcell.Y, margin_width + tile_size.Width, margin_height + tile_size.Height), south, south)) {
			break;
		}
		wcell = Adjacent_Cell(wcell, dir);
	}

	int length = std::max(wcell.Y - cell.Y, wcell.X - cell.X);
	if (length > 0) {
		int shorten = Pick_Random_UInt(0, length);
		while (shorten > 0) {
			Cell back = Adjacent_Cell(wcell, Facing_Sub(dir, FACING_180));
			if (!Can_Place_Paved_Road(Rect(margin_x + back.X, margin_y + back.Y, margin_width + tile_size.Width, margin_height + tile_size.Height), false, false)) break;
			wcell = back;
			shorten--;
		}
	}

	return(wcell);
}


/// <summary>
/// Finds the far end of a paved road run.
/// This routine walks outward from the junction cell for as long as road may legally be laid
/// and the run stays within the town, then backs off. A long road is trimmed by a random
/// amount so that the road grid does not look stamped out.
/// </summary>
/// <param name="cell">The cell the road run starts from.</param>
/// <param name="rect">The bounding rectangle of the urban area the road must stay inside.</param>
/// <param name="dir">The direction the road runs -- FACING_E or FACING_S.</param>
/// <returns>Returns with the cell the road run ends at.</returns>
Cell MapGeneratorClass::Plan_Paved_Road(Cell const & cell, Rect const & rect, FacingType dir)
{
	bool south = dir == FACING_S;
	Cell wcell = cell;

	Rect margins(0, 0, 0, 0);
	Rect tile_size(0, 0, 0, 0);

	if (dir == FACING_E) {
		tile_size = Rect(0, 0, 1, 3);
		margins.Y = -3;
		margins.Height = 6;
	} else {
		tile_size = Rect(0, 0, 3, 1);
		margins.X = -3;
		margins.Width = 6;
	}

	while (true) {
		if (!(wcell.X < rect.X + rect.Width + 1 && wcell.Y < rect.Y + rect.Height + 1)) break;
		if (!Can_Place_Paved_Road(Rect(margins.X + wcell.X, margins.Y + wcell.Y, margins.Width + tile_size.Width, margins.Height + tile_size.Height), south, south)) {
			break;
		}
		wcell = Adjacent_Cell(wcell, dir);
	}

	wcell = Adjacent_Cell(wcell, Facing_Sub(dir, FACING_180));

	int length = std::max(wcell.X - cell.X, wcell.Y - cell.Y);
	if (length > 6) {
		int shorten = Pick_Random_UInt(0, 3);
		while (shorten > 0) {
			Cell back = Adjacent_Cell(wcell, Facing_Sub(dir, FACING_180));
			shorten--;
			wcell = back;
		}
	}

	return(wcell);
}


/// <summary>
/// Determines if an area of the map is clear ground.
/// This routine is used before dropping down something that needs elbow room -- a mold seed,
/// or the ground beside a crystal cliff face. Any part of the area lying off the map counts
/// against it.
/// </summary>
/// <param name="rect">The area of cells to examine.</param>
/// <param name="check_data">Should cells the generator has protected be rejected too?</param>
/// <returns>bool; Is the whole area clear?</returns>
bool MapGeneratorClass::Is_Cell_Area_Clear(Rect const & rect, bool check_data)
{
	if (My_In_Radar(Cell(rect.X, rect.Y)) &&
		My_In_Radar(Cell(rect.X + rect.Width - 1, rect.Y)) &&
		My_In_Radar(Cell(rect.X, rect.Y + rect.Height - 1)) &&
		My_In_Radar(Cell(rect.X + rect.Width - 1,rect.Y + rect.Height - 1))) {
		for (int y = rect.Y; y < rect.Y + rect.Height; y++) {
			for (int x = rect.X; x < rect.X + rect.Width; x++) {
				CellClass *cptr = &Map[Cell(x,y)];
				if (!cptr->Is_Tile_Clear()) {
					return(false);
				}
				if (check_data && !MapRegionClass::CellData::Is_Not_Inviolate(cptr->CellID)) {
					return(false);
				}
				if (cptr->Overlay != OVERLAY_NONE) {
					return(false);
				}
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Determines if a paved road may be laid over an area.
/// The urban road planner uses this routine both to walk a road out to its full length and to
/// decide whether a junction or a cap will fit, so the caller states which kinds of road tile
/// it is willing to build over.
/// </summary>
/// <param name="rect">The area of cells the road would cover.</param>
/// <param name="overlap_road">May road already laid be built over?</param>
/// <param name="overlap_road_end">May an end cap already laid be built over?</param>
/// <returns>bool; May the road be placed here?</returns>
bool MapGeneratorClass::Can_Place_Paved_Road(Rect const & rect, bool overlap_road, bool overlap_road_end)
{
	if (My_In_Radar(Cell(rect.X, rect.Y)) &&
		My_In_Radar(Cell(rect.X + rect.Width - 1, rect.Y)) &&
		My_In_Radar(Cell(rect.X, rect.Y + rect.Height - 1)) &&
		My_In_Radar(Cell(rect.X + rect.Width - 1, rect.Y + rect.Height - 1))) {

		for (int y = rect.Y; y < rect.Y + rect.Height; y++) {
			for (int x = rect.X; x < rect.X + rect.Width; x++) {
				CellClass * cptr = &Map[Cell(x, y)];
				if (cptr->Is_Tile_Paved_Road()) {
					if (!overlap_road) {
						return(false);
					}
				} else if (cptr->Is_Tile_Paved_Road_End()) {
					if (!overlap_road_end) {
						return(false);
					}
				} else if (!cptr->Is_Tile_Clear() && !cptr->Is_Tile_Misc_Pavement() && !cptr->Is_Tile_Pavement()) {
					return(false);
				}
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Determines if a paved road end cap may be laid over an area.
/// This is the level ground variant of Can_Place_Paved_Road -- an end cap cannot straddle a
/// slope, so every cell of the area must sit at the same height.
/// </summary>
/// <param name="rect">The area of cells the end cap would cover.</param>
/// <param name="overlap_road">May road already laid be built over?</param>
/// <returns>bool; May the end cap be placed here?</returns>
bool MapGeneratorClass::Can_Place_Paved_Road_End(Rect const & rect, bool overlap_road)
{
	if (My_In_Radar(Cell(rect.X, rect.Y)) &&
		My_In_Radar(Cell(rect.X + rect.Width - 1, rect.Y)) &&
		My_In_Radar(Cell(rect.X, rect.Y + rect.Height - 1)) &&
		My_In_Radar(Cell(rect.X + rect.Width - 1, rect.Y + rect.Height - 1))) {

		int height = Map[Cell(rect.X, rect.Y)].Height;

		for (int y = rect.Y; y < rect.Y + rect.Height; y++) {
			for (int x = rect.X; x < rect.X + rect.Width; x++) {
				CellClass * cptr = &Map[Cell(x, y)];
				if (cptr->Height != height) {
					return(false);
				}
				if (cptr->Is_Tile_Paved_Road() || cptr->Is_Tile_Paved_Road_End()) {
					if (!overlap_road) {
						return(false);
					}
				} else if (!cptr->Is_Tile_Clear() && !cptr->Is_Tile_Misc_Pavement() && !cptr->Is_Tile_Pavement()) {
					return(false);
				}
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Fetches the rectangle that encloses a group of cells.
/// </summary>
/// <param name="cells">The cells to enclose.</param>
/// <returns>Returns with the smallest rectangle that holds every one of the cells.</returns>
Rect MapGeneratorClass::Get_Cell_Bounding_Rect(const DynamicVectorClass<Cell> & cells)
{
	Cell cmin;
	Cell cmax;
	cmin.X = 999;
	cmax.X = 0;
	cmin.Y = 999;
	cmax.Y = 0;
	for (int i = cells.Count() - 1; i >= 0; i--) {
		Cell cell = cells[i];
		cmin.X = std::min(cell.X, cmin.X);
		cmin.Y = std::min(cell.Y, cmin.Y);
		cmax.X = std::max(cell.X, cmax.X);
		cmax.Y = std::max(cell.Y, cmax.Y);
	}
	return(Rect(cmin.X, cmin.Y, (cmax.X - cmin.X) + 1, (cmax.Y - cmin.Y) + 1));
}


/// <summary>
/// Determines if a paved road junction will fit.
/// A junction has to grow out of road that is already there, so the ground it would take
/// over must be paved road or median, and the row it would spill onto must be free for it.
/// </summary>
/// <param name="rect">The area the junction would cover.</param>
/// <returns>bool; Will the junction fit?</returns>
bool MapGeneratorClass::Can_Place_Paved_Road_Junction(Rect & rect)
{
	if (My_In_Radar(Cell(rect.X, rect.Y)) &&
		My_In_Radar(Cell(rect.X + rect.Width - 1, rect.Y)) &&
		My_In_Radar(Cell(rect.X, rect.Y + rect.Height - 1)) &&
		My_In_Radar(Cell(rect.X + rect.Width - 1,rect.Y + rect.Height - 1))) {

		for (int y = rect.Y; y < rect.Y + 3; y++) {
			for (int x = rect.X; x < rect.X + 3; x++) {
				CellClass * cptr = &Map[Cell(x, y)];
				if ((cptr->ITType < IsometricTileTypeClass::PavedRoads || cptr->ITType > IsometricTileTypeClass::PavedRoads + 1) && !cptr->Is_Tile_Road_Median()) {
					return(false);
				}
			}
		}
		for (int x = rect.X; x < rect.X + 3; x++) {
			CellClass * cptr = &Map[Cell(x, rect.Y + 3)];
			if (!cptr->Is_Tile_Pavement() && !cptr->Is_Tile_Clear() && !cptr->Is_Tile_Misc_Pavement()) {
				return(false);
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Weathers a city's pavement with scattered patches.
/// This routine is used to break up the flat sameness of a large paved area. Patches of the
/// alternate pavement tiles are laid over it wherever one of the stock patch shapes will
/// fit, in proportion to how much pavement there is.
/// </summary>
/// <param name="cells">The paved cells that may serve as patch anchors.</param>
void MapGeneratorClass::Generate_Urban_Pavement(DynamicVectorClass<Cell> & cells)
{
	Rect sizes[5] = {
		Rect(0, 0, 6, 4),
		Rect(0, 0, 4, 6),
		Rect(0, 0, 4, 4),
		Rect(0, 0, 4, 2),
		Rect(0, 0, 2, 4)
	};

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	int const copy_count = RMGSymmetry::Copy_Count(sym);
	int count = cells.Count() / 50;
	int placed = 0;

	for (int tries = 0; tries < 10 * count && placed < count; tries++) {
		Cell cell = cells[Pick_Random_UInt(0, cells.Count() - 1)];
		int size = 0;
		bool place = false;
		Rect area(cell.X, cell.Y, 0, 0);
		Rect copy_areas[4];
		int copy_n = 0;
		while (true) {
			if (size >= 5) {
				break;
			}
			area.Width = sizes[size].Width;
			area.Height = sizes[size].Height;
			copy_n = 0;
			bool all_ok = true;
			for (int copy = 0; copy < copy_count && all_ok; copy++) {
				int tw = area.Width;
				int th = area.Height;
				Transform_Footprint_Dims(area.Width, area.Height, sym, copy, tw, th);
				Cell const pt = Symmetry_Transform_Footprint(Cell(area.X, area.Y), area.Width, area.Height, sym, copy);
				Rect const ak(pt.X, pt.Y, tw, th);
				bool seen = false;
				for (int j = 0; j < copy_n; j++) {
					if (copy_areas[j].X == ak.X && copy_areas[j].Y == ak.Y && copy_areas[j].Width == ak.Width && copy_areas[j].Height == ak.Height) {
						seen = true;
						break;
					}
					if (Rects_Overlap(copy_areas[j], ak)) {
						all_ok = false;
						break;
					}
				}
				if (all_ok && !seen) {
					if (!Can_Place_Misc_Pavement(ak)) {
						all_ok = false;
						break;
					}
					copy_areas[copy_n++] = ak;
				}
			}
			if (all_ok && copy_n > 0) {
				place = true;
			}
			size++;
			if (place) {
				break;
			}
		}
		if (place) {
			IsometricTileType tile = (IsometricTileType)(Pick_Random_UInt(0, 5) + IsometricTileTypeClass::MiscPaveTile + 8);
			for (int k = 0; k < copy_n; k++) {
				Rect const & ak = copy_areas[k];
				for (int y = 0; y < ak.Height / 2; y++) {
					for (int x = 0; x < ak.Width / 2; x++) {
						Place_Tile(tile, Cell(ak.X + 2 * x, ak.Y + 2 * y));
					}
				}
			}
			placed++;
		}
	}
}


/// <summary>
/// Determines if a patch of decorative pavement will fit.
/// The ground has to be paved already and clear of anything standing on it, since the patch
/// only changes how the pavement looks and not what may be built there.
/// </summary>
/// <param name="rect">The area the patch would cover.</param>
/// <returns>bool; Will the patch fit?</returns>
bool MapGeneratorClass::Can_Place_Misc_Pavement(Rect const & rect)
{
	if (My_In_Radar(Cell(rect.X, rect.Y)) &&
		My_In_Radar(Cell((rect.X - 1) + rect.Width, rect.Y)) &&
		My_In_Radar(Cell(rect.X, (rect.Y - 1) + rect.Height)) &&
		My_In_Radar(Cell((rect.X - 1) + rect.Width, (rect.Y - 1) + rect.Height))) {

		for (int y = rect.Y; y < rect.Y + rect.Height; y++) {
			for (int x = rect.X; x < rect.X + rect.Width; x++) {
				CellClass *cptr = &Map[Cell(x,y)];
				IsometricTileType itype = cptr->ITType;
				if (!cptr->Is_Tile_Pavement() && (itype < IsometricTileTypeClass::MiscPaveTile || itype > IsometricTileTypeClass::MiscPaveTile + 7)) {
					return(false);
				}
				if (cptr->Cell_Occupier() != NULL) {
					return(false);
				}
			}
		}
		return(true);
	}
	return(false);
}


/// <summary>
/// Determines if a tile will fit where it is wanted.
/// The generator asks this routine before laying anything down. The ground the tile would
/// cover must be clear and sloped the way the tile expects; the caller may also insist that
/// no other tile has spoken for it, and that the whole tile lands inside the map.
/// </summary>
/// <param name="ittype">The isometric tile type to test.</param>
/// <param name="cell">The cell the tile would be anchored at.</param>
/// <param name="collision">Should ground another tile has claimed be refused?</param>
/// <param name="in_map">Must the whole tile land inside the map?</param>
/// <returns>bool; Will the tile fit?</returns>
bool MapGeneratorClass::Can_Place_Tile(IsometricTileType ittype, Cell const & cell, bool collision, bool in_map)
{
	IsometricTileTypeClass * itype = IsometricTileTypes[ittype];
	IsoTileSet * set = (IsoTileSet *)itype->Get_Image_Data();
	if (set != NULL) {
		for (int y = 0; y < itype->Height; y++) {
			for (int x = 0; x < itype->Width; x++) {
				Cell ncell = cell + Cell(x, y);
				if (My_In_Radar(ncell)) {
					CellClass * cptr = &Map[ncell];
					int subtile = itype->SubTile_Index(x, y);
					IsoTileRecord const * record = set->Fetch_Record_Pointer_Unsafe(subtile);
					if (record != NULL) {
						if ((!cptr->Is_Tile_Clear() && !cptr->Is_Tile_Ramp()) || cptr->Ramp != record->RampType || collision && MapRegionClass::Get_Cell_Data(ncell).TilePlaced) {
							return(false);
						}
						if (RandomMapGen.SeedData.Is_Mended() && cptr->Cell_Occupier() != NULL) {
							return(false);
						}
					}
				} else if (in_map) {
					return(false);
				}
			}
		}
	}
	return(true);
}


/// <summary>
/// Takes a tile back off the map.
/// This routine undoes a placement the generator has thought better of, leaving the ground
/// it covered blank for something else to claim.
/// </summary>
/// <param name="ittype">The isometric tile type to remove.</param>
/// <param name="cell">The cell the tile is anchored at.</param>
void MapGeneratorClass::Remove_Tile(IsometricTileType ittype, Cell const & cell)
{
	IsometricTileTypeClass * itype = IsometricTileTypes[ittype];
	IsoTileSet * set = (IsoTileSet *)itype->Get_Image_Data();
	if (set != NULL) {
		for (int y = 0; y < itype->Height; y++) {
			for (int x = 0; x < itype->Width; x++) {
				Cell ncell = cell + Cell(x, y);
				if (My_In_Radar(ncell)) {
					CellClass * cptr = &Map[ncell];
					int subtile = itype->SubTile_Index(x, y);
					IsoTileRecord const * record = set->Fetch_Record_Pointer_Unsafe(subtile);
					if (record != NULL) {
						cptr->ITType = TILE_NONE;
						cptr->SubTile = 0;
					}
				}
			}
		}
	}
}


/// <summary>
/// Reserves or gives back the ground a tile would cover.
/// The dirt road builder uses this routine to stop two road pieces laying claim to the same
/// ground while it is still deciding, and to release that claim when a stretch of road is
/// abandoned.
/// </summary>
/// <param name="ittype">The isometric tile type whose footprint is affected.</param>
/// <param name="cell">The cell the tile is anchored at.</param>
/// <param name="placed">Should the ground be reserved?</param>
void MapGeneratorClass::Mark_Tile(IsometricTileType ittype, Cell const & cell, bool placed)
{
	IsometricTileTypeClass * itype = IsometricTileTypes[ittype];
	IsoTileSet * set = (IsoTileSet *)itype->Get_Image_Data();
	if (set != NULL) {
		for (int y = 0; y < itype->Height; y++) {
			for (int x = 0; x < itype->Width; x++) {
				Cell ncell = cell + Cell(x, y);
				if (My_In_Radar(ncell)) {
					int subtile = itype->SubTile_Index(x, y);
					IsoTileRecord const * record = set->Fetch_Record_Pointer_Unsafe(subtile);
					if (record != NULL) {
						MapRegionClass::Get_Cell_Data(ncell).TilePlaced = placed;
					}
				}
			}
		}
	}
}


/// <summary>
/// Plants the rural settlements the map calls for.
/// This routine finds open ground with room enough for a road junction and then hands it to
/// the road, building and unit generators in turn, so that every settlement ends up with a
/// road network and something standing along it.
/// </summary>
void MapGeneratorClass::Generate_Rural_Areas(void)
{
	Init_Dirt_Roads();

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	int const copy_count = RMGSymmetry::Copy_Count(sym);

	int count = Scaled_Content(static_cast<int>((SeedData.Cities + 0.49) * 2));
	if (symmetric && count > 0) {
		count = std::max(1, count / copy_count);
	}
	int max_tries = Scaled_Content(symmetric ? std::max(4, 10 / copy_count) : 10);
	if (SeedData.Is_Mended()) {
		// Unmended, the setting is read as if 1 were the most, so that every map above 0 is as full as the tries allow.
		count = RMGTown::Mirrored_Groups(100 * Scaled_Content(RMGTown::Villages(SeedData.Cities)), copy_count);
		max_tries = count;
	}
	if (SeedData.Biome == BIOME_BADLANDS) {
		// Limit the basin to one or two compact settlements before mirroring.
		count = SeedData.Cities == 0 ? 0 : (SeedData.Cities > 65 ? 2 : 1);
		max_tries = count * 6;
	}
	int tries = 0;
	int placed = 0;

	while (true) {
		if (placed >= count) {
			break;
		}
		Cell cell;
		cell.X = 0;
		cell.Y = 0;
		int tries_here = 0;
		while (true) {
			cell = MapRegionClass::Pick_Random_Clear_Map_Cell();
			if (++tries_here >= 20) break;
			if (cell != Cell(0, 0) && (!symmetric || Is_Canonical_Symmetry_Cell(cell, sym))
				&& MapRegionClass::CellData::Is_Not_Inviolate(cell)
				&& Can_Place_Paved_Road(Rect(cell.X - 4, cell.Y - 4, 8, 8), false, false)
				&& Map.In_Local_Radar(cell)) {
				break;
			}
		}

		if (tries_here != 20) {
			bool const modern_roads = Rulesets::Is_Definitive() && SeedData.Is_Mended() && !Session.IsWDT
				&& RMGRoads::Sets::From_Theater().Ready();
			if (modern_roads) {
				if (RMG_Build_Compact_Hamlet(cell, RMGTerrainSeed ^ 0x484D4C54u ^ (unsigned)(placed * 131 + tries))) {
					Generate_Rural_Units(cell);
					placed++;
				}
			} else if (SeedData.Biome != BIOME_BADLANDS && Generate_Rural_Roads(cell)) {
				Generate_Rural_Buildings(cell);
				Generate_Rural_Units(cell);
				placed++;
			}
		}

		tries++;
		if (tries >= max_tries) {
			break;
		}
	}
}


/// <summary>
/// Scatters civilian structures about a rural settlement.
/// This routine drops a handful of neutral buildings on the flat ground near the center,
/// taking each one out of the pool as it is used so the settlement is not built from the
/// same house over and over. The biomes outside the snow lands draw on the civilian
/// structures alone and leave the abandoned ones out.
/// </summary>
/// <param name="cell">The center of the settlement to build around.</param>
void MapGeneratorClass::Generate_Rural_Buildings(const Cell & cell)
{
	static char const * _names[] = {
		"ABAN01",
		"ABAN02",
		"ABAN03",
		"ABAN04",
		"ABAN05",
		"ABAN06",
		"ABAN07",
		"ABAN08",
		"ABAN09",
		"ABAN10",
		"ABAN11",
		"ABAN12",
		"ABAN13",
		"ABAN14",
		"ABAN15",
		"CA0001",
		"CA0002",
		"CA0003",
		"CA0004",
		"CA0005",
		"CA0006",
		"CA0007",
		"CA0008",
		"CA0009",
		"CA0010",
		"CA0011",
		"CA0012",
		"CA0013",
		"CA0014",
		"CA0015",
		"CA0016",
		"CA0017",
		"CA0018",
		"CA0019",
		"CA0020",
		"CA0021",
		"CACHUR"
	};

	int count = Pick_Random_UInt(8, 12);
	int tries = 0;
	int placed = 0;

	int height = Map[cell].Height;

	// The original list ends with CA0021; CACHUR is added under Definitive.
	int const name_count = Definitive_Map_Dressing() ? (int)ARRAY_SIZE(_names) : (int)ARRAY_SIZE(_names) - 1;

	int min_building = 0;
	int max_building = name_count - 1;
	if (SeedData.Biome == BIOME_DESERT || SeedData.Biome == BIOME_TEMPERATE || SeedData.Biome == BIOME_MUTATED || SeedData.Biome == BIOME_PACIFICNW || SeedData.Biome == BIOME_TOKYO) {
		min_building = 15;
	}

	DynamicVectorClass<char *> names;
	for (int i = 0; i < name_count; i++) {
		names.Add((char *&)_names[i]);
	}

	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (neutral == NULL) {
		return;
	}
	RMGSymmetry::Mode const sym = Symmetry_Mode();

	if (count > 0) {
		while (true) {
			if (tries >= 2 * count || names.Count() == 0 || min_building > max_building) {
				break;
			}
			int name_index = Pick_Random_UInt(min_building, max_building);
			StructType bindex = BuildingTypeClass::From_Name(names[name_index]);
			if (bindex == STRUCT_NONE && !Definitive_Map_Dressing()) {
				// The original draws again without counting a try, which never ends when no name in range exists.
				bool any_known = false;
				for (int i = min_building; i <= max_building && !any_known; i++) {
					any_known = BuildingTypeClass::From_Name(names[i]) != STRUCT_NONE;
				}
				if (!any_known) {
					break;
				}
				continue;
			}
			if (bindex == STRUCT_NONE
				|| (Rulesets::Is_Definitive() && !RMGHut::Allowed_In_Town_Dressing(BuildingTypes[bindex]->IsBridgeRepairHut, Is_Tech_Structure_Type(BuildingTypes[bindex])))) {
				names.Delete_Index(name_index);
				max_building--;
				tries++;
				continue;
			}
			if (sym == RMGSymmetry::Mode::FourWay && !Has_Symmetric_Footprint(BuildingTypes[bindex])) {
				names.Delete_Index(name_index);
				max_building--;
				tries++;
				continue;
			}

			BuildingTypeClass * btype = BuildingTypes[bindex];
			auto site_ok = [&](Cell const & anchor) -> bool {
				Cell const * list = btype->Occupy_List(true);
				while (*list != REFRESH_EOL) {
					CellClass * cellptr = &Map[anchor + *list];
					if (cellptr->Cell_Occupier() != NULL || !cellptr->Is_Tile_Clear() || cellptr->Height != height || cellptr->Land_Type() == LAND_ROCK || !Map.In_Local_Radar(cellptr)) {
						return(false);
					}
					if (SeedData.Is_Mended() && MapRegionClass::Get_Cell_Data(cellptr->CellID).StartGround) {
						return(false);
					}
					list++;
				}
				if (Definitive_Map_Dressing()) {
					int accessible_neighbors = 0;
					list = btype->Occupy_List(true);
					while (*list != REFRESH_EOL) {
						Cell occ = anchor + *list;
						for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
							Cell adj = Adjacent_Cell(occ, dir);
							if (Map.In_Local_Radar(adj)) {
								CellClass * adj_cptr = &Map[adj];
								if (adj_cptr->Cell_Occupier() == NULL && adj_cptr->Is_Tile_Clear() &&
									adj_cptr->Height == height && adj_cptr->Land_Type() != LAND_ROCK) {
									accessible_neighbors++;
								}
							}
						}
						list++;
					}
					if (accessible_neighbors < 3) {
						return(false);
					}
				}
				return(true);
			};

			int tries_here = 0;
			bool was_placed = false;
			while (!was_placed && tries_here < 60) {
				Cell building_cell = cell + Cell(Pick_Random_UInt(0, 14) - 7, Pick_Random_UInt(0, 14) - 7);
				if (Place_Building_Orbit(bindex, neutral, building_cell, 1.0, sym, Definitive_Map_Dressing(), site_ok)) {
					was_placed = true;
					placed++;
					names.Delete_Index(name_index);
					max_building--;
				}
				tries_here++;
			}

			tries++;
			if (placed >= count) {
				break;
			}
		}
	}
}


/// <summary>
/// Scatters civilians and their vehicles about a rural settlement.
/// This routine gives the settlement some neutral life of its own. The harsher the biome,
/// the likelier each of them is to turn up already the worse for wear.
/// </summary>
/// <param name="cell">The center of the settlement to populate.</param>
void MapGeneratorClass::Generate_Rural_Units(const Cell & cell)
{
	static char const * _names[] = {
		"CIV1",
		"CIV2",
		"CIV3",
		"PICK",
		"WINI",
		"CAR"
	};

	static int _max_counts[BIOME_COUNT] = {
		4, /// Tundra
		6, /// Taiga
		6, /// Temperate
		3, /// Desert
		1, /// Mutated
		4, /// Pacific Northwest
		6, /// Tokyo
		2
	};

	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (neutral == NULL) {
		return;
	}
	int count = Pick_Random_UInt(1, _max_counts[SeedData.Biome]);
	RMGSymmetry::Mode const sym = Symmetry_Mode();

	int tries = 0;
	int placed = 0;

	while (placed < count) {
		if (tries >= 2 * count) {
			break;
		}

		int name_index = Pick_Random_UInt(0, ARRAY_SIZE(_names) - 1);
		double condition_red_chance = ConditionRedChances[SeedData.Biome];
		double condition_yellow_chance = ConditionYellowChances[SeedData.Biome];
		double health_ratio = 1.0;
		if (Random_Fraction() < condition_red_chance) {
			health_ratio = Rule->ConditionRed;
		} else if (Random_Fraction() < condition_yellow_chance) {
			health_ratio = Rule->ConditionYellow;
		}
		FacingType const base_facing = (FacingType)Pick_Random_UInt(FACING_FIRST, FACING_COUNT - 1);

		int tries_here = 0;
		bool was_placed = false;
		while (!was_placed && tries_here < 60) {
			Cell unit_cell = cell + Cell(Pick_Random_UInt(0, 16) - 8, Pick_Random_UInt(0, 16) - 8);
			Cell orb[4];
			int const n = Symmetry_Orbit_Cells(unit_cell, sym, orb);
			bool all_free = true;
			for (int k = 0; k < n; k++) {
				if (!Map.In_Local_Radar(orb[k]) || Map[orb[k]].Cell_Occupier() != NULL) {
					all_free = false;
					break;
				}
			}
			if (all_free) {
				FootClass * spawned[4] = {NULL, NULL, NULL, NULL};
				bool all_unlimbo = true;
				for (int k = 0; k < n; k++) {
					FootClass * foot = NULL;
					if (name_index <= 2) {
						foot = new InfantryClass(InfantryTypes[InfantryTypeClass::From_Name(_names[name_index])], neutral);
					} else {
						foot = new UnitClass(UnitTypes[UnitTypeClass::From_Name(_names[name_index])], neutral);
					}
					Dir256 const dir = (Dir256)(Symmetry_Facing(base_facing, sym, k) * DIR_STEP_8);
					if (!foot->Unlimbo(Coord(orb[k]), dir)) {
						delete foot;
						all_unlimbo = false;
						for (int j = k - 1; j >= 0; j--) {
							spawned[j]->Limbo();
							delete spawned[j];
						}
						break;
					}
					spawned[k] = foot;
				}
				if (all_unlimbo) {
					for (int k = 0; k < n; k++) {
						spawned[k]->Strength = spawned[k]->TClass->MaxStrength * health_ratio;
						spawned[k]->Mark(MARK_CHANGE);
					}
					was_placed = true;
					placed++;
				}
			}
			tries_here++;
		}

		tries++;
	}
}


/// <summary>
/// Lays out the dirt roads of a rural settlement.
/// This routine starts from a junction at the cell given and grows the road outward until
/// it runs out of room. Every loose end is sealed with a cap piece, and a stretch that
/// cannot be carried onward is taken back off the map and capped instead, so the network
/// never trails off into open ground.
/// </summary>
/// <param name="cell">The cell the road network should start from.</param>
/// <returns>bool; Was anything more than a lone junction laid down?</returns>
namespace {

bool Transform_Dirt_Road_Tile(IsometricTileType ittype, Cell const & origin, RMGSymmetry::Mode mode, int copy, IsometricTileType & out_tile, Cell & out_origin)
{
	if (Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT
		&& IsometricTileTypeClass::DirtRoadSlopes != ISOTILE_INVALID
		&& ittype >= IsometricTileTypeClass::DirtRoadSlopes
		&& ittype < IsometricTileTypeClass::DirtRoadSlopes + DIRT_ROAD_SLOPES_COUNT) {
		IsometricTileTypeClass const * itype = IsometricTileTypes[ittype];
		if (itype == NULL) {
			return(false);
		}
		int const src_slope = (int)ittype - (int)IsometricTileTypeClass::DirtRoadSlopes;
		int const dst_slope = (mode == RMGSymmetry::Mode::None || copy == 0)
			? src_slope
			: RMGRoadNet::Turned_Dirt_Slope_Index(src_slope, copy);
		if (dst_slope < 0) {
			return(false);
		}
		out_tile = (IsometricTileType)(IsometricTileTypeClass::DirtRoadSlopes + dst_slope);
		out_origin = Symmetry_Transform_Footprint(origin, itype->Width, itype->Height, mode, copy);
		return(true);
	}
	if (ittype < IsometricTileTypeClass::DirtRoadCurve || ittype >= IsometricTileTypeClass::DirtRoadCurve + DIRT_ROAD_TILE_TOTAL) {
		return(false);
	}
	IsometricTileTypeClass const * itype = IsometricTileTypes[ittype];
	if (itype == NULL) {
		return(false);
	}
	int const w = itype->Width;
	int const h = itype->Height;
	int tw = w;
	int th = h;
	Transform_Footprint_Dims(w, h, mode, copy, tw, th);
	out_origin = Symmetry_Transform_Footprint(origin, w, h, mode, copy);
	if (mode == RMGSymmetry::Mode::None || copy == 0) {
		out_tile = ittype;
		return(true);
	}

	int const src_idx = Dirt_Road_Tile_Index(ittype);
	DirtRoadTile const & src = DirtRoadTiles[src_idx];

	if (RandomMapGen.SeedData.Is_Mended()) {
		RMGRoad::Link wanted[RMGRoad::MAX_LINKS];
		for (int k = 0; k < src.Count; k++) {
			Cell const at = origin + src.Links[k].Offset;
			wanted[k] = RMGRoad::Image_Link({at.X, at.Y, src.Links[k].Facing}, Symmetry_Center_Sum(), mode, copy);
		}
		// The piece itself comes first, so that a straight keeps its look when turned.
		for (int i = 0; i < DIRT_ROAD_TILE_TOTAL; i++) {
			DirtRoadTile const & cand = DirtRoadTiles[(src_idx + i) % DIRT_ROAD_TILE_TOTAL];
			if (cand.Count != src.Count || cand.ITType == ISOTILE_NONE) {
				continue;
			}
			RMGRoad::Link links[RMGRoad::MAX_LINKS];
			for (int k = 0; k < cand.Count; k++) {
				links[k] = {cand.Links[k].Offset.X, cand.Links[k].Offset.Y, cand.Links[k].Facing};
			}
			RMGSymmetry::Point place;
			if (RMGRoad::Fits(wanted, src.Count, links, cand.Count, place)) {
				out_tile = cand.ITType;
				out_origin = Cell(place.X, place.Y);
				return(true);
			}
		}
		return(false);
	}

	auto transform_offset = [&](Cell const & o) -> Cell {
		if (copy == 1) return(Cell(w - 1 - o.X, h - 1 - o.Y));
		if (copy == 2) return(Cell(o.Y, o.X));
		return(Cell(h - 1 - o.Y, w - 1 - o.X));
	};

	std::vector<std::pair<int, int>> target_links;
	for (int k = 0; k < src.Count; k++) {
		Cell const toff = transform_offset(src.Links[k].Offset);
		FacingType const tf = Symmetry_Facing(src.Links[k].Facing, mode, copy);
		target_links.push_back(std::make_pair(((toff.X & 0xFF) << 8) | (toff.Y & 0xFF), (int)tf));
	}
	std::sort(target_links.begin(), target_links.end());

	for (int cidx = 0; cidx < DIRT_ROAD_TILE_TOTAL; cidx++) {
		DirtRoadTile const & cand = DirtRoadTiles[cidx];
		if (cand.Count != src.Count || cand.ITType == ISOTILE_NONE) {
			continue;
		}
		IsometricTileTypeClass const * ctype = IsometricTileTypes[cand.ITType];
		if (ctype == NULL || ctype->Width != tw || ctype->Height != th) {
			continue;
		}
		std::vector<std::pair<int, int>> cand_links;
		for (int k = 0; k < cand.Count; k++) {
			Cell const & off = cand.Links[k].Offset;
			cand_links.push_back(std::make_pair(((off.X & 0xFF) << 8) | (off.Y & 0xFF), (int)cand.Links[k].Facing));
		}
		std::sort(cand_links.begin(), cand_links.end());
		if (cand_links == target_links) {
			out_tile = cand.ITType;
			return(true);
		}
	}
	return(false);
}

bool Road_Rects_Overlap(IsometricTileType tile1, Cell const & cell1, IsometricTileType tile2, Cell const & cell2)
{
	IsometricTileTypeClass const * type1 = IsometricTileTypes[tile1];
	IsometricTileTypeClass const * type2 = IsometricTileTypes[tile2];
	return(Rects_Overlap(Rect(cell1.X, cell1.Y, type1->Width, type1->Height), Rect(cell2.X, cell2.Y, type2->Width, type2->Height)));
}


// Can_Place_Tile for a dirt road piece; on a mirrored map its images have to exist and fit as well.
bool Can_Place_Road(IsometricTileType ittype, Cell const & cell, bool collision, bool in_map)
{
	if (!MapGeneratorClass::Can_Place_Tile(ittype, cell, collision, in_map)) {
		return(false);
	}
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	if (sym == RMGSymmetry::Mode::None || !RandomMapGen.SeedData.Is_Mended()) {
		return(true);
	}
	int const copies = RMGSymmetry::Copy_Count(sym);
	IsometricTileType tiles[4] = {ittype};
	Cell cells[4] = {cell};
	for (int copy = 1; copy < copies; copy++) {
		if (!Transform_Dirt_Road_Tile(ittype, cell, sym, copy, tiles[copy], cells[copy])
			|| !MapGeneratorClass::Can_Place_Tile(tiles[copy], cells[copy], collision, true)) {
			return(false);
		}
		for (int other = 0; other < copy; other++) {
			if (Road_Rects_Overlap(tiles[copy], cells[copy], tiles[other], cells[other])) {
				return(false);
			}
		}
	}
	return(true);
}


// Reserves or gives back the ground of a dirt road piece's images. The pieces are laid there once the network stands.
void Mark_Road_Images(IsometricTileType ittype, Cell const & cell, bool placed)
{
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	if (sym == RMGSymmetry::Mode::None || !RandomMapGen.SeedData.Is_Mended()) {
		return;
	}
	for (int copy = 1; copy < RMGSymmetry::Copy_Count(sym); copy++) {
		IsometricTileType tile = ISOTILE_NONE;
		Cell at;
		if (Transform_Dirt_Road_Tile(ittype, cell, sym, copy, tile, at)) {
			MapGeneratorClass::Mark_Tile(tile, at, placed);
		}
	}
}


void Mark_Road(IsometricTileType ittype, Cell const & cell, bool placed)
{
	MapGeneratorClass::Mark_Tile(ittype, cell, placed);
	Mark_Road_Images(ittype, cell, placed);
}


void Mirror_Dirt_Road_List(std::vector<std::pair<IsometricTileType, Cell>> const & placed_roads, RMGSymmetry::Mode sym)
{
	if (sym == RMGSymmetry::Mode::None) {
		return;
	}
	int const copies = RMGSymmetry::Copy_Count(sym);
	for (std::pair<IsometricTileType, Cell> const & entry : placed_roads) {
		if (entry.first == ISOTILE_NONE) {
			continue;
		}
		int const src_h = My_In_Radar(entry.second) ? Map[entry.second].Height : -1;
		for (int copy = 1; copy < copies; copy++) {
			IsometricTileType mtile = ISOTILE_NONE;
			Cell mcell;
			if (!Transform_Dirt_Road_Tile(entry.first, entry.second, sym, copy, mtile, mcell)) {
				continue;
			}
			IsometricTileTypeClass const * mtype = IsometricTileTypes[mtile];
			if (mtype == NULL) continue;
			if (RandomMapGen.SeedData.Is_Mended()) {
				if (MapGeneratorClass::Can_Place_Tile(mtile, mcell, false, true)) {
					MapGeneratorClass::Place_Tile(mtile, mcell);
				}
				continue;
			}
			bool ok = true;
			for (int y = 0; y < mtype->Height && ok; y++) {
				for (int x = 0; x < mtype->Width; x++) {
					Cell const c = mcell + Cell(x, y);
					if (!My_In_Radar(c) || Map[c].Is_Tile_With_Water() || Map[c].Is_Tile_Cliff()
						|| Map[c].Overlay != OVERLAY_NONE || Map[c].Cell_Occupier() != NULL
						|| MapRegionClass::Get_Cell_Data(c).Inviolate
						|| (src_h >= 0 && Map[c].Height != src_h)) {
						ok = false;
						break;
					}
				}
			}
			if (ok) {
				MapGeneratorClass::Place_Tile(mtile, mcell);
			}
		}
	}
}

bool Is_Narrow_Bridge_Allowed(Rect const & rect, bool horizontal)
{
	if (rect.Width <= 0 || rect.Height <= 0 || !My_In_Radar(Cell(rect.X, rect.Y))) {
		return(false);
	}
	int const bank_h = Map[Cell(rect.X, rect.Y)].Height;
	for (int y = rect.Y; y < rect.Y + rect.Height; y++) {
		for (int x = rect.X; x < rect.X + rect.Width; x++) {
			Cell const c(x, y);
			if (!My_In_Radar(c)) {
				return(false);
			}
			CellClass const & cell = Map[c];
			if (cell.Height != bank_h || cell.Overlay != OVERLAY_NONE || cell.Cell_Occupier() != NULL ||
				cell.Is_Tile_Cliff() || cell.Is_Tile_High_Bridge() ||
				MapRegionClass::Get_Cell_Data(c).Inviolate) {
				return(false);
			}
			if (!cell.Is_Tile_Clear() && !cell.Is_Tile_With_Water()) {
				return(false);
			}
		}
	}
	// Require 1-cell lateral buffer clear of any low or high bridge so parallel spans never merge.
	int const span_len = horizontal ? rect.Width : rect.Height;
	int const lanes = horizontal ? rect.Height : rect.Width;
	for (int s = 0; s < span_len; s++) {
		for (int lat = -1; lat <= lanes; lat += lanes + 1) {
			Cell const side = horizontal ? Cell(rect.X + s, rect.Y + lat) : Cell(rect.X + lat, rect.Y + s);
			if (My_In_Radar(side)) {
				if (Overlay_Is_Any_Low_Bridge(Map[side].Overlay) || Map[side].Is_Tile_High_Bridge()) {
					return(false);
				}
			}
		}
	}
	return(true);
}

// Cells kept between the timber bridge of a village road and any other low bridge.
int const VILLAGE_BRIDGE_APART = 12;

// The bridges of the road network under way with their images, which are laid once its roads are.
std::vector<Rect> PlannedVillageBridges;


// Is a village road's bridge in the playable area and clear of every other bridge? Its own images are among them.
bool Is_Village_Bridge_Alone(Rect const & bridge, bool horizontal, std::vector<Rect> const & images)
{
	if (!Is_Bridge_In_View(bridge, horizontal)) {
		return(false);
	}
	auto near_bridge = [&](Rect const & other) { return(Is_Rect_Near(bridge, other, VILLAGE_BRIDGE_APART)); };
	if (std::any_of(images.begin(), images.end(), near_bridge)
		|| std::any_of(PlannedVillageBridges.begin(), PlannedVillageBridges.end(), near_bridge)) {
		return(false);
	}
	for (int y = bridge.Y - VILLAGE_BRIDGE_APART; y < bridge.Y + bridge.Height + VILLAGE_BRIDGE_APART; y++) {
		for (int x = bridge.X - VILLAGE_BRIDGE_APART; x < bridge.X + bridge.Width + VILLAGE_BRIDGE_APART; x++) {
			if (My_In_Radar(Cell(x, y)) && Overlay_Is_Any_Low_Bridge(Map[Cell(x, y)].Overlay)) {
				return(false);
			}
		}
	}
	return(true);
}


bool Place_Narrow_Bridge_Hut_At(Rect const & rect, Rect const & bridge)
{
	HouseClass * hptr = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	StructType const caba = BuildingTypeClass::From_Name("CABHUT");
	if (hptr == NULL || caba == STRUCT_NONE) {
		return(false);
	}
	for (int y = rect.Y; y < rect.Y + rect.Height + 1; y++) {
		for (int x = rect.X; x < rect.X + rect.Width + 1; x++) {
			Cell const c(x, y);
			if (!My_In_Radar(c) || (RandomMapGen.SeedData.Is_Mended() && !Map.In_Local_Radar(c))) {
				continue;
			}
			CellClass * cptr = &Map[c];
			if (cptr->Overlay == OVERLAY_NONE && cptr->Is_Tile_Clear() && cptr->Cell_Occupier() == NULL
				&& Can_Place_Linked_Bridge_Hut(c, &bridge)) {
				BuildingClass * thehut = new BuildingClass(BuildingTypes[caba], hptr);
				if (thehut != NULL && thehut->Unlimbo(c)) {
					MapRegionClass::CellData::Set_Inviolate(c);
					for (FacingType d = FACING_FIRST; d < FACING_COUNT; d++) {
						Cell const adj = Adjacent_Cell(c, d);
						if (My_In_Radar(adj)) {
							CellClass * adj_c = &Map[adj];
							if (adj_c->Is_Tile_Clear() && adj_c->Cell_Occupier() == NULL) {
								if (!Overlay_Is_Any_Low_Bridge(adj_c->Overlay)) {
									adj_c->Overlay = OVERLAY_NONE;
									adj_c->OverlayData = 0;
								}
								MapRegionClass::CellData::Set_Inviolate(adj);
							}
						}
					}
					return(true);
				}
				delete thehut;
			}
		}
	}
	return(false);
}

// Returns whether the stamped deck also got a linked repair hut.
bool Stamp_Narrow_Bridge(Rect const & b, bool horizontal)
{
	int const lanes = horizontal ? b.Height : b.Width;
	DebugString("[RMG] timber bridge lanes=%d at %d,%d size=%dx%d\n", lanes, b.X, b.Y, b.Width, b.Height);
	for (int y = b.Y; y < b.Y + b.Height; y++) {
		for (int x = b.X; x < b.X + b.Width; x++) {
			Cell const c(x, y);
			Map[c].Overlay = Narrow_Bridge_Overlay(b, horizontal, x, y);
			Map[c].OverlayData = (unsigned char)(horizontal ? y - b.Y : x - b.X);
			MapRegionClass::CellData::Set_Inviolate(c);
			Map[c].Recalc_Attributes(-1);
		}
	}
	if (horizontal) {
		return Place_Narrow_Bridge_Hut_At(Rect(b.X - 2, b.Y - 2, 4, lanes + 3), b)
			|| Place_Narrow_Bridge_Hut_At(Rect(b.X + b.Width - 3, b.Y - 2, 4, lanes + 3), b);
	}
	return Place_Narrow_Bridge_Hut_At(Rect(b.X - 2, b.Y - 2, lanes + 3, 4), b)
		|| Place_Narrow_Bridge_Hut_At(Rect(b.X - 2, b.Y + b.Height - 3, lanes + 3, 4), b);
}


bool Try_Fill_Straight_Dirt_Span(Cell const & start_l0, FacingType dir, int span_cells, std::vector<std::pair<IsometricTileType, Cell>> & out_tiles)
{
	if (span_cells <= 0) {
		return(true);
	}
	bool const horizontal = (dir == FACING_E || dir == FACING_W);
	Cell const step = AdjacentCell[dir];
	Cell cursor = start_l0;
	int remaining = span_cells;

	// Prefer longest straight DROADS segment (4 -> 3 -> 2 -> 1) that fits strictly within remaining.
	while (remaining > 0) {
		bool placed_seg = false;
		static int const _ew_straight[] = {51, 55, 56, 57};
		static int const _ns_straight[] = {84, 88, 89, 90};
		int const * cand_ids = horizontal ? _ew_straight : _ns_straight;
		for (int ci = 0; ci < 4; ci++) {
			IsometricTileType const tile = DirtRoadTiles[cand_ids[ci]].ITType;
			if (tile == ISOTILE_NONE) {
				continue;
			}
			IsometricTileTypeClass const * itype = IsometricTileTypes[tile];
			if (itype == NULL) {
				continue;
			}
			int const seg_len = horizontal ? itype->Width : itype->Height;
			int const seg_lat = horizontal ? itype->Height : itype->Width;
			if (seg_len <= 0 || seg_len > remaining || seg_lat != 2) {
				continue;
			}
			Cell origin = cursor;
			if (dir == FACING_W) {
				origin = cursor - Cell(seg_len - 1, 0);
			} else if (dir == FACING_N) {
				origin = cursor - Cell(0, seg_len - 1);
			}
			if (MapGeneratorClass::Can_Place_Tile(tile, origin, false, true)) {
				MapGeneratorClass::Place_Tile(tile, origin);
				out_tiles.push_back(std::make_pair(tile, origin));
				cursor = cursor + Cell(step.X * seg_len, step.Y * seg_len);
				remaining -= seg_len;
				placed_seg = true;
				break;
			}
		}
		if (!placed_seg) {
			for (auto it = out_tiles.rbegin(); it != out_tiles.rend(); ++it) {
				MapGeneratorClass::Remove_Tile(it->first, it->second);
			}
			out_tiles.clear();
			return(false);
		}
	}
	return(true);
}

/// Tries one wooden crossing for a 2-lane dirt road whose first lane meets the water at start_l0.
/// The bridge is `lanes` cells across; a 1-lane bridge stands on the road's lane `first_lane`.
bool Try_Place_Narrow_Bridge_Crossing_Width(
	Cell const & start_l0,
	FacingType dir,
	int lanes,
	int first_lane,
	RMGSymmetry::Mode sym,
	std::vector<std::pair<IsometricTileType, Cell>> & out_approach,
	std::vector<std::pair<IsometricTileType, Cell>> & out_far_roads,
	Rect & out_bridge,
	bool & out_horizontal)
{
	if (!Rulesets::Is_Definitive()
		|| OverlayTypes.Count() <= (lanes == 1 ? OVERLAY_SINGLE_LOWBRIDGE_E4 : OVERLAY_NARROW_LOWBRIDGE_E4)) {
		return(false);
	}
	if (dir != FACING_N && dir != FACING_S && dir != FACING_E && dir != FACING_W) {
		return(false);
	}
	if (!My_In_Radar(start_l0)) {
		return(false);
	}

	bool horizontal = true;
	Cell const step = AdjacentCell[dir];
	int lead = 0;
	int water_len = 0;
	LowBridge::Box plan_box{};
	LowBridge::Box hut_near{};
	LowBridge::Box hut_far{};
	Cell const start = start_l0 + Cell(step.X != 0 ? 0 : first_lane, step.X != 0 ? first_lane : 0);
	if (!LowBridge::Plan_Narrow_Crossing(
			start.X, start.Y, step.X, step.Y, lanes,
			[](int px, int py) -> bool {
				return(My_In_Radar(Cell(px, py)));
			},
			[](int px, int py, int & h, OverlayType & ov, bool & is_clear, bool & is_water,
				bool & occ, bool & cliff, bool & br, bool & inv) {
				Cell const c(px, py);
				CellClass const & cell = Map[c];
				h = cell.Height;
				ov = cell.Overlay;
				is_clear = cell.Is_Tile_Clear();
				is_water = cell.Is_Tile_With_Water();
				occ = (cell.Cell_Occupier() != NULL);
				cliff = cell.Is_Tile_Cliff();
				br = cell.Is_Tile_High_Bridge();
				inv = MapRegionClass::Get_Cell_Data(c).Inviolate;
			},
			lead, water_len, plan_box, horizontal, hut_near, hut_far)) {
		return(false);
	}
	(void)water_len;
	(void)hut_near;
	(void)hut_far;

	Rect const bridge(plan_box.X, plan_box.Y, plan_box.Width, plan_box.Height);
	Cell const far_abut = start_l0 + Cell(step.X * (lead + water_len), step.Y * (lead + water_len));
	bool const mended = RandomMapGen.SeedData.Is_Mended();
	if (mended && !Is_Village_Bridge_Alone(bridge, horizontal, {})) {
		return(false);
	}

	// Fill any dry gap (lead - 1 cells) between start_l0 and near_abut using straight DROADS tiles.
	if (!Try_Fill_Straight_Dirt_Span(start_l0, dir, lead - 1, out_approach)) {
		return(false);
	}

	// Continue the 2-lane dirt road onto the opposite bank with a matching DROADS piece.
	Cell const far_road_cell = far_abut + step;
	FacingType const back_dir = Facing_Add(dir, FACING_180);
	IsometricTileType far_tile = ISOTILE_NONE;
	Cell far_origin;
	int far_link = -1;
	if (MapGeneratorClass::Find_Dirt_Road_Tile(back_dir, far_road_cell, 1, far_tile, far_origin, far_link)) {
		MapGeneratorClass::Place_Tile(far_tile, far_origin);
		out_far_roads.push_back(std::make_pair(far_tile, far_origin));
	}

	// Validate symmetry copies before keeping road/bridge placements.
	if (sym != RMGSymmetry::Mode::None) {
		int const copies = RMGSymmetry::Copy_Count(sym);
		bool all_ok = true;
		std::vector<Rect> copy_rects;
		copy_rects.push_back(bridge);
		for (int copy = 1; copy < copies && all_ok; copy++) {
			int tw = bridge.Width;
			int th = bridge.Height;
			Transform_Footprint_Dims(bridge.Width, bridge.Height, sym, copy, tw, th);
			Cell const pt = Symmetry_Transform_Footprint(Cell(bridge.X, bridge.Y), bridge.Width, bridge.Height, sym, copy);
			Rect const rk(pt.X, pt.Y, tw, th);
			bool const hk = (sym == RMGSymmetry::Mode::FourWay && copy >= 2) ? !horizontal : horizontal;
			bool seen = false;
			for (Rect const & prev : copy_rects) {
				if (prev.X == rk.X && prev.Y == rk.Y && prev.Width == rk.Width && prev.Height == rk.Height) {
					seen = true;
					break;
				}
				if (Rects_Overlap(prev, rk)) {
					all_ok = false;
					break;
				}
			}
			if (!all_ok) {
				break;
			}
			if (!seen && (!Is_Narrow_Bridge_Allowed(rk, hk) || (mended && !Is_Village_Bridge_Alone(rk, hk, copy_rects)))) {
				all_ok = false;
			}
			if (!seen) {
				copy_rects.push_back(rk);
			}
		}
		if (!all_ok) {
			for (auto it = out_far_roads.rbegin(); it != out_far_roads.rend(); ++it) {
				MapGeneratorClass::Remove_Tile(it->first, it->second);
			}
			out_far_roads.clear();
			for (auto it = out_approach.rbegin(); it != out_approach.rend(); ++it) {
				MapGeneratorClass::Remove_Tile(it->first, it->second);
			}
			out_approach.clear();
			return(false);
		}
		PlannedVillageBridges.insert(PlannedVillageBridges.end(), copy_rects.begin(), copy_rects.end());
	} else {
		PlannedVillageBridges.push_back(bridge);
	}

	out_bridge = bridge;
	out_horizontal = horizontal;
	return(true);
}

/// Bridges a 2-lane dirt road over water: with a 2-lane bridge where one fits, otherwise with a
/// 1-lane bridge on whichever lane has matching banks.
bool Try_Place_Narrow_Bridge_Crossing(
	Cell const & start_l0,
	FacingType dir,
	RMGSymmetry::Mode sym,
	std::vector<std::pair<IsometricTileType, Cell>> & out_approach,
	std::vector<std::pair<IsometricTileType, Cell>> & out_far_roads,
	Rect & out_bridge,
	bool & out_horizontal)
{
	return(Try_Place_Narrow_Bridge_Crossing_Width(start_l0, dir, 2, 0, sym, out_approach, out_far_roads, out_bridge, out_horizontal)
		|| Try_Place_Narrow_Bridge_Crossing_Width(start_l0, dir, 1, 0, sym, out_approach, out_far_roads, out_bridge, out_horizontal)
		|| Try_Place_Narrow_Bridge_Crossing_Width(start_l0, dir, 1, 1, sym, out_approach, out_far_roads, out_bridge, out_horizontal));
}

void Bridge_Rural_Road_Water_Crossings(
	std::vector<std::pair<IsometricTileType, Cell>> & placed_roads,
	RMGSymmetry::Mode sym,
	std::vector<std::pair<Rect, bool>> & out_bridges)
{
	if (!Rulesets::Is_Definitive() || OverlayTypes.Count() <= OVERLAY_NARROW_LOWBRIDGE_E4) {
		return;
	}
	std::size_t const initial_count = placed_roads.size();
	for (std::size_t i = 0; i < initial_count; i++) {
		IsometricTileType const cap_tile = placed_roads[i].first;
		Cell const cap_origin = placed_roads[i].second;
		if (cap_tile == ISOTILE_NONE) {
			continue;
		}
		int const tidx = Dirt_Road_Tile_Index(cap_tile);
		DirtRoadTile const & dt = DirtRoadTiles[tidx];
		if (dt.Count != 1 || dt.ITType != cap_tile) {
			continue;
		}
		FacingType const back_dir = dt.Links[0].Facing;
		if (back_dir != FACING_N && back_dir != FACING_S && back_dir != FACING_E && back_dir != FACING_W) {
			continue;
		}
		Cell const back_l0 = cap_origin + dt.Links[0].Offset;
		if (!My_In_Radar(back_l0) || Map[back_l0].ITType != cap_tile) {
			continue;
		}
		FacingType const fwd_dir = Facing_Add(back_dir, FACING_180);

		MapGeneratorClass::Remove_Tile(cap_tile, cap_origin);
		std::vector<std::pair<IsometricTileType, Cell>> approach;
		std::vector<std::pair<IsometricTileType, Cell>> far_roads;
		Rect bridge(0, 0, 0, 0);
		bool horiz = true;
		if (Try_Place_Narrow_Bridge_Crossing(back_l0, fwd_dir, sym, approach, far_roads, bridge, horiz)) {
			placed_roads[i].first = ISOTILE_NONE;
			for (auto const & r : approach) {
				placed_roads.push_back(r);
			}
			for (auto const & r : far_roads) {
				placed_roads.push_back(r);
			}
			out_bridges.push_back(std::make_pair(bridge, horiz));
		} else {
			MapGeneratorClass::Place_Tile(cap_tile, cap_origin);
		}
	}
}

void Stamp_Symmetric_Narrow_Bridges(std::vector<std::pair<Rect, bool>> const & bridges, RMGSymmetry::Mode sym)
{
	int const copies = (sym == RMGSymmetry::Mode::None) ? 1 : RMGSymmetry::Copy_Count(sym);
	for (std::pair<Rect, bool> const & entry : bridges) {
		Rect const & b = entry.first;
		bool const horiz = entry.second;
		std::vector<Rect> done;
		for (int copy = 0; copy < copies; copy++) {
			int tw = b.Width;
			int th = b.Height;
			Transform_Footprint_Dims(b.Width, b.Height, sym, copy, tw, th);
			Cell const pt = Symmetry_Transform_Footprint(Cell(b.X, b.Y), b.Width, b.Height, sym, copy);
			Rect const rk(pt.X, pt.Y, tw, th);
			bool const hk = (sym == RMGSymmetry::Mode::FourWay && copy >= 2) ? !horiz : horiz;
			bool seen = false;
			for (Rect const & d : done) {
				if (d.X == rk.X && d.Y == rk.Y && d.Width == rk.Width && d.Height == rk.Height) {
					seen = true;
					break;
				}
			}
			if (!seen && Is_Narrow_Bridge_Allowed(rk, hk)) {
				Stamp_Narrow_Bridge(rk, hk);
				done.push_back(rk);
			}
		}
	}
}

void Finish_Rural_Road_Network(std::vector<std::pair<IsometricTileType, Cell>> & placed_roads, RMGSymmetry::Mode sym)
{
	std::vector<std::pair<Rect, bool>> narrow_bridges;
	PlannedVillageBridges.clear();
	Bridge_Rural_Road_Water_Crossings(placed_roads, sym, narrow_bridges);
	if (sym != RMGSymmetry::Mode::None) {
		Mirror_Dirt_Road_List(placed_roads, sym);
	}
	Stamp_Symmetric_Narrow_Bridges(narrow_bridges, sym);
	PlannedVillageBridges.clear();
}

} // namespace

namespace {

/*
 * The narrow elevated bridges (narrowhigh.h): two facing banks of one height with lower ground between them are joined by
 * a two-lane or a one-lane crossing. All sites are judged from the finished terrain, and the choice between them comes
 * from a hash of the seed, so the rest of the map keeps the random numbers it always had.
 */
enum {
	NARROWHIGH_GAP_MIN = 3,			// Deck cells and piers between the two bank ends.
	NARROWHIGH_GAP_MAX = 40,
	NARROWHIGH_SPAN_MAX = 6,		// Longest span without a pier.
	NARROWHIGH_APPROACH = 4,		// Open cells wanted on the bank before each end.
	NARROWHIGH_APART = 24,			// Cells between two crossings.
	NARROWHIGH_START_DIST = 12,		// Cells kept between a crossing and a player's start.
	NARROWHIGH_DETOUR = 24,			// Cells the way round must be longer than the bridge,
	NARROWHIGH_LEAST_DETOUR = 10,	// or so few where no other site takes one.
	NARROWHIGH_LOOKS = 400			// Sites whose way round is measured at most.
};

struct NarrowHighSite {
	Cell At;					// First row's cell of the west or north anchor.
	bool IsEastWest;
	int Lanes;
	int Gap;					// Cells between the two anchors.
	unsigned Order;
	int Piers[8];				// Distance of each pier's anchor from the first anchor.
	bool PierWet[2] = { false, false };	// True when a suspension pier stands in open water (pieces 6/7).
	bool IsHung = false;		// True for a set-180 suspension bridge.
	int PierCount;

	int Rows(void) const { return(Lanes + 2); }
	Cell Spot(int along, int row) const { return(IsEastWest ? At + Cell(along, row) : At + Cell(row, along)); }
	Cell Deck(int along) const { return(Spot(along, Lanes)); }
	/// The bank's height, read where the end of the bridge is solid.  Its other cells go down to the ground below.
	int Bank(void) const { return(Map[Deck(-1)].Height); }
	/// From the road cell of the first end to the road cell of the last one.
	Rect Area(void) const { return(IsEastWest ? Rect(At.X - 1, At.Y, Gap + 4, Rows()) : Rect(At.X, At.Y - 1, Rows(), Gap + 4)); }
	void Set_Area(Rect const & area, bool east_west) {
		IsEastWest = east_west;
		At = east_west ? Cell(area.X + 1, area.Y) : Cell(area.X, area.Y + 1);
	}
};

bool Is_Free_For_Narrow_High(Cell const & c, int height)
{
	if (!My_In_Radar(c) || !Map.In_Local_Radar(c)) {
		return(false);
	}
	CellClass const & cell = Map[c];
	return(cell.Height == height && cell.Ramp == RAMP_NONE && cell.Overlay == OVERLAY_NONE && cell.Cell_Occupier() == NULL
		&& !cell.Is_Tile_High_Bridge() && !cell.IsUnderBridge && !RMG_Is_By_Planned_Rail(c)
		&& !RMG_Is_Tokyo_Park_Cell(c.X, c.Y) && !RMG_Is_Tokyo_Reserved_Cell(c.X, c.Y));
}

bool Is_Open_For_Narrow_High(Cell const & c, int height)
{
	return(Is_Free_For_Narrow_High(c, height) && Map[c].Is_Tile_Clear() && !Map[c].Is_Tile_With_Water());
}

bool Is_Water_For_Narrow_High(Cell const & c, int height)
{
	return(Is_Free_For_Narrow_High(c, height) && Map[c].Is_Tile_Water());
}

bool Check_Narrow_High_Pier(NarrowHighSite const & site, int at, int bank, bool & wet)
{
	int const rows = site.Rows();
	bool all_land = true;
	bool all_water = true;
	for (int row = 0; row < rows; row++) {
		for (int dx = 0; dx <= 1; dx++) {
			Cell const c = site.Spot(at + dx, row);
			all_land = all_land && Is_Open_For_Narrow_High(c, bank - 4);
			all_water = all_water && Is_Water_For_Narrow_High(c, bank - 4);
		}
	}
	if (all_land) {
		wet = false;
		return(true);
	}
	if (site.IsHung && all_water) {
		wet = true;
		return(true);
	}
	return(false);
}

/*
 * The cells a crossing closes to a ground unit: its ends, and its piers with the rock the game makes of the cells beside
 * anything four levels higher.
 */
void Add_Narrow_High_Barrier(NarrowHighSite const & site, std::vector<Cell> & cells)
{
	int const last = site.Gap + 1;
	for (int row = 0; row < site.Rows(); row++) {
		for (int along : {-1, 0, last, last + 1}) {
			cells.push_back(site.Spot(along, row));
		}
	}
	for (int row = -1; row <= site.Rows(); row++) {
		cells.push_back(site.Spot(1, row));
		cells.push_back(site.Spot(last - 1, row));
		for (int index = 0; index < site.PierCount; index++) {
			for (int step = -1; step <= 2; step++) {
				cells.push_back(site.Spot(site.Piers[index] + step, row));
			}
		}
	}
	for (int row = 0; row < site.Rows(); row++) {
		for (int index = 0; index < site.PierCount; index++) {
			cells.push_back(site.Spot(site.Piers[index], row) - Cell(2, 2));
			cells.push_back(site.Spot(site.Piers[index] + 1, row) - Cell(2, 2));
		}
	}
	if (site.IsHung && site.PierCount == 0) {
		cells.push_back(site.Spot(-3, 0));
		cells.push_back(site.Spot(-3, 3));
		cells.push_back(site.Spot(last + 3, 0));
		cells.push_back(site.Spot(last + 3, 3));
	}
}

/*
 * A place for the repair hut beside an end of the bridge, clear of the road and within the three cells a hut reaches.
 */
Cell Narrow_High_Hut_Cell(NarrowHighSite const & site, bool far_end)
{
	int const bank = site.Bank();
	int const anchor = far_end ? site.Gap + 1 : 0;
	int const back = far_end ? 1 : -1;
	for (int out = 1; out <= 3; out++) {
		for (int step = 1; step <= 4; step++) {
			if (site.IsHung && site.PierCount == 0 && step == 3 && out == 1) {
				continue;	// Keep the hut clear of the outer anchorage blocks 3 cells behind bank towers.
			}
			for (int side = 0; side < 2; side++) {
				Cell const c = site.Spot(anchor + step * back, side == 0 ? site.Rows() - 1 + out : -out);
				if (Is_Open_For_Narrow_High(c, bank)) {
					return(c);
				}
			}
		}
	}
	return(CELL_NONE);
}

/*
 * Does a crossing fit here? Fills in its piers (or verifies the turned layout when fixed_layout is true).
 */
bool Judge_Narrow_High_Site(NarrowHighSite & site, bool fixed_layout = false)
{
	int const rows = site.Rows();
	if (!My_In_Radar(site.At) || !My_In_Radar(site.Deck(-1))) {
		return(false);
	}
	int const bank = site.Bank();
	int const last = site.Gap + 1;

	for (int row = 0; row < rows; row++) {
		for (int along = -1; along <= last + 1; along++) {
			bool const solid = (along <= 0 || along >= last);
			Cell const c = site.Spot(along, row);
			if (!Is_Free_For_Narrow_High(c, solid ? bank : bank - 4) || (solid && Map[c].Is_Tile_With_Water())) {
				return(false);
			}
		}
	}
	for (int row = 1; row <= site.Lanes; row++) {
		for (int step = 0; step < NARROWHIGH_APPROACH; step++) {
			if (!Is_Open_For_Narrow_High(site.Spot(-2 - step, row), bank) || !Is_Open_For_Narrow_High(site.Spot(last + 2 + step, row), bank)) {
				return(false);
			}
		}
	}

	if (site.IsHung) {
		if (site.Lanes != 2) {
			return(false);
		}
		if (fixed_layout) {
			for (int index = 0; index < site.PierCount; index++) {
				bool wet = false;
				if (!Check_Narrow_High_Pier(site, site.Piers[index], bank, wet)) {
					return(false);
				}
				site.PierWet[index] = wet;
			}
		} else {
			int p0 = -1;
			int p1 = -1;
			auto stands = [&](int at) {
				bool wet = false;
				return(Check_Narrow_High_Pier(site, at, bank, wet));
			};
			int const piers = SuspensionMath::Random_Layout(site.Gap, stands, p0, p1);
			if (piers < 0) {
				return(false);
			}
			site.PierCount = piers;
			site.PierWet[0] = false;
			site.PierWet[1] = false;
			if (piers == 2) {
				site.Piers[0] = p0;
				site.Piers[1] = p1;
				if (!Check_Narrow_High_Pier(site, p0, bank, site.PierWet[0])
					|| !Check_Narrow_High_Pier(site, p1, bank, site.PierWet[1])) {
					return(false);
				}
			}
		}
		if (site.PierCount == 0) {
			if (!Is_Open_For_Narrow_High(site.Spot(-3, 0), bank) || !Is_Open_For_Narrow_High(site.Spot(-3, 3), bank)
				|| !Is_Open_For_Narrow_High(site.Spot(last + 3, 0), bank) || !Is_Open_For_Narrow_High(site.Spot(last + 3, 3), bank)) {
				return(false);
			}
		}
		return(Narrow_High_Hut_Cell(site, false) != CELL_NONE || Narrow_High_Hut_Cell(site, true) != CELL_NONE);
	}

	// Piers as evenly as the ground lets them stand: dry, open, all rows of both their cells.
	site.PierCount = 0;
	int from = 0;
	while (last - from - 1 > NARROWHIGH_SPAN_MAX) {
		int const left = last - from;
		int const spans = (left + NARROWHIGH_SPAN_MAX) / (NARROWHIGH_SPAN_MAX + 1);
		int const want = from + left / spans;
		int found = -1;
		for (int off = 0; off <= 3 && found < 0; off++) {
			for (int side = -1; side <= 1; side += 2) {
				int const at = want + off * side;
				if (at - from < 4 || at - from - 1 > NARROWHIGH_SPAN_MAX || last - at < 4) {
					continue;
				}
				bool ok = true;
				for (int row = 0; row < rows && ok; row++) {
					ok = Is_Open_For_Narrow_High(site.Spot(at, row), bank - 4) && Is_Open_For_Narrow_High(site.Spot(at + 1, row), bank - 4);
				}
				if (ok) {
					found = at;
					break;
				}
			}
		}
		if (found < 0 || site.PierCount >= (int)ARRAY_SIZE(site.Piers)) {
			return(false);
		}
		site.Piers[site.PierCount++] = found;
		from = found;
	}
	return(Narrow_High_Hut_Cell(site, false) != CELL_NONE || Narrow_High_Hut_Cell(site, true) != CELL_NONE);
}

/*
 * Is the way round from one end to the other, on foot, longer than this many cells? Also wants both banks to be real
 * ground and not a ledge.
 */
bool Is_Narrow_High_Worthwhile(NarrowHighSite const & site, int limit)
{
	enum { LEDGE = 60 };

	Cell const ends[2] = {site.Deck(-3), site.Deck(site.Gap + 4)};
	for (int end = 0; end < 2; end++) {
		std::map<int, int> seen;
		std::deque<Cell> queue;
		queue.push_back(ends[end]);
		seen[ends[end].Y * MapCellStride + ends[end].X] = 0;
		while (!queue.empty()) {
			Cell const c = queue.front();
			queue.pop_front();
			int const dist = seen[c.Y * MapCellStride + c.X];
			if (c == ends[1 - end]) {
				return(false);
			}
			if (dist >= limit) {
				continue;
			}
			for (int dir = FACING_FIRST; dir < FACING_COUNT; dir += 2) {
				Cell const n = Adjacent_Cell(c, FacingType(dir));
				if (!My_In_Radar(n) || seen.count(n.Y * MapCellStride + n.X) != 0) {
					continue;
				}
				CellClass const & to = Map[n];
				if (abs(to.Height - Map[c].Height) > 1 || to.Is_Tile_Cliff() || (RandomMapGen.SeedData.Is_Mended() && to.Land_Type() == LAND_ROCK)
					|| (to.Is_Tile_With_Water() && !Overlay_Is_Any_Low_Bridge(to.Overlay))) {
					continue;
				}
				seen[n.Y * MapCellStride + n.X] = dist + 1;
				queue.push_back(n);
			}
		}
		if ((int)seen.size() < LEDGE) {
			return(false);
		}
	}
	return(true);
}

bool Place_Narrow_High_Hut(NarrowHighSite const & site, bool far_end)
{
	HouseClass * hptr = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	StructType const caba = BuildingTypeClass::From_Name("CABHUT");
	Cell const c = Narrow_High_Hut_Cell(site, far_end);
	if (hptr == NULL || caba == STRUCT_NONE || c == CELL_NONE) {
		return(false);
	}
	BuildingClass * hut = new BuildingClass(BuildingTypes[caba], hptr);
	if (!hut->Unlimbo(c)) {
		DebugString("[RMG] no hut at %d,%d\n", c.X, c.Y);
		delete hut;
		return(false);
	}
	Mark_Building_And_Ring_Inviolate(hut, c, true);
	return(true);
}

void Stamp_Narrow_High_Bridge(NarrowHighSite const & site)
{
	int const bank = site.Bank();
	int const road_set = IsometricTileTypeClass::NarrowBridgeSet + (site.Lanes == 1 ? NarrowHigh::TILES : 0);
	int const set = site.IsHung
		? HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_SUSPENSION_BRIDGES].FirstTile
		: road_set;
	int const last = site.Gap + 1;
	auto tile = [&](int piece) { return(IsometricTileType(set + piece)); };

	for (int along = -2 - NARROWHIGH_APPROACH; along <= last + 2 + NARROWHIGH_APPROACH; along++) {
		for (int row = 0; row < site.Rows(); row++) {
			Cell const c = site.Spot(along, row);
			if (My_In_Radar(c)) {
				MapRegionClass::CellData::Set_Inviolate(c);
			}
		}
	}

	// The heads are drawn for a bank that steps back by a cell beside them, and here its edge may run straight on. The step they cut into it
	// before the first row faces the viewer, and no tile has a picture of that wall. Where it shows, RMG_Mend_Holes puts the bank back at the end;
	// here that would change what the passes after this one draw all over the map.
	auto keep = [&](Cell const & c) { RMGBankCells.push_back({c, Map[c].ITType, Map[c].SubTile, Map[c].Height, Map[c].Ramp}); };
	if (Map[site.Spot(0, -1)].Height >= bank) {
		keep(site.Spot(0, 0));
		keep(site.Spot(1, 0));
	}
	if (Map[site.Spot(last - 1, -1)].Height >= bank) {
		keep(site.Spot(last, 0));
	}
	MapGeneratorClass::Place_Tile(tile(site.IsEastWest ? NarrowHigh::PIECE_WEST : NarrowHigh::PIECE_NORTH), site.Spot(-1, 0), -1, bank);
	MapGeneratorClass::Place_Tile(tile(site.IsEastWest ? NarrowHigh::PIECE_EAST : NarrowHigh::PIECE_SOUTH), site.Spot(last, 0), -1, bank);
	for (int index = 0; index < site.PierCount; index++) {
		int const pier_piece = (site.IsHung && site.PierWet[index])
			? (site.IsEastWest ? SuspensionMath::TILE_PIER_WATER_EW : SuspensionMath::TILE_PIER_WATER_NS)
			: (site.IsEastWest ? NarrowHigh::PIECE_PIER_EW : NarrowHigh::PIECE_PIER_NS);
		MapGeneratorClass::Place_Tile(tile(pier_piece), site.Spot(site.Piers[index], 0), -1, bank);
	}
	if (site.IsHung && site.PierCount == 0) {
		int const blk_first = site.IsEastWest ? SuspensionMath::TILE_BLOCKS_WEST : SuspensionMath::TILE_BLOCKS_NORTH;
		int const blk_last = site.IsEastWest ? SuspensionMath::TILE_BLOCKS_EAST : SuspensionMath::TILE_BLOCKS_SOUTH;
		MapGeneratorClass::Place_Tile(tile(blk_first), site.Spot(-3, 0), -1, bank);
		MapGeneratorClass::Place_Tile(tile(blk_last), site.Spot(last + 3, 0), -1, bank);
		for (int blk_along : {-3, last + 3}) {
			for (int row : {0, 3}) {
				Cell const bc = site.Spot(blk_along, row);
				if (My_In_Radar(bc)) {
					MapRegionClass::CellData::Set_Inviolate(bc);
					Map[bc].Recalc_Attributes(-1);
				}
			}
		}
	}

	// A road that begins a little way onto each bank (always from set 102, even for hung bridges).
	IsometricTileType const near_road = IsometricTileType(road_set + (site.IsEastWest ? 7 : 10));
	IsometricTileType const far_road = IsometricTileType(road_set + (site.IsEastWest ? 8 : 11));
	IsometricTileTypes[near_road]->Get_Image_Data();	// Its size is known once it is loaded.
	int const near_length = site.IsEastWest ? IsometricTileTypes[near_road]->Width : IsometricTileTypes[near_road]->Height;
	MapGeneratorClass::Place_Tile(near_road, site.Spot(-1 - near_length, 1));
	MapGeneratorClass::Place_Tile(far_road, site.Spot(last + 2, 1));

	for (int along = -2 - NARROWHIGH_APPROACH; along <= last + 2 + NARROWHIGH_APPROACH; along++) {
		for (int row = 0; row < site.Rows(); row++) {
			Cell const c = site.Spot(along, row);
			if (My_In_Radar(c)) {
				Map[c].Recalc_Attributes(-1);
			}
		}
	}

	OverlayType const deck = site.IsEastWest ? (site.Lanes == 1 ? OVERLAY_HIGHBRIDGE_TRUSS_EW : OVERLAY_HIGHBRIDGE_TWO_EW)
		: (site.Lanes == 1 ? OVERLAY_HIGHBRIDGE_TRUSS_NS : OVERLAY_HIGHBRIDGE_TWO_NS);
	for (int along = 1; along < last; along++) {
		Cell const c = site.Deck(along);
		if (!NarrowHigh::Is_Anchor(Map[c])) {
			new OverlayClass(OverlayTypes[deck], c, HOUSE_NONE);
		}
	}

	bool const near_hut = Place_Narrow_High_Hut(site, false);
	bool const far_hut = Place_Narrow_High_Hut(site, true);
	DebugString("[RMG] elevated bridge lanes=%d axis=%s anchor=%d,%d gap=%d piers=%d huts=%d\n", site.Lanes, site.IsEastWest ? "EW" : "NS",
		site.Deck(0).X, site.Deck(0).Y, site.Gap, site.PierCount, (near_hut ? 1 : 0) + (far_hut ? 1 : 0));
}

unsigned Narrow_High_Order(int x, int y, int salt)
{
	unsigned h = (unsigned)RandomMapGen.SeedData.Seed * 0x9E3779B1u ^ (unsigned)(y * MapCellStride + x) * 0x85EBCA77u ^ (unsigned)salt * 0xC2B2AE3Du;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 13;
	return(h);
}

void Generate_Narrow_High_Bridges(void)
{
	if (!Rulesets::Is_Definitive() || IsometricTileTypeClass::NarrowBridgeSet < 0
		|| IsometricTileTypeClass::NarrowBridgeSet + NarrowHigh::SET_COUNT > IsometricTileTypes.Count() || OverlayTypes.Count() <= OVERLAY_HIGHBRIDGE_TRUSS_NS) {
		return;
	}

	bool const allow_hung = (IsometricTileTypeClass::SuspensionBridgeShare > 0)
		&& Scen != NULL && (Scen->Theater == THEATER_PACIFICNW || Scen->Theater == THEATER_TOKYO)
		&& IsometricTileTypeClass::FurtherSetCounts[HalfCliff::FURTHER_SUSPENSION_BRIDGES] >= SuspensionMath::TILE_COUNT
		&& Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT;

	std::vector<NarrowHighSite> sites;
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const at = cptr->CellID;
		if (cptr->Height < 4) {
			continue;
		}
		for (int axis = 0; axis < 2; axis++) {
			NarrowHighSite site;
			site.At = at;
			site.IsEastWest = (axis == 0);
			// The near bank ends here, and the far one is the first cell of the same height.
			if (!My_In_Radar(site.Spot(1, 0)) || Map[site.Spot(1, 0)].Height != cptr->Height - 4) {
				continue;
			}
			site.Gap = 1;
			while (site.Gap <= NARROWHIGH_GAP_MAX && My_In_Radar(site.Spot(site.Gap + 1, 0)) && Map[site.Spot(site.Gap + 1, 0)].Height == cptr->Height - 4) {
				site.Gap++;
			}
			if (site.Gap < NARROWHIGH_GAP_MIN || site.Gap > NARROWHIGH_GAP_MAX) {
				continue;
			}
			for (site.Lanes = 1; site.Lanes <= 2; site.Lanes++) {
				NarrowHighSite candidate = site;
				bool chosen = false;
				if (site.Lanes == 2 && allow_hung
					&& site.Gap >= SuspensionMath::GAP_MIN && site.Gap <= SuspensionMath::GAP_MAX
					&& (Narrow_High_Order(at.X, at.Y, 7) % 100u) < (unsigned)IsometricTileTypeClass::SuspensionBridgeShare) {
					candidate.IsHung = true;
					chosen = Judge_Narrow_High_Site(candidate);
					if (!chosen) {
						candidate = site;
					}
				}
				if (chosen || Judge_Narrow_High_Site(candidate)) {
					// Banks straight enough for two lanes are the rarer ones, so those go first more often than not.
					candidate.Order = Narrow_High_Order(at.X, at.Y, axis * 2 + candidate.Lanes) >> (candidate.Lanes == 2 ? 2 : 0);
					sites.push_back(candidate);
				}
			}
		}
	}
	std::sort(sites.begin(), sites.end(), [](NarrowHighSite const & a, NarrowHighSite const & b) {
		if (a.Order != b.Order) return(a.Order < b.Order);
		if (a.At.Y != b.At.Y) return(a.At.Y < b.At.Y);
		if (a.At.X != b.At.X) return(a.At.X < b.At.X);
		return(a.IsEastWest != b.IsEastWest ? a.IsEastWest : a.Lanes < b.Lanes);
	});

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	int const copies = RMGSymmetry::Copy_Count(sym);
	int const most = RandomMapGen.Scaled_Content(3);
	int const most_looks = RandomMapGen.Scaled_Content(NARROWHIGH_LOOKS);
	int const wanted = std::clamp((RandomMapGen.LocalWidth * RandomMapGen.LocalHeight) / 7000, 1, most);
	std::vector<Rect> taken;
	int placed = 0;
	int looks = 0;
	int close = 0;		// Sites too near to a start or to another bridge, or that do not fit every side of the map,
	int needless = 0;	// those with a short way round or a ledge for a bank,
	int harmful = 0;	// and those whose bank ends and piers would close a way.
	int const site_count = (int)sites.size();
	int const longest = most_looks + std::min(site_count, 40);
	for (int index = 0; index < 2 * site_count; index++) {
		bool const is_again = index >= site_count;
		if (placed >= (is_again ? 1 : wanted) || looks >= (is_again ? longest : most_looks)) {
			if (is_again || placed > 0) {
				break;
			}
			index = site_count - 1;
			continue;
		}
		NarrowHighSite const & site = sites[index % site_count];

		std::vector<NarrowHighSite> orbit;
		Rect const area = site.Area();
		bool ok = true;
		for (int copy = 0; copy < copies && ok; copy++) {
			int w = area.Width;
			int h = area.Height;
			Transform_Footprint_Dims(area.Width, area.Height, sym, copy, w, h);
			Cell const at = Symmetry_Transform_Footprint(Cell(area.X, area.Y), area.Width, area.Height, sym, copy);
			Rect const there(at.X, at.Y, w, h);
			NarrowHighSite twin = site;
			twin.Set_Area(there, (sym == RMGSymmetry::Mode::FourWay && copy >= 2) ? !site.IsEastWest : site.IsEastWest);
			if (site.IsHung && site.PierCount > 0) {
				int const last = site.Gap + 1;
				bool const reverse = (copy == 1 || (sym == RMGSymmetry::Mode::FourWay && copy == 3));
				twin.PierCount = site.PierCount;
				for (int pk = 0; pk < site.PierCount; pk++) {
					int const src = reverse ? (site.PierCount - 1 - pk) : pk;
					twin.Piers[pk] = reverse ? (last - site.Piers[src]) : site.Piers[src];
					twin.PierWet[pk] = site.PierWet[src];
				}
			}
			bool seen = false;
			for (NarrowHighSite const & other : orbit) {
				seen = seen || (other.At == twin.At && other.IsEastWest == twin.IsEastWest);
			}
			if (seen) {
				continue;
			}
			Rect const wide(there.X - NARROWHIGH_APART, there.Y - NARROWHIGH_APART, there.Width + 2 * NARROWHIGH_APART, there.Height + 2 * NARROWHIGH_APART);
			for (Rect const & other : taken) {
				ok = ok && !Rects_Overlap(wide, other);
			}
			Rect const close(there.X - 5, there.Y - 5, there.Width + 10, there.Height + 10);
			for (NarrowHighSite const & other : orbit) {
				ok = ok && !Rects_Overlap(close, other.Area());
			}
			for (int start = 0; start < RandomMapGen.SeedData.Start_Count() && ok; start++) {
				if (Scen->Is_Valid_Waypoint(WAYPOINT(start))) {
					Cell const c = Scen->Get_Waypoint_Cell(WAYPOINT(start));
					Rect const keep(there.X - NARROWHIGH_START_DIST, there.Y - NARROWHIGH_START_DIST, there.Width + 2 * NARROWHIGH_START_DIST, there.Height + 2 * NARROWHIGH_START_DIST);
					ok = !keep.Is_Point_Within(Point2D(c.X, c.Y));
				}
			}
			ok = ok && Judge_Narrow_High_Site(twin, twin.IsHung);
			orbit.push_back(twin);
		}
		if (!ok) {
			close += is_again ? 0 : 1;
			continue;
		}
		looks++;
		if (!Is_Narrow_High_Worthwhile(site, site.Gap + (is_again ? NARROWHIGH_LEAST_DETOUR : NARROWHIGH_DETOUR))) {
			needless += is_again ? 0 : 1;
			continue;
		}
		if (RandomMapGen.SeedData.Is_Mended()) {
			std::vector<Cell> barrier;
			for (NarrowHighSite const & one : orbit) {
				Add_Narrow_High_Barrier(one, barrier);
			}
			if (!Is_Way_Round_Left(barrier)) {
				harmful += is_again ? 0 : 1;
				continue;
			}
		}
		for (NarrowHighSite const & one : orbit) {
			Stamp_Narrow_High_Bridge(one);
			taken.push_back(one.Area());
		}
		placed++;
	}
	DebugString("[RMG] elevated bridges: %d sites, %d measured, %d of %d placed; %d too near or not alike, %d needless, %d would close a way\n",
		site_count, looks, placed, wanted, close, needless, harmful);
}

} // namespace

bool MapGeneratorClass::Try_Place_Narrow_Dirt_Road_Bridge(Cell const & start_l0, FacingType dir, Rect * out_bridge)
{
	Init_Dirt_Roads();
	std::vector<std::pair<IsometricTileType, Cell>> approach;
	std::vector<std::pair<IsometricTileType, Cell>> far_roads;
	Rect bridge(0, 0, 0, 0);
	bool horiz = true;
	if (!Try_Place_Narrow_Bridge_Crossing(start_l0, dir, RMGSymmetry::Mode::None, approach, far_roads, bridge, horiz)) {
		return(false);
	}
	Stamp_Narrow_Bridge(bridge, horiz);
	if (out_bridge != NULL) {
		*out_bridge = bridge;
	}
	return(true);
}


bool RMG_Can_Stamp_Water_Bridge(Rect const & bridge, bool horizontal, std::vector<Rect> const & existing_planned)
{
	if (!Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		return(false);
	}
	int const lanes = horizontal ? bridge.Height : bridge.Width;
	if (lanes < 1 || lanes > 2) {
		return(false);
	}
	if (OverlayTypes.Count() <= (lanes == 1 ? OVERLAY_SINGLE_LOWBRIDGE_E4 : OVERLAY_NARROW_LOWBRIDGE_E4)) {
		return(false);
	}
	if (!Is_Narrow_Bridge_Allowed(bridge, horizontal) || !Is_Village_Bridge_Alone(bridge, horizontal, existing_planned)) {
		return(false);
	}
	if (BuildingTypeClass::From_Name("CABHUT") == STRUCT_NONE || House_From_HousesType(HouseTypeClass::From_Name("Neutral")) == nullptr) {
		return false;
	}
	// The repair scan must see the proposed deck before any overlays are written.
	Rect const hut_boxes[2] = {
		horizontal ? Rect(bridge.X - 2, bridge.Y - 2, 4, lanes + 3) : Rect(bridge.X - 2, bridge.Y - 2, lanes + 3, 4),
		horizontal ? Rect(bridge.X + bridge.Width - 3, bridge.Y - 2, 4, lanes + 3) : Rect(bridge.X - 2, bridge.Y + bridge.Height - 3, lanes + 3, 4)
	};
	for (Rect const & box : hut_boxes) {
		for (int y = box.Y; y < box.Y + box.Height + 1; y++) {
			for (int x = box.X; x < box.X + box.Width + 1; x++) {
				Cell const c(x, y);
				if (!My_In_Radar(c) || !Map.In_Local_Radar(c)) continue;
				CellClass const & cell = Map[c];
				if (cell.Overlay == OVERLAY_NONE && cell.Is_Tile_Clear() && cell.Cell_Occupier() == NULL
					&& Can_Place_Linked_Bridge_Hut(c, &bridge, true, horizontal)) {
					return(true);
				}
			}
		}
	}
	return(false);
}


bool RMG_Stamp_Water_Bridge(Rect const & bridge, bool horizontal)
{
	if (!Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		return(false);
	}
	if (!Is_Narrow_Bridge_Allowed(bridge, horizontal)) {
		return(false);
	}
	return Stamp_Narrow_Bridge(bridge, horizontal);
}


bool RMG_Dirt_Road_Connects(CellClass const & cell, FacingType facing)
{
	if (!cell.Is_Tile_Dirt_Road() || cell.ITType < 0 || cell.ITType >= IsometricTileTypes.Count()) return false;
	auto const * type = IsometricTileTypes[cell.ITType];
	if (type == nullptr || type->Width <= 0) return false;
	Cell const offset(cell.SubTile % type->Width, cell.SubTile / type->Width);
	DirtRoadTile const & tile = DirtRoadTiles[Dirt_Road_Tile_Index(cell.ITType)];
	for (int i = 0; i < tile.Count; ++i) {
		if (tile.Links[i].Offset == offset && tile.Links[i].Facing == facing) return true;
	}
	return false;
}


void RMG_Mend_Dirt_Road_Ends(unsigned terrain_seed)
{
	if (!Rulesets::Is_Definitive() || !RandomMapGen.SeedData.Is_Mended() || Session.IsWDT) {
		return;
	}
	(void)terrain_seed;
	Init_Dirt_Roads();

	auto is_dirt_tile = [](IsometricTileType ittype) {
		if (ittype >= IsometricTileTypeClass::DirtRoadCurve && ittype < IsometricTileTypeClass::DirtRoadCurve + DIRT_ROAD_TILE_TOTAL) {
			return(true);
		}
		return(IsometricTileTypeClass::DirtRoadSlopes != ISOTILE_INVALID
			&& ittype >= IsometricTileTypeClass::DirtRoadSlopes
			&& ittype < IsometricTileTypeClass::DirtRoadSlopes + DIRT_ROAD_SLOPES_COUNT);
	};

	std::vector<Cell> building_cells;
	for (int i = 0; i < Buildings.Count(); i++) {
		BuildingClass const * b = Buildings[i];
		if (b == NULL || b->IsInLimbo || b->Class == NULL || b->Class->IsBridgeRepairHut) continue;
		Cell const base = b->Get_Coord().As_Cell();
		for (Cell const * off = b->Class->Occupy_List(true); *off != REFRESH_EOL; off++) {
			Cell const c = base + *off;
			if (My_In_Radar(c)) building_cells.push_back(c);
		}
	}

	auto is_dirt_anchor = [&](IsometricTileType tile, Cell const & origin) {
		IsometricTileTypeClass const * itype = IsometricTileTypes[tile];
		if (itype == NULL) return(true);
		for (int dy = 0; dy < itype->Height; dy++) {
			for (int dx = 0; dx < itype->Width; dx++) {
				Cell const c = origin + Cell(dx, dy);
				if (!My_In_Radar(c) || !Map.In_Local_Radar(c)) return(true);
				for (int dir = FACING_FIRST; dir < FACING_COUNT; dir += 2) {
					Cell const edge_probe = c + Cell(AdjacentCell[dir].X * 2, AdjacentCell[dir].Y * 2);
					if (!Map.In_Local_Radar(edge_probe)) return(true);
				}
				for (Cell const & bc : building_cells) {
					if (std::max(abs(c.X - bc.X), abs(c.Y - bc.Y)) <= 4) return(true);
				}
				for (int ny = -2; ny <= 2; ny++) {
					for (int nx = -2; nx <= 2; nx++) {
						Cell const nb = c + Cell(nx, ny);
						if (!My_In_Radar(nb)) continue;
						CellClass const & g = Map[nb];
						int const fset = IsometricTileTypeClass::Further_Set(g.ITType);
						if (RMG_Is_On_Farm(nb) || RMG_Is_On_Airport(nb)
							|| Overlay_Is_Any_Low_Bridge(g.Overlay) || g.Is_Tile_High_Bridge() || g.IsBridgeDeck || g.IsUnderBridge
							|| g.Has_Tunnel() || fset == HalfCliff::FURTHER_LIT_ROAD_TUNNELS || fset == HalfCliff::FURTHER_ROCK_ROAD_TUNNELS
							|| fset == HalfCliff::FURTHER_SEA_WALLS || fset == HalfCliff::FURTHER_SEA_PATHS
							|| fset == HalfCliff::FURTHER_FARM_TRACKS
							|| fset == HalfCliff::FURTHER_QUAYS || fset == HalfCliff::FURTHER_WHARVES
							|| HalfCliff::Is_Crosswalk_Set(fset) || HalfCliff::Is_Airport_Ground(fset)) {
							return(true);
						}
						if (abs(nx) + abs(ny) == 1 && (g.Is_Tile_Narrow_Road() || g.Is_Tile_Paved_Road() || g.Is_Tile_Paved_Road_End())
							&& RMG_Dirt_Road_Connects(Map[c], nx ? (nx > 0 ? FACING_E : FACING_W) : (ny > 0 ? FACING_S : FACING_N))) {
							return(true);
						}
					}
				}
			}
		}
		return(false);
	};

	struct DirtInst
	{
		IsometricTileType Tile = ISOTILE_NONE;
		Cell Origin;
	};

	auto build_graph = [&](std::vector<DirtInst> & insts, std::vector<RMGRoadNet::RoadNode> & nodes, std::map<std::pair<int, int>, int> & cell_map) {
		insts.clear();
		nodes.clear();
		cell_map.clear();

		Map.Reset_Iterator();
		for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			if (!is_dirt_tile(cptr->ITType) || cptr->SubTile != 0) continue;
			IsometricTileTypeClass const * itype = IsometricTileTypes[cptr->ITType];
			if (itype == NULL) continue;
			int const id = (int)insts.size();
			insts.push_back({cptr->ITType, cptr->CellID});
			RMGRoadNet::RoadNode node;
			node.X = cptr->CellID.X;
			node.Y = cptr->CellID.Y;
			node.System = RMGRoadNet::RoadSystem::DIRT;
			node.IsTerminalAnchor = is_dirt_anchor(cptr->ITType, cptr->CellID);
			node.CanPrune = true;
			nodes.push_back(node);
			for (int dy = 0; dy < itype->Height; dy++) {
				for (int dx = 0; dx < itype->Width; dx++) {
					Cell const c = cptr->CellID + Cell(dx, dy);
					if (My_In_Radar(c) && Map[c].ITType == cptr->ITType) {
						cell_map[{c.X, c.Y}] = id;
					}
				}
			}
		}

		for (int i = 0; i < (int)insts.size(); i++) {
			DirtRoadTile const & dt = DirtRoadTiles[Dirt_Road_Tile_Index(insts[i].Tile)];
			for (int k = 0; k < dt.Count; k++) {
				Cell const conn = Adjacent_Cell(insts[i].Origin + dt.Links[k].Offset, dt.Links[k].Facing);
				auto it = cell_map.find({conn.X, conn.Y});
				if (it != cell_map.end() && it->second != i) {
					if (std::find(nodes[i].Neighbors.begin(), nodes[i].Neighbors.end(), it->second) == nodes[i].Neighbors.end()) {
						nodes[i].Neighbors.push_back(it->second);
					}
					if (std::find(nodes[it->second].Neighbors.begin(), nodes[it->second].Neighbors.end(), i) == nodes[it->second].Neighbors.end()) {
						nodes[it->second].Neighbors.push_back(i);
					}
				}
			}
		}
	};

	RMGSymmetry::Mode const sym = Symmetry_Mode();
	int const copies = RMGSymmetry::Copy_Count(sym);

	std::vector<DirtInst> insts;
	std::vector<RMGRoadNet::RoadNode> nodes;
	std::map<std::pair<int, int>, int> cell_map;
	build_graph(insts, nodes, cell_map);

	// Pass 1: Straight cardinal stitch of degree-1 DirtRoad caps within 3..16 cells of another DirtRoad (or <= 20 cells of map edge).
	int stitched = 0;
	for (int const u : RMGRoadNet::Find_Dead_Ends(nodes)) {
		if (copies > 1 && !Is_Canonical_Symmetry_Cell(insts[u].Origin, sym)) continue;
		DirtRoadTile const & dt = DirtRoadTiles[Dirt_Road_Tile_Index(insts[u].Tile)];
		if (dt.Count != 1) continue;
		FacingType const back = dt.Links[0].Facing;
		if (back != FACING_N && back != FACING_S && back != FACING_E && back != FACING_W) continue;
		FacingType const fwd = Facing_Add(back, FACING_180);
		Cell const step = AdjacentCell[fwd];
		Cell const start_l0 = insts[u].Origin + dt.Links[0].Offset;

		int span = 0;
		bool hit_target = false;
		for (int d = 1; d <= RMGRoadNet::STITCH_EDGE_MAX_DIST; d++) {
			Cell const probe = start_l0 + Cell(step.X * d, step.Y * d);
			if (!My_In_Radar(probe)) break;
			if (!Map.In_Local_Radar(probe)) {
				if (d >= 2 && d <= RMGRoadNet::STITCH_EDGE_MAX_DIST) {
					span = d;
					hit_target = true;
				}
				break;
			}
			if (is_dirt_tile(Map[probe].ITType) && d >= RMGRoadNet::STITCH_MIN_DIST && d <= RMGRoadNet::STITCH_MAX_DIST) {
				auto it = cell_map.find({probe.X, probe.Y});
				if (it != cell_map.end() && it->second != u) {
					span = d - 1;
					hit_target = true;
				}
				break;
			}
		}
		if (!hit_target || span <= 0) continue;

		// Remove cap (and its symmetric copies if mirrored), try laying a straight dirt span, restore on failure.
		std::vector<std::pair<IsometricTileType, Cell>> removed_caps;
		for (int copy = 0; copy < copies; copy++) {
			IsometricTileType ct = ISOTILE_NONE;
			Cell co;
			if (Transform_Dirt_Road_Tile(insts[u].Tile, insts[u].Origin, sym, copy, ct, co)) {
				bool seen = false;
				for (auto const & r : removed_caps) {
					if (r.second == co) seen = true;
				}
				if (!seen) {
					MapGeneratorClass::Remove_Tile(ct, co);
					removed_caps.push_back({ct, co});
				}
			}
		}
		std::vector<std::pair<IsometricTileType, Cell>> placed_span;
		bool ok = Try_Fill_Straight_Dirt_Span(start_l0, fwd, span, placed_span);
		if (ok && copies > 1) {
			for (auto const & p : placed_span) {
				for (int copy = 1; copy < copies && ok; copy++) {
					IsometricTileType mt = ISOTILE_NONE;
					Cell mc;
					if (!Transform_Dirt_Road_Tile(p.first, p.second, sym, copy, mt, mc)
						|| !MapGeneratorClass::Can_Place_Tile(mt, mc, false, true)) {
						ok = false;
					}
				}
			}
		}
		if (ok) {
			if (copies > 1) {
				Mirror_Dirt_Road_List(placed_span, sym);
			}
			stitched++;
		} else {
			for (auto it = placed_span.rbegin(); it != placed_span.rend(); ++it) {
				MapGeneratorClass::Remove_Tile(it->first, it->second);
			}
			for (auto const & r : removed_caps) {
				MapGeneratorClass::Place_Tile(r.first, r.second);
			}
		}
	}

	// Pass 2: Rebuild graph and prune unstitchable open-field DirtRoad stubs back to their last degree >= 2 junction.
	build_graph(insts, nodes, cell_map);
	std::vector<bool> pruned = RMGRoadNet::Compute_Prune_Set(nodes);

	// Enforce symmetry on prune mask.
	if (copies > 1) {
		std::vector<bool> sym_pruned = pruned;
		for (int i = 0; i < (int)insts.size(); i++) {
			if (!pruned[i]) continue;
			bool all_pruned = true;
			for (int copy = 1; copy < copies && all_pruned; copy++) {
				IsometricTileType mt = ISOTILE_NONE;
				Cell mc;
				if (!Transform_Dirt_Road_Tile(insts[i].Tile, insts[i].Origin, sym, copy, mt, mc)) {
					all_pruned = false;
					break;
				}
				auto it = cell_map.find({mc.X, mc.Y});
				if (it == cell_map.end() || !pruned[it->second]) {
					all_pruned = false;
				}
			}
			if (!all_pruned) sym_pruned[i] = false;
		}
		pruned = sym_pruned;
	}

	// Never prune a piece whose surviving neighbor cannot cleanly drop the pruned link (prevents torn DirtRoad edges).
	bool changed = true;
	while (changed) {
		changed = false;
		for (int i = 0; i < (int)insts.size(); i++) {
			if (pruned[i]) continue;
			bool borders_pruned = false;
			for (int nb : nodes[i].Neighbors) {
				if (pruned[nb]) {
					borders_pruned = true;
					break;
				}
			}
			if (!borders_pruned) continue;
			// Check if surviving junction i has an exact lower-degree DirtRoadTile replacement matching its remaining links.
			DirtRoadTile const & dt = DirtRoadTiles[Dirt_Road_Tile_Index(insts[i].Tile)];
			RMGRoad::Link kept[RMGRoad::MAX_LINKS];
			int kept_count = 0;
			for (int k = 0; k < dt.Count; k++) {
				Cell const conn = Adjacent_Cell(insts[i].Origin + dt.Links[k].Offset, dt.Links[k].Facing);
				auto it = cell_map.find({conn.X, conn.Y});
				if (it != cell_map.end() && pruned[it->second]) continue;
				kept[kept_count++] = {insts[i].Origin.X + dt.Links[k].Offset.X, insts[i].Origin.Y + dt.Links[k].Offset.Y, (int)dt.Links[k].Facing};
			}
			bool has_replacement = false;
			if (kept_count > 0 && kept_count < dt.Count) {
				for (int cidx = 0; cidx < DIRT_ROAD_TILE_TOTAL; cidx++) {
					DirtRoadTile const & cand = DirtRoadTiles[cidx];
					if (cand.Count != kept_count || cand.ITType == ISOTILE_NONE) continue;
					RMGRoad::Link links[RMGRoad::MAX_LINKS];
					for (int k = 0; k < cand.Count; k++) {
						links[k] = {cand.Links[k].Offset.X, cand.Links[k].Offset.Y, (int)cand.Links[k].Facing};
					}
					RMGSymmetry::Point place;
					if (RMGRoad::Fits(kept, kept_count, links, cand.Count, place)) {
						has_replacement = true;
						break;
					}
				}
			}
			if (!has_replacement) {
				// Keep the immediate pruned neighbor(s) (and their symmetric copies) so the junction stays whole.
				for (int nb : nodes[i].Neighbors) {
					if (pruned[nb]) {
						pruned[nb] = false;
						changed = true;
						for (int copy = 1; copy < copies; copy++) {
							IsometricTileType mt = ISOTILE_NONE;
							Cell mc;
							if (Transform_Dirt_Road_Tile(insts[nb].Tile, insts[nb].Origin, sym, copy, mt, mc)) {
								auto mit = cell_map.find({mc.X, mc.Y});
								if (mit != cell_map.end() && pruned[mit->second]) {
									pruned[mit->second] = false;
								}
							}
						}
					}
				}
			}
		}
	}

	int pruned_count = 0;
	for (int i = 0; i < (int)insts.size(); i++) {
		if (!pruned[i]) continue;
		IsometricTileTypeClass const * itype = IsometricTileTypes[insts[i].Tile];
		MapGeneratorClass::Remove_Tile(insts[i].Tile, insts[i].Origin);
		MapGeneratorClass::Mark_Tile(insts[i].Tile, insts[i].Origin, false);
		if (itype != NULL) {
			for (int dy = 0; dy < itype->Height; dy++) {
				for (int dx = 0; dx < itype->Width; dx++) {
					Cell const c = insts[i].Origin + Cell(dx, dy);
					if (My_In_Radar(c)) {
						Map[c].Recalc_Attributes();
					}
				}
			}
		}
		pruned_count++;
	}

	// Replace surviving junctions whose pruned branches were removed with matching lower-degree DirtRoadTiles.
	for (int i = 0; i < (int)insts.size(); i++) {
		if (pruned[i]) continue;
		bool borders_pruned = false;
		for (int nb : nodes[i].Neighbors) {
			if (pruned[nb]) {
				borders_pruned = true;
				break;
			}
		}
		if (!borders_pruned) continue;
		DirtRoadTile const & dt = DirtRoadTiles[Dirt_Road_Tile_Index(insts[i].Tile)];
		RMGRoad::Link kept[RMGRoad::MAX_LINKS];
		int kept_count = 0;
		for (int k = 0; k < dt.Count; k++) {
			Cell const conn = Adjacent_Cell(insts[i].Origin + dt.Links[k].Offset, dt.Links[k].Facing);
			auto it = cell_map.find({conn.X, conn.Y});
			if (it != cell_map.end() && pruned[it->second]) continue;
			kept[kept_count++] = {insts[i].Origin.X + dt.Links[k].Offset.X, insts[i].Origin.Y + dt.Links[k].Offset.Y, (int)dt.Links[k].Facing};
		}
		if (kept_count <= 0 || kept_count >= dt.Count) continue;
		for (int cidx = 0; cidx < DIRT_ROAD_TILE_TOTAL; cidx++) {
			DirtRoadTile const & cand = DirtRoadTiles[cidx];
			if (cand.Count != kept_count || cand.ITType == ISOTILE_NONE) continue;
			RMGRoad::Link links[RMGRoad::MAX_LINKS];
			for (int k = 0; k < cand.Count; k++) {
				links[k] = {cand.Links[k].Offset.X, cand.Links[k].Offset.Y, (int)cand.Links[k].Facing};
			}
			RMGSymmetry::Point place;
			if (RMGRoad::Fits(kept, kept_count, links, cand.Count, place)) {
				MapGeneratorClass::Remove_Tile(insts[i].Tile, insts[i].Origin);
				Cell const new_origin(place.X, place.Y);
				if (MapGeneratorClass::Can_Place_Tile(cand.ITType, new_origin, false, true)) {
					MapGeneratorClass::Place_Tile(cand.ITType, new_origin);
				} else {
					MapGeneratorClass::Place_Tile(insts[i].Tile, insts[i].Origin);
				}
				break;
			}
		}
	}

	if (stitched > 0 || pruned_count > 0) {
		DebugString("[ROADNET] DirtRoads dead-end mend: %d stitched, %d stub tiles pruned\n", stitched, pruned_count);
	}
}

bool MapGeneratorClass::Generate_Rural_Roads(const Cell & cell)
{
	std::deque<DirtRoadNode> queue;
	std::vector<std::pair<IsometricTileType, Cell>> placed_roads;
	RMGSymmetry::Mode const sym = Symmetry_Mode();

	int processed = 0;

	/*
	 * Pick a junction tile that fits at the starting cell. All eleven junction
	 * shapes are tried once, beginning at a random shape so that the roads
	 * don't always start out looking the same.
	 */
	int attempt = 0;
	unsigned int random_offset = Pick_Random_UInt(0, 10);
	IsometricTileType junction;
	while (true) {
		junction = (IsometricTileType)(IsometricTileTypeClass::DirtRoadJunction + (int)(random_offset + attempt) % DIRT_ROAD_JUNCTION_COUNT);
		if (Can_Place_Road(junction, cell, false, false)) {
			break;
		}
		if (++attempt >= 11) {
			return(false);
		}
	}

	/*
	 * Seed the work queue with the junction tile. It has no cap tile and no
	 * back link, since there is no road leading into it yet.
	 */
	DirtRoadNode root(junction, cell, ISOTILE_NONE, cell, -1);
	queue.push_back(root);

	/*
	 * Grow the road network breadth-first until the queue runs dry or the
	 * pending road count reaches its limit.
	 */
	while ((int)queue.size() < 1020) {
		bool success = true;
		DirtRoadNode node = queue.front();

		int child_count = 0;
		DirtRoadNode * children = NULL;

		if (node.Tile != ISOTILE_NONE) {

			/*
			 * Commit this tile to the map. The cap tile that provisionally
			 * terminated the road here is no longer needed.
			 */
			if (node.CapTile != ISOTILE_NONE) {
				Mark_Road(node.CapTile, node.CapOrigin, false);
			}
			Place_Tile(node.Tile, node.Origin);
			Mark_Road_Images(node.Tile, node.Origin, true);

			DirtRoadTile & tile = DirtRoadTiles[Dirt_Road_Tile_Index(node.Tile)];

			/*
			 * Extend the road out of every link of this tile except the one
			 * that leads back the way it came.
			 */
			if (tile.Count > 1) {
				int link_count = tile.Count - (node.BackLinkIndex != -1);
				children = new DirtRoadNode[link_count];
				if (children != NULL) {
					DirtRoadNode * child = children;
					for (int link_index = 0; link_index < tile.Count; link_index++) {
						if (link_index != node.BackLinkIndex) {
							DirtRoadLink link = tile.Links[link_index];
							FacingType reverse = Facing_Sub(link.Facing, FACING_180);

							/*
							 * Find a road piece to continue with at the cell this
							 * link connects to, along with a cap piece in case the
							 * continuation is later rolled back. Failing to connect
							 * dooms the whole tile.
							 */
							Cell connection = Adjacent_Cell(node.Origin + link.Offset, link.Facing);
							int cap_link = 0;
							if (Find_Dirt_Road_Tile(reverse, connection, 1, child->CapTile, child->CapOrigin, cap_link)) {
								if (!Find_Dirt_Road_Tile(reverse, connection, 4, child->Tile, child->Origin, child->BackLinkIndex)) {
									child->BackLinkIndex = cap_link;
								} else {
									Mark_Road(child->Tile, child->Origin, true);
								}
								Mark_Road(child->CapTile, child->CapOrigin, true);
								child_count++;
								child++;
							} else {
								success = false;
								break;
							}
						}
					}
				}
			}
		}

		if (success && node.Tile != ISOTILE_NONE) {
			placed_roads.push_back(std::make_pair(node.Tile, node.Origin));

			/*
			**	Every link found a continuation, so queue the new road pieces up
			**	for processing of their own links.
			*/
			if (children != NULL) {
				DirtRoadNode * src = children;
				for (int j = 0; j < child_count; j++) {
					queue.push_back(*src);
					src++;
				}
			}
		} else {

			/*
			 * One of the links could not be connected. Take the tile back off
			 * the map, unmark whatever continuations were already found, and
			 * terminate the incoming road with the cap tile instead.
			 */
			if (node.Tile != ISOTILE_NONE) {
				Remove_Tile(node.Tile, node.Origin);
				DirtRoadNode * undo = children;
				while (child_count > 0) {
					if (undo->Tile != ISOTILE_NONE) {
						Mark_Road(undo->Tile, undo->Origin, false);
					}
					if (undo->CapTile != ISOTILE_NONE) {
						Mark_Road(undo->CapTile, undo->CapOrigin, false);
					}
					undo++;
					--child_count;
				}
			}
			if (node.CapTile != ISOTILE_NONE) {
				Place_Tile(node.CapTile, node.CapOrigin);
				Mark_Road_Images(node.CapTile, node.CapOrigin, true);
				placed_roads.push_back(std::make_pair(node.CapTile, node.CapOrigin));
			}
		}

		if (children != NULL) {
			delete[] children;
		}

		queue.pop_front();
		processed++;
		if (queue.empty()) {
			if (processed > 1) {
				Finish_Rural_Road_Network(placed_roads, sym);
			}
			return(processed > 1);
		}
	}

	/*
	 * The pending road count reached its limit before the network was
	 * finished. Every pending road gets sealed off with its cap tile.
	 */
	while (!queue.empty()) {
		DirtRoadNode node = queue.front();
		Place_Tile(node.CapTile, node.CapOrigin);
		placed_roads.push_back(std::make_pair(node.CapTile, node.CapOrigin));
		queue.pop_front();
	}
	if (processed > 1) {
		Finish_Rural_Road_Network(placed_roads, sym);
	}
	return(processed > 1);
}

// --- FACING 0 (NORTH) ---
static int Road_N_1Way[] = {95, 96, 97};
static int Road_N_2Way[] = {0, 1, 2, 3, 4, 5, 11, 84, 85, 86, 87, 88, 89, 90, 91, 98, 99};
static int Road_N_3Way[] = {24, 26, 27};
static int Road_N_4Way[] = {28};

// --- FACING 1 (NORTHEAST) ---
static int Road_NE_1Way[] = {45, 46, 47};
static int Road_NE_2Way[] = {0, 6, 7, 8, 9, 10, 11, 35, 36, 37, 38, 39, 40, 41, 48, 49};
static int Road_NE_3Way[] = {29, 31, 32, 34};
static int Road_NE_4Way[] = {33};

// --- FACING 2 (EAST) ---
static int Road_E_1Way[] = {62, 63, 64};
static int Road_E_2Way[] = {1, 6, 12, 13, 14, 15, 51, 52, 53, 54, 55, 56, 57, 58, 65, 66};
static int Road_E_3Way[] = {24, 25, 27, 34};
static int Road_E_4Way[] = {28};

// --- FACING 3 (SOUTHEAST) ---
static int Road_SE_1Way[] = {78, 79, 80};
static int Road_SE_2Way[] = {2, 7, 12, 16, 17, 18, 68, 69, 70, 71, 72, 73, 74, 81, 82};
static int Road_SE_3Way[] = {29, 30, 32};
static int Road_SE_4Way[] = {33};

// --- FACING 4 (SOUTH) ---
static int Road_S_1Way[] = {92, 93, 94};
static int Road_S_2Way[] = {8, 13, 16, 19, 20, 21, 84, 85, 86, 87, 88, 89, 90, 91, 98, 99};
static int Road_S_3Way[] = {24, 25, 26};
static int Road_S_4Way[] = {28};

// --- FACING 5 (SOUTHWEST) ---
static int Road_SW_1Way[] = {42, 43, 44};
static int Road_SW_2Way[] = {3, 14, 17, 19, 22, 35, 36, 37, 38, 39, 40, 41, 48, 49};
static int Road_SW_3Way[] = {29, 30, 31};
static int Road_SW_4Way[] = {33};

// --- FACING 6 (WEST) ---
static int Road_W_1Way[] = {59, 60, 61};
static int Road_W_2Way[] = {4, 9, 18, 20, 23, 51, 52, 53, 54, 55, 56, 57, 58, 65, 66};
static int Road_W_3Way[] = {25, 26, 27, 34};
static int Road_W_4Way[] = {28};

// --- FACING 7 (NORTHWEST) ---
static int Road_NW_1Way[] = {75, 76, 77};
static int Road_NW_2Way[] = {5, 10, 15, 21, 22, 23, 68, 69, 70, 71, 72, 73, 74, 81, 82};
static int Road_NW_3Way[] = {30, 31, 32};
static int Road_NW_4Way[] = {33};

/*
 * --- THE MASTER LOOKUP TABLE ---
 * Organizes the sub-arrays into FACING_COUNT arrays
 */
static int * RoadTileLibrary[FACING_COUNT][4] = {
	{ Road_N_1Way,  Road_N_2Way,  Road_N_3Way,  Road_N_4Way  }, // North
	{ Road_NE_1Way, Road_NE_2Way, Road_NE_3Way, Road_NE_4Way }, // North-East
	{ Road_E_1Way,  Road_E_2Way,  Road_E_3Way,  Road_E_4Way  }, // East
	{ Road_SE_1Way, Road_SE_2Way, Road_SE_3Way, Road_SE_4Way }, // South-East
	{ Road_S_1Way,  Road_S_2Way,  Road_S_3Way,  Road_S_4Way  }, // South
	{ Road_SW_1Way, Road_SW_2Way, Road_SW_3Way, Road_SW_4Way }, // South-West
	{ Road_W_1Way,  Road_W_2Way,  Road_W_3Way,  Road_W_4Way  }, // West
	{ Road_NW_1Way, Road_NW_2Way, Road_NW_3Way, Road_NW_4Way }  // North-West
};

/*
 * --- THE COUNT TABLE ---
 * Stores the number of tile variations available for each direction/complexity pair
 */
static int RoadTileCounts[FACING_COUNT][4] = {
	{ ARRAY_SIZE(Road_N_1Way),  ARRAY_SIZE(Road_N_2Way),  ARRAY_SIZE(Road_N_3Way),  ARRAY_SIZE(Road_N_4Way)  }, // N
	{ ARRAY_SIZE(Road_NE_1Way), ARRAY_SIZE(Road_NE_2Way), ARRAY_SIZE(Road_NE_3Way), ARRAY_SIZE(Road_NE_4Way) }, // NE
	{ ARRAY_SIZE(Road_E_1Way),  ARRAY_SIZE(Road_E_2Way),  ARRAY_SIZE(Road_E_3Way),  ARRAY_SIZE(Road_E_4Way)  }, // E
	{ ARRAY_SIZE(Road_SE_1Way), ARRAY_SIZE(Road_SE_2Way), ARRAY_SIZE(Road_SE_3Way), ARRAY_SIZE(Road_SE_4Way) }, // SE
	{ ARRAY_SIZE(Road_S_1Way),  ARRAY_SIZE(Road_S_2Way),  ARRAY_SIZE(Road_S_3Way),  ARRAY_SIZE(Road_S_4Way)  }, // S
	{ ARRAY_SIZE(Road_SW_1Way), ARRAY_SIZE(Road_SW_2Way), ARRAY_SIZE(Road_SW_3Way), ARRAY_SIZE(Road_SW_4Way) }, // SW
	{ ARRAY_SIZE(Road_W_1Way),  ARRAY_SIZE(Road_W_2Way),  ARRAY_SIZE(Road_W_3Way),  ARRAY_SIZE(Road_W_4Way)  }, // W
	{ ARRAY_SIZE(Road_NW_1Way), ARRAY_SIZE(Road_NW_2Way), ARRAY_SIZE(Road_NW_3Way), ARRAY_SIZE(Road_NW_4Way) }  // NW
};


/// <summary>
/// Finds a dirt road piece that connects the way the road needs to go.
/// This routine is used by the rural road builder to carry a road onward. It hunts the road
/// library for a shape that offers a connection facing the right way and that will fit on
/// the ground where that connection would land. How many ways the piece branches is left
/// to chance within the caller's limit, so junctions turn up of their own accord.
/// </summary>
/// <param name="facing">The direction the piece must connect in.</param>
/// <param name="target_cell">The cell the matching connection must land on.</param>
/// <param name="max_connections">The most connections the chosen piece may have.</param>
/// <param name="out_ittype">Filled in with the road piece chosen.</param>
/// <param name="out_origin">Filled in with the cell to anchor the piece at.</param>
/// <param name="out_link_index">Filled in with the connection that matched.</param>
/// <returns>bool; Was a road piece found that fits? The outputs are cleared when none
/// does.</returns>
bool MapGeneratorClass::Find_Dirt_Road_Tile(FacingType facing, Cell const & target_cell, int max_connections, IsometricTileType & out_ittype, Cell & out_origin, int & out_link_index)
{
	// Under Definitive + Mended + !Session.IsWDT, use DRSLPE (Set 23) when crossing a standard 1-level cardinal ramp.
	if (max_connections >= 2 && Rulesets::Is_Definitive() && RandomMapGen.SeedData.Is_Mended() && !Session.IsWDT
		&& IsometricTileTypeClass::DirtRoadSlopes != ISOTILE_INVALID && My_In_Radar(target_cell)
		&& Map[target_cell].Is_Tile_Ramp() && Map[target_cell].Ramp >= RAMP_WEST && Map[target_cell].Ramp <= RAMP_SOUTH) {
		int const ramp = (int)Map[target_cell].Ramp;
		bool const along_x = RMGRoadNet::Dirt_Slope_Is_Along_X(ramp);
		bool const facing_ok = along_x ? (facing == FACING_W || facing == FACING_E) : (facing == FACING_N || facing == FACING_S);
		if (facing_ok) {
			int const pref = (target_cell.X + target_cell.Y) & 1;
			for (int v = 0; v < 2; v++) {
				int const sidx = RMGRoadNet::Dirt_Slope_Index(ramp, (pref + v) & 1);
				if (sidx < 0) continue;
				DirtRoadTile & tile = DirtRoadTiles[DIRT_ROAD_TILE_TOTAL + sidx];
				int link_index = -1;
				for (int li = 0; li < tile.Count; li++) {
					if (tile.Links[li].Facing == facing) {
						link_index = li;
						break;
					}
				}
				if (link_index < 0) continue;
				Cell const origin = target_cell - tile.Links[link_index].Offset;
				if (Can_Place_Road(tile.ITType, origin, true, true)) {
					out_origin = origin;
					out_ittype = tile.ITType;
					out_link_index = link_index;
					return(true);
				}
			}
		}
	}

	int current_conn_count;
	int initial_conn_count;

	initial_conn_count = current_conn_count = 1;

	if (max_connections > 1) {
		double roll = Sample_Truncated_Normal(2.0, 0.5, 2.0, max_connections);
		initial_conn_count = current_conn_count = roll;
	}

	while (true) {
		int tile_count = RoadTileCounts[facing][current_conn_count - 1];
		int * tile_list = RoadTileLibrary[facing][current_conn_count - 1];

		int start_index;
		if (current_conn_count == 2 && Random_Fraction() < 0.7) {
			start_index = Pick_Random_UInt(7, tile_count - 1);
		} else {
			start_index = Pick_Random_UInt(0, tile_count - 1);
		}

		for (int i = 0; i < tile_count; i++) {
			DirtRoadTile & tile = DirtRoadTiles[tile_list[(i + start_index) % tile_count]];
			int link_index;
			for (link_index = 0; link_index < tile.Count; link_index++) {
				if (tile.Links[link_index].Facing == facing) {
					break;
				}
			}
			DirtRoadLink link;
			link.Offset = tile.Links[link_index].Offset;
			Cell origin = target_cell - link.Offset;
			if (Can_Place_Road(tile.ITType, origin, true, true)) {
				DirtRoadLink link2;
				link2.Offset = tile.Links[link_index].Offset;
				out_origin = target_cell - link2.Offset;
				out_ittype = tile.ITType;
				out_link_index = link_index;
				return(true);
			}
		}

		current_conn_count = (current_conn_count + 1) % (max_connections + 1);
		if (current_conn_count == 0) {
			current_conn_count = 1;
		}

		if (current_conn_count == initial_conn_count) {
			out_ittype = ISOTILE_NONE;
			out_origin = Cell(0, 0);
			out_link_index = -1;
			return(false);
		}
	}
}


/// <summary>
/// Blends the edges of the ice laid down on the map.
/// This routine runs once the ice is in place, so that every sheet of it meets the ground
/// around it with the proper transition tiles rather than a hard edge.
/// </summary>
void MapGeneratorClass::Smooth_Ice(void)
{
	// Which ice tile set a cell takes follows the map's seed, so the preview, the played map and
	// every machine agree. A generator of its own leaves the rest of the map's draws as they were.
	// The terrain seed is the map's seed on the first build (Generate_Random_Map).
	Random2Class ice_sets(RMGTerrainSeed ^ 0x1CE5u);
	IceTileSetRandom = &ice_sets;

	// Every cell Smoothen_Ice touches moves to the end of Map.DirtyIceCells, which searches the whole list. The list
	// is kept short here and put together afterwards in the same order: each cell once, where it was added last.
	std::vector<Cell> dirty;
	auto take_dirty = [&dirty]() {
		for (int i = 0; i < Map.DirtyIceCells.Count(); i++) {
			dirty.push_back(Map.DirtyIceCells[i]);
		}
		Map.DirtyIceCells.Clear();
	};
	take_dirty();

	int frst = IsometricTileTypeClass::Ice1Set;
	int last = IsometricTileTypeClass::Ice3Set + ICE_COUNT-1;
	Map.Reset_Iterator();
	CellClass * cptr = Map.Iterate();
	while (cptr != NULL) {
		int ittype = cptr->ITType;
		if (ittype >= frst && ittype <= last) {
			Cell cell = cptr->CellID;
			Map.Smoothen_Ice(cell, true);
			if (Map.DirtyIceCells.Count() >= 64) {
				take_dirty();
			}
		}
		cptr = Map.Iterate();
	}
	take_dirty();

	std::set<std::pair<int, int>> listed;
	std::vector<Cell> kept;
	for (size_t i = dirty.size(); i-- > 0; ) {
		if (listed.emplace(dirty[i].X, dirty[i].Y).second) {
			kept.push_back(dirty[i]);
		}
	}
	if (!kept.empty()) {
		Map.DirtyIceCells.Resize((int)kept.size());
		for (size_t i = kept.size(); i-- > 0; ) {
			Map.DirtyIceCells.Add(kept[i]);
		}
	}

	IceTileSetRandom = NULL;
}


namespace {

bool Is_Tech_Structure_Type(BuildingTypeClass const * type)
{
	if (type == NULL) {
		return(false);
	}
	return(type->Is_Tech_Structure());
}


struct TechRole
{
	int Key;
	RMGTech::Setting Where;
	bool UnitFactory;
	std::vector<StructType> Types;
};


struct PlacedTech
{
	Cell Anchor;
	Cell Center;
	int Role;
};


bool Is_Road_Cell(CellClass const & cell)
{
	return(cell.Is_Tile_Paved_Road() || cell.Is_Tile_Dirt_Road() || cell.Is_Tile_Narrow_Road());
}


// A ground unit can step from one cell to the next: no rock, water, wall, building or tree in
// the way and no cliff-sized height change, except onto or off a bridge.
bool Is_Land_Step(CellClass const & from, CellClass const & to)
{
	bool const bridge = from.Is_Bridge_Here() || to.Is_Bridge_Here();
	if (!to.Is_Bridge_Here()) {
		LandType const land = to.Land_Type();
		if (land == LAND_ROCK || land == LAND_WATER || land == LAND_WALL || land == LAND_TUNNEL) {
			return(false);
		}
	}
	if (!bridge && std::abs(to.Height - from.Height) > 2) {
		return(false);
	}
	return(to.Cell_Building() == NULL && to.Cell_Terrain() == NULL);
}


// The same as a wheeled or tracked vehicle takes it: no shore, no fence and no step of two levels, as the movement
// zones have it.
bool Is_Vehicle_Step(CellClass const & from, CellClass const & to)
{
	if (!Is_Land_Step(from, to)) {
		return(false);
	}
	return(from.Is_Bridge_Here() || to.Is_Bridge_Here() || (to.Passability == PASSABLE_LAND && std::abs(to.Height - from.Height) < 2));
}


// Can a ground unit still get from any side of these cells to every other it reaches across them now, once they are
// closed (rmgway.h)?
bool Is_Way_Round_Left(std::vector<Cell> const & closed)
{
	return(RMGWay::Is_Way_Round_Left(closed, Map_Cell_Count(),
		[](Cell const & cell) { return(Map_Cell_Index(cell)); },
		[](Cell const & cell) { return(Map.In_Local_Radar(cell)); },
		[](Cell const & cell, int dir) { return(Adjacent_Cell(cell, FacingType(dir))); },
		[](Cell const & from, Cell const & to) { return(Is_Vehicle_Step(Map[from], Map[to])); }));
}


// True if cell lies in the 1-cell ring around the 2x2 factory or its +Y rollout bay (0..1, 2..3).
bool Is_Old_WF_Exclusion_Cell(Cell const & anchor, Cell const & cell)
{
	int const dx = cell.X - anchor.X;
	int const dy = cell.Y - anchor.Y;
	if (dx >= -1 && dx <= 2 && dy >= -1 && dy <= 2) {
		return(true);
	}
	return((dx == 0 || dx == 1) && dy == 3);
}


bool Is_Cell_In_Any_WF_Exclusion(std::vector<Cell> const & wf_anchors, Cell const & cell)
{
	for (Cell const & a : wf_anchors) {
		if (Is_Old_WF_Exclusion_Cell(a, cell)) {
			return(true);
		}
	}
	return(false);
}


void Lay_Old_WF_Pad(Cell const & anchor, int base_height)
{
	for (int dy = -1; dy <= 3; dy++) {
		for (int dx = -1; dx <= 2; dx++) {
			if (dy == 3 && (dx < 0 || dx > 1)) {
				continue;
			}
			Cell const c(anchor.X + dx, anchor.Y + dy);
			if (!Map.In_Local_Radar(c)) {
				continue;
			}
			CellClass & cell = Map[c];
			bool const is_wf_body = (dx >= 0 && dx <= 1 && dy >= 0 && dy <= 1);
			if (cell.Height != base_height || cell.Is_Tile_With_Water() || cell.Is_Tile_Cliff()) {
				continue;
			}
			if (cell.Overlay != OVERLAY_NONE && !cell.Is_Tile_Pavement()) {
				continue;
			}
			if (!is_wf_body && cell.Cell_Occupier() != NULL) {
				continue;
			}
			if (cell.Is_Tile_Clear() || cell.Is_Tile_Pavement()) {
				cell.ITType = IsometricTileTypeClass::PaveTile;
				cell.SubTile = 0;
				MapRegionClass::CellData::Set_Inviolate(c);
			}
		}
	}
}


std::vector<StructType> Collect_Compound_Buildings(char const * const names[], int count)
{
	std::vector<StructType> pool;
	for (int i = 0; i < count; i++) {
		StructType const st = BuildingTypeClass::From_Name(names[i]);
		if (st == STRUCT_NONE) {
			continue;
		}
		BuildingTypeClass const * bt = BuildingTypes[st];
		if (bt == NULL || bt->Get_Image_Data() == NULL || bt->Is_Captureable_Here()
			|| !RMGHut::Allowed_In_Town_Dressing(bt->IsBridgeRepairHut, Is_Tech_Structure_Type(bt))) {
			continue;
		}
		pool.push_back(st);
	}
	return(pool);
}


std::vector<OverlayType> Collect_Compound_Overlays(char const * const names[], int count)
{
	std::vector<OverlayType> pool;
	for (int i = 0; i < count; i++) {
		OverlayType const ov = OverlayTypeClass::From_Name(names[i]);
		if (ov == OVERLAY_NONE || OverlayTypes[ov] == NULL || OverlayTypes[ov]->Get_Image_Data() == NULL) {
			continue;
		}
		pool.push_back(ov);
	}
	return(pool);
}


std::vector<SmudgeType> Collect_Compound_Smudges(char const * const names[], int count)
{
	std::vector<SmudgeType> pool;
	for (int i = 0; i < count; i++) {
		SmudgeType const sm = SmudgeTypeClass::From_Name(names[i]);
		if (sm == SMUDGE_NONE || SmudgeTypes[sm] == NULL || SmudgeTypes[sm]->Get_Image_Data() == NULL) {
			continue;
		}
		pool.push_back(sm);
	}
	return(pool);
}


void Place_Old_WF_Compound(
	Cell const & canonical_wf,
	std::vector<Cell> const & all_wf_anchors,
	std::vector<PlacedTech> const & all_tech,
	RMGSymmetry::Mode sym,
	bool const copy_mask[4],
	HouseClass * neutral)
{
	if (neutral == NULL || !Map.In_Local_Radar(canonical_wf)) {
		return;
	}
	int const base_height = Map[canonical_wf].Height;
	int const total_copies = RMGSymmetry::Copy_Count(sym);

	for (Cell const & a : all_wf_anchors) {
		Lay_Old_WF_Pad(a, Map[a].Height);
	}

	auto cell_clear_for_compound = [&](Cell const & c, bool allow_pave, bool check_inviolate) -> bool {
		if (!Map.In_Local_Radar(c)) {
			return(false);
		}
		if (Scen != NULL && Scen->Theater == THEATER_TOKYO && RMG_Is_By_Planned_Rail(c)) {
			return(false);
		}
		if (Is_Cell_In_Any_WF_Exclusion(all_wf_anchors, c)) {
			return(false);
		}
		for (PlacedTech const & pt : all_tech) {
			if (abs(c.X - pt.Anchor.X) <= 3 && abs(c.Y - pt.Anchor.Y) <= 3) {
				if (abs(c.X - pt.Center.X) <= 1 && abs(c.Y - pt.Center.Y) <= 1) {
					return(false);
				}
			}
		}
		if (check_inviolate && !MapRegionClass::CellData::Is_Not_Inviolate(c)) {
			return(false);
		}
		CellClass const & cell = Map[c];
		if (cell.Height != base_height || cell.Overlay != OVERLAY_NONE || cell.Cell_Occupier() != NULL) {
			return(false);
		}
		if (cell.Land_Type() == LAND_ROCK || cell.Is_Tile_With_Water() || cell.Is_Tile_Cliff()) {
			return(false);
		}
		return(cell.Is_Tile_Clear() || (allow_pave && cell.Is_Tile_Pavement()));
	};

	auto orbit_cells_for = [&](Cell const & c, Cell out[4]) -> int {
		int n = 0;
		for (int copy = 0; copy < total_copies; copy++) {
			if (copy_mask != NULL && !copy_mask[copy]) {
				continue;
			}
			Cell const tc = Symmetry_Transform(c, sym, copy);
			bool seen = false;
			for (int i = 0; i < n; i++) {
				if (out[i] == tc) {
					seen = true;
					break;
				}
			}
			if (!seen) {
				out[n++] = tc;
			}
		}
		return(n);
	};

	// Neither a building, a wall nor a prop of the yard may shut a passage; what would is left out.
	std::vector<Cell> placed_walls;
	auto leaves_a_way = [&](Cell const cells[], int count) -> bool {
		if (!RandomMapGen.SeedData.Is_Mended()) {
			return(true);
		}
		std::vector<Cell> closed(placed_walls);
		closed.insert(closed.end(), cells, cells + count);
		return(Is_Way_Round_Left(closed));
	};

	// 1. Secondary neutral uncapturable industrial & ruined civilian buildings (skip GAOLDCC2).
	static char const * const _old_yard_names[] = {
		"GAOLDCC1", "GAOLDCC4", "GAOLDCC5", "GAOLDCC6"
	};
	static char const * const _civil_ruin_names[] = {
		"ABAN03", "ABAN08", "ABAN13", "ABAN14", "ABAN15",
		"CA0014", "CA0017", "CA0018", "CA0019", "CA0020", "CA0021", "ABAN17", "ABAN18"
	};
	std::vector<StructType> yard_pool = Collect_Compound_Buildings(_old_yard_names, (int)ARRAY_SIZE(_old_yard_names));
	int const ruin_count = int(ARRAY_SIZE(_civil_ruin_names)) - (Scen->Theater == THEATER_SNOW ? 0 : 2);
	std::vector<StructType> ruin_pool = Collect_Compound_Buildings(_civil_ruin_names, ruin_count);

	auto try_compound_building_pool = [&](std::vector<StructType> & pool, int min_place, int max_place, int rmin, int rmax) {
		if (pool.empty()) {
			return;
		}
		int const goal = (int)Pick_Random_UInt((unsigned)min_place, (unsigned)max_place);
		std::vector<Cell> offsets;
		for (int dy = -rmax; dy <= rmax; dy++) {
			for (int dx = -rmax; dx <= rmax; dx++) {
				int const dist = std::max(abs(dx), abs(dy));
				if (dist < rmin || dist > rmax) {
					continue;
				}
				offsets.push_back(Cell(canonical_wf.X + dx, canonical_wf.Y + dy));
			}
		}
		int placed_cnt = 0;
		for (int attempt = 0; attempt < 48 && placed_cnt < goal && !pool.empty(); attempt++) {
			int const pidx = (int)Pick_Random_UInt(0U, (unsigned)pool.size() - 1U);
			StructType const st = pool[pidx];
			BuildingTypeClass const * bt = BuildingTypes[st];
			if (sym == RMGSymmetry::Mode::FourWay && copy_mask != NULL && (copy_mask[2] || copy_mask[3]) && !Has_Symmetric_Footprint(bt)) {
				pool.erase(pool.begin() + pidx);
				continue;
			}
			auto site_ok = [&](Cell const & anchor) -> bool {
				Cell const * occ = bt->Occupy_List(true);
				for (; *occ != REFRESH_EOL; occ++) {
					Cell const c = anchor + *occ;
					if (!cell_clear_for_compound(c, true, true)) {
						return(false);
					}
					for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
						if (Is_Cell_In_Any_WF_Exclusion(all_wf_anchors, Adjacent_Cell(c, dir))) {
							// Secondary structures keep a buffer outside every factory's 1-cell ring + exit.
							return(false);
						}
					}
				}
				std::vector<Cell> body;
				for (occ = bt->Occupy_List(true); *occ != REFRESH_EOL; occ++) {
					body.push_back(anchor + *occ);
				}
				return(leaves_a_way(body.data(), (int)body.size()));
			};
			double const hp = 0.60 + 0.35 * Random_Fraction();
			bool placed_here = false;
			if (!offsets.empty()) {
				int const start_off = (int)Pick_Random_UInt(0U, (unsigned)offsets.size() - 1U);
				for (int step = 0; step < (int)offsets.size() && !placed_here; step++) {
					Cell const & cand = offsets[(start_off + step) % (int)offsets.size()];
					if (Place_Building_Orbit(st, neutral, cand, hp, sym, false, site_ok, NULL, copy_mask)) {
						// Mark placed secondary footprint Inviolate cleanly while never clamping into exits.
						Cell out_c[4];
						int const n = Symmetry_Building_Orbit(bt, cand, sym, out_c, copy_mask);
						for (int k = 0; k < n; k++) {
							Cell const * occ = bt->Occupy_List(true);
							for (; *occ != REFRESH_EOL; occ++) {
								MapRegionClass::CellData::Set_Inviolate(out_c[k] + *occ);
							}
						}
						placed_here = true;
						placed_cnt++;
						pool.erase(pool.begin() + pidx);
					}
				}
			}
			if (!placed_here && pool.size() == 1) {
				break;
			}
		}
	};

	try_compound_building_pool(yard_pool, 1, 2, 3, 5);
	try_compound_building_pool(ruin_pool, 1, 3, 4, 7);

	// 2. Broken GAWALL / GASAND perimeter segments outside the 1-cell ring & exit bay.
	OverlayType const ov_brick = OverlayTypeClass::From_Name("GAWALL");
	OverlayType const ov_sand = OverlayTypeClass::From_Name("GASAND");
	auto try_wall_segment = [&](Cell const & start, int dx_step, int dy_step, int len, OverlayType ov) {
		if (ov == OVERLAY_NONE || OverlayTypes[ov] == NULL) {
			return;
		}
		for (int s = 0; s < len; s++) {
			if (s > 0 && s + 1 < len && Pick_Random_UInt(0, 4) == 0) {
				continue;	// intentional breach gap
			}
			Cell const base(start.X + s * dx_step, start.Y + s * dy_step);
			Cell orb[4];
			int const n = orbit_cells_for(base, orb);
			bool all_ok = (n > 0);
			for (int k = 0; k < n; k++) {
				if (!cell_clear_for_compound(orb[k], true, false)) {
					all_ok = false;
					break;
				}
			}
			if (!all_ok || !leaves_a_way(orb, n)) continue;
			for (int k = 0; k < n; k++) {
				CellClass & cell = Map[orb[k]];
				cell.Overlay = ov;
				cell.OverlayData = 0;
				cell.Owner = neutral->HeapID;
				MapRegionClass::CellData::Set_Inviolate(orb[k]);
				placed_walls.push_back(orb[k]);
			}
		}
	};

	try_wall_segment(Cell(canonical_wf.X - 2, canonical_wf.Y - 2), 1, 0, 6, ov_brick);
	try_wall_segment(Cell(canonical_wf.X - 2, canonical_wf.Y - 1), 0, 1, 4, (ov_sand != OVERLAY_NONE && Pick_Random_UInt(0, 1) == 0) ? ov_sand : ov_brick);
	try_wall_segment(Cell(canonical_wf.X + 3, canonical_wf.Y - 1), 0, 1, 4, (ov_sand != OVERLAY_NONE && Pick_Random_UInt(0, 1) == 0) ? ov_sand : ov_brick);
	if (ov_sand != OVERLAY_NONE) {
		try_wall_segment(Cell(canonical_wf.X - 3, canonical_wf.Y + 3), 1, 0, 2, ov_sand);
		try_wall_segment(Cell(canonical_wf.X + 2, canonical_wf.Y + 3), 1, 0, 2, ov_sand);
	}

	// Apply safe weathering damage stage before Wall_Update() auto-links neighboring tiles.
	for (Cell const & wc : placed_walls) {
		CellClass & cell = Map[wc];
		int adj_same = 0;
		for (int d = 0; d < 4; d++) {
			static FacingType const _cardinals[4] = {FACING_N, FACING_E, FACING_S, FACING_W};
			Cell const nb = Adjacent_Cell(wc, _cardinals[d]);
			if (Map.In_Local_Radar(nb) && Map[nb].Overlay == cell.Overlay) {
				adj_same++;
			}
		}
		if (cell.Overlay == OVERLAY_BRICK_WALL) {
			unsigned int const roll = Pick_Random_UInt(0, 3);
			if (roll == 1) {
				cell.OverlayData = OVERLAYDATA_WALL_DAMAGE_STAGE;
			} else if (roll == 2 && adj_same > 0) {
				cell.OverlayData = (unsigned char)(2 * OVERLAYDATA_WALL_DAMAGE_STAGE);
			}
		} else if (cell.Overlay == OVERLAY_SANDBAG_WALL && adj_same > 0 && Pick_Random_UInt(0, 2) == 0) {
			cell.OverlayData = OVERLAYDATA_WALL_DAMAGE_STAGE;
		}
	}
	for (Cell const & wc : placed_walls) {
		Map[wc].Wall_Update();
		Map[wc].Recalc_Attributes();
	}

	// 3. Crates, drums, and pallets outside the 1-cell ring and +Y exit bay.
	static char const * const _prop_names[] = {
		"CRAT01", "CRAT02", "CRAT03", "CRAT04", "CRAT0A", "CRAT0B", "CRAT0C",
		"DRUM01", "DRUM02", "PALET01", "PALET02", "PALET03", "PALET04"
	};
	std::vector<OverlayType> prop_pool = Collect_Compound_Overlays(_prop_names, (int)ARRAY_SIZE(_prop_names));
	if (!prop_pool.empty()) {
		int const prop_goal = (int)Pick_Random_UInt(5U, 9U);
		int prop_placed = 0;
		for (int tries = 0; tries < 80 && prop_placed < prop_goal; tries++) {
			int const dx = (int)Pick_Random_UInt(0U, 9U) - 4;
			int const dy = (int)Pick_Random_UInt(0U, 9U) - 4;
			Cell const base(canonical_wf.X + dx, canonical_wf.Y + dy);
			Cell orb[4];
			int const n = orbit_cells_for(base, orb);
			bool all_ok = (n > 0);
			for (int k = 0; k < n; k++) {
				if (!cell_clear_for_compound(orb[k], true, false)) {
					all_ok = false;
					break;
				}
			}
			if (!all_ok || !leaves_a_way(orb, n)) continue;
			OverlayType const ov = prop_pool[Pick_Random_UInt(0U, (unsigned)prop_pool.size() - 1U)];
			for (int k = 0; k < n; k++) {
				CellClass & cell = Map[orb[k]];
				cell.Overlay = ov;
				cell.OverlayData = 0;
				cell.Recalc_Attributes();
				MapRegionClass::CellData::Set_Inviolate(orb[k]);
			}
			prop_placed++;
		}
	}

	// 4. Vehicle TRACKS trailing outside the cleared (0..1, 2) bay (starting at dy = 3).
	OverlayType const ov_track_ns = OverlayTypeClass::From_Name("TRACKS03");
	OverlayType const ov_track_ew = OverlayTypeClass::From_Name("TRACKS04");
	if (ov_track_ns != OVERLAY_NONE && OverlayTypes[ov_track_ns] != NULL && OverlayTypes[ov_track_ns]->Get_Image_Data() != NULL) {
		int const lane_dx = (int)Pick_Random_UInt(0U, 1U);
		int const len = (int)Pick_Random_UInt(2U, 4U);
		for (int step = 0; step < len; step++) {
			Cell const base(canonical_wf.X + lane_dx, canonical_wf.Y + 3 + step);
			for (int copy = 0; copy < total_copies; copy++) {
				if (copy_mask != NULL && !copy_mask[copy]) {
					continue;
				}
				Cell const tc = Symmetry_Transform(base, sym, copy);
				if (!Map.In_Local_Radar(tc)) continue;
				bool in_ring = false;
				for (Cell const & a : all_wf_anchors) {
					int const adx = tc.X - a.X;
					int const ady = tc.Y - a.Y;
					if (adx >= -1 && adx <= 2 && ady >= -1 && ady <= 2) {
						in_ring = true;
						break;
					}
				}
				if (in_ring) continue;
				CellClass const & cell = Map[tc];
				if (cell.Height != base_height || cell.Overlay != OVERLAY_NONE || cell.Cell_Occupier() != NULL
					|| cell.Land_Type() == LAND_ROCK || cell.Is_Tile_With_Water() || cell.Is_Tile_Cliff()
					|| (!cell.Is_Tile_Clear() && !cell.Is_Tile_Pavement())) {
					continue;
				}
				OverlayType ov = ov_track_ns;
				if (sym == RMGSymmetry::Mode::FourWay && (copy == 2 || copy == 3)
					&& ov_track_ew != OVERLAY_NONE && OverlayTypes[ov_track_ew] != NULL && OverlayTypes[ov_track_ew]->Get_Image_Data() != NULL) {
					ov = ov_track_ew;
				}
				CellClass & dst = Map[tc];
				dst.Overlay = ov;
				dst.OverlayData = 0;
				dst.Recalc_Attributes();
				MapRegionClass::CellData::Set_Inviolate(tc);
			}
		}
	}

	// 5. BURNT and CRATER smudges around the compound perimeter.
	static char const * const _smudge_names[] = {
		"BURNT01", "BURNT02", "BURNT03", "BURNT04", "BURNT05", "BURNT06",
		"BURNT07", "BURNT08", "BURNT09", "BURNT10", "BURNT11", "BURNT12",
		"CRATER01", "CRATER02", "CRATER03", "CRATER04", "CRATER05", "CRATER06",
		"CRATER07", "CRATER08", "CRATER09", "CRATER10", "CRATER11", "CRATER12"
	};
	std::vector<SmudgeType> smudge_pool = Collect_Compound_Smudges(_smudge_names, (int)ARRAY_SIZE(_smudge_names));
	if (!smudge_pool.empty()) {
		int const smudge_goal = (int)Pick_Random_UInt(4U, 8U);
		int smudge_placed = 0;
		for (int tries = 0; tries < 96 && smudge_placed < smudge_goal; tries++) {
			SmudgeType const sm = smudge_pool[Pick_Random_UInt(0U, (unsigned)smudge_pool.size() - 1U)];
			SmudgeTypeClass const * st = SmudgeTypes[sm];
			if (sym == RMGSymmetry::Mode::FourWay && copy_mask != NULL && (copy_mask[2] || copy_mask[3]) && st->Width != st->Height) {
				continue;
			}
			int const dx = (int)Pick_Random_UInt(0U, 12U) - 6;
			int const dy = (int)Pick_Random_UInt(0U, 12U) - 6;
			Cell const base(canonical_wf.X + dx, canonical_wf.Y + dy);
			Cell dest[4];
			int n = 0;
			bool all_ok = true;
			for (int copy = 0; copy < total_copies && all_ok; copy++) {
				if (copy_mask != NULL && !copy_mask[copy]) continue;
				Cell const tc = Symmetry_Transform_Footprint(base, st->Width, st->Height, sym, copy);
				bool seen = false;
				for (int j = 0; j < n; j++) {
					if (dest[j] == tc) { seen = true; break; }
				}
				if (!seen) {
					if (!st->Can_Place_Here(tc, false)) {
						all_ok = false;
						break;
					}
					for (int sh = 0; sh < st->Height && all_ok; sh++) {
						for (int sw = 0; sw < st->Width; sw++) {
							Cell const sc(tc.X + sw, tc.Y + sh);
							if (Map[sc].Height != base_height || Is_Cell_In_Any_WF_Exclusion(all_wf_anchors, sc)) {
								all_ok = false;
								break;
							}
						}
					}
					if (all_ok) {
						dest[n++] = tc;
					}
				}
			}
			if (all_ok && n > 0) {
				for (int k = 0; k < n; k++) {
					st->Place(dest[k]);
				}
				smudge_placed++;
			}
		}
	}
}

}


// How far a start's Tiberium is counted, in tenths of a cell of the way there, and between which distances a field
// that makes up for a lack of it is laid.
enum {
	TIBERIUM_ROUTE = 450,
	TIBERIUM_FIELD_NEAR = 150,
	TIBERIUM_FIELD_FAR = 330,
	TIBERIUM_FIELD_MOST = 700,
	TIBERIUM_FIELD_LEAST = 60
};


// The cells a ground unit reaches from a start within TIBERIUM_ROUTE, and how far each is.
static std::vector<std::pair<Cell, int>> Cells_By_Route(Cell const & start, std::vector<int> & route)
{
	std::vector<std::pair<Cell, int>> reached;
	std::vector<std::vector<Cell>> rings(TIBERIUM_ROUTE + 15);
	route.assign(Map_Cell_Count(), -1);
	std::vector<int> best(Map_Cell_Count(), INT_MAX);
	if (!Map.In_Local_Radar(start)) {
		return(reached);
	}
	rings[0].push_back(start);
	best[Map_Cell_Index(start)] = 0;
	for (int at = 0; at <= TIBERIUM_ROUTE; at++) {
		for (std::size_t i = 0; i < rings[at].size(); i++) {
			Cell const cell = rings[at][i];
			if (route[Map_Cell_Index(cell)] >= 0) {
				continue;
			}
			route[Map_Cell_Index(cell)] = at;
			reached.emplace_back(cell, at);
			for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const next = Adjacent_Cell(cell, dir);
				if (!Map.In_Local_Radar(next) || !Is_Vehicle_Step(Map[cell], Map[next])) {
					continue;
				}
				int const length = at + ((dir & 1) != 0 ? 14 : 10);
				if (length < best[Map_Cell_Index(next)]) {
					best[Map_Cell_Index(next)] = length;
					rings[length].push_back(next);
				}
			}
		}
	}
	return(reached);
}


/// <summary>
/// Lays further tiberium fields for the starts that can drive to the least of it.
/// Create_Tiberium spreads its fields by straight distance, which cliffs and water make a poor
/// measure. Here every start's tiberium is counted by the way there, and the poorest start is
/// given a field until each has a fair share (RMGStarts::Fair_Tiberium).
/// </summary>
void MapGeneratorClass::Raise_Poor_Starts(void)
{
	int const count = std::min(SeedData.Start_Count(), (int)MAX_START_POSITIONS);
	if (count < 2) {
		return;
	}
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	std::vector<std::vector<int>> routes(count);
	std::vector<std::vector<std::pair<Cell, int>>> reached(count);
	for (int i = 0; i < count; i++) {
		reached[i] = Cells_By_Route(Scen->Get_Waypoint_Cell(i), routes[i]);
	}

	std::vector<char> done(count, 0);
	for (int round = 0; round < 4 * count; round++) {
		int amounts[MAX_START_POSITIONS] = {};
		for (int i = 0; i < count; i++) {
			for (auto const & [cell, length] : reached[i]) {
				if (Map[cell].Tiberium_Type_Here() != TIBERIUM_NONE) {
					amounts[i] += Map[cell].OverlayData + 1;
				}
			}
		}
		int const fair = RMGStarts::Fair_Tiberium(amounts, count);
		int poorest = -1;
		for (int i = 0; i < count; i++) {
			if (!done[i] && fair - amounts[i] >= TIBERIUM_FIELD_LEAST && (poorest < 0 || amounts[i] < amounts[poorest])) {
				poorest = i;
			}
		}
		if (poorest < 0) {
			break;
		}

		// Open ground some way off that no rival is nearer to; first away from other fields, then anywhere, and
		// last at the base itself.
		Cell place = Scen->Get_Waypoint_Cell(poorest);
		for (int pass = 0; pass < 2; pass++) {
			std::vector<Cell> choices;
			for (auto const & [cell, length] : reached[poorest]) {
				if (length < TIBERIUM_FIELD_NEAR || length > TIBERIUM_FIELD_FAR || !Map[cell].Is_Tile_Clear()
					|| Map[cell].Overlay != OVERLAY_NONE || !MapRegionClass::CellData::Is_Not_Inviolate(cell)) {
					continue;
				}
				bool good = true;
				for (int i = 0; i < count && good; i++) {
					int const other = routes[i][Map_Cell_Index(cell)];
					good = i == poorest || other < 0 || other * 4 > length * 5;
				}
				for (Cell const & offset : Near_Offsets()) {
					if (pass != 0 || !good) {
						break;
					}
					Cell const c = cell + offset;
					good = !Map.In_Local_Radar(c) || Map[c].Tiberium_Type_Here() == TIBERIUM_NONE;
				}
				if (good) {
					choices.push_back(cell);
				}
			}
			if (!choices.empty()) {
				place = choices[Pick_Random_UInt(0, (unsigned)choices.size() - 1)];
				break;
			}
		}

		int const amount = std::min(fair - amounts[poorest], (int)TIBERIUM_FIELD_MOST);
		int const patch_id = 1000 + round;
		bool const is_blue_zone = Theater_Traits(Biome_Theater(SeedData.Biome)).IsBlueZone;
		Create_Tiberium_Patch(place, amount, patch_id, true, is_blue_zone, false);
		if (sym != RMGSymmetry::Mode::None) {
			Mirror_Tiberium_Patch(patch_id, sym);
		}
		DebugString("RMG: Start %d reaches %d tiberium of %d wanted; %d more laid at %d,%d\n",
			poorest + 1, amounts[poorest], fair, amount, place.X, place.Y);

		int now = 0;
		for (auto const & [cell, length] : reached[poorest]) {
			if (Map[cell].Tiberium_Type_Here() != TIBERIUM_NONE) {
				now += Map[cell].OverlayData + 1;
			}
		}
		// A start whose field found no ground is not tried again.
		done[poorest] = now < amounts[poorest] + amount / 4;
	}
}


/// <summary>
/// Places neutral capturable tech structures, at most SeedData.TechStructures of them, grown with
/// the area of a large map.
/// Each role (hospital, armory, mech bay, or a tech type of its own) is offered once before any
/// gets a second copy; sites must be fair to every start by land path distance, clear of the
/// bases, and suit the role's setting. Fewer are placed when no site passes. Uses only the
/// generator's random stream, in a fixed order.
/// </summary>
void MapGeneratorClass::Generate_Tech_Structures(void)
{
	HouseClass * neutral = House_From_HousesType(HouseTypeClass::From_Name("Neutral"));
	if (neutral == NULL) {
		return;
	}

	int const cell_count = Map_Cell_Count();
	auto index_of = [&](Cell const & cell) -> int {
		if (!Map.In_Local_Radar(cell)) return(-1);
		int const index = Map_Cell_Index(cell);
		return((index >= 0 && index < cell_count) ? index : -1);
	};

	std::vector<unsigned char> tiberium(cell_count, 0);
	bool any_tiberium = false;
	bool any_blue_tiberium = false;
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		int const index = index_of(cptr->CellID);
		if (index >= 0) {
			TiberiumType const tib = cptr->Tiberium_Type_Here();
			if (tib != TIBERIUM_NONE) {
				tiberium[index] = (tib == TIBERIUM_VINIFERA) ? 2 : 1;
				any_tiberium = true;
				if (tib == TIBERIUM_VINIFERA) {
					any_blue_tiberium = true;
				}
			}
		}
	}

	// A type with no art in this theater (for example CAARMR is temperate only)
	// would stand invisible, so it is left out; every peer has the same game archives.
	std::vector<TechRole> roles;
	int reserved_role = -1;
	bool any_water_role = false;
	bool has_machine_shop = false;
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		BuildingTypeClass const * type = BuildingTypes[index];
		if (!Is_Tech_Structure_Type(type) || type->Get_Image_Data() == NULL) {
			continue;
		}
		if ((type->Tech_Name_Flags() & BuildingTypeClass::TECHNAME_MACHINE_SHOP) != 0) {
			has_machine_shop = true;
			break;
		}
	}
	for (int index = 0; index < BuildingTypes.Count(); index++) {
		BuildingTypeClass const * type = BuildingTypes[index];
		if (!Is_Tech_Structure_Type(type) || type->Get_Image_Data() == NULL || stricmp(type->IniName, "CAOLDWF") == 0) {
			continue;
		}
		unsigned char const flags = type->Tech_Name_Flags();
		bool const is_mech_bay = (flags & BuildingTypeClass::TECHNAME_MECH_BAY) != 0;
		bool const is_machine_shop = (flags & BuildingTypeClass::TECHNAME_MACHINE_SHOP) != 0;
		if (RMGTech::Is_Superseded_Mech_Bay(is_mech_bay, is_machine_shop, has_machine_shop)) {
			continue;
		}
		RMGTech::TypeKind kind;
		kind.Hospital = type->IsHospital;
		kind.Armory = (type->IsArmory || type->GrantsVeterancy > 0) && type->ToBuild != RTTI_UNITTYPE;
		kind.MechBay = is_mech_bay;
		kind.OilDerrick = (flags & BuildingTypeClass::TECHNAME_OIL_DERRICK) != 0;
		kind.Income = type->ProduceCashAmount > 0;
		kind.BlueSilo = type->Capacity > 0 && type->InitialTiberium == TIBERIUM_VINIFERA;
		kind.Silo = type->Capacity > 0;
		kind.Water = type->Speed == SPEED_FLOAT;
		kind.CivilianArray = (flags & BuildingTypeClass::TECHNAME_CIVILIAN_ARRAY) != 0;
		kind.UnitFactory = type->ToBuild == RTTI_UNITTYPE;
		RMGTech::Role const role_of = RMGTech::Role_Of(kind, index);
		int const key = role_of.Key;
		RMGTech::Setting where = role_of.Where;
		if (where == RMGTech::Setting::Tiberium && !any_tiberium) {
			where = RMGTech::Setting::Standalone;
		}
		if (where == RMGTech::Setting::Water) {
			any_water_role = true;
		}

		bool merged = false;
		for (TechRole & role : roles) {
			if (role.Key == key) {
				role.Types.push_back((StructType)index);
				if (kind.UnitFactory) {
					role.UnitFactory = true;
				}
				merged = true;
				break;
			}
		}
		if (!merged) {
			if (kind.UnitFactory && reserved_role < 0) {
				reserved_role = (int)roles.size();
			}
			roles.push_back(TechRole{key, where, kind.UnitFactory, std::vector<StructType>(1, (StructType)index)});
		}
	}
	if (roles.empty()) {
		return;
	}

	std::vector<Cell> starts;
	for (int p = 0; p < SeedData.Start_Count() && p < MAX_PLAYERS; p++) {
		Cell wp = Scen->Get_Waypoint_Cell((WAYPOINT)p);
		if (wp != Cell(0, 0) && Map.In_Local_Radar(wp)) {
			starts.push_back(wp);
		}
	}
	if (starts.empty()) {
		return;
	}
	int const start_count = (int)starts.size();

	// Land path distance from each start, in cell steps, -1 where it cannot be reached.
	std::vector<std::vector<int>> dist(start_count, std::vector<int>(cell_count, -1));
	std::vector<Cell> queue;
	for (int s = 0; s < start_count; s++) {
		int const first = index_of(starts[s]);
		if (first < 0) continue;
		queue.clear();
		queue.push_back(starts[s]);
		dist[s][first] = 0;
		for (size_t head = 0; head < queue.size(); head++) {
			Cell const at = queue[head];
			CellClass const & from = Map[at];
			int const step = dist[s][index_of(at)] + 1;
			for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const next = Adjacent_Cell(at, dir);
				int const next_index = index_of(next);
				if (next_index < 0 || dist[s][next_index] >= 0) continue;
				if (!(SeedData.Is_Mended() ? Is_Vehicle_Step(from, Map[next]) : Is_Land_Step(from, Map[next]))) continue;
				dist[s][next_index] = step;
				queue.push_back(next);
			}
		}
	}

	// Civilian buildings within STANDALONE_CLEAR, SETTLEMENT_RADIUS and SETTLEMENT_SPAN of each cell.
	std::vector<unsigned char> civ_close(cell_count, 0);
	std::vector<unsigned char> civ_near(cell_count, 0);
	std::vector<unsigned char> civ_span(cell_count, 0);
	for (int b = 0; b < Buildings.Count(); b++) {
		BuildingClass const * building = Buildings[b];
		if (building == NULL || building->IsInLimbo || building->House != neutral || Is_Tech_Structure_Type(building->Class)) {
			continue;
		}
		Cell const at = building->Center_Coord().As_Cell();
		int const reach = RMGTech::SETTLEMENT_SPAN;
		for (int dy = -reach; dy <= reach; dy++) {
			for (int dx = -reach; dx <= reach; dx++) {
				int const d2 = dx * dx + dy * dy;
				if (d2 > reach * reach) continue;
				int const index = index_of(Cell(at.X + dx, at.Y + dy));
				if (index < 0) continue;
				if (civ_span[index] < 255) civ_span[index]++;
				if (d2 <= RMGTech::SETTLEMENT_RADIUS * RMGTech::SETTLEMENT_RADIUS && civ_near[index] < 255) civ_near[index]++;
				if (d2 <= RMGTech::STANDALONE_CLEAR * RMGTech::STANDALONE_CLEAR && civ_close[index] < 255) civ_close[index]++;
			}
		}
	}

	struct Site
	{
		Cell Anchor;
		int Index;
	};
	bool const is_tokyo = (SeedData.Biome == BIOME_TOKYO);
	int const stride = (int)MapCellStride;
	std::vector<uint8_t> water_grid;
	std::vector<int> water_basin_id;
	std::vector<int> water_basin_cells;
	std::vector<std::vector<int>> basin_shore_dist;
	std::vector<std::vector<Cell>> basin_shore_cell;
	int basin_count = 0;

	if (is_tokyo && any_water_role && stride > 0) {
		size_t const grid_n = size_t(stride) * size_t(stride);
		water_grid.assign(grid_n, 0);
		Map.Reset_Iterator();
		for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
			Cell const wc = cptr->CellID;
			if (!Map.In_Local_Radar(wc) || wc.X < 0 || wc.Y < 0 || wc.X >= stride || wc.Y >= stride) continue;
			if (cptr->Land_Type() == LAND_WATER && !cptr->Is_Bridge_Here() && !cptr->WasUnderBridge) {
				water_grid[size_t(wc.Y) * size_t(stride) + size_t(wc.X)] = 1;
			}
		}
		RMGTech::Compute_Water_Basin_Sizes(stride, stride, water_grid, water_basin_id, water_basin_cells);
		for (int bid : water_basin_id) {
			if (bid + 1 > basin_count) basin_count = bid + 1;
		}
		if (basin_count > 0) {
			basin_shore_dist.assign(size_t(basin_count), std::vector<int>(start_count, -1));
			basin_shore_cell.assign(size_t(basin_count), std::vector<Cell>(start_count, CELL_NONE));
			Map.Reset_Iterator();
			for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
				Cell const wc = cptr->CellID;
				if (wc.X < 0 || wc.Y < 0 || wc.X >= stride || wc.Y >= stride) continue;
				size_t const gk = size_t(wc.Y) * size_t(stride) + size_t(wc.X);
				int const bid = water_basin_id[gk];
				if (bid < 0 || water_basin_cells[gk] < RMGTech::OPEN_BAY_WATER_MIN_CELLS) continue;
				int const base_h = cptr->Height;
				for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
					Cell const adj = Adjacent_Cell(wc, dir);
					int const adj_idx = index_of(adj);
					if (adj_idx < 0) continue;
					CellClass const & ac = Map[adj];
					bool const shallow_shore = RMGTech::Is_Coastal_Shallow_Shore(ac.Land_Type() == LAND_BEACH, ac.Is_Tile_Shore(), ac.Land_Type() == LAND_WATER);
					if ((!shallow_shore && ac.Land_Type() == LAND_WATER) || ac.Land_Type() == LAND_ROCK || ac.Cell_Occupier() != NULL) continue;
					if (!RMGTech::Can_Step_Shore_Height(ac.Height, ac.Ramp, base_h, cptr->Ramp)) continue;
					if (!shallow_shore) {
						for (int s = 0; s < start_count; s++) {
							int const dv = dist[s][adj_idx];
							if (dv >= RMGTech::START_CLEAR_PATH && (basin_shore_dist[size_t(bid)][s] < 0 || dv + 1 < basin_shore_dist[size_t(bid)][s])) {
								basin_shore_dist[size_t(bid)][s] = dv + 1;
								basin_shore_cell[size_t(bid)][s] = adj;
							}
						}
					} else {
						for (FacingType bdir = FACING_FIRST; bdir < FACING_COUNT; bdir++) {
							Cell const lc_cell = Adjacent_Cell(adj, bdir);
							int const land_idx = index_of(lc_cell);
							if (land_idx < 0) continue;
							CellClass const & lc = Map[lc_cell];
							if (lc.Cell_Occupier() != NULL || !RMGTech::Can_Step_Shore_Height(lc.Height, lc.Ramp, ac.Height, ac.Ramp)) continue;
							for (int s = 0; s < start_count; s++) {
								int const dv = dist[s][land_idx];
								if (dv >= RMGTech::START_CLEAR_PATH && (basin_shore_dist[size_t(bid)][s] < 0 || dv + 2 < basin_shore_dist[size_t(bid)][s])) {
									basin_shore_dist[size_t(bid)][s] = dv + 2;
									basin_shore_cell[size_t(bid)][s] = adj;
								}
							}
						}
					}
				}
			}
		}
	}

	auto is_open_bay_rig_site = [&](Cell const & anchor, int base_h, int out_dist[MAX_PLAYERS]) -> bool {
		if (!is_tokyo || stride <= 0 || anchor.X < 0 || anchor.Y < 0 || anchor.X + 3 > stride || anchor.Y + 3 > stride) {
			return(false);
		}
		if (!RMGTech::Is_Substantial_Water_Site(stride, stride, water_grid, water_basin_cells, anchor.X, anchor.Y, 3, 3)) {
			return(false);
		}
		size_t const gk = size_t(anchor.Y + 1) * size_t(stride) + size_t(anchor.X + 1);
		int const bid = water_basin_id[gk];
		if (bid < 0 || bid >= basin_count || water_basin_cells[gk] < RMGTech::OPEN_BAY_WATER_MIN_CELLS) {
			return(false);
		}
		// Require a clean 1-cell open-water navigation moat around the 3x3 offshore rig.
		for (int dy = -1; dy <= 3; ++dy) {
			for (int dx = -1; dx <= 3; ++dx) {
				Cell const mc(anchor.X + dx, anchor.Y + dy);
				if (!Map.In_Local_Radar(mc)) return(false);
				CellClass const & mcell = Map[mc];
				if (mcell.Land_Type() != LAND_WATER || mcell.Is_Tile_Shore() || mcell.Height != base_h
					|| mcell.Ramp != RAMP_NONE || mcell.Is_Bridge_Here() || mcell.WasUnderBridge
					|| mcell.Overlay != OVERLAY_NONE || mcell.Cell_Occupier() != NULL) {
					return(false);
				}
			}
		}
		Cell const center(anchor.X + 1, anchor.Y + 1);
		for (int s = 0; s < start_count; ++s) {
			int const sd = basin_shore_dist[size_t(bid)][s];
			Cell const sc = basin_shore_cell[size_t(bid)][s];
			if (sd < RMGTech::START_CLEAR_PATH || sc == CELL_NONE) return(false);
			int const offshore = std::max(abs(center.X - sc.X), abs(center.Y - sc.Y));
			if (offshore > 14) return(false);
			if (out_dist != NULL) {
				out_dist[s] = sd + offshore;
			}
		}
		return(true);
	};

	std::vector<Site> sites;
	std::vector<Site> water_sites;
	std::vector<std::vector<int>> water_dist;
	if (any_water_role) {
		water_dist.assign(start_count, std::vector<int>(cell_count, -1));
	}
	Map.Reset_Iterator();
	for (CellClass * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		int const index = index_of(cell);
		if (index < 0) continue;
		bool ok = true;
		for (int s = 0; s < start_count && ok; s++) {
			ok = dist[s][index] >= RMGTech::START_CLEAR_PATH
				&& Cell_Distance_Squared(cell, starts[s]) >= RMGTech::START_CLEAR_CELLS * RMGTech::START_CLEAR_CELLS;
		}
		if (ok) {
			if (!is_tokyo || (!RMG_Is_Tokyo_Park_Cell(cell.X, cell.Y)
				&& !RMG_Is_Tokyo_Reserved_Cell(cell.X, cell.Y)
				&& !RMG_Is_By_Planned_Rail(cell))) {
				sites.push_back(Site{cell, index});
			}
			continue;
		}
		if (any_water_role && cptr->Land_Type() == LAND_WATER && !cptr->Is_Tile_Shore() && !cptr->Is_Bridge_Here() && !cptr->WasUnderBridge) {
			bool clear_starts = true;
			for (int s = 0; s < start_count && clear_starts; s++) {
				clear_starts = Cell_Distance_Squared(cell, starts[s]) >= RMGTech::START_CLEAR_CELLS * RMGTech::START_CLEAR_CELLS;
			}
			if (!clear_starts) continue;
			if (is_tokyo && !RMGTech::Is_Substantial_Water_Site(stride, stride, water_grid, water_basin_cells, cell.X, cell.Y, 3, 3)) {
				continue;
			}
			// Score a coastal water anchor by the nearest reachable shore/beach approach touching a 3x3 water footprint.
			int best_shore[MAX_PLAYERS];
			for (int s = 0; s < start_count; s++) best_shore[s] = -1;
			bool found_shore = false;
			int const base_h = cptr->Height;
			for (int dy = -1; dy <= 3; dy++) {
				for (int dx = -1; dx <= 3; dx++) {
					if (dx >= 0 && dx <= 2 && dy >= 0 && dy <= 2) continue;
					Cell const adj(cell.X + dx, cell.Y + dy);
					int const adj_idx = index_of(adj);
					if (adj_idx < 0) continue;
					CellClass const & ac = Map[adj];
					bool const shallow_shore = RMGTech::Is_Coastal_Shallow_Shore(ac.Land_Type() == LAND_BEACH, ac.Is_Tile_Shore(), ac.Land_Type() == LAND_WATER);
					if ((!shallow_shore && ac.Land_Type() == LAND_WATER) || ac.Land_Type() == LAND_ROCK || ac.Cell_Occupier() != NULL) continue;
					if (!RMGTech::Can_Step_Shore_Height(ac.Height, ac.Ramp, base_h, cptr->Ramp)) continue;
					bool reach_direct = !shallow_shore;
					for (int s = 0; s < start_count && reach_direct; s++) {
						reach_direct = dist[s][adj_idx] >= RMGTech::START_CLEAR_PATH;
					}
					if (reach_direct) {
						found_shore = true;
						for (int s = 0; s < start_count; s++) {
							int const dval = dist[s][adj_idx] + 1;
							if (best_shore[s] < 0 || dval < best_shore[s]) {
								best_shore[s] = dval;
							}
						}
					} else if (shallow_shore) {
						// A flat beach or shallow shore tile borders every coastal water body in TS;
						// engineers wade across this 1-cell shallow edge from an adjacent reachable land cell.
						for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
							Cell const land_c = Adjacent_Cell(adj, dir);
							int const land_idx = index_of(land_c);
							if (land_idx < 0) continue;
							CellClass const & lc = Map[land_c];
							if (lc.Cell_Occupier() != NULL || !RMGTech::Can_Step_Shore_Height(lc.Height, lc.Ramp, ac.Height, ac.Ramp)) continue;
							bool reach_inland = true;
							for (int s = 0; s < start_count && reach_inland; s++) {
								reach_inland = dist[s][land_idx] >= RMGTech::START_CLEAR_PATH;
							}
							if (!reach_inland) continue;
							found_shore = true;
							for (int s = 0; s < start_count; s++) {
								int const dval = dist[s][land_idx] + 2;
								if (best_shore[s] < 0 || dval < best_shore[s]) {
									best_shore[s] = dval;
								}
							}
						}
					}
				}
			}
			if (!found_shore && is_open_bay_rig_site(cell, base_h, best_shore)) {
				found_shore = true;
			}
			if (found_shore) {
				for (int s = 0; s < start_count; s++) {
					water_dist[s][index] = best_shore[s];
				}
				water_sites.push_back(Site{cell, index});
			}
		}
	}

	if (any_water_role) {
		DebugString("RMG: tech water_sites=%d\n", (int)water_sites.size());
	}
	int role_spacing = RMGTech::ROLE_SPACING_DEFAULT;
	if (RuleINI != NULL) {
		role_spacing = RuleINI->Get_Int("General", "TechStructureSpacing", role_spacing);
	}
	role_spacing = std::clamp(role_spacing, RMGTech::SETTLEMENT_SPAN, RMGTech::ROLE_SPACING_MAX);

	std::vector<PlacedTech> placed;

	auto is_flat_tech_ground = [&](CellClass const & cell, bool allow_road_access) -> bool {
		if (!is_tokyo && SeedData.Biome != BIOME_PACIFICNW) return cell.Is_Tile_Clear();
		Cell const c = cell.CellID;
		if (cell.Ramp != RAMP_NONE || cell.Is_Tile_Cliff() || cell.Is_Bridge_Here() || cell.WasUnderBridge
			|| RMG_Is_Tokyo_Park_Cell(c.X, c.Y) || RMG_Is_Urban_Setback(c.X, c.Y)
			|| RMG_Is_Tokyo_Reserved_Cell(c.X, c.Y) || RMG_Is_By_Planned_Rail(c)) return false;
		if (cell.Is_Tile_Clear() || cell.Is_Tile_Pavement() || cell.Is_Tile_Misc_Pavement()
			|| RMGPlace::Is_In_Tiles(cell, IsometricTileTypeClass::ClearToPaveLat, RMGPlace::LAT_TILES)) return true;
		// The buildable decon apron shoulders of a containment pad (TKQPD22..24) carry silos and containment works.
		if (IsometricTileTypeClass::Further_Set(cell.ITType) == HalfCliff::FURTHER_QUARANTINE_PAD) {
			int const piece = int(cell.ITType) - HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_QUARANTINE_PAD].FirstTile;
			if (piece >= int(Quarantine::PAD_SHOULDER_0) && piece < int(Quarantine::PAD_SHOULDER_0) + int(Quarantine::PAD_SHOULDER_CNT)) {
				return(true);
			}
		}
		return(allow_road_access && Is_Road_Cell(cell));
	};

	auto tech_slot = [&](Cell const & c) {
		MapRegionClass::CellData const & data = MapRegionClass::Get_Cell_Data(c);
		if (!data.Inviolate || RMG_Is_Tokyo_Plaza_Cell(c.X, c.Y)) return true;
		// Guard_Town reserves the two-cell verge until after the tech pass.
		return SeedData.Biome == BIOME_PACIFICNW && data.HillFlat && data.TilePlaced && data.Forested
			&& !RMG_Is_On_Farm(c) && !RMG_Is_On_Airport(c);
	};

	auto footprint_clear = [&](BuildingTypeClass const * btype, Cell const & anchor) -> bool {
		int const base_height = Map[anchor].Height;
		if (btype->Speed == SPEED_FLOAT) {
			if (is_tokyo && !RMGTech::Is_Substantial_Water_Site(stride, stride, water_grid, water_basin_cells, anchor.X, anchor.Y, btype->Width(), btype->Height())) {
				return(false);
			}
			Cell const * occ = btype->Occupy_List(true);
			for (; *occ != REFRESH_EOL; occ++) {
				Cell const c = anchor + *occ;
				if (!Map.In_Local_Radar(c)) return(false);
				CellClass const & cell = Map[c];
				if (!MapRegionClass::CellData::Is_Not_Inviolate(c)
					|| cell.Land_Type() != LAND_WATER
					|| cell.Is_Tile_Shore()
					|| cell.Height != base_height
					|| cell.Ramp != RAMP_NONE
					|| cell.Is_Bridge_Here() || cell.WasUnderBridge
					|| cell.Overlay != OVERLAY_NONE
					|| cell.Cell_Occupier() != NULL
					|| cell.Is_Set_Closed_To_Building()) {
					return(false);
				}
			}
			int shore_access = 0;
			for (occ = btype->Occupy_List(true); *occ != REFRESH_EOL; occ++) {
				Cell const c = anchor + *occ;
				for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
					Cell const adj = Adjacent_Cell(c, dir);
					int const adj_idx = index_of(adj);
					if (adj_idx < 0) continue;
					CellClass const & cell = Map[adj];
					bool const shallow_shore = RMGTech::Is_Coastal_Shallow_Shore(cell.Land_Type() == LAND_BEACH, cell.Is_Tile_Shore(), cell.Land_Type() == LAND_WATER);
					if ((!shallow_shore && cell.Land_Type() == LAND_WATER) || cell.Land_Type() == LAND_ROCK || cell.Cell_Occupier() != NULL) continue;
					if (!RMGTech::Can_Step_Shore_Height(cell.Height, cell.Ramp, base_height, Map[c].Ramp)) continue;
					bool reach_all = !shallow_shore;
					for (int s = 0; s < start_count && reach_all; s++) {
						reach_all = dist[s][adj_idx] >= RMGTech::START_CLEAR_PATH;
					}
					if (reach_all) {
						shore_access++;
					} else if (shallow_shore) {
						for (FacingType bdir = FACING_FIRST; bdir < FACING_COUNT; bdir++) {
							Cell const land_c = Adjacent_Cell(adj, bdir);
							int const land_idx = index_of(land_c);
							if (land_idx < 0) continue;
							CellClass const & lc = Map[land_c];
							if (lc.Cell_Occupier() != NULL || !RMGTech::Can_Step_Shore_Height(lc.Height, lc.Ramp, cell.Height, cell.Ramp)) continue;
							bool reach_inland = true;
							for (int s = 0; s < start_count && reach_inland; s++) {
								reach_inland = dist[s][land_idx] >= RMGTech::START_CLEAR_PATH;
							}
							if (reach_inland) {
								shore_access++;
								break;
							}
						}
					}
				}
			}
			return(shore_access >= 1 || is_open_bay_rig_site(anchor, base_height, NULL));
		}
		Cell const * occ = btype->Occupy_List(true);
		for (; *occ != REFRESH_EOL; occ++) {
			Cell const c = anchor + *occ;
			if (!Map.In_Local_Radar(c)) return(false);
			CellClass const & cell = Map[c];
			if (!tech_slot(c) || !is_flat_tech_ground(cell, false) || cell.Overlay != OVERLAY_NONE
				|| cell.Cell_Occupier() != NULL || cell.Height != base_height || cell.Land_Type() == LAND_ROCK) {
				return(false);
			}
		}

		if (btype->ToBuild == RTTI_UNITTYPE) {
			// Reserve flat clear ground for the 1-cell ring around the unit factory and its +Y rollout bay.
			int const w = btype->Width();
			int const h = btype->Height();
			for (int dy = -1; dy <= h + 1; dy++) {
				for (int dx = -1; dx <= w; dx++) {
					if (dy == h + 1 && (dx < 0 || dx >= w)) continue;
					Cell const c(anchor.X + dx, anchor.Y + dy);
					if (!Map.In_Local_Radar(c)) return(false);
					CellClass const & cell = Map[c];
					if (!tech_slot(c) || !is_flat_tech_ground(cell, true) || cell.Overlay != OVERLAY_NONE
						|| cell.Cell_Occupier() != NULL || cell.Height != base_height || cell.Land_Type() == LAND_ROCK) {
						return(false);
					}
				}
			}
		}

		int access = 0;
		for (occ = btype->Occupy_List(true); *occ != REFRESH_EOL; occ++) {
			Cell const c = anchor + *occ;
			for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const adj = Adjacent_Cell(c, dir);
				if (!Map.In_Local_Radar(adj)) continue;
				CellClass const & cell = Map[adj];
				if (cell.Cell_Occupier() == NULL && is_flat_tech_ground(cell, true) && cell.Height == base_height && cell.Land_Type() != LAND_ROCK) {
					access++;
				}
			}
		}
		return(access >= RMGTech::MIN_ACCESS);
	};

	auto center_of = [](BuildingTypeClass const * btype, Cell const & anchor) {
		return(Cell(anchor.X + btype->Width() / 2, anchor.Y + btype->Height() / 2));
	};

	// Everything but fairness: spacing, footprint, setting and the settlement's share.
	bool require_blue_tiberium = false;
	auto site_ok = [&](int role, BuildingTypeClass const * btype, Cell const & anchor) -> bool {
		Cell const center = center_of(btype, anchor);
		int const eff_role_spacing = RMGTech::Effective_Role_Spacing(role_spacing, roles[role].Key, is_tokyo);
		for (PlacedTech const & other : placed) {
			int const d2 = Cell_Distance_Squared(center, other.Center);
			if (d2 < RMGTech::TECH_SPACING * RMGTech::TECH_SPACING) return(false);
			if (other.Role == role && d2 < eff_role_spacing * eff_role_spacing) return(false);
		}

		int const center_index = index_of(center);
		if (center_index < 0 || !footprint_clear(btype, anchor)) return(false);

		bool roadside = false;
		if (roles[role].Where == RMGTech::Setting::Industrial) {
			int const reach = RMGTech::ROADSIDE_REACH + std::max(btype->Width(), btype->Height()) / 2;
			for (int dy = -reach; dy <= reach && !roadside; dy++) {
				for (int dx = -reach; dx <= reach && !roadside; dx++) {
					Cell const c(center.X + dx, center.Y + dy);
					roadside = Map.In_Local_Radar(c) && Is_Road_Cell(Map[c]);
				}
			}
		}
		bool tiberium_near = false;
		bool urban_containment_pad = false;
		if (roles[role].Where == RMGTech::Setting::Tiberium) {
			int const reach = RMGTech::TIBERIUM_REACH + std::max(btype->Width(), btype->Height()) / 2;
			for (int dy = -reach; dy <= reach && !tiberium_near; dy++) {
				for (int dx = -reach; dx <= reach && !tiberium_near; dx++) {
					int const c = index_of(Cell(center.X + dx, center.Y + dy));
					tiberium_near = c >= 0 && (require_blue_tiberium ? tiberium[c] == 2 : tiberium[c] != 0);
				}
			}
			if (is_tokyo) {
				for (int dy = -1; dy <= btype->Height() && !urban_containment_pad; ++dy) {
					for (int dx = -1; dx <= btype->Width(); ++dx) {
						if (RMG_Is_Tokyo_Silo_Pad_Cell(anchor.X + dx, anchor.Y + dy)) {
							urban_containment_pad = true;
							break;
						}
					}
				}
			}
		}
		bool const is_water = (btype->Speed == SPEED_FLOAT);
		bool const plaza = is_tokyo && RMG_Is_Tokyo_Plaza_Cell(center.X, center.Y)
			&& (roles[role].Where == RMGTech::Setting::Civic || roles[role].Where == RMGTech::Setting::Industrial);
		if (!plaza && !RMGTech::Fits_Setting(roles[role].Where, civ_near[center_index], civ_close[center_index], roadside, tiberium_near, is_water, urban_containment_pad)) return(false);

		if (!is_water && civ_near[center_index] >= RMGTech::SETTLEMENT_MIN_BUILDINGS) {
			int sharing = 0;
			for (PlacedTech const & other : placed) {
				if (Cell_Distance_Squared(center, other.Center) <= RMGTech::SETTLEMENT_SPAN * RMGTech::SETTLEMENT_SPAN) {
					sharing++;
				}
			}
			if (sharing >= RMGTech::Effective_Settlement_Cap(civ_span[center_index], is_tokyo)) return(false);
		}

		if (!is_water && SeedData.Is_Mended()) {
			std::vector<Cell> body;
			for (Cell const * occ = btype->Occupy_List(true); *occ != REFRESH_EOL; occ++) {
				body.push_back(anchor + *occ);
			}
			return(Is_Way_Round_Left(body));
		}
		return(true);
	};

	auto place = [&](int role, BuildingTypeClass * btype, Cell const & anchor) -> BuildingClass * {
		BuildingClass * bld = new BuildingClass(btype, neutral);
		int const initial_bails = RMGTech::Initial_Tech_Silo_Bails(btype->IsTechBuilding, true, btype->Capacity);
		if (initial_bails > 0) {
			int const tib_type = RMGTech::Initial_Tech_Silo_Tiberium(btype->InitialTiberium, Tiberiums.Count());
			bld->Storage.Increase_Amount(initial_bails, tib_type);
		}
		if (!bld->Unlimbo(Coord(anchor, 0))) {
			delete bld;
			return(NULL);
		}
		bld->Strength = btype->MaxStrength;
		bld->Mark(MARK_CHANGE);

		Cell const * occ = btype->Occupy_List(true);
		for (; *occ != REFRESH_EOL; occ++) {
			MapRegionClass::CellData::Set_Inviolate(anchor + *occ);
		}
		for (occ = btype->Occupy_List(true); *occ != REFRESH_EOL; occ++) {
			Cell const c = anchor + *occ;
			for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
				Cell const adj = Adjacent_Cell(c, dir);
				if (Map.In_Local_Radar(adj)) {
					CellClass * adj_ptr = &Map[adj];
					if (adj_ptr->Cell_Occupier() == NULL && adj_ptr->Is_Tile_Clear()) {
						if (!Overlay_Is_Any_Low_Bridge(adj_ptr->Overlay)) {
							adj_ptr->Overlay = OVERLAY_NONE;
							adj_ptr->OverlayData = 0;
						}
						MapRegionClass::CellData::Set_Inviolate(adj);
					}
				}
			}
		}
		placed.push_back(PlacedTech{anchor, center_of(btype, anchor), role});
		return(bld);
	};

	auto place_contested = [&](int role, BuildingTypeClass * btype) -> bool {
		auto const & cand_sites = (roles[role].Where == RMGTech::Setting::Water) ? water_sites : sites;
		auto const & cand_dist = (roles[role].Where == RMGTech::Setting::Water) ? water_dist : dist;
		int best = -1;
		int best_score = 0;
		int d[MAX_PLAYERS];
		for (int i = 0; i < (int)cand_sites.size(); i++) {
			for (int s = 0; s < start_count; s++) {
				d[s] = cand_dist[s][cand_sites[i].Index];
			}
			int score = 0;
			if (!RMGTech::Contested_Score(d, start_count, score)) continue;
			if (best >= 0 && score >= best_score) continue;
			if (!site_ok(role, btype, cand_sites[i].Anchor)) continue;
			best = i;
			best_score = score;
		}
		return(best >= 0 && place(role, btype, cand_sites[best].Anchor) != NULL);
	};

	// With three or more starts few cells are even to all of them, so a site may instead be
	// shared by its two nearest starts; the starts served least so far come first.
	std::vector<int> served(start_count, 0);
	auto place_shared = [&](int role, BuildingTypeClass * btype) -> bool {
		auto const & cand_sites = (roles[role].Where == RMGTech::Setting::Water) ? water_sites : sites;
		auto const & cand_dist = (roles[role].Where == RMGTech::Setting::Water) ? water_dist : dist;
		int best = -1;
		int best_first = 0;
		int best_second = 0;
		int best_rank = 0;
		int d[MAX_PLAYERS];
		for (int i = 0; i < (int)cand_sites.size(); i++) {
			for (int s = 0; s < start_count; s++) {
				d[s] = cand_dist[s][cand_sites[i].Index];
			}
			int first = 0;
			int second = 0;
			int score = 0;
			if (!RMGTech::Shared_Score(d, start_count, first, second, score)) continue;
			int const rank = RMGTech::Shared_Rank(served[first] + served[second], score);
			if (best >= 0 && rank >= best_rank) continue;
			if (!site_ok(role, btype, cand_sites[i].Anchor)) continue;
			best = i;
			best_first = first;
			best_second = second;
			best_rank = rank;
		}
		if (best < 0 || place(role, btype, cand_sites[best].Anchor) == NULL) {
			return(false);
		}
		served[best_first]++;
		served[best_second]++;
		return(true);
	};

	// One copy on each side of a two-start map, mirrored in path distance.
	auto place_pair = [&](int role, BuildingTypeClass * btype) -> bool {
		auto const & cand_sites = (roles[role].Where == RMGTech::Setting::Water) ? water_sites : sites;
		auto const & cand_dist = (roles[role].Where == RMGTech::Setting::Water) ? water_dist : dist;
		std::vector<std::pair<int, int>> own;
		for (int i = 0; i < (int)cand_sites.size(); i++) {
			int score = 0;
			if (RMGTech::Own_Side_Score(cand_dist[0][cand_sites[i].Index], cand_dist[1][cand_sites[i].Index], score)) {
				own.push_back(std::make_pair(score, i));
			}
		}
		std::sort(own.begin(), own.end());

		// The best that pass; the look at the site is the slow part, so it comes last.
		size_t kept = 0;
		for (size_t i = 0; i < own.size() && (int)kept < RMGTech::PAIR_CANDIDATES; i++) {
			if (site_ok(role, btype, cand_sites[own[i].second].Anchor)) {
				own[kept++] = own[i];
			}
		}
		own.resize(kept);

		int best_a = -1;
		int best_b = -1;
		int best_score = 0;
		for (std::pair<int, int> const & entry : own) {
			Site const & a = cand_sites[entry.second];
			int const da[2] = {cand_dist[0][a.Index], cand_dist[1][a.Index]};
			Cell const a_center = center_of(btype, a.Anchor);
			for (int j = 0; j < (int)cand_sites.size(); j++) {
				int const db[2] = {cand_dist[0][cand_sites[j].Index], cand_dist[1][cand_sites[j].Index]};
				int score = 0;
				if (!RMGTech::Pair_Score(da, db, score)) continue;
				if (best_a >= 0 && score >= best_score) continue;
				int const d2 = Cell_Distance_Squared(a_center, center_of(btype, cand_sites[j].Anchor));
				if (d2 <= role_spacing * role_spacing) continue;
				if (!site_ok(role, btype, cand_sites[j].Anchor)) continue;
				best_a = entry.second;
				best_b = j;
				best_score = score;
			}
		}
		if (best_a < 0) {
			return(false);
		}
		BuildingClass * first = place(role, btype, cand_sites[best_a].Anchor);
		if (first == NULL) {
			return(false);
		}
		if (place(role, btype, cand_sites[best_b].Anchor) == NULL) {
			// Half a pair would favor one side.
			DebugString("RMG: tech pair lost its second site\n");
			first->Limbo();
			delete first;
			placed.pop_back();
			return(false);
		}
		return(true);
	};

	RMGSymmetry::Mode const sym = Symmetry_Mode();

	// The start each start faces across the half-turn centre of the map (-1 where none lies there), for pairs of techs on
	// maps of four or more starts.
	std::vector<int> opposing_start(start_count, -1);
	if (sym != RMGSymmetry::Mode::None) {
		for (int s = 0; s < start_count; s++) {
			RMGSymmetry::Point const turned = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{starts[s].X, starts[s].Y},
				Symmetry_Center_Sum(), RMGSymmetry::Mode::Rot180, 1);
			int best = -1;
			int best_d2 = 0;
			for (int o = 0; o < start_count; o++) {
				if (o == s) continue;
				int const d2 = Cell_Distance_Squared(Cell(turned.X, turned.Y), starts[o]);
				if (best < 0 || d2 < best_d2) {
					best = o;
					best_d2 = d2;
				}
			}
			// Starts are copies of each other, so the copy of one lies on another, give or take its footprint.
			if (best >= 0 && best_d2 <= 4 * 4) {
				opposing_start[s] = best;
			}
		}
	}

	struct WFGroup
	{
		Cell Canonical;
		std::vector<Cell> Anchors;
		bool CopyMask[4];
	};
	std::vector<WFGroup> wf_groups;

	auto record_wf_group = [&](Cell const & canonical, Cell const anchors[], int anchor_count, bool const mask[4]) {
		WFGroup grp{};
		grp.Canonical = canonical;
		for (int i = 0; i < anchor_count; i++) {
			grp.Anchors.push_back(anchors[i]);
		}
		for (int c = 0; c < 4; c++) {
			grp.CopyMask[c] = mask[c];
		}
		wf_groups.push_back(grp);
	};

	auto place_sym_orbit = [&](int role, BuildingTypeClass * btype, RMGSymmetry::Mode orbit_mode) -> bool {
		if (orbit_mode == RMGSymmetry::Mode::None) {
			return(false);
		}
		int const want_n = RMGSymmetry::Copy_Count(orbit_mode);
		if (orbit_mode == RMGSymmetry::Mode::FourWay && !Has_Symmetric_Footprint(btype)) {
			return(false);
		}
		auto const & cand_sites = (roles[role].Where == RMGTech::Setting::Water) ? water_sites : sites;
		auto const & cand_dist = (roles[role].Where == RMGTech::Setting::Water) ? water_dist : dist;
		Cell best_anchors[4];
		int best_n = 0;
		int best_score = 0;
		bool found = false;

		for (int i = 0; i < (int)cand_sites.size(); i++) {
			Cell const & a = cand_sites[i].Anchor;
			Cell orb[4];
			int const n = Symmetry_Building_Orbit(btype, a, orbit_mode, orb);
			if (n != want_n || !Is_Building_Orbit_Distinct(btype, orb, n)) {
				continue;
			}
			bool is_canonical = true;
			int const a_sum = (int)a.X + (int)a.Y;
			for (int k = 1; k < n; k++) {
				int const k_sum = (int)orb[k].X + (int)orb[k].Y;
				if (k_sum < a_sum || (k_sum == a_sum && (orb[k].X < a.X || (orb[k].X == a.X && orb[k].Y < a.Y)))) {
					is_canonical = false;
					break;
				}
			}
			if (!is_canonical) {
				continue;
			}
			bool ok = true;
			int d[MAX_PLAYERS] = {};
			for (int s = 0; s < start_count; s++) {
				d[s] = 999999;
			}
			for (int k = 0; k < n && ok; k++) {
				int const idx = index_of(orb[k]);
				if (idx < 0) {
					ok = false;
					break;
				}
				Cell const ck = center_of(btype, orb[k]);
				int const eff_role_spacing = RMGTech::Effective_Role_Spacing(role_spacing, roles[role].Key, is_tokyo);
				for (int j = k + 1; j < n; j++) {
					if (Cell_Distance_Squared(ck, center_of(btype, orb[j])) <= eff_role_spacing * eff_role_spacing) {
						ok = false;
						break;
					}
				}
				for (int s = 0; s < start_count; s++) {
					int const ds = cand_dist[s][idx];
					if (ds < RMGTech::START_CLEAR_PATH) {
						ok = false;
						break;
					}
					if (ds < d[s]) {
						d[s] = ds;
					}
				}
			}
			if (!ok) continue;

			int score = 0;
			if (orbit_mode == RMGSymmetry::Mode::Rot180 && n == 2 && start_count >= 4) {
				// A pair on a map of four or more starts answers to the starts it lies between, one pair of opposing starts
				// at a time: each start is as near the pair as the start its half-turn copy is, not as near as every start.
				int worst_spread = 0;
				int farthest = 0;
				for (int s = 0; s < start_count && ok; s++) {
					int const opp = opposing_start[s];
					if (opp < 0) {
						ok = false;
						break;
					}
					int const spread = std::abs(d[s] - d[opp]);
					int const far_d = std::max(d[s], d[opp]);
					if (spread > RMGTech::Tolerance(far_d)) {
						ok = false;
						break;
					}
					worst_spread = std::max(worst_spread, spread);
					farthest = std::max(farthest, far_d);
				}
				if (!ok) continue;
				score = worst_spread * 8 + farthest;
			} else if (!RMGTech::Contested_Score(d, start_count, score)) {
				continue;
			}
			if (start_count == 2 && n == 2) {
				int own_s = 0;
				if (!RMGTech::Own_Side_Score(cand_dist[0][cand_sites[i].Index], cand_dist[1][cand_sites[i].Index], own_s)) {
					own_s = 1000;
				}
				score = score * 2 + own_s / 8;
			}
			if (found && score >= best_score) {
				continue;
			}
			// The look at the sites is the slow part, so only an orbit that would win gets it.
			for (int k = 0; k < n && ok; k++) {
				ok = site_ok(role, btype, orb[k]);
			}
			if (!ok) continue;
			found = true;
			best_score = score;
			best_n = n;
			for (int k = 0; k < n; k++) {
				best_anchors[k] = orb[k];
			}
		}

		if (!found) {
			return(false);
		}
		std::vector<BuildingClass *> created;
		for (int k = 0; k < best_n; k++) {
			BuildingClass * bld = place(role, btype, best_anchors[k]);
			if (bld == NULL) {
				for (size_t j = 0; j < created.size(); j++) {
					created[j]->Limbo();
					delete created[j];
					placed.pop_back();
				}
				return(false);
			}
			created.push_back(bld);
		}
		if (btype->ToBuild == RTTI_UNITTYPE && stricmp(btype->IniName, "GAOLLW") == 0) {
			bool mask[4] = {false, false, false, false};
			for (int k = 0; k < want_n && k < 4; k++) mask[k] = true;
			record_wf_group(best_anchors[0], best_anchors, best_n, mask);
		}
		return(true);
	};

	int const setting = RMGTech::Clamp_Count(SeedData.TechStructures);
	int const playable_cells = LocalWidth * LocalHeight;
	bool const has_substantial_water = is_tokyo && RMGTech::Has_Any_Substantial_Water(water_basin_cells);
	int const base_total = Scaled_Content(setting);
	int const base_cap = Scaled_Content(RMGTech::Role_Cap(setting));
	int const total = is_tokyo ? RMGTech::Tokyo_Total_Budget(base_total, playable_cells, has_substantial_water) : base_total;

	std::vector<int> role_caps(roles.size(), base_cap);
	std::vector<RMGTech::TokyoRoleMeta> tokyo_metas;
	int max_role_cap = base_cap;
	if (is_tokyo) {
		tokyo_metas.resize(roles.size());
		for (size_t r = 0; r < roles.size(); ++r) {
			bool is_oll_wf = false;
			for (StructType st : roles[r].Types) {
				if (BuildingTypes[st] != NULL && stricmp(BuildingTypes[st]->IniName, "GAOLLW") == 0) {
					is_oll_wf = true;
					break;
				}
			}
			tokyo_metas[r] = RMGTech::TokyoRoleMeta{ roles[r].Key, is_oll_wf };
			role_caps[r] = RMGTech::Tokyo_Role_Cap(base_cap, roles[r].Key, is_oll_wf, playable_cells);
			max_role_cap = std::max(max_role_cap, role_caps[r]);
		}
	}

	auto pick_fn = [](int lo, int hi) { return((int)Pick_Random_UInt((unsigned)lo, (unsigned)hi)); };
	std::vector<int> const slots = is_tokyo
		? RMGTech::Plan_Tokyo_Slots(tokyo_metas, max_role_cap, pick_fn)
		: RMGTech::Plan_Slots((int)roles.size(), base_cap, pick_fn, reserved_role);
	std::vector<int> role_count(roles.size(), 0);

	for (int s = 0; s < (int)slots.size() && (int)placed.size() < total; s++) {
		int const role = slots[s];
		int const rcap = role_caps[size_t(role)];
		if (role_count[role] >= rcap) continue;

		std::vector<StructType> const & types = roles[role].Types;
		StructType const id = (types.size() > 1) ? types[Pick_Random_UInt(0U, (unsigned)types.size() - 1U)] : types[0];
		BuildingTypeClass * btype = BuildingTypes[id];
		if (btype == NULL) continue;

		int const before = (int)placed.size();
		bool const first_pass = s < (int)roles.size();
		int const roles_after = first_pass ? (int)roles.size() - 1 - s : 0;
		int const avail = total - before;
		RMGTech::Setting const wanted = roles[role].Where;
		require_blue_tiberium = (roles[role].Key == 8 && wanted == RMGTech::Setting::Tiberium && any_blue_tiberium);
		for (;;) {
			if (sym != RMGSymmetry::Mode::None) {
				bool const allow_quad = (sym == RMGSymmetry::Mode::FourWay && avail >= 4
					&& (role_count[role] == 0 || role_count[role] + 4 <= rcap));
				if (allow_quad && place_sym_orbit(role, btype, RMGSymmetry::Mode::FourWay)) {
					role_count[role] += (int)placed.size() - before;
					break;
				}
				// Half-turn pairs keep a non-square footprint (a half turn keeps W x H) and, balanced per pair of opposing
				// starts, give four-start maps their full tech quota where no site is even to all four.
				bool const allow_pair = ((sym == RMGSymmetry::Mode::Rot180 || sym == RMGSymmetry::Mode::FourWay || start_count < 4)
					&& avail >= 2 && (role_count[role] == 0 || role_count[role] + 2 <= rcap));
				if (allow_pair && place_sym_orbit(role, btype, RMGSymmetry::Mode::Rot180)) {
					role_count[role] += (int)placed.size() - before;
					break;
				}
				if (place_contested(role, btype)) {
					role_count[role]++;
					if (btype->ToBuild == RTTI_UNITTYPE && stricmp(btype->IniName, "GAOLLW") == 0 && !placed.empty()) {
						Cell const single_a[1] = {placed.back().Anchor};
						bool mask[4] = {true, false, false, false};
						int const total_c = RMGSymmetry::Copy_Count(sym);
						for (int copy = 1; copy < total_c; copy++) {
							if (Symmetry_Transform_Building(btype, single_a[0], sym, copy) == single_a[0]) {
								mask[copy] = true;
							}
						}
						record_wf_group(single_a[0], single_a, 1, mask);
					}
					break;
				}
			} else {
				if (first_pass && RMGTech::Want_Pair(start_count, rcap, avail, roles_after) && place_pair(role, btype)) {
					role_count[role] += (int)placed.size() - before;
					break;
				}
				if (place_contested(role, btype) || (start_count > 2 && place_shared(role, btype))) {
					role_count[role]++;
					if (btype->ToBuild == RTTI_UNITTYPE && stricmp(btype->IniName, "GAOLLW") == 0 && !placed.empty()) {
						Cell const single_a[1] = {placed.back().Anchor};
						bool const mask[4] = {true, false, false, false};
						record_wf_group(single_a[0], single_a, 1, mask);
					}
					break;
				}
			}
			if (require_blue_tiberium) {
				require_blue_tiberium = false;
				continue;
			}
			if (!RMGTech::Has_Fallback_Setting(roles[role].Where, roles[role].UnitFactory)) {
				break;
			}
			roles[role].Where = RMGTech::Fallback_Setting(roles[role].Where, roles[role].UnitFactory);
		}
		require_blue_tiberium = false;
		roles[role].Where = wanted;
	}

	std::vector<Cell> all_wf_anchors;
	for (WFGroup const & grp : wf_groups) {
		for (Cell const & a : grp.Anchors) {
			all_wf_anchors.push_back(a);
		}
	}
	for (WFGroup const & grp : wf_groups) {
		Place_Old_WF_Compound(grp.Canonical, all_wf_anchors, placed, sym, grp.CopyMask, neutral);
	}

	Placed.Tech = (int)placed.size();
	DebugString("RMG: %d of %d tech structures placed from %d roles\n", (int)placed.size(), total, (int)roles.size());
}


/// <summary>
/// Plants the veinhole monsters the map calls for, grown with the area of a large map.
/// This routine looks for flat open ground with room for a monster and the patch of veins
/// it starts out with. A crowded map simply gets fewer monsters rather than holding the
/// generator up.
/// </summary>
void MapGeneratorClass::Generate_Veinholes(void)
{
	RMGSymmetry::Mode const sym = Symmetry_Mode();
	bool const symmetric = (sym != RMGSymmetry::Mode::None);
	int const copy_count = RMGSymmetry::Copy_Count(sym);

	int tries = 0;
	int placed = 0;
	int count = Scaled_Content(SeedData.VeinholeMonsters);
	int const max_tries = Scaled_Content(200);
	if (symmetric && count > 0) {
		count = std::max(1, count / copy_count);
	}

	int save_init = ScenarioInit;
	ScenarioInit = 0;

	// The vein frames follow the map's seed, so the preview, the played map and every machine agree.
	// A generator of their own leaves the rest of the map's draws, and the match's, as they were.
	Random2Class vein_frames(RMGTerrainSeed ^ 0x7E1A5u);

	while (tries < max_tries && placed < count) {

		Cell cell = MapRegionClass::Pick_Random_Clear_Map_Cell();
		if (symmetric && SeedData.VeinholeMonsters == 1 && tries < 40) {
			int const c = Symmetry_Center_Sum() / 2;
			cell = Cell(c, c);
		}
		Cell orb[4];
		int const n = Symmetry_Orbit_Cells(cell, sym, orb);
		bool valid = true;
		for (int a = 0; a < n && valid; a++) {
			for (int b = a + 1; b < n; b++) {
				if (abs(orb[a].X - orb[b].X) < 6 && abs(orb[a].Y - orb[b].Y) < 6) {
					valid = false;
					break;
				}
			}
		}

		for (int k = 0; k < n && valid; k++) {
			Cell const & tc = orb[k];
			Rect area(tc.X - 2, tc.Y - 2, 5, 5);
			if (!Map.In_Local_Radar(Cell(area.X - 1, area.Y - 1)) ||
				!Map.In_Local_Radar(Cell(area.X + area.Width, area.Y - 1)) ||
				!Map.In_Local_Radar(Cell(area.X - 1, area.Y + area.Height)) ||
				!Map.In_Local_Radar(Cell(area.X + area.Width, area.Y + area.Height))) {
				valid = false;
				break;
			}
			int height = Map[tc].Height;
			for (int y = area.Y; y < area.Y + area.Height && valid; y++) {
				for (int x = area.X; x < area.X + area.Width; x++) {
					CellClass * cptr = &Map[Cell(x, y)];
					if (!MapRegionClass::CellData::Is_Not_Inviolate(cptr->CellID) ||
						!cptr->Is_Tile_Clear() || cptr->Height != height || cptr->Overlay != OVERLAY_NONE) {
						valid = false;
						break;
					}
				}
			}
			if (valid && !VeinholeMonsterClass::Can_Monster_Go_Here(tc)) {
				valid = false;
			}
			if (valid && SeedData.Is_Mended()) {
				int const apart = RMGVeinhole::Start_Distance(tries, max_tries);
				for (int p = 0; p < SeedData.Start_Count() && valid; p++) {
					valid = Cell_Distance_Squared(tc, Scen->Get_Waypoint_Cell((WAYPOINT)p)) >= apart * apart;
				}
			}
		}

		if (valid) {
			for (int k = 0; k < n; k++) {
				Cell const & tc = orb[k];
				CellClass * cellptr = &Map[tc];
				for (FacingType dir = FACING_FIRST; dir < FACING_COUNT; dir++) {
					CellClass * adjacent = &cellptr->Adjacent_Cell(dir);
					adjacent->Overlay = OVERLAY_VEINHOLE_DUMMY;
					adjacent->OverlayData = 0;
				}
				cellptr->Overlay = OVERLAY_VEINHOLE;
				cellptr->OverlayData = 0;

				new VeinholeMonsterClass(cellptr->CellID);
				Placed.Veinholes++;
				for (int y = -2; y <= 2; y++) {
					for (int x = -2; x <= 2; x++) {
						CellClass * vein_cell = &Map[tc + Cell(x, y)];
						if (abs(y) == 2 || abs(x) == 2) {
							vein_cell->Place_Veins(&vein_frames, 0, Rule->VeinholeSlopeReach);
						}
						vein_cell->Recalc_Attributes();
					}
				}
			}
			placed++;
		}

		tries++;
	}

	ScenarioInit = save_init;
}


/// <summary>
/// Constructs a DirtRoadLink from a cell offset and a facing direction.
/// </summary>
/// <param name="cell">Cell offset stored in Offset.</param>
/// <param name="dir">Facing direction stored in Facing.</param>
DirtRoadLink::DirtRoadLink(Cell const & cell, FacingType dir) :
	Offset(cell),
	Facing(dir)
{

}


/// <summary>
/// Default constructor; sets Offset to (0,0) and Facing to FACING_NONE.
/// </summary>
DirtRoadLink::DirtRoadLink(void) :
	Offset(0, 0),
	Facing(FACING_NONE)
{

}


/// <summary>
/// Copy constructor; copies Offset and Facing from another DirtRoadLink.
/// </summary>
/// <param name="that">Source link to copy.</param>
DirtRoadLink::DirtRoadLink(DirtRoadLink const & that) :
	Offset(that.Offset),
	Facing(that.Facing)
{

}


/// <summary>
/// Constructs a pending stretch of dirt road.
/// A node pairs the road piece to be laid with the cap piece that seals it off should the
/// road get no further, and remembers the way the road came in so the builder does not
/// double back on itself. The rural road generator keeps these in its work queue.
/// </summary>
/// <param name="road_tile">The road piece to lay.</param>
/// <param name="origin">The cell the road piece is anchored at.</param>
/// <param name="cap_tile">The cap piece that seals this stretch off.</param>
/// <param name="cap_origin">The cell the cap piece is anchored at.</param>
/// <param name="link_index">The connection the road arrived through, or -1 for the first
/// piece.</param>
DirtRoadNode::DirtRoadNode(IsometricTileType road_tile, Cell const & origin, IsometricTileType cap_tile, Cell const & cap_origin, int link_index) :
	Tile(road_tile),
	Origin(origin),
	CapTile(cap_tile),
	CapOrigin(cap_origin),
	BackLinkIndex(link_index)
{

}


/// <summary>
/// Constructs an empty dirt road node.
/// </summary>
DirtRoadNode::DirtRoadNode(void) :
	Tile(ISOTILE_NONE),
	Origin(Cell(0, 0)),
	CapTile(ISOTILE_NONE),
	CapOrigin(Cell(0, 0)),
	BackLinkIndex(-1)
{

}


/// <summary>
/// Copy constructor; copies all five members from another DirtRoadNode.
/// </summary>
/// <param name="that">Source struct to copy.</param>
DirtRoadNode::DirtRoadNode(DirtRoadNode const & that) :
	Tile(that.Tile),
	Origin(that.Origin),
	CapTile(that.CapTile),
	CapOrigin(that.CapOrigin),
	BackLinkIndex(that.BackLinkIndex)
{

}


/// <summary>
/// Constructs a dirt road tile with a single connection.
/// This is the shape the road builder uses to cap a road off.
/// </summary>
DirtRoadTile::DirtRoadTile(DirtRoadLink const & link1) :
	ITType(ISOTILE_CLEAR)
{
	Count = 1;
	Links = new DirtRoadLink[1];
	Links[0] = link1;
}


/// <summary>
/// Constructs a dirt road tile with two connections.
/// </summary>
DirtRoadTile::DirtRoadTile(DirtRoadLink const & link1, DirtRoadLink const & link2) :
	ITType(ISOTILE_CLEAR)
{
	Count = 2;
	Links = new DirtRoadLink[2];
	Links[0] = link1;
	Links[1] = link2;
}


/// <summary>
/// Constructs a dirt road tile with three connections.
/// </summary>
DirtRoadTile::DirtRoadTile(DirtRoadLink const & link1, DirtRoadLink const & link2, DirtRoadLink const & link3) :
	ITType(ISOTILE_CLEAR)
{
	Count = 3;
	Links = new DirtRoadLink[3];
	Links[0] = link1;
	Links[1] = link2;
	Links[2] = link3;
}


/// <summary>
/// Constructs a dirt road tile with four connections.
/// </summary>
DirtRoadTile::DirtRoadTile(DirtRoadLink const & link1, DirtRoadLink const & link2, DirtRoadLink const & link3, DirtRoadLink const & link4) :
	ITType(ISOTILE_CLEAR)
{
	Count = 4;
	Links = new DirtRoadLink[4];
	Links[0] = link1;
	Links[1] = link2;
	Links[2] = link3;
	Links[3] = link4;
}


/// <summary>
/// Constructs a dirt road tile with no connections.
/// This is the placeholder for the library slots that carry no road at all.
/// </summary>
DirtRoadTile::DirtRoadTile()// :
{
	Count = 0;
	Links = NULL;
}


/// <summary>
/// Destructor; deletes the Links array and sets Links to NULL.
/// </summary>
DirtRoadTile::~DirtRoadTile(void)
{
	delete Links;
	Links = NULL;
}


DirtRoadTile DirtRoadTiles[] = {
	/* 0 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(2, 0), FACING_NE)),
	/* 1 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(1, 0), FACING_E)),
	/* 2 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(1, 1), FACING_SE)),
	/* 3 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(1, 0), FACING_SW)),
	/* 4 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 0), FACING_W)),
	/* 5 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_N), DirtRoadLink(Cell(1, 1), FACING_NW)),
	/* 6 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_NE), DirtRoadLink(Cell(1, 1), FACING_E)),
	/* 7 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_NE), DirtRoadLink(Cell(1, 1), FACING_SE)),
	/* 8 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_NE), DirtRoadLink(Cell(0, 1), FACING_S)),
	/* 9 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_NE), DirtRoadLink(Cell(0, 0), FACING_W)),
	/* 10 */ DirtRoadTile(DirtRoadLink(Cell(2, 0), FACING_NE), DirtRoadLink(Cell(1, 1), FACING_NW)),
	/* 11 */ DirtRoadTile(DirtRoadLink(Cell(2, 0), FACING_NE), DirtRoadLink(Cell(0, 0), FACING_N)),
	/* 12 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_E), DirtRoadLink(Cell(1, 2), FACING_SE)),
	/* 13 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_E), DirtRoadLink(Cell(0, 1), FACING_S)),
	/* 14 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_E), DirtRoadLink(Cell(1, 0), FACING_SW)),
	/* 15 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_E), DirtRoadLink(Cell(1, 1), FACING_NW)),
	/* 16 */ DirtRoadTile(DirtRoadLink(Cell(2, 1), FACING_SE), DirtRoadLink(Cell(0, 1), FACING_S)),
	/* 17 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_SE), DirtRoadLink(Cell(1, 0), FACING_SW)),
	/* 18 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_SE), DirtRoadLink(Cell(0, 0), FACING_W)),
	/* 19 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_S), DirtRoadLink(Cell(1, 0), FACING_SW)),
	/* 20 */ DirtRoadTile(DirtRoadLink(Cell(0, 1), FACING_S), DirtRoadLink(Cell(0, 0), FACING_W)),
	/* 21 */ DirtRoadTile(DirtRoadLink(Cell(0, 1), FACING_S), DirtRoadLink(Cell(1, 1), FACING_NW)),
	/* 22 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_SW), DirtRoadLink(Cell(1, 1), FACING_NW)),
	/* 23 */ DirtRoadTile(DirtRoadLink(Cell(0, 1), FACING_W), DirtRoadLink(Cell(1, 1), FACING_NW)),
	/* 24 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(1, 0), FACING_E), DirtRoadLink(Cell(0, 1), FACING_S)),
	/* 25 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_E), DirtRoadLink(Cell(0, 1), FACING_S), DirtRoadLink(Cell(0, 0), FACING_W)),
	/* 26 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 1), FACING_S), DirtRoadLink(Cell(0, 0), FACING_W)),
	/* 27 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(1, 0), FACING_E), DirtRoadLink(Cell(0, 0), FACING_W)),
	/* 28 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(1, 0), FACING_E), DirtRoadLink(Cell(0, 1), FACING_S), DirtRoadLink(Cell(0, 0), FACING_W)),
	/* 29 */ DirtRoadTile(DirtRoadLink(Cell(2, 0), FACING_NE), DirtRoadLink(Cell(2, 2), FACING_SE), DirtRoadLink(Cell(1, 1), FACING_SW)),
	/* 30 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(1, 1), FACING_SW), DirtRoadLink(Cell(2, 2), FACING_SE)),
	/* 31 */ DirtRoadTile(DirtRoadLink(Cell(2, 0), FACING_NE), DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(1, 1), FACING_SW)),
	/* 32 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(2, 0), FACING_NE), DirtRoadLink(Cell(2, 2), FACING_SE)),
	/* 33 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(1, 1), FACING_SW), DirtRoadLink(Cell(2, 0), FACING_NE), DirtRoadLink(Cell(2, 2), FACING_SE)),
	/* 34 */ DirtRoadTile(DirtRoadLink(Cell(3, 0), FACING_NE), DirtRoadLink(Cell(3, 2), FACING_E), DirtRoadLink(Cell(0, 2), FACING_W)),
	/* 35 */ DirtRoadTile(DirtRoadLink(Cell(3, 0), FACING_NE), DirtRoadLink(Cell(1, 2), FACING_SW)),
	/* 36 */ DirtRoadTile(DirtRoadLink(Cell(3, 0), FACING_NE), DirtRoadLink(Cell(1, 2), FACING_SW)),
	/* 37 */ DirtRoadTile(DirtRoadLink(Cell(3, 0), FACING_NE), DirtRoadLink(Cell(1, 2), FACING_SW)),
	/* 38 */ DirtRoadTile(DirtRoadLink(Cell(3, 0), FACING_NE), DirtRoadLink(Cell(1, 2), FACING_SW)),
	/* 39 */ DirtRoadTile(DirtRoadLink(Cell(2, 0), FACING_NE), DirtRoadLink(Cell(1, 1), FACING_SW)),
	/* 40 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_NE), DirtRoadLink(Cell(1, 0), FACING_SW)),
	/* 41 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_NE), DirtRoadLink(Cell(1, 0), FACING_SW)),
	/* 42 */ DirtRoadTile(DirtRoadLink(Cell(1, 2), FACING_SW)),
	/* 43 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_SW)),
	/* 44 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_SW)),
	/* 45 */ DirtRoadTile(DirtRoadLink(Cell(3, 0), FACING_NE)),
	/* 46 */ DirtRoadTile(DirtRoadLink(Cell(2, 0), FACING_NE)),
	/* 47 */ DirtRoadTile(DirtRoadLink(Cell(2, 0), FACING_NE)),
	/* 48 */ DirtRoadTile(DirtRoadLink(Cell(4, 0), FACING_NE), DirtRoadLink(Cell(1, 1), FACING_SW)),
	/* 49 */ DirtRoadTile(DirtRoadLink(Cell(2, 0), FACING_NE), DirtRoadLink(Cell(1, 3), FACING_SW)),
	/* 50 */ DirtRoadTile(),
	/* 51 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(3, 0), FACING_E)),
	/* 52 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(3, 0), FACING_E)),
	/* 53 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(3, 0), FACING_E)),
	/* 54 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(3, 0), FACING_E)),
	/* 55 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(2, 0), FACING_E)),
	/* 56 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(1, 0), FACING_E)),
	/* 57 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(0, 0), FACING_E)),
	/* 58 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(0, 0), FACING_E)),
	/* 59 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W)),
	/* 60 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W)),
	/* 61 */ DirtRoadTile(DirtRoadLink(Cell(0, 1), FACING_W)),
	/* 62 */ DirtRoadTile(DirtRoadLink(Cell(2, 0), FACING_E)),
	/* 63 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_E)),
	/* 64 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_E)),
	/* 65 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(3, 1), FACING_E)),
	/* 66 */ DirtRoadTile(DirtRoadLink(Cell(0, 1), FACING_W), DirtRoadLink(Cell(3, 0), FACING_E)),
	/* 67 */ DirtRoadTile(),
	/* 68 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(3, 3), FACING_SE)),
	/* 69 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(3, 3), FACING_SE)),
	/* 70 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(3, 3), FACING_SE)),
	/* 71 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(3, 3), FACING_SE)),
	/* 72 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(2, 2), FACING_SE)),
	/* 73 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(1, 1), FACING_SE)),
	/* 74 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(1, 1), FACING_SE)),
	/* 75 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW)),
	/* 76 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW)),
	/* 77 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW)),
	/* 78 */ DirtRoadTile(DirtRoadLink(Cell(3, 3), FACING_SE)),
	/* 79 */ DirtRoadTile(DirtRoadLink(Cell(1, 2), FACING_SE)),
	/* 80 */ DirtRoadTile(DirtRoadLink(Cell(2, 2), FACING_SE)),
	/* 81 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(4, 2), FACING_SE)),
	/* 82 */ DirtRoadTile(DirtRoadLink(Cell(1, 1), FACING_NW), DirtRoadLink(Cell(2, 4), FACING_SE)),
	/* 83 */ DirtRoadTile(),
	/* 84 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 3), FACING_S)),
	/* 85 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 3), FACING_S)),
	/* 86 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 3), FACING_S)),
	/* 87 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 3), FACING_S)),
	/* 88 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 2), FACING_S)),
	/* 89 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 1), FACING_S)),
	/* 90 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 0), FACING_S)),
	/* 91 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 0), FACING_S)),
	/* 92 */ DirtRoadTile(DirtRoadLink(Cell(0, 3), FACING_S)),
	/* 93 */ DirtRoadTile(DirtRoadLink(Cell(0, 2), FACING_S)),
	/* 94 */ DirtRoadTile(DirtRoadLink(Cell(0, 2), FACING_S)),
	/* 95 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N)),
	/* 96 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N)),
	/* 97 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N)),
	/* 98 */ DirtRoadTile(DirtRoadLink(Cell(1, 0), FACING_N), DirtRoadLink(Cell(0, 3), FACING_S)),
	/* 99 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(1, 3), FACING_S)),
	/* 100 */ DirtRoadTile(),
	/* 101 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(0, 0), FACING_E)),
	/* 102 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(0, 0), FACING_E)),
	/* 103 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 0), FACING_S)),
	/* 104 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 0), FACING_S)),
	/* 105 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(0, 0), FACING_E)),
	/* 106 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_W), DirtRoadLink(Cell(0, 0), FACING_E)),
	/* 107 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 0), FACING_S)),
	/* 108 */ DirtRoadTile(DirtRoadLink(Cell(0, 0), FACING_N), DirtRoadLink(Cell(0, 0), FACING_S))
};


/// <summary>
/// Fetches the road library entry for a dirt road tile.
/// Use this routine to get from a tile already sitting on the map back to the entry that
/// describes where its roads connect. Anything that is not a dirt road lands on the first
/// entry.
/// </summary>
/// <param name="ittype">The isometric tile type to look up.</param>
/// <returns>Returns with the index of the matching dirt road entry.</returns>
int Dirt_Road_Tile_Index(IsometricTileType ittype)
{
	if (ittype >= IsometricTileTypeClass::DirtRoadCurve && ittype < IsometricTileTypeClass::DirtRoadCurve + DIRT_ROAD_TILE_TOTAL) {
		return(ittype - IsometricTileTypeClass::DirtRoadCurve);
	}
	if (ittype < IsometricTileTypeClass::DirtRoadSlopes || ittype >= IsometricTileTypeClass::DirtRoadSlopes + DIRT_ROAD_SLOPES_COUNT) {
		return(0);
	}
	return(ittype - IsometricTileTypeClass::DirtRoadSlopes + DIRT_ROAD_TILE_TOTAL);
}


/// <summary>
/// Stamps every dirt road entry with its tile type.
/// The road library is written out as connection data alone, so nothing in it knows which
/// isometric tile it stands for until this routine runs. Call it before laying any dirt
/// road.
/// </summary>
void Init_Dirt_Roads(void)
{
	int i;
	for (i = 0; i < DIRT_ROAD_TILE_TOTAL; i++) {
		DirtRoadTiles[i].ITType = IsometricTileType(IsometricTileTypeClass::DirtRoadCurve + i);
	}
	for (i = 0; i < DIRT_ROAD_SLOPES_COUNT; i++) {
		DirtRoadTiles[i + DIRT_ROAD_TILE_TOTAL].ITType = IsometricTileType(IsometricTileTypeClass::DirtRoadSlopes + i);
	}
}
