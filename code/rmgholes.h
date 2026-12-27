/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Finds the places of a finished random map that no tile covers, and mends them. A step in the ground that faces the
// viewer needs a picture of its wall; where no piece brings one, the player sees the black behind the map. The search
// works on cell heights and on the rows each piece's picture fills, never on a drawn map, and uses whole numbers only,
// so every machine finds and mends the same. rmgholes.cpp reads the map in and writes it back.
//
// Directions are the map's own: north is -Y, east +X. The wall between a cell and its lower south or east neighbour is
// the one on the screen, and it is drawn by the lower cell's piece.

#pragma once

#include "rampcorners.h"
#include "rmgsymmetry.h"

#include <algorithm>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <functional>
#include <initializer_list>
#include <utility>
#include <vector>

namespace RMGHoles
{
	constexpr int CLIFF = 4;			// Levels of a whole cliff.
	constexpr int LEVEL_MAX = 12;		// The highest ground the generator raises.
	constexpr int LEVEL_PIXELS = 12;
	constexpr int HALF_WIDTH = 24;
	constexpr int TILE_ROWS = 23;
	constexpr int SAMPLE = 3;			// Every third pixel column is looked at.
	constexpr int HOLE_PIXELS = 12;		// Smaller chinks belong to the tile art.
	constexpr int PASSES = 4;
	constexpr int EASE = 3;				// Cells a hill takes to run out beside new pieces.
	constexpr int REACH = 12;			// Ground farther than this from a hole never changes height for it.
	constexpr int BAND = 48;			// Pixel columns searched at a time.
	constexpr int ROWS_BEYOND = 48;		// Rows above and below a place, by X + Y, whose pieces can reach into its picture.
	constexpr int COLUMNS_BEYOND = 4;	// Columns to the side of its own that a piece's picture may fill.

	enum class Ground : unsigned char {
		OUTSIDE,	// Not on the map.
		PLAIN,		// Open ground, level or on a hill.
		ROCK,		// A piece of the full cliff set.
		SLOPE,		// Part of a way between two levels.
		KEPT		// Water, shores, roads, bridges and whatever else has to stay as it is.
	};

	struct Spot
	{
		int Tile = 0;				// 0 is clear ground.
		short Sub = 0;
		short Height = 0;
		short Base = 0;				// The level of the ground without its hills; at a cliff, the level of its foot.
		unsigned char Ramp = 0;
		Ground What = Ground::OUTSIDE;
		bool Fixed = false;			// Something stands here that cannot be moved.
		bool Stands = false;		// Something stands here that goes up and down with the ground, but needs it open.
		bool Low = false;			// Holds the foot of a wall and never a rim.
		bool Lifted = false;		// A kept piece brings this height, and the wall below it, itself.
		bool Walk = false;			// Open to units on foot.
		bool Holds = false;			// A building or the end of a bridge: the ground beside it keeps its ways.
		bool Whole = false;			// Part of a mountain or the like, whose pieces close among themselves.
	};

	// Where a tile's tall picture lies, in pixels from the corner of the cell's own diamond. W is 0 when it has none. Runs
	// are the stretches of rows it fills, first and last, by its columns; without them it fills them all.
	struct Picture
	{
		short X = 0, Y = 0, W = 0, H = 0;
		std::vector<std::vector<std::pair<short, short>>> Runs;
	};

	struct Tiles
	{
		int CliffFirst = -1;
		int SlopeFirst = -1;
		std::function<Picture const & (int tile, int sub)> Tall;
		std::function<int(int tile, int sub)> Rise;		// Levels the piece lifts this cell above its lowest one.
		std::function<bool(int tile, int sub)> Has;		// Whether the piece has this cell at all.
		std::function<int(int tile)> Width;				// Cells across.
	};

	struct Grid
	{
		int W = 0;
		int H = 0;
		std::vector<Spot> Spots;
		Spot Nowhere;

		void Set_Size(int w, int h) { W = w; H = h; Spots.assign(static_cast<std::size_t>(w) * h, Spot{}); }
		bool In(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H; }
		int Index(int x, int y) const { return y * W + x; }
		Spot & At(int x, int y) { return Spots[Index(x, y)]; }
		Spot const & Look(int x, int y) const { return In(x, y) ? Spots[Index(x, y)] : Nowhere; }
	};

	struct Point { int X; int Y; };

	struct Gap
	{
		int X, Y;					// The cell whose upper edge ends the gap.
		int AboveX, AboveY;
		bool Right;					// Under its north edge, else under its west edge.
		int Pixels;
		int Column;
	};

	// The outermost cells have nothing beside them to cover the far half of a slope; no view reaches out to them.
	inline bool Is_Edge(Grid const & grid, Gap const & gap)
	{
		if (gap.Pixels > SAMPLE * LEVEL_PIXELS) return false;
		int const reach = gap.X == gap.AboveX && gap.Y == gap.AboveY ? 2 : 1;
		for (int y = gap.Y - reach; y <= gap.Y + reach; y++) {
			for (int x = gap.X - reach; x <= gap.X + reach; x++) if (grid.Look(x, y).What == Ground::OUTSIDE) return true;
		}
		return false;
	}

	// The slits of the small picture between two pieces of such a block belong to it, and the large picture covers them.
	inline bool Is_Within_Whole(Grid const & grid, Gap const & gap)
	{
		return grid.Look(gap.X, gap.Y).Whole && grid.Look(gap.AboveX, gap.AboveY).Whole;
	}

	struct Rows { int Low = INT_MIN; int High = INT_MAX; };		// By X + Y.

	inline void Find_Gaps_In_Band(Grid const & grid, Tiles const & tiles, int first, int last, Rows rows, std::vector<Gap> & gaps)
	{
		struct Span { int From, To, Cell; bool Right; };
		constexpr int PER_COLUMN = HALF_WIDTH / SAMPLE;

		std::vector<std::vector<Span>> spans(static_cast<std::size_t>(last - first + 1) * PER_COLUMN);

		for (int y = 0; y < grid.H; y++) {
			int const right = std::min(std::min(grid.W - 1, last + COLUMNS_BEYOND + y), rows.High == INT_MAX ? grid.W : rows.High - y);
			for (int x = std::max(std::max(0, first - COLUMNS_BEYOND + y), rows.Low == INT_MIN ? 0 : rows.Low - y); x <= right; x++) {
				Spot const & spot = grid.Look(x, y);
				if (spot.What == Ground::OUTSIDE) continue;
				int const left = (x - y) * HALF_WIDTH;
				int const top = (x + y - spot.Height) * LEVEL_PIXELS;
				Picture const & tall = tiles.Tall(spot.Tile, spot.Sub);
				int const from = std::min(0, static_cast<int>(tall.X));
				int const to = std::max(2 * HALF_WIDTH, tall.X + tall.W);
				for (int column = std::max(first, x - y - COLUMNS_BEYOND); column <= std::min(last, x - y + COLUMNS_BEYOND + 1); column++) {
					int const start = column * HALF_WIDTH - left;
					if (start + HALF_WIDTH <= from || start >= to) continue;
					for (int n = 0; n < PER_COLUMN; n++) {
						int const px = start + n * SAMPLE + 1;
						auto & list = spans[static_cast<std::size_t>(column - first) * PER_COLUMN + n];
						int const u = px < HALF_WIDTH ? px : 2 * HALF_WIDTH - 1 - px;
						if (u >= 0) {
							list.push_back(Span{top + 11 - u / 2, top + 11 + u / 2, y * grid.W + x, px >= HALF_WIDTH});
						}
						if (tall.W > 0 && px >= tall.X && px < tall.X + tall.W) {
							auto fill = [&](int from, int to) { list.push_back(Span{top + tall.Y + from, top + tall.Y + to, y * grid.W + x, px >= HALF_WIDTH}); };
							if (tall.Runs.empty()) fill(0, tall.H - 1);
							else for (auto const & run : tall.Runs[px - tall.X]) fill(run.first, run.second);
						}
					}
				}
			}
		}

		for (auto & list : spans) {
			std::sort(list.begin(), list.end(), [](Span const & a, Span const & b) {
				if (a.From != b.From) return a.From < b.From;
				if (a.To != b.To) return a.To < b.To;
				return a.Cell < b.Cell;
			});
			for (std::size_t n = 0, high = 0; n < list.size(); n++) {
				if (n > 0 && list[n].From > list[high].To + 1) {
					Gap const gap{list[n].Cell % grid.W, list[n].Cell / grid.W, list[high].Cell % grid.W, list[high].Cell / grid.W,
						list[n].Right, (list[n].From - list[high].To - 1) * SAMPLE, first + static_cast<int>((&list - spans.data()) / PER_COLUMN)};
					if (!Is_Edge(grid, gap) && !Is_Within_Whole(grid, gap)) gaps.push_back(gap);
				}
				if (list[n].To > list[high].To) high = n;
			}
		}
	}

