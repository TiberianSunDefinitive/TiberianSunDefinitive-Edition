/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The random map generator's mountains: finds the places, builds ranges by the rules of rmgmountain.h and lays them.

#include "always.h"

#include "mapgen.h"

#include "_map.h"
#include "addon.h"
#include "ccini.h"
#include "cell.h"
#include "dbgprint.h"
#include "globals.h"
#include "inline.h"
#include "isotype.h"
#include "overtype.h"
#include "rmgedge.h"
#include "rmgmountain.h"
#include "rmgpeaks.h"
#include "rmgplace.h"
#include "rmgsymmetry.h"
#include "scenario.h"

#include "ramp.hh"

#include <algorithm>
#include <climits>
#include <cmath>
#include <string>
#include <utility>
#include <vector>


namespace {

using namespace RMGMountain;
using namespace RMGPlace;
using RMGMountain::Sides;

int const START_REACH = 14;		// Cells kept between a mountain and a start,
int const FIELD_REACH = 8;		// between it and the middle of a Tiberium field,
int const PASS_WIDTH = 6;		// and between two ranges.
int const CRYSTAL_REACH = 20;	// Crystals and liquid Tiberium stay this far from a start.

// The blocks of the theater in use, as its control file has them.
Table Listed;

// What a block looks like on the ground.
struct Shape
{
	struct Part
	{
		int Subtile = -1;		// -1 where the block has no cell
		int Level = 0;			// above the ground it stands on
		RampType Ramp = RAMP_NONE;
		bool IsRock = false;	// true on closed rock cells (LAND_ROCK)
	};

