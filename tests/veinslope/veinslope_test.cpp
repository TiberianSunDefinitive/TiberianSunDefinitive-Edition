/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// How veins grow on sloped cells (veinslope.h): with the rule off every answer is the original game's, with it on the ramps
// veins may stand on follow flat ground. A small strip model then plays the growth and a harvest across a slope.

#include "veinslope.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <deque>
#include <initializer_list>
#include <utility>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-78s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

// One row of cells across a slope: ramp type per cell, and the veins on it (0 none, 1 edge piece, 2 full).
struct Strip {
	static constexpr int N = 7;
	int Ramp[N];
	int Veins[N];
};

// CellClass::Place_Veins on cell i of the row: the cell gets full veins; when it hands them on, a flat neighbour without full
// veins gets an edge piece and a ramp neighbour full veins.
void Place(Strip & s, int i, bool slopes)
{
	s.Veins[i] = 2;
	if (!VeinSlope::Passes_On(s.Ramp[i], slopes)) {
		return;
	}
	for (int j : {i - 1, i + 1}) {
		if (j < 0 || j >= Strip::N || s.Veins[j] == 2) {
			continue;
		}
		s.Veins[j] = (s.Ramp[j] == VeinSlope::RAMP_FLAT) ? 1 : 2;
	}
}

// CellClass::Redraw_Veins after a harvest of cell i: it keeps an edge piece if it may and a neighbour still has full veins.
void Harvest(Strip & s, int i, bool slopes)
{
	bool const joined = (i > 0 && s.Veins[i - 1] == 2) || (i + 1 < Strip::N && s.Veins[i + 1] == 2);
	s.Veins[i] = (joined && VeinSlope::Keeps_Edge(s.Ramp[i], slopes)) ? 1 : 0;
}

// 2D test grid modelling VeinholeMonsterClass growth, Place_Veins spillover guard, queue rebuild, and harvest requeue.
struct Grid {
	int W;
	int H;
	int CenterX;
	int CenterY;
	std::vector<int> Ramp;
	std::vector<int> Height;
	std::vector<int> Vein;      // 0 none, 1 thin, 2 solid
	std::vector<bool> Claimed;
	std::vector<bool> Queued;
	std::deque<VeinSlope::CellPos> Queue;

