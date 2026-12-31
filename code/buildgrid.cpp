/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "always.h"

#include "buildgrid.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <functional>
#include <vector>

#include "_map.h"
#include "_rect.h"
#include "_surface.h"
#include "_tactica.h"
#include "_xmouse.h"
#include "building.h"
#include "buildlevelplan.h"
#include "buildplan.h"
#include "builtype.h"
#include "cell.h"
#include "compositedirty.h"
#include "coord.h"
#include "dsurface.h"
#include "globals.h"
#include "gpupost.h"
#include "gpusprite.h"
#include "house.h"
#include "inline.h"
#include "mouse.h"
#include "object.h"
#include "observerzoom.h"
#include "overtype.h"
#include "paveplan.h"
#include "paveremove.h"
#include "ramp.hh"
#include "rect.h"
#include "rulegate.h"
#include "scenario.h"
#include "smartdeform.h"
#include "surface.h"
#include "tactical.h"
#include "techno.h"
#include "terrain.h"
#include "unit.h"
#include "unitind.h"
#include "wallreach.h"
#include "unittype.h"
#include "video.h"


namespace {

/*
 * Reach and refresh. The build area is every cell some placement of the structure could cover
 * and still pass the proximity check (DisplayClass::Passes_Proximity_Check): a per-cell distance
 * field holds the distance, in cells, to the nearest of the player's own base buildings, and a
 * cell is in the area when that distance is no more than the type's reach (Adjacent + 1). Past
 * the edge the grid lines fade out over BUILDGRID_FADE_CELLS cells.
 *
 * The field covers the view and BUILDGRID_VIEW_MARGIN cells round it, and is worked out again
 * only when placement starts, the type changes, the player's buildings change, or the view has
 * scrolled out of the covered area. What stands on the cells (units passing, shroud lifting) is
 * looked at again every BUILDGRID_REFRESH_FRAMES game frames.
 */
int const BUILDGRID_FADE_CELLS = 3;
int const BUILDGRID_VIEW_MARGIN = 20;
int const BUILDGRID_HEIGHT_PAD = 14;			// High ground is drawn up the screen: cells this far past the view's ground box can show.
int const BUILDGRID_REFRESH_FRAMES = 8;
int const BUILDGRID_MAX_FOOTPRINT = 64;
int const BUILDGRID_MAX_RUN = 400;
unsigned char const BUILDGRID_FAR = 255;

/*
 * Look. The grid is kept light so the ground stays clearly visible through it: the meaning is
 * carried by thin lines, not by fills. A buildable cell has a faint green tint and a thin
 * outline; a blocked cell has no tint, a fainter outline and a small thin amber cross (pattern
 * as well as colour); the edge of the build area is one clear line; past it the grid fades out.
 * The footprint under the cursor is stronger than the area round it, so the eye goes there: a
 * green cell, or a red cell with a cross, and one outline round the whole footprint. One layer
 * of each: no under-strokes, no doubled lines. One set of colours for every side. Alphas are at
 * full strength, beside the player's buildings; the range grid eases down toward the edge.
 */
struct GridRGB { int R; int G; int B; };
GridRGB const BUILDGRID_BUILD_FILL = { 96, 236, 136 };		// In the area and clear.
GridRGB const BUILDGRID_BUILD_LINE = { 206, 255, 218 };
GridRGB const BUILDGRID_BLOCKED_LINE = { 214, 200, 180 };		// In the area but blocked: a faint outline...
GridRGB const BUILDGRID_BLOCKED_MARK = { 255, 140, 48 };		// ...and a small amber cross.
GridRGB const BUILDGRID_BOUNDARY = { 226, 255, 232 };			// The edge of the build area.
GridRGB const BUILDGRID_FOOT_VALID = { 64, 232, 112 };
GridRGB const BUILDGRID_FOOT_INVALID = { 236, 44, 36 };
GridRGB const BUILDGRID_FOOT_CROSS = { 255, 232, 222 };
GridRGB const BUILDGRID_FOOT_MOVABLE = { 255, 176, 40 };		// Held only by own or allied units that will move off.
GridRGB const BUILDGRID_FOOT_LEVEL_CUT = { 255, 176, 40 };		// Sloped cell cut down to the foundation level.
GridRGB const BUILDGRID_FOOT_LEVEL_FILL = { 72, 160, 255 };		// Sloped cell filled up to the foundation level.
GridRGB const BUILDGRID_OUTLINE_VALID = { 150, 255, 176 };
GridRGB const BUILDGRID_OUTLINE_INVALID = { 255, 84, 64 };

float const BUILDGRID_BUILD_FILL_ALPHA = 0.12f;
float const BUILDGRID_BUILD_LINE_ALPHA = 0.36f;
float const BUILDGRID_BLOCKED_LINE_ALPHA = 0.20f;
float const BUILDGRID_BLOCKED_MARK_ALPHA = 0.60f;
float const BUILDGRID_BLOCKED_MARK_SIZE = 0.16f;				// Half the cross's arm, as a share of the cell.
float const BUILDGRID_BOUNDARY_ALPHA = 0.80f;
float const BUILDGRID_BOUNDARY_HALF_WIDTH = 0.75f;			// Pixels.
float const BUILDGRID_EDGE_LINE_ALPHA = 0.16f;				// First cell past the area; fading to nothing over the fade cells.
float const BUILDGRID_FAR_STRENGTH = 0.50f;					// Strength of the range grid at the edge of the area (1 beside the base).
float const BUILDGRID_FOOT_VALID_ALPHA = 0.22f;
float const BUILDGRID_FOOT_LEVEL_ALPHA = 0.28f;
float const BUILDGRID_FOOT_INVALID_ALPHA = 0.30f;
float const BUILDGRID_FOOT_CROSS_HALF_WIDTH = 0.75f;			// Pixels.
float const BUILDGRID_FOOT_CROSS_ALPHA = 0.85f;
float const BUILDGRID_OUTLINE_HALF_WIDTH = 1.00f;
float const BUILDGRID_OUTLINE_ALPHA = 0.90f;

enum GridState : unsigned char {
	GRID_BUILD,
	GRID_BLOCKED,
	GRID_EDGE,
	GRID_OPEN		// In the area; a pavement brush passes over it and changes nothing: outline only.
};

enum {
	GRID_EDGE_SE = 1,			// The cell draws its south east edge (no shown neighbour shares it).
	GRID_EDGE_SW = 2
};

struct GridCell {
	Cell Where;
	GridState State;
	unsigned char Edges;
	unsigned char Boundary;		// Bit k: the edge from corner k to the next lies on the edge of the build area.
	float Strength;				// 1 beside the base, easing down toward the edge; the fade ring's own alpha for GRID_EDGE.
	int AX[4];					// The north, east, south and west corners on the ground, absolute map pixels.
	int AY[4];
};

struct GridField {
	bool Valid = false;
	BuildingTypeClass const * Type = nullptr;
	unsigned Signature = 0;
	bool Removing = false;		// The pavement brush clears pavement (Alt held; paveplan.h).
	int Reach = 0;
	int X0 = 0;					// The cells the distance field covers.
	int Y0 = 0;
	int W = 0;
	int H = 0;
	int KeepX0 = 0;				// The cells the list below is made for; the view must stay inside.
	int KeepY0 = 0;
	int KeepX1 = 0;
	int KeepY1 = 0;
	int FieldFrame = 0;
	int CellsFrame = 0;
	std::vector<unsigned char> Distance;
	std::vector<unsigned char> Shown;
	std::vector<GridCell> Cells;
};

GridField _Field;

// The footprint cells the placement cursor reported this frame (BuildGrid_Footprint_Cell).
struct FootCell {
	Cell Where;
	bool Valid;
	bool Movable;
	bool Affordable;
};
FootCell _Foot[BUILDGRID_MAX_FOOTPRINT];
int _FootCount = 0;
bool _FootDrawing = false;


/*
 * Mirrors the test DisplayClass::Passes_Proximity_Check (display.cpp) makes of every cell round
 * the footprint: one of the house's own base buildings (IsBase, not a garrisonable civilian
 * building, under the Definitive rules no wall, gate or post) stands there, or, when a wall is being
 * placed outside the Definitive rules, the cell is owned by the house (its own walls). Keep the two in step.
 */
bool Is_Proximity_Source(CellClass const * cellptr, BuildingTypeClass const * type, HousesType house)
{
	BuildingClass * base = cellptr->Cell_Building();
	bool const base_there = base != NULL && house >= 0 && house < Houses.Count() && BuildPlan::Is_Build_Anchor_For(base, Houses[house]);
	return(WallReach::Is_Source(type->IsWall, cellptr->Owner == house, base_there, RuleGate::Walls_Not_Base()));
}


/*
 * True for an object the local player cannot see (a cloaked or invisible enemy). The grid must
 * not show a cell as blocked just because such an object stands there, or it would give the
 * object away.
 */
bool Is_Hidden_From_Player(ObjectClass const * object)
{
	return(object->Is_Techno() && object->Owner_HouseClass() != PlayerPtr && object->Visual_Character(false, PlayerPtr) == VISUAL_HIDDEN);
}


/*
 * Would this cell pass as part of the footprint when the building is placed? This is the test
 * the placement cursor makes (CellClass::Draw_Placement_Cursor): CellClass::Is_Clear_To_Build
 * with the type's own locomotion, the type and the player, and no tile-laying building on a
 * road; anything at all for a type that can be placed anywhere. Where only objects hidden from
 * the player stand on the cell, or the cell lies under fog (known ground, unknown occupants),
 * the objects are left out of the test (Is_Clear_To_Build without a type), so the grid shows
 * what the player can know. Low growth stops no building, so it tells nothing about them.
 */
bool Is_Cell_Clear(CellClass const * cellptr, BuildingTypeClass * type, bool fogged)
{
	if (type->IsCanPlaceAnywhere) {
		return(true);
	}
	if (type->ToTile != NULL && cellptr->Land_Type() == LAND_ROAD) {
		return(false);
	}
	if (fogged) {
		bool const fog_level = BuildLevelPlan::Can_Use(PlayerPtr, type) && cellptr->Ramp != RAMP_NONE
			&& BuildLevelPlan::Cell_Levelable_Fog(cellptr->CellID);
		return(cellptr->Is_Clear_To_Build(type->Speed, NULL, PlayerPtr, fog_level) && !cellptr->Is_Set_Closed_To_Building());
	}
	if (cellptr->Is_Clear_To_Build(type->Speed, type, PlayerPtr)) {
		return(true);
	}
	if (type->ToTile != NULL && PavePlan::Under_Ok(PlayerPtr, type, *cellptr)) {
		return(true);
	}
	// Pavement that levels may take a slope its levelling can reshape (paveplan.h).
	if (type->ToTile != NULL && type->IsPaveLevels && RuleGate::Pavement_Levels() && cellptr->Ramp != RAMP_NONE
		&& Can_Level_Cell(cellptr->CellID) && cellptr->Is_Clear_To_Build(type->Speed, type, PlayerPtr, true)) {
		return(true);
	}
	// Ordinary structures under Definitive rules may level a slope their levelling can reshape (buildlevelplan.h).
	if (BuildLevelPlan::Can_Use(PlayerPtr, type) && cellptr->Ramp != RAMP_NONE
		&& BuildLevelPlan::Cell_Levelable(cellptr->CellID) && cellptr->Is_Clear_To_Build(type->Speed, type, PlayerPtr, true)) {
		return(true);
	}
	bool hidden = false;
	for (ObjectClass const * object = cellptr->Cell_Occupier(false); object != NULL; object = object->Next) {
		if (Is_Ground_Cover(object)) {
			continue;
		}
		if (!Is_Hidden_From_Player(object)) {
			return(false);
		}
		hidden = true;
	}
	if (!hidden) {
		return(false);
	}
	bool const hidden_level = BuildLevelPlan::Can_Use(PlayerPtr, type) && cellptr->Ramp != RAMP_NONE
		&& BuildLevelPlan::Cell_Levelable_Fog(cellptr->CellID);
	return(cellptr->Is_Clear_To_Build(type->Speed, NULL, PlayerPtr, hidden_level) && !cellptr->Is_Set_Closed_To_Building());
}


float Smoothstep01(float t)
{
	t = std::clamp(t, 0.0f, 1.0f);
	return(t * t * (3.0f - 2.0f * t));
}


/*
 * Changes whenever one of the player's buildings is placed, sold, captured or destroyed.
 * Walls are overlays, not buildings, so they do not show here; a wall being placed has its
 * field worked out again on the refresh instead (see BuildGrid_Draw).
 */
unsigned Base_Signature(void)
{
	unsigned signature = 2166136261u;
	for (int index = 0; index < Buildings.Count(); index++) {
		BuildingClass const * building = Buildings[index];
		if (building == NULL || building->IsInLimbo || building->House != PlayerPtr) {
			continue;
		}
		Cell const where = building->Center_Coord().As_Cell();
		signature = (signature ^ (unsigned)(((int)where.X << 16) ^ (int)where.Y ^ ((int)building->Class->HeapID << 10))) * 16777619u;
	}
	return(signature);
}


/*
 * The box of map cells whose ground (at height zero) lies in the tactical view. The screen is
 * an affine picture of the cell grid, so the box of the view's four corners holds all of it.
 */
bool View_Cell_Box(int & x0, int & y0, int & x1, int & y1)
{
	Point2D const origin = TacticalMap->Coord_To_Pixel_Absolute(Coord(0, 0, 0));
	Point2D const alongx = TacticalMap->Coord_To_Pixel_Absolute(Coord(CELL_LEPTON_W * 64, 0, 0));
	Point2D const alongy = TacticalMap->Coord_To_Pixel_Absolute(Coord(0, CELL_LEPTON_H * 64, 0));
	float const xx = (float)(alongx.X - origin.X) / 64.0f;		// Pixels per cell along the map's X...
	float const xy = (float)(alongx.Y - origin.Y) / 64.0f;
	float const yx = (float)(alongy.X - origin.X) / 64.0f;		// ...and along its Y.
	float const yy = (float)(alongy.Y - origin.Y) / 64.0f;
	float const det = xx * yy - yx * xy;
	if (std::fabs(det) < 0.001f) {
		return(false);
	}
	float minx = 1.0e9f, miny = 1.0e9f, maxx = -1.0e9f, maxy = -1.0e9f;
	for (int corner = 0; corner < 4; corner++) {
		float const px = (float)(TacticalMap->TacPixelX + ((corner & 1) ? TacticalRect.Width : 0) - origin.X);
		float const py = (float)(TacticalMap->TacPixelY + ((corner & 2) ? TacticalRect.Height : 0) - origin.Y);
		float const cx = (px * yy - py * yx) / det;
		float const cy = (py * xx - px * xy) / det;
		minx = std::min(minx, cx);
		miny = std::min(miny, cy);
		maxx = std::max(maxx, cx);
		maxy = std::max(maxy, cy);
	}
	x0 = (int)std::floor(minx) - BUILDGRID_HEIGHT_PAD;
	y0 = (int)std::floor(miny) - BUILDGRID_HEIGHT_PAD;
	x1 = (int)std::ceil(maxx) + BUILDGRID_HEIGHT_PAD;
	y1 = (int)std::ceil(maxy) + BUILDGRID_HEIGHT_PAD;
	return(true);
}


/*
 * Works the distance field out for the cells round the view. A footprint of width by height
 * cells placed with its top left on cell p passes the proximity check when a source lies within
 * reach of it, so a cell can be covered by a passing placement when a source lies within
 * reach + width - 1 cells of it along X and reach + height - 1 along Y. The sources are
 * therefore spread by width - 1 and height - 1 cells first, and the field is then the plain
 * chessboard distance to the spread set, found in two passes over the cells (down from the top
 * left, then back up from the bottom right).
 */
void Rebuild_Field(BuildingTypeClass const * type, int vx0, int vy0, int vx1, int vy1)
{
	HousesType const house = PlayerPtr->HeapID;
	int const spreadx = std::max(type->Width(), 1) - 1;
	int const spready = std::max(type->Height(), 1) - 1;
	int const reach = std::max(type->Adjacent + 1, 0);
	int const halo = reach + BUILDGRID_FADE_CELLS + std::max(spreadx, spready) + 1;

	_Field.Reach = reach;
	_Field.KeepX0 = std::max(vx0 - BUILDGRID_VIEW_MARGIN, 0);
	_Field.KeepY0 = std::max(vy0 - BUILDGRID_VIEW_MARGIN, 0);
	_Field.KeepX1 = std::min(vx1 + BUILDGRID_VIEW_MARGIN, MAP_CELL_W - 1);
	_Field.KeepY1 = std::min(vy1 + BUILDGRID_VIEW_MARGIN, MAP_CELL_H - 1);
	_Field.X0 = std::max(_Field.KeepX0 - halo, 0);
	_Field.Y0 = std::max(_Field.KeepY0 - halo, 0);
	_Field.W = std::max(std::min(_Field.KeepX1 + halo, MAP_CELL_W - 1) - _Field.X0 + 1, 0);
	_Field.H = std::max(std::min(_Field.KeepY1 + halo, MAP_CELL_H - 1) - _Field.Y0 + 1, 0);

	int const w = _Field.W;
	int const h = _Field.H;
	_Field.Distance.assign((size_t)w * (size_t)h, BUILDGRID_FAR);
	if (w <= 0 || h <= 0) {
		return;
	}
	unsigned char * const distance = _Field.Distance.data();

	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			Cell const cell(_Field.X0 + x, _Field.Y0 + y);
			if (!Map.In_Radar(cell) || !Is_Proximity_Source(&Map[cell], type, house)) {
				continue;
			}
			int const sx0 = std::max(x - spreadx, 0);
			int const sx1 = std::min(x + spreadx, w - 1);
			int const sy0 = std::max(y - spready, 0);
			int const sy1 = std::min(y + spready, h - 1);
			for (int sy = sy0; sy <= sy1; sy++) {
				for (int sx = sx0; sx <= sx1; sx++) {
					distance[(size_t)sy * w + sx] = 0;
				}
			}
		}
	}

	auto relax = [&](int x, int y, int nx, int ny) {
		if (nx < 0 || nx >= w || ny < 0 || ny >= h) {
			return;
		}
		unsigned char const near_value = distance[(size_t)ny * w + nx];
		unsigned char & here = distance[(size_t)y * w + x];
		if (near_value < BUILDGRID_FAR - 1 && near_value + 1 < here) {
			here = (unsigned char)(near_value + 1);
		}
	};
	for (int y = 0; y < h; y++) {
		for (int x = 0; x < w; x++) {
			relax(x, y, x - 1, y);
			relax(x, y, x - 1, y - 1);
			relax(x, y, x, y - 1);
			relax(x, y, x + 1, y - 1);
		}
	}
	for (int y = h - 1; y >= 0; y--) {
		for (int x = w - 1; x >= 0; x--) {
			relax(x, y, x + 1, y);
			relax(x, y, x + 1, y + 1);
			relax(x, y, x, y + 1);
			relax(x, y, x - 1, y + 1);
		}
	}
}


