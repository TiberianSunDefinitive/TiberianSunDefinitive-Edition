/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How veins grow on sloped cells (simulation; CellClass::Place_Veins, Redraw_Veins and Trigger_Veins in cell.cpp).
//
// The original rule treats slopes as second-class ground: a straight ramp (types 1-4) that gets veins gives its neighbours
// nothing and never sets them on whoever stands there, and a ramp whose veins are reduced (a weed eater harvests it) loses
// them outright, where a flat cell keeps an edge piece and is queued to grow back. Harvested slopes therefore stay bare and
// leave bands and loose patches through a field. With [General] VeinsGrowOnSlopes the ramps veins can stand on (1-16)
// follow the flat rule. Integer only, the same on every machine; the original rule is kept when the key is off.

#pragma once

#include <cstddef>
#include <deque>
#include <vector>

namespace VeinSlope {

inline constexpr int RAMP_FLAT = 0;				// RAMP_NONE
inline constexpr int RAMP_LAST_STRAIGHT = 4;	// RAMP_SOUTH: types 1-4 take the ramp frames 51-60.
inline constexpr int RAMP_LAST_VEINED = 16;		// RAMP_STEEP_SW: the last type veins may stand on.
inline constexpr int SLOPE_REACH_UNLIMITED = -1;
inline constexpr int SLOPE_DEPTH_UNREACHABLE = -1;
inline constexpr int CARDINAL_DX[4] = { 0, 1, 0, -1 };	// N, E, S, W matching AdjacentCell.
inline constexpr int CARDINAL_DY[4] = { -1, 0, 1, 0 };

struct CellPos {
	int X;
	int Y;
};

// Does a straight ramp (1-4) take the ramp frames instead of a solid frame? (Unchanged by the rule.)
constexpr bool Takes_Ramp_Frame(int ramp)
{
	return ramp > RAMP_FLAT && ramp <= RAMP_LAST_STRAIGHT;
}

// May veins stand on a cell of this ramp type at all?
constexpr bool Holds_Veins(int ramp)
{
	return ramp >= RAMP_FLAT && ramp <= RAMP_LAST_VEINED;
}

// Is the cell treated as flat ground by the growth rule: it hands veins on to its neighbours when it gets them, keeps an
// edge piece when reduced, and sets the veins on whoever stands on it?
constexpr bool Grows_As_Flat(int ramp, bool slopes)
{
	return ramp == RAMP_FLAT || (slopes && Holds_Veins(ramp));
}

// Place_Veins: does a cell that has just got veins hand them on to its four neighbours? The original lets every cell but
// the straight ramps do it.
constexpr bool Passes_On(int ramp, bool slopes)
{
	return !Takes_Ramp_Frame(ramp) || Grows_As_Flat(ramp, slopes);
}

// Redraw_Veins: may a reduced cell keep an edge piece (and so be queued to grow back), and is a neighbour's edge piece
// re-picked? The original allows both only on flat ground.
constexpr bool Keeps_Edge(int ramp, bool slopes)
{
	return Grows_As_Flat(ramp, slopes);
}

// Trigger_Veins: do full veins on this cell attack a unit standing on it? The original: flat ground only.
constexpr bool Attacks(int ramp, bool slopes)
{
	return Grows_As_Flat(ramp, slopes);
}

constexpr int Clamp_Slope_Reach(int reach)
{
	return reach < SLOPE_REACH_UNLIMITED ? SLOPE_REACH_UNLIMITED : reach;
}

constexpr int Ring_Slope_Depth(int ramp, int cell_height, int rim_height)
{
	return (ramp == RAMP_FLAT && cell_height == rim_height) ? 0 : 1;
}

constexpr int Next_Slope_Depth(int from_depth, int from_height, int to_ramp, int to_height)
{
	if (from_depth < 0) {
		return SLOPE_DEPTH_UNREACHABLE;
	}
	if (from_depth == 0 && to_ramp == RAMP_FLAT && to_height == from_height) {
		return 0;
	}
	return from_depth + 1;
}

constexpr bool Within_Slope_Reach(int slope_depth, int max_reach)
{
	return max_reach < 0 || (slope_depth >= 0 && slope_depth <= max_reach);
}

constexpr bool Can_Spread_To(int from_depth, int from_height, int to_ramp, int to_height, int max_reach)
{
	return max_reach < 0 || Within_Slope_Reach(Next_Slope_Depth(from_depth, from_height, to_ramp, to_height), max_reach);
}

/// <summary>
/// Computes each in-patch cell's minimum step count on or beyond slopes outside the monster's 3x3 pit,
/// capped at max_reach (unreachable or deeper cells remain SLOPE_DEPTH_UNREACHABLE).
/// </summary>
template <class InPatch, class IndexOf, class RampAt, class HeightAt>
void Compute_Slope_Depths(
	int center_x,
	int center_y,
	int rim_height,
	int max_reach,
	int cell_count,
	InPatch in_patch,
	IndexOf index_of,
	RampAt ramp_at,
	HeightAt height_at,
	std::vector<int> & depths)
{
	depths.assign(cell_count > 0 ? static_cast<std::size_t>(cell_count) : 0u, SLOPE_DEPTH_UNREACHABLE);
	if (max_reach < 0 || cell_count <= 0) {
		return;
	}

	std::deque<CellPos> flat_q;
	std::deque<CellPos> slope_q;

	for (int dy = -2; dy <= 2; ++dy) {
		for (int dx = -2; dx <= 2; ++dx) {
			if (dx > -2 && dx < 2 && dy > -2 && dy < 2) {
				continue;
			}
			int const rx = center_x + dx;
			int const ry = center_y + dy;
			if (!in_patch(rx, ry)) {
				continue;
			}
			int const idx = index_of(rx, ry);
			if (idx < 0 || idx >= cell_count) {
				continue;
			}
			int const d = Ring_Slope_Depth(ramp_at(rx, ry), height_at(rx, ry), rim_height);
			if (d == 0) {
				depths[static_cast<std::size_t>(idx)] = 0;
				flat_q.push_back(CellPos{ rx, ry });
			} else if (d <= max_reach) {
				depths[static_cast<std::size_t>(idx)] = d;
				slope_q.push_back(CellPos{ rx, ry });
			}
		}
	}

	// Explore the entire home flat terrace before stepping past any slope boundary.
	while (!flat_q.empty()) {
		CellPos const cur = flat_q.front();
		flat_q.pop_front();
		int const h = height_at(cur.X, cur.Y);
		for (int dir = 0; dir < 4; ++dir) {
			int const nx = cur.X + CARDINAL_DX[dir];
			int const ny = cur.Y + CARDINAL_DY[dir];
			if (!in_patch(nx, ny)) {
				continue;
			}
			int const nidx = index_of(nx, ny);
			if (nidx < 0 || nidx >= cell_count) {
				continue;
			}
			int const nh = height_at(nx, ny);
			int const dh = nh >= h ? nh - h : h - nh;
			if (dh >= 2) {
				continue;
			}
			int const nd = Next_Slope_Depth(0, h, ramp_at(nx, ny), nh);
			std::size_t const slot = static_cast<std::size_t>(nidx);
			if (nd == 0) {
				if (depths[slot] != 0) {
					depths[slot] = 0;
					flat_q.push_back(CellPos{ nx, ny });
				}
			} else if (nd <= max_reach && depths[slot] == SLOPE_DEPTH_UNREACHABLE) {
				depths[slot] = nd;
				slope_q.push_back(CellPos{ nx, ny });
			}
		}
	}

	while (!slope_q.empty()) {
		CellPos const cur = slope_q.front();
		slope_q.pop_front();
		int const cidx = index_of(cur.X, cur.Y);
		if (cidx < 0 || cidx >= cell_count) {
			continue;
		}
		int const d = depths[static_cast<std::size_t>(cidx)];
		if (d < 0 || d >= max_reach) {
			continue;
		}
		int const h = height_at(cur.X, cur.Y);
		for (int dir = 0; dir < 4; ++dir) {
			int const nx = cur.X + CARDINAL_DX[dir];
			int const ny = cur.Y + CARDINAL_DY[dir];
			if (!in_patch(nx, ny)) {
				continue;
			}
			int const nidx = index_of(nx, ny);
			if (nidx < 0 || nidx >= cell_count) {
				continue;
			}
			int const nh = height_at(nx, ny);
			int const dh = nh >= h ? nh - h : h - nh;
			if (dh >= 2) {
				continue;
			}
			std::size_t const slot = static_cast<std::size_t>(nidx);
			if (depths[slot] == SLOPE_DEPTH_UNREACHABLE) {
				depths[slot] = d + 1;
				slope_q.push_back(CellPos{ nx, ny });
			}
		}
	}
}

/// <summary>
/// Returns the best slope depth for (x, y) from its recorded entry, its 5x5 outer-ring position, or its cardinal neighbors.
/// </summary>
template <class IsValid, class IndexOf, class RampAt, class HeightAt>
int Resolve_Cell_Slope_Depth(
	int x,
	int y,
	int center_x,
	int center_y,
	int rim_height,
	int cell_count,
	std::vector<int> const & depths,
	IsValid is_valid,
	IndexOf index_of,
	RampAt ramp_at,
	HeightAt height_at)
{
	int best = SLOPE_DEPTH_UNREACHABLE;
	auto consider = [&](int d) {
		if (d >= 0 && (best < 0 || d < best)) {
			best = d;
		}
	};

	int const idx = index_of(x, y);
	if (idx >= 0 && idx < cell_count && static_cast<std::size_t>(idx) < depths.size()) {
		consider(depths[static_cast<std::size_t>(idx)]);
	}

	int const r = ramp_at(x, y);
	int const h = height_at(x, y);
	int const dx = x >= center_x ? x - center_x : center_x - x;
	int const dy = y >= center_y ? y - center_y : center_y - y;
	if ((dx > dy ? dx : dy) == 2) {
		consider(Ring_Slope_Depth(r, h, rim_height));
	}

	for (int dir = 0; dir < 4; ++dir) {
		int const nx = x + CARDINAL_DX[dir];
		int const ny = y + CARDINAL_DY[dir];
		if (!is_valid(nx, ny)) {
			continue;
		}
		int const nidx = index_of(nx, ny);
		if (nidx < 0 || nidx >= cell_count || static_cast<std::size_t>(nidx) >= depths.size()) {
			continue;
		}
		int const ndepth = depths[static_cast<std::size_t>(nidx)];
		if (ndepth == SLOPE_DEPTH_UNREACHABLE) {
			continue;
		}
		int const nh = height_at(nx, ny);
		int const dh = h >= nh ? h - nh : nh - h;
		if (dh >= 2) {
			continue;
		}
		consider(Next_Slope_Depth(ndepth, nh, r, h));
	}

	return best;
}

/// <summary>
/// Relaxes slope depths outward from (start_x, start_y) if start_depth improves it, invoking on_improved(nx, ny, nd)
/// for each neighbor whose recorded depth strictly decreases within max_reach.
/// </summary>
template <class InPatch, class IndexOf, class RampAt, class HeightAt, class OnImproved>
void Propagate_Improved_Depths(
	int start_x,
	int start_y,
	int start_depth,
	int max_reach,
	int cell_count,
	std::vector<int> & depths,
	InPatch in_patch,
	IndexOf index_of,
	RampAt ramp_at,
	HeightAt height_at,
	OnImproved on_improved)
{
	if (max_reach < 0 || !Within_Slope_Reach(start_depth, max_reach) || cell_count <= 0) {
		return;
	}
	int const start_idx = index_of(start_x, start_y);
	if (start_idx < 0 || start_idx >= cell_count || static_cast<std::size_t>(start_idx) >= depths.size()) {
		return;
	}
	std::size_t const start_slot = static_cast<std::size_t>(start_idx);
	if (depths[start_slot] != SLOPE_DEPTH_UNREACHABLE && start_depth >= depths[start_slot]) {
		return;
	}

	depths[start_slot] = start_depth;
	std::deque<CellPos> queue;
	queue.push_back(CellPos{ start_x, start_y });

	while (!queue.empty()) {
		CellPos const cur = queue.front();
		queue.pop_front();
		int const cidx = index_of(cur.X, cur.Y);
		if (cidx < 0 || cidx >= cell_count || static_cast<std::size_t>(cidx) >= depths.size()) {
			continue;
		}
		int const d = depths[static_cast<std::size_t>(cidx)];
		if (d < 0) {
			continue;
		}
		int const h = height_at(cur.X, cur.Y);
		for (int dir = 0; dir < 4; ++dir) {
			int const nx = cur.X + CARDINAL_DX[dir];
			int const ny = cur.Y + CARDINAL_DY[dir];
			if (!in_patch(nx, ny)) {
				continue;
			}
			int const nidx = index_of(nx, ny);
			if (nidx < 0 || nidx >= cell_count || static_cast<std::size_t>(nidx) >= depths.size()) {
				continue;
			}
			int const nh = height_at(nx, ny);
			int const dh = nh >= h ? nh - h : h - nh;
			if (dh >= 2) {
				continue;
			}
			int const nd = Next_Slope_Depth(d, h, ramp_at(nx, ny), nh);
			std::size_t const nslot = static_cast<std::size_t>(nidx);
			if (Within_Slope_Reach(nd, max_reach) && (depths[nslot] == SLOPE_DEPTH_UNREACHABLE || nd < depths[nslot])) {
				depths[nslot] = nd;
				on_improved(nx, ny, nd);
				if (nd == 0) {
					queue.push_front(CellPos{ nx, ny });
				} else {
					queue.push_back(CellPos{ nx, ny });
				}
			}
		}
	}
}

}
