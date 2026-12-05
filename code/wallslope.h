/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/
#pragma once

#include <algorithm>
#include <cstdlib>

/*
 * A wall on sloped ground is drawn in thin columns, each lifted to the ground under the wall's run
 * at that column, so its foot and top follow the slope and meet a neighbour on flat ground at the
 * shared cell edge. Presentation only. No engine includes, so tests can use it.
 *
 * A wall's frame number holds its connections (CellClass::Wall_Update): bit 1 the neighbour at
 * -Y, 2 at +X, 4 at +Y, 8 at -X. In the view +X runs to the lower right, -Y to the upper right, +Y
 * to the lower left and -X to the upper left, so a column right of the cell's centre lies over the
 * +X or -Y arm and one left of it over the -X or +Y arm.
 */
namespace WallSlope {

	int const ARM_MINUS_Y = 1;
	int const ARM_PLUS_X = 2;
	int const ARM_PLUS_Y = 4;
	int const ARM_MINUS_X = 8;

	/*
	 * The points of the wall's run under a column dx pixels right of the cell's centre, as fractions
	 * of the cell (u along X, v along Y, the centre at 0.5, 0.5). A tile_w wide cell spans half its
	 * width from the centre to the end of an arm; columns past that keep the arm's end. A side with
	 * no arm takes the centre. Returns how many points were written (1 or 2).
	 */
	inline int Run_Points(int arms, int dx, int tile_w, float u[2], float v[2])
	{
		float const half = std::max(tile_w, 2) * 0.5f;
		float const t = std::min((float)std::abs(dx) / half, 0.5f);
		int count = 0;
		if (dx >= 0) {
			if (arms & ARM_PLUS_X) {
				u[count] = 0.5f + t;
				v[count] = 0.5f;
				count++;
			}
			if (arms & ARM_MINUS_Y) {
				u[count] = 0.5f;
				v[count] = 0.5f - t;
				count++;
			}
		} else {
			if (arms & ARM_MINUS_X) {
				u[count] = 0.5f - t;
				v[count] = 0.5f;
				count++;
			}
			if (arms & ARM_PLUS_Y) {
				u[count] = 0.5f;
				v[count] = 0.5f + t;
				count++;
			}
		}
		if (count == 0) {
			u[0] = 0.5f;
			v[0] = 0.5f;
			count = 1;
		}
		return(count);
	}

	/*
	 * The lift of a column above the cell's base height, in the units height_at returns (the
	 * ground's height at a point of the cell given as fractions u, v). Where two arms lie under
	 * the column (a T or cross piece) it is their mean.
	 */
	template<class HeightAt>
	float Lift(int arms, int dx, int tile_w, HeightAt height_at)
	{
		float u[2];
		float v[2];
		int const count = Run_Points(arms, dx, tile_w, u, v);
		float sum = 0.0f;
		for (int i = 0; i < count; i++) {
			sum += height_at(u[i], v[i]);
		}
		return(sum / count);
	}

}