/*
 * Makes the list of cells to draw from the field: every cell of the build area and of the fade
 * ring round it that the player may be shown. Never a cell outside the playable area or under
 * the shroud (nothing is revealed), and not the cells buildings stand on (the building says
 * that itself). Each cell's corners are placed on the ground, ramps and cliffs included.
 */
void Rebuild_Cells(BuildingTypeClass * type)
{
	int const w = _Field.W;
	int const h = _Field.H;
	int const limit = _Field.Reach + BUILDGRID_FADE_CELLS;
	bool const fog_of_war = (Scen != NULL && Scen->Special.IsFogOfWar);
	_Field.Cells.clear();
	_Field.Shown.assign((size_t)w * (size_t)h, 0);
	if (w <= 0 || h <= 0) {
		return;
	}

	static int const corner_x[4] = { 0, CELL_LEPTON_W - 1, CELL_LEPTON_W - 1, 0 };
	static int const corner_y[4] = { 0, 0, CELL_LEPTON_H - 1, CELL_LEPTON_H - 1 };
	static int const corner_px[4] = { 0, CELL_LEPTON_W, CELL_LEPTON_W, 0 };
	static int const corner_py[4] = { 0, 0, CELL_LEPTON_H, CELL_LEPTON_H };

	for (int my = _Field.KeepY0; my <= _Field.KeepY1; my++) {
		for (int mx = _Field.KeepX0; mx <= _Field.KeepX1; mx++) {
			int const x = mx - _Field.X0;
			int const y = my - _Field.Y0;
			if (x < 0 || x >= w || y < 0 || y >= h) {
				continue;
			}
			int const distance = _Field.Distance[(size_t)y * w + x];
			if (distance > limit) {
				continue;
			}
			Cell const cell(mx, my);
			if (!Map.In_Radar(cell)) {
				continue;
			}
			CellClass * cellptr = &Map[cell];
			if (!Map.In_Local_Radar(cellptr)) {
				continue;
			}
			Coord center(cell);
			center.Z = Map.Get_Height_GL(center);
			if (Map.Is_Shrouded_Apparent(center)) {
				continue;
			}
			bool const fogged = fog_of_war && Map.Is_Fogged_Apparent(center);
			if (!fogged && cellptr->Cell_Building() != NULL) {
				continue;
			}

			GridCell item;
			item.Where = cell;
			item.Edges = 0;
			item.Boundary = 0;
			if (distance <= _Field.Reach) {
				// The neighbours across the north east, south east, south west and north west edges.
				static int const across_x[4] = { 0, 1, 0, -1 };
				static int const across_y[4] = { -1, 0, 1, 0 };
				for (int k = 0; k < 4; k++) {
					int const nx = x + across_x[k];
					int const ny = y + across_y[k];
					if (nx < 0 || nx >= w || ny < 0 || ny >= h || _Field.Distance[(size_t)ny * w + nx] > _Field.Reach) {
						item.Boundary |= (unsigned char)(1 << k);
					}
				}
				float const along = (_Field.Reach > 0) ? (float)distance / (float)_Field.Reach : 0.0f;
				item.Strength = 1.0f - (1.0f - BUILDGRID_FAR_STRENGTH) * Smoothstep01(along);
				bool const clear = Is_Cell_Clear(cellptr, type, fogged);
				item.State = clear ? GRID_BUILD : GRID_BLOCKED;
				if (PavePlan::Brush_Type() == type) {
					// Pavement already there is not in the brush's way; removing (Alt) marks the pavement it clears.
					bool const removing = _Field.Removing;
					bool const paved = removing ? PavePlan::Is_Pavement(*cellptr, type) : (cellptr->Land_Type() == LAND_ROAD || PavePlan::Is_Pavement(*cellptr, type));
					bool const covered = cellptr->Overlay != OVERLAY_NONE && OverlayTypes[cellptr->Overlay]->IsWall;
					PaveRemove::GridMark const mark = PaveRemove::Brush_Mark(removing, paved, covered, clear);
					item.State = (mark == PaveRemove::MARK_BUILD) ? GRID_BUILD : (mark == PaveRemove::MARK_BLOCKED) ? GRID_BLOCKED : GRID_OPEN;
				}
			} else {
				int const ring = distance - _Field.Reach;		// 1 .. BUILDGRID_FADE_CELLS.
				item.Strength = BUILDGRID_FAR_STRENGTH * (float)(BUILDGRID_FADE_CELLS + 1 - ring) / (float)(BUILDGRID_FADE_CELLS + 1);
				item.State = GRID_EDGE;
			}
			for (int k = 0; k < 4; k++) {
				LEPTON const z = cellptr->Get_Height(Point2D(corner_x[k], corner_y[k]));
				Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(Coord(cell.X * CELL_LEPTON_W + corner_px[k], cell.Y * CELL_LEPTON_H + corner_py[k], z));
				item.AX[k] = pixel.X;
				item.AY[k] = pixel.Y;
			}
			_Field.Shown[(size_t)y * w + x] = 1;
			_Field.Cells.push_back(item);
		}
	}

	/*
	 * Neighbouring cells share their edges. Every cell draws its two upper edges; the lower two
	 * are drawn only where no shown neighbour will draw them as its own upper edges.
	 */
	for (GridCell & item : _Field.Cells) {
		int const x = item.Where.X - _Field.X0;
		int const y = item.Where.Y - _Field.Y0;
		if (x + 1 >= w || !_Field.Shown[(size_t)y * w + (x + 1)]) {
			item.Edges |= GRID_EDGE_SE;
		}
		if (y + 1 >= h || !_Field.Shown[(size_t)(y + 1) * w + x]) {
			item.Edges |= GRID_EDGE_SW;
		}
	}
}


