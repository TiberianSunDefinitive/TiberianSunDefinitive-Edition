/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

/*
 * Pure integer layout math and frame-index map for the Pacific Northwest
 * Lions Gate two-lane suspension bridge (tile set 180, wave 8600 part A).
 *
 * Ports modernization/tools/pnw_suspension/layout.py verbatim with no engine
 * headers so tests/suspension can verify every table against suspension_set.json.
 */

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <utility>
#include <vector>

namespace SuspensionMath {

	inline constexpr int TILE_SET = 180;
	inline constexpr int FIRST_TILE = 5100;
	inline constexpr int TILE_COUNT = 12;
	inline constexpr int TILE_ROOM = 24;

	// Twin piece index in set 102 (NarrowBridgeSet), or -1 for outer cable anchorage blocks.
	inline constexpr int TWINS[TILE_COUNT] = { 0, 1, 2, 3, 4, 5, 2, 5, -1, -1, -1, -1 };

	enum TilePiece {
		TILE_END_WEST = 0,
		TILE_END_EAST = 1,
		TILE_PIER_EW = 2,
		TILE_END_NORTH = 3,
		TILE_END_SOUTH = 4,
		TILE_PIER_NS = 5,
		TILE_PIER_WATER_EW = 6,
		TILE_PIER_WATER_NS = 7,
		TILE_BLOCKS_WEST = 8,
		TILE_BLOCKS_EAST = 9,
		TILE_BLOCKS_NORTH = 10,
		TILE_BLOCKS_SOUTH = 11
	};

	// Span and cable constants (1x screen rows; road deck is 48 rows above ground).
	inline constexpr int SHORTEST = 12;
	inline constexpr int LONGEST = 30;
	inline constexpr int RANDOM_LONGEST = 16;
	inline constexpr int SIDE_LEAST = 3;
	inline constexpr int SADDLE_ROWS = 126;
	inline constexpr int CROWN_ROWS = 4;
	inline constexpr int LOW_ROWS = 8;
	inline constexpr int BENT_ROWS = 9;
	inline constexpr int DIVE_ROWS = 8;
	inline constexpr int STEEPEST = 40;
	inline constexpr int DECK_ROWS = 48;
	inline constexpr int TOP_ROWS = DECK_ROWS + SADDLE_ROWS + CROWN_ROWS;	// 178

	// Across-bridge cable positions in cells (T: lanes 0..1 and 1..2; 2.25 apart = 54 cols, 27 rows).
	inline constexpr double LINE_NEAR_T = 2.125;
	inline constexpr double LINE_FAR_T = -0.125;
	inline constexpr double ANCHOR_STAY_CELLS = 2.66;

	// Engine walks, outline gate, and render rectangle margins (1x pixels / cell steps).
	inline constexpr int COVER_ROWS = (TOP_ROWS + 11) / 12;					// 15
	inline constexpr int WALK_LEFT = 7;
	inline constexpr int WALK_UP = 4;
	inline constexpr int RECT_SIDE = 290;
	inline constexpr int RECT_UP = 230;
	inline constexpr int RECT_DOWN = 200;

	// Sun shadow thin slab specification (lanes 0..2, omitting far across2).
	inline constexpr int SLAB_FIRST_T = 0;
	inline constexpr int SLAB_END_T = 2;
	inline constexpr int SLAB_THICK_LEPTONS = 70;

	// Random map generator layout limits.
	inline constexpr int GAP_MIN = SHORTEST;								// 12
	inline constexpr int GAP_MAX = 30;
	inline constexpr int SIDE_MIN = SIDE_LEAST;								// 3
	inline constexpr int SIDE_MAX = 6;

