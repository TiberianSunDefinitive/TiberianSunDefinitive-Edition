/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Plans one half-height plateau for the random map generator: its outline, the cliff piece on every cell of its
// edge and its ramps. Integer arithmetic on a small grid of its own, so every machine plans the same plateau and
// the plan is checked as a whole before a cell of the map changes. rmghalfcliff.cpp finds the ground and lays it.
//
// The generator's regions stand whole cliffs apart, and no piece joins a half cliff to a full one, so a half
// plateau always stands free on level ground. Directions are the map's own: north is -Y, east +X.

#pragma once

#include "halfcliff.h"

#include <algorithm>
#include <vector>

namespace RMGHalfCliff
{
	constexpr int RING = 2;				// Rock and ramp cells reach this far beyond the top.
	constexpr int MARGIN = 4;			// Level open ground kept beyond them on every side.
	constexpr int PAD = RING + MARGIN;
	constexpr int TOP_MIN = 7;			// The top, before its corners are cut.
	constexpr int TOP_MAX = 20;
	constexpr int NARROWEST = 5;		// Least width of the top anywhere the corner cuts leave it.
	constexpr int LANES_MIN = 2;
	constexpr int LANES_MAX = 3;
	constexpr int START_CLEAR = 18;		// Cells kept between a start and the ground a plateau takes.
	constexpr int CELLS_EACH = 1800;	// Map cells for one plateau at the highest cliff setting.
	constexpr int COUNT_MAX = 16;
	constexpr int BASE_HEIGHT_MAX = 10;	// The ground a plateau may stand on.

	enum class Kind : unsigned char { GROUND, TOP, HIGH, LOW, LANE_HIGH, LANE_LOW };
	enum class Set : unsigned char { NONE, CLIFF, RAMP, SLOPE };
	enum class Side : unsigned char { NORTH, EAST, SOUTH, WEST };

	struct PlanCell
	{
		Kind What = Kind::GROUND;
		Set From = Set::NONE;
		unsigned char Tile = 0;			// Counted from the first tile of its set.
		unsigned char Sub = 0;

		constexpr bool Is_Rock(void) const { return What == Kind::HIGH || What == Kind::LOW; }
		constexpr int Level(void) const
		{
			return (What == Kind::TOP || What == Kind::HIGH) ? HalfCliff::LEVELS : What == Kind::LANE_HIGH ? 1 : 0;
		}
	};

	// Line: the row (north, south) or column (east, west) of the top's last cells. First, Length: the cells along it,
	// the rock at both ends of the ramp included.
	struct Ramp
	{
		Side Where = Side::NORTH;
		int Line = 0;
		int First = 0;
		int Length = 0;
	};

	struct Shape
	{
		int W = 0;						// PAD included on every side.
		int H = 0;
		std::vector<unsigned char> Top;
		std::vector<Ramp> Ramps;

		bool In(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H; }
		bool Is_Top(int x, int y) const { return In(x, y) && Top[y * W + x] != 0; }
	};

	struct Plan
	{
		int W = 0;
		int H = 0;
		std::vector<PlanCell> Cells;

		bool In(int x, int y) const { return x >= 0 && y >= 0 && x < W && y < H; }
		PlanCell & At(int x, int y) { return Cells[y * W + x]; }
		PlanCell const & At(int x, int y) const { return Cells[y * W + x]; }
		Kind What(int x, int y) const { return In(x, y) ? At(x, y).What : Kind::GROUND; }
	};

	constexpr int Target_Count(int cliffs, int cells)
	{
		if (cliffs <= 0 || cells <= 0) return 0;
		return std::min(COUNT_MAX, (cells / CELLS_EACH * std::min(cliffs, 100) + 99) / 100);
	}

	enum : unsigned { N = 1, NE = 2, E = 4, SE = 8, S = 16, SW = 32, W = 64, NW = 128 };

	inline unsigned High_Mask(Shape const & shape, int x, int y)
	{
		if (shape.Is_Top(x, y)) return 0;
		unsigned mask = 0;
		if (shape.Is_Top(x, y - 1)) mask |= N;
		if (shape.Is_Top(x + 1, y - 1)) mask |= NE;
		if (shape.Is_Top(x + 1, y)) mask |= E;
		if (shape.Is_Top(x + 1, y + 1)) mask |= SE;
		if (shape.Is_Top(x, y + 1)) mask |= S;
		if (shape.Is_Top(x - 1, y + 1)) mask |= SW;
		if (shape.Is_Top(x - 1, y)) mask |= W;
		if (shape.Is_Top(x - 1, y - 1)) mask |= NW;
		return mask;
	}

