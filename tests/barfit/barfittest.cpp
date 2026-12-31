/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pins the command bar's group tab numbers: the 40 u group gap, the tab reach on each side, the
// cut corner, Options alone at 72 u, and the fit sums the bar layout checks against the screen.

#include "barfit.h"

#include <cmath>
#include <cstdio>

namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool Near(float a, float b)
{
	return(std::fabs(a - b) < 0.001f);
}

}


int main()
{
	Check(Near(BarFit::GroupGap, 40.0f), "group gap is 40 u");
	Check(Near(BarFit::GroupGap, BarFit::TabPadSquare + BarFit::TabGap + BarFit::TabPadCut), "gap = square reach + clear gap + cut reach");
	Check(Near(BarFit::OptionsSize, 72.0f) && Near(BarFit::ButtonCut, 12.0f), "Options 72 u, button notch 12 u");

	// Control groups: nine cells, 6 u apart, between 36 and 104 u wide, right-anchored at 24 u from the edge.
	Check(Near(BarFit::Team_Cell(1000.0f, 9, 6.0f, 36.0f, 104.0f), 104.0f), "wide room: cells stop at their largest");
	Check(Near(BarFit::Team_Cell(600.0f, 9, 6.0f, 36.0f, 104.0f), 61.0f), "600 u room: floor((600 - 48) / 9) = 61");
	Check(Near(BarFit::Team_Cell(100.0f, 9, 6.0f, 36.0f, 104.0f), 36.0f), "tight room: cells stop at 36 u");
	float const rowwidth = 9 * 104.0f + 6.0f * 8;
	Check(Near(BarFit::Teams_Left(1500.0f, 3816.0f, rowwidth), 3816.0f - rowwidth), "plenty of room: the cells stay right-anchored");
	Check(Near(BarFit::Teams_Left(3000.0f, 3816.0f, rowwidth), 3040.0f), "tight: the cells keep a 40 u group gap from the last left group");
	// Their tab is 8 u left of the first cell, so it clears the previous tab (16 u past its buttons) by 16 u.
	float const tl = BarFit::Teams_Left(3000.0f, 3816.0f, rowwidth);
	Check(Near((tl - BarFit::TabPadSquare) - (3000.0f + BarFit::TabPadCut), BarFit::TabGap), "teams tab clears the last tab by 16 u");

	// Narrow screens: the buttons left of the control groups give up what the groups lack.
	Check(Near(BarFit::Shrink_Factor(1716.0f, 0.0f), 1.0f) && Near(BarFit::Shrink_Factor(1716.0f, -200.0f), 1.0f), "nothing lacking: nothing shrinks");
	Check(Near(1716.0f * BarFit::Shrink_Factor(1716.0f, 229.0f), 1487.0f), "5:4: the buttons give up exactly what is lacking");

	float xy[10];
	BarFit::Tab_Points(24.0f, 96.0f, 96.0f, xy);
	Check(Near(xy[0], 16.0f) && Near(xy[1], 96.0f), "tab foot-left is 8 u left of the buttons, on the bottom edge");
	Check(Near(xy[2], 16.0f) && Near(xy[3], 4.0f), "tab top-left is square at y 4");
	Check(Near(xy[4], 96.0f) && Near(xy[5], 4.0f), "top edge ends 16 u before the right side (cut)");
	Check(Near(xy[6], 112.0f) && Near(xy[7], 20.0f), "cut reaches the right side 16 u down");
	Check(Near(xy[8], 112.0f) && Near(xy[9], 96.0f), "right side is 16 u beyond the buttons");

	// Two neighbouring groups: Options 24..96, next group's first button at 96 + 40.
	float const next_left = 24.0f + 72.0f + BarFit::GroupGap;
	float a[10];
	float b[10];
	BarFit::Tab_Points(24.0f, 96.0f, 96.0f, a);
	BarFit::Tab_Points(next_left, next_left + 392.0f, 96.0f, b);
	Check(Near(b[0] - a[8], BarFit::TabGap), "clear space between two tabs is 16 u");

	// The button column at y 12 sits 8 u under the tab's top: the 16 u cut's edge is 8 u clear of it.
	Check(Near(12.0f - BarFit::TabTop, 8.0f), "buttons start 8 u under the tab top");

	float e[10];
	BarFit::Tab_Edge_Points(24.0f, 96.0f, 96.0f, e);
	Check(Near(e[0], 17.0f) && Near(e[3], 5.0f) && Near(e[6], 111.0f) && Near(e[8], 111.0f), "edge stroke runs 1 u inside the fill");

	std::printf("%s\n", Failures == 0 ? "all passed" : "FAILURES");
	return(Failures == 0 ? 0 : 1);
}