	// Depth ground lines relative to the deck row cell centre (layout.py GROUND).
	inline constexpr int GROUND_NEAR = 8;
	inline constexpr int GROUND_FAR = -20;
	// Explicit stacking offsets for GPU depth ordering against SUSPBR/SUSPDK and vehicles:
	inline constexpr int GROUND_FAR_LEG = -26;		// Far legs, bents, lamp posts: strictly behind far rail/asphalt.
	// Keep a full depth step between the overhead steel and the front pillar after rounding.
	inline constexpr int GROUND_HEAD = GROUND_NEAR - 4;
	inline constexpr int GROUND_UNDER_BRACE = 2;	// Under-deck X-bracing (deck holdout): above ground, behind near leg.
	inline constexpr int GROUND_RAIL = GROUND_NEAR - 3;	// Near rail (Draw_Late): over near-lane vehicles, behind near leg.

	// Sprite dimensions & anchor (SUSPTW.PNW.TC32).
	inline constexpr int CANVAS_W = 352;
	inline constexpr int CANVAS_H = 432;
	inline constexpr int MIDDLE_X = 112;
	inline constexpr int MIDDLE_Y = 234;
	inline constexpr int DRAW_CENTER_SHIFT_X = CANVAS_W / 2 - MIDDLE_X;		// +64
	inline constexpr int DRAW_CENTER_SHIFT_Y = CANVAS_H / 2 - MIDDLE_Y;		// -18

	inline constexpr int DECK_FRAMES = 18;									// SUSPDK: 18 road + 18 shadow = 36
	inline constexpr int WRECK_FRAMES = 68;									// SUSPWK: matches NHWRCK order
	inline constexpr int TW_FRAMES = 536;									// SUSPTW: 2 * 199 + 138
	inline constexpr int AXIS_STRIDE = 199;
	inline constexpr int SHARED_BASE = 2 * AXIS_STRIDE;						// 398

	inline constexpr int TORN_COUNT = 4;
	inline constexpr int TORN_HEIGHTS[TORN_COUNT] = { 8, 20, 42, 75 };

	// Exact Python floor division and modulo (negative dividends round toward -inf).
	inline constexpr int Floor_Div(int a, int b)
	{
		int q = a / b;
		int r = a % b;
		if (r != 0 && ((r < 0) != (b < 0))) {
			q--;
		}
		return q;
	}

	inline constexpr int Floor_Mod(int a, int b)
	{
		int r = a % b;
		if (r != 0 && ((r < 0) != (b < 0))) {
			r += b;
		}
		return r;
	}

	inline constexpr int Ceil_Div_NonNeg(int a, int b)
	{
		return (a + b - 1) / b;
	}

	inline constexpr int Tower_Height(int /*n*/)
	{
		return SADDLE_ROWS;
	}

	enum class PostKind : unsigned char {
		PLAIN = 0,
		BENT = 1,
		TOWER = 2
	};

	struct Post {
		PostKind Kind = PostKind::PLAIN;
		int Height = 0;		// Saddle height (126) for TOWER, 9 for BENT, 0 for PLAIN.
	};

	enum class SpanKind : unsigned char {
		PLAIN = 0,
		SIDE = 1,
		MAIN = 2
	};

	struct SpanPlan {
		SpanKind Kind = SpanKind::PLAIN;
		int Cells = 0;
		std::vector<int> Heights;		// Length Cells + 2 (anchor, cell centres, anchor).
		std::vector<int> Links;			// Length Cells + 1 (climbs between consecutive posts).
		std::vector<int> Hangers;		// Deck cell indices k in [0, Cells) that carry a hanger.
	};

	enum class EndKind : unsigned char {
		NONE = 0,
		STAY = 1,
		ANCHOR = 2
	};

	struct CrossingPlan {
		std::vector<SpanPlan> Spans;
		std::vector<Post> Posts;
		EndKind Ends[2] = { EndKind::NONE, EndKind::NONE };
	};

	inline std::vector<bool> Hangs(std::vector<int> const & spans)
	{
		int const count = static_cast<int>(spans.size());
		auto const ok = [&](int j) {
			return j < 0 || j >= count || spans[j] >= SIDE_LEAST;
		};
		std::vector<bool> out(spans.size(), false);
		for (int j = 0; j < count; j++) {
			int const n = spans[j];
			out[j] = (n >= SHORTEST && n <= LONGEST && ok(j - 1) && ok(j + 1));
		}
		return out;
	}

