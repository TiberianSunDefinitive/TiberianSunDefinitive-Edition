/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Depth keys of the GPU world view in z-buffer units, as vs_cfx.sc and the sprite pass write them: smaller is nearer the
 * viewer. A ground point seen at screen row r has key 0x8000 - r. An upright surface (an upright sprite drawn with
 * ZGRAD_90DEG, a voxel) stands a third of a unit nearer per row above its foot. An effect quad corner at row r with depth
 * offset o has key 0x8000 - r + o (gpucfx.h).
 */
namespace CfxDepth {

constexpr float Ground(float row)
{
	return 32768.0f - row;
}

constexpr float Upright(float foot_row, float row)
{
	return 32768.0f - foot_row - (foot_row - row) / 3.0f;
}

constexpr float Quad_Key(float row, float offset)
{
	return 32768.0f - row + offset;
}

// What to add to the depth offset of a quad corner rows_below rows below an upright shape's anchor (negative above it),
// so the quad's keys follow Upright through the anchor instead of Ground.
constexpr float Upright_Offset(float rows_below)
{
	return rows_below * (4.0f / 3.0f);
}

} // namespace CfxDepth
