/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The playable area of a map in world pixels and the scroll limits of the view, from the map file's Size and
// LocalSize. Pure: no engine types. Presentation only, apart from Size_Fits and the table sizes, which the map reader and
// the game logic apply.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>


namespace MapBounds
{
	int const TILE_W = 48;
	int const TILE_H = 24;

	// The rows the original game lets the view run above the top tips, in half rows, so that tall art standing on
	// the first playable row can be seen and clicked.
	int const TOP_HALF_ROWS = 6;

	// Tables of cells that feed the simulation, a save or a file are this wide. Every map that fits the first width keeps
	// it, whatever the width of the cell array, so such a map plays, saves and is written the same in any build.
	int const SMALL_SIDE = 512;
	int const LARGE_SIDE = 1024;

	// Limits that were too low for larger maps keep their old values up to this sum of width and height.
	int const SMALL_SUM_MAX = SMALL_SIDE - 1;


	// A map's Size fits a cell array `cells` wide when both sides are at least 1 and together at most `cells`: the
	// highest cell number on an axis is width plus height minus 1.
	inline bool Size_Fits(int width, int height, int cells)
	{
		return(width >= 1 && height >= 1 && width <= cells - height);
	}


	inline int Table_Side(int width, int height)
	{
		return(width + height <= SMALL_SIDE ? SMALL_SIDE : LARGE_SIDE);
	}


	// The cell coordinate, on both axes, that stands for the middle of the map when nothing better is known.
	inline int Middle_Cell(int width, int height)
	{
		return(width + height <= SMALL_SUM_MAX ? SMALL_SIDE / 2 : (width + height) / 2);
	}


	struct Box
	{
		int X = 0;
		int Y = 0;
		int Width = 0;
		int Height = 0;
	};


	// The map's local rectangle: the outer tips of its outermost cells. In the isometric view the cell rectangle is
	// a pixel rectangle, because screen x follows x - y and screen y follows x + y.
	inline Box Play_Area(int play_width, int local_x, int local_y, int local_width, int local_height)
	{
		Box box;
		box.X = -(TILE_W / 2) * (play_width - 2 * local_x);
		box.Y = (TILE_H / 2) * (play_width + 2 * local_y + 1);
		box.Width = TILE_W * local_width;
		box.Height = TILE_H * (2 * local_height + 3) / 2;
		return(box);
	}


	struct Limits
	{
		int MinX = 0;
		int MaxX = 0;
		int MinY = 0;
		int MaxY = 0;
	};


	// The line through the centres of the outermost cells of an area given by its outer tips: half a cell inside
	// the tips on every side, where the valleys of the cell sawtooth lie. Whole cells of the area fill this box.
	inline Box Edge_Box(Box const & play)
	{
		Box box;
		box.X = play.X + TILE_W / 2;
		box.Y = play.Y + TILE_H / 2;
		box.Width = std::max(play.Width - TILE_W, 0);
		box.Height = std::max(play.Height - TILE_H, 0);
		return(box);
	}


	// The whole map (Size in the map file): the outer tips of its outermost cells.
	inline Box Map_Area(int play_width, int play_height)
	{
		Box box;
		box.X = -(TILE_W / 2) * play_width;
		box.Y = (TILE_H / 2) * (play_width + 1);
		box.Width = TILE_W * play_width;
		box.Height = TILE_H * (2 * play_height + 1) / 2;
		return(box);
	}


	// The sides of the playable area as the view shows it, and the bit that stands for one in a set of them.
	enum Side { SIDE_LEFT, SIDE_RIGHT, SIDE_TOP, SIDE_BOTTOM, SIDE_COUNT };

	constexpr unsigned Side_Bit(int side)
	{
		return(1u << side);
	}


	// Land beyond the edge (a map with EdgeScenery): how far past the playable area's edge line (Edge_Box) the view may
	// run on each side, in pixels at 1x. The map's own last SCENERY_KEEP pixels stay out of it, where the art of the cells
	// it does not have would be missing. A side whose margin leaves nothing to show stays closed. At the top there is room
	// for a range with its ridge (312 px on legacy 16-cell margins, up to 540 px on 25-cell massif margins), at the sides
	// for a mountain beyond a belt of trees.
	constexpr int SCENERY_REACH[SIDE_COUNT] = { 240, 240, 540, 96 };
	constexpr int SCENERY_TOP_LEGACY_MARGIN = 16 * TILE_H;
	constexpr int SCENERY_TOP_LEGACY_REACH = 312;
	constexpr int SCENERY_KEEP = 60;

