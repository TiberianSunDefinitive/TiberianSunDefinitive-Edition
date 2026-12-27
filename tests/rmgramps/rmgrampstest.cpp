/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Proofs and unit checks for the curved ramp tables (rmgramps_tables.h), placement and symmetry
// helpers (rmgramps.h), half-cliff swap integration (rmghalfcliff.h) and fixed set slot (halfcliff.h).

#include "halfcliff.h"
#include "rampcorners.h"
#include "rmghalfcliff.h"
#include "rmgramps.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <queue>
#include <set>
#include <utility>
#include <vector>

using namespace RMGRamps;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-74s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

struct XorRng
{
	std::uint32_t State = 20261224u;
	int operator()(int lo, int hi)
	{
		State ^= State << 13;
		State ^= State >> 17;
		State ^= State << 5;
		return lo + static_cast<int>(State % static_cast<std::uint32_t>(hi - lo + 1));
	}
};

struct WorldCell
{
	int Height = 0;
	int Ramp = 0;
	bool Rock = false;
	bool IsLane = false;
	bool InPiece = false;
};

constexpr int DX8[8] = { -1, 0, 1, -1, 1, -1, 0, 1 };
constexpr int DY8[8] = { -1, -1, -1, 0, 0, 1, 1, 1 };
constexpr int DX4[4] = { 1, -1, 0, 0 };
constexpr int DY4[4] = { 0, 0, 1, -1 };

// Final cliff ground after Build_All_Cliffs around a piece (local coordinates).
bool Is_Final_High(PieceInfo const & p, int x, int y)
{
	int const v = (p.HighAxis == AXIS_X) ? x : y;
	if (p.Side == SIDE_S || p.Side == SIDE_E) {
		return v <= p.HighLast + 1;
	}
	return v >= p.HighLast - 1;
}

std::map<std::pair<int, int>, WorldCell> Build_World(PieceInfo const & p, int margin)
{
	std::map<std::pair<int, int>, WorldCell> world;
	int const levels = Piece_Levels(Piece_Index(p.Shape, p.Side, p.Mirrored));
	int const out_dx = ANCHOR_DX[p.Side];
	int const out_dy = ANCHOR_DY[p.Side];
	bool const front = (p.Side == SIDE_S || p.Side == SIDE_E);

	for (int y = -margin; y < p.Down + margin; y++) {
		for (int x = -margin; x < p.Across + margin; x++) {
			bool const hi = Is_Final_High(p, x, y);
			bool rock = false;
			if (hi && !Is_Final_High(p, x + out_dx, y + out_dy)) {
				rock = true;
			} else if (!hi && front && Is_Final_High(p, x - out_dx, y - out_dy)) {
				rock = true;
			}
			world[{x, y}] = WorldCell{hi ? levels : 0, 0, rock, false, false};
		}
	}
	for (int i = 0; i < static_cast<int>(p.CellCount); i++) {
		CellEntry const & e = CELLS[p.CellFirst + i];
		world[{e.X, e.Y}] = WorldCell{e.Height, e.Ramp, e.Lane == 0, e.Lane != 0, true};
	}
	return world;
}

std::set<std::pair<int, int>> Compute_Shut(PieceInfo const & p, std::map<std::pair<int, int>, WorldCell> const & world)
{
	static constexpr int BACK4[6][2] = { {0, -1}, {-1, 0}, {2, 2}, {1, 1}, {-1, 1}, {1, -1} };
	int const levels = Piece_Levels(Piece_Index(p.Shape, p.Side, p.Mirrored));
	std::set<std::pair<int, int>> shut;
	for (auto const & [pt, w] : world) {
		if (w.Rock) {
			shut.insert(pt);
			continue;
		}
		if (w.IsLane) {
			// Land 12 (LAND_ROAD) is exempt from CliffBackImpassability=2.
			continue;
		}
		bool closed = false;
		for (auto const & off : BACK4) {
			auto it = world.find({pt.first + off[0], pt.second + off[1]});
			if (it == world.end()) continue;
			if (it->second.Height >= w.Height + 4) {
				closed = true;
				break;
			}
			if (w.Ramp == 0 && levels == 2 && !(off[0] == 2 && off[1] == 2)
				&& it->second.Rock && it->second.Height >= w.Height + 2) {
				closed = true;
				break;
			}
		}
		if (closed) {
			shut.insert(pt);
		}
	}
	return shut;
}

