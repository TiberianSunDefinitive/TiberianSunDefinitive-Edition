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
#include "rmgramps.h"

#include <algorithm>
#include <utility>
#include <vector>

namespace RMGHalfCliff
{
	constexpr int RING = 2;				// Rock and ramp cells reach this far beyond the top.
	constexpr int MARGIN = 4;			// Level open ground kept beyond them on every side.
	constexpr int PAD = RING + MARGIN;
	constexpr int TOP_MIN = 7;			// The top, before its corners are cut.
	constexpr int TOP_MAX = 20;
	constexpr int NARROWEST = 5;		// Least width of the top anywhere the corner cuts leave it.
	constexpr int BLOCK_MIN = 7;		// Least side of the two blocks an outline is joined from.
	constexpr int THIRD_BLOCK = 12;		// Largest side of an outline from which it may have a third.
	constexpr int PLACE_REACH = 3;		// Cells a joined outline may move from the middle of its ground to find room.
	constexpr int BOX_MIN = 9;			// The box a joined outline is drawn in, where the ground allows it.
	constexpr int BOX_MORE = 2;			// Its box may reach this far past the ground, since its corners are cut away.
	constexpr int DRAWS = 12;			// Outlines drawn for one place before the next place is tried.
	constexpr int FILL_MAX = 80;		// Percent of its own box an outline may take; more reads as a rectangle.
	constexpr int SMALL_BOX = 13;		// In a box less wide than this a ramp takes most of a side, so two percent more pass
	constexpr int SMALL_FILL = 2;		// for every cell it is narrower.
	constexpr int STRAIGHT_MAX = 9;		// Cells of edge in one line, as on the full plateaus.
	constexpr int LANES_MIN = 2;
	constexpr int LANES_MAX = 3;
	constexpr int START_CLEAR = 18;		// Cells kept between a start and the ground a plateau takes.
	constexpr int CELLS_EACH = 1800;	// Map cells for one plateau at the highest cliff setting.
	constexpr int COUNT_MAX = 16;
	constexpr int BASE_HEIGHT_MAX = 10;	// The ground a plateau may stand on.

	enum class Kind : unsigned char { GROUND, TOP, HIGH, LOW, LANE_HIGH, LANE_LOW };
	enum class Set : unsigned char { NONE, CLIFF, RAMP, SLOPE, CURVED_RAMP };
	enum class Side : unsigned char { NORTH, EAST, SOUTH, WEST };

	struct PlanCell
	{
		Kind What = Kind::GROUND;
		Set From = Set::NONE;
		unsigned char Tile = 0;			// Counted from the first tile of its set.
		unsigned char Sub = 0;
		unsigned char CurvedHeight = 0;	// Height above base for Set::CURVED_RAMP.
		unsigned char CurvedRamp = 0;	// RampType for Set::CURVED_RAMP.

		constexpr bool Is_Rock(void) const { return What == Kind::HIGH || What == Kind::LOW; }
		constexpr int Level(void) const
		{
			return From == Set::CURVED_RAMP ? static_cast<int>(CurvedHeight)
				: (What == Kind::TOP || What == Kind::HIGH) ? HalfCliff::LEVELS : What == Kind::LANE_HIGH ? 1 : 0;
		}
	};

	// Line: the row (north, south) or column (east, west) of the top's last cells. First, Length: the cells along it,
	// the rock at both ends of the ramp included. CurvedPiece >= 0 selects a curved ramp piece from rmgramps_tables.h.
	struct Ramp
	{
		Side Where = Side::NORTH;
		int Line = 0;
		int First = 0;
		int Length = 0;
		int CurvedPiece = -1;
		int CurvedOriginX = 0;
		int CurvedOriginY = 0;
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

	constexpr int Side_To_Ramp_Side(Side side)
	{
		switch (side) {
		case Side::SOUTH: return RMGRamps::SIDE_S;
		case Side::EAST:  return RMGRamps::SIDE_E;
		case Side::NORTH: return RMGRamps::SIDE_N;
		case Side::WEST:  return RMGRamps::SIDE_W;
		}
		return -1;
	}