	// Past the reach, seen only in a view larger than the map, the land fades into haze over this many pixels.
	constexpr int SCENERY_FADE = 72;


	// The room between the playable area's edge line and the end of the map's whole cells on one side.
	inline int Side_Margin(Box const & play, Box const & map, int side)
	{
		Box const from = Edge_Box(play);
		Box const to = Edge_Box(map);
		switch (side) {
			case SIDE_LEFT:		return(from.X - to.X);
			case SIDE_RIGHT:	return(to.X + to.Width - from.X - from.Width);
			case SIDE_TOP:		return(from.Y - to.Y);
			case SIDE_BOTTOM:	return(to.Y + to.Height - from.Y - from.Height);
		}
		return(0);
	}


	constexpr int Scenery_Limit(int side, int margin)
	{
		return(side == SIDE_TOP && margin <= SCENERY_TOP_LEGACY_MARGIN ? SCENERY_TOP_LEGACY_REACH : SCENERY_REACH[side]);
	}


	constexpr int Scenery_Reach_For_Margin(int side, int margin)
	{
		return(std::clamp(margin - SCENERY_KEEP, 0, Scenery_Limit(side, margin)));
	}


	inline int Scenery_Reach(Box const & play, Box const & map, int side)
	{
		return(Scenery_Reach_For_Margin(side, Side_Margin(play, map, side)));
	}


	// Which sides of the present playable area lie on the sides of the whole area the map can ever open (cells, as the
	// map file's LocalSize): there the land goes on. A side further in borders on locked ground and stays closed.
	inline unsigned Open_Sides(Box const & present, Box const & whole)
	{
		unsigned open = 0;
		open |= present.X <= whole.X ? Side_Bit(SIDE_LEFT) : 0;
		open |= present.X + present.Width >= whole.X + whole.Width ? Side_Bit(SIDE_RIGHT) : 0;
		open |= present.Y <= whole.Y ? Side_Bit(SIDE_TOP) : 0;
		open |= present.Y + present.Height >= whole.Y + whole.Height ? Side_Bit(SIDE_BOTTOM) : 0;
		return(open);
	}


	// The flat playable area in cells: x - y runs across the view (columns), x + y down it (rows), the first and the last of each.
	struct CellArea
	{
		int FirstColumn = 0;
		int LastColumn = 0;
		int FirstRow = 0;
		int LastRow = 0;
	};

	inline CellArea Play_Cells(int play_width, int local_x, int local_y, int local_width, int local_height)
	{
		CellArea area;
		area.FirstColumn = 2 * local_x - play_width + 1;
		area.LastColumn = 2 * (local_x + local_width) - play_width - 1;
		area.FirstRow = play_width + 2 * local_y + 1;
		area.LastRow = play_width + 2 * (local_y + local_height + 1);
		return(area);
	}


	// The sides of the playable area a cell lies beyond, 0 for a cell inside.
	inline unsigned Sides_Past(CellArea const & area, int x, int y)
	{
		int const column = x - y;
		int const row = x + y;
		return((column < area.FirstColumn ? Side_Bit(SIDE_LEFT) : 0) | (column > area.LastColumn ? Side_Bit(SIDE_RIGHT) : 0)
			| (row < area.FirstRow ? Side_Bit(SIDE_TOP) : 0) | (row > area.LastRow ? Side_Bit(SIDE_BOTTOM) : 0));
	}


	// Moves a cell beyond open sides to the playable cell nearest to it along the view's axes, whose explored state it
	// shares. Columns and rows of a cell are both even or both odd, so the way in may end one row or column further.
	// Returns false, and leaves the cell alone, when it lies inside or beyond a closed side.
	inline bool Rim_Cell(CellArea const & area, unsigned open, int & x, int & y)
	{
		unsigned const past = Sides_Past(area, x, y);
		if (past == 0 || (past & ~open) != 0) {
			return(false);
		}
		int column = std::clamp(x - y, area.FirstColumn, area.LastColumn);
		int row = std::clamp(x + y, area.FirstRow, area.LastRow);
		if (((column ^ row) & 1) != 0) {
			if ((past & (Side_Bit(SIDE_TOP) | Side_Bit(SIDE_BOTTOM))) != 0) {
				row += (past & Side_Bit(SIDE_TOP)) != 0 ? 1 : -1;
			} else {
				column += (past & Side_Bit(SIDE_LEFT)) != 0 ? 1 : -1;
			}
		}
		x = (row + column) / 2;
		y = (row - column) / 2;
		return(true);
	}


