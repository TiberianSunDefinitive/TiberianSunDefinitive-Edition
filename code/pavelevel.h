/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rampcorners.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

/*
 * The levelling rule of pavement (paveplan.h; docs pavement.md): which cells of a rectangle are
 * levelled to a target height, which are paved where they lie and which are refused, and the corner
 * heights the ground takes. Integer only, rows walked top to bottom and left to right, no engine
 * includes, so every machine gets the same answer and tests can run it without the game.
 *
 * Point (px, py) is the top corner of cell (px, py); the corners of cell (x, y) are, in order,
 * (x, y), (x + 1, y), (x + 1, y + 1) and (x, y + 1). Levels are height levels (a cell's Height
 * plus its ramp's first corner).
 */
namespace PaveLevel
{
	enum Point : unsigned char {
		FREE,			// May move toward the target.
		FIXED,			// One of its four cells is off the map or may not be reshaped.
		VOIDPT			// Its cell is off the map; every test skips it.
	};

	enum Verdict : unsigned char {
		SKIP,			// Already pavement or road.
		REFUSED_GROUND,
		REFUSED_REACH,
		REFUSED_SLOPE,
		FLAT,			// Paved as it lies.
		LEVEL			// Brought to the target, then paved.
	};

	int const MARGIN_LOW = 12;		// Grid points before the rectangle on each axis.
	int const MARGIN_HIGH = 13;		// Grid points after it.
	int const MAX_ROUNDS = 64;
	int const CLIFF_RISE = 4;		// A neighbour this many levels above a lowered cell makes it rock (CliffBackImpassability).
	int const HALF_CLIFF_RISE = 2;	// The same for a rock cell of the half cliff sets, which closes a flat cell (halfcliff.h).
	int const HALF_CLIFF_SKIP = 2;	// The neighbour at (+2,+2), which the half cliff rule does not ask.

	struct Grid {
		int X0 = 0;
		int Y0 = 0;
		int Width = 0;
		int Height = 0;
		std::vector<int> Level;					// Per point.
		std::vector<unsigned char> State;		// Per point, a Point.
		std::vector<int> CellHeight;			// Per point: the present Height of the cell whose top corner it is.
		std::vector<unsigned char> HalfCliff;	// Per point: that cell is a rock cell of the half cliff set or its ramp set.

		void Reset(int x0, int y0, int x1, int y1)
		{
			X0 = x0 - MARGIN_LOW;
			Y0 = y0 - MARGIN_LOW;
			Width = (x1 + MARGIN_HIGH) - X0 + 1;
			Height = (y1 + MARGIN_HIGH) - Y0 + 1;
			Level.assign((size_t)Width * Height, 0);
			State.assign((size_t)Width * Height, VOIDPT);
			CellHeight.assign((size_t)Width * Height, 0);
			HalfCliff.assign((size_t)Width * Height, 0);
		}

		bool Inside(int px, int py) const { return(px >= X0 && py >= Y0 && px < X0 + Width && py < Y0 + Height); }
		int Index(int px, int py) const { return((py - Y0) * Width + (px - X0)); }
	};

	// What the map says about one cell of the rectangle.
	struct CellIn {
		bool OnMap = false;
		bool Paved = false;			// Road, or already the type's tile.
		bool GroundOk = false;		// Passes the stock pavement test with its ramp ignored.
		bool InReach = false;
		bool OwnFlat = false;		// Ramp 0.
	};

	struct Plan {
		std::vector<unsigned char> Verdicts;	// Per rectangle cell, row by row.
		std::vector<int> NewLevel;				// Per grid point.
		std::vector<unsigned char> Changed;		// Per grid point.
		std::vector<unsigned char> Write;		// Per grid point: the cell whose top corner it is gets written.
		int Paved = 0;
		int Levelled = 0;
		int Outside = 0;						// Written cells outside the rectangle.
		int Rounds = 0;
	};

	inline int Chebyshev(int ax, int ay, int bx, int by)
	{
		return(std::max(std::abs(ax - bx), std::abs(ay - by)));
	}

