/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Screen blocks: a coarse grid over the tactical view that records which blocks a pass must
// cover, so a full-view effect (the reflections of fs_waterfx.sc) is drawn only over the blocks
// that hold its cells instead of over their bounding box. Each row's marked blocks are merged
// into runs, one quad a run. Presentation only; pure logic.

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace ScreenBlocks {

constexpr int BLOCK_W = 64;		// Block size in view pixels (one and a third tile widths) ...
constexpr int BLOCK_H = 32;		// ... and (one and a third tile heights).

struct Run
{
	int X0, Y0, X1, Y1;		// View pixels, X1 and Y1 exclusive, clipped to the view.
};

class Grid
{
public:
	/// Sizes the grid for a view of w x h pixels and clears it; the memory is kept between frames.
	void Reset(int w, int h)
	{
		W = std::max(w, 0);
		H = std::max(h, 0);
		Cols = (W + BLOCK_W - 1) / BLOCK_W;
		Rows = (H + BLOCK_H - 1) / BLOCK_H;
		Marks.assign(size_t(Cols) * size_t(Rows), 0);
		Count = 0;
		MinRow = Rows;
		MaxRow = -1;
	}

	/// Marks every block the rectangle [x0, x1) x [y0, y1) (view pixels, may lie partly outside) touches.
	void Mark(int x0, int y0, int x1, int y1)
	{
		x0 = std::max(x0, 0);
		y0 = std::max(y0, 0);
		x1 = std::min(x1, W);
		y1 = std::min(y1, H);
		if (x1 <= x0 || y1 <= y0) {
			return;
		}
		int const c0 = x0 / BLOCK_W;
		int const c1 = (x1 - 1) / BLOCK_W;
		int const r0 = y0 / BLOCK_H;
		int const r1 = (y1 - 1) / BLOCK_H;
		MinRow = std::min(MinRow, r0);
		MaxRow = std::max(MaxRow, r1);
		for (int r = r0; r <= r1; ++r) {
			uint8_t * row = &Marks[size_t(r) * size_t(Cols)];
			for (int c = c0; c <= c1; ++c) {
				Count += (row[c] == 0) ? 1 : 0;
				row[c] = 1;
			}
		}
	}

	/// Marks every block marked in other (same size).
	void Merge(Grid const & other)
	{
		if (other.Cols != Cols || other.Rows != Rows || other.Count == 0 || other.MaxRow < other.MinRow) {
			return;
		}
		MinRow = std::min(MinRow, other.MinRow);
		MaxRow = std::max(MaxRow, other.MaxRow);
		size_t const begin = size_t(other.MinRow) * size_t(Cols);
		size_t const end = size_t(other.MaxRow + 1) * size_t(Cols);
		for (size_t i = begin; i < end; ++i) {
			if (other.Marks[i] != 0 && Marks[i] == 0) {
				Marks[i] = 1;
				++Count;
			}
		}
	}

	/// The marked blocks as runs along each row (one rectangle per run of marked blocks), at most limit of them;
	/// past the limit the rest of the marked area is covered by one rectangle per remaining row.
	void Runs(std::vector<Run> & out, size_t limit) const
	{
		out.clear();
		if (Count == 0 || MaxRow < MinRow) {
			return;
		}
		for (int r = MinRow; r <= MaxRow; ++r) {
			uint8_t const * row = &Marks[size_t(r) * size_t(Cols)];
			int const y0 = r * BLOCK_H;
			int const y1 = std::min(y0 + BLOCK_H, H);
			if (out.size() + size_t(Cols) > limit) {
				// Too many runs: the row's marked span as one.
				int first = -1;
				int last = -1;
				for (int c = 0; c < Cols; ++c) {
					if (row[c] != 0) {
						first = (first < 0) ? c : first;
						last = c;
					}
				}
				if (first >= 0 && out.size() < limit) {
					out.push_back({ first * BLOCK_W, y0, std::min((last + 1) * BLOCK_W, W), y1 });
				}
				continue;
			}
			int c = 0;
			while (c < Cols) {
				if (row[c] == 0) {
					++c;
					continue;
				}
				int const start = c;
				while (c < Cols && row[c] != 0) {
					++c;
				}
				out.push_back({ start * BLOCK_W, y0, std::min(c * BLOCK_W, W), y1 });
			}
		}
	}

	/// Whether any block the rectangle [x0, x1) x [y0, y1) (view pixels, may lie partly outside) touches is marked.
	bool Any(int x0, int y0, int x1, int y1) const
	{
		x0 = std::max(x0, 0);
		y0 = std::max(y0, 0);
		x1 = std::min(x1, W);
		y1 = std::min(y1, H);
		if (x1 <= x0 || y1 <= y0 || Count == 0) {
			return false;
		}
		for (int r = y0 / BLOCK_H; r <= (y1 - 1) / BLOCK_H; ++r) {
			uint8_t const * row = &Marks[size_t(r) * size_t(Cols)];
			for (int c = x0 / BLOCK_W; c <= (x1 - 1) / BLOCK_W; ++c) {
				if (row[c] != 0) {
					return true;
				}
			}
		}
		return false;
	}

	int Marked() const { return Count; }
	int Columns() const { return Cols; }
	int Rows_() const { return Rows; }
	bool At(int c, int r) const { return c >= 0 && r >= 0 && c < Cols && r < Rows && Marks[size_t(r) * size_t(Cols) + size_t(c)] != 0; }

private:
	int W = 0;
	int H = 0;
	int Cols = 0;
	int Rows = 0;
	int Count = 0;
	int MinRow = 0;
	int MaxRow = -1;
	std::vector<uint8_t> Marks;
};

}
