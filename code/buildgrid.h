/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/


#pragma once

class CellClass;
class Surface;


/*
 * Build-area display. While the local player carries a structure to place, a light grid along
 * the cell edges shows the build area: every cell the structure could cover and still be close
 * enough to the player's own base buildings (DisplayClass::Passes_Proximity_Check). The area
 * comes from a per-cell distance field (distance in cells to the nearest own base building),
 * worked out only when placement starts, the type changes, the player's buildings change or the
 * view scrolls away. The grid is light, so the ground stays visible through it, and buildable
 * and blocked are told apart by pattern as well as colour:
 *
 *   in the area and clear    a faint green tint and a thin outline, strongest beside the base;
 *   in the area but blocked  no tint, a fainter outline and a small thin amber cross;
 *   the edge of the area     one clear line;
 *   past the edge            thin grid lines only, fading out over three cells.
 *
 * Nothing is drawn over the shroud, and the grid follows the ground over ramps and cliffs.
 *
 * Draw once a frame into the composite, before the objects (so units and structures draw over
 * it). On the normal display path the tiles are blended into the composite (lines and bars
 * inside an interface scope, so no weather grade or shroud haze reaches them); in the GPU world
 * view they go to the GPU overlay lines and quads. Does nothing unless the local player is
 * placing a structure. Render-only: reads the map, writes nothing the simulation, saves or
 * network can see.
 */
void BuildGrid_Draw(Surface & composite);

/*
 * The footprint under the cursor, called by CellClass::Draw_Placement_Cursor for each cell of
 * it in place of the old cursor shape: valid says whether the cell accepts the structure (the
 * cursor's own test), after_objects which of the frame's two cursor passes this is. A cell that
 * accepts is a green cell, one that refuses a red cell with a cross, and the whole
 * footprint is outlined in green or red by whether the structure can be placed there at all.
 * A refused cell with movable set is held only by the player's own or allied units that will be
 * ordered off (buildplan.h): an amber cell with a small diamond and no cross, and a footprint
 * with such cells and no red one is outlined in amber. Returns false when it draws nothing (the
 * map editor, a surface it cannot blend into); the caller then draws the old shape. Render-only.
 */
bool BuildGrid_Footprint_Cell(CellClass const & cell, bool valid, bool after_objects, bool movable = false, int level_dir = 0, bool affordable = true);

/*
 * A marked zone of the map in the build grid's look, for things that are not placement (the
 * King of the Hill hill, gamemode.h): every cell within radius of the centre (Distance in
 * cells, the test the mode itself uses) gets a light tint and thin cell lines, the zone one
 * clear edge line, and the centre cell a small diamond. Progress (0 to 1) tints the cells from
 * the middle out more strongly, as a fill that grows. Same rules as the grid: nothing over the
 * shroud, follows the ground, under the objects, CPU blend or GPU overlay. Render-only.
 */
struct BuildGridZoneStyle {
	int Red;
	int Green;
	int Blue;
	float FillAlpha;		// The tint over the whole zone.
	float ProgressAlpha;	// The tint over the cells inside Progress.
	float LineAlpha;		// The thin lines between cells.
	float EdgeAlpha;		// The line round the zone and the centre diamond.
	float EdgeHalfWidth;	// Pixels.
	float Progress;			// 0 to 1: share of the radius, from the middle out, tinted with ProgressAlpha.
};
class Cell;
void BuildGrid_Draw_Zone(Surface & composite, Cell const & center, int radius, BuildGridZoneStyle const & style);

/*
 * While the local player has an undeployed MCV selected (and is not carrying a structure), the
 * ground a Construction Yard deployed at the MCV's deploy cell would open for building: the
 * yard's own adjacency around its footprint, clear terrain only. A very faint version of the
 * zone look above, faded in and out over 0.15 s. Render-only.
 */
void BuildGrid_Draw_Deploy_Preview(Surface & composite);

/*
 * Single marked cells in the grid's look (buildplan.h: planned walls, deferred placements;
 * paveplan.h: the pavement's levelling and paint plan): a tint and an outline in the mark's colour, and a cross where
 * Cross is set. Level -1 lays the cell on the ground; a level of 0 or more draws it flat at that
 * height level instead, so a target height can be shown over the ground it will replace. Same
 * rules as the grid: nothing over the shroud, under the objects, CPU blend or GPU overlay.
 * Render-only.
 */
struct BuildGridMark {
	short X;
	short Y;
	unsigned char Red;
	unsigned char Green;
	unsigned char Blue;
	bool Cross;
	float FillAlpha;
	float EdgeAlpha;
	int Level;
};
void BuildGrid_Draw_Marks(Surface & composite, BuildGridMark const * marks, int count);

/*
 * A run of cells drawn as the placement cursor's own cells (buildplan.h: a planned wall run, box
 * or ring): each a green cell, or a red cell with a cross where Valid is clear, and one outline
 * round the whole set on every edge that faces out of it, green when any cell is valid, else
 * red. Up to 400 cells. Same rules as the marks: nothing over the shroud, follows the ground,
 * CPU blend or GPU overlay. Drawn with the cursor, over the objects. Render-only.
 */
struct BuildGridRunCell {
	short X;
	short Y;
	bool Valid;
};
void BuildGrid_Draw_Run(Surface & composite, BuildGridRunCell const * cells, int count);
