/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The branch tree of a veinhole's patch, worked out on the drawing side (render only; the simulation is only read).
//
// A cheapest-path search (Dijkstra) over the 8-connected vein cells of one hole, from the hole's own cell. Every step costs a
// small integer taken from a hash of the cell it enters and the direction it enters by, spread wide (0.35 to 2.75 in units
// of 1/100), so that the cheapest routes wander, merge into trunks and split again instead of running straight out from the
// hole in rays. Each reached cell gets the direction toward its parent, its depth in steps along its tree path, the size of the
// subtree below it, the cost of the path and its length from the hole in screen pixels. A cell the search never reaches has no
// node: it is an orphan of the tree. The search takes the hole's membership test as a callback, so ownership stays with the
// caller (veinowner.h).
//
// The result depends on nothing but the member cells and the hole's cell: costs are integers from a fixed hash, and ties are
// broken by lower cost, then lower cell index (row, then column), then direction order.

#pragma once

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <queue>
#include <unordered_map>
#include <vector>

namespace VeinTree {

// The eight neighbour offsets, in direction order (the last tie-break): the four cardinal steps first.
inline constexpr int DIR_COUNT = 8;
inline constexpr int DIR_DX[DIR_COUNT] = { 1, 0, -1, 0, 1, -1, -1, 1 };
inline constexpr int DIR_DY[DIR_COUNT] = { 0, 1, 0, -1, 1, 1, -1, -1 };

// Screen length of one step (cell width 48, height 24: +x is (24, 12), +y is (-24, 12)).
inline constexpr float STEP_PX[DIR_COUNT] = { 26.832816f, 26.832816f, 26.832816f, 26.832816f, 24.0f, 48.0f, 24.0f, 48.0f };

// Cost of one step, in hundredths of a unit: STEP_COST_MIN + a hash of the entered cell and the direction in 0 .. STEP_COST_SPREAD.
// (0.35 + 2.4 x hash, the values the sketch of 2026-12-12 used.)
inline constexpr int STEP_COST_MIN = 35;
inline constexpr int STEP_COST_SPREAD = 240;

// The cost of the step that enters cell (x, y) travelling in direction k. Pure integer arithmetic, the same on every machine.
inline int Step_Cost(int x, int y, int k)
{
	uint32_t h = uint32_t(x) * 0x9E3779B1u ^ uint32_t(y) * 0x85EBCA77u ^ uint32_t(k + 1) * 0xC2B2AE3Du;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return STEP_COST_MIN + int((h >> 8) % uint32_t(STEP_COST_SPREAD + 1));
}

// The direction index that points back the way direction k came.
inline constexpr int Opposite(int k)
{
	return (k < 4) ? ((k + 2) & 3) : (4 + (((k - 4) + 2) & 3));
}

// The 16-way screen direction (0 east, 4 south, 8 west, 12 north: clockwise on screen, as fs_gpusprite.sc reads it) nearest to
// a step of (dx, dy) cells.
inline int Screen_Dir16(int dx, int dy)
{
	float const sx = 24.0f * float(dx - dy);
	float const sy = 12.0f * float(dx + dy);
	float const a = std::atan2(sy, sx);
	int const k = int(std::lround(a / 0.39269908f));
	return ((k % 16) + 16) % 16;
}

struct Node
{
	int Hole;			// The id the hole was added with.
	int Depth;			// Steps along the tree path from the hole's cell (the hole's own cell is 0; a parent is always one less).
	int Cost;			// Cost of the cheapest path from the hole's cell, in hundredths of a unit (Step_Cost summed; 0 for the hole's cell).
	int Subtree;		// Cells in the subtree below this one, itself included.
	int ToParent;		// Direction index (DIR_DX, DIR_DY) from this cell to its parent; -1 for the hole's cell.
	float Reach;		// Screen pixels along the tree from the hole's cell.
};

class Forest
{
public:
	void Clear(void)
	{
		_Nodes.clear();
		_Xs.clear();
		_Ys.clear();
		_Parents.clear();
		_Index.clear();
		_Max_Depths.clear();
	}