	int Width = 0;
	int Height = 0;
	std::vector<Part> Parts;
};

// The blocks whose tiles are there and fit for use, and their shapes line for line.
Table Usable;
std::vector<Shape> Shapes;

// A cell a block covers, and what was there before.
struct LaidCell
{
	Cell At;
	IsometricTileType OldTile;
	int OldSubtile;
	int OldHeight;
	int OldRamp;
	IsometricTileType Tile;
	int Subtile;
	int Height;
};
std::vector<LaidCell> Laid;

// Where in that list each range and each rock begins, so that the last ones can be taken away again.
std::vector<std::size_t> Steps;

// Ground ranges keep off, since another one or a pass is there.
std::vector<unsigned char> Spoken;

// The overgrown blocks, before which crystals are to grow.
std::vector<Box> Overgrown;

// A range by the water, with its copies on a symmetric map. It is planned with the water, before that has its shores, and
// laid with the other ranges.
struct WetPlan
{
	std::vector<WetChain> Copies;
	int Region;				// of the body of water
};
std::vector<WetPlan> WetPlans;
bool IsFallWanted = false;

// What is to stand beyond the edge of the playable area (rmgedge.h), and the level of its ground. It is planned before the
// land is split into regions, so that they leave that ground level, and laid before the ranges inside.
struct EdgePlan
{
	Range Boxes;
	int Level;
};
std::vector<EdgePlan> EdgePlans;
Random2Class EdgeStream;

// High mountain massif chosen for this map's upper edge (rmgpeaks.h).
struct PeakTile
{
	RMGPeaks::TileSpec Spec;
	IsometricTileType Tile = ISOTILE_INVALID;
	Shape TileShape;
};

struct PeakPlan
{
	RMGPeaks::Family Family = RMGPeaks::Family::NONE;
	int MaxHeight = 0;
	int SummitCol = 0;
	int SummitSum = 0;
	int Level = 0;
	std::vector<PeakTile> Tiles;
	std::vector<Cell> Occupied;
	std::vector<Cell> Closed;
	bool Planned = false;
	bool Placed = false;
};
PeakPlan ActivePeak;

// How often the coast of a region has been shaped. A body of water that finds no room is drawn again.
int ShapedRegion = 0;
int ShapeCount = 0;

unsigned constexpr WET_RANGE = DRY_RANGE | Bit(Kind::COAST) | Bit(Kind::HEADLAND);

// The mountains draw from a stream of their own: a theater without them gives the maps it gave before.
Random2Class Stream;

int Roll(int lo, int hi)
{
	return(Stream(lo, hi));
}

struct Tally
{
	int Ranges = 0;
	int Between = 0;		// of them between two starts
	int Boxes = 0;
	int Stands = 0;
	int Slides = 0;
	int Stacks = 0;
	int Special = 0;		// overgrown blocks and springs
	int Spurs = 0;
	int Coasts = 0;			// ranges by the water,
	int Seen = 0;			// those of them that turn their foot to the viewer,
	int Headlands = 0;		// and those that end in the water
	std::string Lost;		// why others were not built
	int Falls = 0;
	int Outcrops = 0;
	int Removed = 0;		// boxes that would have cut somebody off,
	int Lifted = 0;			// and ranges and rocks that did
	int EdgeRanges = 0;		// beyond the edge
	int EdgeGiants = 0;
	int EdgeMassifs = 0;
	int EdgeSpecial = 0;
	int EdgeRocks = 0;
	int EdgeStacks = 0;
	int EdgeLost = 0;		// boxes whose ground something else had taken
};
Tally Tallied;


bool Read_Shape(Block const & block, Shape & shape)
{
	int const tile = IsometricTileTypeClass::MountainSet + block.Place - 1;
	if (block.Place > IsometricTileTypeClass::MountainCount || tile < 0 || tile >= IsometricTileTypes.Count()) {
		return(false);
	}
	IsometricTileTypeClass * type = IsometricTileTypes[tile];
	if (!type->Load_Tile_Image() || type->Width <= 0 || type->Height <= 0) {
		return(false);
	}
	IsoTileSet const * image = (IsoTileSet const *)type->Get_Image_Data();
	if (image == NULL || (block.Joints != 0 && (type->Width != BOX || type->Height != BOX))) {
		return(false);
	}

	shape.Width = type->Width;
	shape.Height = type->Height;
	shape.Parts.clear();
	int cells = 0;
	for (int y = 0; y < shape.Height; y++) {
		for (int x = 0; x < shape.Width; x++) {
			Shape::Part part;
			int const subtile = type->SubTile_Index(x, y);
			IsoTileRecord const * record = type->Is_Tile_Index_Valid(subtile, false) ? image->Fetch_Record_Pointer(subtile) : NULL;
			if (record != NULL) {
				part.Subtile = subtile;
				part.Level = record->Height;
				part.Ramp = (RampType)record->RampType;
				cells++;
			}
			shape.Parts.push_back(part);
		}
	}
	return(cells > 0);
}


bool Read_Peak_Shape(RMGPeaks::TileSpec const & spec, Shape & shape, IsometricTileType & out_tile)
{
	if (IsometricTileTypeClass::MountainSet == ISOTILE_INVALID || spec.Place < 1 || spec.Place > IsometricTileTypeClass::MountainCount) {
		return(false);
	}
	int const tile = (int)IsometricTileTypeClass::MountainSet + spec.Place - 1;
	if (tile < 0 || tile >= IsometricTileTypes.Count()) {
		return(false);
	}
	IsometricTileTypeClass * type = IsometricTileTypes[tile];
	if (type == NULL || (type->IsFileLoaded && type->Filename[0] == '\0')) {
		return(false);
	}
	if (!type->Load_Tile_Image() || type->Width != spec.Width || type->Height != spec.Height) {
		return(false);
	}
	IsoTileSet const * image = (IsoTileSet const *)type->Get_Image_Data();
	if (image == NULL) {
		return(false);
	}
	shape.Width = type->Width;
	shape.Height = type->Height;
	shape.Parts.clear();
	int cells = 0;
	for (int y = 0; y < shape.Height; y++) {
		for (int x = 0; x < shape.Width; x++) {
			Shape::Part part;
			int const subtile = type->SubTile_Index(x, y);
			IsoTileRecord const * record = type->Is_Tile_Index_Valid(subtile, false) ? image->Fetch_Record_Pointer(subtile) : NULL;
			if (record != NULL) {
				part.Subtile = subtile;
				part.Level = record->Height;
				part.Ramp = (RampType)record->RampType;
				part.IsRock = type->Land_Type(subtile) == LAND_ROCK;
				cells++;
			}
			shape.Parts.push_back(part);
		}
	}
	out_tile = (IsometricTileType)tile;
	return(cells > 0);
}


bool Is_Peak_Family_Available(RMGPeaks::Family family)
{
	RMGPeaks::FamilySpec const & spec = RMGPeaks::Spec_Of(family);
	if (spec.TileCount <= 0 || IsometricTileTypeClass::MountainSet == ISOTILE_INVALID) {
		return(false);
	}
	for (int i = 0; i < spec.TileCount; i++) {
		RMGPeaks::TileSpec const & t = spec.Tiles[i];
		if (t.Place < 1 || t.Place > IsometricTileTypeClass::MountainCount) {
			return(false);
		}
		int const tile = (int)IsometricTileTypeClass::MountainSet + t.Place - 1;
		if (tile < 0 || tile >= IsometricTileTypes.Count()) {
			return(false);
		}
		IsometricTileTypeClass * type = IsometricTileTypes[tile];
		if (type == NULL || (type->IsFileLoaded && type->Filename[0] == '\0')) {
			return(false);
		}
		if (!type->Load_Tile_Image() || type->Width != t.Width || type->Height != t.Height || type->Get_Image_Data() == NULL) {
			return(false);
		}
	}
	return(true);
}


bool Load_Peak_Family(RMGPeaks::Family family, std::vector<PeakTile> & out_tiles)
{
	out_tiles.clear();
	RMGPeaks::FamilySpec const & spec = RMGPeaks::Spec_Of(family);
	for (int i = 0; i < spec.TileCount; i++) {
		PeakTile pt;
		pt.Spec = spec.Tiles[i];
		if (!Read_Peak_Shape(pt.Spec, pt.TileShape, pt.Tile)) {
			out_tiles.clear();
			return(false);
		}
		out_tiles.push_back(std::move(pt));
	}
	return(!out_tiles.empty());
}


bool Is_Clear_Of_Cells(std::vector<Cell> const & cells, std::vector<Cell> const & list, int reach)
{
	for (Cell const & target : list) {
		for (Cell const & cell : cells) {
			if (std::max(abs(cell.X - target.X), abs(cell.Y - target.Y)) < reach) {
				return(false);
			}
		}
	}
	return(true);
}


bool Overlaps_Peak(Box const & box, int pad)
{
	for (Cell const & c : ActivePeak.Occupied) {
		if (c.X >= box.X - pad && c.X < box.X + box.Width + pad && c.Y >= box.Y - pad && c.Y < box.Y + box.Height + pad) {
			return(true);
		}
	}
	return(false);
}


bool Is_Bare_Ground(Cell const & cell);
bool Is_Clear_Of(Box const & box, std::vector<Cell> const & list, int reach);
void Lay_Cell(Cell const & at, IsometricTileType tile, int subtile, int height, RampType ramp);
void Lift(std::size_t from);
Range Boxes_By_Water(int region_id);
void Claim_Ground(Range const & boxes, int level);


void Lay_Peak_Part(PeakTile const & pt, int sx, int sy, int level)
{
	int const bx = sx + pt.Spec.X;
	int const by = sy + pt.Spec.Y;
	for (int y = 0; y < pt.TileShape.Height; y++) {
		for (int x = 0; x < pt.TileShape.Width; x++) {
			Shape::Part const & part = pt.TileShape.Parts[y * pt.TileShape.Width + x];
			if (part.Subtile < 0) {
				continue;
			}
			Cell const cell(bx + x, by + y);
			if (!My_In_Radar(cell)) {
				continue;
			}
			for (int hy = -2; hy <= 2; hy++) {
				for (int hx = -2; hx <= 2; hx++) {
					Cell const near_cell(cell.X + hx, cell.Y + hy);
					if (My_In_Radar(near_cell)) {
						MapRegionClass::Get_Cell_Data(near_cell).HillFlat = true;
					}
				}
			}
			Lay_Cell(cell, pt.Tile, part.Subtile, level + part.Level, part.Ramp);
			MapRegionClass::CellData::Set_Inviolate(cell);
		}
	}
	Tallied.Boxes++;
}


void Plan_Peak_Massif(void)
{
	ActivePeak.Planned = false;
	ActivePeak.Placed = false;
	ActivePeak.Tiles.clear();
	ActivePeak.Occupied.clear();
	ActivePeak.Closed.clear();
	if (ActivePeak.Family == RMGPeaks::Family::NONE || Map.LocalRect.Y < RMGPeaks::TOP_MARGIN) {
		return;
	}
	if (!Load_Peak_Family(ActivePeak.Family, ActivePeak.Tiles)) {
		ActivePeak.Family = RMGPeaks::Family::NONE;
		return;
	}

	int rel_min_col = INT_MAX;
	int rel_max_col = INT_MIN;
	for (PeakTile const & pt : ActivePeak.Tiles) {
		for (int y = 0; y < pt.TileShape.Height; y++) {
			for (int x = 0; x < pt.TileShape.Width; x++) {
				if (pt.TileShape.Parts[y * pt.TileShape.Width + x].Subtile < 0) {
					continue;
				}
				int const rx = pt.Spec.X + x;
				int const ry = pt.Spec.Y + y;
				rel_min_col = std::min(rel_min_col, rx - ry);
				rel_max_col = std::max(rel_max_col, rx - ry);
			}
		}
	}
	MapBounds::CellArea const area = RMG_Playable_Cells();
	if (rel_min_col > rel_max_col) {
		return;
	}
	int const min_summit_col = area.FirstColumn - rel_min_col;
	int const max_summit_col = area.LastColumn - rel_max_col;
	if (min_summit_col > max_summit_col) {
		return;
	}

	int const base_level = RandomMapGen.CellHeight;
	int const base_sum = RMGPeaks::Summit_Sum(area, base_level);
	int first_col = min_summit_col;
	if (((base_sum ^ first_col) & 1) != 0) {
		first_col++;
	}
	std::vector<int> cols;
	for (int c = first_col; c <= max_summit_col; c += 2) {
		cols.push_back(c);
	}
	if (cols.empty()) {
		return;
	}

	Random2Class place_stream(RMG_Terrain_Seed() ^ RMGPeaks::RNG_SALT ^ 0x504C4143u);
	for (int i = (int)cols.size() - 1; i > 0; i--) {
		std::swap(cols[i], cols[place_stream(0, i)]);
	}
	Range const wet_boxes = Boxes_By_Water(0);

	auto scan_site = [&](int sx, int sy, int & out_level, std::vector<Cell> & out_occupied, std::vector<Cell> & out_closed) -> bool {
		out_occupied.clear();
		out_closed.clear();
		out_level = -1;
		for (PeakTile const & pt : ActivePeak.Tiles) {
			for (int y = 0; y < pt.TileShape.Height; y++) {
				for (int x = 0; x < pt.TileShape.Width; x++) {
					Shape::Part const & part = pt.TileShape.Parts[y * pt.TileShape.Width + x];
					if (part.Subtile < 0) {
						continue;
					}
					Cell const cell(sx + pt.Spec.X + x, sy + pt.Spec.Y + y);
					if (!My_In_Radar(cell) || !Is_Bare_Ground(cell)) {
						return(false);
					}
					int const c = cell.X - cell.Y;
					if (c < area.FirstColumn || c > area.LastColumn) {
						return(false);
					}
					if (out_level < 0) {
						out_level = Map[cell].Height;
					} else if (Map[cell].Height != out_level) {
						return(false);
					}
					out_occupied.push_back(cell);
					if (part.IsRock) {
						out_closed.push_back(cell);
					}
				}
			}
		}
		return(out_level >= 0 && !out_occupied.empty());
	};

	std::vector<Cell> occupied;
	std::vector<Cell> closed;
	for (int col : cols) {
		int sx = 0;
		int sy = 0;
		int level = -1;
		RMGPeaks::Summit_Cell(area, base_level, col, sx, sy);
		if (!scan_site(sx, sy, level, occupied, closed) || !RMGPeaks::Fits_Height(ActivePeak.MaxHeight, level)) {
			continue;
		}
		if (level != base_level) {
			RMGPeaks::Summit_Cell(area, level, col, sx, sy);
			int check_level = -1;
			if (!scan_site(sx, sy, check_level, occupied, closed) || check_level != level) {
				continue;
			}
		}
		RMGEdge::Past const summit_past = RMGEdge::Past_Of(area, sx, sy, level);
		if (summit_past.Above != RMGPeaks::EDGE_ROW || !summit_past.Is_Outside()) {
			continue;
		}
		bool const clear_of_wet = std::all_of(wet_boxes.begin(), wet_boxes.end(), [&](Box const & wet) {
			return(Is_Clear_Of(wet, occupied, RMGPeaks::WAY_DISTANCE));
		});
		if (!clear_of_wet) {
			continue;
		}

		ActivePeak.SummitCol = sx - sy;
		ActivePeak.SummitSum = sx + sy;
		ActivePeak.Level = level;
		ActivePeak.Occupied = std::move(occupied);
		ActivePeak.Closed = std::move(closed);
		ActivePeak.Planned = true;

		Range peak_boxes;
		for (PeakTile const & pt : ActivePeak.Tiles) {
			Box box;
			box.X = sx + pt.Spec.X;
			box.Y = sy + pt.Spec.Y;
			box.Width = pt.Spec.Width;
			box.Height = pt.Spec.Height;
			peak_boxes.push_back(box);
		}
		Claim_Ground(peak_boxes, level);
		return;
	}
}


void Raise_Peak_Massif(std::vector<Cell> const & fields)
{
	if (!ActivePeak.Planned || !RMGPeaks::Fits_Height(ActivePeak.MaxHeight, ActivePeak.Level)) {
		return;
	}
	for (Cell const & cell : ActivePeak.Occupied) {
		if (!My_In_Radar(cell) || !Is_Bare_Ground(cell) || Map[cell].Height != ActivePeak.Level) {
			ActivePeak.Planned = false;
			return;
		}
	}
	if (!Is_Clear_Of_Cells(ActivePeak.Closed, Start_Cells(), RMGPeaks::START_DISTANCE)
		|| !Is_Clear_Of_Cells(ActivePeak.Closed, fields, RMGPeaks::FIELD_DISTANCE)) {
		ActivePeak.Planned = false;
		return;
	}
	for (Box const & wet : Boxes_By_Water(0)) {
		if (!Is_Clear_Of(wet, ActivePeak.Closed, RMGPeaks::WAY_DISTANCE)) {
			ActivePeak.Planned = false;
			return;
		}
	}

	int const joined_before = RMG_Joined_Starts();
	std::size_t const peak_from = Laid.size();
	int const sx = (ActivePeak.SummitSum + ActivePeak.SummitCol) / 2;
	int const sy = (ActivePeak.SummitSum - ActivePeak.SummitCol) / 2;
	for (PeakTile const & pt : ActivePeak.Tiles) {
		Lay_Peak_Part(pt, sx, sy, ActivePeak.Level);
	}
	if (RMG_Joined_Starts() < joined_before) {
		Lift(peak_from);
		ActivePeak.Planned = false;
		ActivePeak.Placed = false;
		return;
	}
	ActivePeak.Placed = true;
}


// Is the cell kept for something else? All the land beyond the edge is kept from the other passes, but not from the mountains.
bool Is_Kept(Cell const & cell)
{
	return(!MapRegionClass::CellData::Is_Not_Inviolate(cell) && !RMG_Is_Beyond_Edge(cell));
}


// Could a mountain stand on this cell?
bool Is_Bare_Ground(Cell const & cell)
{
	CellClass const & ground = Map[cell];
	return(ground.Is_Tile_Clear() && ground.Ramp == RAMP_NONE && ground.Overlay == OVERLAY_NONE && ground.Cell_Occupier() == NULL
		&& !ground.IsUnderBridge && !ground.IsBridgeDeck && !Is_Kept(cell));
}


// How far a cell lies from the nearest edge of the visible map, and is that edge the top or the bottom one?
int Rim_Distance(Cell const & cell, bool & is_across)
{
	int const column = cell.X - cell.Y + Map.PlayRect.Width - 1 - 2 * Map.LocalRect.X;
	int const row = cell.X + cell.Y - Map.PlayRect.Width - 1 - 2 * Map.LocalRect.Y - Map[cell].Height;
	int const to_side = std::min(column, 2 * RandomMapGen.LocalWidth - column);
	int const to_end = std::min(row, 2 * RandomMapGen.LocalHeight - row);
	is_across = to_end < to_side;
	return(std::min(to_side, to_end));
}


// The surroundings a mountain has to respect.
struct Site
{
	std::vector<Cell> Starts;
	std::vector<Cell> Fields;
	int Level = -1;				// the level of the range being drawn, -1 before its first box
};


bool Is_Clear_Of(Box const & box, std::vector<Cell> const & list, int reach)
{
	for (Cell const & cell : list) {
		int const dx = std::max({box.X - cell.X, cell.X - (box.X + box.Width - 1), 0});
		int const dy = std::max({box.Y - cell.Y, cell.Y - (box.Y + box.Height - 1), 0});
		if (std::max(dx, dy) < reach) {
			return(false);
		}
	}
	return(true);
}


/*
 * May a box stand here? Its ground and one cell round it must be bare and on one level. What lies past the edge of
 * the map does not count.
 */
Fit Find_Fit(Box const & box, Site const & site, bool is_range)
{
	int level = site.Level;
	bool is_seen = false;
	for (int y = box.Y - 1; y <= box.Y + box.Height; y++) {
		for (int x = box.X - 1; x <= box.X + box.Width; x++) {
			Cell const cell(x, y);
			if (!My_In_Radar(cell)) {
				continue;
			}
			if (!Is_Bare_Ground(cell) || (is_range && Spoken[Index(cell)])) {
				return(Fit::NO);
			}
			if (level < 0) {
				level = Map[cell].Height;
			}
			if (Map[cell].Height != level) {
				return(Fit::NO);
			}
			is_seen = is_seen || (x >= box.X && y >= box.Y && x < box.X + box.Width && y < box.Y + box.Height);
		}
	}
	if (!is_seen) {
		return(Fit::OUTSIDE);
	}
	return(Is_Clear_Of(box, site.Starts, START_REACH) && Is_Clear_Of(box, site.Fields, FIELD_REACH) ? Fit::YES : Fit::NO);
}


int Level_Of(Box const & box)
{
	for (int y = box.Y; y < box.Y + box.Height; y++) {
		for (int x = box.X; x < box.X + box.Width; x++) {
			if (My_In_Radar(Cell(x, y))) {
				return(Map[Cell(x, y)].Height);
			}
		}
	}
	return(0);
}


// The copies of a range on a symmetric map, itself first. The sides of its boxes turn with them.
std::vector<Range> Find_Copies(Range const & range)
{
	std::vector<Range> copies;
	RMGSymmetry::Mode const mode = Symmetry();
	for (int copy = 0; copy < RMGSymmetry::Copy_Count(mode); copy++) {
		Range turned = range;
		for (Box & box : turned) {
			RMGSymmetry::Point const at = RMGSymmetry::Transform_Footprint({box.X, box.Y}, box.Width, box.Height, Symmetry_Sum(), mode, copy);
			box.X = at.X;
			box.Y = at.Y;
			for (Sides * sides : {&box.Joints, &box.Out, &box.Water}) {
				*sides = copy >= 2 ? Swapped(*sides) : *sides;
				*sides = (copy & 1) != 0 ? Opposite(*sides) : *sides;
			}
		}
		copies.push_back(turned);
	}
	return(copies);
}


// The copies of a chain by the water, itself first. Each is seen from its own foot.
std::vector<WetChain> Find_Copies(WetChain const & chain)
{
	std::vector<WetChain> copies;
	RMGSymmetry::Mode const mode = Symmetry();
	for (int copy = 0; copy < RMGSymmetry::Copy_Count(mode); copy++) {
		RMGSymmetry::Point const at = RMGSymmetry::Transform_Footprint({chain.View.X, chain.View.Y}, BOX, BOX, Symmetry_Sum(), mode, copy);
		copies.push_back(Turned(chain, Point{at.X, at.Y}, copy));
	}
	return(copies);
}


int Gap(Box const & a, Box const & b)
{
	int const dx = std::max({a.X - (b.X + b.Width), b.X - (a.X + a.Width), 0});
	int const dy = std::max({a.Y - (b.Y + b.Height), b.Y - (a.Y + a.Height), 0});
	return(std::max(dx, dy));
}


int Gap(Range const & a, Range const & b)
{
	int gap = 1000;
	for (Box const & box : a) {
		for (Box const & other : b) {
			gap = std::min(gap, Gap(box, other));
		}
	}
	return(gap);
}


bool Are_Apart(std::vector<Range> const & ranges, int room = PASS_WIDTH)
{
	for (std::size_t i = 0; i < ranges.size(); i++) {
		for (std::size_t k = i + 1; k < ranges.size(); k++) {
			if (Gap(ranges[i], ranges[k]) < room) {
				return(false);
			}
		}
	}
	return(true);
}


/*
 * Do the copies of a range stand as well as it does, with room between them? A range that runs towards its own copy
 * makes a pass with it.
 */
bool Are_Copies_Fit(std::vector<Range> const & copies, Site const & site)
{
	for (std::size_t i = 1; i < copies.size(); i++) {
		Site place = site;
		place.Level = -1;
		for (Box const & box : copies[i]) {
			if (Find_Fit(box, place, true) != Fit::YES) {
				return(false);
			}
			place.Level = Level_Of(box);
		}
	}
	return(Are_Apart(copies));
}


void Speak_For(Range const & range, int margin)
{
	for (Box const & box : range) {
		for (int y = box.Y - margin; y < box.Y + box.Height + margin; y++) {
			for (int x = box.X - margin; x < box.X + box.Width + margin; x++) {
				if (My_In_Radar(Cell(x, y))) {
					Spoken[Index(Cell(x, y))] = 1;
				}
			}
		}
	}
}


// How many cells of a range lie on the visible map.
int Seen_Cells(Range const & range)
{
	int cells = 0;
	for (Box const & box : range) {
		for (int y = box.Y; y < box.Y + box.Height; y++) {
			for (int x = box.X; x < box.X + box.Width; x++) {
				cells += (My_In_Radar(Cell(x, y)) && Map.In_Local_Radar(Cell(x, y))) ? 1 : 0;
			}
		}
	}
	return(cells);
}


int Lie_Of(Box const & box, bool & is_across)
{
	return(Rim_Distance(Cell(box.X + box.Width / 2, box.Y + box.Height / 2), is_across));
}


Range Draw_On_Ground(Course const & course, Site site)
{
	auto fits = [&site](int x, int y) {
		Box box;
		box.X = x;
		box.Y = y;
		Fit const fit = Find_Fit(box, site, true);
		if (fit == Fit::YES && site.Level < 0) {
			site.Level = Level_Of(box);
		}
		return(fit);
	};
	return(Draw_Course(Usable, course, fits, Roll));
}


/*
 * Finds a range along the edge of the map, or one that comes in from it. Out of many courses the one is taken that is
 * long, keeps to the edge and lies away from the ranges there are.
 */
Range Find_Rim_Range(std::vector<Cell> const & anchors, std::vector<Range> const & ranges, Site const & site, int wanted)
{
	int const TRIES = 60;

	Range best;
	int best_score = 0;
	bool const is_coming_in = Roll(0, 3) == 0;
	for (int tries = 0; tries < TRIES && !anchors.empty(); tries++) {
		Cell const at = anchors[Roll(0, (int)anchors.size() - 1)];
		bool is_across = false;
		Rim_Distance(at + Cell(BOX / 2, BOX / 2), is_across);

		// The top and the bottom edge run towards east and north, the two others towards east and south.
		Course course;
		course.X = at.X;
		course.Y = at.Y;
		course.Along = EAST;
		course.Aside = is_across != is_coming_in ? NORTH : SOUTH;
		course.Wanted = wanted;
		Range const range = Draw_On_Ground(course, site);
		if (range.empty() || !Are_Copies_Fit(Find_Copies(range), site)) {
			continue;
		}

		int score = 100 * Seen_Cells(range) / (BOX * BOX);
		int far_off = 0;
		int nearest = 40;
		for (Box const & box : range) {
			score += box.Out != 0 ? 40 : 0;
			far_off += std::max(Lie_Of(box, is_across), 0);
		}
		for (Range const & other : ranges) {
			nearest = std::min(nearest, Gap(range, other));
		}
		score += 4 * nearest - (is_coming_in ? 0 : 6 * far_off / (int)range.size());
		if (best.empty() || score > best_score) {
			best = range;
			best_score = score;
		}
	}
	return(best);
}


// Two starts with no third one between them.
struct Pair
{
	Cell A;
	Cell B;
};

std::vector<Pair> Find_Neighbours(std::vector<Cell> const & starts)
{
	std::vector<Pair> pairs;
	for (std::size_t a = 0; a < starts.size(); a++) {
		for (std::size_t b = a + 1; b < starts.size(); b++) {
			Cell const & from = starts[a];
			Cell const & to = starts[b];
			int const dx = to.X - from.X;
			int const dy = to.Y - from.Y;
			bool is_free = std::max(abs(dx), abs(dy)) >= 2 * START_REACH + BOX;
			for (std::size_t c = 0; c < starts.size() && is_free; c++) {
				int const mx = 2 * starts[c].X - from.X - to.X;
				int const my = 2 * starts[c].Y - from.Y - to.Y;
				is_free = c == a || c == b || mx * mx + my * my >= dx * dx + dy * dy;
			}
			if (is_free) {
				pairs.push_back(Pair{from, to});
			}
		}
	}
	return(pairs);
}


struct PassRanges
{
	std::vector<Range> Halves;
	Cell Middle;
	int Boxes = 0;
};

/*
 * Finds a range between two neighbouring starts: two halves with a pass between them. Between a start and its own
 * copy one half is enough, since its copy is the other.
 */
PassRanges Find_Pass(std::vector<Pair> const & pairs, Site const & site, int wanted)
{
	int const TRIES = 60;

	PassRanges best;
	for (int tries = 0; tries < TRIES && !pairs.empty(); tries++) {
		Pair const & pair = pairs[Roll(0, (int)pairs.size() - 1)];
		int const dx = pair.B.X - pair.A.X;
		int const dy = pair.B.Y - pair.A.Y;
		int const sum = Symmetry_Sum();
		bool const is_twin = Symmetry() != RMGSymmetry::Mode::None && pair.A.X + pair.B.X == sum && pair.A.Y + pair.B.Y == sum;

		int const shift_y = is_twin ? 0 : Roll(-5, 5);
		int const shift_x = is_twin ? 0 : Roll(-5, 5);
		Cell const middle((pair.A.X + pair.B.X) / 2 + shift_x, (pair.A.Y + pair.B.Y) / 2 + shift_y);
		int const half_gap = Roll(4, 6);

		// Across the line between the two: straight where that runs along the cells, else aslant.
		Course course;
		course.IsOneWay = true;
		course.Wanted = std::max(2, wanted / 2 + 1);
		bool const is_slanting = abs(dx) < 2 * abs(dy) && abs(dy) < 2 * abs(dx);
		if (is_slanting) {
			course.Along = EAST;
			course.Aside = (dx > 0) == (dy > 0) ? NORTH : SOUTH;
		} else {
			course.Along = abs(dx) > abs(dy) ? SOUTH : EAST;
			course.Aside = course.Along == SOUTH ? (Roll(0, 1) ? EAST : WEST) : (Roll(0, 1) ? NORTH : SOUTH);
			course.Turning = 20;
		}

		PassRanges found;
		found.Middle = middle;
		std::vector<Range> all;
		for (int half = 0; half < (is_twin ? 1 : 2); half++) {
			Course one = course;
			one.Along = half == 0 ? course.Along : Opposite(course.Along);
			one.Aside = half == 0 ? course.Aside : Opposite(course.Aside);
			auto place = [&](int step) { return(step > 0 ? half_gap : step < 0 ? -half_gap - BOX : -BOX / 2); };
			one.X = middle.X + place(Step_X(one.Along) + (is_slanting ? Step_X(one.Aside) : 0));
			one.Y = middle.Y + place(Step_Y(one.Along) + (is_slanting ? Step_Y(one.Aside) : 0));
			Range const range = Draw_On_Ground(one, site);
			std::vector<Range> const copies = Find_Copies(range);
			if (!range.empty() && Are_Copies_Fit(copies, site)) {
				found.Boxes += (int)range.size();
				found.Halves.push_back(range);
				all.insert(all.end(), copies.begin(), copies.end());
			}
		}
		if (found.Boxes > best.Boxes && Are_Apart(all)) {
			best = found;
		}
	}
	return(best);
}


// Lets another range branch off, where the table has a block for that and the copies have room as well.
void Add_Spur(Range & range, Site const & site)
{
	std::vector<Box> places;
	for (Box const & box : range) {
		for (Sides side = WEST; side <= SOUTH; side <<= 1) {
			if (Is_Straight(box.Joints) && box.Out == 0 && (box.Joints & side) == 0 && Has(Usable, Bit(Kind::SPUR), box.Joints | side, 0)
				&& Has(Usable, Bit(Kind::END), Opposite(side), 0)) {
				Box branch;
				branch.X = box.X + Step_X(side) * BOX;
				branch.Y = box.Y + Step_Y(side) * BOX;
				branch.Joints = Opposite(side);
				bool is_apart = Find_Fit(branch, site, true) == Fit::YES;
				for (Box const & other : range) {
					is_apart = is_apart && ((other.X == box.X && other.Y == box.Y) || Gap(branch, other) >= 1 || (other.X != branch.X && other.Y != branch.Y));
				}
				if (is_apart) {
					places.push_back(branch);
				}
			}
		}
	}
	if (places.empty()) {
		return;
	}
	Box const branch = places[Roll(0, (int)places.size() - 1)];
	Range spurred = range;
	spurred[Neighbour(spurred, branch, branch.Joints)].Joints |= Opposite(branch.Joints);
	spurred.push_back(branch);
	std::vector<Range> const copies = Find_Copies(spurred);
	if (Are_Copies_Fit(copies, site) && std::all_of(copies.begin(), copies.end(), [](Range const & copy) { return(Is_Known(Usable, copy, DRY_RANGE)); })) {
		range = spurred;
	}
}


void Lay_Cell(Cell const & at, IsometricTileType tile, int subtile, int height, RampType ramp)
{
	CellClass & ground = Map[at];
	Laid.push_back(LaidCell{at, ground.ITType, ground.SubTile, ground.Height, ground.Ramp, tile, subtile, height});
	ground.ITType = tile;
	ground.SubTile = subtile;
	ground.Height = height;
	ground.Ramp = ramp;
	ground.Recalc_Attributes();
}


void Lay_Box(Box const & box, int level)
{
	Shape const & shape = Shapes[box.Block];
	IsometricTileType const tile = (IsometricTileType)(IsometricTileTypeClass::MountainSet + Usable[box.Block].Place - 1);
	for (int y = -2; y < shape.Height + 2; y++) {
		for (int x = -2; x < shape.Width + 2; x++) {
			Cell const cell(box.X + x, box.Y + y);
			if (!My_In_Radar(cell)) {
				continue;
			}

			// The hills begin some way off.
			MapRegionClass::Get_Cell_Data(cell).HillFlat = true;
			if (x < 0 || y < 0 || x >= shape.Width || y >= shape.Height) {
				continue;
			}
			Shape::Part const & part = shape.Parts[y * shape.Width + x];
			if (part.Subtile >= 0) {
				Lay_Cell(cell, tile, part.Subtile, level + part.Level, part.Ramp);
				MapRegionClass::CellData::Set_Inviolate(cell);
			} else if (Usable[box.Block].What != Kind::STACK && Map[cell].Is_Tile_Shore()) {
				// The rest of a shore piece that reaches in under the block.
				Lay_Cell(cell, ISOTILE_CLEAR, 0, level, RAMP_NONE);
			}
		}
	}
	Tallied.Boxes++;
}


// Puts back what the blocks laid from there on have covered.
void Lift(std::size_t from)
{
	while (Laid.size() > from) {
		LaidCell const & old = Laid.back();
		CellClass & ground = Map[old.At];
		ground.ITType = old.OldTile;
		ground.SubTile = old.OldSubtile;
		ground.Height = old.OldHeight;
		ground.Ramp = (RampType)old.OldRamp;
		ground.Recalc_Attributes();
		MapRegionClass::CellData::Clear_Inviolate(old.At);
		Laid.pop_back();
	}
}


// Picks a block without joints of these kinds, no larger than that. -1 without one.
int Pick_Stand(unsigned kinds, int largest)
{
	int total = 0;
	auto fits = [&](std::size_t line) {
		return((Bit(Usable[line].What) & kinds) != 0 && Usable[line].Joints == 0 && std::max(Shapes[line].Width, Shapes[line].Height) <= largest
			&& (Symmetry() != RMGSymmetry::Mode::FourWay || Shapes[line].Width == Shapes[line].Height));
	};
	for (std::size_t line = 0; line < Usable.size(); line++) {
		total += fits(line) ? Usable[line].Weight : 0;
	}
	if (total <= 0) {
		return(-1);
	}
	int pick = Roll(0, total - 1);
	for (std::size_t line = 0; line < Usable.size(); line++) {
		if (fits(line)) {
			pick -= Usable[line].Weight;
			if (pick < 0) {
				return((int)line);
			}
		}
	}
	return(-1);
}


/*
 * Lays a block that stands by itself, and its copies. It must not close a way; the whole of it counts, since units
 * find no way through its gaps.
 */
bool Lay_Stand(int line, Cell const & at, Site const & site, bool is_passable)
{
	Shape const & shape = Shapes[line];
	Places const places = Find_Places(at, shape.Width, shape.Height);
	if (!Are_Places_Apart(places, shape.Width + 2, shape.Height + 2)) {
		return(false);
	}

	Piece piece;
	piece.Width = shape.Width;
	piece.Height = shape.Height;
	for (Shape::Part const & part : shape.Parts) {
		piece.Ground.push_back(part.Subtile >= 0 ? LAND_ROCK : LAND_NONE);
	}
	Box box;
	box.Width = shape.Width;
	box.Height = shape.Height;
	box.Block = line;
	for (int i = 0; i < places.Count; i++) {
		box.X = places.At[i].X;
		box.Y = places.At[i].Y;
		if (Find_Fit(box, site, false) != Fit::YES || (!is_passable && !Is_Way_Left(places.At[i], piece, true))) {
			return(false);
		}
	}
	Steps.push_back(Laid.size());
	for (int i = 0; i < places.Count; i++) {
		box.X = places.At[i].X;
		box.Y = places.At[i].Y;
		Lay_Box(box, Level_Of(box));
	}
	return(true);
}


// Sets smaller rocks round a place, as they lie at the foot of a mountain.
void Lay_Foothills(Box const & box, int count, Site const & site)
{
	int const TRIES = 12;
	int const FAR_OFF = 3;

	for (int n = 0; n < count; n++) {
		int const line = Pick_Stand(Bit(Kind::CRAG) | Bit(Kind::NEEDLE) | Bit(Kind::MASSIF), n == 0 ? 7 : 5);
		if (line < 0) {
			return;
		}
		Shape const & shape = Shapes[line];
		for (int tries = 0; tries < TRIES; tries++) {
			int const x = Roll(box.X - shape.Width - FAR_OFF, box.X + box.Width + FAR_OFF);
			int const y = Roll(box.Y - shape.Height - FAR_OFF, box.Y + box.Height + FAR_OFF);
			if (Lay_Stand(line, Cell(x, y), site, false)) {
				Tallied.Stands++;
				break;
			}
		}
	}
}


// Is a neighbour of a box overgrown already?
bool Is_By_Special_Block(Range const & range, Box const & box)
{
	for (Sides side = WEST; side <= SOUTH; side <<= 1) {
		int const at = (box.Joints & side) != 0 ? Neighbour(range, box, side) : -1;
		if (at >= 0 && range[at].Block >= 0) {
			return(true);
		}
	}
	return(false);
}


/*
 * Gives a few straight pieces of the ranges a block with crystals or liquid Tiberium. One block in eight at most, no two
 * side by side, and none near a start.
 */
void Choose_Special_Blocks(std::vector<Range> & ranges, int copies, Site const & site)
{
	struct Place
	{
		Range * Of;
		int Number;
	};

	int boxes = 0;
	std::vector<Place> places;
	for (std::size_t r = 0; r < ranges.size(); r += copies) {
		for (int i = 0; i < (int)ranges[r].size(); i++) {
			Box const & box = ranges[r][i];
			boxes++;
			if (Is_Straight(box.Joints) && box.Out == 0 && Has(Usable, Bit(Kind::TAKEN) | Bit(Kind::SPRING), box.Joints, 0)
				&& Is_Clear_Of(box, site.Starts, CRYSTAL_REACH)) {
				places.push_back(Place{&ranges[r], i});
			}
		}
	}
	for (int wanted = std::min(boxes / 8, 4); wanted > 0 && !places.empty(); ) {
		int const pick = Roll(0, (int)places.size() - 1);
		Range const & range = *places[pick].Of;
		Box & box = (*places[pick].Of)[places[pick].Number];
		places.erase(places.begin() + pick);
		if (Is_By_Special_Block(range, box)) {
			continue;
		}

		auto weight = [&](Block const & block) {
			return((block.What == Kind::TAKEN || block.What == Kind::SPRING) && block.Joints == box.Joints ? block.Weight : 0);
		};
		int total = 0;
		for (Block const & block : Usable) {
			total += weight(block);
		}
		int draw = Roll(0, total - 1);
		for (std::size_t line = 0; line < Usable.size() && draw >= 0; line++) {
			if (weight(Usable[line]) > 0) {
				draw -= weight(Usable[line]);
				box.Block = (int)line;
			}
		}
		Overgrown.push_back(box);
		Tallied.Special++;
		wanted--;
	}
}


/*
 * Sets an overgrown outcrop, one on a map, right before an overgrown block, where its crystals will grow. Great crystals
 * belong to the mountains: none stands by itself.
 */
void Lay_Outcrop(Site const & site)
{
	int const TRIES = 40;

	int const line = Pick_Stand(Bit(Kind::TAKEN), BOX);
	for (int tries = 0; tries < TRIES && line >= 0 && !Overgrown.empty(); tries++) {
		Box const & block = Overgrown[Roll(0, (int)Overgrown.size() - 1)];
		int const along = Roll(0, BOX - Shapes[line].Width);
		int const out = Roll(1, 2);
		Cell const at = block.Joints == ALONG_X ? Cell(block.X + along, block.Y + BOX + out) : Cell(block.X + BOX + out, block.Y + along);
		Box box;
		box.X = at.X;
		box.Y = at.Y;
		box.Width = Shapes[line].Width;
		box.Height = Shapes[line].Height;
		if (Is_Clear_Of(box, site.Starts, CRYSTAL_REACH) && Lay_Stand(line, at, site, false)) {
			Tallied.Outcrops++;
			return;
		}
	}
}


// A symmetric map loses a box in all of its copies or in none.
void Match_Copies(std::vector<Range> & ranges, int copies)
{
	for (bool is_changed = copies > 1; is_changed; ) {
		is_changed = false;
		for (std::size_t n = 0; n < ranges.size() * copies && !is_changed; n++) {
			std::size_t const at = n / copies;
			std::size_t const twin = at ^ (n % copies);
			Range const turned = Find_Copies(ranges[twin])[n % copies];
			for (int i = 0; i < (int)ranges[at].size() && !is_changed; i++) {
				Box const & box = ranges[at][i];
				if (std::none_of(turned.begin(), turned.end(), [&](Box const & other) { return(other.X == box.X && other.Y == box.Y); })) {
					std::size_t const before = ranges[at].size();
					Take_Out(ranges[at], i);
					Tallied.Removed += (int)(before - ranges[at].size());
					is_changed = true;
				}
			}
		}
	}
}


// Can a ship go here?
bool Is_Open_Water(Cell const & cell)
{
	CellClass const & water = Map[cell];
	WaterBodyType const body = MapRegionClass::Get_Cell_Data(cell).WaterBody;
	return((body == WATER_BODY_SEA || body == WATER_BODY_LAKE) && water.Is_Tile_Water()
		&& water.Overlay == OVERLAY_NONE && !water.Is_Bridge_Here() && !water.WasUnderBridge
		&& !water.IsUnderBridge && !water.IsBridgeDeck && water.Cell_Occupier() == nullptr
		&& MapRegionClass::CellData::Is_Not_Inviolate(cell));
}


bool Is_Ship_Way(Cell const & cell)
{
	return(Map.In_Local_Radar(cell) && Is_Open_Water(cell));
}


/*
 * Lays a rock into open water, and its copies: three cells from any shore and never where it would close a way for
 * ships.
 */
bool Lay_Stack(int line, Cell const & at)
{
	int const SHORE_REACH = 3;
	int const MARGIN = 5;
	if (!Is_Ship_Way(at)) return false;

	Shape const & shape = Shapes[line];
	Places const places = Find_Places(at, shape.Width, shape.Height);
	if (!Are_Places_Apart(places, shape.Width + 2, shape.Height + 2)) {
		return(false);
	}
	for (int i = 0; i < places.Count; i++) {
		RMGCoast::WayWindow window(shape.Width + 2 * MARGIN, shape.Height + 2 * MARGIN);
		for (int y = -MARGIN; y < shape.Height + MARGIN; y++) {
			for (int x = -MARGIN; x < shape.Width + MARGIN; x++) {
				Cell const cell = places.At[i] + Cell(x, y);
				bool const is_near = x >= -SHORE_REACH && y >= -SHORE_REACH && x < shape.Width + SHORE_REACH && y < shape.Height + SHORE_REACH;
				if (!Is_Ship_Way(cell) || Map[cell].Height != Map[at].Height) {
					if (is_near) {
						return(false);
					}
					continue;
				}
				if (x >= 0 && y >= 0 && x < shape.Width && y < shape.Height) {
					window.Set_Closing(x + MARGIN, y + MARGIN);
				} else {
					window.Set_Open(x + MARGIN, y + MARGIN);
				}
			}
		}
		if (!window.Is_Way_Left()) {
			return(false);
		}
	}
	Box box;
	box.Width = shape.Width;
	box.Height = shape.Height;
	box.Block = line;
	Steps.push_back(Laid.size());
	for (int i = 0; i < places.Count; i++) {
		box.X = places.At[i].X;
		box.Y = places.At[i].Y;
		Lay_Box(box, Level_Of(box));
	}
	return(true);
}


// Sets rocks into the sea and the lakes, one to three together.
void Lay_Stacks(int copies)
{
	int const TRIES = 40;
	int const WATER_FOR_ONE = 500;		// Cells of water a group needs,
	int const MOST = 5;					// and how many a map has at most.

	std::vector<Cell> water;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		if (Is_Ship_Way(cptr->CellID) && Is_Own_Half(cptr->CellID)) {
			water.push_back(cptr->CellID);
		}
	}
	int const wanted = std::min((int)water.size() / WATER_FOR_ONE, std::max(1, MOST / copies));
	int groups = 0;
	for (int tries = 0; tries < TRIES && groups < wanted; tries++) {
		Cell const at = water[Roll(0, (int)water.size() - 1)];
		int const count = Roll(1, 3);
		int laid = 0;
		for (int n = 0; n < count * 3 && laid < count; n++) {
			int const line = Pick_Stand(Bit(Kind::STACK), laid == 0 ? BOX : 4);
			if (line < 0) {
				return;
			}
			int const y = laid == 0 ? 0 : Roll(-5, 6);
			int const x = laid == 0 ? 0 : Roll(-5, 6);
			if (Lay_Stack(line, at + Cell(x, y))) {
				laid++;
				Tallied.Stacks++;
			} else if (laid == 0) {
				break;
			}
		}
		groups += laid > 0 ? 1 : 0;
	}
}


