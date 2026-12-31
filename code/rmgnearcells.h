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
#include <climits>
#include <vector>

/*
 * Which cells lie within so many cells of one of a list. It answers what RMGPlace::Nearest(cell, list) <= reach does,
 * but looks at one byte instead of at the whole list. Free of the engine, so that a small program can check it.
 */
class NearCells
{
	public:
		template<class CELL>
		NearCells(std::vector<CELL> const & list, int reach)
		{
			if (list.empty() || reach < 0) {
				return;
			}
			int right = INT_MIN;
			int bottom = INT_MIN;
			Left = INT_MAX;
			Top = INT_MAX;
			for (CELL const & cell : list) {
				Left = std::min(Left, (int)cell.X - reach);
				Top = std::min(Top, (int)cell.Y - reach);
				right = std::max(right, (int)cell.X + reach);
				bottom = std::max(bottom, (int)cell.Y + reach);
			}
			Width = right - Left + 1;
			Height = bottom - Top + 1;
			Marks.assign((size_t)Width * Height, 0);
			for (CELL const & cell : list) {
				for (int y = cell.Y - reach; y <= cell.Y + reach; y++) {
					auto const row = Marks.begin() + (size_t)(y - Top) * Width + (cell.X - reach - Left);
					std::fill(row, row + 2 * reach + 1, (unsigned char)1);
				}
			}
		}

		template<class CELL>
		bool Is_Near(CELL const & cell) const
		{
			int const x = (int)cell.X - Left;
			int const y = (int)cell.Y - Top;
			return(x >= 0 && y >= 0 && x < Width && y < Height && Marks[(size_t)y * Width + x] != 0);
		}

	private:
		int Left = 0;
		int Top = 0;
		int Width = 0;
		int Height = 0;
		std::vector<unsigned char> Marks;
};