	/*
	 * Fills the notches no cliff piece can stand in, by the rules the generator squares off its full plateaus with
	 * (MapClass::Expand_High_Ground). False when the top would grow into the pad.
	 */
	inline bool Fill_Notches(Shape & shape)
	{
		auto has = [](unsigned mask, unsigned all) { return (mask & all) == all; };
		auto only = [](unsigned mask, unsigned of, unsigned want) { return (mask & of) == want; };
		bool changed = true;
		while (changed) {
			changed = false;
			for (int y = 0; y < shape.H; y++) {
				for (int x = 0; x < shape.W; x++) {
					unsigned const m = High_Mask(shape, x, y);
					if (m == 0) continue;
					bool const fill = has(m, N | W | SW | NE)
						|| (has(m, W) && has(High_Mask(shape, x + 1, y), E))
						|| (has(m, E) && has(High_Mask(shape, x - 1, y), W))
						|| (has(m, S) && has(High_Mask(shape, x, y - 1), N))
						|| (has(m, N) && has(High_Mask(shape, x, y + 1), S))
						|| (has(m, SW | NE) && (!has(m, S | E) || (m & (N | NW | W)) != 0) && (!has(m, N | W) || (m & (S | SE | E)) != 0))
						|| (has(m, NW | SE) && (!has(m, W | S) || (m & (N | E | NE)) != 0) && (!has(m, N | E) || (m & (W | SW | S)) != 0))
						|| only(m, W | S | SE, W | SE) || only(m, N | W | NE, W | NE) || only(m, SW | S | E, SW | E)
						|| only(m, N | NW | E, NW | E) || only(m, S | E | NE, S | NE) || only(m, NW | W | S, NW | S)
						|| only(m, N | SE | E, N | SE) || only(m, N | W | SW, N | SW)
						|| has(m, N | S) || has(m, W | E);
					if (!fill) continue;
					if (x < PAD || y < PAD || x >= shape.W - PAD || y >= shape.H - PAD) return false;
					shape.Top[y * shape.W + x] = 1;
					changed = true;
				}
			}
		}
		return true;
	}

	// Is there a straight stretch of edge for this ramp, with a cell of plain edge beyond each end?
	inline bool Ramp_Fits(Shape const & shape, Ramp const & ramp)
	{
		bool const row = ramp.Where == Side::NORTH || ramp.Where == Side::SOUTH;
		int const out = (ramp.Where == Side::NORTH || ramp.Where == Side::WEST) ? -1 : 1;
		for (int along = ramp.First - 1; along <= ramp.First + ramp.Length; along++) {
			for (int step = -3; step <= PAD; step++) {
				int const across = ramp.Line + out * step;
				bool const top = row ? shape.Is_Top(along, across) : shape.Is_Top(across, along);
				if (top != (step <= 0)) return false;
			}
		}
		return true;
	}

