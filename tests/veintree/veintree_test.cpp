/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The branch tree of a veinhole's patch (veintree.h): cheapest-path parents, determinism, connectivity, depth, parent directions,
// subtree sizes, orphans, two holes meeting, a rebuild after cells are removed, and a solid patch not being all straight rays.

#include "veintree.h"

#include <cstdio>
#include <algorithm>
#include <cmath>
#include <map>
#include <set>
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

using Cells = std::set<std::pair<int, int>>;

// A patch: the cells that are vein cells, each owned by the hole given in `owner` (default hole 0).
struct Patch
{
	Cells Veins;
	std::map<std::pair<int, int>, int> Owner;

	void Add(int x, int y, int hole = 0)
	{
		Veins.insert({ x, y });
		Owner[{ x, y }] = hole;
	}
	void Remove(int x, int y)
	{
		Veins.erase({ x, y });
		Owner.erase({ x, y });
	}
	bool Member(int x, int y, int hole) const
	{
		auto it = Owner.find({ x, y });
		return Veins.count({ x, y }) != 0 && it != Owner.end() && it->second == hole;
	}
};

void Build_One(VeinTree::Forest & f, Patch const & p, int hole, int rx, int ry)
{
	f.Add_Hole(hole, rx, ry, [&](int x, int y) { return p.Member(x, y, hole); });
}

// Every node except the root has a parent in the forest that is a neighbour along ToParent, one step shallower, with the cost and
// reach of the step added; and every subtree size is one plus the sizes of the cells that name the cell as parent.
bool Tree_Consistent(VeinTree::Forest const & f, Cells const & cells, int hole)
{
	std::map<std::pair<int, int>, int> children;
	for (auto const & c : cells) {
		VeinTree::Node const * n = f.Find(c.first, c.second);
		if (n == nullptr || n->Hole != hole || n->ToParent < 0) {
			continue;
		}
		int const k = VeinTree::Opposite(n->ToParent);	// The direction the parent stepped to enter this cell.
		int const px = c.first + VeinTree::DIR_DX[n->ToParent];
		int const py = c.second + VeinTree::DIR_DY[n->ToParent];
		VeinTree::Node const * p = f.Find(px, py);
		if (p == nullptr || p->Hole != hole || p->Depth != n->Depth - 1) {
			return false;
		}
		if (n->Cost != p->Cost + VeinTree::Step_Cost(c.first, c.second, k)) {
			return false;
		}
		if (std::fabs(n->Reach - (p->Reach + VeinTree::STEP_PX[k])) > 0.01f) {
			return false;
		}
		children[{ px, py }] += n->Subtree;
	}
	for (auto const & c : cells) {
		VeinTree::Node const * n = f.Find(c.first, c.second);
		if (n != nullptr && n->Hole == hole && n->Subtree != 1 + children[c]) {
			return false;
		}
	}
	return true;
}

// The cheapest cost from (rx, ry) to every cell by plain repeated relaxation (Bellman-Ford), to compare with the search.
std::map<std::pair<int, int>, int> Brute_Costs(Cells const & cells, int rx, int ry)
{
	std::map<std::pair<int, int>, int> cost;
	cost[{ rx, ry }] = 0;
	for (bool changed = true; changed;) {
		changed = false;
		for (auto const & c : cells) {
			for (int k = 0; k < VeinTree::DIR_COUNT; ++k) {
				std::pair<int, int> const to{ c.first + VeinTree::DIR_DX[k], c.second + VeinTree::DIR_DY[k] };
				auto from = cost.find(c);
				if (from == cost.end() || cells.count(to) == 0) {
					continue;
				}
				int const v = from->second + VeinTree::Step_Cost(to.first, to.second, k);
				auto at = cost.find(to);
				if (at == cost.end() || v < at->second) {
					cost[to] = v;
					changed = true;
				}
			}
		}
	}
	return cost;
}

// How a patch is routed: the mean number of direction changes on the path from a cell to the hole, and the share of cells whose
// whole path is one straight run (a ray).
struct Wander
{
	double MeanBends;
	double RayShare;
};