	inline std::vector<Post> Anchors(std::vector<int> const & spans)
	{
		int const count = static_cast<int>(spans.size());
		std::vector<bool> const hung = Hangs(spans);
		std::vector<Post> out(static_cast<size_t>(count + 1));
		for (int i = 0; i <= count; i++) {
			int best = 0;
			bool has_tower = false;
			if (i - 1 >= 0 && hung[i - 1]) {
				best = std::max(best, Tower_Height(spans[i - 1]));
				has_tower = true;
			}
			if (i < count && hung[i]) {
				best = std::max(best, Tower_Height(spans[i]));
				has_tower = true;
			}
			if (has_tower) {
				out[i] = { PostKind::TOWER, best };
			}
		}
		for (int j = 0; j < count; j++) {
			if (hung[j]) {
				continue;
			}
			if (out[j].Kind == PostKind::TOWER && out[j + 1].Kind == PostKind::PLAIN) {
				out[j + 1] = { PostKind::BENT, BENT_ROWS };
			}
			if (out[j + 1].Kind == PostKind::TOWER && out[j].Kind == PostKind::PLAIN) {
				out[j] = { PostKind::BENT, BENT_ROWS };
			}
		}
		return out;
	}

	inline std::vector<int> Links(int total, int hops, int bend)
	{
		std::vector<int> out(static_cast<size_t>(hops), 0);
		std::vector<int> rest(static_cast<size_t>(hops), 0);
		std::vector<int> order(static_cast<size_t>(hops), 0);
		int const den = 128 * hops;
		int sum = 0;
		for (int j = 0; j < hops; j++) {
			int const num = 2 * total * 64 + bend * (2 * j + 1 - hops) * hops;
			out[j] = Floor_Div(num, den);
			rest[j] = Floor_Mod(num, den);
			order[j] = j;
			sum += out[j];
		}
		std::sort(order.begin(), order.end(), [&](int a, int b) {
			if (rest[a] != rest[b]) {
				return rest[a] > rest[b];
			}
			return a > b;
		});
		int const need = total - sum;
		for (int i = 0; i < need && i < hops; i++) {
			out[order[i]] += 1;
		}
		return out;
	}

	inline bool Fits(int z0, std::vector<int> const & d, int low)
	{
		int z = z0;
		int const count = static_cast<int>(d.size());
		for (int i = 0; i < count; i++) {
			int const q = d[i];
			if (std::abs(q) > STEEPEST) {
				return false;
			}
			if (i < count - 1) {
				z += q;
				if (z < low) {
					return false;
				}
			}
		}
		return true;
	}

	struct CableResult {
		std::vector<int> Heights;
		std::vector<int> LinkClimbs;
		int Bend = 0;
	};

	inline CableResult Cable(int n, int z0, int z1, int bend = -1)
	{
		int const hops = n + 1;
		int chosen = bend;
		if (chosen < 0) {
			chosen = 1024;
			while (chosen > 0 && !Fits(z0, Links(z1 - z0, hops, chosen), LOW_ROWS)) {
				chosen--;
			}
		}
		CableResult res;
		res.Bend = chosen;
		res.LinkClimbs = Links(z1 - z0, hops, chosen);
		res.Heights.reserve(static_cast<size_t>(hops + 1));
		int z = z0;
		res.Heights.push_back(z);
		for (int q : res.LinkClimbs) {
			z += q;
			res.Heights.push_back(z);
		}
		return res;
	}

