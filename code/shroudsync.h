/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstddef>
#include <algorithm>
#include <cstdint>
#include <vector>

/*
 * Dirty tracking for the per-cell ShadowFrame/FogFrame values of the shroud pass.
 *
 * A cell's frames are a pure function of the mapped/visible flags of the cell and its eight
 * neighbours, so on a frame where the view has not moved and no flag has changed the full
 * per-cell walk can only rewrite the values it wrote before. Writers of those flags report the
 * cells they touched; the render pass asks what it has to do. Presentation only: nothing in the
 * simulation reads this state.
 */
namespace ShroudSync {

struct View {
	int PixelX = 0;
	int PixelY = 0;
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
	// Cell_Shadow treats cells outside the local area as black, so a resize changes frames.
	int LocalX = 0;
	int LocalY = 0;
	int LocalWidth = 0;
	int LocalHeight = 0;
	int PlayWidth = 0;
	int TacticalY = 0;

	bool operator == (View const & that) const = default;

	// True when the two views differ at most in the scroll position.
	bool Same_Except_Scroll(View const & that) const
	{
		View other = that;
		other.PixelX = PixelX;
		other.PixelY = PixelY;
		return(*this == other);
	}
};

// A pixel rectangle in absolute (unscrolled) coordinates.
struct Window {
	int X = 0;
	int Y = 0;
	int Width = 0;
	int Height = 0;
};

// The diagonal band of cells that Tactical::Draw_Shroud visits for one area.
struct Band {
	int BaseX = 0;
	int BaseY = 0;
	int XCount = 0;
	int YCount = 0;

	bool Contains(int x, int y) const
	{
		int const dx = x - BaseX;
		int const iy = dx + (y - BaseY);
		if (iy < 0 || iy >= YCount) {
			return(false);
		}
		int const step = dx - iy / 2;
		return(step >= 0 && step < XCount);
	}
};

enum class Plan {
	Skip,		// Nothing changed since the last walk.
	Cells,		// Refresh only the touched cells and their neighbours.
	Moved,		// A small scroll: the cells that entered the walk plus the touched ones.
	Full,		// Walk the whole view.
};

namespace Detail {

constexpr int Floor_Div(int a, int b)
{
	int q = a / b;
	return((a % b != 0 && ((a < 0) != (b < 0))) ? q - 1 : q);
}

// The ix values with low < a0 + step * ix < high, as an inclusive range clamped to [0, count).
struct Span {
	int First = 0;
	int Last = -1;

	bool Empty(void) const { return(Last < First); }
};

constexpr Span Columns_Between(int a0, int step, int low, int high, int count)
{
	Span span;
	span.First = Floor_Div(low - a0, step) + 1;
	span.Last = Floor_Div(high - a0 - 1, step);
	if (span.First < 0) span.First = 0;
	if (span.Last > count - 1) span.Last = count - 1;
	return(span);
}

}

/*
 * Calls visit(x, y) for every cell of the band `now` that the walk of the scrolled view may
 * newly reach compared with the band `was` and window `old_win`: all cells that are in `now`
 * but not in `was`, plus the cells whose cover rectangle may have newly crossed the window.
 * The result is a superset; the caller applies the walk's own exact tests to each cell.
 *
 * A cell's cover is its ground rectangle (tile_w by tile_h, centred on the cell's isometric
 * position) joined with its terrain art, which reaches up to max_up pixels above it and never
 * beyond the sides or the bottom. Cells in one band row share their y and are tile_w apart in x.
 */
template<typename Fn>
void Enter_Cells(Band const & was, Band const & now, Window const & old_win, Window const & new_win, int tile_w, int tile_h, int max_up, Fn && visit)
{
	constexpr int SLACK = 2;
	int const half_w = tile_w / 2;
	int const half_h = tile_h / 2;

	for (int iy = 0; iy < now.YCount; iy++) {
		int const x0 = now.BaseX + iy / 2;
		int const y0 = now.BaseY + (iy + 1) / 2;

		// Cells of this row that are not in the old band.
		int const sum = (x0 - was.BaseX) + (y0 - was.BaseY);
		Detail::Span fresh_a, fresh_b;
		if (sum < 0 || sum >= was.YCount) {
			fresh_a.First = 0;
			fresh_a.Last = now.XCount - 1;
		} else {
			int const lo = sum / 2 - (x0 - was.BaseX);
			int const hi = lo + was.XCount;
			fresh_a.First = 0;
			fresh_a.Last = std::min(lo, now.XCount) - 1;
			fresh_b.First = std::max(hi, 0);
			fresh_b.Last = now.XCount - 1;
		}
		for (int ix = fresh_a.First; ix <= fresh_a.Last; ix++) visit(x0 + ix, y0 - ix);
		for (int ix = fresh_b.First; ix <= fresh_b.Last; ix++) visit(x0 + ix, y0 - ix);

		// Cells whose cover may have newly crossed the window.
		int const ay = (x0 + y0) * half_h;
		if (!(ay + tile_h + SLACK > new_win.Y && ay - max_up - SLACK < new_win.Y + new_win.Height)) {
			continue;
		}
		int const a0 = (x0 - y0) * half_w;
		Detail::Span const in_new = Detail::Columns_Between(a0, tile_w, new_win.X - half_w - SLACK, new_win.X + new_win.Width + half_w + SLACK, now.XCount);
		if (in_new.Empty()) {
			continue;
		}

		bool const ground_in_old = (ay + tile_h - SLACK > old_win.Y && ay + SLACK < old_win.Y + old_win.Height);
		Detail::Span sure_old;
		if (ground_in_old) {
			sure_old = Detail::Columns_Between(a0, tile_w, old_win.X - half_w + SLACK, old_win.X + old_win.Width + half_w - SLACK, now.XCount);
		}
		if (sure_old.Empty()) {
			for (int ix = in_new.First; ix <= in_new.Last; ix++) visit(x0 + ix, y0 - ix);
		} else {
			for (int ix = in_new.First; ix <= std::min(in_new.Last, sure_old.First - 1); ix++) visit(x0 + ix, y0 - ix);
			for (int ix = std::max(in_new.First, sure_old.Last + 1); ix <= in_new.Last; ix++) visit(x0 + ix, y0 - ix);
		}
	}
}

class Tracker {
public:
	// More touched cells than this in one frame is cheaper as a full walk.
	static constexpr size_t MAX_DIRTY = 4096;