// Splits a hicolor pixel into its channels using the surface's own channel layout (as actionline.cpp does).
struct GridPixelFormat
{
	unsigned Mask[3];
	int Shift[3];
	int Bits[3];
	bool Is565;

	GridPixelFormat(void)
	{
		int const probe[3] = {
			DSurface::Build_Hicolor_Pixel(255, 0, 0),
			DSurface::Build_Hicolor_Pixel(0, 255, 0),
			DSurface::Build_Hicolor_Pixel(0, 0, 255)
		};
		for (int channel = 0; channel < 3; channel++) {
			Mask[channel] = (unsigned)probe[channel] & 0xFFFFu;
			Shift[channel] = 0;
			while (Shift[channel] < 16 && !((Mask[channel] >> Shift[channel]) & 1)) Shift[channel]++;
			Bits[channel] = 0;
			while (Shift[channel] + Bits[channel] < 16 && ((Mask[channel] >> (Shift[channel] + Bits[channel])) & 1)) Bits[channel]++;
		}
		Is565 = (Mask[0] == 0xF800u && Mask[1] == 0x07E0u && Mask[2] == 0x001Fu);
	}

	int Get(unsigned pixel, int channel) const
	{
		int value = (int)((pixel & Mask[channel]) >> Shift[channel]);
		return((value << (8 - Bits[channel])) | (value >> (2 * Bits[channel] - 8)));
	}

	unsigned short Blend(unsigned dest, int const rgb[3], int alpha) const
	{
		unsigned result = 0;
		for (int channel = 0; channel < 3; channel++) {
			int d = Get(dest, channel);
			int v = d + (((rgb[channel] - d) * alpha) >> 8);
			result |= ((unsigned)(v >> (8 - Bits[channel])) << Shift[channel]) & Mask[channel];
		}
		return((unsigned short)result);
	}
};


GridPixelFormat const & Pixel_Format(void)
{
	static GridPixelFormat const format;
	return(format);
}


/*
 * A colour ready to blend. Spread is the 5-6-5 pixel with its green field moved to the upper
 * half of a 32 bit word, so one multiply blends all three channels at once (alpha in 32nds).
 */
struct GridPen {
	int Rgb[3];
	unsigned Spread;
	float R;
	float G;
	float B;

	GridPen(GridRGB const & color)
	{
		Rgb[0] = color.R;
		Rgb[1] = color.G;
		Rgb[2] = color.B;
		unsigned const pixel = (unsigned)(((color.R >> 3) << 11) | ((color.G >> 2) << 5) | (color.B >> 3));
		Spread = (pixel | (pixel << 16)) & 0x07E0F81Fu;
		R = color.R / 255.0f;
		G = color.G / 255.0f;
		B = color.B / 255.0f;
	}
};


// Where the grid is drawn: the locked tactical part of the composite (tactical pixels, 0,0 = the
// view's top left), the GPU_FX_GROUND world-ground pass (underneath units and structures), or the
// GPU overlay list (cursor footprint / wall run drawn over objects and shroud).
struct GridTarget {
	bool Gpu;
	bool Ground;
	bool Fast;				// 5-6-5 pixels: the one-multiply blend.
	unsigned char * Base;
	int Stride;
	int Width;
	int Height;
};


inline int Alpha32(float alpha)
{
	return(std::clamp((int)(alpha * 32.0f + 0.5f), 0, 32));
}


inline void Blend_Pixel(GridTarget const & target, int x, int y, GridPen const & pen, int alpha32)
{
	unsigned short * pixel = (unsigned short *)(target.Base + (size_t)y * target.Stride + (size_t)x * 2);
	if (target.Fast) {
		unsigned dest = *pixel;
		dest = (dest | (dest << 16)) & 0x07E0F81Fu;
		dest = (dest + (((pen.Spread - dest) * (unsigned)alpha32) >> 5)) & 0x07E0F81Fu;
		*pixel = (unsigned short)(dest | (dest >> 16));
	} else {
		*pixel = Pixel_Format().Blend(*pixel, pen.Rgb, alpha32 * 8);
	}
}