	Grid(int w, int h, int cx, int cy, int base_height = 2, bool dig_pit = true)
		: W(w), H(h), CenterX(cx), CenterY(cy),
		Ramp(static_cast<std::size_t>(w * h), 0),
		Height(static_cast<std::size_t>(w * h), base_height),
		Vein(static_cast<std::size_t>(w * h), 0),
		Claimed(static_cast<std::size_t>(w * h), false),
		Queued(static_cast<std::size_t>(w * h), false)
	{
		if (dig_pit) {
			static int const pit_ramps[3][3] = {
				{ 11, 4, 12 },
				{ 3,  0, 1  },
				{ 10, 2, 9  },
			};
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					int const idx = Idx(cx + dx, cy + dy);
					Ramp[static_cast<std::size_t>(idx)] = pit_ramps[dy + 1][dx + 1];
					Height[static_cast<std::size_t>(idx)] = base_height - 1;
				}
			}
		}
	}

	bool In_Bounds(int x, int y) const { return x >= 0 && x < W && y >= 0 && y < H; }
	int Idx(int x, int y) const { return y * W + x; }
	int Count(void) const { return W * H; }
	int Ramp_At(int x, int y) const { return Ramp[static_cast<std::size_t>(Idx(x, y))]; }
	int Height_At(int x, int y) const { return Height[static_cast<std::size_t>(Idx(x, y))]; }
	int Vein_At(int x, int y) const { return Vein[static_cast<std::size_t>(Idx(x, y))]; }
	bool Claimed_At(int x, int y) const { return Claimed[static_cast<std::size_t>(Idx(x, y))]; }
	bool Queued_At(int x, int y) const { return Queued[static_cast<std::size_t>(Idx(x, y))]; }

	void Set_Tile(int x, int y, int ramp, int height)
	{
		std::size_t const slot = static_cast<std::size_t>(Idx(x, y));
		Ramp[slot] = ramp;
		Height[slot] = height;
	}

	void Set_Vein(int x, int y, int vein, bool claimed = true)
	{
		std::size_t const slot = static_cast<std::size_t>(Idx(x, y));
		Vein[slot] = vein;
		Claimed[slot] = claimed;
	}

	int Pit_Rim_Height(void) const
	{
		int const base = Height_At(CenterX, CenterY);
		for (int dir = 0; dir < 4; ++dir) {
			int const nx = CenterX + VeinSlope::CARDINAL_DX[dir];
			int const ny = CenterY + VeinSlope::CARDINAL_DY[dir];
			if (In_Bounds(nx, ny) && Ramp_At(nx, ny) != 0) {
				return base + 1;
			}
		}
		return base;
	}

	void Compute_Depths(int max_reach, std::vector<int> & depths) const
	{
		auto in_patch = [&](int x, int y) {
			if (!In_Bounds(x, y)) {
				return false;
			}
			std::size_t const slot = static_cast<std::size_t>(Idx(x, y));
			return Claimed[slot] && Vein[slot] > 0;
		};
		auto index_of = [&](int x, int y) { return In_Bounds(x, y) ? Idx(x, y) : -1; };
		auto ramp_at = [&](int x, int y) { return Ramp_At(x, y); };
		auto height_at = [&](int x, int y) { return Height_At(x, y); };
		VeinSlope::Compute_Slope_Depths(CenterX, CenterY, Pit_Rim_Height(), max_reach, Count(), in_patch, index_of, ramp_at, height_at, depths);
	}

	int Resolve_Depth(int x, int y, std::vector<int> const & depths) const
	{
		auto is_valid = [&](int cx, int cy) { return In_Bounds(cx, cy); };
		auto index_of = [&](int cx, int cy) { return In_Bounds(cx, cy) ? Idx(cx, cy) : -1; };
		auto ramp_at = [&](int cx, int cy) { return Ramp_At(cx, cy); };
		auto height_at = [&](int cx, int cy) { return Height_At(cx, cy); };
		return VeinSlope::Resolve_Cell_Slope_Depth(x, y, CenterX, CenterY, Pit_Rim_Height(), Count(), depths, is_valid, index_of, ramp_at, height_at);
	}

	bool Has_Growable_Neighbor(int x, int y, int depth, int max_reach) const
	{
		int const h = Height_At(x, y);
		for (int dir = 0; dir < 4; ++dir) {
			int const nx = x + VeinSlope::CARDINAL_DX[dir];
			int const ny = y + VeinSlope::CARDINAL_DY[dir];
			if (!In_Bounds(nx, ny)) {
				continue;
			}
			int const nh = Height_At(nx, ny);
			if (std::abs(nh - h) >= 2) {
				continue;
			}
			std::size_t const slot = static_cast<std::size_t>(Idx(nx, ny));
			if (VeinSlope::Holds_Veins(Ramp[slot]) && !Claimed[slot] && VeinSlope::Can_Spread_To(depth, h, Ramp[slot], nh, max_reach)) {
				return true;
			}
		}
		return false;
	}

	void Enqueue(int x, int y)
	{
		std::size_t const slot = static_cast<std::size_t>(Idx(x, y));
		Queued[slot] = true;
		Queue.push_back(VeinSlope::CellPos{ x, y });
	}

	void Propagate(int x, int y, int depth, int max_reach, std::vector<int> & depths, int * improved_count = nullptr, std::vector<VeinSlope::CellPos> * improved_cells = nullptr)
	{
		auto in_patch = [&](int cx, int cy) {
			if (!In_Bounds(cx, cy)) {
				return false;
			}
			std::size_t const slot = static_cast<std::size_t>(Idx(cx, cy));
			return Claimed[slot] && Vein[slot] > 0;
		};
		auto index_of = [&](int cx, int cy) { return In_Bounds(cx, cy) ? Idx(cx, cy) : -1; };
		auto ramp_at = [&](int cx, int cy) { return Ramp_At(cx, cy); };
		auto height_at = [&](int cx, int cy) { return Height_At(cx, cy); };
		auto on_improved = [&](int nx, int ny, int nd) {
			if (improved_count != nullptr) {
				(*improved_count)++;
			}
			if (improved_cells != nullptr) {
				improved_cells->push_back(VeinSlope::CellPos{ nx, ny });
			}
			std::size_t const slot = static_cast<std::size_t>(Idx(nx, ny));
			if (Vein[slot] == 2 && Has_Growable_Neighbor(nx, ny, nd, max_reach) && !Queued[slot]) {
				Enqueue(nx, ny);
			}
		};
		VeinSlope::Propagate_Improved_Depths(x, y, depth, max_reach, Count(), depths, in_patch, index_of, ramp_at, height_at, on_improved);
	}

	void Place_Veins_Sim(int x, int y, int slope_depth, int max_reach, bool slopes_rule)
	{
		std::size_t const slot = static_cast<std::size_t>(Idx(x, y));
		if (!VeinSlope::Holds_Veins(Ramp[slot])) {
			return;
		}
		Vein[slot] = 2;
		if (!VeinSlope::Passes_On(Ramp[slot], slopes_rule)) {
			return;
		}
		int const h = Height[slot];
		for (int dir = 0; dir < 4; ++dir) {
			int const nx = x + VeinSlope::CARDINAL_DX[dir];
			int const ny = y + VeinSlope::CARDINAL_DY[dir];
			if (!In_Bounds(nx, ny)) {
				continue;
			}
			std::size_t const nslot = static_cast<std::size_t>(Idx(nx, ny));
			if (Vein[nslot] == 2) {
				continue;
			}
			bool const can_spread = VeinSlope::Can_Spread_To(slope_depth, h, Ramp[nslot], Height[nslot], max_reach);
			if (Ramp[nslot] == VeinSlope::RAMP_FLAT) {
				if (can_spread || Vein[nslot] > 0) {
					Vein[nslot] = 1;
				}
			} else if (VeinSlope::Holds_Veins(Ramp[nslot])) {
				if (can_spread) {
					Vein[nslot] = 2;
				}
			}
		}
	}

	void Seed_Ring(int max_reach, bool slopes_rule = true)
	{
		for (int dy = -2; dy <= 2; ++dy) {
			for (int dx = -2; dx <= 2; ++dx) {
				if (dx > -2 && dx < 2 && dy > -2 && dy < 2) {
					continue;
				}
				int const rx = CenterX + dx;
				int const ry = CenterY + dy;
				if (!In_Bounds(rx, ry)) {
					continue;
				}
				Place_Veins_Sim(rx, ry, 0, max_reach, slopes_rule);
				std::size_t const slot = static_cast<std::size_t>(Idx(rx, ry));
				Claimed[slot] = true;
				Enqueue(rx, ry);
			}
		}
	}

	bool Step_Cell(VeinSlope::CellPos const cur, int max_reach, std::vector<int> & depths, bool slopes_rule = true, int * improved_count = nullptr, std::vector<VeinSlope::CellPos> * improved_cells = nullptr)
	{
		if (!In_Bounds(cur.X, cur.Y)) {
			return false;
		}
		std::size_t const cslot = static_cast<std::size_t>(Idx(cur.X, cur.Y));
		Queued[cslot] = false;

		int cell_depth = VeinSlope::SLOPE_DEPTH_UNREACHABLE;
		bool allowed = true;
		if (max_reach >= 0) {
			cell_depth = Resolve_Depth(cur.X, cur.Y, depths);
			allowed = VeinSlope::Within_Slope_Reach(cell_depth, max_reach);
			if (!allowed && Vein[cslot] == 0) {
				Claimed[cslot] = false;
			}
		}
		if (!allowed) {
			return false;
		}

		if (Vein[cslot] < 2) {
			Place_Veins_Sim(cur.X, cur.Y, cell_depth, max_reach, slopes_rule);
		}
		if (Vein[cslot] > 0) {
			Claimed[cslot] = true;
			if (max_reach >= 0) {
				Propagate(cur.X, cur.Y, cell_depth, max_reach, depths, improved_count, improved_cells);
			}
		}
		if (Vein[cslot] == 2) {
			int const h = Height[cslot];
			for (int dir = 0; dir < 4; ++dir) {
				int const nx = cur.X + VeinSlope::CARDINAL_DX[dir];
				int const ny = cur.Y + VeinSlope::CARDINAL_DY[dir];
				if (!In_Bounds(nx, ny)) {
					continue;
				}
				int const nh = Height_At(nx, ny);
				if (std::abs(nh - h) >= 2) {
					continue;
				}
				std::size_t const nslot = static_cast<std::size_t>(Idx(nx, ny));
				int next_depth = VeinSlope::SLOPE_DEPTH_UNREACHABLE;
				if (max_reach >= 0) {
					next_depth = VeinSlope::Next_Slope_Depth(cell_depth, h, Ramp[nslot], nh);
					if (!VeinSlope::Within_Slope_Reach(next_depth, max_reach)) {
						continue;
					}
				}
				if (VeinSlope::Holds_Veins(Ramp[nslot]) && !Claimed[nslot]) {
					Claimed[nslot] = true;
					Enqueue(nx, ny);
				}
				Claimed[nslot] = true;
				if (max_reach >= 0 && Vein[nslot] > 0) {
					Propagate(nx, ny, next_depth, max_reach, depths, improved_count, improved_cells);
				}
			}
		}
		return true;
	}

	void Run_To_End(int max_reach, bool slopes_rule = true, int max_steps = 4000)
	{
		std::vector<int> depths;
		if (max_reach >= 0) {
			Compute_Depths(max_reach, depths);
		}
		int steps = 0;
		while (!Queue.empty() && steps++ < max_steps) {
			VeinSlope::CellPos const cur = Queue.front();
			Queue.pop_front();
			Step_Cell(cur, max_reach, depths, slopes_rule);
		}
	}

	void Build_Growth_Queue_Sim(int max_reach)
	{
		Queue.clear();
		std::fill(Queued.begin(), Queued.end(), false);
		std::fill(Claimed.begin(), Claimed.end(), false);
		std::vector<VeinSlope::CellPos> candidates;
		std::vector<VeinSlope::CellPos> walk;
		std::vector<bool> visited(static_cast<std::size_t>(Count()), false);

		for (int dy = -2; dy <= 2; ++dy) {
			for (int dx = -2; dx <= 2; ++dx) {
				int const x = CenterX + dx;
				int const y = CenterY + dy;
				if (!In_Bounds(x, y)) {
					continue;
				}
				std::size_t const slot = static_cast<std::size_t>(Idx(x, y));
				if (Vein[slot] > 0) {
					Claimed[slot] = true;
					visited[slot] = true;
					walk.push_back(VeinSlope::CellPos{ x, y });
					candidates.push_back(VeinSlope::CellPos{ x, y });
				}
			}
		}

		while (!walk.empty()) {
			VeinSlope::CellPos const cur = walk.back();
			walk.pop_back();
			for (int dy = -1; dy <= 1; ++dy) {
				for (int dx = -1; dx <= 1; ++dx) {
					if (dx == 0 && dy == 0) {
						continue;
					}
					int const nx = cur.X + dx;
					int const ny = cur.Y + dy;
					if (!In_Bounds(nx, ny)) {
						continue;
					}
					std::size_t const slot = static_cast<std::size_t>(Idx(nx, ny));
					if (Vein[slot] > 0 && !visited[slot]) {
						visited[slot] = true;
						Claimed[slot] = true;
						candidates.push_back(VeinSlope::CellPos{ nx, ny });
						if (Vein[slot] == 2) {
							walk.push_back(VeinSlope::CellPos{ nx, ny });
						}
					}
				}
			}
		}

		std::vector<int> depths;
		if (max_reach >= 0) {
			Compute_Depths(max_reach, depths);
		}
		for (VeinSlope::CellPos const & cand : candidates) {
			if (max_reach < 0 || VeinSlope::Within_Slope_Reach(Resolve_Depth(cand.X, cand.Y, depths), max_reach)) {
				Enqueue(cand.X, cand.Y);
			}
		}
	}

	bool Harvest_Requeues(int x, int y, int max_reach) const
	{
		if (max_reach < 0) {
			return true;
		}
		std::vector<int> depths;
		Compute_Depths(max_reach, depths);
		return VeinSlope::Within_Slope_Reach(Resolve_Depth(x, y, depths), max_reach);
	}
};

}

