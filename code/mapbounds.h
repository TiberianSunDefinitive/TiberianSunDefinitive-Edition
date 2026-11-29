/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The playable area of a map in world pixels and the scroll limits of the view, from the map file's Size and
// LocalSize. Pure: no engine types. Presentation only.

#include <algorithm>


namespace MapBounds
{
	int const TILE_W = 48;
	int const TILE_H = 24;

	// The rows the original game lets the view run above the top tips, in half rows, so that tall art standing on
	// the first playable row can be seen and clicked.
	int const TOP_HALF_ROWS = 6;

	struct Box
	{
		int X = 0;
		int Y = 0;
		int Width = 0;
		int Height = 0;
	};


	// The map's local rectangle: the outer tips of its outermost cells. In the isometric view the cell rectangle is
	// a pixel rectangle, because screen x follows x - y and screen y follows x + y.
	inline Box Play_Area(int play_width, int local_x, int local_y, int local_width, int local_height)
	{
		Box box;
		box.X = -(TILE_W / 2) * (play_width - 2 * local_x);
		box.Y = (TILE_H / 2) * (play_width + 2 * local_y + 1);
		box.Width = TILE_W * local_width;
		box.Height = TILE_H * (2 * local_height + 3) / 2;
		return(box);
	}


	struct Limits
	{
		int MinX = 0;
		int MaxX = 0;
		int MinY = 0;
		int MaxY = 0;
	};


	// The straight line the visible map ends on: the playable area drawn in from its outer tips by half a cell on
	// every side, where the valleys of the cell sawtooth lie. Whole playable cells fill the box, so nothing of a
	// cell outside the map is needed to make the edge straight. Ground, lights, glows and particles are cut off
	// there.
	inline Box Edge_Box(Box const & play)
	{
		Box box;
		box.X = play.X + TILE_W / 2;
		box.Y = play.Y + TILE_H / 2;
		box.Width = std::max(play.Width - TILE_W, 0);
		box.Height = std::max(play.Height - TILE_H, 0);
		return(box);
	}


	// The part of `a` that lies inside `b`; a Width or Height of 0 when they do not overlap.
	inline Box Intersect(Box const & a, Box const & b)
	{
		int const x0 = std::max(a.X, b.X);
		int const y0 = std::max(a.Y, b.Y);
		int const x1 = std::min(a.X + a.Width, b.X + b.Width);
		int const y1 = std::min(a.Y + a.Height, b.Y + b.Height);
		Box box;
		box.X = x0;
		box.Y = y0;
		box.Width = std::max(x1 - x0, 0);
		box.Height = std::max(y1 - y0, 0);
		return(box);
	}


	// A box in absolute world pixels as it lies in a view whose top left shows world pixel (view_pixel_x,
	// view_pixel_y) at (view_x, view_y).
	inline Box To_View(Box const & world, int view_x, int view_y, int view_pixel_x, int view_pixel_y)
	{
		Box box = world;
		box.X = view_x + world.X - view_pixel_x;
		box.Y = view_y + world.Y - view_pixel_y;
		return(box);
	}


	// The view centre limits for a view of the given size. An axis whose Max is below its Min is one the map does
	// not fill. `top_buffer` is how far above the top tips the view may run when the map is taller than the view
	// (0 for none); the sides and the bottom stop on the tips, as in the original game. Where the ring of backdrop
	// cells is not drawn into the valleys of the cell sawtooth (no soft edge), `side_inset` and `bottom_inset` pull
	// those stops in by half a cell, so the view ends on whole cells and the ragged boundary stays off screen.
	inline Limits View_Limits(Box const & play, int view_width, int view_height, int top_buffer, int side_inset = 0, int bottom_inset = 0)
	{
		Box area = play;
		area.X += side_inset;
		area.Width -= 2 * side_inset;
		area.Height -= bottom_inset;
		if (top_buffer > 0 && area.Height + top_buffer > view_height) {
			area.Y -= top_buffer;
			area.Height += top_buffer;
		}
		Limits limits;
		limits.MinX = view_width / 2 + area.X;
		limits.MaxX = limits.MinX + area.Width - view_width;
		limits.MinY = view_height / 2 + area.Y;
		limits.MaxY = limits.MinY + area.Height - view_height;
		return(limits);
	}
}
