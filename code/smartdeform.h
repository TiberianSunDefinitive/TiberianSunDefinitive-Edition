/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "coord.h"

class CellClass;

bool Deform_Cell(Cell cell, int dir, bool forced = true, int mask = 15);
void Init_Deform_Grid(Cell center, bool forced);
void Init_Deform_Grid_RMG(void);
bool Commit_Deform_Grid_RMG(void);
bool Deform_Cell_RMG(Cell originalcell, int general_direction, bool forced, int pointmask);
int Get_Deformed_Cell_Height(CellClass *cellptr);
int Get_Deformable_Cell_Corners(CellClass *cellptr, int direction);

/// <summary>
/// Reports whether the deform path would reshape this cell for levelling: anything it
/// refuses, plus water and cliff ground, is refused.
/// </summary>
bool Can_Level_Cell(Cell cell);

/// <summary>
/// Writes corner heights, in height levels, to cells as a crater does: each cell flagged in write
/// takes the height of its lowest corner and the ramp its corners give, its objects are set down on
/// the new ground and its smudge is removed. levels and write hold width by height points row by
/// row, the first being the top corner of origin; the flag of a point stands for the cell whose top
/// corner it is. A cell whose corners span more than one level is left alone. Returns true when a
/// cell was written.
/// </summary>
bool Apply_Corner_Levels(Cell origin, int width, int height, int const * levels, unsigned char const * write);
