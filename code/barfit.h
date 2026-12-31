/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Geometry of the command bar's group tabs, in design units (2160 lines): the gap between groups,
// the tab's reach beyond its buttons, its cut corner, and the width sums the bar's fit test uses.
// Pure arithmetic, so a test links it alone.

#pragma once

namespace BarFit {

float const TabTop = 4.0f;			// A tab's top edge; the buttons start 8 u lower.
float const TabPadSquare = 8.0f;	// Reach beyond the buttons on the square (left) side.
float const TabPadCut = 16.0f;		// Reach beyond the buttons on the cut (right) side.
float const TabGap = 16.0f;			// Clear space between two tabs.
float const GroupGap = TabPadSquare + TabGap + TabPadCut;	// 40 u between the buttons of two groups.
float const TabCut = 16.0f;			// The tab's top-right corner.
float const ButtonCut = 12.0f;		// A button's top-right corner (the tab's cut scaled to a 72 u button).
float const OptionsSize = 72.0f;	// Options stands alone, square, without a label.

// Width of one control-group cell when the nine of them share `room` with `cellgap` between them.
inline float Team_Cell(float room, int teams, float cellgap, float least, float most)
{
	float cell = (float)(int)((room - cellgap * (teams - 1)) / teams);
	return(cell < least ? least : (cell > most ? most : cell));
}

// The factor the buttons' widths, `sum` together, take to give up `excess`, so the control groups fit.
inline float Shrink_Factor(float sum, float excess)
{
	return((excess > 0.0f && sum > excess) ? (sum - excess) / sum : 1.0f);
}

// Left edge of the control groups' first cell: right-anchored, but never closer to the last left group
// than one group gap, so the two tabs keep their clear space.
inline float Teams_Left(float left_end, float right_limit, float rowwidth)
{
	float const least = left_end + GroupGap;
	float const anchored = right_limit - rowwidth;
	return(anchored > least ? anchored : least);
}

// The tab behind a group whose buttons span left..right: five corner points for a fill, open at the foot.
inline void Tab_Points(float left, float right, float bottom, float * xy)
{
	float const x0 = left - TabPadSquare;
	float const x1 = right + TabPadCut;
	xy[0] = x0;				xy[1] = bottom;
	xy[2] = x0;				xy[3] = TabTop;
	xy[4] = x1 - TabCut;	xy[5] = TabTop;
	xy[6] = x1;				xy[7] = TabTop + TabCut;
	xy[8] = x1;				xy[9] = bottom;
}

// The same corners pulled 1 u inside, for the 2 u edge stroke (a polyline; the foot stays open).
inline void Tab_Edge_Points(float left, float right, float bottom, float * xy)
{
	Tab_Points(left, right, bottom, xy);
	xy[0] += 1.0f;
	xy[2] += 1.0f;		xy[3] += 1.0f;
	xy[5] += 1.0f;
	xy[6] -= 1.0f;
	xy[8] -= 1.0f;
}

}