// Every start and every Tiberium field must be reached afterwards that was reached before.
std::vector<Link> Find_Links(Site const & site)
{
	std::vector<Link> links;
	auto add = [&links](Cell const & from, Cell const & to) {
		links.push_back(Link{{from.X, from.Y}, {to.X, to.Y}});
	};
	for (std::size_t i = 1; i < site.Starts.size(); i++) {
		add(site.Starts[0], site.Starts[i]);
	}
	for (Cell const & field : site.Fields) {
		auto far_off = [&](Cell const & start) {
			return((field.X - start.X) * (field.X - start.X) + (field.Y - start.Y) * (field.Y - start.Y));
		};
		auto const nearest = std::min_element(site.Starts.begin(), site.Starts.end(), [&](Cell const & a, Cell const & b) { return(far_off(a) < far_off(b)); });
		if (nearest != site.Starts.end()) {
			add(*nearest, field);
		}
	}
	return(links);
}


Ways Find_Ways(void)
{
	Ways ways(MapCellStride, MapCellStride);
	for (int y = 0; y < MapCellStride; y++) {
		for (int x = 0; x < MapCellStride; x++) {
			if (Is_Way(Cell(x, y))) {
				ways.Set_Open(x, y, Map[Cell(x, y)].Height);
			}
		}
	}
	return(ways);
}


