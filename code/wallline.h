/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The sight line of the wall sight rule (wallsight.h), kept free of game state so it can be tested.
namespace WallLine
{
	constexpr int Abs(int value) { return(value < 0 ? -value : value); }

	/// <summary>
	/// Does the Bresenham line between the two cells (both ends excluded) cross a cell for which
	/// blocks(x, y) is true, or pass diagonally between two such cells that touch at their corners?
	/// The caller decides which walls block, so a viewer's own and allied walls can be left out.
	/// </summary>
	template <typename Blocks>
	constexpr bool Crosses(int fromx, int fromy, int tox, int toy, Blocks const & blocks)
	{
		if (fromx == tox && fromy == toy) {
			return(false);
		}

		int x = fromx;
		int y = fromy;
		int const dx = Abs(tox - x);
		int const dy = -Abs(toy - y);
		int const sx = x < tox ? 1 : -1;
		int const sy = y < toy ? 1 : -1;
		int error = dx + dy;
		bool wall = false;

		while (!wall) {
			int const e2 = error * 2;
			int const lastx = x;
			int const lasty = y;
			if (e2 >= dy) {
				error += dy;
				x += sx;
			}
			if (e2 <= dx) {
				error += dx;
				y += sy;
			}
			wall = x != lastx && y != lasty && blocks(x, lasty) && blocks(lastx, y);
			if (wall || (x == tox && y == toy)) {
				break;
			}
			wall = blocks(x, y);
		}
		return(wall);
	}

	/// A wall section blocks a viewer's sight unless its owner is the viewer's house or an ally.
	constexpr bool Wall_Blocks(bool is_wall, bool owner_is_friend)
	{
		return(is_wall && !owner_is_friend);
	}
}