	/*
	 * The gaps in the pixel columns first to last of the drawn map, numbered by X - Y; each is HALF_WIDTH wide. With rows
	 * given only the ground between them is looked at, and what is found at its upper end means nothing.
	 */
	inline std::vector<Gap> Find_Gaps(Grid const & grid, Tiles const & tiles, int first, int last, Rows rows = Rows{})
	{
		std::vector<Gap> gaps;
		first = std::max(first, -grid.H - 1);
		last = std::min(last, grid.W + 1);
		for (int from = first; from <= last; from += BAND) Find_Gaps_In_Band(grid, tiles, from, std::min(last, from + BAND - 1), rows, gaps);
		return gaps;
	}

	inline int Pixels_Of(std::vector<Gap> const & gaps)
	{
		int sum = 0;
		for (Gap const & gap : gaps) sum += gap.Pixels;
		return sum;
	}

	// The stretch of cells looked at in each row, first and last.
	struct Window
	{
		std::vector<std::pair<int, int>> Rows;
		int W = 0;

		Window(int w, int h) : Rows(static_cast<std::size_t>(h), std::pair(w, -1)), W(w) {}

		void Add(int x, int y, int r)
		{
			for (int ny = std::max(0, y - r); ny <= std::min(static_cast<int>(Rows.size()) - 1, y + r); ny++) {
				Rows[ny].first = std::min(Rows[ny].first, std::max(0, x - r));
				Rows[ny].second = std::max(Rows[ny].second, std::min(W - 1, x + r));
			}
		}

		Window Wider(int r) const
		{
			Window wide(W, static_cast<int>(Rows.size()));
			for (int y = 0; y < static_cast<int>(Rows.size()); y++) {
				if (Rows[y].first > Rows[y].second) continue;
				wide.Add(Rows[y].first, y, r);
				wide.Add(Rows[y].second, y, r);
			}
			return wide;
		}

		// F may add cells right of or below the one it is called for; they are still visited.
		template<typename F> void Each(F && f) const
		{
			for (int y = 0; y < static_cast<int>(Rows.size()); y++) {
				for (int x = Rows[y].first; x <= Rows[y].second; x++) f(x, y);
			}
		}
	};

	// A value for every cell, 0 by default. Only what was set is cleared, so one hole costs the same on a map of any size.
	template<typename T> struct Layer
	{
		std::vector<T> Values;
		std::vector<int> Used;

		void Set_Size(std::size_t size) { Values.assign(size, T{}); Used.clear(); }
		T operator[](int index) const { return Values[index]; }
		void Set(int index, T value) { if (Values[index] == T{}) Used.push_back(index); Values[index] = value; }
		void Clear() { for (int index : Used) Values[index] = T{}; Used.clear(); }
	};

	struct Hole
	{
		std::vector<Point> Cells;	// The cells at the foot of the gap and at its top, in row order.
		int Pixels = 0;
	};

	// Gaps that touch or stand within two cells of each other are one hole. In row order.
	inline std::vector<Hole> Find_Holes(Grid const & grid, std::vector<Gap> const & gaps)
	{
		std::vector<int> pixels(grid.Spots.size(), 0);
		std::vector<unsigned char> part(grid.Spots.size(), 0);
		for (Gap const & gap : gaps) {
			pixels[static_cast<std::size_t>(gap.Y) * grid.W + gap.X] += gap.Pixels;
			part[static_cast<std::size_t>(gap.Y) * grid.W + gap.X] = 1;
			part[static_cast<std::size_t>(gap.AboveY) * grid.W + gap.AboveX] = 1;
		}
		std::vector<Hole> holes;
		std::vector<Point> open;
		for (int y = 0; y < grid.H; y++) {
			for (int x = 0; x < grid.W; x++) {
				if (!part[static_cast<std::size_t>(y) * grid.W + x]) continue;
				Hole hole;
				open.assign(1, Point{x, y});
				part[static_cast<std::size_t>(y) * grid.W + x] = 0;
				while (!open.empty()) {
					Point const at = open.back();
					open.pop_back();
					hole.Cells.push_back(at);
					hole.Pixels += pixels[static_cast<std::size_t>(at.Y) * grid.W + at.X];
					for (int ny = at.Y - 2; ny <= at.Y + 2; ny++) {
						for (int nx = at.X - 2; nx <= at.X + 2; nx++) {
							if (grid.In(nx, ny) && part[static_cast<std::size_t>(ny) * grid.W + nx]) {
								part[static_cast<std::size_t>(ny) * grid.W + nx] = 0;
								open.push_back(Point{nx, ny});
							}
						}
					}
				}
				if (hole.Pixels < HOLE_PIXELS) continue;
				std::sort(hole.Cells.begin(), hole.Cells.end(), [](Point a, Point b) { return a.Y != b.Y ? a.Y < b.Y : a.X < b.X; });
				holes.push_back(hole);
			}
		}
		return holes;
	}

	/*
	 * Which of the eight neighbors stand one cliff higher, as the generator's own cliff pass asks.
	 */
	enum Side { N = 1, NE = 2, E = 4, SE = 8, S = 16, SW = 32, W = 64, NW = 128 };

	inline constexpr int AROUND[8][3] = {{0, -1, N}, {1, -1, NE}, {1, 0, E}, {1, 1, SE}, {0, 1, S}, {-1, 1, SW}, {-1, 0, W}, {-1, -1, NW}};

	inline int High_Sides(Grid const & grid, int x, int y)
	{
		Spot const & spot = grid.Look(x, y);
		int sides = 0;
		if (spot.What == Ground::OUTSIDE) return 0;
		for (auto const & at : AROUND) {
			Spot const & other = grid.Look(x + at[0], y + at[1]);
			if (other.What == Ground::OUTSIDE || other.What == Ground::SLOPE || other.Base != spot.Base + CLIFF) continue;
			if (other.Lifted && !(at[2] & (N | W | NW))) continue;
			sides |= at[2];
		}
		return sides;
	}

	// MapClass::Expand_High_Ground's own list of the notches no cliff piece fits.
	inline bool Is_Notch(Grid const & grid, int x, int y, int sides)
	{
		auto all = [&](int want) { return (sides & want) == want; };
		auto only = [&](int among, int want) { return (sides & among) == want; };
		if (all(N | W | SW | NE)) return true;
		if ((sides & W) && (High_Sides(grid, x + 1, y) & E)) return true;
		if ((sides & E) && (High_Sides(grid, x - 1, y) & W)) return true;
		if ((sides & S) && (High_Sides(grid, x, y - 1) & N)) return true;
		if ((sides & N) && (High_Sides(grid, x, y + 1) & S)) return true;
		if (all(SW | NE) && (!all(S | E) || (sides & (N | NW | W))) && (!all(N | W) || (sides & (S | SE | E)))) return true;
		if (all(NW | SE) && (!all(W | S) || (sides & (N | E | NE))) && (!all(N | E) || (sides & (W | SW | S)))) return true;
		if (only(W | S | SE, W | SE) || only(N | W | NE, W | NE) || only(SW | S | E, SW | E) || only(N | NW | E, NW | E)
			|| only(S | E | NE, S | NE) || only(NW | W | S, NW | S) || only(N | SE | E, N | SE) || only(N | W | SW, N | SW)) return true;
		return all(N | S) || all(W | E);
	}

	// The rim of high ground stands on the low cells beside it, except below a corner that points at the viewer.
	inline bool Is_Rim(int sides) { return (sides & ~NW) != 0; }

	inline bool Has_Rim(Grid const & grid, int x, int y) { return !grid.Look(x, y).Low && Is_Rim(High_Sides(grid, x, y)); }

	/*
	 * Mends the holes of one map. Every hole is tried in several ways, from new pieces alone to ground that moves. The way
	 * that leaves the least open wins, unless it cuts off a route. The whole map is only walked for the first search and the
	 * first look at its routes; after that the work goes by the cells a mend changes.
	 */
	class Mender
	{
	public:
		struct Result { int Found = 0; int Mended = 0; int Left = 0; int LeftPixels = 0; int LargestPixels = 0; };