	/*
	 * Draws an outline at most largest cells wide with its ramps. random(lo, hi) gives a whole number from lo to hi. False when this draw makes
	 * no usable outline; draw again.
	 */
	template <typename Random>
	bool Draw_Shape(Shape & shape, int largest, int want_ramps, Random & random)
	{
		int const w = random(TOP_MIN, largest);
		int const h = random(TOP_MIN, largest);
		shape.W = w + 2 * PAD;
		shape.H = h + 2 * PAD;
		shape.Top.assign(static_cast<std::size_t>(shape.W) * shape.H, 0);
		shape.Ramps.clear();
		for (int y = 0; y < h; y++) {
			for (int x = 0; x < w; x++) {
				shape.Top[(y + PAD) * shape.W + x + PAD] = 1;
			}
		}

		// Cut each corner back: not at all, square, or in steps.
		for (int corner = 0; corner < 4; corner++) {
			int const how = random(0, 3);
			int const wide = random(2, std::max(2, (w - NARROWEST) / 2));
			int const deep = random(2, std::max(2, (h - NARROWEST) / 2));
			if (how == 0) continue;
			for (int y = 0; y < deep; y++) {
				int const reach = how == 1 ? wide : (wide * (deep - y) + deep - 1) / deep;
				for (int x = 0; x < reach; x++) {
					int const px = (corner & 1) != 0 ? w - 1 - x : x;
					int const py = (corner & 2) != 0 ? h - 1 - y : y;
					shape.Top[(py + PAD) * shape.W + px + PAD] = 0;
				}
			}
		}
		if (!Fill_Notches(shape)) return false;

		/*
		 * One ramp a side, the second one opposite the first, so the top never has a single way up that a few
		 * defenders close.
		 */
		int const first = random(0, 3);
		static constexpr int _turns[4] = { 0, 2, 1, 3 };
		for (int turn = 0; turn < 4 && static_cast<int>(shape.Ramps.size()) < want_ramps; turn++) {
			Side const side = static_cast<Side>((first + _turns[turn]) % 4);
			bool const row = side == Side::NORTH || side == Side::SOUTH;
			int const length = random(LANES_MIN, LANES_MAX) + 2;
			std::vector<Ramp> fits;
			for (int line = PAD; line < (row ? shape.H : shape.W) - PAD; line++) {
				for (int at = PAD; at + length <= (row ? shape.W : shape.H) - PAD; at++) {
					Ramp const ramp{side, line, at, length};
					if (Ramp_Fits(shape, ramp)) fits.push_back(ramp);
				}
			}
			int const pick = random(0, 9999);
			if (!fits.empty()) shape.Ramps.push_back(fits[pick % fits.size()]);
		}
		return shape.Ramps.size() >= 2;
	}

	// The copy of an outline under the generator's symmetry: copy 1 turns it half round, 2 swaps X and Y, 3 does both.
	inline Shape Turned(Shape const & shape, int copy)
	{
		Shape out = shape;
		if (copy == 1 || copy == 3) {
			std::reverse(out.Top.begin(), out.Top.end());
			for (Ramp & ramp : out.Ramps) {
				bool const row = ramp.Where == Side::NORTH || ramp.Where == Side::SOUTH;
				ramp.Where = static_cast<Side>((static_cast<int>(ramp.Where) + 2) % 4);
				ramp.Line = (row ? shape.H : shape.W) - 1 - ramp.Line;
				ramp.First = (row ? shape.W : shape.H) - ramp.First - ramp.Length;
			}
		}
		if (copy == 2 || copy == 3) {
			Shape const from = out;
			out.W = from.H;
			out.H = from.W;
			for (int y = 0; y < out.H; y++) {
				for (int x = 0; x < out.W; x++) {
					out.Top[y * out.W + x] = from.Top[x * from.W + y];
				}
			}
			for (Ramp & ramp : out.Ramps) {
				ramp.Where = static_cast<Side>(3 - static_cast<int>(ramp.Where));	// North and west change places, east and south do.
			}
		}
		return out;
	}

	// The flat cell of the plan that the row behind a half cliff takes (HalfCliff::Back_Row_Closed).
	inline bool Is_Closed(Plan const & plan, int x, int y)
	{
		if (!plan.In(x, y) || plan.At(x, y).What != Kind::GROUND) return false;
		HalfCliff::BackNeighbour beside[HalfCliff::BACK_NEIGHBOURS];
		for (int n = 0; n < HalfCliff::BACK_NEIGHBOURS; n++) {
			int const nx = x + HalfCliff::BACK_DX[n];
			int const ny = y + HalfCliff::BACK_DY[n];
			beside[n].Height = plan.In(nx, ny) ? plan.At(nx, ny).Level() : 0;
			beside[n].HalfRock = plan.In(nx, ny) && plan.At(nx, ny).Is_Rock();
		}
		return HalfCliff::Back_Row_Closed(0, false, beside);
	}