Cell At(Point const & point)
{
	return(Cell(point.X, point.Y));
}


// Has the table all the blocks of a chain by the water?
bool Can_Build(WetChain const & chain)
{
	Range range = Boxes_Of(chain);
	if (chain.What == Foothold::FALL) {
		if (!Has(Usable, Bit(Kind::FALL), range[chain.Behind].Joints, range[chain.Behind].Water)) {
			return(false);
		}
		range.erase(range.begin() + chain.Behind);
	}
	return(Is_Known(Usable, range, WET_RANGE));
}


/*
 * How many cells have to change to suit a chain by the water? -1 when it cannot be had: past the edge of the map, on
 * ground of other water, over a river, or where something has to be so already.
 */
int Cost_Of(Shoreline const & shore, int region_id)
{
	int cost = 0;
	for (Wish const & wish : shore.Wishes) {
		Cell const cell = At(wish.At);
		if (!My_In_Radar(cell)) {
			return(-1);
		}
		MapRegionClass::CellData const & data = MapRegionClass::Get_Cell_Data(cell);
		bool const is_water = data.RegionID == region_id;
		if (!is_water && (data.RegionID != 0 || !Map[cell].Is_Tile_Clear())) {
			return(-1);
		}
		if (is_water != wish.IsWater) {
			if (wish.IsFixed || (is_water && data.WaterBody == WATER_BODY_RIVER)) {
				return(-1);
			}
			cost++;
		}
	}
	return(cost);
}