		Grid & Map;
		Tiles const & Pieces;
		int First, Last;				// The pixel columns the map fills from top to bottom.
		RMGSymmetry::Mode Mode = RMGSymmetry::Mode::None;
		int CenterSum = 0;
		std::vector<Point> Starts;
		std::vector<std::pair<Point, Point>> Decks;		// The ends of each elevated span.

		Mender(Grid & grid, Tiles const & tiles, int first, int last) : Map(grid), Pieces(tiles), First(first), Last(last),
			ByColumn(static_cast<std::size_t>(std::max(0, last - first + 1))), Stale(ByColumn.size(), 1) {}

		// Another picture lies on this cell now.
		void Renew(int x, int y)
		{
			for (int c = std::max(First, x - y - COLUMNS_BEYOND); c <= std::min(Last, x - y + COLUMNS_BEYOND + 1); c++) Stale[c - First] = 1;
		}

		// The holes of the map as it is. Only columns renewed since the last search are searched again.
		std::vector<Hole> Search()
		{
			int const count = static_cast<int>(Stale.size());
			for (int c = 0; c < count; c++) {
				if (!Stale[c]) continue;
				int end = c;
				while (end + 1 < count && Stale[end + 1] && end - c < BAND - 1) end++;
				for (int k = c; k <= end; k++) { ByColumn[k].clear(); Stale[k] = 0; }
				for (Gap const & gap : Find_Gaps(Map, Pieces, First + c, First + end)) ByColumn[gap.Column - First].push_back(gap);
				c = end;
			}
			std::vector<Gap> gaps;
			for (auto const & column : ByColumn) gaps.insert(gaps.end(), column.begin(), column.end());
			return Find_Holes(Map, gaps);
		}

		Result Run()
		{
			Result result;
			for (Spot & spot : Map.Spots) spot.Lifted = spot.What == Ground::KEPT && Pieces.Rise(spot.Tile, spot.Sub) >= CLIFF;
			Find_Strays();
			std::vector<Hole> left = Search();
			result.Found = static_cast<int>(left.size());
			if (left.empty()) return result;

			std::size_t const size = Map.Spots.size();
			Work = Map;
			for (auto * layer : {&GapCell, &Active, &Reach, &Lay, &Fresh, &Edited, &Near, &Cut}) layer->Set_Size(size);
			for (auto * layer : {&Moved, &Wish}) layer->Set_Size(size);
			Level.Set_Size(size);
			Owner.Set_Size(size);
			Pinned.Set_Size(static_cast<std::size_t>(Map.W + 1) * (Map.H + 1));
			Label_All();
			Find_Reached();

			// What one hole leaves open at its edge is looked at again, now with the ground as it lies.
			for (int pass = 0; pass < PASSES && !left.empty(); pass++) {
				bool any = false;
				for (Hole const & hole : left) if (Mend(hole, {Way::PIECES, Way::RAISE, Way::LOWER, Way::WHOLE})) any = true;
				if (!any) break;
				left = Search();
			}
			// Where high ground cannot step back from a shore or a road, its wall is laid over them.
			for (int pass = 0; pass < 2 && !left.empty(); pass++) {
				bool any = false;
				for (Hole const & hole : left) if (Mend(hole, {Way::COVER, Way::COVER_ROUND})) any = true;
				if (!any) break;
				left = Search();
			}
			result.Left = static_cast<int>(left.size());
			result.Mended = std::max(0, result.Found - result.Left);
			for (Hole const & hole : left) {
				result.LeftPixels += hole.Pixels;
				result.LargestPixels = std::max(result.LargestPixels, hole.Pixels);
			}
			return result;
		}

	private:
		enum class Way {
			PIECES,			// New pieces only.
			RAISE,			// The low ground comes up until a cliff fits.
			LOWER,			// The high ground goes down.
			WHOLE,			// Pieces that lost some of their cells get them back first.
			COVER,			// The wall is laid over a kept cell below it,
			COVER_ROUND		// or over all of them round the hole.
		};

		std::vector<std::vector<Gap>> ByColumn;		// What the last search found.
		std::vector<unsigned char> Stale;
		Grid Work;							// The map with the change under trial; the same as Map between two trials.
		Layer<unsigned char> Edited;		// The cells of Work that may differ.
		Layer<unsigned char> GapCell, Active, Reach, Lay, Fresh;
		Layer<signed char> Moved, Wish;
		Layer<short> Level;
		Layer<unsigned char> Pinned;		// By corners.
		std::vector<short> Home;			// The level of the rest of a kept piece, where a part of it was torn up from it.

		void Find_Strays()
		{
			Home.assign(Map.Spots.size(), -1);
			for (int y = 0; y < Map.H; y++) {
				for (int x = 0; x < Map.W; x++) {
					Spot const & spot = Map.Look(x, y);
					if (spot.What != Ground::KEPT || spot.Fixed) continue;
					int const across = std::max(1, Pieces.Width(spot.Tile));
					int const left = x - spot.Sub % across, top = y - spot.Sub / across;
					int home = spot.Base;
					for (int sub = 0; sub < 4 * across; sub++) {
						Spot const & part = Map.Look(left + sub % across, top + sub / across);
						if (part.What == Ground::KEPT && part.Tile == spot.Tile && part.Sub == sub) home = std::min<int>(home, part.Base);
					}
					if (home < spot.Base) Home[Map.Index(x, y)] = static_cast<short>(home);
				}
			}
		}

		struct Trial
		{
			std::vector<std::pair<int, Spot>> Cells;
			std::vector<int> Changed;		// Cells whose level is another one.
			int Open = 0;
			bool Good = false;
		};

		Spot & Edit(int index)
		{
			Edited.Set(index, 1);
			return Work.Spots[index];
		}

		void Undo()
		{
			for (int index : Edited.Used) Work.Spots[index] = Map.Spots[index];
			Edited.Clear();
			for (auto * layer : {&GapCell, &Active, &Reach, &Lay, &Fresh, &Pinned}) layer->Clear();
			for (auto * layer : {&Moved, &Wish}) layer->Clear();
			Level.Clear();
		}

		template<typename F> void For_Copies(int x, int y, F && f) const
		{
			for (int k = 0; k < RMGSymmetry::Copy_Count(Mode); k++) {
				RMGSymmetry::Point const at = RMGSymmetry::Transform_Cell({x, y}, CenterSum, Mode, k);
				if (Map.In(at.X, at.Y)) f(at.X, at.Y);
			}
		}

		static bool Is_Loose(Spot const & spot) { return (spot.What == Ground::PLAIN || spot.What == Ground::ROCK || spot.What == Ground::OUTSIDE) && !spot.Fixed; }

		// Rock may be laid here.
		static bool Is_Free(Grid const & grid, int x, int y)
		{
			Spot const & spot = grid.Look(x, y);
			return spot.What != Ground::OUTSIDE && Is_Loose(spot) && !spot.Stands;
		}

		// A cell may change its level only if every copy of it may.
		bool Can_Move(Grid const & grid, int x, int y) const
		{
			if (grid.Look(x, y).What == Ground::OUTSIDE) return false;
			bool can = Is_Loose(grid.Look(x, y));
			For_Copies(x, y, [&](int cx, int cy) { if (!Is_Loose(grid.Look(cx, cy)) && grid.Look(cx, cy).Base == grid.Look(x, y).Base) can = false; });
			return can;
		}

		static int Top(Grid const & grid, int x, int y)
		{
			Spot const & spot = grid.Look(x, y);
			if (spot.What == Ground::KEPT || spot.What == Ground::SLOPE) return spot.Height;
			return spot.Base + (Has_Rim(grid, x, y) ? CLIFF : 0);
		}

		/*
		 * The gaps are only counted in columns the change can reach.
		 */
		int Open_In(Grid const & grid, std::vector<unsigned char> const & columns, Rows rows) const
		{
			int open = 0;
			for (int c = 0; c < static_cast<int>(columns.size()); c++) {
				if (!columns[c]) continue;
				int end = c;
				while (end + 1 < static_cast<int>(columns.size()) && columns[end + 1]) end++;
				open += Pixels_Of(Find_Gaps(grid, Pieces, First + c, First + end, rows));
				c = end;
			}
			return open;
		}