	// The soft edge: the map outside the playable area lies under complete shroud, and the shroud closes over the
	// playable area's own border on the way there. It starts on Inner and is complete on Outer; the view, lights,
	// glows and particles stop on Outer. On an Open side the land goes on beyond the playable area: Outer lies as far
	// out as the view may run there, no shroud closes on the way, and the haze past it is complete on Haze.
	struct SoftEdge
	{
		Box Inner;
		Box Outer;
		Box Haze;
		int FeatherX = 0;
		int FeatherY = 0;
		unsigned Open = 0;
	};


	// How wide the soft edge's feather is, in cells, for the Options shroud border width (0 .. 5): 0.25 + 0.5 * w,
	// clamped to [0.25 .. 3.0] cells, so "Off" (0) is a subtle 12 px feather and Outer stays on Edge_Box(play).
	float const BORDER_FEATHER_MIN = 0.25f;
	float const BORDER_FEATHER_MAX = 3.0f;

	inline float Border_Feather_Cells(float border_width)
	{
		float const w = std::max(border_width, 0.0f);
		return(std::min(std::max(0.25f + 0.5f * w, BORDER_FEATHER_MIN), BORDER_FEATHER_MAX));
	}


	// Where the map's own ground ends at the bottom of a cell column whose bottom-most cell stands `levels` high.
	// A level lifts ground half a row up the screen, so high ground at the foot of the map leaves the screen
	// below it empty. The line is the lifted top tips of the map's last half row: half a row above the line whole
	// cells fill, the room the shroud mask's own softness needs.
	inline int Bottom_Ground_End(int play_width, int play_height, int levels)
	{
		return((TILE_H / 2) * (play_width + 2 * play_height - levels));
	}


	// How many cell columns to each side a column's ground end is taken from (Even_Ground_End).
	int const GROUND_END_REACH = 4;

	// Evens out a line given per cell column (columns half a cell apart), so the soft edge follows it without
	// steps. The valley between two columns is as high as the higher of them reaches: the result is never below
	// the line of a column or of its `reach` neighbours to each side, and a step becomes a slope 2 * reach - 1
	// columns long.
	inline void Even_Line(std::vector<int> const & raw, std::vector<int> & evened, int reach)
	{
		int const count = int(raw.size());
		reach = std::max(reach, 1);
		std::vector<int> lowest(raw.size());
		for (int i = 0; i < count; i++) {
			int end = raw[size_t(i)];
			for (int k = std::max(i - reach, 0); k <= std::min(i + reach, count - 1); k++) {
				end = std::min(end, raw[size_t(k)]);
			}
			lowest[size_t(i)] = end;
		}
		evened.resize(raw.size());
		int const even = reach - 1;
		for (int i = 0; i < count; i++) {
			long long sum = 0;
			long long weights = 0;
			for (int k = -even; k <= even; k++) {
				int const weight = even + 1 - std::abs(k);
				sum += (long long)weight * (long long)lowest[size_t(std::clamp(i + k, 0, count - 1))];
				weights += weight;
			}
			evened[size_t(i)] = int(sum / weights);
		}
	}


	// Evens out where the ground ends per cell column (Bottom_Ground_End): a step in the ground becomes a slope
	// seven columns long, never below the ground end of a column or of its neighbours.
	inline void Even_Ground_End(std::vector<int> const & raw, std::vector<int> & evened)
	{
		Even_Line(raw, evened, GROUND_END_REACH);
	}


	// How many rows (half cells) below the first playable row the top line looks for raised ground and art, and
	// how many cell columns to each side a column's top line is taken from (Even_Line). A row lies 12 pixels
	// below the one above it, so 32 rows reach art that rises 384 pixels.
	int const TOP_SCAN_ROWS = 32;
	int const TOP_LINE_REACH = 2;

