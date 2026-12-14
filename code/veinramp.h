/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Veins on sloped cells in the GPU world view (render side only; the cell's OverlayData is never written).
//
// The simulation gives a straight ramp (1-4) one of the stock ramp frames 51-60, thin slivers that paint 13-18 percent of
// their box, and the other ramps (5-16) a flat solid frame 48-50 drawn at the cell's lower level, which leaves the raised
// part of the slope bare. Either way the vein mesh breaks along every row of ramps between two terraces. Warped, a ramp
// cell draws a solid frame instead and the sprite shader lays it onto the slope (fs_gpusprite.sc, Vein_Ramp_H), so the mesh
// runs from the lower terrace up to the higher one without a break.

#pragma once

namespace VeinRampLook {

inline constexpr int FIRST_SOLID = 48;		// OVERLAYDATA_FIRST_SOLID_VEIN: frames 48-50 fill the whole cell.
inline constexpr int FIRST_RAMP = 51;		// OVERLAYDATA_FIRST_RAMP_VEIN: the straight-ramp frames 51-60.
inline constexpr int LAST_RAMP = 60;
inline constexpr int LEVEL_PX = 12;			// LEVEL_PIXEL_H_1: one height level on screen.
inline constexpr int WARP_FLAG = 32;		// Or'ed into the ramp the vein effect carries: lay the image onto the slope.

// Does a vein on this ramp get laid onto the slope? Straight, corner, mid and steep ramps; double ramps never hold veins.
constexpr bool Warps(int ramp)
{
	return ramp >= 1 && ramp <= 16;
}

// The frame a warped ramp cell draws: the stock ramp frames become a solid frame (variant from the cell), others keep theirs.
constexpr int Draw_Frame(int ramp, int data, int cell_x, int cell_y)
{
	if (!Warps(ramp) || data < FIRST_RAMP || data > LAST_RAMP) {
		return data;
	}
	return FIRST_SOLID + int((static_cast<unsigned>(cell_x) * 7u + static_cast<unsigned>(cell_y) * 13u) % 3u);
}

// How many pixels the slope raises the highest corner of the cell above its lower level (the sprite's quad grows up by this).
constexpr int Raise_Pixels(int ramp)
{
	if (!Warps(ramp)) {
		return 0;
	}
	return (ramp >= 13) ? 2 * LEVEL_PX : LEVEL_PX;
}

// The frame a solid vein cell draws at the edge of its field (GPU view). The simulation gives only flat cells thin edge pieces
// (frames 0-47, three variants of each set of joined sides N=1 E=2 S=4 W=8), so a field that ends on a slope ended in whole
// cells cut off along their border. A solid or ramp cell with a side that carries no veins draws the edge piece joining only
// its veined sides; one veined on every side, or on none, keeps its frame.
constexpr int Edge_Frame(int data, int joined_sides, int cell_x, int cell_y)
{
	if (data < FIRST_SOLID || data > LAST_RAMP || joined_sides <= 0 || joined_sides >= 15) {
		return data;
	}
	return 3 * joined_sides + int((static_cast<unsigned>(cell_x) * 7u + static_cast<unsigned>(cell_y) * 13u) % 3u);
}

// The ramp the vein effect carries (0-20), with WARP_FLAG on when the image is laid onto the slope.
constexpr int Effect_Ramp(int ramp, bool warp)
{
	return (warp && Warps(ramp)) ? (ramp | WARP_FLAG) : ramp;
}

}