// Blends the quad's fill into the composite, pixel centres inside the (convex) quad.
void Cpu_Fill(GridTarget const & target, float const px[4], float const py[4], GridPen const & pen, float alpha)
{
	int const alpha32 = Alpha32(alpha);
	if (alpha32 <= 0) {
		return;
	}
	float const top = std::min(std::min(py[0], py[1]), std::min(py[2], py[3]));
	float const bottom = std::max(std::max(py[0], py[1]), std::max(py[2], py[3]));
	int const y0 = std::max((int)std::ceil(top - 0.5f), 0);
	int const y1 = std::min((int)std::floor(bottom - 0.5f), target.Height - 1);
	for (int y = y0; y <= y1; y++) {
		float const sy = (float)y + 0.5f;
		float lo = 1.0e9f;
		float hi = -1.0e9f;
		for (int i = 0; i < 4; i++) {
			int const j = (i + 1) & 3;
			if ((py[i] <= sy) != (py[j] <= sy)) {
				float const x = px[i] + (sy - py[i]) * (px[j] - px[i]) / (py[j] - py[i]);
				lo = std::min(lo, x);
				hi = std::max(hi, x);
			}
		}
		int const xa = std::max((int)std::ceil(lo - 0.5f), 0);
		int const xb = std::min((int)std::floor(hi - 0.5f), target.Width - 1);
		for (int x = xa; x <= xb; x++) {
			Blend_Pixel(target, x, y, pen, alpha32);
		}
	}
}


/*
 * A one pixel anti-aliased line for the range grid: each step along the longer axis shares
 * the line between the two pixels it passes between. No square roots; the grid has thousands
 * of edges. Endpoints are in tactical pixels with pixel centres at +0.5.
 */
void Cpu_Hairline(GridTarget const & target, float x0, float y0, float x1, float y1, GridPen const & pen, float alpha)
{
	bool const steep = std::fabs(y1 - y0) > std::fabs(x1 - x0);
	if (steep) {
		std::swap(x0, y0);
		std::swap(x1, y1);
	}
	if (x0 > x1) {
		std::swap(x0, x1);
		std::swap(y0, y1);
	}
	float const run = x1 - x0;
	if (run < 0.5f) {
		return;
	}
	float const gradient = (y1 - y0) / run;
	int const major_limit = steep ? target.Height : target.Width;
	int const minor_limit = steep ? target.Width : target.Height;
	int const m0 = std::max((int)std::floor(x0), 0);
	int const m1 = std::min((int)std::floor(x1), major_limit - 1);
	for (int major = m0; major <= m1; major++) {
		float const centre = y0 + gradient * ((float)major + 0.5f - x0) - 0.5f;
		int const minor = (int)std::floor(centre);
		float const share = centre - (float)minor;
		int const near_alpha = Alpha32(alpha * (1.0f - share));
		int const far_alpha = Alpha32(alpha * share);
		if (near_alpha > 0 && minor >= 0 && minor < minor_limit) {
			Blend_Pixel(target, steep ? minor : major, steep ? major : minor, pen, near_alpha);
		}
		if (far_alpha > 0 && minor + 1 >= 0 && minor + 1 < minor_limit) {
			Blend_Pixel(target, steep ? minor + 1 : major, steep ? major : minor + 1, pen, far_alpha);
		}
	}
}


/*
 * A wide anti-aliased segment for the footprint's strokes: coverage half_width + 0.5 - distance
 * as the order lines' drawer (actionline.cpp Draw_Smooth_Run) uses, times alpha, with round ends
 * so corners close. Endpoints are pixel centres in tactical pixels.
 */
void Cpu_Stroke(GridTarget const & target, float x0, float y0, float x1, float y1, float half_width, GridPen const & pen, float alpha)
{
	float const dx = x1 - x0;
	float const dy = y1 - y0;
	float const length_sq = dx * dx + dy * dy;
	if (length_sq < 0.000001f) {
		return;
	}
	int const reach = (int)std::ceil(half_width + 1.0f);
	bool const steep = std::fabs(dy) > std::fabs(dx);
	float const major0 = steep ? std::min(y0, y1) : std::min(x0, x1);
	float const major1 = steep ? std::max(y0, y1) : std::max(x0, x1);
	int const m0 = (int)std::floor(major0) - reach;
	int const m1 = (int)std::floor(major1) + reach;
	for (int major = m0; major <= m1; major++) {
		float const centre = (float)major + 0.5f;
		float t = steep ? (centre - y0) / dy : (centre - x0) / dx;
		t = std::clamp(t, 0.0f, 1.0f);
		float const minor_centre = steep ? (x0 + dx * t) : (y0 + dy * t);
		int const minor_first = (int)std::floor(minor_centre) - reach;
		for (int minor = minor_first; minor <= minor_first + 2 * reach; minor++) {
			int const x = steep ? minor : major;
			int const y = steep ? major : minor;
			if (x < 0 || x >= target.Width || y < 0 || y >= target.Height) {
				continue;
			}
			float const qx = (float)x + 0.5f - x0;
			float const qy = (float)y + 0.5f - y0;
			float const s = std::clamp((qx * dx + qy * dy) / length_sq, 0.0f, 1.0f);
			float const ex = qx - dx * s;
			float const ey = qy - dy * s;
			float const distance = std::sqrt(ex * ex + ey * ey);
			float const coverage = std::min(half_width + 0.5f - distance, 1.0f);
			int const alpha32 = Alpha32(coverage * alpha);
			if (alpha32 > 0) {
				Blend_Pixel(target, x, y, pen, alpha32);
			}
		}
	}
}


// GPU world view: true 4-corner terrain-conforming fill. Ground-layer grids (build range, zones,
// marks) emit a single 4-corner quad into GPU_FX_GROUND (beneath sprites/3D meshes); cursor
// footprint/run overlays emit a single 4-corner quad into the GPU overlay layer.
void Gpu_Fill(GridTarget const & target, float const px[4], float const py[4], GridPen const & pen, float alpha)
{
	if (alpha <= 0.0f) {
		return;
	}
	if (!target.Ground) {
		GpuPost_Add_Overlay_Quad(px[0], py[0], px[1], py[1], px[2], py[2], px[3], py[3], pen.R, pen.G, pen.B, alpha);
		return;
	}
	GpuPost_Fx_Quad(GPU_FX_GROUND, GPU_FX_ALPHA, px[0], py[0], px[1], py[1], px[2], py[2], px[3], py[3], pen.R, pen.G, pen.B, alpha);
}


void Draw_Fill(GridTarget const & target, float const px[4], float const py[4], GridPen const & pen, float alpha)
{
	if (target.Gpu) {
		Gpu_Fill(target, px, py, pen, alpha);
	} else {
		Cpu_Fill(target, px, py, pen, alpha);
	}
}


void Draw_Hairline(GridTarget const & target, float x0, float y0, float x1, float y1, GridPen const & pen, float alpha)
{
	if (target.Ground) {
		GpuPost_Fx_Line(GPU_FX_GROUND, GPU_FX_ALPHA, x0, y0, x1, y1, 0.5f, pen.R, pen.G, pen.B, alpha, alpha);
	} else if (target.Gpu) {
		GpuPost_Add_Overlay_Line(x0, y0, x1, y1, 0.5f, pen.R, pen.G, pen.B, alpha, GPU_WEATHER_ALPHA);
	} else {
		Cpu_Hairline(target, x0, y0, x1, y1, pen, alpha);
	}
}


void Draw_Stroke(GridTarget const & target, float x0, float y0, float x1, float y1, float half_width, GridPen const & pen, float alpha)
{
	if (target.Ground) {
		GpuPost_Fx_Line(GPU_FX_GROUND, GPU_FX_ALPHA, x0, y0, x1, y1, half_width, pen.R, pen.G, pen.B, alpha, alpha);
	} else if (target.Gpu) {
		// Drawn after the zoom, in display pixels: the footprint's edges and crosses stay sharp instead of growing into steps.
		UnitInd_Line(x0, y0, x1, y1, UnitInd_Is_Zoomed() ? half_width * UnitInd_Scale() : half_width, pen.R, pen.G, pen.B, alpha);
	} else {
		Cpu_Stroke(target, x0, y0, x1, y1, half_width, pen, alpha);
	}
}


/*
 * Opens the place the grid is drawn into. GPU world view (gpusprite.h GpuSprite_Skip_Cpu):
 * ground-layer grids go to GPU_FX_GROUND (drawn before sprites/3D meshes so units and buildings
 * stand cleanly above the grid); cursor footprints and wall runs go to the GPU overlay list
 * (above objects and shroud). Normal display path: the composite is locked at the tactical view's
 * top left (a nested lock of the frame's own).
 */
bool Open_Target(GridTarget & target, Surface & composite, bool on_ground = false)
{
	target.Gpu = GpuSprite_Skip_Cpu;
	target.Ground = target.Gpu && on_ground && GpuPost_Fx_Recording();
	target.Fast = Pixel_Format().Is565;
	target.Base = NULL;
	target.Stride = 0;
	target.Width = TacticalRect.Width;
	target.Height = TacticalRect.Height;
	if (target.Gpu) {
		return(true);
	}
	void * base = NULL;
	{
		CompositeDirtyKnownLockScope known_lock;
		base = composite.Lock(Point2D(TacticalRect.X, TacticalRect.Y));
	}
	if (base == NULL) {
		return(false);
	}
	target.Base = (unsigned char *)base;
	target.Stride = composite.Stride();
	return(true);
}


void Close_Target(GridTarget const & target, Surface & composite)
{
	if (!target.Gpu) {
		composite.Unlock();
	}
}