// Vertex-disjoint max flow via unit node-splitting and BFS augmenting paths.
int Max_Vertex_Flow(
	std::vector<std::pair<int, int>> const & nodes,
	std::map<std::pair<int, int>, WorldCell> const & world,
	std::set<std::pair<int, int>> const & src,
	std::set<std::pair<int, int>> const & dst,
	bool allow_diag,
	int cap_limit = 9)
{
	int const n = static_cast<int>(nodes.size());
	std::map<std::pair<int, int>, int> id_of;
	for (int i = 0; i < n; i++) {
		id_of[nodes[i]] = i;
	}
	int const S = 2 * n;
	int const T = 2 * n + 1;
	int const V = 2 * n + 2;

	struct Edge { int To; int Rev; int Cap; };
	std::vector<std::vector<Edge>> g(V);
	auto add_edge = [&](int u, int v, int c) {
		g[u].push_back(Edge{v, static_cast<int>(g[v].size()), c});
		g[v].push_back(Edge{u, static_cast<int>(g[u].size()) - 1, 0});
	};

	for (int i = 0; i < n; i++) {
		auto const pt = nodes[i];
		auto const & wc = world.at(pt);
		add_edge(2 * i, 2 * i + 1, 1);
		if (src.count(pt)) add_edge(S, 2 * i, 1);
		if (dst.count(pt)) add_edge(2 * i + 1, T, 1);
		int const dirs = allow_diag ? 8 : 4;
		for (int d = 0; d < dirs; d++) {
			int const nx = pt.first + (allow_diag ? DX8[d] : DX4[d]);
			int const ny = pt.second + (allow_diag ? DY8[d] : DY4[d]);
			auto it = id_of.find({nx, ny});
			if (it == id_of.end()) continue;
			auto const & nw = world.at({nx, ny});
			if (Can_Reach(wc.Height, wc.Ramp, nw.Height, nw.Ramp)) {
				add_edge(2 * i + 1, 2 * it->second, 1);
			}
		}
	}

	int flow = 0;
	std::vector<int> prev_v(V), prev_e(V);
	while (flow < cap_limit) {
		std::fill(prev_v.begin(), prev_v.end(), -1);
		std::queue<int> q;
		prev_v[S] = S;
		q.push(S);
		while (!q.empty() && prev_v[T] == -1) {
			int const u = q.front();
			q.pop();
			for (int ei = 0; ei < static_cast<int>(g[u].size()); ei++) {
				Edge const & e = g[u][ei];
				if (e.Cap > 0 && prev_v[e.To] == -1) {
					prev_v[e.To] = u;
					prev_e[e.To] = ei;
					q.push(e.To);
				}
			}
		}
		if (prev_v[T] == -1) break;
		for (int v = T; v != S; v = prev_v[v]) {
			int const u = prev_v[v];
			int const ei = prev_e[v];
			g[u][ei].Cap -= 1;
			g[v][g[u][ei].Rev].Cap += 1;
		}
		flow++;
	}
	return flow;
}

template <typename StartPred, typename GoalPred>
bool Push_Block3(std::set<std::pair<int, int>> const & open_cells, StartPred && is_start, GoalPred && is_goal)
{
	std::set<std::pair<int, int>> fine;
	for (auto const & pt : open_cells) {
		bool ok = true;
		for (int dy = 0; dy < 3 && ok; dy++) {
			for (int dx = 0; dx < 3 && ok; dx++) {
				ok = open_cells.count({pt.first + dx, pt.second + dy}) != 0;
			}
		}
		if (ok) fine.insert(pt);
	}
	std::set<std::pair<int, int>> seen;
	std::vector<std::pair<int, int>> stack;
	for (auto const & pt : fine) {
		bool ok = true;
		for (int dy = 0; dy < 3 && ok; dy++) {
			for (int dx = 0; dx < 3 && ok; dx++) {
				ok = is_start(pt.first + dx, pt.second + dy);
			}
		}
		if (ok) {
			seen.insert(pt);
			stack.push_back(pt);
		}
	}
	while (!stack.empty()) {
		auto const pt = stack.back();
		stack.pop_back();
		bool goal = true;
		for (int dy = 0; dy < 3 && goal; dy++) {
			for (int dx = 0; dx < 3 && goal; dx++) {
				goal = is_goal(pt.first + dx, pt.second + dy);
			}
		}
		if (goal) return true;
		for (int d = 0; d < 4; d++) {
			std::pair<int, int> const q{pt.first + DX4[d], pt.second + DY4[d]};
			if (fine.count(q) && seen.insert(q).second) {
				stack.push_back(q);
			}
		}
	}
	return false;
}

} // namespace