int main()
{
	using namespace VeinSlope;

	bool original = true;
	for (int ramp = 0; ramp <= 20; ++ramp) {
		original = original && Passes_On(ramp, false) == (ramp == 0 || ramp > 4);
		original = original && Keeps_Edge(ramp, false) == (ramp == 0);
		original = original && Attacks(ramp, false) == (ramp == 0);
	}
	Check(original, "rule off: every ramp type answers as the original code (0-20)");

	bool on = true;
	for (int ramp = 0; ramp <= 16; ++ramp) {
		on = on && Passes_On(ramp, true) && Keeps_Edge(ramp, true) && Attacks(ramp, true);
	}
	Check(on, "rule on: flat and ramps 1-16 hand on, keep an edge piece and attack");
	bool doubles = true;
	for (int ramp = 17; ramp <= 20; ++ramp) {
		doubles = doubles && !Keeps_Edge(ramp, true) && !Attacks(ramp, true);
	}
	Check(doubles, "rule on: double ramps (17-20) still hold no veins");
	Check(Takes_Ramp_Frame(1) && Takes_Ramp_Frame(4) && !Takes_Ramp_Frame(0) && !Takes_Ramp_Frame(5), "only straight ramps take the ramp frames");

	// Flat | straight ramp | straight ramp | flat, veins arriving from the left.
	for (int pass = 0; pass < 2; ++pass) {
		bool const slopes = (pass == 1);
		Strip s = {{0, 0, 3, 3, 0, 0, 0}, {0, 0, 0, 0, 0, 0, 0}};
		Place(s, 1, slopes);			// flat cell beside the slope: the first ramp gets full veins at once
		Place(s, 2, slopes);			// the queue reaches the first ramp
		if (!slopes) {
			Check(s.Veins[3] == 0, "rule off: a straight ramp hands nothing on to the next ramp");
		} else {
			Check(s.Veins[3] == 2, "rule on: a straight ramp hands full veins on to the next ramp");
		}
		Place(s, 3, slopes);
		if (!slopes) {
			Check(s.Veins[4] == 0, "rule off: no edge piece below the slope until the queue gets there");
		} else {
			Check(s.Veins[4] == 1, "rule on: the flat cell below the slope gets an edge piece at once");
		}
		Harvest(s, 1, slopes);
		Check(s.Veins[1] == 1, "a harvested flat cell beside full veins keeps an edge piece either way");
		Harvest(s, 2, slopes);
		if (!slopes) {
			Check(s.Veins[2] == 0, "rule off: a harvested ramp goes bare (nothing queues it again)");
		} else {
			Check(s.Veins[2] == 1, "rule on: a harvested ramp keeps an edge piece and is queued to grow back");
		}
	}

	// Pure slope-reach predicates across reach values -2..3.
	Check(Clamp_Slope_Reach(-5) == SLOPE_REACH_UNLIMITED && Clamp_Slope_Reach(-2) == SLOPE_REACH_UNLIMITED &&
		Clamp_Slope_Reach(-1) == SLOPE_REACH_UNLIMITED && Clamp_Slope_Reach(0) == 0 &&
		Clamp_Slope_Reach(1) == 1 && Clamp_Slope_Reach(2) == 2 && Clamp_Slope_Reach(3) == 3,
		"Clamp_Slope_Reach clamps values below -1 to unlimited and preserves -1..3");

	Check(Ring_Slope_Depth(RAMP_FLAT, 2, 2) == 0 && Ring_Slope_Depth(3, 2, 2) == 1 &&
		Ring_Slope_Depth(RAMP_FLAT, 3, 2) == 1 && Ring_Slope_Depth(RAMP_FLAT, 1, 2) == 1,
		"Ring_Slope_Depth treats flat rim cells as 0 and ramps or steps as 1");

	Check(Next_Slope_Depth(SLOPE_DEPTH_UNREACHABLE, 2, RAMP_FLAT, 2) == SLOPE_DEPTH_UNREACHABLE &&
		Next_Slope_Depth(0, 2, RAMP_FLAT, 2) == 0 &&
		Next_Slope_Depth(0, 2, 3, 2) == 1 &&
		Next_Slope_Depth(0, 2, RAMP_FLAT, 3) == 1 &&
		Next_Slope_Depth(1, 2, RAMP_FLAT, 2) == 2 &&
		Next_Slope_Depth(2, 2, 3, 3) == 3,
		"Next_Slope_Depth stays 0 on same-height flat and increments on or beyond slopes");

	bool within_ok = true;
	bool spread_ok = true;
	for (int reach = -2; reach <= 3; ++reach) {
		for (int d = -1; d <= 4; ++d) {
			bool const exp_within = (reach < 0) || (d >= 0 && d <= reach);
			within_ok = within_ok && (Within_Slope_Reach(d, reach) == exp_within);
			int const nd_flat = Next_Slope_Depth(d, 2, RAMP_FLAT, 2);
			int const nd_ramp = Next_Slope_Depth(d, 2, 3, 2);
			bool const exp_flat = (reach < 0) || (nd_flat >= 0 && nd_flat <= reach);
			bool const exp_ramp = (reach < 0) || (nd_ramp >= 0 && nd_ramp <= reach);
			spread_ok = spread_ok && (Can_Spread_To(d, 2, RAMP_FLAT, 2, reach) == exp_flat);
			spread_ok = spread_ok && (Can_Spread_To(d, 2, 3, 2, reach) == exp_ramp);
		}
	}
	Check(within_ok && spread_ok, "Within_Slope_Reach and Can_Spread_To match for reach -2..3");

	// Sunken 3x3 pit and undug flat pit both keep depth 0 on the 5x5 outer ring.
	{
		Grid dug(15, 11, 5, 5, 2, true);
		Grid flat(15, 11, 5, 5, 2, false);
		dug.Seed_Ring(2);
		flat.Seed_Ring(2);
		std::vector<int> dug_d;
		std::vector<int> flat_d;
		dug.Compute_Depths(2, dug_d);
		flat.Compute_Depths(2, flat_d);
		bool ok = (dug.Pit_Rim_Height() == 2) && (flat.Pit_Rim_Height() == 2);
		for (int dy = -2; dy <= 2; ++dy) {
			for (int dx = -2; dx <= 2; ++dx) {
				if (dx > -2 && dx < 2 && dy > -2 && dy < 2) {
					continue;
				}
				ok = ok && (dug_d[static_cast<std::size_t>(dug.Idx(5 + dx, 5 + dy))] == 0);
				ok = ok && (flat_d[static_cast<std::size_t>(flat.Idx(5 + dx, 5 + dy))] == 0);
			}
		}
		Check(ok, "sunken 3x3 pit ramps and undug flat pit both start outer ring at depth 0");
	}

	// 1-cell ramp up and 1-cell ramp down with reach=2: ramp (1) + 1 flat cell beyond (2), cell 3 bare.
	{
		auto test_1cell = [](int beyond_height, int ramp_type) {
			Grid g(15, 11, 3, 5, 2, true);
			// Block north/south/west sides beyond the ring so growth only crosses the corridor at y=5.
			for (int y = 0; y < g.H; ++y) {
				for (int x = 0; x < g.W; ++x) {
					if (x >= 1 && x <= 5 && y >= 3 && y <= 7) {
						continue;
					}
					if (y == 5 && x >= 6) {
						continue;
					}
					g.Set_Tile(x, y, 17, 2);
				}
			}
			g.Set_Tile(7, 5, ramp_type, std::min(2, beyond_height));
			for (int x = 8; x < g.W; ++x) {
				g.Set_Tile(x, 5, RAMP_FLAT, beyond_height);
			}
			g.Seed_Ring(2);
			g.Run_To_End(2);
			return g.Vein_At(6, 5) == 2 && g.Vein_At(7, 5) == 2 && g.Vein_At(8, 5) == 2 && g.Vein_At(9, 5) == 0 && !g.Claimed_At(9, 5);
		};
		Check(test_1cell(3, 1) && test_1cell(1, 3), "1-cell ramp up/down at reach=2 stops after ramp plus 1 flat cell");
	}

	// 2-cell wide ramp with reach=2 covers both ramps (1, 2) and leaves upper flat terrace bare.
	{
		Grid g(15, 11, 3, 5, 2, true);
		for (int y = 0; y < g.H; ++y) {
			for (int x = 0; x < g.W; ++x) {
				if ((x >= 1 && x <= 5 && y >= 3 && y <= 7) || (y == 5 && x >= 6)) {
					continue;
				}
				g.Set_Tile(x, y, 17, 2);
			}
		}
		g.Set_Tile(7, 5, 1, 2);
		g.Set_Tile(8, 5, 1, 3);
		for (int x = 9; x < g.W; ++x) {
			g.Set_Tile(x, 5, RAMP_FLAT, 4);
		}
		g.Seed_Ring(2);
		g.Run_To_End(2);
		Check(g.Vein_At(7, 5) == 2 && g.Vein_At(8, 5) == 2 && g.Vein_At(9, 5) == 0 && !g.Claimed_At(9, 5),
			"2-cell wide ramp at reach=2 covers both ramps and stops before upper terrace");
	}

	// 3-cell wide ramp with reach=2 stops after 2nd ramp cell (no Place_Veins spillover onto 3rd ramp).
	{
		Grid g(15, 11, 3, 5, 2, true);
		for (int y = 0; y < g.H; ++y) {
			for (int x = 0; x < g.W; ++x) {
				if ((x >= 1 && x <= 5 && y >= 3 && y <= 7) || (y == 5 && x >= 6)) {
					continue;
				}
				g.Set_Tile(x, y, 17, 2);
			}
		}
		g.Set_Tile(7, 5, 1, 2);
		g.Set_Tile(8, 5, 1, 3);
		g.Set_Tile(9, 5, 1, 4);
		for (int x = 10; x < g.W; ++x) {
			g.Set_Tile(x, 5, RAMP_FLAT, 5);
		}
		g.Seed_Ring(2);
		g.Run_To_End(2);
		Check(g.Vein_At(7, 5) == 2 && g.Vein_At(8, 5) == 2 && g.Vein_At(9, 5) == 0 && !g.Claimed_At(9, 5),
			"3-cell wide ramp at reach=2 stops after 2nd ramp without spillover");
	}

	// reach=0: flat terrace grows freely, adjacent slopes stay completely bare.
	{
		Grid g(15, 11, 3, 5, 2, true);
		for (int x = 8; x < g.W; ++x) {
			g.Set_Tile(x, 5, 1, 2);
			g.Set_Tile(x, 4, 1, 2);
		}
		g.Set_Tile(7, 5, 1, 2);
		g.Seed_Ring(0);
		g.Run_To_End(0);
		bool ok = g.Vein_At(6, 5) == 2 && g.Vein_At(8, 6) == 2 && g.Vein_At(12, 8) == 2;
		for (int y = 0; y < g.H; ++y) {
			for (int x = 0; x < g.W; ++x) {
				if (g.Ramp_At(x, y) != RAMP_FLAT && (std::abs(x - g.CenterX) > 1 || std::abs(y - g.CenterY) > 1)) {
					ok = ok && (g.Vein_At(x, y) == 0);
				}
			}
		}
		Check(ok, "reach=0 grows flat terrace freely and keeps slopes outside pit bare");
	}

	// reach=-1: unlimited growth crosses the upper terrace.
	{
		Grid g(15, 11, 3, 5, 2, true);
		for (int y = 0; y < g.H; ++y) {
			for (int x = 0; x < g.W; ++x) {
				if ((x >= 1 && x <= 5 && y >= 3 && y <= 7) || (y == 5 && x >= 6)) {
					continue;
				}
				g.Set_Tile(x, y, 17, 2);
			}
		}
		g.Set_Tile(7, 5, 1, 2);
		for (int x = 8; x < g.W; ++x) {
			g.Set_Tile(x, 5, RAMP_FLAT, 3);
		}
		g.Seed_Ring(-1);
		g.Run_To_End(-1);
		Check(g.Vein_At(14, 5) == 2, "reach=-1 grows across ramp and entire upper terrace");
	}

	// Ramp directly on the 5x5 outer ring starts at depth 1 (1 more cell at reach=2, blocked at reach=0).
	{
		Grid g2(15, 11, 3, 5, 2, true);
		for (int y = 0; y < g2.H; ++y) {
			for (int x = 0; x < g2.W; ++x) {
				if ((x >= 1 && x <= 5 && y >= 3 && y <= 7) || (y == 5 && x >= 6)) {
					continue;
				}
				g2.Set_Tile(x, y, 17, 2);
			}
		}
		g2.Set_Tile(5, 5, 1, 2); // on 5x5 outer ring (dx=+2, dy=0)
		for (int x = 6; x < g2.W; ++x) {
			g2.Set_Tile(x, 5, RAMP_FLAT, 3);
		}
		g2.Set_Vein(5, 5, 2, true);
		g2.Enqueue(5, 5);
		g2.Run_To_End(2);
		std::vector<int> d2;
		g2.Compute_Depths(2, d2);

		Grid g0(15, 11, 3, 5, 2, true);
		g0.Set_Tile(5, 5, 1, 2);
		g0.Set_Tile(6, 5, RAMP_FLAT, 3);
		g0.Set_Vein(5, 5, 2, true);
		g0.Enqueue(5, 5);
		g0.Run_To_End(0);
		Check(d2[static_cast<std::size_t>(g2.Idx(5, 5))] == 1 && g2.Vein_At(6, 5) == 2 && g2.Vein_At(7, 5) == 0 && g0.Vein_At(6, 5) == 0,
			"ramp on 5x5 outer ring starts at depth 1 (reach=2 takes 1 more, reach=0 blocks)");
	}

	// Un-ramped 1-level height step counts as depth 1; 2-level height step is blocked.
	{
		Grid g(15, 11, 3, 5, 2, true);
		for (int y = 0; y < g.H; ++y) {
			for (int x = 0; x < g.W; ++x) {
				if ((x >= 1 && x <= 5 && y >= 3 && y <= 7) || (y == 5 && x >= 6) || (y == 7 && x >= 6)) {
					continue;
				}
				g.Set_Tile(x, y, 17, 2);
			}
		}
		// Row y=5: un-ramped 1-level step at x=7 -> depth 1 at x=7, depth 2 at x=8, stops before x=9.
		for (int x = 7; x < g.W; ++x) {
			g.Set_Tile(x, 5, RAMP_FLAT, 3);
		}
		// Row y=7: un-ramped 2-level step at x=7 -> blocked from becoming solid by |dh| >= 2.
		for (int x = 7; x < g.W; ++x) {
			g.Set_Tile(x, 7, RAMP_FLAT, 4);
		}
		g.Seed_Ring(2);
		g.Run_To_End(2);
		Check(g.Vein_At(7, 5) == 2 && g.Vein_At(8, 5) == 2 && g.Vein_At(9, 5) == 0 && !g.Claimed_At(7, 7) && g.Vein_At(7, 7) < 2,
			"un-ramped 1-level step counts as depth 1 and 2-level step is blocked");
	}

	// Small hill bypassed on flat ground: hill path caps at depth 2, then flat wrap-around lowers depth and unlocks far flat side.
	{
		Grid g(17, 11, 3, 5, 2, true);
		g.Set_Tile(7, 5, RAMP_FLAT, 3); // single raised cell directly ahead
		// Block the direct side cells beside (8,5) initially with double ramps only past x=10? No, keep everything clear except walls on far edges.
		std::vector<int> depths;
		g.Seed_Ring(2);
		g.Compute_Depths(2, depths);

		// Drive straight over the hill first: (5,5) -> (6,5) -> (7,5) -> (8,5).
		g.Step_Cell({ 5, 5 }, 2, depths);
		g.Step_Cell({ 6, 5 }, 2, depths);
		g.Step_Cell({ 7, 5 }, 2, depths);
		g.Step_Cell({ 8, 5 }, 2, depths);
		bool const capped_initially = (g.Vein_At(7, 5) == 2) && (g.Vein_At(8, 5) == 2) && (g.Vein_At(9, 5) == 0) &&
			(depths[static_cast<std::size_t>(g.Idx(8, 5))] == 2);

		// Wrap flat veins around y=3 from (5,3) to (9,3) down to (9,5).
		int improved_count = 0;
		std::vector<VeinSlope::CellPos> improved_cells;
		for (int x = 5; x <= 9; ++x) {
			g.Step_Cell({ x, 3 }, 2, depths, true, &improved_count, &improved_cells);
		}
		g.Step_Cell({ 9, 4 }, 2, depths, true, &improved_count, &improved_cells);
		g.Step_Cell({ 9, 5 }, 2, depths, true, &improved_count, &improved_cells);
		bool const improved_8_5 = std::any_of(improved_cells.begin(), improved_cells.end(),
			[](VeinSlope::CellPos const & p) { return p.X == 8 && p.Y == 5; }) &&
			(depths[static_cast<std::size_t>(g.Idx(8, 5))] == 0);
		while (!g.Queue.empty()) {
			VeinSlope::CellPos const cur = g.Queue.front();
			g.Queue.pop_front();
			g.Step_Cell(cur, 2, depths, true, &improved_count, &improved_cells);
		}
		Check(capped_initially && improved_count > 0 && improved_8_5 && g.Vein_At(12, 5) == 2 && g.Vein_At(15, 5) == 2,
			"flat wrap-around improves depth on capped cell and unlocks far flat ground");
	}

	// Ridge with no flat path around stops after reach=2 even though far side has the same height.
	{
		Grid g(15, 11, 3, 5, 2, true);
		for (int y = 0; y < g.H; ++y) {
			g.Set_Tile(7, y, 1, 2); // full-height ridge across the whole map
		}
		g.Seed_Ring(2);
		g.Run_To_End(2);
		Check(g.Vein_At(6, 5) == 2 && g.Vein_At(7, 5) == 2 && g.Vein_At(8, 5) == 2 && g.Vein_At(9, 5) == 0 && g.Vein_At(12, 5) == 0,
			"ridge with no flat bypass stops after reach=2 even at same height beyond");
	}

	// Preplaced veins past reach=2 stay claimed/retained without expanding; harvest at depth 3 does not requeue, depth 2 does.
	{
		Grid g(15, 11, 3, 5, 2, true);
		for (int y = 0; y < g.H; ++y) {
			for (int x = 0; x < g.W; ++x) {
				if ((x >= 1 && x <= 5 && y >= 3 && y <= 7) || (y == 5 && x >= 6)) {
					continue;
				}
				g.Set_Tile(x, y, 17, 2);
			}
		}
		g.Set_Tile(7, 5, 1, 2);
		for (int x = 8; x < g.W; ++x) {
			g.Set_Tile(x, 5, RAMP_FLAT, 3);
		}
		// Preplace ring + corridor out to x=10 (depth 4).
		for (int dy = -2; dy <= 2; ++dy) {
			for (int dx = -2; dx <= 2; ++dx) {
				if (dx > -2 && dx < 2 && dy > -2 && dy < 2) {
					continue;
				}
				g.Set_Vein(3 + dx, 5 + dy, 2, false);
			}
		}
		for (int x = 6; x <= 10; ++x) {
			g.Set_Vein(x, 5, 2, false);
		}
		g.Build_Growth_Queue_Sim(2);
		bool const retained = g.Claimed_At(9, 5) && g.Claimed_At(10, 5);
		bool const queued_ok = g.Queued_At(8, 5) && !g.Queued_At(9, 5) && !g.Queued_At(10, 5);
		bool const requeue_d2 = g.Harvest_Requeues(8, 5, 2);
		bool const requeue_d3 = g.Harvest_Requeues(9, 5, 2);
		g.Run_To_End(2);
		Check(retained && queued_ok && requeue_d2 && !requeue_d3 && g.Vein_At(10, 5) == 2 && g.Vein_At(11, 5) == 0,
			"preplaced veins past reach stay claimed without growing; harvest obeys reach");
	}

	std::printf("%s\n", Failures == 0 ? "ALL PASSED" : "SOME FAILED");
	return Failures == 0 ? 0 : 1;
}