	inline bool Build_Crossing(std::vector<int> const & spans, CrossingPlan & out)
	{
		out = CrossingPlan{};
		if (spans.empty()) {
			return false;
		}
		std::vector<bool> const hung = Hangs(spans);
		bool any_hung = false;
		for (bool h : hung) {
			any_hung = any_hung || h;
		}
		if (!any_hung) {
			return false;
		}
		int const count = static_cast<int>(spans.size());
		out.Posts = Anchors(spans);
		out.Spans.resize(static_cast<size_t>(count));
		std::vector<int> bends(static_cast<size_t>(count), -1);

		for (int j = 0; j < count; j++) {
			if (!hung[j]) {
				continue;
			}
			CableResult const cr = Cable(spans[j], out.Posts[j].Height, out.Posts[j + 1].Height, -1);
			SpanPlan & sp = out.Spans[j];
			sp.Kind = SpanKind::MAIN;
			sp.Cells = spans[j];
			sp.Heights = cr.Heights;
			sp.Links = cr.LinkClimbs;
			sp.Hangers.reserve(static_cast<size_t>(sp.Cells));
			for (int k = 0; k < sp.Cells; k++) {
				sp.Hangers.push_back(k);
			}
			bends[j] = cr.Bend;
		}

		for (int j = 0; j < count; j++) {
			if (hung[j]) {
				continue;
			}
			SpanPlan & sp = out.Spans[j];
			sp.Cells = spans[j];
			Post const & a = out.Posts[j];
			Post const & b = out.Posts[j + 1];
			if (a.Kind != PostKind::TOWER && b.Kind != PostKind::TOWER) {
				sp.Kind = SpanKind::PLAIN;
				continue;
			}
			int bend = 1024;
			bool has_bend = false;
			if (j - 1 >= 0 && bends[j - 1] >= 0) {
				bend = has_bend ? std::min(bend, bends[j - 1]) : bends[j - 1];
				has_bend = true;
			}
			if (j + 1 < count && bends[j + 1] >= 0) {
				bend = has_bend ? std::min(bend, bends[j + 1]) : bends[j + 1];
				has_bend = true;
			}
			if (!has_bend) {
				bend = 0;
			}
			if (a.Kind != b.Kind) {
				int const target = std::min(DIVE_ROWS, std::abs(b.Height - a.Height) / (sp.Cells + 1));
				while (bend > 0) {
					std::vector<int> const d = Links(b.Height - a.Height, sp.Cells + 1, bend);
					int min_abs = std::abs(d[0]);
					for (int q : d) {
						min_abs = std::min(min_abs, std::abs(q));
					}
					if (min_abs >= target) {
						break;
					}
					bend--;
				}
			}
			CableResult const cr = Cable(sp.Cells, a.Height, b.Height, bend);
			sp.Kind = SpanKind::SIDE;
			sp.Heights = cr.Heights;
			sp.Links = cr.LinkClimbs;
			for (int k = 0; k < sp.Cells; k++) {
				if (sp.Heights[k + 1] >= LOW_ROWS) {
					sp.Hangers.push_back(k);
				}
			}
		}

		for (int end = 0; end < 2; end++) {
			Post const & p = (end == 0) ? out.Posts.front() : out.Posts.back();
			out.Ends[end] = (p.Kind == PostKind::TOWER) ? EndKind::STAY : (p.Kind == PostKind::BENT) ? EndKind::ANCHOR : EndKind::NONE;
		}
		return true;
	}

	// How near a pixel sits at screen row `row` relative to the cell centre (larger = nearer).
	inline double Nearness(bool is_deck, bool is_far, bool is_far_under, int row)
	{
		if (is_deck) {
			return static_cast<double>(row + DECK_ROWS);
		}
		int const g = (is_far || is_far_under) ? GROUND_FAR : GROUND_NEAR;
		int const base = (is_far && !is_far_under) ? DECK_ROWS : 0;
		return static_cast<double>(g) + static_cast<double>(g - base - row) / 3.0;
	}

	// Rows the tower stands above cell (u, T) relative to its anchor cell (0, 1).
	inline constexpr int Tower_Rises(int u, int t)
	{
		return (u == 0 && t >= -1 && t <= 2) ? TOP_ROWS : 0;
	}