int main()
{
	// 1. Constants & table integrity.
	Check(SET_NUMBER == 128 && FIRST_TILE == 2700 && ROOM == 200, "set 128 occupies tiles 2700..2899");
	Check(HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CURVED_RAMPS].Set == SET_NUMBER
		&& HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CURVED_RAMPS].FirstTile == FIRST_TILE
		&& HalfCliff::FURTHER_SETS[HalfCliff::FURTHER_CURVED_RAMPS].Room == ROOM, "halfcliff.h matches rmgramps_tables.h");
	Check(SHAPE_COUNT == 10 && EARTH_SHAPE_COUNT == 6 && PIECE_COUNT == 80 && EARTH_PIECE_COUNT == 48, "6 earth + 4 road shapes, 48 + 32 pieces");
	Check(ANCHOR_DX[SIDE_S] == 0 && ANCHOR_DY[SIDE_S] == 1 && ANCHOR_DX[SIDE_E] == 1 && ANCHOR_DY[SIDE_E] == 0
		&& ANCHOR_DX[SIDE_N] == 0 && ANCHOR_DY[SIDE_N] == -1 && ANCHOR_DX[SIDE_W] == -1 && ANCHOR_DY[SIDE_W] == 0,
		"anchor_from_height_edge shifts one cell toward low ground");

	bool table_ok = true;
	bool corners_ok = true;
	bool ends_ok = true;
	bool foot_walk_ok = true;
	bool flow_ok = true;
	bool block3_ok = true;
	bool no_pocket_ok = true;
	bool no_leak_ok = true;
	bool no_bad_step_ok = true;

	for (int pi = 0; pi < PIECE_COUNT; pi++) {
		PieceInfo const & p = PIECES[pi];
		ShapeInfo const & sh = SHAPES[p.Shape];
		int const expect_idx = Piece_Index(p.Shape, p.Side, p.Mirrored);
		table_ok = table_ok && (pi == expect_idx) && (p.Tile == FIRST_TILE + pi)
			&& (p.FootCount == sh.LaneWidth) && (p.TopCount == sh.LaneWidth);
		if (p.CellFirst + p.CellCount > TOTAL_CELLS) {
			table_ok = false;
			continue;
		}

		// Sub sorting, land/lane consistency, and RampCorners agreement.
		std::map<std::pair<int, int>, int> corner_heights;
		std::set<std::pair<int, int>> lane_set;
		std::set<std::pair<int, int>> apron_set;
		int prev_sub = -1;
		for (int i = 0; i < static_cast<int>(p.CellCount); i++) {
			CellEntry const & e = CELLS[p.CellFirst + i];
			table_ok = table_ok && (e.Sub > prev_sub) && (e.Sub == e.Y * p.Across + e.X)
				&& (e.Land == LAND_TRACK || e.Land == LAND_ROCK)
				&& ((e.Lane == 0) == (e.Land == LAND_ROCK))
				&& (e.Ramp <= 12)
				&& (Find_Cell(pi, e.Sub) == &e)
				&& (Is_Bank_Cell(pi, e.Sub) == (e.Lane == 0))
				&& (Is_Lane_Cell(pi, e.Sub) == (e.Lane != 0))
				&& (Is_Half_Bank_Cell(pi, e.Sub) == (e.Lane == 0 && sh.Levels == 2));
			prev_sub = e.Sub;

			if (e.Lane != 0) {
				if (e.Lane == 2) {
					apron_set.insert({e.X, e.Y});
				} else {
					lane_set.insert({e.X, e.Y});
				}
				for (int k = 0; k < 4; k++) {
					int const want = e.Height + static_cast<int>(RampCorners::Levels[e.Ramp][k]);
					corners_ok = corners_ok && (e.Corners[k] == want);
				}
				std::pair<int, int> const pts[4] = {
					{e.X, e.Y}, {e.X + 1, e.Y}, {e.X + 1, e.Y + 1}, {e.X, e.Y + 1}
				};
				for (int k = 0; k < 4; k++) {
					auto [it, inserted] = corner_heights.emplace(pts[k], e.Corners[k]);
					if (!inserted && it->second != e.Corners[k]) {
						corners_ok = false;
					}
				}
				// Foot walk must reach base height (height 0 local) from every lane cell.
				foot_walk_ok = foot_walk_ok && (Walk_To_Foot_Height(pi, e.Sub, 4 + e.Height) == 4);
			}
		}
		table_ok = table_ok && (Find_Cell(pi, 255) == nullptr) && !Is_Bank_Cell(pi, 255);

		auto const world = Build_World(p, 10);
		auto const shut = Compute_Shut(p, world);

		// End continuity.
		std::set<std::pair<int, int>> low_end(apron_set.begin(), apron_set.end()), high_end;
		for (int i = 0; i < static_cast<int>(p.FootCount); i++) {
			std::pair<int, int> const pt{p.Foot[i].X, p.Foot[i].Y};
			low_end.insert(pt);
			ends_ok = ends_ok && (world.at(pt).Height == 0) && !shut.count(pt);
		}
		for (int i = 0; i < static_cast<int>(p.TopCount); i++) {
			std::pair<int, int> const pt{p.Top[i].X, p.Top[i].Y};
			high_end.insert(pt);
			ends_ok = ends_ok && (world.at(pt).Height == sh.Levels) && !shut.count(pt);
		}

		// Lane flow.
		std::vector<std::pair<int, int>> lane_nodes(lane_set.begin(), lane_set.end());
		std::set<std::pair<int, int>> src, dst;
		for (auto const & pt : lane_set) {
			no_pocket_ok = no_pocket_ok && !shut.count(pt);
			for (int d = 0; d < 4; d++) {
				std::pair<int, int> const nb{pt.first + DX4[d], pt.second + DY4[d]};
				if (low_end.count(nb)) src.insert(pt);
				if (high_end.count(nb)) dst.insert(pt);
			}
			for (int d = 0; d < 8; d++) {
				std::pair<int, int> const nb{pt.first + DX8[d], pt.second + DY8[d]};
				if (!lane_set.count(nb) && !low_end.count(nb) && !high_end.count(nb) && !shut.count(nb)
					&& Can_Reach(world.at(pt).Height, world.at(pt).Ramp, world.at(nb).Height, world.at(nb).Ramp)) {
					// Diagonal corner just past a mouth end (matches shapes.py p.mouth).
					bool const diag = (DX8[d] != 0 && DY8[d] != 0);
					bool mouth_corner = false;
					if (diag) {
						for (int k = 0; k < 4; k++) {
							std::pair<int, int> const adj{nb.first + DX4[k], nb.second + DY4[k]};
							if ((low_end.count(adj) && world.at(nb).Height == 0)
								|| (high_end.count(adj) && world.at(nb).Height == sh.Levels)) {
								mouth_corner = true;
								break;
							}
						}
					}
					if (!mouth_corner) {
						no_leak_ok = false;
					}
				}
			}
		}
		int const abreast = Max_Vertex_Flow(lane_nodes, world, src, dst, true);
		flow_ok = flow_ok && (abreast >= sh.LaneWidth) && (abreast >= p.Proof.Abreast);

		// Far-ground window flow & 3x3 push (matching prove.py window).
		std::vector<std::pair<int, int>> near_nodes;
		std::set<std::pair<int, int>> far_lo, far_hi, free_cells, room_open;
		GridRect const room = Piece_Room_Rect(p, 0, 0);
		for (auto const & [pt, w] : world) {
			if (shut.count(pt)) continue;
			free_cells.insert(pt);
			if (room.Contains(pt.first, pt.second)) room_open.insert(pt);
			if (pt.first >= -9 && pt.first < p.Across + 9 && pt.second >= -9 && pt.second < p.Down + 9) {
				near_nodes.push_back(pt);
				bool const is_far = !(pt.first >= -5 && pt.first < p.Across + 5 && pt.second >= -5 && pt.second < p.Down + 5);
				if (is_far) {
					if (Is_Final_High(p, pt.first, pt.second)) far_hi.insert(pt);
					else far_lo.insert(pt);
				}
			}
		}
		int const far8 = Max_Vertex_Flow(near_nodes, world, far_lo, far_hi, true);
		int const far4 = Max_Vertex_Flow(near_nodes, world, far_lo, far_hi, false);
		flow_ok = flow_ok && (far8 >= p.Proof.FromFar) && (far4 >= p.Proof.FromFarStraight)
			&& (far8 >= sh.MinFromFar) && (far4 >= sh.MinFromFarStraight);

		// Connectivity & zero pockets.
		if (!far_lo.empty() && !far_hi.empty()) {
			std::set<std::pair<int, int>> seen;
			std::queue<std::pair<int, int>> q;
			auto const seed = *far_lo.begin();
			seen.insert(seed);
			q.push(seed);
			while (!q.empty()) {
				auto const cur = q.front();
				q.pop();
				auto const & cw = world.at(cur);
				for (int d = 0; d < 8; d++) {
					std::pair<int, int> const nb{cur.first + DX8[d], cur.second + DY8[d]};
					if (!free_cells.count(nb) || seen.count(nb)) continue;
					auto const & nw = world.at(nb);
					if (Can_Reach(cw.Height, cw.Ramp, nw.Height, nw.Ramp)) {
						seen.insert(nb);
						q.push(nb);
					}
				}
			}
			for (auto const & pt : free_cells) {
				if (!seen.count(pt)) no_pocket_ok = false;
			}
			for (auto const & pt : seen) {
				auto const & cw = world.at(pt);
				for (int d = 0; d < 8; d++) {
					std::pair<int, int> const nb{pt.first + DX8[d], pt.second + DY8[d]};
					if (!seen.count(nb)) continue;
					auto const & nw = world.at(nb);
					if (std::abs(cw.Height - nw.Height) < 2 && !Can_Reach(cw.Height, cw.Ramp, nw.Height, nw.Ramp)) {
						no_bad_step_ok = false;
					}
					if (cw.Ramp == 0 && nw.Ramp == 0 && std::abs(cw.Height - nw.Height) == 1) {
						no_bad_step_ok = false;
					}
				}
			}
		}

		bool const b3_far = Push_Block3(free_cells,
			[&](int x, int y) { return far_lo.count({x, y}) != 0; },
			[&](int x, int y) { return far_hi.count({x, y}) != 0; });
		auto is_outside_high = [&](bool want_hi) {
			return [&, want_hi](int x, int y) {
				auto it = world.find({x, y});
				if (it == world.end()) return false;
				if (it->second.InPiece) {
					CellEntry const * const e = Find_Cell(pi, y * p.Across + x);
					if (e == nullptr || e->Lane != 2) return false;
				}
				return Is_Final_High(p, x, y) == want_hi;
			};
		};
		bool const b3_room = Push_Block3(room_open, is_outside_high(false), is_outside_high(true));
		block3_ok = block3_ok && b3_far && b3_room
			&& (p.Proof.Block3Straight != 0) && (p.Proof.Block3InRoom != 0);
	}

	Check(table_ok, "all 80 pieces: indices, tiles, subs, land/lane and lookup helpers");
	Check(corners_ok, "all 80 pieces: RampCorners agreement and shared corner continuity");
	Check(ends_ok, "all 80 pieces: foot/top ends meet level open ground");
	Check(foot_walk_ok, "all 80 pieces: Walk_To_Foot_Height reaches base from every lane cell");
	Check(flow_ok, "all 80 pieces: vertex-disjoint abreast & far-ground flows meet proof");
	Check(no_leak_ok, "all 80 pieces: no side openings off any lane cell");
	Check(no_pocket_ok, "all 80 pieces: zero unreachable pockets and no closed lane cells");
	Check(no_bad_step_ok, "all 80 pieces: zero illegal 1-level steps inside reachable ground");
	Check(block3_ok, "all 80 pieces: 3x3 block passes far-to-far and inside room");

	// 2. Symmetry rules across all 10 shapes, 8 orientations, and 4 copies.
	bool sym_ok = true;
	int const center_sum = RMGSymmetry::Center_Sum(100, 100, 2, 5);
	for (int pi = 0; pi < PIECE_COUNT; pi++) {
		PieceInfo const & p0 = PIECES[pi];
		int const ox0 = 40;
		int const oy0 = 42;
		std::map<std::pair<int, int>, int> lane0;
		for (int i = 0; i < static_cast<int>(p0.CellCount); i++) {
			CellEntry const & e = CELLS[p0.CellFirst + i];
			if (e.Lane != 0) lane0[{ox0 + e.X, oy0 + e.Y}] = e.Height;
		}
		for (int copy = 0; copy < 4; copy++) {
			int const pk = Transform_Piece(pi, copy);
			if (!Is_Valid_Piece(pk)) {
				sym_ok = false;
				continue;
			}
			PieceInfo const & info_k = PIECES[pk];
			bool const want_mir = (copy >= 2) ? (p0.Mirrored == 0) : (p0.Mirrored != 0);
			sym_ok = sym_ok && (info_k.Shape == p0.Shape) && ((info_k.Mirrored != 0) == want_mir);
			int ox_k = 0;
			int oy_k = 0;
			Transform_Origin(p0, ox0, oy0, center_sum, RMGSymmetry::Mode::FourWay, copy, ox_k, oy_k);
			std::map<std::pair<int, int>, int> expected, actual;
			for (auto const & [pt, h] : lane0) {
				RMGSymmetry::Point const tp = RMGSymmetry::Transform_Cell({pt.first, pt.second}, center_sum, RMGSymmetry::Mode::FourWay, copy);
				expected[{tp.X, tp.Y}] = h;
			}
			for (int i = 0; i < static_cast<int>(info_k.CellCount); i++) {
				CellEntry const & e = CELLS[info_k.CellFirst + i];
				if (e.Lane != 0) actual[{ox_k + e.X, oy_k + e.Y}] = e.Height;
			}
			sym_ok = sym_ok && (expected == actual);
		}
	}
	Check(sym_ok, "symmetry: Rot180 keeps hand, SwapXY mirrors hand, lane cells exact");

	// 3. Anchor line shift from straight RampSpec & jog rejection.
	{
		int side = -1;
		int line = 0;
		int mid = 0;
		RMGSymmetry::RampSpec const south{RMGSymmetry::RampKind::South, {10, 20}, {18, 20}};
		RMGSymmetry::RampSpec const east{RMGSymmetry::RampKind::East, {20, 18}, {20, 10}};
		RMGSymmetry::RampSpec const north{RMGSymmetry::RampKind::North, {18, 20}, {10, 20}};
		RMGSymmetry::RampSpec const west{RMGSymmetry::RampKind::West, {20, 10}, {20, 18}};
		RMGSymmetry::RampSpec const jog{RMGSymmetry::RampKind::South, {10, 20}, {18, 21}};
		RMGSymmetry::RampSpec const corner{RMGSymmetry::RampKind::CornerSE, {10, 20}, {15, 15}};
		bool ok = true;
		ok = ok && Anchor_From_Ramp_Spec(south, side, line, mid) && side == SIDE_S && line == 22 && mid == 14;
		ok = ok && Anchor_From_Ramp_Spec(east, side, line, mid) && side == SIDE_E && line == 22 && mid == 14;
		ok = ok && Anchor_From_Ramp_Spec(north, side, line, mid) && side == SIDE_N && line == 19 && mid == 14;
		ok = ok && Anchor_From_Ramp_Spec(west, side, line, mid) && side == SIDE_W && line == 19 && mid == 14;
		ok = ok && !Anchor_From_Ramp_Spec(jog, side, line, mid) && !Anchor_From_Ramp_Spec(corner, side, line, mid);
		ok = ok && Anchor_Line_From_Half_Edge(SIDE_S, 20) == 22 && Anchor_Line_From_Half_Edge(SIDE_N, 20) == 19;
		Check(ok, "straight ramp anchor shift and jog/corner rejection");
	}

	// 4. Loaded-count gating and shape selection rules.
	{
		bool ok = !Are_Earth_Pieces_Populated(0) && !Are_Earth_Pieces_Populated(47)
			&& Are_Earth_Pieces_Populated(48) && !Are_Road_Pieces_Populated(48)
			&& Are_Road_Pieces_Populated(80);
		ok = ok && !Is_Piece_Populated(47, 47) && Is_Piece_Populated(47, 48) && !Is_Piece_Populated(48, 48) && Is_Piece_Populated(48, 49);
		ok = ok && !Shape_Allowed(SHAPE_SWEEP, 2, 47) && Shape_Allowed(SHAPE_SWEEP, 2, 48)
			&& !Shape_Allowed(SHAPE_CLIMB, 1, 48) && Shape_Allowed(SHAPE_CLIMB, 2, 48)
			&& !Shape_Allowed(SHAPE_LOW_SWEEP, 2, 48) && !Shape_Allowed(SHAPE_ROAD_SWEEP, 2, 80);
		ok = ok && Should_Stay_Straight(0) && !Should_Stay_Straight(1) && !Should_Stay_Straight(2);
		bool const all_fit[4] = { true, true, true, true };
		bool const only_sweep[4] = { true, false, false, false };
		XorRng rng;
		for (int t = 0; t < 100; t++) {
			int const s = Pick_Shape(all_fit, SHAPE_S_BEND, rng);
			ok = ok && (s >= 0 && s < 4 && s != SHAPE_S_BEND);
		}
		ok = ok && (Pick_Shape(only_sweep, SHAPE_SWEEP, rng) == SHAPE_SWEEP);
		Check(ok, "loaded-count gating, climb sole-ramp rule and no-repeat picker");
	}

	// 5. Half-cliff integration: all 16 low curved ramp pieces produce sound plans, and
	//    Try_Pick_Curved_Ramps preserves at least one straight ramp per low hill.
	{
		bool low_sound = true;
		XorRng rng;
		for (int pi = 32; pi < 48; pi++) {
			PieceInfo const & info = PIECES[pi];
			RMGHalfCliff::Shape shape;
			int const pad = 10;
			int const top_w = 24;
			int const top_h = 24;
			shape.W = top_w + 2 * pad;
			shape.H = top_h + 2 * pad;
			shape.Top.assign(static_cast<std::size_t>(shape.W) * shape.H, 0);
			for (int y = pad; y < pad + top_h; y++) {
				for (int x = pad; x < pad + top_w; x++) {
					shape.Top[y * shape.W + x] = 1;
				}
			}
			RMGHalfCliff::Side hside = RMGHalfCliff::Side::SOUTH;
			int line = pad + top_h - 1;
			if (info.Side == SIDE_E) { hside = RMGHalfCliff::Side::EAST; line = pad + top_w - 1; }
			else if (info.Side == SIDE_N) { hside = RMGHalfCliff::Side::NORTH; line = pad; }
			else if (info.Side == SIDE_W) { hside = RMGHalfCliff::Side::WEST; line = pad; }
			int const anchor = Anchor_Line_From_Half_Edge(info.Side, line);
			int ox = 0;
			int oy = 0;
			Compute_Origin(info, anchor, shape.W / 2, ox, oy);
			shape.Ramps.push_back(RMGHalfCliff::Ramp{hside, line, shape.W / 2 - 2, 5, pi, ox, oy});
			for (int copy = 0; copy < 4; copy++) {
				RMGHalfCliff::Plan plan;
				RMGHalfCliff::Shape const turned = RMGHalfCliff::Turned(shape, copy);
				low_sound = low_sound && RMGHalfCliff::Make_Plan(plan, turned, rng, true) && RMGHalfCliff::Is_Sound(plan);
			}
		}
		Check(low_sound, "all 16 low curved ramps make sound half-cliff plans in all 4 copies");

		bool keep_straight_ok = true;
		int swapped_total = 0;
		for (int t = 0; t < 500; t++) {
			RMGHalfCliff::Shape shape;
			if (!RMGHalfCliff::Draw_Shape(shape, 12 + (t % 9), 2 + (t % 2), rng, (t % 2) == 0)) {
				continue;
			}
			swapped_total += RMGHalfCliff::Try_Pick_Curved_Ramps(shape, rng);
			int straight = 0;
			for (RMGHalfCliff::Ramp const & r : shape.Ramps) {
				if (r.CurvedPiece < 0) straight++;
			}
			if (straight < 1) {
				keep_straight_ok = false;
			}
			RMGHalfCliff::Plan plan;
			if (!RMGHalfCliff::Make_Plan(plan, shape, rng, true)) {
				keep_straight_ok = false;
			}
		}
		Check(keep_straight_ok && swapped_total > 0, "half-cliff picker keeps >=1 straight ramp and swaps when room fits");
	}

	std::printf("%s\n", Failures == 0 ? "rmgramps: all checks passed" : "rmgramps: FAILURES");
	return Failures == 0 ? 0 : 1;
}