// Paints water and clears ground as a chain by the water wants it. The shores are still to come.
void Shape_Ground(Shoreline const & shore, int region_id, WaterBodyType body)
{
	for (Wish const & wish : shore.Wishes) {
		CellClass & ground = Map[At(wish.At)];
		MapRegionClass::CellData & data = MapRegionClass::Get_Cell_Data(ground.CellID);
		if ((data.RegionID == region_id) == wish.IsWater) {
			continue;
		}
		data.RegionID = wish.IsWater ? region_id : 0;
		data.WaterBody = wish.IsWater ? body : WATER_BODY_NONE;
		ground.ITType = ISOTILE_CLEAR;
		ground.SubTile = 0;
		if (wish.IsWater) {
			ground.ITType = (IsometricTileType)(IsometricTileTypeClass::WaterSet + Roll(0, 5));
			ground.SubTile = Roll(0, 3);
		}
	}
}


// The boxes of all the ranges planned by a body of water, or by any for the region 0.
Range Boxes_By_Water(int region_id)
{
	Range boxes;
	for (WetPlan const & plan : WetPlans) {
		for (WetChain const & chain : plan.Copies) {
			Range const range = Boxes_Of(chain);
			if (region_id == 0 || plan.Region == region_id) {
				boxes.insert(boxes.end(), range.begin(), range.end());
			}
		}
	}
	return(boxes);
}


// A body of water that found no room is drawn again. After some times that without mountains.
bool Is_Shaped_Again(int region_id)
{
	int const MOST = 5;

	if (region_id != ShapedRegion) {
		ShapedRegion = region_id;
		ShapeCount = 0;
	}
	return(++ShapeCount <= MOST);
}


/*
 * How many cells all the copies of a chain change, -1 when one of them cannot be had. They keep away from each other and from
 * the chains planned already.
 */
int Cost_Of(std::vector<WetChain> const & copies, int region_id)
{
	int const ROOM = 12;

	std::vector<Range> ranges;
	int all = 0;
	for (WetChain const & chain : copies) {
		int const cost = Can_Build(chain) ? Cost_Of(Shoreline_Of(chain), region_id) : -1;
		if (cost < 0) {
			return(-1);
		}
		all += cost;
		ranges.push_back(Boxes_Of(chain));
		for (WetPlan const & plan : WetPlans) {
			if (std::any_of(plan.Copies.begin(), plan.Copies.end(), [&](WetChain const & other) { return(Gap(ranges.back(), Boxes_Of(other)) < ROOM); })) {
				return(-1);
			}
		}
	}
	return(Are_Apart(ranges, ROOM) ? all : -1);
}


/*
 * Finds the place by a body of water where a range changes the coast least. The lists have the cells of the water that
 * have land behind them, by the side they lie on from there. The feet lie on two of the four sides, those the viewer sees
 * or the two others.
 */
bool Find_Coast(std::vector<Cell> const (&coasts)[4], bool is_headland, bool is_seen, int region_id, WetChain & best)
{
	int const TRIES = 300;
	int const MOST_CHANGES = (is_headland ? 130 : 70) * RMGSymmetry::Copy_Count(Symmetry());

	int best_cost = MOST_CHANGES + 1;
	for (int tries = 0; tries < TRIES; tries++) {
		static_assert(EAST == 1u << 1 && SOUTH == 1u << 3 && WEST == 1u << 0 && NORTH == 1u << 2);
		int const n = 2 * Roll(0, 1) + (is_seen ? 1 : 0);
		WetChain chain;
		chain.What = is_headland ? Foothold::HEADLAND : Foothold::COAST;
		chain.View.Foot = 1u << n;
		chain.View.IsMirrored = Roll(0, 1) == 1;
		chain.Behind = Roll(1, 2);
		chain.Ahead = is_headland ? 1 : Roll(1, 2);
		if (coasts[n].empty() || !Can_Build(chain)) {
			continue;
		}

		// The foot comes to stand somewhere near the waterline.
		Cell const at = coasts[n][Roll(0, (int)coasts[n].size() - 1)];
		int const u = Roll(1, BOX - 2);
		int const v = Roll(BOX - 2, BOX + TONGUE);
		Point const foot = chain.View.At(u, v);
		chain.View.X = at.X - foot.X;
		chain.View.Y = at.Y - foot.Y;
		int const cost = Cost_Of(Find_Copies(chain), region_id);
		if (cost >= 0 && cost < best_cost) {
			best = chain;
			best_cost = cost;
		}
	}
	return(best_cost <= MOST_CHANGES);
}


/*
 * The river of a symmetric map is drawn from one fall and mirrored to the others, where its first cells lie as that one
 * needed them. Gives every fall the ground it needs itself. One the river has come back to is dropped with its copies.
 */
void Match_Falls(int region_id)
{
	auto is_spoiled = [region_id](WetChain const & chain) {
		Shoreline const shore = Shoreline_Of(chain);
		auto is_by_stem = [&](Point const & at) {
			return(std::any_of(shore.Wishes.begin(), shore.Wishes.end(), [&](Wish const & wish) { return(wish.IsWater && abs(wish.At.X - at.X) + abs(wish.At.Y - at.Y) == 1); }));
		};
		return(std::any_of(shore.Wishes.begin(), shore.Wishes.end(), [&](Wish const & wish) {
			return(!wish.IsWater && MapRegionClass::CellData::Get_Region(At(wish.At)) != 0 && !is_by_stem(wish.At));
		}));
	};
	std::erase_if(WetPlans, [&](WetPlan const & plan) {
		return(plan.Region == region_id && plan.Copies[0].What == Foothold::FALL && std::any_of(plan.Copies.begin(), plan.Copies.end(), is_spoiled));
	});
	for (WetPlan const & plan : WetPlans) {
		for (WetChain const & chain : plan.Copies) {
			if (plan.Region == region_id && chain.What == Foothold::FALL) {
				Shape_Ground(Shoreline_Of(chain), region_id, WATER_BODY_RIVER);
			}
		}
	}
}


/*
 * Did the water get the shores a chain by it needs, and is its ground still free? Otherwise the coast stays as it is,
 * without a mountain. The answer is what stands in its way, and at which cell, NULL for nothing.
 */
char const * Fault_Of(WetChain const & chain, Site const & site, Cell & at)
{
	int const FIELD_ROOM = 3;

	Range const range = Boxes_Of(chain);
	int const level = Map[Cell(range[0].X, range[0].Y)].Height;
	for (int n = 0; n < (int)range.size(); n++) {
		Box const & box = range[n];
		at = Cell(box.X, box.Y);
		if (!Is_Clear_Of(box, site.Starts, START_REACH)) {
			return("start");
		}
		if (!Is_Clear_Of(box, site.Fields, FIELD_ROOM)) {
			return("field");
		}
		bool const is_wet = n == chain.Behind || box.Water != 0;
		for (int y = box.Y; y < box.Y + box.Height; y++) {
			for (int x = box.X; x < box.X + box.Width; x++) {
				Cell const cell(x, y);
				CellClass const & ground = Map[cell];
				if (!My_In_Radar(cell) || ground.Height != level || ground.Overlay != OVERLAY_NONE || ground.Cell_Occupier() != NULL
					|| ground.IsUnderBridge || ground.IsBridgeDeck || Is_Kept(cell)
					|| (!ground.Is_Tile_Clear() && !ground.Is_Tile_Shore() && !(is_wet && ground.Is_Tile_With_Water()))) {
					at = cell;
					return(ground.Height != level ? "level" : "ground");
				}
			}
		}
	}

	Shoreline const shore = Shoreline_Of(chain);
	for (Bank const & bank : shore.Banks) {
		Cell const dry = At(bank.Dry);
		Cell const wet = At(bank.Wet);
		Cell const out = wet - dry;
		if (!Map[dry].Is_Tile_Shore() || Map[dry].ITType != Map[wet].ITType || !Map[dry - out].Is_Tile_Clear() || !Map[wet + out].Is_Tile_Water()) {
			at = dry;
			return("shore");
		}
	}
	for (Point const & open : shore.Open) {
		at = At(open);
		if (!Map[at].Is_Tile_Water()) {
			return("water");
		}
	}
	return(NULL);
}


/*
 * Lays the ranges planned with the water, those whose shores turned out and that cut nobody off, each with all its copies or
 * not at all. Returns the ways that are left.
 */