// Normal display path: the next frame restores what is drawn here (compositedirty.h), and the
// strokes drawn inside an interface scope are named to it (video.h).
void Mark_Box(GridTarget const & target, Surface & composite, float const px[4], float const py[4], int pad, bool interface_pixels)
{
	if (target.Gpu) {
		return;
	}
	int const x0 = std::max((int)std::floor(std::min(std::min(px[0], px[1]), std::min(px[2], px[3]))) - pad, 0);
	int const y0 = std::max((int)std::floor(std::min(std::min(py[0], py[1]), std::min(py[2], py[3]))) - pad, 0);
	int const x1 = std::min((int)std::ceil(std::max(std::max(px[0], px[1]), std::max(px[2], px[3]))) + pad, target.Width);
	int const y1 = std::min((int)std::ceil(std::max(std::max(py[0], py[1]), std::max(py[2], py[3]))) + pad, target.Height);
	if (x1 <= x0 || y1 <= y0) {
		return;
	}
	CompositeDirty_Mark_Surface(&composite, Rect(TacticalRect.X + x0, TacticalRect.Y + y0, x1 - x0, y1 - y0));
	if (interface_pixels) {
		Video_Ui_Scope_Rect(TacticalRect.X + x0, TacticalRect.Y + y0, x1 - x0, y1 - y0);
	}
}


// A point of the cell's quad: u runs from the north corner to the east one, v to the west one.
inline void Quad_Point(float const px[4], float const py[4], float u, float v, float & x, float & y)
{
	float const n = (1.0f - u) * (1.0f - v);
	float const e = u * (1.0f - v);
	float const s = u * v;
	float const w = (1.0f - u) * v;
	x = px[0] * n + px[1] * e + px[2] * s + px[3] * w;
	y = py[0] * n + py[1] * e + py[2] * s + py[3] * w;
}


// One cursor cell's fill and its mark: green, amber/blue (levelled), red with a cross, or amber with a diamond (movable).
void Paint_Foot_Cell(GridTarget const & target, float const px[4], float const py[4], bool valid, bool movable, int level_dir = 0)
{
	static GridPen const foot_valid(BUILDGRID_FOOT_VALID);
	static GridPen const foot_invalid(BUILDGRID_FOOT_INVALID);
	static GridPen const foot_cross(BUILDGRID_FOOT_CROSS);
	static GridPen const foot_movable(BUILDGRID_FOOT_MOVABLE);
	static GridPen const foot_cut(BUILDGRID_FOOT_LEVEL_CUT);
	static GridPen const foot_fill(BUILDGRID_FOOT_LEVEL_FILL);
	if (movable) {
		Draw_Fill(target, px, py, foot_movable, BUILDGRID_FOOT_INVALID_ALPHA);
		static float const diamond[4][2] = { { 0.5f, 0.28f }, { 0.72f, 0.5f }, { 0.5f, 0.72f }, { 0.28f, 0.5f } };
		for (int k = 0; k < 4; k++) {
			int const j = (k + 1) & 3;
			float ax, ay, bx, by;
			Quad_Point(px, py, diamond[k][0], diamond[k][1], ax, ay);
			Quad_Point(px, py, diamond[j][0], diamond[j][1], bx, by);
			Draw_Stroke(target, ax, ay, bx, by, BUILDGRID_FOOT_CROSS_HALF_WIDTH, foot_cross, BUILDGRID_FOOT_CROSS_ALPHA);
		}
		return;
	}
	if (valid && level_dir != 0) {
		Draw_Fill(target, px, py, level_dir < 0 ? foot_cut : foot_fill, BUILDGRID_FOOT_LEVEL_ALPHA);
		return;
	}
	Draw_Fill(target, px, py, valid ? foot_valid : foot_invalid, valid ? BUILDGRID_FOOT_VALID_ALPHA : BUILDGRID_FOOT_INVALID_ALPHA);

	// A cell that refuses carries a cross as well as its red, so it is told from a good cell by its pattern too.
	if (!valid) {
		static float const cross[2][4] = {
			{ 0.30f, 0.30f, 0.70f, 0.70f },		// North corner toward the south one...
			{ 0.70f, 0.30f, 0.30f, 0.70f }		// ...and east toward west.
		};
		for (int arm = 0; arm < 2; arm++) {
			float ax, ay, bx, by;
			Quad_Point(px, py, cross[arm][0], cross[arm][1], ax, ay);
			Quad_Point(px, py, cross[arm][2], cross[arm][3], bx, by);
			Draw_Stroke(target, ax, ay, bx, by, BUILDGRID_FOOT_CROSS_HALF_WIDTH, foot_cross, BUILDGRID_FOOT_CROSS_ALPHA);
		}
	}
}


// The footprint under the cursor, top left cell and size, while the cursor is on the view.
bool Cursor_Footprint(BuildingTypeClass const * type, int & x0, int & y0, int & x1, int & y1)
{
	if (Map.CursorSize == NULL || Map.ZoneCell == CELL_NONE || MouseCursor == NULL) {
		return(false);
	}
	Point2D mouse;
	if (!Camera_Zoom_Mouse(mouse)) {
		return(false);
	}
	Cell const anchor = Map.ZoneCell + Map.ZoneOffset;
	x0 = anchor.X;
	y0 = anchor.Y;
	x1 = anchor.X + std::max(type->Width(), 1) - 1;
	y1 = anchor.Y + std::max(type->Height(), 1) - 1;
	return(true);
}

}	// namespace


void BuildGrid_Draw(Surface & composite)
{
	/*
	 * Only while the local player carries a structure to place: a building type of the player's
	 * own, and not an upgrade (which goes onto a building, wherever that stands).
	 */
	if (Debug_Map || PlayerPtr == NULL || TacticalMap == NULL || Map.PendingObject == NULL || Map.PendingObject->RTTI != RTTI_BUILDINGTYPE) {
		_Field.Valid = false;
		return;
	}
	BuildingTypeClass * type = (BuildingTypeClass *)Map.PendingObject;
	if (Map.PendingHouse != PlayerPtr->HeapID || !type->PowersUpBuilding.empty()) {
		_Field.Valid = false;
		return;
	}
	if (&composite != CompositeSurface || composite.Bytes_Per_Pixel() != 2) {
		return;
	}

	/*
	 * The distance field: when placement starts, the type changes, the player's buildings change
	 * or the view leaves the covered cells. A wall joins the player's own walls, which are not
	 * buildings, so its field is also worked out again on the refresh.
	 */
	int vx0 = 0, vy0 = 0, vx1 = 0, vy1 = 0;
	if (!View_Cell_Box(vx0, vy0, vx1, vy1)) {
		return;
	}
	unsigned const signature = Base_Signature();
	bool const removing = PavePlan::Brush_Type() == type && PavePlan::Brush_Removing();
	bool const refresh = (Frame - _Field.CellsFrame >= BUILDGRID_REFRESH_FRAMES || Frame < _Field.CellsFrame || _Field.Removing != removing);
	_Field.Removing = removing;
	bool rebuild = !_Field.Valid || _Field.Type != type || _Field.Signature != signature
		|| std::max(vx0, 0) < _Field.KeepX0 || std::max(vy0, 0) < _Field.KeepY0
		|| std::min(vx1, MAP_CELL_W - 1) > _Field.KeepX1 || std::min(vy1, MAP_CELL_H - 1) > _Field.KeepY1;
	if (!rebuild && type->IsWall && refresh) {
		rebuild = true;
	}
	if (rebuild) {
		Rebuild_Field(type, vx0, vy0, vx1, vy1);
		_Field.Valid = true;
		_Field.Type = type;
		_Field.Signature = signature;
		_Field.FieldFrame = Frame;
	}
	if (rebuild || refresh) {
		Rebuild_Cells(type);
		_Field.CellsFrame = Frame;
	}
	if (_Field.Cells.empty()) {
		return;
	}

	GridTarget target;
	if (!Open_Target(target, composite, true)) {
		return;
	}

	static GridPen const build_fill(BUILDGRID_BUILD_FILL);
	static GridPen const build_line(BUILDGRID_BUILD_LINE);
	static GridPen const blocked_line(BUILDGRID_BLOCKED_LINE);
	static GridPen const blocked_mark(BUILDGRID_BLOCKED_MARK);
	static GridPen const boundary(BUILDGRID_BOUNDARY);

	// The footprint's own cells are the placement cursor's (BuildGrid_Footprint_Cell); a pavement brush's are the brush's.
	int fx0 = 0, fy0 = 0, fx1 = -1, fy1 = -1;
	bool const has_footprint = (PavePlan::Brush_Type() == type) ? PavePlan::Brush_Cells(fx0, fy0, fx1, fy1) : Cursor_Footprint(type, fx0, fy0, fx1, fy1);

	/*
	 * The cells on screen, their corners moved from map pixels to the view (pixel centres at +0.5).
	 */
	struct ScreenCell {
		GridCell const * Item;
		float X[4];
		float Y[4];
	};
	static std::vector<ScreenCell> shown;
	shown.clear();
	float const scroll_x = (float)TacticalMap->TacPixelX - 0.5f;
	float const scroll_y = (float)TacticalMap->TacPixelY - 0.5f;
	float const view_w = (float)target.Width;
	float const view_h = (float)target.Height;
	for (GridCell const & item : _Field.Cells) {
		if (has_footprint && item.Where.X >= fx0 && item.Where.X <= fx1 && item.Where.Y >= fy0 && item.Where.Y <= fy1) {
			continue;
		}
		ScreenCell cell;
		cell.Item = &item;
		float minx = 1.0e9f, miny = 1.0e9f, maxx = -1.0e9f, maxy = -1.0e9f;
		for (int k = 0; k < 4; k++) {
			cell.X[k] = (float)item.AX[k] - scroll_x;
			cell.Y[k] = (float)item.AY[k] - scroll_y;
			minx = std::min(minx, cell.X[k]);
			miny = std::min(miny, cell.Y[k]);
			maxx = std::max(maxx, cell.X[k]);
			maxy = std::max(maxy, cell.Y[k]);
		}
		if (maxx < -2.0f || maxy < -2.0f || minx > view_w + 2.0f || miny > view_h + 2.0f) {
			continue;
		}
		shown.push_back(cell);
	}

	/*
	 * Everything here is interface (video.h interface scopes): each cell names its own pixels,
	 * and no weather grade, cloud, dust veil, flash or shroud haze reaches them, which is also
	 * what the GPU world view's overlay lists do, so both paths give the same picture. The
	 * objects drawn afterwards still cover the grid. Tints first, then the lines over them.
	 */
	{
		VideoUiScope scope;
		for (ScreenCell const & cell : shown) {
			Mark_Box(target, composite, cell.X, cell.Y, 2, true);
			if (cell.Item->State == GRID_BUILD) {
				Draw_Fill(target, cell.X, cell.Y, build_fill, BUILDGRID_BUILD_FILL_ALPHA * cell.Item->Strength);
			}
		}
		for (ScreenCell const & cell : shown) {
			GridCell const & item = *cell.Item;
			bool const quiet = (item.State == GRID_BLOCKED || item.State == GRID_OPEN);
			GridPen const & pen = quiet ? blocked_line : build_line;
			float const alpha = item.Strength * ((item.State == GRID_BUILD) ? BUILDGRID_BUILD_LINE_ALPHA
				: quiet ? BUILDGRID_BLOCKED_LINE_ALPHA : BUILDGRID_EDGE_LINE_ALPHA / BUILDGRID_FAR_STRENGTH);

			// One thin line per edge; an edge on the boundary is left to the boundary line below.
			if (!(item.Boundary & 1)) {
				Draw_Hairline(target, cell.X[0], cell.Y[0], cell.X[1], cell.Y[1], pen, alpha);
			}
			if (!(item.Boundary & 8)) {
				Draw_Hairline(target, cell.X[3], cell.Y[3], cell.X[0], cell.Y[0], pen, alpha);
			}
			if ((item.Edges & GRID_EDGE_SE) && !(item.Boundary & 2)) {
				Draw_Hairline(target, cell.X[1], cell.Y[1], cell.X[2], cell.Y[2], pen, alpha);
			}
			if ((item.Edges & GRID_EDGE_SW) && !(item.Boundary & 4)) {
				Draw_Hairline(target, cell.X[2], cell.Y[2], cell.X[3], cell.Y[3], pen, alpha);
			}

			/*
			 * Blocked: a small thin cross in the middle of the cell, so a blocked cell is marked
			 * by its pattern as well as its colour and the ground still shows round it.
			 */
			if (item.State == GRID_BLOCKED) {
				float const mark_alpha = BUILDGRID_BLOCKED_MARK_ALPHA * item.Strength;
				float const lo = 0.5f - BUILDGRID_BLOCKED_MARK_SIZE;
				float const hi = 0.5f + BUILDGRID_BLOCKED_MARK_SIZE;
				float ax, ay, bx, by;
				Quad_Point(cell.X, cell.Y, lo, lo, ax, ay);
				Quad_Point(cell.X, cell.Y, hi, hi, bx, by);
				Draw_Hairline(target, ax, ay, bx, by, blocked_mark, mark_alpha);
				Quad_Point(cell.X, cell.Y, hi, lo, ax, ay);
				Quad_Point(cell.X, cell.Y, lo, hi, bx, by);
				Draw_Hairline(target, ax, ay, bx, by, blocked_mark, mark_alpha);
			}
		}

		// The edge of the build area: one clear line, the same strength all the way round.
		for (ScreenCell const & cell : shown) {
			if (cell.Item->Boundary == 0) {
				continue;
			}
			for (int k = 0; k < 4; k++) {
				if (cell.Item->Boundary & (1 << k)) {
					int const j = (k + 1) & 3;
					Draw_Stroke(target, cell.X[k], cell.Y[k], cell.X[j], cell.Y[j], BUILDGRID_BOUNDARY_HALF_WIDTH, boundary, BUILDGRID_BOUNDARY_ALPHA);
				}
			}
		}
	}

	Close_Target(target, composite);
}