Wander Measure_Wander(VeinTree::Forest const & f, Cells const & cells)
{
	double bends = 0.0;
	int rays = 0;
	int count = 0;
	for (auto const & c : cells) {
		VeinTree::Node const * n = f.Find(c.first, c.second);
		if (n == nullptr || n->ToParent < 0) {
			continue;
		}
		int x = c.first;
		int y = c.second;
		int last = -1;
		int changes = 0;
		while (n != nullptr && n->ToParent >= 0) {
			if (last >= 0 && n->ToParent != last) {
				changes++;
			}
			last = n->ToParent;
			x += VeinTree::DIR_DX[n->ToParent];
			y += VeinTree::DIR_DY[n->ToParent];
			n = f.Find(x, y);
		}
		bends += changes;
		rays += (changes == 0) ? 1 : 0;
		count++;
	}
	return { bends / double(std::max(count, 1)), double(rays) / double(std::max(count, 1)) };
}

// Plain breadth-first depth with the same cells, for the contrast measure: the paths a BFS would choose, as the first version drew.
Wander Measure_Bfs_Wander(Cells const & cells, int rx, int ry)
{
	std::map<std::pair<int, int>, int> parent_dir;
	std::vector<std::pair<int, int>> queue{ { rx, ry } };
	parent_dir[{ rx, ry }] = -1;
	for (size_t head = 0; head < queue.size(); ++head) {
		for (int k = 0; k < VeinTree::DIR_COUNT; ++k) {
			std::pair<int, int> const to{ queue[head].first + VeinTree::DIR_DX[k], queue[head].second + VeinTree::DIR_DY[k] };
			if (cells.count(to) == 0 || parent_dir.count(to) != 0) {
				continue;
			}
			parent_dir[to] = VeinTree::Opposite(k);
			queue.push_back(to);
		}
	}
	double bends = 0.0;
	int rays = 0;
	int count = 0;
	for (auto const & c : cells) {
		auto it = parent_dir.find(c);
		if (it == parent_dir.end() || it->second < 0) {
			continue;
		}
		int x = c.first;
		int y = c.second;
		int last = -1;
		int changes = 0;
		while (parent_dir[{ x, y }] >= 0) {
			int const d = parent_dir[{ x, y }];
			if (last >= 0 && d != last) {
				changes++;
			}
			last = d;
			x += VeinTree::DIR_DX[d];
			y += VeinTree::DIR_DY[d];
		}
		bends += changes;
		rays += (changes == 0) ? 1 : 0;
		count++;
	}
	return { bends / double(std::max(count, 1)), double(rays) / double(std::max(count, 1)) };
}

}