	inline void Expand_Shape_Pad(Shape & shape, int extra)
	{
		if (extra <= 0) return;
		Shape const old = shape;
		shape.W = old.W + 2 * extra;
		shape.H = old.H + 2 * extra;
		shape.Top.assign(static_cast<std::size_t>(shape.W) * shape.H, 0);
		for (int y = 0; y < old.H; y++) {
			for (int x = 0; x < old.W; x++) {
				shape.Top[(y + extra) * shape.W + (x + extra)] = old.Top[y * old.W + x];
			}
		}
		for (Ramp & ramp : shape.Ramps) {
			ramp.Line += extra;
			ramp.First += extra;
			if (ramp.CurvedPiece >= 0) {
				ramp.CurvedOriginX += extra;
				ramp.CurvedOriginY += extra;
			}
		}
	}

	// Swaps some straight ramps of a low hill for Low Sweep or Low S-Bend, keeping at least one straight ramp.
	template <typename Random>
	int Try_Pick_Curved_Ramps(Shape & shape, Random & random)
	{
		int straight_left = 0;
		for (Ramp const & ramp : shape.Ramps) {
			if (ramp.CurvedPiece < 0) straight_left++;
		}
		auto ramp_rect = [](Ramp const & r) -> RMGRamps::GridRect {
			if (r.CurvedPiece >= 0) {
				return RMGRamps::Piece_Room_Rect(RMGRamps::PIECES[r.CurvedPiece], r.CurvedOriginX, r.CurvedOriginY);
			}
			bool const row = r.Where == Side::NORTH || r.Where == Side::SOUTH;
			int const out = (r.Where == Side::NORTH || r.Where == Side::WEST) ? -1 : 1;
			int const lo = r.Line + (out < 0 ? -2 : -1);
			int const hi = r.Line + (out < 0 ? 1 : 2);
			return row ? RMGRamps::GridRect{r.First - 1, lo, r.Length + 2, hi - lo + 1}
				: RMGRamps::GridRect{lo, r.First - 1, hi - lo + 1, r.Length + 2};
		};
		int swapped = 0;
		int max_extra = 0;
		for (std::size_t idx = 0; idx < shape.Ramps.size() && straight_left > 1; idx++) {
			Ramp & ramp = shape.Ramps[idx];
			if (ramp.CurvedPiece >= 0) continue;
			if (RMGRamps::Should_Stay_Straight(random(0, 2))) continue;
			int const side = Side_To_Ramp_Side(ramp.Where);
			int const anchor_line = RMGRamps::Anchor_Line_From_Half_Edge(side, ramp.Line);
			int const mid_along = (ramp.First + ramp.First + ramp.Length - 1) / 2;
			int const mirrored = random(0, 1);
			int const first_shape = random(0, 1) == 0 ? RMGRamps::SHAPE_LOW_SWEEP : RMGRamps::SHAPE_LOW_S_BEND;
			int const second_shape = (first_shape == RMGRamps::SHAPE_LOW_SWEEP) ? RMGRamps::SHAPE_LOW_S_BEND : RMGRamps::SHAPE_LOW_SWEEP;
			for (int const cand_shape : {first_shape, second_shape}) {
				int const p = RMGRamps::Piece_Index(cand_shape, side, mirrored);
				RMGRamps::PieceInfo const & info = RMGRamps::PIECES[p];
				int ox = 0;
				int oy = 0;
				RMGRamps::Compute_Origin(info, anchor_line, mid_along, ox, oy);
				RMGRamps::GridRect const room = RMGRamps::Piece_Room_Rect(info, ox, oy);
				bool ok = true;
				for (int y = room.Y; y < room.Y + room.H && ok; y++) {
					for (int x = room.X; x < room.X + room.W && ok; x++) {
						if (shape.Is_Top(x, y) != RMGRamps::Is_Map_High_Side(info, ox, oy, x, y)) {
							ok = false;
						}
					}
				}
				for (std::size_t j = 0; j < shape.Ramps.size() && ok; j++) {
					if (j == idx) continue;
					if (room.Overlaps(ramp_rect(shape.Ramps[j]))) {
						ok = false;
					}
				}
				if (!ok) continue;
				int extra = 0;
				for (int ci = 0; ci < static_cast<int>(info.CellCount); ci++) {
					RMGRamps::CellEntry const & e = RMGRamps::CELLS[info.CellFirst + ci];
					int const cx = ox + e.X;
					int const cy = oy + e.Y;
					extra = std::max(extra, MARGIN - cx);
					extra = std::max(extra, MARGIN - cy);
					extra = std::max(extra, cx - (shape.W - 1 - MARGIN));
					extra = std::max(extra, cy - (shape.H - 1 - MARGIN));
				}
				ramp.CurvedPiece = p;
				ramp.CurvedOriginX = ox;
				ramp.CurvedOriginY = oy;
				max_extra = std::max(max_extra, extra);
				straight_left--;
				swapped++;
				break;
			}
		}
		if (max_extra > 0) {
			Expand_Shape_Pad(shape, max_extra);
		}
		return swapped;
	}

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

