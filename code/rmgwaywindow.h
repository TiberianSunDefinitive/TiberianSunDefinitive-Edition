/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgslopes.h"

#include <climits>
#include <vector>

// A part of the map in which the generator looks whether ways one, three and five cells wide are left when it closes some of the ground.

namespace RMGSlopes
{
	constexpr int POCKET = 10;			// cells of open ground that are too few for a way

	struct WayWindow
	{
		Ground const & Of;
		int WindowX;
		int WindowY;
		int WindowWidth;
		int WindowHeight;
		std::vector<unsigned char> const & Taken;		// by cell of the window: ground that is to be closed

		// Which corners lead on between two closed cells.
		enum class Slits
		{
			ALL,			// the ground as it was
			OLD,			// all but those the closed cells make
			NONE
		};

		bool Was_Open(int x, int y) const { return(Of.Is_Inside(x, y) && Of.At(x, y).IsOpen); }

		/*
		 * The parts of the open ground in the window that hang together, as numbers from 1, with the size of each; what
		 * reaches the edge of the window goes on there.
		 */
		std::vector<int> Find_Parts(std::vector<unsigned char> const & is_open, Slits slits, std::vector<int> & sizes) const
		{
			std::vector<int> part(is_open.size(), 0);
			std::vector<int> waiting;
			sizes.assign(1, 0);
			for (int first = 0; first < (int)is_open.size(); first++) {
				if (is_open[(std::size_t)first] == 0 || part[(std::size_t)first] != 0) continue;
				waiting.assign(1, first);
				part[(std::size_t)first] = (int)sizes.size();
				for (std::size_t i = 0; i < waiting.size(); i++) {
					int const x = waiting[i] % WindowWidth;
					int const y = waiting[i] / WindowWidth;
					int const own = Of.At(WindowX + x, WindowY + y).Height;
					for (int dy = -1; dy <= 1; dy++) {
						for (int dx = -1; dx <= 1; dx++) {
							int const nx = x + dx;
							int const ny = y + dy;
							if (nx < 0 || ny < 0 || nx >= WindowWidth || ny >= WindowHeight) continue;
							int const next = ny * WindowWidth + nx;
							if (is_open[(std::size_t)next] == 0 || part[(std::size_t)next] != 0) continue;
							if (slits != Slits::ALL && dx != 0 && dy != 0 && is_open[(std::size_t)(y * WindowWidth + nx)] == 0 && is_open[(std::size_t)(ny * WindowWidth + x)] == 0
								&& (slits == Slits::NONE || Taken[(std::size_t)(y * WindowWidth + nx)] != 0 || Taken[(std::size_t)(ny * WindowWidth + x)] != 0)) continue;
							int const rise = Of.At(WindowX + nx, WindowY + ny).Height - own;
							if (rise > 1 || rise < -1) continue;
							part[(std::size_t)next] = (int)sizes.size();
							waiting.push_back(next);
						}
					}
				}
				sizes.push_back((int)waiting.size());
			}
			for (int cell = 0; cell < (int)part.size(); cell++) {
				int const x = cell % WindowWidth;
				int const y = cell / WindowWidth;
				if (part[(std::size_t)cell] != 0 && (x == 0 || y == 0 || x == WindowWidth - 1 || y == WindowHeight - 1)) sizes[(std::size_t)part[(std::size_t)cell]] = INT_MAX;
			}
			return(part);
		}