	// Where the soft edge's shroud is complete at the top, per cell column x - y (index column + play_width - 1,
	// columns from 1 - play_width to play_width - 1, before Even_Line). The playable area's first row is
	// x + y = first_row. Flat, the line runs through the centres of its cells, as the Outer box does (Edge_Box).
	// Ground standing high and art reaching above its cell (cliff faces) are drawn lifted up the screen, and the
	// line rises with them per column: it lies on the lifted centre line of every playable cell of the first
	// TOP_SCAN_ROWS rows, through the cell's own column and half a row lower in its two neighbours (the
	// diamond's sides), so the lifted cell shows to the same depth a flat first-row cell does and the map's
	// margin above it stays under the shroud. `rise(x, y, pixels)` gives the pixels a cell's ground and art
	// reach above its flat ground (CellClass::Render_Rise) and returns false for a cell outside the playable area.
	template<class CellRise>
	inline void Top_Art_Line(int play_width, int first_row, CellRise rise, std::vector<int> & raw)
	{
		int const half = TILE_H / 2;
		int const count = std::max(2 * play_width - 1, 0);
		raw.assign(size_t(count), half * (first_row + 1));
		for (int r = first_row; r < first_row + TOP_SCAN_ROWS; r++) {
			for (int c = 1 - play_width; c <= play_width - 1; c++) {
				if (((r + c) & 1) != 0 || r + c < 0 || r - c < 0) {
					continue;
				}
				int pixels = 0;
				if (!rise((r + c) / 2, (r - c) / 2, pixels)) {
					continue;
				}
				int const top = half * (r + 1) - std::max(pixels, 0);
				for (int dc = -1; dc <= 1; dc++) {
					int const i = c + dc + play_width - 1;
					if (i >= 0 && i < count) {
						raw[size_t(i)] = std::min(raw[size_t(i)], top + half * std::abs(dc));
					}
				}
			}
		}
	}


	int const NO_BOTTOM_REACH = 0x7FFFFFFF;
	int const NO_TOP_REACH = 0x7FFFFFFF;

	// Outward recess of the playable map-edge Soft_Edge past Edge_Box(play), in cells: 0 keeps Outer directly
	// on FinalSun's Blue Line (Edge_Box(play), half a cell inside Play_Area's outer diamond tips).
	float const PLAY_EDGE_RECESS_CELLS = 0.0f;
	int const PLAY_EDGE_RECESS_X = 0;
	int const PLAY_EDGE_RECESS_Y = 0;

	// The soft edge of a playable area inside its map. Edge_Box(play) is expanded outward by PLAY_EDGE_RECESS_CELLS
	// (36 px X, 18 px Y each side) so Outer lies 0.25 cell past the playable diamond tips wherever the map has whole
	// cells that far out, and Inner lies `feather_x` / `feather_y` pixels inside Outer. Where the map has no whole
	// cells that far out the line moves in with Edge_Box(map). `bottom_reach` is the furthest down any column's
	// ground goes (Bottom_Ground_End); the bottom never lies below it. `top_reach` is the highest any column's top
	// line goes (Top_Art_Line); the top rises to it, never past the map's own whole cells, so raised playable ground
	// and art on the first rows stay in view. The feather never takes more than half the box. `open` names the sides
	// (Side_Bit) the land goes on beyond: there Outer lies Scenery_Reach past the edge line and Inner on it.
	inline SoftEdge Soft_Edge(Box const & play, Box const & map, int feather_x, int feather_y, int bottom_reach = NO_BOTTOM_REACH, int top_reach = NO_TOP_REACH, unsigned open = 0)
	{
		Box const base = Edge_Box(play);
		Box const whole = {
			base.X - PLAY_EDGE_RECESS_X,
			base.Y - PLAY_EDGE_RECESS_Y,
			base.Width + 2 * PLAY_EDGE_RECESS_X,
			base.Height + 2 * PLAY_EDGE_RECESS_Y
		};
		Box const filled = Edge_Box(map);
		int outer_left = std::max(whole.X, filled.X);
		int outer_right = std::min(whole.X + whole.Width, filled.X + filled.Width);
		int outer_top = std::max(std::min(std::max(whole.Y, filled.Y), top_reach), filled.Y);
		int outer_bottom = std::min(std::min(whole.Y + whole.Height, filled.Y + filled.Height), bottom_reach);

		// The open sides: Outer at the end of the reach, and the room the haze has behind it.
		int haze[SIDE_COUNT] = {};
		for (int side = 0; side < SIDE_COUNT; side++) {
			int const reach = (open & Side_Bit(side)) != 0 ? Scenery_Reach(play, map, side) : 0;
			if (reach <= 0) {
				open &= ~Side_Bit(side);
				continue;
			}
			haze[side] = std::min(SCENERY_FADE, Side_Margin(play, map, side) - reach);
			switch (side) {
				case SIDE_LEFT:		outer_left = base.X - reach; break;
				case SIDE_RIGHT:	outer_right = base.X + base.Width + reach; break;
				case SIDE_TOP:		outer_top = base.Y - reach; break;
				case SIDE_BOTTOM:	outer_bottom = base.Y + base.Height + reach; break;
			}
		}
		auto const closed = [open](int side, int feather) { return((open & Side_Bit(side)) != 0 ? 0 : feather); };

		int const fx = std::min(std::max(feather_x, 0), std::max((outer_right - outer_left - 2) / 2, 0));
		int const fy = std::min(std::max(feather_y, 0), std::max((outer_bottom - outer_top - 2) / 2, 0));
		int const inner_left = outer_left + closed(SIDE_LEFT, fx);
		int const inner_right = outer_right - closed(SIDE_RIGHT, fx);
		int const inner_top = outer_top + closed(SIDE_TOP, fy);
		int const inner_bottom = outer_bottom - closed(SIDE_BOTTOM, fy);
		SoftEdge edge;
		edge.Outer = Box{ outer_left, outer_top, std::max(outer_right - outer_left, 0), std::max(outer_bottom - outer_top, 0) };
		edge.Inner = Box{ inner_left, inner_top, std::max(inner_right - inner_left, 0), std::max(inner_bottom - inner_top, 0) };
		edge.Haze = Box{ outer_left - haze[SIDE_LEFT], outer_top - haze[SIDE_TOP],
			edge.Outer.Width + haze[SIDE_LEFT] + haze[SIDE_RIGHT], edge.Outer.Height + haze[SIDE_TOP] + haze[SIDE_BOTTOM] };
		edge.FeatherX = fx;
		edge.FeatherY = fy;
		edge.Open = open;
		return(edge);
	}


