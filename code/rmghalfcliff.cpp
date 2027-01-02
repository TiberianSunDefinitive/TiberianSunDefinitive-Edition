/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's half-height plateaus: finds level open ground, lays the plans of rmghalfcliff.h on it
// and keeps the later passes off them.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "cell.h"
#include "dbgprint.h"
#include "gamemode.h"
#include "globals.h"
#include "isotype.h"
#include "rmgcity.h"
#include "rmghalfcliff.h"
#include "rmgsymmetry.h"
#include "scenario.h"
#include "session.h"

#include "ramp.hh"

#include <algorithm>
#include <cstdlib>
#include <vector>


namespace {

struct LaidCell
{
	Cell At;
	IsometricTileType Tile;		// ISOTILE_NONE for ground a plateau stands on or beside, whose dressing may change.
	int Height;
	RampType Ramp;
	bool IsRock;
};

std::vector<LaidCell> Laid;
int LaidPlateaus = 0;


/*
 * Both sets read at the numbers maps expect, with their pictures. The match check covers the theater file and the
 * tile files, so every machine of a game answers alike.
 */
bool Are_Half_Cliffs_Loaded(void)
{
	if (IsometricTileTypeClass::HalfCliffSet != HalfCliff::CLIFF_FIRST_TILE || IsometricTileTypeClass::HalfCliffSetCount < HalfCliff::CLIFF_TILES
		|| IsometricTileTypeClass::HalfCliffRamps != HalfCliff::RAMP_FIRST_TILE || IsometricTileTypeClass::HalfCliffRampsCount < HalfCliff::RAMP_TILES) {
		return(false);
	}
	for (int n = 0; n < HalfCliff::CLIFF_TILES + HalfCliff::RAMP_TILES; n++) {
		int const tile = n < HalfCliff::CLIFF_TILES ? HalfCliff::CLIFF_FIRST_TILE + n : HalfCliff::RAMP_FIRST_TILE + n - HalfCliff::CLIFF_TILES;
		if (IsometricTileTypes[tile]->Get_Image_Data() == NULL) {
			return(false);
		}
	}
	return(true);
}


// Open ground nothing has been built, planted or drawn on.
bool Is_Open_Ground(Cell const & cell)
{
	if (!My_In_Radar(cell) || !Map.In_Local_Radar(cell)) {
		return(false);
	}
	CellClass const & ground = Map[cell];
	return(ground.Is_Tile_Clear() && ground.Ramp == RAMP_NONE && ground.Overlay == OVERLAY_NONE && ground.Cell_Occupier() == NULL
		&& !ground.IsUnderBridge && !ground.IsBridgeDeck && ground.Land_Type() != LAND_ROCK
		&& ground.Height <= RMGHalfCliff::BASE_HEIGHT_MAX && MapRegionClass::CellData::Is_Not_Inviolate(cell)
		&& !RMG_Is_By_Planned_Rail(cell) && !RMG_Is_Tokyo_Park_Cell(cell.X, cell.Y) && !RMG_Is_Tokyo_Reserved_Cell(cell.X, cell.Y));
}


struct Site
{
	Cell At;
	RMGHalfCliff::Plan Plan;
	std::vector<unsigned char> Ground;		// The cells of the plan the plateau takes, its margin included.
	int Base;
};


// The ground a plan takes: every rock, ramp and top cell and MARGIN cells round each.
void Find_Ground(Site & site)
{
	RMGHalfCliff::Plan const & plan = site.Plan;
	site.Ground.assign(plan.Cells.size(), 0);
	for (int y = 0; y < plan.H; y++) {
		for (int x = 0; x < plan.W; x++) {
			if (plan.At(x, y).What == RMGHalfCliff::Kind::GROUND) {
				continue;
			}
			for (int ny = y - RMGHalfCliff::MARGIN; ny <= y + RMGHalfCliff::MARGIN; ny++) {
				for (int nx = x - RMGHalfCliff::MARGIN; nx <= x + RMGHalfCliff::MARGIN; nx++) {
					site.Ground[ny * plan.W + nx] = 1;
				}
			}
		}
	}
}


bool Is_Site_Open(Site & site, std::vector<unsigned char> const & open)
{
	RMGHalfCliff::Plan const & plan = site.Plan;
	site.Base = -1;
	for (int y = 0; y < plan.H; y++) {
		for (int x = 0; x < plan.W; x++) {
			if (!site.Ground[y * plan.W + x]) {
				continue;
			}
			Cell const cell = site.At + Cell(x, y);
			if (cell.X < 0 || cell.Y < 0 || cell.X >= MapCellStride || cell.Y >= MapCellStride || !open[cell.Y * MapCellStride + cell.X]
				|| RMG_Is_By_Planned_Rail(cell) || RMG_Is_Tokyo_Park_Cell(cell.X, cell.Y) || RMG_Is_Tokyo_Reserved_Cell(cell.X, cell.Y)) {
				return(false);
			}
			int const height = Map[cell].Height;
			if (site.Base == -1) {
				site.Base = height;
			}
			if (height != site.Base) {
				return(false);
			}
		}
	}
	return(site.Base >= 0);
}


bool Do_Sites_Meet(Site const & a, Site const & b)
{
	for (int y = 0; y < a.Plan.H; y++) {
		for (int x = 0; x < a.Plan.W; x++) {
			int const bx = a.At.X + x - b.At.X;
			int const by = a.At.Y + y - b.At.Y;
			if (a.Ground[y * a.Plan.W + x] && b.Plan.In(bx, by) && b.Ground[by * b.Plan.W + bx]) {
				return(true);
			}
		}
	}
	return(false);
}


void Lay_Site(Site const & site, std::vector<unsigned char> & open)
{
	static RampType const _ramps[4] = { RAMP_WEST, RAMP_NORTH, RAMP_EAST, RAMP_SOUTH };
	using RMGHalfCliff::Kind;
	using RMGHalfCliff::Set;

	RMGHalfCliff::Plan const & plan = site.Plan;
	for (int y = 0; y < plan.H; y++) {
		for (int x = 0; x < plan.W; x++) {
			if (!site.Ground[y * plan.W + x]) {
				continue;
			}
			Cell const at = site.At + Cell(x, y);
			if (RMG_Is_By_Planned_Rail(at) || RMG_Is_Tokyo_Park_Cell(at.X, at.Y) || RMG_Is_Tokyo_Reserved_Cell(at.X, at.Y)) {
				return;
			}
		}
	}
	for (int y = 0; y < plan.H; y++) {
		for (int x = 0; x < plan.W; x++) {
			if (!site.Ground[y * plan.W + x]) {
				continue;
			}
			Cell const at = site.At + Cell(x, y);
			CellClass & cell = Map[at];
			MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(at);
			RMGHalfCliff::PlanCell const & part = plan.At(x, y);

			open[at.Y * MapCellStride + at.X] = 0;
			data.HillFlat = true;
			cell.Height = site.Base + part.Level();
			if (part.From == Set::CURVED_RAMP) {
				cell.SubTile = part.Sub;
				cell.ITType = (IsometricTileType)(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CURVED_RAMPS].FirstTile + part.Tile);
				cell.Ramp = part.CurvedRamp;
			} else if (part.From != Set::NONE) {
				cell.SubTile = part.Sub;
				cell.ITType = (IsometricTileType)(part.Tile + (part.From == Set::CLIFF ? (int)IsometricTileTypeClass::HalfCliffSet
					: part.From == Set::RAMP ? (int)IsometricTileTypeClass::HalfCliffRamps : (int)IsometricTileTypeClass::RampStart));
				if (part.What == Kind::LANE_HIGH || part.What == Kind::LANE_LOW) {
					// The ramp set's pairs climb to -X, -Y, +X and +Y in that order; a slope tile's number is its type.
					static int const _types[4] = { 3, 4, 1, 2 };
					cell.Ramp = _ramps[(part.From == Set::RAMP ? _types[part.Tile / 2] : part.Tile + 1) - 1];
				}
			}
			Laid.push_back(LaidCell{at, part.From != Set::NONE ? cell.ITType : ISOTILE_NONE, cell.Height, (RampType)cell.Ramp, part.Is_Rock()});

			// Ground cover stays off the rock's edge and off the ramps and the way to them.
			for (int ny = y - 3; ny <= y + 3 && !data.Inviolate; ny++) {
				for (int nx = x - 3; nx <= x + 3; nx++) {
					Kind const there = plan.What(nx, ny);
					bool const beside = abs(nx - x) <= 1 && abs(ny - y) <= 1;
					if (there == Kind::LANE_HIGH || there == Kind::LANE_LOW || (beside && (there == Kind::HIGH || there == Kind::LOW))) {
						data.Inviolate = true;
						break;
					}
				}
			}
		}
	}
	LaidPlateaus++;
}

}