		// The open cells of the window, or those with open ground so many cells round them.
		std::vector<unsigned char> Open_Cells(int radius, bool is_after) const
		{
			auto is_open_at = [&](int wx, int wy) {
				bool const is_taken = is_after && wx >= 0 && wy >= 0 && wx < WindowWidth && wy < WindowHeight && Taken[(std::size_t)(wy * WindowWidth + wx)] != 0;
				return(Was_Open(WindowX + wx, WindowY + wy) && !is_taken ? (unsigned char)1 : (unsigned char)0);
			};
			std::vector<unsigned char> is_open((std::size_t)WindowWidth * WindowHeight, 0);
			if (radius == 0) {
				for (int y = 0; y < WindowHeight; y++) {
					for (int x = 0; x < WindowWidth; x++) is_open[(std::size_t)(y * WindowWidth + x)] = is_open_at(x, y);
				}
				return(is_open);
			}
			int const padded_width = WindowWidth + 2 * radius;
			int const padded_height = WindowHeight + 2 * radius;
			std::vector<unsigned char> padded((std::size_t)padded_width * padded_height, 0);
			for (int y = 0; y < padded_height; y++) {
				for (int x = 0; x < padded_width; x++) padded[(std::size_t)(y * padded_width + x)] = is_open_at(x - radius, y - radius);
			}
			std::vector<unsigned char> wide((std::size_t)WindowWidth * padded_height, 0);
			for (int y = 0; y < padded_height; y++) {
				for (int x = 0; x < WindowWidth; x++) {
					bool is_good = true;
					for (int away = -radius; away <= radius && is_good; away++) {
						is_good = padded[(std::size_t)(y * padded_width + x + radius + away)] != 0;
					}
					wide[(std::size_t)(y * WindowWidth + x)] = is_good ? 1 : 0;
				}
			}
			for (int y = 0; y < WindowHeight; y++) {
				for (int x = 0; x < WindowWidth; x++) {
					bool is_good = true;
					for (int away = -radius; away <= radius && is_good; away++) {
						is_good = wide[(std::size_t)((y + radius + away) * WindowWidth + x)] != 0;
					}
					is_open[(std::size_t)(y * WindowWidth + x)] = is_good ? 1 : 0;
				}
			}
			return(is_open);
		}

		/*
		 * Does open ground that hung together still do so? Small remains of a place that was no wider count for nothing.
		 * Radius 0 looks at the open cells themselves: a slit between two old rocks does not stand in for a way beside it.
		 */
		bool Is_Way_Left(int radius) const
		{
			std::vector<int> sizes[2];
			std::vector<int> const before = Find_Parts(Open_Cells(radius, false), radius == 0 ? Slits::NONE : Slits::ALL, sizes[0]);
			std::vector<int> const after = Find_Parts(Open_Cells(radius, true), radius == 0 ? Slits::NONE : Slits::OLD, sizes[1]);
			std::vector<int> goes_on(sizes[0].size(), 0);
			for (std::size_t cell = 0; cell < after.size(); cell++) {
				if (after[cell] == 0 || sizes[1][(std::size_t)after[cell]] <= POCKET) continue;
				int & now = goes_on[(std::size_t)before[cell]];
				if (now != 0 && now != after[cell]) return(false);
				now = after[cell];
			}
			// Nor may a lane this wide become narrower all along.
			for (std::size_t part = 1; part < goes_on.size(); part++) {
				if (sizes[0][part] > POCKET && goes_on[part] == 0) return(false);
			}
			return(true);
		}
	};


	/*
	 * The same for a list of cells that are to be closed, with so much ground round them.
	 */
	inline bool Are_Lanes_Left(Ground const & ground, std::vector<int> const & closing, int margin)
	{
		if (closing.empty()) return(true);
		int left = ground.Width;
		int top = ground.Height;
		int right = 0;
		int bottom = 0;
		for (int const cell : closing) {
			left = std::min(left, cell % ground.Width);
			right = std::max(right, cell % ground.Width);
			top = std::min(top, cell / ground.Width);
			bottom = std::max(bottom, cell / ground.Width);
		}
		left -= margin;
		top -= margin;
		int const width = right + margin - left + 1;
		int const height = bottom + margin - top + 1;
		std::vector<unsigned char> taken((std::size_t)width * height, 0);
		for (int const cell : closing) taken[(std::size_t)((cell / ground.Width - top) * width + cell % ground.Width - left)] = 1;
		WayWindow const ways{ground, left, top, width, height, taken};
		return(ways.Is_Way_Left(0) && ways.Is_Way_Left(1) && ways.Is_Way_Left(2));
	}
}