bool BuildGrid_Footprint_Cell(CellClass const & cell, bool valid, bool after_objects, bool movable, int level_dir, bool affordable)
{
	movable = movable && !valid;
	if (Debug_Map || PlayerPtr == NULL || TacticalMap == NULL || Map.PendingObject == NULL || Map.PendingObject->RTTI != RTTI_BUILDINGTYPE) {
		return(false);
	}
	Surface * composite = LogicalSurface;
	if (composite == NULL || composite != CompositeSurface || composite->Bytes_Per_Pixel() != 2) {
		return(false);
	}

	// A planned wall run is shown (buildplan.h): the run holds the cursor's cell.
	if (BuildPlan::Run_Shown()) {
		return(true);
	}

	/*
	 * The cursor is drawn twice a frame, before the objects and after them. The first time round
	 * only collects which cells make up the footprint and whether each accepts the structure;
	 * the second draws them, over the objects, with the whole footprint known.
	 */
	if (!after_objects) {
		if (_FootDrawing) {
			_FootCount = 0;
			_FootDrawing = false;
		}
		for (int index = 0; index < _FootCount; index++) {
			if (_Foot[index].Where == cell.CellID) {
				_Foot[index].Valid = valid;
				_Foot[index].Movable = movable;
				_Foot[index].Affordable = affordable;
				return(true);
			}
		}
		if (_FootCount < BUILDGRID_MAX_FOOTPRINT) {
			_Foot[_FootCount].Where = cell.CellID;
			_Foot[_FootCount].Valid = valid;
			_Foot[_FootCount].Movable = movable;
			_Foot[_FootCount].Affordable = affordable;
			_FootCount++;
		}
		return(true);
	}
	_FootDrawing = true;

	bool all_valid = Map.ProximityCheck && Map.ShroudCheck;
	auto in_footprint = [&](int x, int y) -> bool {
		for (int index = 0; index < _FootCount; index++) {
			if (_Foot[index].Where.X == x && _Foot[index].Where.Y == y) {
				return(true);
			}
		}
		return(false);
	};
	bool waits = false;
	for (int index = 0; index < _FootCount; index++) {
		all_valid = all_valid && (_Foot[index].Valid || _Foot[index].Movable) && _Foot[index].Affordable;
		waits = waits || _Foot[index].Movable;
	}

	GridTarget target;
	if (!Open_Target(target, *composite)) {
		return(false);
	}

	static GridPen const outline_valid(BUILDGRID_OUTLINE_VALID);
	static GridPen const outline_invalid(BUILDGRID_OUTLINE_INVALID);

	// The cell's corners on the ground, ramps and cliffs included (pixel centres at +0.5).
	static int const corner_x[4] = { 0, CELL_LEPTON_W - 1, CELL_LEPTON_W - 1, 0 };
	static int const corner_y[4] = { 0, 0, CELL_LEPTON_H - 1, CELL_LEPTON_H - 1 };
	static int const corner_px[4] = { 0, CELL_LEPTON_W, CELL_LEPTON_W, 0 };
	static int const corner_py[4] = { 0, 0, CELL_LEPTON_H, CELL_LEPTON_H };
	float px[4];
	float py[4];
	for (int k = 0; k < 4; k++) {
		LEPTON const z = cell.Get_Height(Point2D(corner_x[k], corner_y[k]));
		Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(Coord(cell.CellID.X * CELL_LEPTON_W + corner_px[k], cell.CellID.Y * CELL_LEPTON_H + corner_py[k], z));
		px[k] = (float)(pixel.X - TacticalMap->TacPixelX) + 0.5f;
		py[k] = (float)(pixel.Y - TacticalMap->TacPixelY) + 0.5f;
	}

	// Interface: the caller (Tactical::Draw_Placement) holds the scope; the cell names its pixels.
	Mark_Box(target, *composite, px, py, (int)std::ceil(BUILDGRID_OUTLINE_HALF_WIDTH + 1.0f), true);

	/*
	 * Under the shroud the cell is laid on black first: the interface is drawn over the shroud,
	 * and a translucent cell must not let the unexplored ground under it show through.
	 */
	{
		Coord center(cell.CellID);
		center.Z = Map.Get_Height_GL(center);
		if (Map.Is_Shrouded_Apparent(center)) {
			static GridPen const black(GridRGB{ 0, 0, 0 });
			Draw_Fill(target, px, py, black, 1.0f);
		}
	}
	static GridPen const foot_movable(BUILDGRID_FOOT_MOVABLE);
	Paint_Foot_Cell(target, px, py, valid, movable, level_dir);

	/*
	 * The outline round the whole footprint: this cell's edges that face out of it, in the one
	 * colour that says whether the structure can be placed here at all.
	 */
	static int const edge_dx[4] = { 0, 1, 0, -1 };		// The neighbour across the north east, south east, south west and north west edge.
	static int const edge_dy[4] = { -1, 0, 1, 0 };
	GridPen const & outline = all_valid ? (waits ? foot_movable : outline_valid) : outline_invalid;
	for (int k = 0; k < 4; k++) {
		if (in_footprint(cell.CellID.X + edge_dx[k], cell.CellID.Y + edge_dy[k])) {
			continue;
		}
		int const j = (k + 1) & 3;
		Draw_Stroke(target, px[k], py[k], px[j], py[j], BUILDGRID_OUTLINE_HALF_WIDTH, outline, BUILDGRID_OUTLINE_ALPHA);
	}

	Close_Target(target, *composite);
	return(true);
}