	// Aircraft clearance heights: (u_cell along crossing where 0 = first deck cell, -1 = first anchor; rows above valley).
	inline std::vector<std::pair<int, int>> Air_Tops(CrossingPlan const & plan)
	{
		std::vector<std::pair<int, int>> out;
		int u = 0;
		int const post_count = static_cast<int>(plan.Posts.size());
		int const span_count = static_cast<int>(plan.Spans.size());
		for (int i = 0; i < post_count; i++) {
			Post const & p = plan.Posts[i];
			int const post_add = (p.Kind == PostKind::TOWER) ? (p.Height + CROWN_ROWS)
				: (p.Kind == PostKind::BENT) ? BENT_ROWS : 0;
			out.emplace_back(u - 1, DECK_ROWS + post_add);
			if (i < span_count) {
				SpanPlan const & s = plan.Spans[i];
				bool const has_heights = static_cast<int>(s.Heights.size()) >= s.Cells + 2;
				for (int k = 0; k < s.Cells; k++) {
					int const z0 = has_heights ? s.Heights[k] : 0;
					int const z1 = has_heights ? s.Heights[k + 1] : 0;
					int const z2 = has_heights ? s.Heights[k + 2] : 0;
					int const top = std::max(Ceil_Div_NonNeg(z0 + z1, 2), std::max(z1, Ceil_Div_NonNeg(z1 + z2, 2)));
					out.emplace_back(u + k, DECK_ROWS + top);
				}
				u += s.Cells + 1;
			}
		}
		int const last_anchor = u - 1;
		for (int end = 0; end < 2; end++) {
			if (plan.Ends[end] != EndKind::STAY) {
				continue;
			}
			int const at = (end == 0) ? -1 : last_anchor;
			int const way = (end == 0) ? -1 : 1;
			int const h = (end == 0) ? plan.Posts.front().Height : plan.Posts.back().Height;
			for (int j = 1; j <= 3; j++) {
				double const val = static_cast<double>(h) - static_cast<double>(h - 6) * (static_cast<double>(j) - 0.5) / ANCHOR_STAY_CELLS;
				out.emplace_back(at + way * j, DECK_ROWS + static_cast<int>(val) + 1);
			}
		}
		std::sort(out.begin(), out.end());
		return out;
	}

	// Engine's own thin/thick deck shadow share at T = t far from EW span ends (mirrors layout.py slab_shade).
	inline double Slab_Shade(double t, double first, double thick, double tan_val = 1.8, double soft = 0.15, double across = 0.967)
	{
		double total = 0.0;
		double const top = static_cast<double>(DECK_ROWS) / 12.0 * 104.0;
		double const a = (top - thick) * tan_val * (1.0 - soft) / 256.0;
		double const b = top * tan_val * (1.0 + soft) / 256.0;
		for (int i = 0; i < 4; i++) {
			double const q = t + across * (a + (b - a) * (static_cast<double>(i) + 0.5) / 4.0);
			total += std::clamp(0.5 + 4.0 * std::min(q - first, 2.0 - q), 0.0, 1.0) * 0.25;
		}
		return total;
	}

	// Random layout chooser: returns -1 (keep classic), 0 (1 span, bank towers), or 2 (2 pier towers at out_p0, out_p1).
	template <typename StandsFn>
	inline int Random_Layout(int gap, StandsFn const & stands, int & out_p0, int & out_p1)
	{
		out_p0 = -1;
		out_p1 = -1;
		if (gap < GAP_MIN || gap > GAP_MAX) {
			return -1;
		}
		if (gap <= RANDOM_LONGEST) {
			return 0;
		}
		bool found = false;
		int best_cost = 0;
		int best_a = 0;
		for (int a = SIDE_MIN; a <= SIDE_MAX; a++) {
			for (int b = SIDE_MIN; b <= SIDE_MAX; b++) {
				int const n = gap - a - b - 2;
				if (n < SHORTEST || n > RANDOM_LONGEST) {
					continue;
				}
				int const p0 = a + 1;
				int const p1 = a + n + 2;
				if (!stands(p0) || !stands(p1)) {
					continue;
				}
				int const cost = 4 * std::abs(a - b) + Floor_Div(2 * std::abs(9 * n - 5 * gap), 9);
				if (!found || cost < best_cost || (cost == best_cost && a < best_a)) {
					found = true;
					best_cost = cost;
					best_a = a;
					out_p0 = p0;
					out_p1 = p1;
				}
			}
		}
		return found ? 2 : -1;
	}