	// Integral of the 1D biweight kernel (1 - x^2)^2 on [-1, 1], normalised, up to x (clamped).
	// Zero at -1, 0.5 at 0, one at +1; smooth to the second derivative at both ends.
	inline float Shroud_Kernel_Cdf(float x)
	{
		x = x < -1.0f ? -1.0f : (x > 1.0f ? 1.0f : x);
		float const x2 = x * x;
		return(0.5f + (15.0f / 16.0f) * x * (1.0f - (2.0f / 3.0f) * x2 + 0.2f * x2 * x2));
	}


	// Evaluates the exact 2D 8-bit-quantized cubic B-spline lone-1x1-cell center coverage for sub texels/cell.
	inline float Shroud_Lone_Cell_Bspline(float kernel_radius, int sub)
	{
		int const s = sub < 1 ? 1 : (sub > 4 ? 4 : sub);
		auto b3 = [](float d) -> float {
			d = d < 0.0f ? -d : d;
			if (d < 1.0f) return((4.0f - 6.0f * d * d + 3.0f * d * d * d) / 6.0f);
			if (d < 2.0f) {
				float const t = 2.0f - d;
				return((t * t * t) / 6.0f);
			}
			return(0.0f);
		};
		float const u = 0.5f * float(s) - 0.5f;
		int const base = static_cast<int>(std::floor(u)) - 1;
		float w1[4];
		float k1[4];
		for (int i = 0; i < 4; ++i) {
			int const idx = base + i;
			float const p = (float(idx) + 0.5f) / float(s);
			w1[i] = Shroud_Kernel_Cdf((1.0f - p) / kernel_radius) - Shroud_Kernel_Cdf(-p / kernel_radius);
			k1[i] = b3(float(idx) - u);
		}
		float sum = 0.0f;
		for (int iy = 0; iy < 4; ++iy) {
			for (int ix = 0; ix < 4; ++ix) {
				float const q = std::floor(w1[ix] * w1[iy] * 255.0f) / 255.0f;
				sum += k1[ix] * k1[iy] * q;
			}
		}
		return(sum);
	}


	// Mid-map shroud/fog edge recess: shifts the feather outward into the shrouded side by ~0.25 cell while
	// capping kernel radius <= 1.0 and clamping ramp_high below the quantized 2D B-spline lone-1x1 center so a
	// lone unexplored cell never leaks transparency at any ShroudFeatherWidth or sub-texel resolution.
	float const SHROUD_EDGE_RECESS_CELLS = 0.25f;