	/*
	 * Checks a finished plan: rock or ramp beside every edge cell of the top, the face under every edge that shows
	 * one, the pad untouched, and every lane and all of the top reached from the ground outside.
	 */
	inline bool Is_Sound(Plan const & plan)
	{
		for (int y = 0; y < plan.H; y++) {
			for (int x = 0; x < plan.W; x++) {
				Kind const what = plan.At(x, y).What;
				if (what == Kind::GROUND) continue;
				if (x < MARGIN || y < MARGIN || x >= plan.W - MARGIN || y >= plan.H - MARGIN) return false;
				if (what == Kind::TOP) {
					for (int n = 0; n < 9; n++) {
						Kind const next = plan.What(x + n % 3 - 1, y + n / 3 - 1);
						if (next == Kind::GROUND || next == Kind::LANE_LOW) return false;
					}
				}
				if (what == Kind::HIGH && (plan.What(x + 1, y) == Kind::GROUND || plan.What(x, y + 1) == Kind::GROUND)) return false;
			}
		}

		std::vector<unsigned char> seen(plan.Cells.size(), 0);
		std::vector<int> open(1, 0);
		seen[0] = 1;
		while (!open.empty()) {
			int const at = open.back();
			open.pop_back();
			int const x = at % plan.W;
			int const y = at / plan.W;
			static constexpr int _dx[4] = { 0, 1, 0, -1 };
			static constexpr int _dy[4] = { -1, 0, 1, 0 };
			for (int n = 0; n < 4; n++) {
				int const nx = x + _dx[n];
				int const ny = y + _dy[n];
				if (!plan.In(nx, ny) || seen[ny * plan.W + nx] || plan.At(nx, ny).Is_Rock() || Is_Closed(plan, nx, ny)) continue;
				int const rise = plan.At(nx, ny).Level() - plan.At(x, y).Level();
				if (rise > 1 || rise < -1) continue;
				seen[ny * plan.W + nx] = 1;
				open.push_back(ny * plan.W + nx);
			}
		}
		for (std::size_t n = 0; n < plan.Cells.size(); n++) {
			Kind const what = plan.Cells[n].What;
			if ((what == Kind::TOP || what == Kind::LANE_HIGH || what == Kind::LANE_LOW) && !seen[n]) return false;
		}
		return true;
	}