	constexpr int Target_Count(int cliffs, int cells, int most = COUNT_MAX)
	{
		if (cliffs <= 0 || cells <= 0) return 0;
		return std::min(most, (cells / CELLS_EACH * std::min(cliffs, 100) + 99) / 100);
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

	// Does an outline read as a plain rectangle: hardly any corner taken from its box, or a long wall in one line?
	inline bool Is_Boxy(Shape const & shape)
	{
		int left = shape.W;
		int right = -1;
		int top = shape.H;
		int bottom = -1;
		int cells = 0;
		int straight = 0;
		for (int y = 0; y < shape.H; y++) {
			int north = 0;
			int south = 0;
			for (int x = 0; x < shape.W; x++) {
				bool const is_top = shape.Is_Top(x, y);
				north = is_top && !shape.Is_Top(x, y - 1) ? north + 1 : 0;
				south = is_top && !shape.Is_Top(x, y + 1) ? south + 1 : 0;
				straight = std::max({straight, north, south});
				if (!is_top) continue;
				cells++;
				left = std::min(left, x);
				right = std::max(right, x);
				top = std::min(top, y);
				bottom = std::max(bottom, y);
			}
		}
		for (int x = 0; x < shape.W; x++) {
			int west = 0;
			int east = 0;
			for (int y = 0; y < shape.H; y++) {
				bool const is_top = shape.Is_Top(x, y);
				west = is_top && !shape.Is_Top(x - 1, y) ? west + 1 : 0;
				east = is_top && !shape.Is_Top(x + 1, y) ? east + 1 : 0;
				straight = std::max({straight, west, east});
			}
		}
		int const wide = right - left + 1;
		int const high = bottom - top + 1;
		int const fill = FILL_MAX + SMALL_FILL * std::max(0, SMALL_BOX - std::min(wide, high));
		return straight > STRAIGHT_MAX || cells * 100 > fill * wide * high;
	}

	// One try at Draw_Shape's outline, in a box from least to largest cells wide.
	template <typename Random>
	bool Draw_Shape_Once(Shape & shape, int least, int largest, int want_ramps, Random & random, bool organic)
	{
		int const w = random(least, largest);
		int const h = random(least, largest);
		shape.W = w + 2 * PAD;
		shape.H = h + 2 * PAD;
		shape.Top.assign(static_cast<std::size_t>(shape.W) * shape.H, 0);
		shape.Ramps.clear();

		if (organic) {
			/*
			 * Two or three blocks of different size, each with its own four corners cut in steps, laid over one another
			 * so that every one stands out somewhere. The first one is wide enough for a ramp.
			 */
			auto stamp_block = [&](int left, int top, int wide, int high) {
				int cut_x[4];
				int cut_y[4];
				for (int corner = 0; corner < 4; corner++) {
					cut_x[corner] = random(1, std::max(1, wide / 2 - 1));
					cut_y[corner] = random(1, std::max(1, high / 2 - 1));
				}
				for (int y = 0; y < high; y++) {
					for (int x = 0; x < wide; x++) {
						int const right = 2 * x >= wide ? 1 : 0;
						int const corner = right + (2 * y >= high ? 2 : 0);
						int const in_x = right != 0 ? wide - 1 - x : x;
						int const in_y = corner >= 2 ? high - 1 - y : y;
						if (in_x * cut_y[corner] + in_y * cut_x[corner] < cut_x[corner] * cut_y[corner]) continue;
						if (left + x >= 0 && top + y >= 0 && left + x < w && top + y < h) shape.Top[(top + y + PAD) * shape.W + left + x + PAD] = 1;
					}
				}
			};
			int const wide0 = std::max(std::min(w, BLOCK_MIN), w * random(45, 70) / 100);
			int const high0 = std::max(std::min(h, BLOCK_MIN), h * random(45, 70) / 100);
			bool const right0 = random(0, 1) != 0;
			bool const low0 = random(0, 1) != 0;
			stamp_block(right0 ? w - wide0 : 0, low0 ? h - high0 : 0, wide0, high0);

			// The second one begins at the corner across, the third one stands out of any side.
			int const wide1 = std::max(std::min(w, BLOCK_MIN), w - wide0 + random(NARROWEST, NARROWEST + 2));
			int const high1 = std::max(std::min(h, BLOCK_MIN), h - high0 + random(NARROWEST, NARROWEST + 2));
			stamp_block(right0 ? 0 : w - std::min(w, wide1), low0 ? 0 : h - std::min(h, high1), std::min(w, wide1), std::min(h, high1));
			if (std::max(w, h) >= THIRD_BLOCK && random(0, 1) != 0) {
				int const wide2 = std::max(NARROWEST, w * random(30, 50) / 100);
				int const high2 = std::max(NARROWEST, h * random(30, 50) / 100);
				stamp_block(random(0, w - wide2), random(0, h - high2), wide2, high2);
			}

			// Keep only the largest 4-connected component so the corner cuts cannot split the top.
			std::vector<int> comp(shape.Top.size(), 0);
			int best_id = 0;
			int best_size = 0;
			int next_id = 0;
			std::vector<int> stack;
			for (int y = PAD; y < shape.H - PAD; y++) {
				for (int x = PAD; x < shape.W - PAD; x++) {
					int const start = y * shape.W + x;
					if (shape.Top[start] == 0 || comp[start] != 0) continue;
					next_id++;
					int size = 0;
					stack.clear();
					stack.push_back(start);
					comp[start] = next_id;
					while (!stack.empty()) {
						int const cur = stack.back();
						stack.pop_back();
						size++;
						int const cx = cur % shape.W;
						int const cy = cur / shape.W;
						static constexpr int _dx[4] = {0, 1, 0, -1};
						static constexpr int _dy[4] = {-1, 0, 1, 0};
						for (int d = 0; d < 4; d++) {
							int const nx = cx + _dx[d];
							int const ny = cy + _dy[d];
							if (nx < PAD || ny < PAD || nx >= shape.W - PAD || ny >= shape.H - PAD) continue;
							int const nidx = ny * shape.W + nx;
							if (shape.Top[nidx] != 0 && comp[nidx] == 0) {
								comp[nidx] = next_id;
								stack.push_back(nidx);
							}
						}
					}
					if (size > best_size) {
						best_size = size;
						best_id = next_id;
					}
				}
			}
			if (best_size < NARROWEST * NARROWEST) return false;
			for (std::size_t i = 0; i < shape.Top.size(); i++) {
				if (comp[i] != best_id) shape.Top[i] = 0;
			}
		} else {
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
		}
		if (!Fill_Notches(shape)) return false;
		if (organic && Is_Boxy(shape)) return false;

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

	/*
	 * Draws an outline at most largest cells wide with its ramps. random(lo, hi) gives a whole number from lo to hi. False when this draw makes
	 * no usable outline; draw again. When organic is true, joins two or three blocks with cut corners instead of taking a single box,
	 * and refuses an outline that still reads as one.
	 */
	template <typename Random>
	bool Draw_Shape(Shape & shape, int largest, int want_ramps, Random & random, bool organic = false)
	{
		if (!organic) return Draw_Shape_Once(shape, TOP_MIN, largest, want_ramps, random, false);
		int const box = std::min(TOP_MAX, largest + random(0, BOX_MORE));
		for (int draw = 0; draw < DRAWS; draw++) {
			if (Draw_Shape_Once(shape, std::min(BOX_MIN, box), box, want_ramps, random, true)) return true;
		}
		return false;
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
				if (ramp.CurvedPiece >= 0) {
					RMGRamps::PieceInfo const & info = RMGRamps::PIECES[ramp.CurvedPiece];
					ramp.CurvedOriginX = shape.W - ramp.CurvedOriginX - info.Across;
					ramp.CurvedOriginY = shape.H - ramp.CurvedOriginY - info.Down;
					ramp.CurvedPiece = RMGRamps::Transform_Piece(ramp.CurvedPiece, 1);
				}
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
				if (ramp.CurvedPiece >= 0) {
					std::swap(ramp.CurvedOriginX, ramp.CurvedOriginY);
					ramp.CurvedPiece = RMGRamps::Transform_Piece(ramp.CurvedPiece, 2);
				}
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
	bool Make_Plan(Plan & plan, Shape const & shape, Random & random, bool allow_curved = false)
	{
		plan.W = shape.W;
		plan.H = shape.H;
		plan.Cells.assign(shape.Top.size(), PlanCell{});
		for (std::size_t n = 0; n < shape.Top.size(); n++) {
			if (shape.Top[n]) plan.Cells[n].What = Kind::TOP;
		}

		auto put = [&plan](int x, int y, Kind what, Set from, int tile, int sub) {
			plan.At(x, y) = PlanCell{what, from, static_cast<unsigned char>(tile), static_cast<unsigned char>(sub), 0, 0};
		};

		/*
		 * Ramps: curved ramps replace chosen straight ramps when allow_curved is enabled; otherwise the piece at each end
		 * holds one lane and the end of the rock line, and stock slopes fill the lanes between. The east and south pieces
		 * have a low rock cell as well, the far rims show no face.
		 */
		for (Ramp const & ramp : shape.Ramps) {
			if (allow_curved && ramp.CurvedPiece >= 0) {
				if (!RMGRamps::Is_Valid_Piece(ramp.CurvedPiece) || RMGRamps::Piece_Levels(ramp.CurvedPiece) != HalfCliff::LEVELS) return false;
				RMGRamps::PieceInfo const & info = RMGRamps::PIECES[ramp.CurvedPiece];
				for (int ci = 0; ci < static_cast<int>(info.CellCount); ci++) {
					RMGRamps::CellEntry const & e = RMGRamps::CELLS[info.CellFirst + ci];
					int const px = ramp.CurvedOriginX + e.X;
					int const py = ramp.CurvedOriginY + e.Y;
					if (!plan.In(px, py)) return false;
					Kind const what = (e.Lane != 0)
						? (e.Height >= 1 ? Kind::LANE_HIGH : Kind::LANE_LOW)
						: (e.Height >= HalfCliff::LEVELS ? Kind::HIGH : Kind::LOW);
					plan.At(px, py) = PlanCell{what, Set::CURVED_RAMP, static_cast<unsigned char>(ramp.CurvedPiece), e.Sub, e.Height, e.Ramp};
				}
				continue;
			}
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

		// Between two walls only the corner pieces show both.
		for (int y = 1; y < plan.H; y++) {
			for (int x = 1; x < plan.W; x++) {
				PlanCell const & cell = plan.At(x, y);
				bool const corner = cell.Sub == 0 && cell.Tile >= 12 - 1 && cell.Tile <= 14 - 1;
				if (cell.From == Set::CLIFF && cell.What == Kind::LOW && !corner && plan.What(x - 1, y) == Kind::HIGH && plan.What(x, y - 1) == Kind::HIGH) {
					put(x, y, Kind::LOW, Set::CLIFF, 12 + (x + y) % 3 - 1, 0);
				}
			}
		}
		return Is_Sound(plan);
	}
}
