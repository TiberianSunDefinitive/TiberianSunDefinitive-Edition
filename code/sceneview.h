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
 * The scene's pixel grid ([Video] SceneDensity). The scene passes (world lights, scene effects, haze, weather,
 * flashes, shroud, interface sprites) give their rectangles in frame pixels, one frame pixel being one map pixel.
 * With the camera zoomed in and SceneDensity=Full they draw into a target of the battlefield alone with Density
 * pixels per map pixel, as many as the world target has: the view matrix places their vertices, Scene_Scissor their
 * scissors, and shaders/viewgrid.sh their fragment positions. Off the zoom, or with SceneDensity=Map, Density is 1,
 * the view matrix is the identity and each of these is what it was.
 *
 * The grid holds only while the backend records the scene passes; the passes on the zoomed picture and the shell never
 * see it.
 */

#include "gpurectclamp.h"

#include <algorithm>


struct SceneGrid
{
	int Density = 1;	// Target pixels per frame pixel.
	int X = 0;			// The frame pixel at the target's top left corner.
	int Y = 0;
	int Width = 0;		// The battlefield in frame pixels.
	int Height = 0;
};

inline SceneGrid _SceneGrid;


inline SceneGrid const & Scene_Grid(void)
{
	return(_SceneGrid);
}


inline void Scene_Grid_Begin(SceneGrid const & grid)
{
	_SceneGrid = grid;
}


inline void Scene_Grid_End(void)
{
	_SceneGrid = SceneGrid();
}


/// <summary>
/// A frame pixel rectangle as a scissor on the grid's target.
/// </summary>
inline bool Grid_Scissor(SceneGrid const & grid, int x0, int y0, int x1, int y1, int & sx, int & sy, int & sw, int & sh)
{
	if (grid.Density <= 1) {
		return(Clamp_NonNegative_Scissor(x0, y0, x1, y1, sx, sy, sw, sh));
	}
	x0 = std::clamp(x0 - grid.X, 0, grid.Width);
	y0 = std::clamp(y0 - grid.Y, 0, grid.Height);
	x1 = std::clamp(x1 - grid.X, 0, grid.Width);
	y1 = std::clamp(y1 - grid.Y, 0, grid.Height);
	return(Clamp_NonNegative_Scissor(x0 * grid.Density, y0 * grid.Density, x1 * grid.Density, y1 * grid.Density, sx, sy, sw, sh));
}


inline bool Scene_Scissor(int x0, int y0, int x1, int y1, int & sx, int & sy, int & sw, int & sh)
{
	return(Grid_Scissor(_SceneGrid, x0, y0, x1, y1, sx, sy, sw, sh));
}


/// <summary>
/// The view matrix that takes frame pixels to the grid's target pixels (column major, as bgfx::setViewTransform reads it).
/// </summary>
inline void Grid_View_Matrix(SceneGrid const & grid, float (&view)[16])
{
	float const n = float(grid.Density);
	std::fill(view, view + 16, 0.0f);
	view[0] = n;
	view[5] = n;
	view[10] = 1.0f;
	view[12] = -float(grid.X) * n;
	view[13] = -float(grid.Y) * n;
	view[15] = 1.0f;
}