	// The range of the Soft edge width option (Options.ShroudFeatherWidth), in cells. The one-cell edge of
	// Shroud_Ramp_Params stops widening at SHROUD_FEATHER_NARROW_MAX: past it the lone-cell clamp leaves it nothing
	// to change (the kernel radius is capped at one cell and the ramp's low end has reached 0). Wider settings add
	// the wide tail (Shroud_Wide_Kernel_Radius, Shroud_Tail_Darkness), which widens the fade on the explored side.
	float const SHROUD_FEATHER_MIN = 0.5f;
	float const SHROUD_FEATHER_NARROW_MAX = 1.2f;
	float const SHROUD_FEATHER_MAX = 4.0f;

	// Support radius in cells of the wide tail's kernel, 0 when the width needs no tail. The tail is the 1.2
	// edge stretched by feather / 1.2 about the cell boundary: the same ramp, read on a coverage blurred with a
	// kernel that much wider.
	inline float Shroud_Wide_Kernel_Radius(float feather_cells, float max_radius)
	{
		if (!(feather_cells > SHROUD_FEATHER_NARROW_MAX + 1.0e-4f)) {
			return(0.0f);
		}
		float const kr_narrow = std::min(std::max(1.3f * SHROUD_FEATHER_NARROW_MAX, 0.65f), max_radius < 1.0f ? max_radius : 1.0f);
		return(std::min(kr_narrow * feather_cells / SHROUD_FEATHER_NARROW_MAX, max_radius));
	}

	// The wide kernel's share, along one axis, of the cell `d` away for the texel `s` of `sub` per cell.
	inline float Shroud_Wide_Kernel_Weight(float kernel_radius, int sub, int s, int d)
	{
		float const p = ((float)s + 0.5f) / (float)sub;
		float const inv = 1.0f / kernel_radius;
		return(Shroud_Kernel_Cdf(((float)(d + 1) - p) * inv) - Shroud_Kernel_Cdf(((float)d - p) * inv));
	}

	inline float Shroud_Smoothstep(float lo, float hi, float x)
	{
		float t = (x - lo) / std::max(hi - lo, 1.0e-6f);
		t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
		return(t * t * (3.0f - 2.0f * t));
	}

	// The darkness of one pixel with the wide tail (fs_shroud.sc does the same per pixel; keep the two alike).
	// `narrow` is the one-cell edge's darkness, smoothstep(lo, hi, its coverage); `wide_cov` is the tail's
	// coverage, capped at SHROUD_TAIL_CAP, the value on a straight cell boundary: the tail is the 1.2 edge
	// stretched, and on the explored side it reaches at most the darkness that edge has on the boundary itself.
	// The result never goes under `narrow`: hidden ground stays as dark as the one-cell edge leaves it.
	float const SHROUD_TAIL_CAP = 0.5f;
	inline float Shroud_Tail_Darkness(float narrow, float wide_cov, float lo, float hi)
	{
		return(std::max(narrow, Shroud_Smoothstep(lo, hi, std::min(wide_cov, SHROUD_TAIL_CAP))));
	}

	inline void Shroud_Ramp_Params(float feather_cells, float max_radius, float & kernel_radius, float & ramp_low, float & ramp_high, int sub = 4)
	{
		float const max_kr = max_radius < 1.0f ? max_radius : 1.0f;
		kernel_radius = std::min(std::max(1.3f * feather_cells, 0.65f), max_kr);
		float const lone_bs2d = Shroud_Lone_Cell_Bspline(kernel_radius, sub);
		float const max_high = std::max(0.10f, lone_bs2d - 2.0f / 255.0f);
		float const desired_high = Shroud_Kernel_Cdf(SHROUD_EDGE_RECESS_CELLS / kernel_radius);
		ramp_high = std::min(desired_high, max_high);
		float const desired_low = Shroud_Kernel_Cdf((SHROUD_EDGE_RECESS_CELLS - feather_cells) / kernel_radius);
		ramp_low = std::max(0.0f, std::min(desired_low, ramp_high - 0.05f));
	}