		bool Mend(Hole const & hole, std::initializer_list<Way> ways)
		{
			std::vector<Gap> gaps;
			Rows rows{hole.Cells[0].X + hole.Cells[0].Y, hole.Cells[0].X + hole.Cells[0].Y};
			for (Point at : hole.Cells) rows = Rows{std::min(rows.Low, at.X + at.Y), std::max(rows.High, at.X + at.Y)};
			rows = Rows{rows.Low - ROWS_BEYOND, rows.High + ROWS_BEYOND};
			for (Gap const & gap : Find_Gaps(Map, Pieces, std::max(First, Column_Range(hole).X), std::min(Last, Column_Range(hole).Y), rows)) {
				for (Point at : hole.Cells) {
					if (at.X == gap.X && at.Y == gap.Y) { gaps.push_back(gap); break; }
				}
			}
			if (gaps.empty()) return false;		// Went with an earlier one.

			Trial best;
			bool have = false;
			for (Way way : ways) {
				Trial trial = Attempt(gaps, way);
				if (trial.Good) for (int index : Edited.Used) trial.Cells.push_back({index, Work.Spots[index]});
				Undo();
				if (!trial.Good) continue;
				if (!have || trial.Open < best.Open || (trial.Open == best.Open && trial.Changed.size() < best.Changed.size())) {
					best = std::move(trial);
					have = true;
				}
				if (way == Way::PIECES && best.Open <= 0) break;
			}
			if (!have) return false;
			for (auto const & cell : best.Cells) Edit(cell.first) = cell.second;
			Trace_Routes();
			Settle_Routes();
			for (auto const & cell : best.Cells) {
				Map.Spots[cell.first] = cell.second;
				Renew(cell.first % Map.W, cell.first / Map.W);
			}
			Undo();
			for (int index : best.Changed) Home[index] = -1;
			Find_Reached();
			return true;
		}

		static Point Column_Range(Hole const & hole)
		{
			int low = hole.Cells[0].X - hole.Cells[0].Y;
			int high = low;
			for (Point at : hole.Cells) {
				low = std::min(low, at.X - at.Y);
				high = std::max(high, at.X - at.Y);
			}
			return Point{low - 2, high + 3};
		}

		Trial Attempt(std::vector<Gap> const & gaps, Way way)
		{
			Trial trial;
			Grid const & grid = Work;
			Window window(grid.W, grid.H);

			auto mark = [&](Layer<unsigned char> & what, int x, int y, int r) {
				for (int ny = std::max(0, y - r); ny <= std::min(grid.H - 1, y + r); ny++) {
					for (int nx = std::max(0, x - r); nx <= std::min(grid.W - 1, x + r); nx++) what.Set(grid.Index(nx, ny), 1);
				}
			};
			for (Gap const & gap : gaps) {
				GapCell.Set(grid.Index(gap.X, gap.Y), 1);
				GapCell.Set(grid.Index(gap.AboveX, gap.AboveY), 1);
				Point const behind{gap.Right ? gap.X : gap.X - 1, gap.Right ? gap.Y - 1 : gap.Y};
				if (grid.In(behind.X, behind.Y)) GapCell.Set(grid.Index(behind.X, behind.Y), 1);
				for (Point at : {Point{gap.X, gap.Y}, Point{gap.AboveX, gap.AboveY}}) {
					For_Copies(at.X, at.Y, [&](int x, int y) {
						mark(Active, x, y, 2);
						mark(Reach, x, y, REACH);
						window.Add(x, y, REACH + 3);
					});
				}
			}

			if (way == Way::COVER || way == Way::COVER_ROUND) {
				window.Each([&](int x, int y) {
					int const n = grid.Index(x, y);
					Spot const & spot = grid.Spots[n];
					if (!(way == Way::COVER ? GapCell : Active)[n] || spot.What != Ground::KEPT || spot.Fixed || spot.Lifted) return;
					auto bare = [&](int nx, int ny) {
						return grid.Look(nx, ny).What != Ground::OUTSIDE && (GapCell[n] || Is_Loose(grid.Look(nx, ny))) && Top(grid, nx, ny) >= spot.Base + CLIFF;
					};
					if (bare(x, y - 1) || bare(x - 1, y)) {
						For_Copies(x, y, [&](int cx, int cy) {
							Spot const & old = grid.Look(cx, cy);
							if (old.What != Ground::KEPT || old.Fixed || old.Lifted) return;
							Spot & copy = Edit(grid.Index(cx, cy));
							copy.What = Ground::ROCK;
							copy.Low = way == Way::COVER && (High_Sides(grid, cx, cy) & (N | E | S | W)) == 0;
							GapCell.Set(grid.Index(cx, cy), 1);
						});
					}
				});
			}
			bool const solve = way == Way::RAISE || way == Way::LOWER || way == Way::WHOLE;
			if (way == Way::WHOLE && !Make_Whole(window)) return trial;
			if (solve) {
				window.Each([&](int x, int y) {
					int const n = grid.Index(x, y);
					if (!Reach[n] || Home[n] < 0) return;
					Spot & spot = Edit(n);
					spot.Height = static_cast<short>(spot.Height - spot.Base + Home[n]);
					spot.Base = Home[n];
					Moved.Set(n, -1);
					mark(Active, x, y, 2);
				});
			}
			if (solve && !Solve(window, way)) return trial;
			trial.Changed = Moved.Used;
			if (solve && trial.Changed.empty()) return trial;

			for (int index : trial.Changed) mark(Lay, index % grid.W, index / grid.W, 2);		// The rim, and the foot below it.
			for (Gap const & gap : gaps) {
				For_Copies(gap.X, gap.Y, [&](int x, int y) { mark(Lay, x, y, 1); });
				For_Copies(gap.AboveX, gap.AboveY, [&](int x, int y) { mark(Lay, x, y, 1); });
			}
			if (!Lay_Pieces(window) || !Ease_Hills(window.Wider(EASE + 1))) return trial;

			std::vector<unsigned char> columns(static_cast<std::size_t>(Last - First + 1), 0);
			Rows rows{INT_MAX, INT_MIN};
			for (int index : Edited.Used) {
				int const x = index % grid.W, y = index / grid.W;
				Spot const & a = Map.Spots[index];
				Spot const & b = grid.Spots[index];
				if (a.Tile == b.Tile && a.Sub == b.Sub && a.Height == b.Height && a.Ramp == b.Ramp) continue;
				rows = Rows{std::min(rows.Low, x + y), std::max(rows.High, x + y)};
				for (int c = std::max(First, x - y - 1); c <= std::min(Last, x - y + 2); c++) columns[c - First] = 1;
			}
			if (rows.Low > rows.High) return trial;
			rows = Rows{rows.Low - ROWS_BEYOND, rows.High + ROWS_BEYOND};
			int const before = Open_In(Map, columns, rows);
			trial.Open = Open_In(grid, columns, rows) - before;
			int here = 0;
			for (Gap const & gap : gaps) here += gap.Pixels;
			trial.Open += here;					// What stays open of this hole, and whatever the change tore open elsewhere.
			trial.Good = trial.Open < here && Keeps_Routes();
			return trial;
		}

		// The head of a narrow bridge is drawn for a bank that steps back beside it. Where the bank runs straight on and its
		// cliff took the place of some of the head's cells, they come back, and the bank has to step back.
		bool Make_Whole(Window const & window)
		{
			Grid const & grid = Work;
			std::vector<Point> parts;
			window.Each([&](int x, int y) {
				if (Active[grid.Index(x, y)] && grid.Look(x, y).What == Ground::KEPT) parts.push_back(Point{x, y});
			});
			bool any = false;
			for (Point at : parts) {
				Spot const part = grid.Look(at.X, at.Y);
				int const across = std::max(1, Pieces.Width(part.Tile));
				for (int sub = 0; sub < 4 * across; sub++) {
					int const x = at.X + sub % across - part.Sub % across, y = at.Y + sub / across - part.Sub / across;
					if (!grid.In(x, y) || !Active[grid.Index(x, y)] || grid.Look(x, y).What != Ground::ROCK || !Pieces.Has(part.Tile, sub)) continue;
					Spot & spot = Edit(grid.Index(x, y));
					spot.What = Ground::KEPT;
					spot.Tile = part.Tile;
					spot.Sub = static_cast<short>(sub);
					spot.Base = part.Base;
					spot.Height = static_cast<short>(part.Base + Pieces.Rise(part.Tile, sub));
					spot.Ramp = 0;
					spot.Lifted = Pieces.Rise(part.Tile, sub) >= CLIFF;
					GapCell.Set(grid.Index(x, y), 1);
					Moved.Set(grid.Index(x, y), -1);
					any = true;
				}
			}

			// A row of a way lies one level too high: its cells go down to meet the row below them.
			constexpr int DOWN[4][2] = {{-1, 0}, {0, -1}, {1, 0}, {0, 1}};
			std::vector<int> high;
			window.Each([&](int x, int y) {
				Spot const & spot = grid.Look(x, y);
				if (!Active[grid.Index(x, y)] || spot.What != Ground::SLOPE || spot.Fixed) return;
				bool const ramp = spot.Ramp >= 1 && spot.Ramp <= 4;
				Spot const & below = ramp ? grid.Look(x + DOWN[spot.Ramp - 1][0], y + DOWN[spot.Ramp - 1][1]) : grid.Nowhere;
				if (below.What == Ground::SLOPE && below.Ramp == spot.Ramp && below.Height == spot.Height - 2) high.push_back(grid.Index(x, y));
			});
			for (int index : high) {
				Spot const & spot = grid.Spots[index];
				int const across = std::max(1, Pieces.Width(spot.Tile));
				int const x = index % grid.W - spot.Sub % across, y = index / grid.W - spot.Sub / across;
				int const level = spot.Height - Pieces.Rise(spot.Tile, spot.Sub), tile = spot.Tile;
				for (int sub = 0; sub < 4 * across; sub++) {
					if (!grid.In(x + sub % across, y + sub / across)) continue;
					int const at = grid.Index(x + sub % across, y + sub / across);
					Spot const & old = grid.Spots[at];
					if (old.Tile != tile || old.Sub != sub || old.What != Ground::SLOPE || old.Fixed || Moved[at]) continue;
					if (old.Height - Pieces.Rise(tile, sub) != level) continue;
					Spot & part = Edit(at);
					part.Height--;
					part.Base = static_cast<short>(std::max(0, part.Base - 1));
					Moved.Set(at, -1);
					any = true;
				}
			}
			return any;
		}