int main()
{
	// A straight arm east of the hole at (10, 10).
	{
		Patch p;
		for (int x = 11; x <= 15; ++x) {
			p.Add(x, 10);
		}
		VeinTree::Forest f;
		Build_One(f, p, 0, 10, 10);
		Check(f.Size() == 6, "a straight arm: the hole and five cells are in the tree");
		VeinTree::Node const * root = f.Find(10, 10);
		Check(root != nullptr && root->Depth == 0 && root->ToParent == -1, "the hole's cell has depth 0 and no parent");
		VeinTree::Node const * tip = f.Find(15, 10);
		Check(tip != nullptr && tip->Depth == 5, "the tip is five steps from the hole");
		Check(tip != nullptr && VeinTree::DIR_DX[tip->ToParent] == -1 && VeinTree::DIR_DY[tip->ToParent] == 0, "the tip's parent is the cell to its west");
		Check(root != nullptr && root->Subtree == 6, "the hole's subtree is every cell");
		VeinTree::Node const * mid = f.Find(12, 10);
		Check(mid != nullptr && mid->Subtree == 4, "a cell mid-arm carries itself and the three beyond it");
		Check(tip != nullptr && tip->Subtree == 1, "a tip is a subtree of one");
		Check(f.Max_Depth(0) == 5, "the greatest depth is 5");
		Check(tip != nullptr && std::fabs(tip->Reach - 5.0f * VeinTree::STEP_PX[0]) < 0.01f, "the reach is the sum of the step lengths in pixels");
		Check(Tree_Consistent(f, p.Veins, 0), "a straight arm: parents, depths, costs and subtree sizes agree");
	}

	// 8-connected: a diagonal chain is reached, one step per cell.
	{
		Patch p;
		for (int i = 1; i <= 4; ++i) {
			p.Add(10 + i, 10 + i);
		}
		VeinTree::Forest f;
		Build_One(f, p, 0, 10, 10);
		VeinTree::Node const * tip = f.Find(14, 14);
		Check(tip != nullptr && tip->Depth == 4, "a diagonal chain is connected, a step per cell");
		Check(tip != nullptr && VeinTree::DIR_DX[tip->ToParent] == -1 && VeinTree::DIR_DY[tip->ToParent] == -1, "a diagonal step points back along the diagonal");
		Check(tip != nullptr && std::fabs(tip->Reach - 4.0f * 24.0f) < 0.01f, "a (1, 1) step is 24 px on screen");
	}

	// A cell beside a cardinal route is reached by whichever route is cheapest: directly from the hole, or round the corner.
	{
		Patch p;
		p.Add(11, 10);
		p.Add(10, 11);
		p.Add(11, 11);
		VeinTree::Forest f;
		Build_One(f, p, 0, 10, 10);
		VeinTree::Node const * n = f.Find(11, 11);
		int const direct = VeinTree::Step_Cost(11, 11, 4);
		int const round_a = VeinTree::Step_Cost(11, 10, 0) + VeinTree::Step_Cost(11, 11, 1);
		int const round_b = VeinTree::Step_Cost(10, 11, 1) + VeinTree::Step_Cost(11, 11, 0);
		int const cheapest = std::min(direct, std::min(round_a, round_b));
		Check(n != nullptr && n->Cost == cheapest, "a corner cell takes the cheapest of its three routes");
		Check(n != nullptr && n->Depth == ((direct == cheapest) ? 1 : 2), "and its depth is the number of steps of that route");
		Check(Tree_Consistent(f, p.Veins, 0), "the corner patch is consistent");
	}

	// Orphans: a cell with no path to the hole has no node.
	{
		Patch p;
		for (int x = 11; x <= 13; ++x) {
			p.Add(x, 10);
		}
		p.Add(20, 20);
		p.Add(21, 20);
		VeinTree::Forest f;
		Build_One(f, p, 0, 10, 10);
		Check(f.Find(13, 10) != nullptr, "the connected arm is in the tree");
		Check(f.Find(20, 20) == nullptr && f.Find(21, 20) == nullptr, "an island with no path to the hole is an orphan");
		Check(f.Size() == 4, "only the hole and the arm are in the tree");
	}

	// A gap of one cell cuts the tree.
	{
		Patch p;
		p.Add(11, 10);
		p.Add(13, 10);
		VeinTree::Forest f;
		Build_One(f, p, 0, 10, 10);
		Check(f.Find(11, 10) != nullptr && f.Find(13, 10) == nullptr, "a one-cell gap leaves the far cell unreached");
	}

	// Branching: a Y keeps each arm's subtree apart whatever route the search picks.
	{
		Patch p;
		p.Add(11, 10);
		p.Add(12, 10);
		p.Add(13, 10);
		p.Add(14, 10);
		p.Add(13, 11);
		p.Add(13, 12);
		VeinTree::Forest f;
		Build_One(f, p, 0, 10, 10);
		Check(f.Size() == 7, "a Y-shaped patch is entirely in the tree");
		Check(f.Find(10, 10)->Subtree == 7, "the root's subtree is the whole patch");
		Check(Tree_Consistent(f, p.Veins, 0), "every subtree is one plus the subtrees of its children");
		Check(f.Find(13, 12) != nullptr && f.Find(13, 12)->Subtree == 1, "the end of the side arm is a tip");
		Check(f.Find(11, 10)->Subtree >= 6, "the only link to the hole, (11, 10), carries all the rest");
	}

	// Two holes meeting: each cell goes to the hole that owns it, and a cell owned by hole 1 is never taken by hole 0.
	{
		Patch p;
		for (int x = 11; x <= 14; ++x) {
			p.Add(x, 10, 0);
		}
		for (int x = 15; x <= 18; ++x) {
			p.Add(x, 10, 1);
		}
		VeinTree::Forest f;
		Build_One(f, p, 0, 10, 10);
		Build_One(f, p, 1, 19, 10);
		VeinTree::Node const * a = f.Find(14, 10);
		VeinTree::Node const * b = f.Find(15, 10);
		Check(a != nullptr && a->Hole == 0 && a->Depth == 4, "the last cell of hole 0 belongs to hole 0 at depth 4");
		Check(b != nullptr && b->Hole == 1 && b->Depth == 4, "the first cell of hole 1 belongs to hole 1 at depth 4 from its hole");
		Check(f.Max_Depth(0) == 4 && f.Max_Depth(1) == 4, "each hole keeps its own greatest depth");
		Check(f.Find(10, 10)->Subtree == 5 && f.Find(19, 10)->Subtree == 5, "each tree counts only its own cells");
	}

	// Two holes that both claim every cell: the first one to be added keeps them.
	{
		Patch p;
		for (int x = 11; x <= 13; ++x) {
			p.Add(x, 10, 0);
		}
		VeinTree::Forest f;
		f.Add_Hole(0, 10, 10, [&](int x, int y) { return p.Veins.count({ x, y }) != 0; });
		f.Add_Hole(1, 14, 10, [&](int x, int y) { return p.Veins.count({ x, y }) != 0; });
		VeinTree::Node const * n = f.Find(13, 10);
		Check(n != nullptr && n->Hole == 0 && n->Depth == 3, "a cell both holes could reach stays with the first hole");
		Check(f.Size() == 5, "no cell appears twice in the forest");
	}

	// A rebuild after removals: cells beyond a removed bridge become orphans, the rest keep their depth.
	{
		Patch p;
		for (int x = 11; x <= 16; ++x) {
			p.Add(x, 10);
		}
		VeinTree::Forest f;
		Build_One(f, p, 0, 10, 10);
		Check(f.Find(16, 10) != nullptr && f.Find(16, 10)->Depth == 6, "before: the tip is at depth 6");
		p.Remove(13, 10);
		f.Clear();
		Build_One(f, p, 0, 10, 10);
		Check(f.Find(12, 10) != nullptr && f.Find(12, 10)->Depth == 2, "after a removal: cells before the cut keep their depth");
		Check(f.Find(14, 10) == nullptr && f.Find(16, 10) == nullptr, "after a removal: cells beyond the cut are orphans");
		Check(f.Max_Depth(0) == 2, "after a removal: the greatest depth falls");
		p.Remove(11, 10);
		p.Remove(12, 10);
		f.Clear();
		Build_One(f, p, 0, 10, 10);
		Check(f.Size() == 1 && f.Max_Depth(0) == 0, "with every neighbour gone the tree is the hole's cell alone");
	}

	// A big patch: a filled square of 45 x 45 cells (2025) is searched in one pass and every cell is cheapest-path correct.
	{
		Patch p;
		for (int y = 0; y < 45; ++y) {
			for (int x = 0; x < 45; ++x) {
				p.Add(100 + x, 100 + y);
			}
		}
		VeinTree::Forest f;
		Build_One(f, p, 0, 122, 122);
		Check(f.Size() == 45 * 45, "a filled square of 2025 cells is entirely in the tree");
		Check(f.Find(122, 122)->Subtree == 45 * 45, "the root's subtree is all of it");
		Check(Tree_Consistent(f, p.Veins, 0), "every cell's parent is in the tree one step shallower, with matching cost and subtrees");
	}

	// Cheapest paths: costs equal an independent relaxation of the same step costs, on a ragged patch with holes in it.
	{
		Patch p;
		for (int y = 0; y < 20; ++y) {
			for (int x = 0; x < 20; ++x) {
				if (((x * 7 + y * 13) % 5) != 0 || (x == 10 && y == 10)) {
					p.Add(50 + x, 50 + y);
				}
			}
		}
		VeinTree::Forest f;
		Build_One(f, p, 0, 60, 60);
		auto const brute = Brute_Costs(p.Veins, 60, 60);
		bool same = true;
		bool all_reached = true;
		for (auto const & c : p.Veins) {
			VeinTree::Node const * n = f.Find(c.first, c.second);
			auto it = brute.find(c);
			if ((n == nullptr) != (it == brute.end())) {
				all_reached = false;
			} else if (n != nullptr && n->Cost != it->second) {
				same = false;
			}
		}
		Check(all_reached, "the cells reached are exactly the cells connected to the hole");
		Check(same, "every cell's cost is the cheapest path cost (matches Bellman-Ford)");
		Check(Tree_Consistent(f, p.Veins, 0), "the ragged patch is consistent");
	}

	// Determinism: the same patch builds the same tree, however the cells were added, and a second build in a used forest too.
	{
		Patch a;
		Patch b;
		std::vector<std::pair<int, int>> order;
		for (int y = 0; y < 25; ++y) {
			for (int x = 0; x < 25; ++x) {
				order.push_back({ 200 + x, 200 + y });
			}
		}
		for (auto const & c : order) {
			a.Add(c.first, c.second);
		}
		for (size_t i = order.size(); i-- > 0;) {
			b.Add(order[i].first, order[i].second);
		}
		VeinTree::Forest fa;
		VeinTree::Forest fb;
		Build_One(fa, a, 0, 212, 212);
		Build_One(fb, b, 0, 212, 212);
		fb.Clear();
		Build_One(fb, b, 0, 212, 212);
		bool same = fa.Size() == fb.Size();
		for (auto const & c : a.Veins) {
			VeinTree::Node const * x = fa.Find(c.first, c.second);
			VeinTree::Node const * y = fb.Find(c.first, c.second);
			same = same && x != nullptr && y != nullptr && x->ToParent == y->ToParent && x->Cost == y->Cost && x->Depth == y->Depth && x->Subtree == y->Subtree;
		}
		Check(same, "the same patch gives the same tree (parents, costs, depths, subtrees), in any insertion order");
	}

	// A solid patch is not all straight rays: the paths bend and merge into trunks, unlike a breadth-first search.
	{
		Patch p;
		for (int y = -20; y <= 20; ++y) {
			for (int x = -20; x <= 20; ++x) {
				if (x * x + y * y <= 20 * 20) {
					p.Add(300 + x, 300 + y);
				}
			}
		}
		VeinTree::Forest f;
		Build_One(f, p, 0, 300, 300);
		Wander const w = Measure_Wander(f, p.Veins);
		Wander const bfs = Measure_Bfs_Wander(p.Veins, 300, 300);
		std::printf("    solid disc of %zu cells: cheapest-path %.2f bends, %.1f%% rays; breadth-first %.2f bends, %.1f%% rays\n", p.Veins.size(), w.MeanBends, 100.0 * w.RayShare, bfs.MeanBends, 100.0 * bfs.RayShare);
		Check(w.RayShare < 0.05, "in a solid disc under 5% of the cells sit on a straight ray to the hole");
		Check(w.MeanBends > 3.0 * std::max(bfs.MeanBends, 0.1), "paths bend far more often than breadth-first paths do");
		int branchers = 0;
		std::map<std::pair<int, int>, int> kids;
		for (auto const & c : p.Veins) {
			VeinTree::Node const * n = f.Find(c.first, c.second);
			if (n != nullptr && n->ToParent >= 0) {
				kids[{ c.first + VeinTree::DIR_DX[n->ToParent], c.second + VeinTree::DIR_DY[n->ToParent] }]++;
			}
		}
		for (auto const & k : kids) {
			branchers += (k.second >= 2) ? 1 : 0;
		}
		Check(branchers > 20, "the tree splits: many cells carry two or more branches");
		int biggest = 0;
		for (auto const & c : p.Veins) {
			VeinTree::Node const * n = f.Find(c.first, c.second);
			if (n != nullptr && n->Depth == 1) {
				biggest = std::max(biggest, n->Subtree);
			}
		}
		Check(biggest > int(p.Veins.size()) / 8, "branches merge into trunks: one of the root's neighbours carries over an eighth of the patch");
		Check(Tree_Consistent(f, p.Veins, 0), "the disc is consistent");
	}

	// Directions on screen.
	{
		Check(VeinTree::Opposite(0) == 2 && VeinTree::Opposite(1) == 3 && VeinTree::Opposite(4) == 6 && VeinTree::Opposite(5) == 7 && VeinTree::Opposite(7) == 5, "opposite directions pair up");
		bool inverse = true;
		for (int k = 0; k < VeinTree::DIR_COUNT; ++k) {
			int const o = VeinTree::Opposite(k);
			inverse = inverse && VeinTree::DIR_DX[k] == -VeinTree::DIR_DX[o] && VeinTree::DIR_DY[k] == -VeinTree::DIR_DY[o];
		}
		Check(inverse, "an opposite direction is the negated offset for all eight");
		Check(VeinTree::Screen_Dir16(1, -1) == 0, "(+1, -1) cells runs due east on screen (16-way 0)");
		Check(VeinTree::Screen_Dir16(1, 1) == 4, "(+1, +1) cells runs due south on screen (4)");
		Check(VeinTree::Screen_Dir16(-1, 1) == 8, "(-1, +1) cells runs due west on screen (8)");
		Check(VeinTree::Screen_Dir16(-1, -1) == 12, "(-1, -1) cells runs due north on screen (12)");
		Check(VeinTree::Screen_Dir16(1, 0) == 1, "(+1, 0) cells runs down and to the right on screen (1)");
		Check(VeinTree::Screen_Dir16(0, 1) == 7, "(0, +1) cells runs down and to the left on screen (7)");
		Check(VeinTree::Screen_Dir16(-1, 0) == 9, "(-1, 0) cells runs up and to the left on screen (9)");
		Check(VeinTree::Screen_Dir16(0, -1) == 15, "(0, -1) cells runs up and to the right on screen (15)");
	}

	std::printf("\n%s\n", Failures == 0 ? "all passed" : "FAILED");
	return Failures == 0 ? 0 : 1;
}