Ways Lay_Wet_Ranges(Ways ways, std::vector<Link> const & links, Site const & site)
{
	for (WetPlan const & plan : WetPlans) {
		char const * fault = NULL;
		Cell at(0, 0);
		for (std::size_t n = 0; n < plan.Copies.size() && fault == NULL; n++) {
			fault = Fault_Of(plan.Copies[n], site, at);
		}
		if (fault != NULL) {
			Tallied.Lost += std::string(" ") + fault + "@" + std::to_string(at.X) + ":" + std::to_string(at.Y);
			continue;
		}
		std::vector<Range> ranges;
		bool is_known = true;
		Ways closed = ways;
		for (WetChain const & chain : plan.Copies) {
			Range range = Boxes_Of(chain);
			for (Box const & box : range) {
				closed.Close(box);
			}
			if (chain.What == Foothold::FALL) {
				Range fall(1, range[chain.Behind]);
				is_known = Choose_Blocks(Usable, fall, Bit(Kind::FALL), Roll) && is_known;
				range[chain.Behind].Block = fall[0].Block;
			}
			is_known = Choose_Blocks(Usable, range, WET_RANGE, Roll) && is_known;
			ranges.push_back(range);
		}
		if (!is_known || std::any_of(links.begin(), links.end(), [&](Link const & link) { return(ways.Is_Joined(link) && !closed.Is_Joined(link)); })) {
			Tallied.Lost += is_known ? " way" : " block";
			continue;
		}

		Steps.push_back(Laid.size());
		for (Range const & range : ranges) {
			int const level = Level_Of(range[0]);
			for (Box const & box : range) {
				Lay_Box(box, level);
			}
			Speak_For(range, PASS_WIDTH);
		}
		ways = closed;
		for (WetChain const & chain : plan.Copies) {
			(chain.What == Foothold::FALL ? Tallied.Falls : Tallied.Coasts)++;
			Tallied.Headlands += chain.What == Foothold::HEADLAND ? 1 : 0;
			Tallied.Seen += chain.What != Foothold::FALL && (chain.View.Foot == SOUTH || chain.View.Foot == EAST) ? 1 : 0;
		}
	}
	return(ways);
}


// The level of the free ground a box beyond the edge would have with a cell to spare all round, -1 where it cannot stand.
int Edge_Level(Box const & box, std::vector<Range> const & plan)
{
	int const ROOM = 1;

	int level = -1;
	for (int y = box.Y - ROOM; y < box.Y + box.Height + ROOM; y++) {
		for (int x = box.X - ROOM; x < box.X + box.Width + ROOM; x++) {
			Cell const cell(x, y);
			if (!My_In_Radar(cell)) {
				continue;
			}
			if (!Is_Bare_Ground(cell) || (level >= 0 && Map[cell].Height != level)) {
				return(-1);
			}
			level = Map[cell].Height;
		}
	}
	bool const is_free = level >= 0 && RMGEdge::Is_Outside(RMG_Playable_Cells(), box, level) && !RMG_Is_On_Sea_Cliff(Rect(box.X, box.Y, box.Width, box.Height))
		&& std::none_of(plan.begin(), plan.end(), [&](Range const & range) { return(Gap(range, Range(1, box)) < ROOM); });
	return(is_free ? level : -1);
}


/*
 * Gives a region of its own to the ground of a plan and three cells round it, which the splitting of the land leaves
 * whole. The water keeps its regions, for their ground stays level too.
 */
void Claim_Ground(Range const & boxes, int level)
{
	int const MARGIN = 3;

	MapRegionClass * claim = NULL;
	for (Box const & box : boxes) {
		for (int y = box.Y - MARGIN; y < box.Y + box.Height + MARGIN; y++) {
			for (int x = box.X - MARGIN; x < box.X + box.Width + MARGIN; x++) {
				Cell const cell(x, y);
				if (!My_In_Radar(cell) || Map[cell].Height != level || !Map[cell].Is_Tile_Clear()) {
					continue;
				}
				MapRegionClass const * region = MapRegionClass::From_ID(MapRegionClass::CellData::Get_Region(cell));
				if (region == NULL || region->ContainsWater || region->Unsplittable) {
					continue;
				}
				if (claim == NULL) {
					claim = new MapRegionClass(cell);
					claim->Unsplittable = true;
				}
				MapRegionClass::CellData::Set_Region(cell, claim->ID);
			}
		}
	}
}


// Gives a straight box of a range beyond the edge, now and then, a block that is overgrown or that liquid Tiberium runs out of.
void Choose_Edge_Special(Range & range)
{
	int const MOST = 2;

	for (Box & box : range) {
		if (box.Block >= 0 || !Is_Straight(box.Joints) || Tallied.EdgeSpecial >= MOST || EdgeStream(0, 7) != 0) {
			continue;
		}
		std::vector<int> lines;
		for (int line = 0; line < (int)Usable.size(); line++) {
			if ((Bit(Usable[line].What) & (Bit(Kind::TAKEN) | Bit(Kind::SPRING))) != 0 && Usable[line].Joints == box.Joints) {
				lines.push_back(line);
			}
		}
		if (!lines.empty()) {
			box.Block = lines[EdgeStream(0, (int)lines.size() - 1)];
			Tallied.EdgeSpecial++;
		}
	}
}


/*
 * Sets one of the smaller rocks beyond the edge, on dry ground or into the sea, with a cell to spare all round. Its picture
 * must not reach over ground one can play on.
 */
bool Set_Edge_Rock(int line, Cell const & at, bool is_wet)
{
	Shape const & shape = Shapes[line];
	int const level = Map[at].Height;
	for (int y = -1; y <= shape.Height; y++) {
		for (int x = -1; x <= shape.Width; x++) {
			Cell const cell = at + Cell(x, y);
			if (My_In_Radar(cell) && (Map[cell].Height != level || !(is_wet ? Is_Open_Water(cell) : Is_Bare_Ground(cell)))) {
				return(false);
			}
		}
	}
	Box box;
	box.X = at.X;
	box.Y = at.Y;
	box.Width = shape.Width;
	box.Height = shape.Height;
	box.Block = line;
	auto rise = [&](int x, int y) {
		Shape::Part const & part = shape.Parts[y * shape.Width + x];
		return(part.Subtile < 0 ? 0 : std::max(part.Level, RMGEdge::Rock_Rise(shape.Width, shape.Height, x, y)));
	};
	if (!RMGEdge::Is_Outside(RMG_Playable_Cells(), box, level, rise)) {
		return(false);
	}
	Lay_Box(box, level);
	return(true);
}

}


/*
 * Reads the mountains of a theater out of its control file. A line that is not what it should be is left out.
 */
void RMG_Read_Mountains(CCINIClass const & ini, char const * theater)
{
	Listed.clear();
	if (IsometricTileTypeClass::MountainCount <= 0) {
		return;
	}
	int const set = ini.Get_Int("General", "MountainSet", -1);
	int const meant = ini.Get_Int("Mountains", "Set", set);
	if (meant != set) {
		DebugString("[MOUNTAIN] ERROR %s: [Mountains] is written for set %d, MountainSet names %d; no mountains\n", theater, meant, set);
		return;
	}
	for (int place = 1; place <= std::min(IsometricTileTypeClass::MountainCount, PLACES); place++) {
		std::string const text = ini.Get_String("Mountains", std::to_string(place).c_str());
		Block block;
		if (Read_Block(place, text, block)) {
			Listed.push_back(block);
		} else if (!text.empty()) {
			DebugString("[MOUNTAIN] ERROR %s: [Mountains] %d=%.40s is no block, left out\n", theater, place, text.c_str());
		}
	}
	DebugString("[MOUNTAIN] %s: %d of %d tiles are blocks of mountains\n", theater, (int)Listed.size(), IsometricTileTypeClass::MountainCount);
}


/*
 * Which tiles of the theater's mountain set are waterfalls or springs, by their place in the set. Every map asks, not only a
 * generated one.
 */
std::vector<bool> RMG_Flowing_Mountains(void)
{
	return(Flowing_Blocks(Listed, IsometricTileTypeClass::MountainCount));
}


/*
 * Gets the mountains ready for a new map, before its water is drawn. They draw from a random stream of their own: a
 * theater without mountains gives the maps it gave before.
 */
void RMG_Prepare_Mountains(unsigned terrain_seed)
{
	Usable.clear();
	Shapes.clear();
	Laid.clear();
	Steps.clear();
	Overgrown.clear();
	WetPlans.clear();
	EdgePlans.clear();
	ActivePeak.Planned = false;
	ActivePeak.Placed = false;
	ActivePeak.Tiles.clear();
	ActivePeak.Occupied.clear();
	ActivePeak.Closed.clear();
	IsFallWanted = false;
	ShapedRegion = 0;
	ShapeCount = 0;
	Tallied = Tally();

	// A map without cliffs has mountains beyond its edge alone.
	bool const is_inside = RandomMapGen.SeedData.Cliffs > 0;
	if (Listed.empty() || (!is_inside && !Map.IsEdgeScenery)) {
		return;
	}
	for (Block const & block : Listed) {
		Shape shape;
		if (Read_Shape(block, shape)) {
			Usable.push_back(block);
			Shapes.push_back(shape);
		}
	}
	if (!Can_Run(Usable, ALONG_X) && !Can_Run(Usable, ALONG_Y)) {
		DebugString("[MOUNTAIN] generated map: no range has both its ends and a piece between them, no mountains\n");
		Usable.clear();
		Shapes.clear();
		return;
	}
	Stream = Random2Class(terrain_seed ^ 0x4D4F554Eu);
	EdgeStream = Random2Class(terrain_seed ^ 0x45444745u);
	IsFallWanted = Roll(0, 1) == 1 && is_inside;
}


/*
 * Plans ranges that stand with one foot in the sea or a large lake, and straightens the coast for them. Has to run
 * after a body of water is painted, and mirrored on a symmetric map, and before it gets its shores.
 */
void RMG_Shape_Sea_Cliffs(int region_id)
{
	int const copies = RMGSymmetry::Copy_Count(Symmetry());
	if (Usable.empty()) {
		return;
	}
	if (copies > 1) {
		Match_Falls(region_id);
	}
	if (!Is_Shaped_Again(region_id)) {
		return;
	}

	std::vector<Cell> coasts[4];
	int water = 0;
	WaterBodyType body = WATER_BODY_NONE;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		MapRegionClass::CellData const & data = MapRegionClass::Get_Cell_Data(cell);
		if (data.RegionID != region_id || (data.WaterBody != WATER_BODY_SEA && data.WaterBody != WATER_BODY_LAKE)) {
			continue;
		}
		water++;
		body = data.WaterBody;
		for (int n = 0; n < 4; n++) {
			Cell const behind = cell - Cell(Step_X(1u << n), Step_Y(1u << n));
			if (My_In_Radar(behind) && MapRegionClass::CellData::Get_Region(behind) == 0) {
				coasts[n].push_back(cell);
			}
		}
	}

	// The viewer sees the backs only of those that look north or west. Three of four look the other way.
	for (int wanted = (Coast_Count(water, RandomMapGen.SeedData.Cliffs, body == WATER_BODY_SEA) + copies - 1) / copies; wanted > 0; wanted--) {
		bool const is_headland = Roll(0, 1) == 1;
		bool const is_seen = Roll(0, 3) != 0;
		WetChain chain;
		bool is_found = false;
		for (int n = 0; n < 4 && !is_found; n++) {
			is_found = Find_Coast(coasts, is_headland != ((n & 1) != 0), is_seen != (n >= 2), region_id, chain);
		}
		if (!is_found) {
			break;
		}
		WetPlan const plan = {Find_Copies(chain), region_id};
		for (WetChain const & copy : plan.Copies) {
			Shape_Ground(Shoreline_Of(copy), region_id, body);
		}
		WetPlans.push_back(plan);
	}
}


/*
 * Finds a place for a range with a waterfall and paints the first cells of the river at its foot. Returns where that
 * river goes on and the angle it goes at, or Cell(0, 0) when the map gets no fall. Every second map with a river may
 * have one. On a symmetric map each copy of the river begins at a copy of the fall.
 */