	// The ramp four corner levels give: 0 to 12, 17 or 18; -1 when they span more than one level.
	inline int Ramp_For(int c0, int c1, int c2, int c3)
	{
		int const low = std::min(std::min(c0, c1), std::min(c2, c3));
		int const d[4] = { c0 - low, c1 - low, c2 - low, c3 - low };
		for (int i = 0; i < 4; i++) {
			if (d[i] > 1) {
				return(-1);
			}
		}
		for (int ramp = 0; ramp <= 18; ramp++) {
			if (ramp >= 13 && ramp <= 16) {
				continue;
			}
			unsigned char const * row = RampCorners::Levels[ramp];
			if (row[0] == d[0] && row[1] == d[1] && row[2] == d[2] && row[3] == d[3]) {
				return(ramp);
			}
		}
		return(-1);
	}

	// Whole pads the cells need: one for every pad_cells or part.
	inline int Pads(int cells, int pad_cells)
	{
		if (cells <= 0) {
			return(0);
		}
		pad_cells = std::max(1, pad_cells);
		return((cells + pad_cells - 1) / pad_cells);
	}

	// The price of a plan; a click's pad is already paid in the factory.
	inline int Price(int paved, int pad_cells, int pad_cost, int levelled, int level_cost, bool pad_paid)
	{
		if (paved <= 0) {
			return(0);
		}
		int const pads = pad_paid ? 0 : Pads(paved, pad_cells) * pad_cost;
		return(pads + levelled * level_cost);
	}

	// Cuts the drag's end so the rectangle is at most span cells a side, counted from the start.
	inline void Clamp_Span(int & to_x, int & to_y, int from_x, int from_y, int span)
	{
		int const most = std::max(1, span) - 1;
		to_x = std::clamp(to_x, from_x - most, from_x + most);
		to_y = std::clamp(to_y, from_y - most, from_y + most);
	}

	// The rectangle of a drag from (ax, ay) to (bx, by), cut to span, as its top left and bottom right cells.
	inline void Rectangle(int ax, int ay, int bx, int by, int span, int & x0, int & y0, int & x1, int & y1)
	{
		Clamp_Span(bx, by, ax, ay, span);
		x0 = std::min(ax, bx);
		y0 = std::min(ay, by);
		x1 = std::max(ax, bx);
		y1 = std::max(ay, by);
	}

	namespace Detail
	{
		int const FAR_AWAY = 1 << 20;

		/*
		 * Steps from every point to the nearest marked point, moving one point at a time to any of
		 * the eight around it and only through points that may move: ground held by a cliff, a
		 * structure or the map edge shields the free ground behind it.
		 */
		inline void Distance(Grid const & grid, std::vector<unsigned char> const & state, std::vector<unsigned char> const & marked, std::vector<int> & out)
		{
			int const w = grid.Width;
			int const h = grid.Height;
			out.assign((size_t)w * h, FAR_AWAY);
			std::vector<int> queue;
			queue.reserve((size_t)w * h);
			for (int i = 0; i < w * h; i++) {
				if (marked[i]) {
					out[i] = 0;
					queue.push_back(i);
				}
			}
			for (size_t head = 0; head < queue.size(); head++) {
				int const i = queue[head];
				int const x = i % w;
				int const y = i / w;
				for (int dy = -1; dy <= 1; dy++) {
					for (int dx = -1; dx <= 1; dx++) {
						int const nx = x + dx;
						int const ny = y + dy;
						if ((dx == 0 && dy == 0) || nx < 0 || ny < 0 || nx >= w || ny >= h) {
							continue;
						}
						int const j = ny * w + nx;
						if (state[j] == FREE && out[j] == FAR_AWAY) {
							out[j] = out[i] + 1;
							queue.push_back(j);
						}
					}
				}
			}
		}

		inline void Corners(Grid const & grid, int x, int y, int (&index)[4])
		{
			index[0] = grid.Index(x, y);
			index[1] = grid.Index(x + 1, y);
			index[2] = grid.Index(x + 1, y + 1);
			index[3] = grid.Index(x, y + 1);
		}
	}