	// ---------------------------------------------------------------- SUSPTW frame indices (0..535)

	inline constexpr int Axis_Base(bool is_east_west)
	{
		return is_east_west ? 0 : AXIS_STRIDE;
	}

	inline constexpr int Frame_Leg_Near(bool ew) { return Axis_Base(ew) + 0; }
	inline constexpr int Frame_Leg_Near_Bank(bool ew) { return Axis_Base(ew) + 1; }
	inline constexpr int Frame_Leg_Far(bool ew) { return Axis_Base(ew) + 2; }
	inline constexpr int Frame_Leg_Far_Bank(bool ew) { return Axis_Base(ew) + 3; }
	inline constexpr int Frame_Head(bool ew) { return Axis_Base(ew) + 4; }
	inline constexpr int Frame_Shadow(bool ew) { return Axis_Base(ew) + 5; }
	inline constexpr int Frame_Shadow_Road(bool ew) { return Axis_Base(ew) + 6; }
	inline constexpr int Frame_Stay(bool ew, bool is_first, bool is_near)
	{
		return Axis_Base(ew) + 7 + (is_first ? 0 : 2) + (is_near ? 0 : 1);
	}
	inline constexpr int Frame_Tower_In_Water(bool ew) { return Axis_Base(ew) + 11; }
	inline constexpr int Frame_Leg_Far_Under(bool ew) { return Axis_Base(ew) + 12; }
	inline constexpr int Frame_Bent(bool ew, bool is_near) { return Axis_Base(ew) + (is_near ? 13 : 16); }
	inline constexpr int Frame_Bent_Cable(bool ew, bool is_first, bool is_near)
	{
		return Axis_Base(ew) + (is_near ? 14 : 17) + (is_first ? 0 : 1);
	}
	inline constexpr int Frame_Rail(bool ew, int variant) { return Axis_Base(ew) + 19 + (variant & 3); }
	inline constexpr int Frame_Rail_Hurt(bool ew, int variant) { return Axis_Base(ew) + 23 + (variant & 1); }
	inline constexpr int Frame_Rail_Torn(bool ew, bool is_first) { return Axis_Base(ew) + (is_first ? 25 : 26); }
	inline constexpr int Frame_Edge_In_Water(bool ew) { return Axis_Base(ew) + 27; }
	inline constexpr int Frame_Lamp_Post(bool ew, bool is_near) { return Axis_Base(ew) + (is_near ? 28 : 29); }
	inline constexpr int Frame_Link(bool ew, int slope)
	{
		int const d = (slope < -STEEPEST) ? -STEEPEST : (slope > STEEPEST) ? STEEPEST : slope;
		return Axis_Base(ew) + 30 + 2 * (d + STEEPEST);
	}
	inline constexpr int Frame_Link_Shadow(bool ew, int slope)
	{
		int const d = (slope < -STEEPEST) ? -STEEPEST : (slope > STEEPEST) ? STEEPEST : slope;
		return Axis_Base(ew) + 31 + 2 * (d + STEEPEST);
	}
	// slot: 0 = tilt_-2, 1 = tilt_-1, 2 = tilt_1, 3 = tilt_2
	inline constexpr int Frame_Tilt(bool ew, int slot) { return Axis_Base(ew) + 192 + (slot & 3); }
	inline constexpr int Frame_Sunk(bool ew, int variant) { return Axis_Base(ew) + 196 + (variant % 3); }