	// Adds the tree of hole `hole` rooted at (root_x, root_y). is_member(x, y) says whether a neighbouring cell is part of
	// this hole's patch. A cell already in the forest (another hole's, or reached earlier) is never taken again. Nodes are
	// stored in the order the search settled them, so a parent always comes before its children.
	template <class Member>
	void Add_Hole(int hole, int root_x, int root_y, Member is_member)
	{
		if (_Index.find(Key(root_x, root_y)) != _Index.end()) {
			return;
		}
		size_t const first = _Nodes.size();
		Push(Node{ hole, 0, 0, 1, -1, 0.0f }, root_x, root_y, -1);

		std::priority_queue<Candidate, std::vector<Candidate>, Later> open;
		auto relax = [&](size_t from) {
			int const x = _Xs[from];
			int const y = _Ys[from];
			Node const parent = _Nodes[from];
			for (int k = 0; k < DIR_COUNT; ++k) {
				int const nx = x + DIR_DX[k];
				int const ny = y + DIR_DY[k];
				if (_Index.find(Key(nx, ny)) != _Index.end() || !is_member(nx, ny)) {
					continue;
				}
				open.push(Candidate{ parent.Cost + Step_Cost(nx, ny, k), Key(nx, ny), k, int(from) });
			}
		};
		relax(first);
		while (!open.empty()) {
			Candidate const c = open.top();
			open.pop();
			if (_Index.find(c.Cell) != _Index.end()) {
				continue;		// Settled already by a cheaper (or equal and earlier) route.
			}
			Node const parent = _Nodes[size_t(c.Parent)];
			int const nx = int(int16_t(c.Cell & 0xFFFF));
			int const ny = int(int16_t(c.Cell >> 16));
			Push(Node{ hole, parent.Depth + 1, c.Cost, 1, Opposite(c.Dir), parent.Reach + STEP_PX[c.Dir] }, nx, ny, c.Parent);
			relax(_Nodes.size() - 1);
		}
		int deepest = 0;
		for (size_t i = _Nodes.size(); i-- > first + 1;) {
			_Nodes[size_t(_Parents[i])].Subtree += _Nodes[i].Subtree;
		}
		for (size_t i = first; i < _Nodes.size(); ++i) {
			if (_Nodes[i].Depth > deepest) {
				deepest = _Nodes[i].Depth;
			}
		}
		if (size_t(hole) >= _Max_Depths.size() && hole >= 0) {
			_Max_Depths.resize(size_t(hole) + 1, 0);
		}
		if (hole >= 0) {
			_Max_Depths[size_t(hole)] = deepest;
		}
	}

	// The node of a cell, or null if the cell is in no tree.
	Node const * Find(int x, int y) const
	{
		auto it = _Index.find(Key(x, y));
		return (it == _Index.end()) ? nullptr : &_Nodes[size_t(it->second)];
	}

	// The greatest depth of hole `hole`'s tree (0 if it has none).
	int Max_Depth(int hole) const
	{
		return (hole >= 0 && size_t(hole) < _Max_Depths.size()) ? _Max_Depths[size_t(hole)] : 0;
	}

	size_t Size(void) const { return _Nodes.size(); }

private:
	// A route to a cell not yet settled: the cell's key, the direction of the last step and the node it came from.
	struct Candidate
	{
		int Cost;
		uint32_t Cell;
		int Dir;
		int Parent;
	};

	// Orders the open list: lowest cost first, then lowest cell index (row, then column), then direction order.
	struct Later
	{
		bool operator()(Candidate const & a, Candidate const & b) const
		{
			if (a.Cost != b.Cost) {
				return a.Cost > b.Cost;
			}
			if (a.Cell != b.Cell) {
				return a.Cell > b.Cell;
			}
			return a.Dir > b.Dir;
		}
	};

	static uint32_t Key(int x, int y)
	{
		return (uint32_t(y & 0xFFFF) << 16) | uint32_t(x & 0xFFFF);
	}

	void Push(Node const & node, int x, int y, int parent)
	{
		_Index.emplace(Key(x, y), int(_Nodes.size()));
		_Nodes.push_back(node);
		_Xs.push_back(x);
		_Ys.push_back(y);
		_Parents.push_back(parent);
	}

	std::vector<Node> _Nodes;
	std::vector<int> _Xs;
	std::vector<int> _Ys;
	std::vector<int> _Parents;
	std::unordered_map<uint32_t, int> _Index;
	std::vector<int> _Max_Depths;
};

}