/*
 * A marked zone (buildgrid.h): the grid's look for a zone that is not about placement. The
 * zone is small (the King of the Hill hill is a few cells across), so its cells are found
 * again every frame; there is nothing to cache.
 */
static void Draw_Zone_Cells(Surface & composite, int x0, int y0, int x1, int y1, std::function<bool(int, int)> const & in_zone, bool has_centre, Cell const & center, int radius, BuildGridZoneStyle const & style)
{
	if (Debug_Map || PlayerPtr == NULL || TacticalMap == NULL) {
		return;
	}
	if (&composite != CompositeSurface || composite.Bytes_Per_Pixel() != 2) {
		return;
	}

	static int const corner_x[4] = { 0, CELL_LEPTON_W - 1, CELL_LEPTON_W - 1, 0 };
	static int const corner_y[4] = { 0, 0, CELL_LEPTON_H - 1, CELL_LEPTON_H - 1 };
	static int const corner_px[4] = { 0, CELL_LEPTON_W, CELL_LEPTON_W, 0 };
	static int const corner_py[4] = { 0, 0, CELL_LEPTON_H, CELL_LEPTON_H };
	static int const across_x[4] = { 0, 1, 0, -1 };		// The neighbours across the north east, south east, south west and north west edges.
	static int const across_y[4] = { -1, 0, 1, 0 };

	struct ZoneCell {
		float X[4];
		float Y[4];
		unsigned char Boundary;		// Bit k: the edge from corner k to the next is the zone's edge.
		bool Inner;					// Inside the progress fill.
		bool Centre;
	};
	static std::vector<ZoneCell> cells;
	cells.clear();

	float const scroll_x = (float)TacticalMap->TacPixelX - 0.5f;
	float const scroll_y = (float)TacticalMap->TacPixelY - 0.5f;
	float const view_w = (float)TacticalRect.Width;
	float const view_h = (float)TacticalRect.Height;
	float const progress = std::clamp(style.Progress, 0.0f, 1.0f);

	for (int my = y0; my <= y1; my++) {
		for (int mx = x0; mx <= x1; mx++) {
			if (mx < 0 || my < 0 || mx >= MAP_CELL_W || my >= MAP_CELL_H || !in_zone(mx, my)) {
				continue;
			}
			Cell const cell((short)mx, (short)my);
			if (!Map.In_Radar(cell)) {
				continue;
			}
			CellClass * cellptr = &Map[cell];
			if (!Map.In_Local_Radar(cellptr)) {
				continue;
			}
			Coord middle(cell);
			middle.Z = Map.Get_Height_GL(middle);
			if (Map.Is_Shrouded_Apparent(middle)) {
				continue;
			}

			ZoneCell item;
			item.Boundary = 0;
			for (int k = 0; k < 4; k++) {
				if (!in_zone(mx + across_x[k], my + across_y[k])) {
					item.Boundary |= (unsigned char)(1 << k);
				}
			}
			int const distance = has_centre ? Distance(cell, center) : 0;
			item.Inner = has_centre && progress > 0.0f && (float)distance < progress * (float)(radius + 1);
			item.Centre = has_centre && (distance == 0);

			float minx = 1.0e9f, miny = 1.0e9f, maxx = -1.0e9f, maxy = -1.0e9f;
			for (int k = 0; k < 4; k++) {
				LEPTON const z = cellptr->Get_Height(Point2D(corner_x[k], corner_y[k]));
				Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(Coord(cell.X * CELL_LEPTON_W + corner_px[k], cell.Y * CELL_LEPTON_H + corner_py[k], z));
				item.X[k] = (float)pixel.X - scroll_x;
				item.Y[k] = (float)pixel.Y - scroll_y;
				minx = std::min(minx, item.X[k]);
				miny = std::min(miny, item.Y[k]);
				maxx = std::max(maxx, item.X[k]);
				maxy = std::max(maxy, item.Y[k]);
			}
			if (maxx < -2.0f || maxy < -2.0f || minx > view_w + 2.0f || miny > view_h + 2.0f) {
				continue;
			}
			cells.push_back(item);
		}
	}
	if (cells.empty()) {
		return;
	}

	GridTarget target;
	if (!Open_Target(target, composite, true)) {
		return;
	}

	GridPen const pen(GridRGB{ std::clamp(style.Red, 0, 255), std::clamp(style.Green, 0, 255), std::clamp(style.Blue, 0, 255) });
	GridPen const light(GridRGB{ (style.Red + 2 * 255) / 3, (style.Green + 2 * 255) / 3, (style.Blue + 2 * 255) / 3 });

	{
		VideoUiScope scope;
		for (ZoneCell const & cell : cells) {
			Mark_Box(target, composite, cell.X, cell.Y, 3, true);
			float const alpha = cell.Inner ? style.ProgressAlpha : style.FillAlpha;
			if (alpha > 0.0f) {
				Draw_Fill(target, cell.X, cell.Y, pen, alpha);
			}
		}

		// Every edge inside the zone is the north east or north west edge of exactly one cell.
		for (ZoneCell const & cell : cells) {
			if (!(cell.Boundary & 1)) {
				Draw_Hairline(target, cell.X[0], cell.Y[0], cell.X[1], cell.Y[1], light, style.LineAlpha);
			}
			if (!(cell.Boundary & 8)) {
				Draw_Hairline(target, cell.X[3], cell.Y[3], cell.X[0], cell.Y[0], light, style.LineAlpha);
			}
		}

		for (ZoneCell const & cell : cells) {
			for (int k = 0; k < 4; k++) {
				if (cell.Boundary & (1 << k)) {
					int const j = (k + 1) & 3;
					Draw_Stroke(target, cell.X[k], cell.Y[k], cell.X[j], cell.Y[j], style.EdgeHalfWidth, light, style.EdgeAlpha);
				}
			}
			if (cell.Centre) {
				// A small diamond in the middle cell: the crown of the zone.
				static float const diamond[4][2] = { { 0.5f, 0.12f }, { 0.88f, 0.5f }, { 0.5f, 0.88f }, { 0.12f, 0.5f } };
				for (int k = 0; k < 4; k++) {
					int const j = (k + 1) & 3;
					float ax, ay, bx, by;
					Quad_Point(cell.X, cell.Y, diamond[k][0], diamond[k][1], ax, ay);
					Quad_Point(cell.X, cell.Y, diamond[j][0], diamond[j][1], bx, by);
					Draw_Stroke(target, ax, ay, bx, by, style.EdgeHalfWidth, light, style.EdgeAlpha);
				}
			}
		}
	}

	Close_Target(target, composite);
}


void BuildGrid_Draw_Zone(Surface & composite, Cell const & center, int radius, BuildGridZoneStyle const & style)
{
	radius = std::clamp(radius, 0, 16);
	auto in_zone = [&](int x, int y) {
		return(Distance(Cell((short)x, (short)y), center) <= radius);
	};
	Draw_Zone_Cells(composite, center.X - radius, center.Y - radius, center.X + radius, center.Y + radius, in_zone, true, center, radius, style);
}


void BuildGrid_Draw_Marks(Surface & composite, BuildGridMark const * marks, int count)
{
	if (marks == NULL || count <= 0 || Debug_Map || PlayerPtr == NULL || TacticalMap == NULL) {
		return;
	}
	if (&composite != CompositeSurface || composite.Bytes_Per_Pixel() != 2) {
		return;
	}

	static int const corner_x[4] = { 0, CELL_LEPTON_W - 1, CELL_LEPTON_W - 1, 0 };
	static int const corner_y[4] = { 0, 0, CELL_LEPTON_H - 1, CELL_LEPTON_H - 1 };
	static int const corner_px[4] = { 0, CELL_LEPTON_W, CELL_LEPTON_W, 0 };
	static int const corner_py[4] = { 0, 0, CELL_LEPTON_H, CELL_LEPTON_H };

	GridTarget target;
	if (!Open_Target(target, composite, true)) {
		return;
	}

	float const scroll_x = (float)TacticalMap->TacPixelX - 0.5f;
	float const scroll_y = (float)TacticalMap->TacPixelY - 0.5f;
	float const view_w = (float)TacticalRect.Width;
	float const view_h = (float)TacticalRect.Height;

	{
		VideoUiScope scope;
		for (int index = 0; index < count; index++) {
			BuildGridMark const & mark = marks[index];
			Cell const cell(mark.X, mark.Y);
			if (!Map.In_Radar(cell)) {
				continue;
			}
			CellClass * cellptr = &Map[cell];
			Coord middle(cell);
			middle.Z = Map.Get_Height_GL(middle);
			if (Map.Is_Shrouded_Apparent(middle)) {
				continue;
			}

			float px[4];
			float py[4];
			float minx = 1.0e9f, miny = 1.0e9f, maxx = -1.0e9f, maxy = -1.0e9f;
			for (int k = 0; k < 4; k++) {
				LEPTON const z = (mark.Level >= 0) ? (LEPTON)(mark.Level * LEVEL_LEPTON_H) : cellptr->Get_Height(Point2D(corner_x[k], corner_y[k]));
				Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(Coord(cell.X * CELL_LEPTON_W + corner_px[k], cell.Y * CELL_LEPTON_H + corner_py[k], z));
				px[k] = (float)pixel.X - scroll_x;
				py[k] = (float)pixel.Y - scroll_y;
				minx = std::min(minx, px[k]);
				miny = std::min(miny, py[k]);
				maxx = std::max(maxx, px[k]);
				maxy = std::max(maxy, py[k]);
			}
			if (maxx < -2.0f || maxy < -2.0f || minx > view_w + 2.0f || miny > view_h + 2.0f) {
				continue;
			}

			GridPen const pen(GridRGB{ mark.Red, mark.Green, mark.Blue });
			Mark_Box(target, composite, px, py, 3, true);
			if (mark.FillAlpha > 0.0f) {
				Draw_Fill(target, px, py, pen, mark.FillAlpha);
			}
			if (mark.EdgeAlpha > 0.0f) {
				for (int k = 0; k < 4; k++) {
					int const j = (k + 1) & 3;
					Draw_Stroke(target, px[k], py[k], px[j], py[j], 0.6f, pen, mark.EdgeAlpha);
				}
			}
			if (mark.Cross) {
				static GridPen const cross_pen(BUILDGRID_FOOT_CROSS);
				static float const cross[2][4] = {
					{ 0.30f, 0.30f, 0.70f, 0.70f },
					{ 0.70f, 0.30f, 0.30f, 0.70f }
				};
				for (int arm = 0; arm < 2; arm++) {
					float ax, ay, bx, by;
					Quad_Point(px, py, cross[arm][0], cross[arm][1], ax, ay);
					Quad_Point(px, py, cross[arm][2], cross[arm][3], bx, by);
					Draw_Stroke(target, ax, ay, bx, by, BUILDGRID_FOOT_CROSS_HALF_WIDTH, cross_pen, BUILDGRID_FOOT_CROSS_ALPHA);
				}
			}
		}
	}

	Close_Target(target, composite);
}