	inline constexpr int Frame_Hanger(int height)
	{
		int const h = (height < LOW_ROWS) ? LOW_ROWS : (height > SADDLE_ROWS) ? SADDLE_ROWS : height;
		return SHARED_BASE + (h - LOW_ROWS);
	}
	inline constexpr int Nearest_Torn_Index(int height)
	{
		int best = 0;
		int best_d = (height >= TORN_HEIGHTS[0]) ? (height - TORN_HEIGHTS[0]) : (TORN_HEIGHTS[0] - height);
		for (int i = 1; i < TORN_COUNT; i++) {
			int const d = (height >= TORN_HEIGHTS[i]) ? (height - TORN_HEIGHTS[i]) : (TORN_HEIGHTS[i] - height);
			if (d < best_d) {
				best_d = d;
				best = i;
			}
		}
		return best;
	}
	inline constexpr int Frame_Hanger_Torn(int height, int variant)
	{
		return SHARED_BASE + (SADDLE_ROWS - LOW_ROWS + 1) + Nearest_Torn_Index(height) * 3 + (variant % 3);
	}
	inline constexpr int Frame_Lamp_Lit(void) { return SHARED_BASE + 131; }		// 529
	inline constexpr int Frame_Lamp_Weak(void) { return SHARED_BASE + 132; }	// 530
	inline constexpr int Frame_Lamp_Out(void) { return SHARED_BASE + 133; }		// 531
	inline constexpr int Frame_Moss(int variant) { return SHARED_BASE + 134 + (variant & 3); }	// 532..535

	// 0 = out, 1 = weak, 2 = lit (matches show_lions_gate.py).
	inline constexpr int Lamp_State(int k, bool is_near)
	{
		int const hv = Floor_Mod(k * 73 + (is_near ? 11 : 31), 20);
		return (hv < 4) ? 0 : (hv < 9) ? 1 : 2;
	}

	// Three quarters of a cell separates the lamp head from the hanger bulb
	// in either projection. The post, its flare and the pool share this offset.
	inline constexpr double LAMP_HEAD_DU = -0.75;
	// Measured emissive centroid offsets across the deck and above the valley (SUSPTW).
	inline constexpr double LAMP_HEAD_DT_NEAR = 0.205;
	inline constexpr double LAMP_HEAD_DT_FAR = -1.22;
	inline constexpr double LAMP_HEAD_ROWS = DECK_ROWS + 30.84;
	inline constexpr double LAMP_POOL_DT_NEAR = 0.08;				// near driving lane under lamp arm
	inline constexpr double LAMP_POOL_DT_FAR = -1.08;				// far driving lane under lamp arm
	inline constexpr double BRIDGE_CENTER_DT = -0.50;
	inline constexpr double NECKLACE_DT_NEAR = LINE_NEAR_T - 1.5;	// +0.625
	inline constexpr double NECKLACE_DT_FAR = LINE_FAR_T - 1.5;		// -1.625

	inline constexpr bool Is_Lamp_Post_Slot(int global_u, int total_u, bool is_near)
	{
		return global_u >= 2 && global_u < total_u - 1 && ((global_u - 2) % 4) == 0 && ((((global_u / 4) & 1) == 1) == is_near);
	}

	inline bool Lamp_Post_Clear_Of_Anchor(int global_u, int anchor_u)
	{
		return std::abs(static_cast<double>(global_u - anchor_u) + LAMP_HEAD_DU) > 0.8;
	}

	inline constexpr bool Is_Shadow_Frame(int frame)
	{
		if (frame < 0 || frame >= SHARED_BASE) {
			return false;
		}
		int const local = frame % AXIS_STRIDE;
		if (local == 5 || local == 6) {
			return true;
		}
		return local >= 31 && local <= 191 && (local & 1) == 1;
	}

}	// namespace SuspensionMath