		/*
		 * Moves levels one cliff at a time until every step in reach is one a cliff piece can wall. All cells are judged
		 * on the same state and moved together, and copies move with their twins, so a symmetric map stays one.
		 */
		bool Solve(Window const & window, Way way)
		{
			Grid const & grid = Work;

			auto can = [&](int x, int y, int direction) {
				if (!grid.In(x, y) || !Reach[grid.Index(x, y)] || Moved[grid.Index(x, y)] == -direction) return false;
				return Can_Move(grid, x, y);
			};
			auto want = [&](int x, int y, int direction) {
				int const goal = grid.Look(x, y).Base + direction * CLIFF;
				For_Copies(x, y, [&](int cx, int cy) {
					int const index = grid.Index(cx, cy);
					Spot const & spot = grid.Spots[index];
					if (spot.What == Ground::OUTSIDE || !Is_Loose(spot) || (goal - spot.Base) * direction <= 0) return;
					if (Wish[index] == -1 && direction > 0) return;		// Lowering wins where both are asked for.
					Level.Set(index, static_cast<short>(Wish[index] != direction ? goal : direction > 0 ? std::max<int>(goal, Level[index]) : std::min<int>(goal, Level[index])));
					Wish.Set(index, static_cast<signed char>(direction));
				});
			};
			// Takes away what makes a cell a rim.
			auto lower_around = [&](int x, int y) {
				Spot const & spot = grid.Look(x, y);
				bool any = false;
				for (auto const & at : AROUND) {
					Spot const & other = grid.Look(x + at[0], y + at[1]);
					if (at[2] == NW || other.What == Ground::OUTSIDE || other.What == Ground::SLOPE || other.Base != spot.Base + CLIFF) continue;
					if (!can(x + at[0], y + at[1], -1)) continue;
					want(x + at[0], y + at[1], -1);
					any = true;
				}
				return any;
			};

			for (int round = 0; round < 4 * REACH; round++) {
				Wish.Clear();

				for (int y = 0; y < grid.H; y++) {
					for (int x = window.Rows[y].first; x <= window.Rows[y].second; x++) {
						int const index = grid.Index(x, y);
						if (!Active[index]) continue;
						Spot const & spot = grid.Spots[index];
						if (spot.What == Ground::OUTSIDE) continue;
						if (spot.What == Ground::SLOPE) {
							// No piece of a way is the foot of a cliff, so high ground beside one steps back.
							for (int k = 0; k < 2; k++) {
								int const nx = k ? x - 1 : x, ny = k ? y : y - 1;
								if (!Is_Loose(grid.Look(nx, ny)) || Top(grid, nx, ny) < spot.Height + CLIFF) continue;
								if (!GapCell[index] && !Moved[grid.Index(nx, ny)]) continue;
								if (Has_Rim(grid, nx, ny)) lower_around(nx, ny);
								else if (can(nx, ny, -1)) want(nx, ny, -1);
							}
							// The high end of a way stands in the line of a cliff, so the cell beside it is the cliff's rim.
							for (int k = 0; k < 2; k++) {
								int const nx = k ? x : x + 1, ny = k ? y + 1 : y;
								if (!Is_Free(grid, nx, ny) || spot.Height - Top(grid, nx, ny) < CLIFF - 1) continue;
								int const bx = k ? nx - 1 : nx, by = k ? ny : ny - 1;
								if (grid.Look(bx, by).What != Ground::SLOPE && grid.Look(bx, by).Base <= grid.Look(nx, ny).Base && can(bx, by, 1)) want(bx, by, 1);
							}
							continue;
						}
						bool const shifted = Moved[index] != 0;

						// Steps of more than one cliff.
						for (auto const & at : AROUND) {
							int const nx = x + at[0], ny = y + at[1];
							Spot const & other = grid.Look(nx, ny);
							if (other.What == Ground::OUTSIDE) continue;
							if (other.What == Ground::SLOPE) {
								if (at[0] != 0 && at[1] != 0) continue;
								if (spot.Base > other.Base + CLIFF && can(x, y, -1)) want(x, y, -1);
								else if (spot.Base < other.Base && can(x, y, 1)) want(x, y, 1);
								continue;
							}
							if (other.Base - spot.Base <= CLIFF) continue;
							if (way == Way::RAISE && can(x, y, 1)) want(x, y, 1);
							else if (can(nx, ny, -1)) want(nx, ny, -1);
							else if (can(x, y, 1)) want(x, y, 1);
						}

						int const sides = High_Sides(grid, x, y);
						bool const free = Is_Free(grid, x, y);
						if (free && sides != 0 && Is_Notch(grid, x, y, sides)) {
							if (can(x, y, 1)) want(x, y, 1);
							else lower_around(x, y);
						}
						if (spot.Stands && Is_Rim(sides)) {
							if (can(x, y, 1)) want(x, y, 1);
							else lower_around(x, y);
						}

						// The walls the viewer sees, north and west of the cell.
						int const top = Top(grid, x, y);
						for (int k = 0; k < 2; k++) {
							int const nx = k ? x - 1 : x, ny = k ? y : y - 1;
							Spot const & other = grid.Look(nx, ny);
							if (other.What == Ground::OUTSIDE || other.What == Ground::SLOPE || other.What == Ground::KEPT) continue;
							if (Top(grid, nx, ny) < top + CLIFF) continue;
							bool const rim = Has_Rim(grid, nx, ny);
							if (free) {
								if (!Is_Rim(sides)) continue;		// An ordinary foot.
								// A foot that is a rim as well has no room for the wall above it.
								if (way == Way::RAISE && can(x, y, 1)) want(x, y, 1);
								else if (rim) lower_around(nx, ny);
								else if (can(nx, ny, -1)) want(nx, ny, -1);
							} else if (shifted || Moved[grid.Index(nx, ny)] || (GapCell[index] && GapCell[grid.Index(nx, ny)]) || (rim && GapCell[index])) {
								// Water and the like take no foot, so the high ground steps back.
								if (rim) lower_around(nx, ny);
								else if (can(nx, ny, -1)) want(nx, ny, -1);
							}
						}
					}
				}

				if (Wish.Used.empty()) return true;
				for (int index : Wish.Used) {
					Spot & spot = Edit(index);
					spot.Base = Level[index];
					if (spot.Base < 0 || spot.Base > LEVEL_MAX) return false;
					Moved.Set(index, Wish[index]);
					int const x = index % grid.W, y = index / grid.W;
					for (int ny = std::max(0, y - 2); ny <= std::min(grid.H - 1, y + 2); ny++) {
						for (int nx = std::max(0, x - 2); nx <= std::min(grid.W - 1, x + 2); nx++) Active.Set(grid.Index(nx, ny), 1);
					}
				}
			}
			return false;
		}

		void Put(Spot & spot, int piece, int sub, int height) const
		{
			spot.Tile = Pieces.CliffFirst + piece - 1;
			spot.Sub = static_cast<short>(sub);
			spot.Height = static_cast<short>(height);
			spot.Ramp = 0;
			spot.What = Ground::ROCK;
			spot.Walk = false;
		}