	// A scroll of more pixels than this on either axis is cheaper as a full walk.
	static constexpr int MAX_SHIFT = 480;

	static uint32_t Pack(int x, int y) { return(((uint32_t)(x & 0xFFFF) << 16) | (uint32_t)(y & 0xFFFF)); }
	static int Unpack_X(uint32_t cell) { return((int)(cell >> 16)); }
	static int Unpack_Y(uint32_t cell) { return((int)(cell & 0xFFFF)); }

	// A flag or frame of this cell changed.
	void Touch_Cell(int x, int y)
	{
		if (!FullPending) {
			if (Dirty.size() >= MAX_DIRTY) {
				FullPending = true;
				Dirty.clear();
			} else {
				Dirty.push_back(Pack(x, y));
			}
		}
	}

	// Anything may have changed (map reset, load, terrain change).
	void Touch_All()
	{
		FullPending = true;
		Dirty.clear();
		Rise = -1;
	}

	Plan Plan_For(View const & view) const
	{
		if (!Valid || FullPending) {
			return(Plan::Full);
		}
		if (view == Walked) {
			return(Dirty.empty() ? Plan::Skip : Plan::Cells);
		}
		if (view.Same_Except_Scroll(Walked) && Abs(view.PixelX - Walked.PixelX) <= MAX_SHIFT && Abs(view.PixelY - Walked.PixelY) <= MAX_SHIFT) {
			return(Plan::Moved);
		}
		return(Plan::Full);
	}

	View const & Walked_View(void) const { return(Walked); }
	Band const & Walked_Band(void) const { return(WalkedBand); }

	// The largest rise of any cell's cover above its ground rectangle, in pixels; unknown after Touch_All.
	bool Rise_Known(void) const { return(Rise >= 0); }
	int Max_Rise(void) const { return(Rise); }
	void Set_Max_Rise(int rise) { Rise = rise; }

	std::vector<uint32_t> const & Dirty_Cells(void) const { return(Dirty); }

	// The view's cells now hold what the walk would write.
	void Done(View const & view, Band const & band = Band())
	{
		Walked = view;
		WalkedBand = band;
		Valid = true;
		FullPending = false;
		Dirty.clear();
	}

	// The legacy walk is in use or the view's contents are unknown.
	void Invalidate(void)
	{
		Valid = false;
		FullPending = false;
		Dirty.clear();
	}

private:
	static int Abs(int value) { return(value < 0 ? -value : value); }

	View Walked;
	Band WalkedBand;
	int Rise = -1;
	bool Valid = false;
	bool FullPending = true;
	std::vector<uint32_t> Dirty;
};

inline Tracker & Get(void)
{
	static Tracker tracker;
	return(tracker);
}

inline void Touch_Cell(int x, int y) { Get().Touch_Cell(x, y); }
inline void Touch_All(void) { Get().Touch_All(); }

// Reports a change of the tile, sub-tile or height that decide which cells the walk reaches.
template<typename TileT, typename SubT, typename HeightT>
class TerrainWatch {
public:
	TerrainWatch(TileT const & tile, SubT const & sub, HeightT const & height) :
		Tile(tile), Sub(sub), Height(height), Before{(int)tile, (int)sub, (int)height}
	{
	}

	~TerrainWatch()
	{
		if (Before[0] != (int)Tile || Before[1] != (int)Sub || Before[2] != (int)Height) {
			Touch_All();
		}
	}

	TerrainWatch(TerrainWatch const &) = delete;
	TerrainWatch & operator = (TerrainWatch const &) = delete;

private:
	TileT const & Tile;
	SubT const & Sub;
	HeightT const & Height;
	int Before[3];
};

}