	// How far the soft edge has closed at height y of a column whose ground ends at `ground_end`, before easing:
	// 0 where the shroud starts, 1 where it is complete. Where the ground ends above the Outer line the shroud is
	// complete there instead and keeps its whole feather. The shroud mask carries it per texel.
	inline float Bottom_Ramp(SoftEdge const & edge, float y, float ground_end)
	{
		float const outer = std::min(float(edge.Outer.Y + edge.Outer.Height), ground_end);
		float const inner = std::min(float(edge.Inner.Y + edge.Inner.Height), outer - float(std::max(edge.FeatherY, 1)));
		return(std::min(std::max((y - inner) / (outer - inner), 0.0f), 1.0f));
	}


	// The mirror of Bottom_Ramp at the top: how far the soft edge has closed at height y of a column whose top
	// line (Top_Art_Line, evened) is `top_line`. The shroud is complete on the line and above it and starts the
	// whole feather below it; a column whose line is the Outer box's top keeps the box's own fade.
	inline float Top_Ramp(SoftEdge const & edge, float y, float top_line)
	{
		float const outer = std::max(float(edge.Outer.Y), top_line);
		float const inner = std::max(float(edge.Inner.Y), outer + float(std::max(edge.FeatherY, 1)));
		return(std::min(std::max((inner - y) / (inner - outer), 0.0f), 1.0f));
	}


	// How far the shroud of the soft edge has closed at a world pixel: 0 on and inside Inner, 1 on and past
	// Outer, eased between them, with round corners. `bottom_ramp` is the column's ramp at y: the larger of its
	// Bottom_Ramp and Top_Ramp (the shroud mask's alpha). No shroud closes on an open side. fs_shroud.sc computes the same.
	inline float Soft_Edge_Cover(SoftEdge const & edge, float x, float y, float bottom_ramp = 0.0f)
	{
		auto const side = [&edge](int which, float inner, float outer, float at) {
			if ((edge.Open & Side_Bit(which)) != 0) {
				return(0.0f);
			}
			float const span = outer - inner;
			return(span == 0.0f ? (at == inner ? 0.0f : 1.0f) : (at - inner) / span);
		};
		Box const & in = edge.Inner;
		Box const & out = edge.Outer;
		float const tx = std::max(std::max(side(SIDE_LEFT, float(in.X), float(out.X), x), side(SIDE_RIGHT, float(in.X + in.Width), float(out.X + out.Width), x)), 0.0f);
		float const ty = std::max(std::max(std::max(side(SIDE_TOP, float(in.Y), float(out.Y), y), side(SIDE_BOTTOM, float(in.Y + in.Height), float(out.Y + out.Height), y)), bottom_ramp), 0.0f);
		float const t = std::min(std::sqrt(tx * tx + ty * ty), 1.0f);
		return(t * t * (3.0f - 2.0f * t));
	}


	// How far the haze has closed over the land beyond the open sides at a world pixel: 0 up to Outer, 1 on and past
	// Haze, eased between them, with round corners. fs_shroud.sc computes the same.
	inline float Scenery_Haze(SoftEdge const & edge, float x, float y)
	{
		auto const side = [&edge](int which, float from, float to, float at) {
			return((edge.Open & Side_Bit(which)) != 0 && to != from ? (at - from) / (to - from) : 0.0f);
		};
		Box const & out = edge.Outer;
		Box const & end = edge.Haze;
		float const tx = std::max(std::max(side(SIDE_LEFT, float(out.X), float(end.X), x), side(SIDE_RIGHT, float(out.X + out.Width), float(end.X + end.Width), x)), 0.0f);
		float const ty = std::max(std::max(side(SIDE_TOP, float(out.Y), float(end.Y), y), side(SIDE_BOTTOM, float(out.Y + out.Height), float(end.Y + end.Height), y)), 0.0f);
		float const t = std::min(std::sqrt(tx * tx + ty * ty), 1.0f);
		return(t * t * (3.0f - 2.0f * t));
	}


	// The cell a position along one map axis lies in, for cells `cell_size` long. Unlike plain division it is
	// also right left of and above cell 0, where the view of a map smaller than the screen starts.
	inline int Cell_Of(int position, int cell_size)
	{
		int const cell = position / cell_size;
		return((position % cell_size != 0 && position < 0) ? cell - 1 : cell);
	}


	// How many rows of cells, half a cell apart on the screen, a walk over a view takes in. It starts WALK_ROWS_ABOVE
	// rows before the cell in the view's top left corner. High ground and art above its cell are drawn up the screen, so
	// a mountain shows its top in a view that ends above its foot: the walk goes on as far below the view as `rise`, the
	// most pixels any cell of the map reaches above its flat ground, and never less than WALK_ROWS_BELOW rows.
	int const WALK_ROWS_ABOVE = 12;
	int const WALK_ROWS_BELOW = 16;