		static int Pick(int x, int y, int count) { return static_cast<int>(((x * 7 + y * 13) ^ (x * y >> 3)) & 0x7FFF) % count; }

		// The levels stand; from here on only pieces change. Fresh are the cells that lie level now, whatever hill they were
		// part of.
		bool Lay_Pieces(Window & window)
		{
			Grid const & grid = Work;
			auto misfits = [&](int x, int y) {
				if (!Is_Free(grid, x, y)) return false;
				return grid.Look(x, y).What == Ground::ROCK ? grid.Look(x, y).Height != Top(grid, x, y) : Has_Rim(grid, x, y);
			};
			auto torn = [&](int x, int y, int nx, int ny) {
				return grid.In(nx, ny) && Fresh[grid.Index(nx, ny)] && grid.Look(nx, ny).What == Ground::ROCK && grid.Look(nx, ny).Tile == grid.Look(x, y).Tile;
			};
			for (int y = 0; y < grid.H; y++) {
				for (int x = window.Rows[y].first; x <= window.Rows[y].second; x++) {
					int const index = grid.Index(x, y);
					Spot const & spot = grid.Spots[index];
					if (!Lay[index] || spot.What == Ground::OUTSIDE || (!Is_Loose(spot) && spot.What != Ground::ROCK) || (spot.Stands && !Moved[index])) continue;
					bool stays = !GapCell[index] && !misfits(x, y - 1) && !misfits(x - 1, y) && !torn(x, y, x, y - 1) && !torn(x, y, x - 1, y);
					for (int ny = std::max(0, y - 2); ny <= std::min(grid.H - 1, y + 2); ny++) {
						for (int nx = std::max(0, x - 2); nx <= std::min(grid.W - 1, x + 2); nx++) if (Moved[grid.Index(nx, ny)]) stays = false;
					}
					if (stays && spot.What == Ground::ROCK && spot.Height == Top(grid, x, y)) continue;
					Fresh.Set(index, 1);
					// A new height wants new feet below it, and a piece goes as a whole; both come later in this same order.
					bool const other = misfits(x, y);
					for (Point at : {Point{x + 1, y}, Point{x, y + 1}, Point{x + 1, y + 1}}) {
						if (!grid.In(at.X, at.Y) || (!other && (spot.What != Ground::ROCK || grid.Look(at.X, at.Y).Tile != spot.Tile))) continue;
						Lay.Set(grid.Index(at.X, at.Y), 1);
						window.Add(at.X, at.Y, 0);
					}
				}
			}

			auto rim_of = [&](int x, int y) { return Has_Rim(grid, x, y); };
			auto wall = [&](int x, int y, int nx, int ny) {
				Spot const & other = grid.Look(nx, ny);
				if (other.What == Ground::OUTSIDE || other.What == Ground::SLOPE || (other.What == Ground::KEPT && Pieces.Rise(other.Tile, other.Sub) == 0 && !other.Base)) return false;
				return Top(grid, nx, ny) >= Top(grid, x, y) + CLIFF;
			};
			bool good = true;
			auto is_fresh = [&](int x, int y) { return grid.In(x, y) && Fresh[grid.Index(x, y)] == 1; };
			auto foot_of = [&](int x, int y) { return (wall(x, y, x, y - 1) ? N : 0) | (wall(x, y, x - 1, y) ? W : 0); };
			auto put = [&](int x, int y, int piece, int sub, bool high) {
				Spot & spot = Edit(grid.Index(x, y));
				if (spot.Stands) good = false;
				int const height = spot.Base + (high ? CLIFF : 0);
				if (spot.Fixed && height != spot.Height) good = false;		// Rock among fixed things may go, but the ground stays where it is.
				Put(spot, piece, sub, height);
				Fresh.Set(grid.Index(x, y), 2);
			};

			for (int y = 0; y < grid.H; y++) {
				for (int x = window.Rows[y].first; x <= window.Rows[y].second; x++) {
					if (!is_fresh(x, y)) continue;
					int const sides = High_Sides(grid, x, y);
					if (!rim_of(x, y)) continue;
					auto all = [&](int want) { return (sides & want) == want; };
					int const pick = Pick(x, y, 3);
					if (all(N | W)) put(x, y, 34, 0, true);
					else if (all(N | E)) put(x, y, 39, 0, true);
					else if (all(E | S)) put(x, y, 33, 0, true);
					else if (all(S | W)) put(x, y, 40, 0, true);
					else if (sides & E) {
						int const next = High_Sides(grid, x, y + 1);
						if (is_fresh(x, y + 1) && (next & (N | E | S | W)) == E) { put(x, y, 35 + pick, 0, true); put(x, y + 1, 35 + pick, 1, true); }
						else put(x, y, 38, 0, true);
					} else if (sides & W) {
						int const next = High_Sides(grid, x, y + 1);
						if (is_fresh(x, y + 1) && (next & (N | E | S | W)) == W && is_fresh(x + 1, y) && is_fresh(x + 1, y + 1)
							&& !rim_of(x + 1, y) && !rim_of(x + 1, y + 1) && foot_of(x + 1, y) == W && foot_of(x + 1, y + 1) == W) {
							put(x, y, 15 + pick, 0, true); put(x + 1, y, 15 + pick, 1, false);
							put(x, y + 1, 15 + pick, 2, true); put(x + 1, y + 1, 15 + pick, 3, false);
						} else put(x, y, 18, 0, true);
					} else if (sides & S) {
						int const next = High_Sides(grid, x + 1, y);
						if (is_fresh(x + 1, y) && (next & (N | E | S | W)) == S) { put(x, y, 23 + pick, 0, true); put(x + 1, y, 23 + pick, 1, true); }
						else put(x, y, 26, 0, true);
					} else if (sides & N) {
						int const next = High_Sides(grid, x + 1, y);
						if (is_fresh(x + 1, y) && (next & (N | E | S | W)) == N && is_fresh(x, y + 1) && is_fresh(x + 1, y + 1)
							&& !rim_of(x, y + 1) && !rim_of(x + 1, y + 1) && foot_of(x, y + 1) == N && foot_of(x + 1, y + 1) == N) {
							put(x, y, 5 + pick, 0, true); put(x + 1, y, 5 + pick, 1, true);
							put(x, y + 1, 5 + pick, 2, false); put(x + 1, y + 1, 5 + pick, 3, false);
						} else put(x, y, 8, 0, true);
					}
					else if (sides & NE) put(x, y, 2, 0, true);
					else if (sides & SE) put(x, y, 29 + (pick & 1), 0, true);
					else put(x, y, 22, 0, true);
				}
			}

			for (int y = 0; y < grid.H; y++) {
				for (int x = window.Rows[y].first; x <= window.Rows[y].second; x++) {
					if (!is_fresh(x, y)) continue;
					int const foot = foot_of(x, y);
					auto piece = [&](int nx, int ny) { return grid.Look(nx, ny).What == Ground::ROCK ? grid.Look(nx, ny).Tile - Pieces.CliffFirst + 1 : 0; };
					if (foot == (N | W)) put(x, y, 12 + Pick(x, y, 3), 0, false);
					else if (foot == W) put(x, y, piece(x - 1, y) == 22 ? 22 : 18, 1, false);
					else if (foot == N) put(x, y, piece(x, y - 1) == 2 ? 2 : 8, 1, false);
					else {
						int const index = grid.Index(x, y);
						bool const moves = Moved[index] || grid.Spots[index].What == Ground::ROCK;
						if (!moves && !GapCell[index]) continue;
						Spot & spot = Edit(index);
						if (spot.Fixed && spot.Height != spot.Base) good = false;
						Fresh.Set(index, 2);
						if (moves || spot.Ramp != 0) { spot.Tile = 0; spot.Sub = 0; }
						if (moves) spot.Walk = true;
						spot.What = Ground::PLAIN;
						spot.Height = spot.Base;
						spot.Ramp = 0;
					}
				}
			}
			return good;
		}

		static int Corner(Spot const & spot, int k) { return spot.Height - spot.Base + RampCorners::Levels[spot.Ramp < RampCorners::COUNT ? spot.Ramp : 0][k]; }