/*
 * Places the half plateaus. Runs when everything that needs its own ground -- starts, tiberium, veins, towns, roads,
 * tech structures, bridges -- is already down, and takes only what is left. It draws from a random stream of its
 * own, so all of that is the same map it was without half cliffs.
 */
void RMG_Generate_Half_Cliffs(unsigned terrain_seed)
{
	Laid.clear();
	LaidPlateaus = 0;

	MapSeedClass const & settings = RandomMapGen.SeedData;
	if (!Rulesets::Is_Definitive() || settings.Cliffs <= 0) {
		return;
	}
	if (!Are_Half_Cliffs_Loaded()) {
		DebugString("[HALFCLIFF] generated map: the theater holds no complete half cliff sets, none placed\n");
		return;
	}

	std::vector<unsigned char> open((size_t)MapCellStride * MapCellStride, 0);
	int cells = 0;
	for (int y = 0; y < MapCellStride; y++) {
		for (int x = 0; x < MapCellStride; x++) {
			Cell const cell(x, y);
			if (My_In_Radar(cell)) {
				cells++;
				if (Is_Open_Ground(cell)) {
					open[y * MapCellStride + x] = 1;
				}
			}
		}
	}

	std::vector<Cell> starts;
	for (int index = 0; index < settings.Start_Count(); index++) {
		if (Scen->Is_Valid_Waypoint((WAYPOINT)index)) {
			starts.push_back(Scen->Get_Waypoint_Cell((WAYPOINT)index));
		}
	}

	for (Cell const & start : starts) {
		for (int y = std::max(0, start.Y - RMGHalfCliff::START_CLEAR + 1); y < std::min((int)MapCellStride, start.Y + RMGHalfCliff::START_CLEAR); y++) {
			for (int x = std::max(0, start.X - RMGHalfCliff::START_CLEAR + 1); x < std::min((int)MapCellStride, start.X + RMGHalfCliff::START_CLEAR); x++) {
				open[y * MapCellStride + x] = 0;
			}
		}
	}

	/*
	 * The side of the largest open level square whose last cell is this one. Its middle is where an outline is
	 * tried, so the search spends itself only where one can stand.
	 */
	int const side_min = RMGHalfCliff::TOP_MIN + 2 * RMGHalfCliff::MARGIN;
	std::vector<unsigned char> square(open.size(), 0);
	std::vector<Cell> corners;
	for (int y = 1; y < MapCellStride; y++) {
		for (int x = 1; x < MapCellStride; x++) {
			int const at = y * MapCellStride + x;
			if (!open[at]) {
				continue;
			}
			int const height = Map[Cell(x, y)].Height;
			bool const level = open[at - 1] && open[at - MapCellStride] && open[at - MapCellStride - 1]
				&& Map[Cell(x - 1, y)].Height == height && Map[Cell(x, y - 1)].Height == height && Map[Cell(x - 1, y - 1)].Height == height;
			square[at] = level ? (unsigned char)std::min(250, 1 + std::min({(int)square[at - 1], (int)square[at - MapCellStride], (int)square[at - MapCellStride - 1]})) : 1;
			if (square[at] >= side_min) {
				corners.push_back(Cell(x, y));
			}
		}
	}

	Random2Class stream(terrain_seed ^ 0x48434C46u);
	auto random = [&stream](int lo, int hi) { return(stream(lo, hi)); };

	RMGSymmetry::Mode const symmetry = (RMGSymmetry::Mode)RMGSymmetry::Clamp_Mode(settings.Symmetry);
	int const copies = RMGSymmetry::Copy_Count(symmetry);
	int const centre_sum = RMGSymmetry::Center_Sum(RandomMapGen.LocalWidth, RandomMapGen.LocalHeight, Map.LocalRect.X, Map.LocalRect.Y);
	int const most = settings.Is_Large_Map() ? RandomMapGen.Scaled_Content(RMGHalfCliff::COUNT_MAX) : RMGHalfCliff::COUNT_MAX;
	int const target = RMGHalfCliff::Target_Count(settings.Cliffs, cells, most);

	bool const organic = Rulesets::Is_Definitive() && settings.Is_Mended() && !Session.IsWDT;
	bool const allow_curved = organic && settings.Biome == BIOME_PACIFICNW && RMG_Are_Curved_Ramps_Loaded();

	for (int tries = target * 200; tries > 0 && LaidPlateaus < target && !corners.empty(); tries--) {
		Cell const corner = corners[random(0, (int)corners.size() - 1)];
		int const side = square[corner.Y * MapCellStride + corner.X];
		Cell const centre = corner - Cell(side / 2, side / 2);
		if (!open[corner.Y * MapCellStride + corner.X] || !open[centre.Y * MapCellStride + centre.X]) {
			continue;
		}

		// Somewhat past the square, since an outline may be longer one way and its corners are cut.
		int const largest = std::clamp(side - 2 * RMGHalfCliff::MARGIN + 2, RMGHalfCliff::TOP_MIN, RMGHalfCliff::TOP_MAX);
		RMGHalfCliff::Shape shape;
		if (!RMGHalfCliff::Draw_Shape(shape, largest, random(0, 99) < settings.Accessibility ? 3 : 2, random, organic)) {
			continue;
		}
		if (allow_curved) {
			RMGHalfCliff::Try_Pick_Curved_Ramps(shape, random);
		}

		std::vector<Site> sites(copies);
		bool good = true;
		for (int copy = 0; copy < copies && good; copy++) {
			good = RMGHalfCliff::Make_Plan(sites[copy].Plan, RMGHalfCliff::Turned(shape, copy), random, allow_curved);
			if (good) {
				Find_Ground(sites[copy]);
			}
		}
		if (!good) {
			continue;
		}

		// The middle first, then the rings of cells round it, since an uneven outline seldom fits exactly there.
		good = false;
		int const reach = organic ? RMGHalfCliff::PLACE_REACH : 0;
		for (int ring = 0; ring <= reach && !good; ring++) {
			for (int dy = -ring; dy <= ring && !good; dy++) {
				for (int dx = -ring; dx <= ring && !good; dx += abs(dy) == ring ? 1 : 2 * ring) {
					Cell const at = centre - Cell(shape.W / 2 + dx, shape.H / 2 + dy);
					good = true;
					for (int copy = 0; copy < copies && good; copy++) {
						RMGSymmetry::Point const point = RMGSymmetry::Transform_Footprint(RMGSymmetry::Point{at.X, at.Y}, shape.W, shape.H, centre_sum, symmetry, copy);
						sites[copy].At = Cell(point.X, point.Y);
						good = Is_Site_Open(sites[copy], open);
						for (int other = 0; other < copy && good; other++) {
							good = !Do_Sites_Meet(sites[copy], sites[other]);
						}
					}
				}
			}
		}
		if (good) {
			for (Site const & site : sites) {
				Lay_Site(site, open);
			}
		}
	}
	DebugString("[HALFCLIFF] generated map: %d half plateaus of %d wanted\n", LaidPlateaus, target);
}


