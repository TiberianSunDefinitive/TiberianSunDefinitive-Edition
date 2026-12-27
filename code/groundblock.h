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

/*
 * The depth of things painted with soil and dust around them (terrain.cpp). The soil lies on the ground and hides
 * nothing that stands there. What is solid of a wreck or a barrier, a hard thing that fills a block of cells, stands
 * upright on the front edge of the block; what reaches over that edge lies on the ground too. A tree or a plant is a
 * block of no cells: it stands as any sprite does, and what is not solid is soil only near its foot, for its leaves are
 * not solid either. fs_gpusprite.sc works this out for every pixel; tests/groundblock holds it against the places units
 * stand on. Pixels are those of zoom 1.
 */
namespace GroundBlock
{
	constexpr int HALF_CELL_W = 24;		// From the middle of a cell to its side corners and
	constexpr int HALF_CELL_H = 12;		// to its lower corner.
	constexpr int NEARER = 3;			// Depth steps the lowest row is nearer than the ground under it.
	constexpr int SHADOW_NEARER = 2;	// The same for the shadow of the thing, which is to stay off its own soil.
	constexpr int SOIL_ROWS = 12;		// How far above the middle of its picture the soil around a tree or a plant reaches.

	/// <summary>
	/// Packs the size of a block for the shader, which reads any value below -1.5 at that place as one, -2 as no cells.
	/// </summary>
	constexpr float Pack_Code(int cells_x, int cells_y)
	{
		return(-float(2 + cells_x + 16 * cells_y));
	}

	/// <summary>
	/// The column of a block's lowest corner, in pixels right of the middle of its first cell.
	/// </summary>
	constexpr int Corner_X(int cells_x, int cells_y)
	{
		return(HALF_CELL_W * (cells_x - cells_y));
	}

	/// <summary>
	/// The row of a block's lowest corner, in pixels below the middle of its first cell.
	/// </summary>
	constexpr int Corner_Y(int cells_x, int cells_y)
	{
		return(HALF_CELL_H * (cells_x + cells_y - 1));
	}

	/// <summary>
	/// Finds the row of a block's front edge. A column beside the block takes the row of the nearest side corner.
	/// </summary>
	/// <param name="column">Pixels right of the middle of the first cell.</param>
	/// <returns>Returns with the pixels below the middle of the first cell.</returns>
	constexpr float Front_Row(int cells_x, int cells_y, float column)
	{
		float const side = std::clamp(column - float(Corner_X(cells_x, cells_y)), -float(HALF_CELL_W * cells_x), float(HALF_CELL_W * cells_y));
		return(float(Corner_Y(cells_x, cells_y)) - 0.5f * (side < 0.0f ? -side : side));
	}

	/// <summary>
	/// Finds the row the shader needs beside the size: a block's lowest corner, or where the soil around a tree begins.
	/// </summary>
	/// <returns>Returns with the pixels below the middle of the first cell, or of a tree's picture.</returns>
	constexpr int Key_Row(int cells_x, int cells_y)
	{
		return(cells_x > 0 && cells_y > 0 ? Corner_Y(cells_x, cells_y) : -SOIL_ROWS);
	}

	/// <summary>
	/// Is a pixel that is not solid part of the soil?
	/// </summary>
	/// <param name="row">Pixels below the middle of the first cell, or of a tree's picture.</param>
	constexpr bool Is_Soil(int cells_x, int cells_y, float row)
	{
		return((cells_x > 0 && cells_y > 0) || row >= float(Key_Row(cells_x, cells_y)));
	}

	/// <summary>
	/// Finds how much nearer a pixel is than one lying on the ground at the same place of the screen. An upright picture
	/// gains the rows down to its foot and, like every sprite, a third of a step for each of them.
	/// </summary>
	/// <param name="column">Pixels right of the middle of the first cell.</param>
	/// <param name="row">Pixels below the middle of the first cell.</param>
	/// <param name="is_solid">Is the pixel part of the thing itself, not of the soil around it?</param>
	/// <returns>Returns with the depth steps, 0 for what lies flat.</returns>
	constexpr float Rise(int cells_x, int cells_y, float column, float row, bool is_solid)
	{
		return(is_solid ? std::max(Front_Row(cells_x, cells_y, column) - row, 0.0f) * 4.0f / 3.0f : 0.0f);
	}
}