Cell RMG_Shape_Fall(int region_id, double & angle)
{
	int const TRIES = 200;
	int const RIVER = 40;		// So much of the map has to lie before the fall.

	if (Usable.empty() || !IsFallWanted) {
		return(Cell(0, 0));
	}
	Rect const area = RMG_Seed_Area();
	for (int tries = 0; tries < TRIES; tries++) {
		int const x = area.X + Roll(0, area.Width - 1);
		int const y = area.Y + Roll(0, area.Height - 1);
		WetChain chain;
		chain.What = Foothold::FALL;
		chain.View.X = 1 + x + y;
		chain.View.Y = Map.PlayRect.Width - x + y;
		chain.View.Foot = Roll(0, 1) == 1 ? SOUTH : EAST;
		chain.Behind = Roll(1, 2);
		chain.Ahead = Roll(1, 2);
		WetPlan const plan = {Find_Copies(chain), region_id};
		if (!My_In_Radar(At(chain.View.At(4, BOX + RIVER))) || Cost_Of(plan.Copies, region_id) < 0) {
			continue;
		}
		Shape_Ground(Shoreline_Of(chain), region_id, WATER_BODY_RIVER);
		WetPlans.push_back(plan);
		angle = std::atan2(-(double)Step_Y(chain.View.Foot), (double)Step_X(chain.View.Foot));
		return(At(chain.View.At(4, BOX + TONGUE + 1)));
	}
	return(Cell(0, 0));
}


/*
 * The ground of the ranges planned by a body of water belongs to its region from now on, so that it stays as low as the
 * shore. Has to run when the shores are built and before the land round them is raised.
 */
void RMG_Claim_Cliff_Ground(int region_id)
{
	int const MARGIN = 2;

	for (Box const & box : Boxes_By_Water(region_id)) {
		for (int y = box.Y - MARGIN; y < box.Y + box.Height + MARGIN; y++) {
			for (int x = box.X - MARGIN; x < box.X + box.Width + MARGIN; x++) {
				Cell const cell(x, y);
				if (My_In_Radar(cell) && MapRegionClass::CellData::Get_Region(cell) == 0 && Map[cell].Is_Tile_Clear()) {
					MapRegionClass::Get_Cell_Data(cell).RegionID = region_id;
					MapRegionClass::Get_Cell_Data(cell).CanExpand = true;
				}
			}
		}
	}
}


/*
 * Drops the ranges planned by a body of water. Has to run when that is taken away again, since the next one may get the
 * same region and would claim their ground.
 */
void RMG_Forget_Sea_Cliffs(int region_id)
{
	std::erase_if(WetPlans, [&](WetPlan const & plan) { return(plan.Region == region_id); });
}


// Is this too near to a range planned by the water for a start or a Tiberium field?
bool RMG_Is_Near_Sea_Cliff(Cell const & cell)
{
	std::vector<Cell> const place(1, cell);
	Range const boxes = Boxes_By_Water(0);
	return(std::any_of(boxes.begin(), boxes.end(), [&](Box const & box) { return(!Is_Clear_Of(box, place, START_REACH)); }));
}


// Would something that takes up this area stand in the way of a range planned by the water?
bool RMG_Is_On_Sea_Cliff(Rect const & area)
{
	int const ROOM = 2;

	Range const boxes = Boxes_By_Water(0);
	return(std::any_of(boxes.begin(), boxes.end(), [&](Box const & box) {
		return(area.X < box.X + box.Width + ROOM && box.X - ROOM < area.X + area.Width && area.Y < box.Y + box.Height + ROOM && box.Y - ROOM < area.Y + area.Height);
	}));
}


/*
 * Decides in Init_Map whether a Pacific Northwest high mountain massif is wanted and which populated
 * family is selected, raising the upper margin to 25 cells when it fits within most_sum.
 */
bool RMG_Choose_Peak_Massif(unsigned terrain_seed, bool allow_peaks, int local_width, int local_height, int most_sum, int & out_top_margin)
{
	ActivePeak = PeakPlan();
	if (!allow_peaks || IsometricTileTypeClass::PeakChance <= 0
		|| IsometricTileTypeClass::MountainSet == ISOTILE_INVALID
		|| IsometricTileTypeClass::MountainCount < RMGPeaks::PLACE_FIRST) {
		return(false);
	}
	RMGEdge::Margins peak_margins;
	if (!RMGPeaks::Has_Peak_Margin(local_width, local_height, most_sum, peak_margins)) {
		return(false);
	}
	Random2Class stream(terrain_seed ^ RMGPeaks::RNG_SALT);
	if (stream(0, 99) >= IsometricTileTypeClass::PeakChance) {
		return(false);
	}
	int const weights[(int)RMGPeaks::Family::COUNT] = {
		IsometricTileTypeClass::PeakCascadesWeight,
		IsometricTileTypeClass::PeakOlympicsWeight,
		IsometricTileTypeClass::PeakGaribaldiWeight,
	};
	bool available[(int)RMGPeaks::Family::COUNT] = {};
	for (int i = 0; i < (int)RMGPeaks::Family::COUNT; i++) {
		available[i] = Is_Peak_Family_Available((RMGPeaks::Family)i);
	}
	RMGPeaks::Family const chosen = RMGPeaks::Pick_Family(weights, available, [&](int lo, int hi) { return(stream(lo, hi)); });
	if (chosen == RMGPeaks::Family::NONE) {
		return(false);
	}
	ActivePeak.Family = chosen;
	ActivePeak.MaxHeight = RMGPeaks::Spec_Of(chosen).MaxHeight;
	out_top_margin = peak_margins.Top;
	return(true);
}


/*
 * True on a cell beyond the upper edge whose map tree would stand behind the placed massif.
 */
bool RMG_Peak_Suppresses_Tree(Cell const & cell, int above_rows)
{
	return(ActivePeak.Placed && RMGPeaks::Is_No_Tree_Column(cell.X - cell.Y, ActivePeak.SummitCol, above_rows));
}


/*
 * Plans the mountains beyond the edge of the playable area. Has to run when the water and the first regions are there and
 * before the land is split into more. On a symmetric map their ground stays level in all its copies, since the heights are
 * mirrored after that; the mountains themselves have none.
 */
void RMG_Plan_Edge_Mountains(void)
{
	if (!Map.IsEdgeScenery) {
		return;
	}
	Plan_Peak_Massif();
	if (Usable.empty()) {
		return;
	}
	auto roll = [](int lo, int hi) { return(EdgeStream(lo, hi)); };
	std::vector<RMGEdge::Stand> giants;
	std::vector<RMGEdge::Stand> massifs;
	for (int line = 0; line < (int)Usable.size(); line++) {
		RMGEdge::Stand const stand = {line, Shapes[line].Width, Shapes[line].Height, Usable[line].Weight};
		if (Usable[line].What == Kind::GIANT) {
			giants.push_back(stand);
		} else if (Usable[line].What == Kind::MASSIF) {
			massifs.push_back(stand);
		}
	}
	while ((int)giants.size() > RMGEdge::MOST_GIANTS) {
		giants.erase(giants.begin() + roll(0, (int)giants.size() - 1));
	}

	auto ground = [&](Box const & box, std::vector<Range> const & plan) {
		int const found = Edge_Level(box, plan);
		if (found < 0 || (ActivePeak.Planned && Overlaps_Peak(box, 1))) {
			return(-1);
		}
		return(found);
	};
	int giants_kept = 0;
	for (Range const & range : RMGEdge::Plan_Mountains(Usable, giants, massifs, RMG_Playable_Cells(), RandomMapGen.CellHeight, ground, roll)) {
		if (ActivePeak.Planned && !range.empty() && range[0].Block >= 0 && Usable[range[0].Block].What == Kind::GIANT) {
			Box const & b = range[0];
			int const min_col = b.X - (b.Y + b.Height - 1);
			int const max_col = (b.X + b.Width - 1) - b.Y;
			if (RMGPeaks::Overlaps_Front_Columns(min_col, max_col, ActivePeak.SummitCol) || giants_kept >= RMGPeaks::MAX_GIANTS_BESIDE) {
				continue;
			}
			giants_kept++;
		}
		EdgePlans.push_back(EdgePlan{range, Level_Of(range[0])});
	}
	for (EdgePlan const & plan : EdgePlans) {
		for (Range const & copy : Find_Copies(plan.Boxes)) {
			Claim_Ground(copy, plan.Level);
		}
	}
}


/*
 * Lays the mountains planned beyond the edge. Where something else has got the ground of a box since, its range ends.
 */
void RMG_Raise_Edge_Mountains(std::vector<Cell> const & fields)
{
	Raise_Peak_Massif(fields);
	if (Usable.empty()) {
		return;
	}
	bool const has_crystals = Addon_Enabled(ADDON_FIRESTORM) && IsometricTileTypeClass::CrystalTile != ISOTILE_INVALID;

	auto is_free = [](Box const & box, int level) {
		bool is_seen = false;
		for (int y = box.Y; y < box.Y + box.Height; y++) {
			for (int x = box.X; x < box.X + box.Width; x++) {
				if (!My_In_Radar(Cell(x, y))) {
					continue;
				}
				if (!Is_Bare_Ground(Cell(x, y)) || Map[Cell(x, y)].Height != level) {
					return(false);
				}
				is_seen = true;
			}
		}
		return(is_seen);
	};
	for (EdgePlan & plan : EdgePlans) {
		std::size_t const planned = plan.Boxes.size();
		for (int n = 0; n < (int)plan.Boxes.size(); ) {
			if (is_free(plan.Boxes[n], plan.Level)) {
				n++;
			} else {
				Take_Out(plan.Boxes, n);
				n = 0;
			}
		}
		Tallied.EdgeLost += (int)(planned - plan.Boxes.size());
		if (has_crystals && RandomMapGen.SeedData.Biome != BIOME_PACIFICNW) {
			Choose_Edge_Special(plan.Boxes);
		}
		if (plan.Boxes.empty() || !Choose_Blocks(Usable, plan.Boxes, DRY_RANGE, [](int lo, int hi) { return(EdgeStream(lo, hi)); })) {
			Tallied.EdgeLost += (int)plan.Boxes.size();
			continue;
		}
		for (Box const & box : plan.Boxes) {
			Lay_Box(box, plan.Level);
		}
		Kind const what = Usable[plan.Boxes[0].Block].What;
		(what == Kind::GIANT ? Tallied.EdgeGiants : what == Kind::MASSIF ? Tallied.EdgeMassifs : Tallied.EdgeRanges)++;
	}
}


/*
 * Sets smaller rocks between the mountains beyond the edge, below the playable area, and into the sea out there. Runs when
 * nothing else needs that ground any more.
 */
void RMG_Set_Edge_Rocks(void)
{
	int const TRIES = 20;

	if (!Map.IsEdgeScenery || Usable.empty()) {
		return;
	}
	MapBounds::CellArea const area = RMG_Playable_Cells();
	int const top_reach = MapBounds::Scenery_Reach_For_Margin(MapBounds::SIDE_TOP, Map.LocalRect.Y * MapBounds::TILE_H);
	std::vector<Cell> dry;
	std::vector<Cell> wet;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!RMG_Is_Beyond_Edge(cell) || !RMGEdge::Is_Seen(RMGEdge::Past_Of(area, cell.X, cell.Y, cptr->Height), 0, top_reach)) {
			continue;
		}
		if (cptr->Is_Tile_Water()) {
			wet.push_back(cell);
		} else if (Is_Bare_Ground(cell)) {
			dry.push_back(cell);
		}
	}
	for (int count = RMGEdge::Rock_Count((int)dry.size()); count > 0; count--) {
		int const line = Pick_Stand(Bit(Kind::CRAG) | Bit(Kind::NEEDLE) | Bit(Kind::SLIDE) | Bit(Kind::MASSIF), 7);
		for (int tries = 0; tries < TRIES && line >= 0; tries++) {
			if (Set_Edge_Rock(line, dry[Roll(0, (int)dry.size() - 1)], false)) {
				Tallied.EdgeRocks++;
				break;
			}
		}
	}

	// One to three together.
	for (int count = RMGEdge::Stack_Count((int)wet.size()); count > 0; count--) {
		Cell const at = wet[Roll(0, (int)wet.size() - 1)];
		for (int tries = Roll(1, 3); tries > 0; tries--) {
			int const line = Pick_Stand(Bit(Kind::STACK), BOX);
			Cell const place = at + Cell(Roll(-5, 5), Roll(-5, 5));
			if (line >= 0 && My_In_Radar(place) && Set_Edge_Rock(line, place, true)) {
				Tallied.EdgeStacks++;
			}
		}
	}
}


/*
 * Raises the mountains. Runs when the starts are settled and before anything else needs ground, so that all of that
 * goes round them.
 */