// Takes the pieces that are there now for those that were laid.
void RMG_Renew_Half_Cliffs(void)
{
	// A stepped escarpment has other heights than the half cliff it took the place of.
	std::erase_if(Laid, [](LaidCell const & laid) { return(Map[laid.At].Is_Tile_Rock_Step()); });
	for (LaidCell & laid : Laid) {
		if (laid.Tile != ISOTILE_NONE && Map[laid.At].Is_Half_Cliff_Rock()) {
			laid.Tile = Map[laid.At].ITType;
		}
	}
}


/*
 * Looks at the finished map once more: the ground under and beside every half plateau must stand as it was laid.
 */
void RMG_Audit_Half_Cliffs(void)
{
	if (LaidPlateaus == 0 || Laid.empty()) {
		return;
	}
	int rock = 0;
	int tile = 0;
	int height = 0;
	int land = 0;
	for (LaidCell const & laid : Laid) {
		CellClass const & cell = Map[laid.At];
		bool const is_rock = laid.Tile != ISOTILE_NONE && laid.IsRock;
		rock += is_rock ? 1 : 0;
		if (laid.Tile != ISOTILE_NONE && cell.ITType != laid.Tile && tile < 4) {
			DebugString("[HALFCLIFF] tile %d at %d,%d is now %d\n", (int)laid.Tile, laid.At.X, laid.At.Y, (int)cell.ITType);
		}
		tile += (laid.Tile != ISOTILE_NONE && cell.ITType != laid.Tile) ? 1 : 0;
		height += (cell.Height != laid.Height || cell.Ramp != laid.Ramp) ? 1 : 0;
		land += ((is_rock && cell.Land_Type() != LAND_ROCK) || (!is_rock && laid.Tile != ISOTILE_NONE && (cell.Land_Type() == LAND_ROCK || cell.Cell_Occupier() != NULL))) ? 1 : 0;
	}
	DebugString("[HALFCLIFF] finished map: plateaus=%d cells=%d rock=%d changed_tile=%d changed_height=%d wrong_land=%d first=%d,%d\n",
		LaidPlateaus, (int)Laid.size(), rock, tile, height, land, Laid.front().At.X + RMGHalfCliff::PAD, Laid.front().At.Y + RMGHalfCliff::PAD);
	Laid.clear();
	LaidPlateaus = 0;
}
