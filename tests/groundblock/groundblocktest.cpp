/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks that a thing that fills a block of cells hides the units behind it and none that stands before it, and where
// the soil around a tree ends.

#include "groundblock.h"

#include <cstdio>

using namespace GroundBlock;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-88s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}


/// <summary>
/// How much nearer a unit's pixel is than the ground at the same place: it stands upright with its foot in one row.
/// </summary>
float Unit_Rise(float foot, float row)
{
	return(row <= foot ? (foot - row) * 4.0f / 3.0f + 1.0f : 0.0f);
}


/// <summary>
/// Compares a block with a unit in the middle of every cell around it, over the columns the unit covers.
/// </summary>
/// <param name="reach">How far the unit's foot lies below the middle of its cell.</param>
bool Is_Order_Right(int cells_x, int cells_y, int reach)
{
	int const unit_half_width = 20;
	for (int cy = -1; cy <= cells_y; cy++) {
		for (int cx = -1; cx <= cells_x; cx++) {
			bool const is_before = cx == cells_x || cy == cells_y;
			bool const is_behind = cx == -1 || cy == -1;
			if (is_before == is_behind) {
				continue;		// The block's own cells, and the two beside its side corners.
			}
			int const middle = HALF_CELL_W * (cx - cy);
			float const foot = float(HALF_CELL_H * (cx + cy) + reach);
			for (int column = middle - unit_half_width; column <= middle + unit_half_width; column++) {
				if (column < -HALF_CELL_W * cells_y || column > HALF_CELL_W * cells_x) {
					continue;		// Nothing solid of the block stands there.
				}
				for (int row = int(foot) - 30; row < int(foot) - 2; row++) {
					bool const is_unit_seen = Unit_Rise(foot, float(row)) > Rise(cells_x, cells_y, float(column), float(row), true) + float(NEARER);
					if (is_unit_seen != is_before) {
						return(false);
					}
				}
			}
		}
	}
	return(true);
}

}


int main()
{
	Check(Corner_X(1, 1) == 0 && Corner_Y(1, 1) == 12, "a single cell's lowest corner lies half a cell below its middle");
	Check(Corner_X(1, 2) == -24 && Corner_Y(1, 2) == 24, "two cells along Y reach down to the left");
	Check(Corner_X(2, 1) == 24 && Corner_Y(2, 1) == 24, "two cells along X reach down to the right");
	Check(Corner_X(2, 2) == 0 && Corner_Y(2, 2) == 36, "four cells reach straight down");

	Check(Front_Row(1, 2, -24.0f) == 24.0f && Front_Row(1, 2, -48.0f) == 12.0f && Front_Row(1, 2, 24.0f) == 0.0f, "the edge rises from the lowest corner to both side corners");
	Check(Front_Row(1, 2, -90.0f) == 12.0f && Front_Row(1, 2, 90.0f) == 0.0f, "beside the block it keeps the row of the side corner");

	bool order = true;
	for (int cells_y = 1; cells_y <= 4; cells_y++) {
		for (int cells_x = 1; cells_x <= 4; cells_x++) {
			order = order && Is_Order_Right(cells_x, cells_y, 0) && Is_Order_Right(cells_x, cells_y, HALF_CELL_H);
		}
	}
	Check(order, "a unit before a block of up to four by four cells is seen, one behind it is hidden");

	Check(Rise(2, 2, 0.0f, -40.0f, false) == 0.0f, "soil and dust lie on the ground wherever they are");
	Check(Rise(2, 2, 0.0f, 40.0f, true) == 0.0f, "what reaches over the front edge lies on the ground");
	Check(Rise(1, 1, 0.0f, 0.0f, true) == 16.0f, "twelve rows above its foot a wreck is sixteen steps nearer than the ground");

	Check(Is_Soil(0, 0, -12.0f) && Is_Soil(0, 0, 19.0f) && !Is_Soil(0, 0, -13.0f), "a tree's leaves high above its foot are no soil");
	Check(SHADOW_NEARER < NEARER, "the shadow of a tree stays off its soil");
	Check(Is_Soil(1, 1, -40.0f) && Is_Soil(2, 3, 40.0f), "around a wreck all that is not solid is soil");

	bool code = true;
	for (int cells_y = 0; cells_y < 16; cells_y++) {
		for (int cells_x = 0; cells_x < 16; cells_x++) {
			int const packed = int(-2.0f - Pack_Code(cells_x, cells_y));
			code = code && Pack_Code(cells_x, cells_y) < -1.5f && packed / 16 == cells_y && packed % 16 == cells_x;
		}
	}
	Check(code, "the shader reads back the size that was packed");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