	/*
	 * Steps 1 to 5 of the levelling rule (pavement.md): the first verdict of each cell, then rounds
	 * of solving the corner levels toward target and refusing the Level cells that force a bad
	 * point, then the final verdicts. A point's distance to the Level corners is counted through
	 * free points only, so ground behind a fixed line is not reshaped. cells holds one entry per rectangle cell, row by row. With
	 * reach_refuses (a drag) a cell out of reach is refused; without it (a click) such a cell is
	 * never levelled but may still be paved as it lies.
	 */
	inline Plan Solve(Grid const & grid, int x0, int y0, int x1, int y1, std::vector<CellIn> const & cells, int target, int reach, int span, bool cliff_back, bool reach_refuses)
	{
		using namespace Detail;

		Plan plan;
		int const rw = x1 - x0 + 1;
		int const rh = y1 - y0 + 1;
		int const points = grid.Width * grid.Height;
		plan.Verdicts.assign((size_t)rw * rh, SKIP);
		plan.NewLevel = grid.Level;
		plan.Changed.assign((size_t)points, 0);
		plan.Write.assign((size_t)points, 0);

		// Pavement and road keep their ground.
		std::vector<unsigned char> state = grid.State;
		for (int y = y0; y <= y1; y++) {
			for (int x = x0; x <= x1; x++) {
				CellIn const & in = cells[(size_t)(y - y0) * rw + (x - x0)];
				if (in.OnMap && in.Paved) {
					int corner[4];
					Corners(grid, x, y, corner);
					for (int k = 0; k < 4; k++) {
						if (state[corner[k]] != VOIDPT) {
							state[corner[k]] = FIXED;
						}
					}
				}
			}
		}

		// Step 1.
		for (int y = y0; y <= y1; y++) {
			for (int x = x0; x <= x1; x++) {
				size_t const at = (size_t)(y - y0) * rw + (x - x0);
				CellIn const & in = cells[at];
				unsigned char & verdict = plan.Verdicts[at];
				if (!in.OnMap) {
					verdict = REFUSED_GROUND;
					continue;
				}
				if (in.Paved) {
					verdict = SKIP;
					continue;
				}
				if (!in.GroundOk) {
					verdict = REFUSED_GROUND;
					continue;
				}
				if (!in.InReach && reach_refuses) {
					verdict = REFUSED_REACH;
					continue;
				}
				if (in.InReach) {
					int corner[4];
					Corners(grid, x, y, corner);
					bool levels = true;
					for (int k = 0; k < 4 && levels; k++) {
						levels = state[corner[k]] == FREE && std::abs(grid.Level[corner[k]] - target) <= reach;
					}
					bool const flat_at_target = in.OwnFlat && grid.CellHeight[corner[0]] == target;
					if (levels && !flat_at_target) {
						verdict = LEVEL;
						continue;
					}
				}
				verdict = in.OwnFlat ? FLAT : REFUSED_SLOPE;
			}
		}

		auto demote = [&](size_t at) {
			plan.Verdicts[at] = cells[at].OwnFlat ? FLAT : REFUSED_SLOPE;
		};

		std::vector<unsigned char> marked;
		std::vector<int> distance;
		std::vector<unsigned char> bad;
		std::vector<int> bad_points;
		std::vector<size_t> stuck;		// Level cells that fail a check with no corner to blame.
		static int const step_x[8] = { -1, 0, 1, -1, 1, -1, 0, 1 };
		static int const step_y[8] = { -1, -1, -1, 0, 0, 1, 1, 1 };
		static int const neighbour_x[6] = { 0, -1, 2, 1, -1, 1 };
		static int const neighbour_y[6] = { -1, 0, 2, 1, 1, -1 };

		for (int round = 0; ; round++) {
			plan.Rounds = round + 1;

			// Step 2.
			marked.assign((size_t)points, 0);
			bool any = false;
			for (int y = y0; y <= y1; y++) {
				for (int x = x0; x <= x1; x++) {
					if (plan.Verdicts[(size_t)(y - y0) * rw + (x - x0)] == LEVEL) {
						int corner[4];
						Corners(grid, x, y, corner);
						for (int k = 0; k < 4; k++) {
							marked[corner[k]] = 1;
						}
						any = true;
					}
				}
			}
			plan.NewLevel = grid.Level;
			std::fill(plan.Changed.begin(), plan.Changed.end(), (unsigned char)0);
			if (!any) {
				break;
			}
			Distance(grid, state, marked, distance);
			for (int i = 0; i < points; i++) {
				if (state[i] != FREE || distance[i] >= FAR_AWAY) {
					continue;
				}
				int const d = distance[i];
				plan.NewLevel[i] = std::clamp(grid.Level[i], target - d, target + d);
				plan.Changed[i] = plan.NewLevel[i] != grid.Level[i] ? 1 : 0;
			}

			// Step 3.
			bad.assign((size_t)points, 0);
			bad_points.clear();
			auto flag = [&](int index) {
				if (!bad[index]) {
					bad[index] = 1;
					bad_points.push_back(index);
				}
			};
			for (int py = 0; py < grid.Height; py++) {
				for (int px = 0; px < grid.Width; px++) {
					int const i = py * grid.Width + px;
					if (!plan.Changed[i]) {
						continue;
					}
					if (distance[i] > span) {
						flag(i);
						continue;
					}
					for (int k = 0; k < 8; k++) {
						int const nx = px + step_x[k];
						int const ny = py + step_y[k];
						if (nx < 0 || ny < 0 || nx >= grid.Width || ny >= grid.Height) {
							continue;
						}
						int const j = ny * grid.Width + nx;
						if (state[j] == VOIDPT) {
							continue;
						}
						if (std::abs(plan.NewLevel[i] - plan.NewLevel[j]) > 1) {
							flag(i);
							break;
						}
					}
				}
			}

			auto touched = [&](int cx, int cy) -> bool {
				if (cx < grid.X0 || cy < grid.Y0 || cx + 1 >= grid.X0 + grid.Width || cy + 1 >= grid.Y0 + grid.Height) {
					return(false);
				}
				int corner[4];
				Corners(grid, cx, cy, corner);
				return(plan.Changed[corner[0]] || plan.Changed[corner[1]] || plan.Changed[corner[2]] || plan.Changed[corner[3]]);
			};
			auto new_height = [&](int cx, int cy) -> int {
				int corner[4];
				Corners(grid, cx, cy, corner);
				return(std::min(std::min(plan.NewLevel[corner[0]], plan.NewLevel[corner[1]]), std::min(plan.NewLevel[corner[2]], plan.NewLevel[corner[3]])));
			};

			auto level_cell = [&](int cx, int cy) -> bool {
				return(cx >= x0 && cx <= x1 && cy >= y0 && cy <= y1 && plan.Verdicts[(size_t)(cy - y0) * rw + (cx - x0)] == LEVEL);
			};

			stuck.clear();
			for (int cy = grid.Y0; cy + 1 < grid.Y0 + grid.Height; cy++) {
				for (int cx = grid.X0; cx + 1 < grid.X0 + grid.Width; cx++) {
					bool const levels = level_cell(cx, cy);
					if (!touched(cx, cy) && !levels) {
						continue;
					}
					int corner[4];
					Corners(grid, cx, cy, corner);
					int low = plan.NewLevel[corner[0]];
					int high = low;
					for (int k = 1; k < 4; k++) {
						low = std::min(low, plan.NewLevel[corner[k]]);
						high = std::max(high, plan.NewLevel[corner[k]]);
					}
					bool fails = high - low > 1;
					if (!fails && cliff_back) {
						// A written cell becomes clear ground, which the cliff rule turns to rock at any height it already stood at.
						for (int k = 0; k < 6 && !fails; k++) {
							int const nx = cx + neighbour_x[k];
							int const ny = cy + neighbour_y[k];
							if (!grid.Inside(nx, ny) || grid.State[grid.Index(nx, ny)] == VOIDPT) {
								continue;
							}
							int const there = (touched(nx, ny) || level_cell(nx, ny)) ? new_height(nx, ny) : grid.CellHeight[grid.Index(nx, ny)];
							fails = there >= low + CLIFF_RISE;
							// A half cliff closes a flat cell two levels below one of its rock cells.
							if (!fails && high == low && k != HALF_CLIFF_SKIP && grid.HalfCliff[grid.Index(nx, ny)] != 0) {
								fails = there >= low + HALF_CLIFF_RISE;
							}
						}
						// A raised cell must not become the cliff over a cell the plan leaves as it is.
						int const old = grid.CellHeight[corner[0]];
						for (int k = 0; k < 6 && !fails && low > old; k++) {
							int const nx = cx - neighbour_x[k];
							int const ny = cy - neighbour_y[k];
							if (!grid.Inside(nx, ny) || grid.State[grid.Index(nx, ny)] == VOIDPT || touched(nx, ny) || level_cell(nx, ny)) {
								continue;
							}
							int const there = grid.CellHeight[grid.Index(nx, ny)];
							fails = low >= there + CLIFF_RISE && old < there + CLIFF_RISE;
						}
					}
					if (fails) {
						bool flagged = false;
						for (int k = 0; k < 4; k++) {
							if (plan.Changed[corner[k]]) {
								flag(corner[k]);
								flagged = true;
							}
						}
						if (!flagged && levels) {
							stuck.push_back((size_t)(cy - y0) * rw + (cx - x0));
						}
					}
				}
			}

			if (bad_points.empty() && stuck.empty()) {
				break;
			}

			// Step 4.
			bool removed = false;
			bool const last = round + 1 >= MAX_ROUNDS;
			for (size_t at : stuck) {
				demote(at);
				removed = true;
			}
			for (int y = y0; y <= y1; y++) {
				for (int x = x0; x <= x1; x++) {
					size_t const at = (size_t)(y - y0) * rw + (x - x0);
					if (plan.Verdicts[at] != LEVEL) {
						continue;
					}
					bool strip = last;
					int corner[4];
					Corners(grid, x, y, corner);
					for (size_t b = 0; b < bad_points.size() && !strip; b++) {
						int const q = bad_points[b];
						int const qx = grid.X0 + q % grid.Width;
						int const qy = grid.Y0 + q / grid.Width;
						int const radius = std::abs(grid.Level[q] - target);
						static int const corner_x[4] = { 0, 1, 1, 0 };
						static int const corner_y[4] = { 0, 0, 1, 1 };
						for (int k = 0; k < 4 && !strip; k++) {
							strip = Chebyshev(x + corner_x[k], y + corner_y[k], qx, qy) < radius;
						}
					}
					if (strip) {
						demote(at);
						removed = true;
					}
				}
			}

			// Every bad point lies nearer some Level corner than its own distance from the target, so this does not happen.
			if (!removed) {
				for (size_t at = 0; at < plan.Verdicts.size(); at++) {
					if (plan.Verdicts[at] == LEVEL) {
						demote(at);
					}
				}
			}
		}

		// Step 5.
		for (int y = y0; y <= y1; y++) {
			for (int x = x0; x <= x1; x++) {
				size_t const at = (size_t)(y - y0) * rw + (x - x0);
				int corner[4];
				Corners(grid, x, y, corner);
				bool const moved = plan.Changed[corner[0]] || plan.Changed[corner[1]] || plan.Changed[corner[2]] || plan.Changed[corner[3]];
				if (plan.Verdicts[at] == FLAT && moved) {
					int const c0 = plan.NewLevel[corner[0]];
					if (plan.NewLevel[corner[1]] != c0 || plan.NewLevel[corner[2]] != c0 || plan.NewLevel[corner[3]] != c0) {
						plan.Verdicts[at] = REFUSED_SLOPE;
					}
				}
				if (plan.Verdicts[at] == LEVEL || plan.Verdicts[at] == FLAT) {
					plan.Paved++;
				}
				if (plan.Verdicts[at] == LEVEL) {
					plan.Levelled++;
					plan.Write[corner[0]] = 1;
				}
			}
		}

		for (int cy = grid.Y0; cy + 1 < grid.Y0 + grid.Height; cy++) {
			for (int cx = grid.X0; cx + 1 < grid.X0 + grid.Width; cx++) {
				int corner[4];
				Corners(grid, cx, cy, corner);
				if (plan.Changed[corner[0]] || plan.Changed[corner[1]] || plan.Changed[corner[2]] || plan.Changed[corner[3]]) {
					if (!plan.Write[corner[0]] && (cx < x0 || cx > x1 || cy < y0 || cy > y1)) {
						plan.Outside++;
					}
					plan.Write[corner[0]] = 1;
				}
			}
		}
		return(plan);
	}
}