	// Sets the pieces of an outline. False when they do not close round it.
	template <typename Random>
	bool Make_Plan(Plan & plan, Shape const & shape, Random & random)
	{
		plan.W = shape.W;
		plan.H = shape.H;
		plan.Cells.assign(shape.Top.size(), PlanCell{});
		for (std::size_t n = 0; n < shape.Top.size(); n++) {
			if (shape.Top[n]) plan.Cells[n].What = Kind::TOP;
		}

		auto put = [&plan](int x, int y, Kind what, Set from, int tile, int sub) {
			plan.At(x, y) = PlanCell{what, from, static_cast<unsigned char>(tile), static_cast<unsigned char>(sub)};
		};

		/*
		 * Ramps: the piece at each end holds one lane and the end of the rock line, stock slopes fill the lanes
		 * between. The east and south pieces have a low rock cell as well, the far rims show no face.
		 */
		for (Ramp const & ramp : shape.Ramps) {
			if (!Ramp_Fits(shape, ramp)) return false;
			for (int n = 0; n < ramp.Length; n++) {
				int const along = ramp.First + n;
				bool const rock = n == 0 || n == ramp.Length - 1;
				bool const end = rock || n == 1 || n == ramp.Length - 2;
				int const half = n < 2 ? 0 : 1;				// Which of the two end pieces.
				int const in = n < 2 ? n : n - (ramp.Length - 2);	// Its first or second cell along the edge.
				for (int step = 1; step <= 2; step++) {
					bool const face = ramp.Where == Side::EAST || ramp.Where == Side::SOUTH;
					if (rock && step == 2 && !face) continue;
					Kind const what = rock ? (step == 1 ? Kind::HIGH : Kind::LOW) : (step == 1 ? Kind::LANE_HIGH : Kind::LANE_LOW);
					int const deep = face ? step - 1 : 2 - step;	// Row or column within the piece.
					switch (ramp.Where) {
					case Side::EAST: put(ramp.Line + step, along, what, end ? Set::RAMP : Set::SLOPE, end ? 0 + half : 2, end ? in * 2 + deep : 0); break;
					case Side::SOUTH: put(along, ramp.Line + step, what, end ? Set::RAMP : Set::SLOPE, end ? 2 + half : 3, end ? deep * 2 + in : 0); break;
					case Side::WEST: put(ramp.Line - step, along, what, end ? Set::RAMP : Set::SLOPE, end ? 4 + half : 0, end ? in * 2 + deep : 0); break;
					case Side::NORTH: put(along, ramp.Line - step, what, end ? Set::RAMP : Set::SLOPE, end ? 6 + half : 1, end ? deep * 2 + in : 0); break;
					}
				}
			}
		}

		// The cliff line, by the choice MapClass::Place_Cliff makes for the full set. Piece numbers are from 1, as there.
		auto is_free = [&](int x, int y) { return plan.In(x, y) && plan.At(x, y).What == Kind::GROUND; };
		auto foot = [&](int x, int y, int piece, int sub) {		// A low cell, unless the cell has a piece of its own coming.
			if (is_free(x, y) && High_Mask(shape, x, y) == 0) put(x, y, Kind::LOW, Set::CLIFF, piece - 1, sub);
		};
		for (int y = 0; y < plan.H; y++) {
			for (int x = 0; x < plan.W; x++) {
				unsigned const m = High_Mask(shape, x, y);
				if (m == 0 || !is_free(x, y)) continue;
				int const any3 = random(0, 2);
				auto high = [&](int piece, int sub = 0) { put(x, y, Kind::HIGH, Set::CLIFF, piece - 1, sub); };

				if ((m & (N | W)) == (N | W)) {
					if ((High_Mask(shape, x, y + 1) & W) != 0 || (High_Mask(shape, x + 1, y) & N) != 0) {
						high(34);
					} else {
						high(9 + any3);
						foot(x + 1, y, 9 + any3, 1);
						foot(x, y + 1, 9 + any3, 2);
					}
				} else if ((m & (N | E)) == (N | E)) {
					high(39);
				} else if ((m & (E | S)) == (E | S)) {
					high(33);
				} else if ((m & (S | W)) == (S | W)) {
					high(40);
				} else if ((m & E) != 0) {
					if (is_free(x, y + 1) && (High_Mask(shape, x, y + 1) & (N | E | S | W)) == E) {
						high(35 + any3);
						put(x, y + 1, Kind::HIGH, Set::CLIFF, 35 + any3 - 1, 1);
					} else {
						high(38);
					}
				} else if ((m & S) != 0) {
					if (is_free(x + 1, y) && (High_Mask(shape, x + 1, y) & (N | E | S | W)) == S) {
						high(23 + any3);
						put(x + 1, y, Kind::HIGH, Set::CLIFF, 23 + any3 - 1, 1);
					} else {
						high(26);
					}
				} else if ((m & W) != 0) {
					bool const two = is_free(x, y + 1) && (High_Mask(shape, x, y + 1) & (N | E | S | W)) == W
						&& is_free(x + 1, y) && is_free(x + 1, y + 1) && High_Mask(shape, x + 1, y) == 0 && High_Mask(shape, x + 1, y + 1) == 0;
					if (two) {
						high(15 + any3);
						foot(x + 1, y, 15 + any3, 1);
						put(x, y + 1, Kind::HIGH, Set::CLIFF, 15 + any3 - 1, 2);
						foot(x + 1, y + 1, 15 + any3, 3);
					} else {
						high(18);
						foot(x + 1, y, 18, 1);
					}
				} else if ((m & N) != 0) {
					bool const two = is_free(x + 1, y) && (High_Mask(shape, x + 1, y) & (N | E | S | W)) == N
						&& is_free(x, y + 1) && is_free(x + 1, y + 1) && High_Mask(shape, x, y + 1) == 0 && High_Mask(shape, x + 1, y + 1) == 0;
					if (two) {
						high(5 + any3);
						put(x + 1, y, Kind::HIGH, Set::CLIFF, 5 + any3 - 1, 1);
						foot(x, y + 1, 5 + any3, 2);
						foot(x + 1, y + 1, 5 + any3, 3);
					} else {
						high(8);
						foot(x, y + 1, 8, 1);
					}
				} else if ((m & NE) != 0) {
					high(2);
					foot(x, y + 1, 2, 1);
				} else if ((m & SE) != 0) {
					high(29 + (any3 & 1));
				} else if ((m & SW) != 0) {
					high(22);
					foot(x + 1, y, 22, 1);
				} else {
					put(x, y, Kind::LOW, Set::CLIFF, 12 + any3 - 1, 0);
				}
			}
		}
		return Is_Sound(plan);
	}
}