	inline int Walk_Rows(int view_height, int rise)
	{
		int const half = TILE_H / 2;
		return(view_height / half + WALK_ROWS_ABOVE + std::max(WALK_ROWS_BELOW, (rise + half - 1) / half + 3));
	}


	// The part of `a` that lies inside `b`; a Width or Height of 0 when they do not overlap.
	inline Box Intersect(Box const & a, Box const & b)
	{
		int const x0 = std::max(a.X, b.X);
		int const y0 = std::max(a.Y, b.Y);
		int const x1 = std::min(a.X + a.Width, b.X + b.Width);
		int const y1 = std::min(a.Y + a.Height, b.Y + b.Height);
		Box box;
		box.X = x0;
		box.Y = y0;
		box.Width = std::max(x1 - x0, 0);
		box.Height = std::max(y1 - y0, 0);
		return(box);
	}


	// The smallest box that holds both; an empty box adds nothing.
	inline Box Union(Box const & a, Box const & b)
	{
		if (a.Width <= 0 || a.Height <= 0) {
			return(b);
		}
		if (b.Width <= 0 || b.Height <= 0) {
			return(a);
		}
		Box box;
		box.X = std::min(a.X, b.X);
		box.Y = std::min(a.Y, b.Y);
		box.Width = std::max(a.X + a.Width, b.X + b.Width) - box.X;
		box.Height = std::max(a.Y + a.Height, b.Y + b.Height) - box.Y;
		return(box);
	}


	// A box in absolute world pixels as it lies in a view whose top left shows world pixel (view_pixel_x,
	// view_pixel_y) at (view_x, view_y).
	inline Box To_View(Box const & world, int view_x, int view_y, int view_pixel_x, int view_pixel_y)
	{
		Box box = world;
		box.X = view_x + world.X - view_pixel_x;
		box.Y = view_y + world.Y - view_pixel_y;
		return(box);
	}


	// The view centre limits for a view of the given size. An axis whose Max is below its Min is one the map does
	// not fill. `top_buffer` is how far above the top tips the view may run when the map is taller than the view
	// (0 for none); the sides and the bottom stop on the tips, as in the original game. Where the ring of backdrop
	// cells is not drawn into the valleys of the cell sawtooth (no soft edge), `side_inset` and `bottom_inset` pull
	// those stops in by half a cell, so the view ends on whole cells and the ragged boundary stays off screen.
	inline Limits View_Limits(Box const & play, int view_width, int view_height, int top_buffer, int side_inset = 0, int bottom_inset = 0)
	{
		Box area = play;
		area.X += side_inset;
		area.Width -= 2 * side_inset;
		area.Height -= bottom_inset;
		if (top_buffer > 0 && area.Height + top_buffer > view_height) {
			area.Y -= top_buffer;
			area.Height += top_buffer;
		}
		Limits limits;
		limits.MinX = view_width / 2 + area.X;
		limits.MaxX = limits.MinX + area.Width - view_width;
		limits.MinY = view_height / 2 + area.Y;
		limits.MaxY = limits.MinY + area.Height - view_height;
		return(limits);
	}


	// The view centre limits that keep a view inside `camera` (the soft edge's Outer box). An axis whose Max is
	// below its Min is one the box does not fill; the view then sits on the box's centre, which is also where
	// the limits meet as the view grows to the box's size, so zooming across that size moves nothing.
	inline Limits Camera_Limits(Box const & camera, int view_width, int view_height)
	{
		Limits limits;
		limits.MinX = view_width / 2 + camera.X;
		limits.MaxX = limits.MinX + camera.Width - view_width;
		limits.MinY = view_height / 2 + camera.Y;
		limits.MaxY = limits.MinY + camera.Height - view_height;
		return(limits);
	}


	// Where the low edge of a view `view` long may lie on one axis of a box that starts at `low` and is `extent`
	// long: `want` kept inside the box, or the centred position when the view is longer than the box.
	inline double Clamp_View_Edge(double low, double extent, double view, double want)
	{
		if (view >= extent) {
			return(low - (view - extent) * 0.5);
		}
		return(std::min(std::max(want, low), low + extent - view));
	}
}