void BuildGrid_Draw_Run(Surface & composite, BuildGridRunCell const * cells, int count)
{
	if (cells == NULL || count <= 0 || Debug_Map || PlayerPtr == NULL || TacticalMap == NULL) {
		return;
	}
	if (&composite != CompositeSurface || composite.Bytes_Per_Pixel() != 2) {
		return;
	}
	count = std::min(count, BUILDGRID_MAX_RUN);

	// Cells under the shroud are left out of the run altogether, so the outline closes round what shows.
	std::vector<int> keys;
	std::vector<BuildGridRunCell> shown;
	keys.reserve(count);
	shown.reserve(count);
	bool any_valid = false;
	for (int index = 0; index < count; index++) {
		Cell const cell(cells[index].X, cells[index].Y);
		if (!Map.In_Radar(cell)) {
			continue;
		}
		Coord middle(cell);
		middle.Z = Map.Get_Height_GL(middle);
		if (Map.Is_Shrouded_Apparent(middle)) {
			continue;
		}
		keys.push_back(((int)cell.X << 16) | (unsigned short)cell.Y);
		shown.push_back(cells[index]);
		any_valid = any_valid || cells[index].Valid;
	}
	if (shown.empty()) {
		return;
	}
	std::sort(keys.begin(), keys.end());
	auto in_run = [&keys](int x, int y) {
		return(std::binary_search(keys.begin(), keys.end(), (x << 16) | (unsigned short)y));
	};

	static int const corner_x[4] = { 0, CELL_LEPTON_W - 1, CELL_LEPTON_W - 1, 0 };
	static int const corner_y[4] = { 0, 0, CELL_LEPTON_H - 1, CELL_LEPTON_H - 1 };
	static int const corner_px[4] = { 0, CELL_LEPTON_W, CELL_LEPTON_W, 0 };
	static int const corner_py[4] = { 0, 0, CELL_LEPTON_H, CELL_LEPTON_H };
	static int const edge_dx[4] = { 0, 1, 0, -1 };		// The neighbour across the north east, south east, south west and north west edge.
	static int const edge_dy[4] = { -1, 0, 1, 0 };
	static GridPen const outline_valid(BUILDGRID_OUTLINE_VALID);
	static GridPen const outline_invalid(BUILDGRID_OUTLINE_INVALID);
	GridPen const & outline = any_valid ? outline_valid : outline_invalid;

	GridTarget target;
	if (!Open_Target(target, composite)) {
		return;
	}

	float const scroll_x = (float)TacticalMap->TacPixelX - 0.5f;
	float const scroll_y = (float)TacticalMap->TacPixelY - 0.5f;
	float const view_w = (float)TacticalRect.Width;
	float const view_h = (float)TacticalRect.Height;

	{
		VideoUiScope scope;
		for (BuildGridRunCell const & item : shown) {
			Cell const cell(item.X, item.Y);
			CellClass * cellptr = &Map[cell];
			float px[4];
			float py[4];
			float minx = 1.0e9f, miny = 1.0e9f, maxx = -1.0e9f, maxy = -1.0e9f;
			for (int k = 0; k < 4; k++) {
				LEPTON const z = cellptr->Get_Height(Point2D(corner_x[k], corner_y[k]));
				Point2D const pixel = TacticalMap->Coord_To_Pixel_Absolute(Coord(cell.X * CELL_LEPTON_W + corner_px[k], cell.Y * CELL_LEPTON_H + corner_py[k], z));
				px[k] = (float)pixel.X - scroll_x;
				py[k] = (float)pixel.Y - scroll_y;
				minx = std::min(minx, px[k]);
				miny = std::min(miny, py[k]);
				maxx = std::max(maxx, px[k]);
				maxy = std::max(maxy, py[k]);
			}
			if (maxx < -2.0f || maxy < -2.0f || minx > view_w + 2.0f || miny > view_h + 2.0f) {
				continue;
			}
			Mark_Box(target, composite, px, py, (int)std::ceil(BUILDGRID_OUTLINE_HALF_WIDTH + 1.0f), true);
			Paint_Foot_Cell(target, px, py, item.Valid, false);
			for (int k = 0; k < 4; k++) {
				if (in_run(item.X + edge_dx[k], item.Y + edge_dy[k])) {
					continue;
				}
				int const j = (k + 1) & 3;
				Draw_Stroke(target, px[k], py[k], px[j], py[j], BUILDGRID_OUTLINE_HALF_WIDTH, outline, BUILDGRID_OUTLINE_ALPHA);
			}
		}
	}

	Close_Target(target, composite);
}


/*
 * The ground around each selected MCV in which the Construction Yard it would deploy into
 * could put a structure of the yard's own adjacency, in the zone look at a fraction of its
 * strength.
 */
void BuildGrid_Draw_Deploy_Preview(Surface & composite)
{
	struct Footprint {
		int X;
		int Y;
		int W;
		int H;
		int Reach;
		SpeedType Loco;
	};
	static std::vector<Footprint> shown;
	static float level = 0.0f;
	static std::chrono::steady_clock::time_point last_time;

	// GPU world view only; the classic view is unchanged.
	if (PlayerPtr == NULL || TacticalMap == NULL || Debug_Map || !GpuSprite_Skip_Cpu) {
		level = 0.0f;
		return;
	}

	bool selected = false;
	if (Map.PendingObject == NULL) {
		std::vector<Footprint> found;
		for (int index = 0; index < CurrentObject.Count() && found.size() < 8; index++) {
			ObjectClass * object = CurrentObject[index];
			if (object == NULL || object->RTTI != RTTI_UNIT || object->IsInLimbo || object->Owner_HouseClass() != PlayerPtr) {
				continue;
			}
			UnitClass * unit = (UnitClass *)object;
			BuildingTypeClass const * yard = unit->Class->DeploysInto;
			if (yard == NULL || !yard->IsConstructionYard) {
				continue;
			}
			Cell const top_left = Adjacent_Cell(unit->PositionCell, FACING_NW);
			found.push_back(Footprint{ top_left.X, top_left.Y, yard->Width(), yard->Height(), yard->Adjacent + 1, yard->Speed });
		}
		if (!found.empty()) {
			shown = found;
			selected = true;
		}
	}

	std::chrono::steady_clock::time_point const now = std::chrono::steady_clock::now();
	float const dt = std::clamp(std::chrono::duration<float>(now - last_time).count(), 0.0f, 0.1f);
	last_time = now;
	level = selected ? std::min(1.0f, level + dt / 0.15f) : std::max(0.0f, level - dt / 0.15f);
	if (level <= 0.0f || shown.empty()) {
		return;
	}

	auto in_zone = [&](int x, int y) {
		if (x < 0 || y < 0 || x >= MAP_CELL_W || y >= MAP_CELL_H) {
			return(false);
		}
		for (Footprint const & f : shown) {
			bool const in_box = x >= f.X - f.Reach && x < f.X + f.W + f.Reach && y >= f.Y - f.Reach && y < f.Y + f.H + f.Reach;
			bool const in_foot = x >= f.X && x < f.X + f.W && y >= f.Y && y < f.Y + f.H;
			if (!in_box || in_foot) {
				continue;
			}
			CellClass const & here = Map[Cell((short)x, (short)y)];
			if (here.Is_Clear_To_Build(f.Loco, NULL, PlayerPtr) && !here.Is_Set_Closed_To_Building()) {
				return(true);
			}
		}
		return(false);
	};

	int x0 = MAP_CELL_W, y0 = MAP_CELL_H, x1 = 0, y1 = 0;
	for (Footprint const & f : shown) {
		x0 = std::min(x0, f.X - f.Reach);
		y0 = std::min(y0, f.Y - f.Reach);
		x1 = std::max(x1, f.X + f.W + f.Reach - 1);
		y1 = std::max(y1, f.Y + f.H + f.Reach - 1);
	}

	BuildGridZoneStyle style;
	style.Red = 214;
	style.Green = 226;
	style.Blue = 240;
	style.FillAlpha = 0.022f * level;
	style.ProgressAlpha = style.FillAlpha;
	style.LineAlpha = 0.06f * level;
	style.EdgeAlpha = 0.22f * level;
	style.EdgeHalfWidth = 0.60f;
	style.Progress = 0.0f;
	Draw_Zone_Cells(composite, x0, y0, x1, y1, in_zone, false, Cell(), 0, style);
}
