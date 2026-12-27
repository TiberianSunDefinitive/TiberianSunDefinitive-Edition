/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "hdterrain.h"

#include <cstdint>

/*
 * Which of the pictures of one thing stands at a place of the map: the further forms of a tree or a rock (tc32/tc_registry.hpp), the
 * variants of a tile. A place always shows the same one. Where there are enough of them two neighbours of one kind never show the same.
 */
namespace PictureRow
{
	struct Look
	{
		static constexpr int RUN_FROM = 4;		// From so many pictures on they run on from block to block,
		static constexpr int RUN_CELLS = 12;	// and start at another one every so many cells.
	};

	constexpr int Floor_Div(int a, int b)
	{
		return(a >= 0 ? a / b : -((b - 1 - a) / b));
	}

	/// <summary>
	/// Picks the picture of a block out of a row of them.
	/// </summary>
	/// <param name="x">The cell of the block's slot 0.</param>
	/// <param name="y">The cell of the block's slot 0.</param>
	/// <param name="w">The block's size in cells.</param>
	/// <param name="h">The block's size in cells.</param>
	/// <param name="count">Number of pictures in the row.</param>
	/// <returns>The number of the picture, 0 to count - 1.</returns>
	inline int Pick(int x, int y, int w, int h, int count)
	{
		if (count < 2) {
			return(0);
		}
		if (count < Look::RUN_FROM) {
			return(int(HdTerrain::Mix_Hash(HdTerrain::Place_Hash(x, y)) % uint32_t(count)));
		}
		uint32_t const start = HdTerrain::Mix_Hash(HdTerrain::Place_Hash(Floor_Div(x, Look::RUN_CELLS), Floor_Div(y, Look::RUN_CELLS)));
		int const along = (Floor_Div(x, w) + 2 * Floor_Div(y, h)) % count;
		return((along + count + int(start % uint32_t(count))) % count);
	}

	/// <summary>
	/// The same for the steps and shelves of an escarpment (halfcliff.h). The edge of a step runs across the map in zigzag, two cells
	/// along and one across, and there the rule above shows one picture again and again. Here equal ones lie further apart on every way.
	/// </summary>
	inline int Pick_Step(int x, int y, int w, int h, int count)
	{
		struct Way { int Along; int Across; };
		constexpr Way WAYS[] = {{1, 0}, {1, 0}, {1, 1}, {1, 1}, {1, 2}, {1, 2}, {1, 2}, {1, 2}, {1, 5}, {1, 3}, {1, 3}, {1, 7}, {1, 9}};
		constexpr int WAY_COUNT = sizeof(WAYS) / sizeof(WAYS[0]);
		constexpr int START_BLOCKS = 16;
		if (count < 2) {
			return(0);
		}
		int const column = Floor_Div(x, w);
		int const row = Floor_Div(y, h);
		Way const way = count < WAY_COUNT ? WAYS[count] : WAYS[0];
		uint32_t const start = HdTerrain::Mix_Hash(HdTerrain::Place_Hash(Floor_Div(column, START_BLOCKS), Floor_Div(row, START_BLOCKS)));
		int const along = (way.Along * column + way.Across * row) % count;
		return((along + count + int(start % uint32_t(count))) % count);
	}
}