		// Hills run out level towards new pieces.
		bool Ease_Hills(Window const & window)
		{
			Grid const & grid = Work;
			constexpr int CORNER[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
			window.Each([&](int x, int y) {
				if (Fresh[grid.Index(x, y)] != 2) return;
				for (auto const & at : CORNER) Pinned.Set((y + at[1]) * (grid.W + 1) + x + at[0], 1);
			});
			auto distance = [&](int x, int y) {
				for (int r = 0; r < EASE; r++) {
					for (int ny = std::max(0, y - r); ny <= std::min(grid.H, y + r); ny++) {
						for (int nx = std::max(0, x - r); nx <= std::min(grid.W, x + r); nx++) {
							if (Pinned[ny * (grid.W + 1) + nx]) return r;
						}
					}
				}
				return EASE;
			};
			for (int y = 0; y < grid.H; y++) {
				for (int x = window.Rows[y].first; x <= window.Rows[y].second; x++) {
					Spot const & old_spot = grid.Look(x, y);
					if (old_spot.What != Ground::PLAIN || (old_spot.Height == old_spot.Base && old_spot.Ramp == 0)) continue;
					int corner[4];
					int low = 99;
					bool same = true;
					for (int k = 0; k < 4; k++) {
						int const away = distance(x + CORNER[k][0], y + CORNER[k][1]);
						int const old = Corner(old_spot, k);
						corner[k] = away >= EASE ? old : std::clamp(old, -away, away);
						if (corner[k] != old) same = false;
						low = std::min(low, corner[k]);
					}
					if (same) continue;
					if (old_spot.Fixed) return false;
					int ramp = 0;
					while (ramp < RampCorners::COUNT) {
						bool fits = true;
						for (int k = 0; k < 4; k++) if (RampCorners::Levels[ramp][k] != corner[k] - low) fits = false;
						if (fits) break;
						ramp++;
					}
					if (ramp == RampCorners::COUNT) return false;
					Spot & spot = Edit(grid.Index(x, y));
					spot.Ramp = static_cast<unsigned char>(ramp);
					spot.Height = static_cast<short>(spot.Base + low);
					spot.Tile = ramp ? Pieces.SlopeFirst + ramp - 1 : 0;
					spot.Sub = 0;
				}
			}
			return true;
		}

		// Can a unit on foot stand here?
		static bool Is_Open(Grid const & grid, int x, int y)
		{
			Spot const & spot = grid.Look(x, y);
			if (spot.What == Ground::OUTSIDE || spot.What == Ground::ROCK || !spot.Walk) return false;
			if (spot.What != Ground::PLAIN) return true;
			// The generator's rules close the ground right behind a cliff.
			constexpr int BEHIND[6][2] = {{0, -1}, {-1, 0}, {1, 1}, {1, 0}, {0, 1}, {2, 2}};
			for (auto const & at : BEHIND) {
				Spot const & other = grid.Look(x + at[0], y + at[1]);
				if (other.What != Ground::OUTSIDE && other.What != Ground::SLOPE && other.Height >= spot.Height + CLIFF) return false;
			}
			return true;
		}

		/*
		 * The stretches of ground a unit on foot can cross have names: Names holds one for every cell, 0 on closed ground, and
		 * Joined leads from the name of a stretch that a mend joined to another one on to that one's.
		 */
		std::vector<int> Names;
		std::vector<int> Joined;
		std::vector<int> Sizes;					// Cells of the stretch.
		std::vector<unsigned char> Reached;		// Can a start get there, over the elevated bridges too?

		int Name_Of(int index) const
		{
			int name = Names[index];
			while (Joined[name] != name) name = Joined[name];
			return name;
		}

		int New_Name()
		{
			Joined.push_back(static_cast<int>(Joined.size()));
			Sizes.push_back(0);
			return Joined.back();
		}

		template<typename F> static void Each_Neighbor(Grid const & grid, int index, F && f)
		{
			int const x = index % grid.W, y = index / grid.W;
			for (auto const & at : AROUND) if (grid.In(x + at[0], y + at[1])) f(grid.Index(x + at[0], y + at[1]));
		}

		static bool Is_Step(Grid const & grid, int from, int to) { return std::abs(grid.Spots[to].Height - grid.Spots[from].Height) <= 1; }

		void Label_All()
		{
			Names.assign(Map.Spots.size(), 0);
			Joined.assign(1, 0);
			Sizes.assign(1, 0);
			for (int y = 0; y < Map.H; y++) for (int x = 0; x < Map.W; x++) Names[Map.Index(x, y)] = Is_Open(Map, x, y) ? -1 : 0;
			std::vector<int> todo;
			for (int start = 0; start < static_cast<int>(Names.size()); start++) {
				if (Names[start] != -1) continue;
				int const name = New_Name();
				Names[start] = name;
				todo.assign(1, start);
				while (!todo.empty()) {
					int const index = todo.back();
					todo.pop_back();
					Sizes[name]++;
					Each_Neighbor(Map, index, [&](int next) {
						if (Names[next] != -1 || !Is_Step(Map, index, next)) return;
						Names[next] = name;
						todo.push_back(next);
					});
				}
			}
		}

		void Find_Reached()
		{
			Reached.assign(Joined.size(), 0);
			for (Point at : Starts) if (Map.In(at.X, at.Y)) Reached[Name_Of(Map.Index(at.X, at.Y))] = 1;
			for (bool more = true; more;) {
				more = false;
				for (auto const & deck : Decks) {
					if (!Map.In(deck.first.X, deck.first.Y) || !Map.In(deck.second.X, deck.second.Y)) continue;
					int const from = Name_Of(Map.Index(deck.first.X, deck.first.Y)), to = Name_Of(Map.Index(deck.second.X, deck.second.Y));
					if (from == 0 || to == 0 || Reached[from] == Reached[to]) continue;
					Reached[from] = Reached[to] = 1;
					more = true;
				}
			}
			Reached[0] = 0;
		}

		/*
		 * What a change does to the stretches. Only its own cells and those beside them can part or join any, so a walk starts
		 * from each of them, all go on together, and it ends as soon as no two walks on one stretch have ground left before
		 * them that have not met. What a change cuts off is small as a rule, and so is the walk.
		 */
		struct Walk
		{
			int Stretch;				// Which of Stretches; -1 for ground that was closed.
			bool Changed;				// A changed cell and not one beside it.
			int With;					// A walk it has met, or itself.
			std::vector<int> Seen;
			std::size_t Next = 0;
		};
		struct Part { int With; int Cells = 0; int First = INT_MAX; bool Open = false; };
		struct Stretch
		{
			int Name;
			int Closed = 0;
			int Kept = -1;				// The walk that stands for its largest part; -1 when nothing is left of it.
			std::vector<Part> Parts;
		};

		std::vector<Walk> Walks;
		std::vector<Stretch> Stretches;
		std::vector<int> ClosedCells;
		Layer<int> Owner;					// The number of the walk that has seen a cell, from 1; -1 where the ground is closed now.
		Layer<unsigned char> Near, Cut;

		int Meeting(int walk) const
		{
			while (Walks[walk].With != walk) walk = Walks[walk].With;
			return walk;
		}

		void Meet(int a, int b)
		{
			a = Meeting(a);
			b = Meeting(b);
			Walks[std::max(a, b)].With = std::min(a, b);
		}

		void Go_On(int number, int steps)
		{
			for (; steps > 0 && Walks[number].Next < Walks[number].Seen.size(); steps--) {
				int const index = Walks[number].Seen[Walks[number].Next++];
				Each_Neighbor(Work, index, [&](int next) {
					if (!Names[next] || Owner[next] == -1 || Owner[next] == number + 1 || !Is_Step(Work, index, next)) return;
					if (Owner[next] == 0) {
						Owner.Set(next, number + 1);
						Walks[number].Seen.push_back(next);
					} else if (!Walks[Owner[next] - 1].Changed) {
						Meet(number, Owner[next] - 1);
					}
				});
			}
		}

		void Trace_Routes()
		{
			Walks.clear();
			Stretches.clear();
			ClosedCells.clear();
			Owner.Clear();
			Near.Clear();
			Cut.Clear();

			auto stretch_of = [&](int index) {
				int const name = Name_Of(index);
				if (name == 0) return -1;
				for (std::size_t n = 0; n < Stretches.size(); n++) if (Stretches[n].Name == name) return static_cast<int>(n);
				Stretches.push_back(Stretch{name});
				return static_cast<int>(Stretches.size()) - 1;
			};
			auto start = [&](int index, bool changed) {
				Walks.push_back(Walk{stretch_of(index), changed, static_cast<int>(Walks.size()), {index}, changed ? std::size_t(1) : std::size_t(0)});
				Owner.Set(index, static_cast<int>(Walks.size()));
			};

			// Whether a cell is open hangs on the ground up to two cells away.
			for (int index : Edited.Used) {
				int const x = index % Work.W, y = index / Work.W;
				for (int ny = std::max(0, y - 2); ny <= std::min(Work.H - 1, y + 2); ny++) {
					for (int nx = std::max(0, x - 2); nx <= std::min(Work.W - 1, x + 2); nx++) {
						int const near_cell = Work.Index(nx, ny);
						if (Near[near_cell]) continue;
						Near.Set(near_cell, 1);
						bool const was = Names[near_cell] != 0, is = Is_Open(Work, nx, ny);
						if (is && (!was || Map.Spots[near_cell].Height != Work.Spots[near_cell].Height)) start(near_cell, true);
						if (was && !is) {
							Owner.Set(near_cell, -1);
							ClosedCells.push_back(near_cell);
							Stretches[stretch_of(near_cell)].Closed++;
						}
					}
				}
			}
			std::size_t const changed = Owner.Used.size();
			for (std::size_t n = 0; n < changed; n++) {
				Each_Neighbor(Work, Owner.Used[n], [&](int next) { if (Names[next] && Owner[next] == 0) start(next, false); });
			}
			for (std::size_t n = 0; n < changed; n++) {
				int const index = Owner.Used[n];
				if (Owner[index] == -1) continue;
				Each_Neighbor(Work, index, [&](int next) { if (Owner[next] > 0 && Is_Step(Work, index, next)) Meet(Owner[index] - 1, Owner[next] - 1); });
			}

			constexpr int STRIDE = 16;
			auto is_under_way = [&](Walk const & walk) { return walk.Next < walk.Seen.size(); };
			for (bool more = true; more;) {
				more = false;
				std::vector<int> open(Stretches.size(), -1);
				std::vector<unsigned char> parted(Stretches.size(), 0);
				for (std::size_t n = 0; n < Walks.size(); n++) {
					if (!is_under_way(Walks[n])) continue;
					int const with = Meeting(static_cast<int>(n));
					int & first = open[Walks[n].Stretch];
					if (first == -1) first = with;
					else if (first != with) parted[Walks[n].Stretch] = 1;
				}
				for (std::size_t n = 0; n < Walks.size(); n++) {
					if (!is_under_way(Walks[n]) || !parted[Walks[n].Stretch]) continue;
					Go_On(static_cast<int>(n), STRIDE);
					more = true;
				}
			}

			// The parts of each stretch. The one part whose end was not seen is as large as what the others leave.
			auto part_up = [&]() {
				for (Stretch & stretch : Stretches) stretch.Parts.clear();
				for (std::size_t n = 0; n < Walks.size(); n++) {
					if (Walks[n].Stretch < 0) continue;
					std::vector<Part> & parts = Stretches[Walks[n].Stretch].Parts;
					int const with = Meeting(static_cast<int>(n));
					auto part = std::find_if(parts.begin(), parts.end(), [&](Part const & p) { return p.With == with; });
					if (part == parts.end()) part = parts.insert(parts.end(), Part{with});
					part->Cells += static_cast<int>(Walks[n].Seen.size());
					for (int index : Walks[n].Seen) part->First = std::min(part->First, index);
					if (is_under_way(Walks[n])) part->Open = true;
				}
				bool again = false;
				for (std::size_t s = 0; s < Stretches.size(); s++) {
					Stretch & stretch = Stretches[s];
					int others = 0, most = 0;
					for (Part const & part : stretch.Parts) if (!part.Open) { others += part.Cells; most = std::max(most, part.Cells); }
					for (Part & part : stretch.Parts) {
						if (!part.Open) continue;
						part.Cells = Sizes[stretch.Name] - stretch.Closed - others;
						if (part.Cells > most) continue;
						// Not the largest: its cells are wanted one by one.
						for (std::size_t n = 0; n < Walks.size(); n++) if (Walks[n].Stretch == static_cast<int>(s)) Go_On(static_cast<int>(n), INT_MAX);
						again = true;
					}
				}
				return again;
			};
			while (part_up()) {}

			for (Stretch & stretch : Stretches) {
				Part const * kept = nullptr;
				for (Part const & part : stretch.Parts) {
					if (!kept || part.Cells > kept->Cells || (part.Cells == kept->Cells && part.First < kept->First)) kept = &part;
				}
				if (kept) stretch.Kept = kept->With;
			}
			for (std::size_t n = 0; n < Walks.size(); n++) {
				if (Walks[n].Stretch < 0 || Stretches[Walks[n].Stretch].Kept == Meeting(static_cast<int>(n))) continue;
				for (int index : Walks[n].Seen) Cut.Set(index, 1);
			}
		}

		// Gives the names the change under trial leads to; Trace_Routes has looked at it.
		void Settle_Routes()
		{
			std::vector<int> name(Walks.size(), 0), cells(Walks.size(), 0);
			for (Stretch const & stretch : Stretches) {
				for (Part const & part : stretch.Parts) cells[part.With] += part.Cells;
				if (stretch.Kept < 0) continue;
				int & here = name[stretch.Kept];
				if (here == 0) here = stretch.Name;
				else Joined[stretch.Name] = here;
			}
			for (std::size_t n = 0; n < Walks.size(); n++) {
				int const with = Meeting(static_cast<int>(n));
				if (Walks[n].Stretch < 0) cells[with] += static_cast<int>(Walks[n].Seen.size());
				if (name[with] == 0) name[with] = New_Name();
			}
			for (std::size_t n = 0; n < Walks.size(); n++) {
				int const with = Meeting(static_cast<int>(n));
				Sizes[name[with]] = cells[with];
				if (Walks[n].Changed || Stretches[Walks[n].Stretch].Kept != with) for (int index : Walks[n].Seen) Names[index] = name[with];
			}
			for (int index : ClosedCells) Names[index] = 0;
		}

		/*
		 * Does every way still lead where it led? The decks of elevated bridges do not join anything here: a bridge whose head
		 * lost its bank would still hang together with the other one.
		 */
		bool Keeps_Routes()
		{
			constexpr int CORNER_CELLS = 16;		// A nook of this size may be cut off,
			constexpr int LEDGE_CELLS = 160;		// and one of this size from ground no start could reach.
			constexpr int WAY_CELLS = 2;			// But neither this close to a slope.
			Trace_Routes();
			for (Stretch const & stretch : Stretches) {
				int most = 0;
				for (Part const & part : stretch.Parts) most = std::max(most, part.Cells);
				if (!stretch.Parts.empty() && Sizes[stretch.Name] - stretch.Closed - most > (Reached[stretch.Name] ? CORNER_CELLS : LEDGE_CELLS)) return false;
			}
			for (int index : Cut.Used) {
				int const x = index % Work.W, y = index / Work.W;
				for (int ny = y - WAY_CELLS; ny <= y + WAY_CELLS; ny++) {
					for (int nx = x - WAY_CELLS; nx <= x + WAY_CELLS; nx++) {
						if (Work.Look(nx, ny).What == Ground::SLOPE && Name_Of(Work.Index(nx, ny)) == Name_Of(index)) return false;
					}
				}
			}

			// The end of a bridge and the ground beside a building keep their ways.
			auto is_gone = [&](int index) {		// Nothing is left of the stretch it was part of.
				for (Stretch const & stretch : Stretches) if (stretch.Name == Name_Of(index)) return stretch.Kept < 0;
				return false;
			};
			auto is_kept = [&](int index) { return Names[index] && Owner[index] != -1 && !Cut[index]; };
			bool good = true;
			for (int index : Cut.Used) {
				if (Map.Spots[index].Holds) return false;
				Each_Neighbor(Map, index, [&](int next) { if (Map.Spots[next].Holds) good = false; });
			}
			for (int index : ClosedCells) {
				if (is_gone(index)) continue;
				if (Map.Spots[index].Holds) return false;
				Each_Neighbor(Map, index, [&](int next) {
					if (!Map.Spots[next].Holds) return;
					// Rock came to stand here; some other cell beside it has to keep the way.
					bool open = false;
					Each_Neighbor(Map, next, [&](int other) { if (is_kept(other) && Name_Of(other) == Name_Of(index)) open = true; });
					if (!open) good = false;
				});
			}
			for (Point at : Starts) {
				if (!Map.In(at.X, at.Y)) continue;
				int const index = Map.Index(at.X, at.Y);
				if (Names[index] && !is_kept(index) && !(Owner[index] == -1 && is_gone(index))) return false;
			}
			return good;
		}
	};
}