void RMG_Raise_Mountains(std::vector<Cell> const & fields)
{
	if (Usable.empty() || RandomMapGen.SeedData.Cliffs <= 0) {
		return;
	}
	MapSeedClass const & settings = RandomMapGen.SeedData;
	int const copies = RMGSymmetry::Copy_Count(Symmetry());
	bool const has_crystals = Addon_Enabled(ADDON_FIRESTORM) && IsometricTileTypeClass::CrystalTile != ISOTILE_INVALID;

	Site site;
	site.Starts = Start_Cells();
	for (Cell const & field : fields) {
		Places const places = Find_Places(field, 1, 1);
		site.Fields.insert(site.Fields.end(), places.At, places.At + places.Count);
	}
	int const joined = RMG_Joined_Starts();
	Spoken.assign((size_t)MapCellStride * MapCellStride, 0);
	if (ActivePeak.Placed) {
		for (Cell const & c : ActivePeak.Closed) {
			for (int y = c.Y - PASS_WIDTH; y <= c.Y + PASS_WIDTH; y++) {
				for (int x = c.X - PASS_WIDTH; x <= c.X + PASS_WIDTH; x++) {
					Cell const s(x, y);
					if (My_In_Radar(s)) {
						Spoken[Index(s)] = 1;
					}
				}
			}
		}
	}
	std::vector<Link> const links = Find_Links(site);
	Ways const ways = Lay_Wet_Ranges(Find_Ways(), links, site);

	int cells = 0;
	std::vector<Cell> anchors;
	std::vector<Cell> ground;
	Map.Reset_Iterator();
	for (CellClass const * cptr = Map.Iterate(); cptr != NULL; cptr = Map.Iterate()) {
		Cell const cell = cptr->CellID;
		if (!My_In_Radar(cell) || RMG_Is_Beyond_Edge(cell)) {
			continue;
		}
		cells++;
		if (!Is_Own_Half(cell) || !Is_Bare_Ground(cell)) {
			continue;
		}
		ground.push_back(cell);
		Box box;
		box.X = cell.X;
		box.Y = cell.Y;
		bool is_across = false;
		if (Lie_Of(box, is_across) <= 2 * BOX && Find_Fit(box, site, true) == Fit::YES) {
			anchors.push_back(cell);
		}
	}

	// Two ranges of three run along the edge of the map, one lies between two starts.
	std::vector<Range> ranges;
	std::vector<bool> is_between;
	std::vector<Cell> passes;
	auto add = [&](Range const & range, bool is_in_pass) {
		for (Range const & copy : Find_Copies(range)) {
			Speak_For(copy, PASS_WIDTH);
			ranges.push_back(copy);
			is_between.push_back(is_in_pass);
		}
	};
	std::vector<Pair> const pairs = Find_Neighbours(site.Starts);
	int const wanted = Range_Count(cells, settings.Cliffs, copies);

	// A range the ways take out altogether gets a second try elsewhere.
	for (int round = 0; round < 2; round++) {
		int const missing = wanted - (int)ranges.size() / copies;
		for (int n = 0; n < missing; n++) {
			int const length = Range_Length(cells, Roll);
			if (n % 3 == 1) {
				PassRanges const pass = Find_Pass(pairs, site, length);
				if (pass.Boxes >= 2) {
					for (Range const & half : pass.Halves) {
						add(half, true);
					}
					passes.push_back(pass.Middle);
					continue;
				}
			}
			Range range = Find_Rim_Range(anchors, ranges, site, length);
			if (!range.empty()) {
				if (Roll(0, 2) == 0) {
					Add_Spur(range, site);
				}
				add(range, false);
			}
		}

		Tallied.Removed += Open_Ways(ways, ranges, links);
		Match_Copies(ranges, copies);
		for (std::size_t r = ranges.size(); r > 0; ) {
			r -= copies;
			if (ranges[r].empty()) {
				ranges.erase(ranges.begin() + r, ranges.begin() + r + copies);
				is_between.erase(is_between.begin() + r, is_between.begin() + r + copies);
			}
		}
	}
	// Pacific Northwest fields do not exist yet, so defer their crystal sites to the vegetation pass.
	bool const defer_crystals = settings.Biome == BIOME_PACIFICNW;
	if (has_crystals && !defer_crystals) {
		Choose_Special_Blocks(ranges, copies, site);
	}
	for (std::size_t r = 0; r < ranges.size(); r += copies) {
		bool is_known = true;
		for (int copy = 0; copy < copies; copy++) {
			is_known = Choose_Blocks(Usable, ranges[r + copy], DRY_RANGE, Roll) && is_known;
		}
		Steps.push_back(Laid.size());
		for (int copy = 0; copy < copies; copy++) {
			if (!is_known) {
				ranges[r + copy].clear();
			}
			for (Box const & box : ranges[r + copy]) {
				Lay_Box(box, Level_Of(box));
				if (has_crystals && defer_crystals && copy == 0 && Is_Straight(box.Joints) && box.Out == 0
					&& Is_Clear_Of(box, site.Starts, CRYSTAL_REACH)) {
					Overgrown.push_back(box);
				}
				Tallied.Spurs += Side_Count(box.Joints) == 3 ? 1 : 0;
			}
			if (!ranges[r + copy].empty()) {
				Tallied.Ranges++;
				Tallied.Between += is_between[r + copy] ? 1 : 0;
			}
		}
	}

	// A landslide lies in one pass of three.
	for (Cell const & pass : passes) {
		int const line = Pick_Stand(Bit(Kind::SLIDE), BOX);
		if (line >= 0 && Roll(0, 2) == 0 && Lay_Stand(line, pass - Cell(Shapes[line].Width / 2, Shapes[line].Height / 2), site, true)) {
			Tallied.Slides++;
		}
	}

	// Smaller rocks gather at the ends of the ranges, and round a few massifs that stand by themselves.
	for (std::size_t r = 0; r < ranges.size(); r += copies) {
		for (Box const & box : ranges[r]) {
			if (Side_Count(box.Joints) == 1 && box.Out == 0) {
				Lay_Foothills(box, Roll(0, 2), site);
			}
		}
	}
	int const lone = Lone_Count(cells, settings.Cliffs, copies);
	for (int tries = lone * 30, laid = 0; tries > 0 && laid < lone && !ground.empty(); tries--) {
		int const line = Pick_Stand(Bit(Kind::MASSIF), 2 * BOX);
		if (line < 0) {
			break;
		}
		Box box;
		Cell const at = ground[Roll(0, (int)ground.size() - 1)];
		box.X = at.X;
		box.Y = at.Y;
		box.Width = Shapes[line].Width;
		box.Height = Shapes[line].Height;
		if (Lay_Stand(line, at, site, false)) {
			laid++;
			Tallied.Stands++;
			Lay_Foothills(box, Roll(1, 3), site);
		}
	}
	if (has_crystals && !defer_crystals) {
		Lay_Outcrop(site);
	}
	Lay_Stacks(copies);

	// The way checks look at cells alone. The zones the game moves by have the last word, and the last rocks laid go first.
	for (std::size_t count = 1; !Steps.empty() && RMG_Joined_Starts() < joined; count *= 2) {
		std::size_t const at = Steps.size() - std::min(count, Steps.size());
		Lift(Steps[at]);
		Steps.resize(at);
		Tallied.Lifted += (int)count;
	}
}


bool RMG_Near_Contamination(Cell const & cell)
{
	for (int y = -3; y <= 3; ++y) {
		for (int x = -3; x <= 3; ++x) {
			Cell const other = cell + Cell(x, y);
			if (!My_In_Radar(other) || Map[other].Overlay == OVERLAY_NONE) continue;
			auto const * type = OverlayTypes[Map[other].Overlay];
			if (type->IsTiberium || type->IsVeins || type->IsVeinholeMonster) return(true);
		}
	}
	return(false);
}


/*
 * Finds contaminated bare ground at the foot of a mountain after the fields and veins are laid.
 */
bool RMG_Next_Mountain_Crystal(Cell & cell)
{
	while (!Overgrown.empty()) {
		Box const box = Overgrown.back();
		Overgrown.pop_back();
		int const tile = IsometricTileTypeClass::MountainSet + Usable[box.Block].Place - 1;
		Shape const & shape = Shapes[box.Block];
		bool standing = false;
		for (int i = 0; i < shape.Width * shape.Height && !standing; ++i) {
			Cell const at(box.X + i % shape.Width, box.Y + i / shape.Width);
			standing = shape.Parts[i].Subtile >= 0 && My_In_Radar(at) && Map[at].ITType == tile && Map[at].SubTile == shape.Parts[i].Subtile;
		}
		if (!standing) continue;
		for (int out = 0; out < 3; out++) {
			for (int along = 0; along < BOX; along++) {
				int const at = box.Width / 2 + ((along & 1) != 0 ? -(along + 1) / 2 : along / 2);
				cell = box.Joints == ALONG_Y ? Cell(box.X + box.Width + out, box.Y + at) : Cell(box.X + at, box.Y + box.Height + out);
				if (My_In_Radar(cell) && Map[cell].Is_Tile_Clear() && Map[cell].Overlay == OVERLAY_NONE
					&& RMG_Near_Contamination(cell)) {
					return(true);
				}
			}
		}
	}
	return(false);
}


/*
 * Writes what mountains the finished map has, and looks whether they still stand as they were laid.
 */
void RMG_Log_Mountains(void)
{
	if (Usable.empty() || !RandomMapGen.Has_Coasts()) {
		return;
	}
	int changed = 0;
	for (LaidCell const & cell : Laid) {
		CellClass const & ground = Map[cell.At];
		changed += (cell.Tile != ISOTILE_CLEAR && (ground.ITType != cell.Tile || ground.SubTile != cell.Subtile || ground.Height != cell.Height)) ? 1 : 0;
	}
	int planned = 0;
	for (WetPlan const & plan : WetPlans) {
		planned += (int)plan.Copies.size();
	}
	DebugString("[MOUNTAIN] generated map: %scopies=%d ranges=%d between=%d spurs=%d coasts=%d (headlands=%d seen=%d) falls=%d of %d planned blocks=%d cells=%d stands=%d slides=%d stacks=%d special=%d outcrops=%d removed=%d lifted=%d changed=%d not_built:%s\n",
		changed > 0 ? "ERROR " : "", RMGSymmetry::Copy_Count(Symmetry()), Tallied.Ranges, Tallied.Between, Tallied.Spurs, Tallied.Coasts, Tallied.Headlands, Tallied.Seen, Tallied.Falls,
		planned, Tallied.Boxes, (int)Laid.size(), Tallied.Stands, Tallied.Slides, Tallied.Stacks, Tallied.Special, Tallied.Outcrops, Tallied.Removed, Tallied.Lifted, changed,
		Tallied.Lost.empty() ? " none" : Tallied.Lost.c_str());
	if (Map.IsEdgeScenery) {
		DebugString("[MOUNTAIN] beyond the edge: ranges=%d giants=%d massifs=%d special=%d rocks=%d stacks=%d, %d planned boxes not built\n",
			Tallied.EdgeRanges, Tallied.EdgeGiants, Tallied.EdgeMassifs, Tallied.EdgeSpecial, Tallied.EdgeRocks, Tallied.EdgeStacks, Tallied.EdgeLost);
		if (ActivePeak.Family != RMGPeaks::Family::NONE) {
			DebugString("[MOUNTAIN] peak massif: family=%s planned=%d placed=%d col=%d level=%d max_h=%d cells=%d closed=%d\n",
				RMGPeaks::Spec_Of(ActivePeak.Family).Name, ActivePeak.Planned ? 1 : 0, ActivePeak.Placed ? 1 : 0,
				ActivePeak.SummitCol, ActivePeak.Level, ActivePeak.MaxHeight, (int)ActivePeak.Occupied.size(), (int)ActivePeak.Closed.size());
		}
	}
	Laid.clear();
	Steps.clear();
	Spoken.clear();
	Overgrown.clear();
	WetPlans.clear();
	EdgePlans.clear();
	ActivePeak = PeakPlan();
}
