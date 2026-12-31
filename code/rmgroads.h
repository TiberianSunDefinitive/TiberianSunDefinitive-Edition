/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgroadside.h"
#include "rmgsymmetry.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdlib>
#include <functional>
#include <queue>
#include <vector>

// Rules of the random map generator for the roads it lays piece by piece: how the pieces of a set are numbered, the
// cheapest way for a road over the ground, and the pieces of that way, on a turned copy of the map as well. The passes
// of the generator use them through rmgroadlay.h.
//
// Whole numbers only, and nothing here is left to chance: the same ground gives the same road on every machine.

namespace RMGRoads
{
	using RMGRoadside::Offset;
	using RMGRoadside::SIDES;

	// The sides of a cell as numbers, in the order of RMGRoadside::Way. North is the smaller y.
	constexpr int NORTH = 0;
	constexpr int EAST = 1;
	constexpr int SOUTH = 2;
	constexpr int WEST = 3;
	constexpr int NO_SIDE = -1;
	constexpr unsigned ALL_SIDES = 15;

	constexpr unsigned Bit(int side)
	{
		return(1u << side);
	}

	constexpr int Opposite(int side)
	{
		return(side ^ 2);
	}

	constexpr bool Is_Along_X(int side)
	{
		return((side & 1) != 0);
	}

	constexpr Offset Step(int side)
	{
		return(RMGRoadside::Step((RMGRoadside::Way)side));
	}

	// Which side that is on a copy of the map, and the same for a set of sides.
	constexpr int Turned(int side, int copy)
	{
		return(side == NO_SIDE ? NO_SIDE : (int)RMGRoadside::Turned((RMGRoadside::Way)side, copy));
	}

	constexpr unsigned Turned_Sides(unsigned sides, int copy)
	{
		unsigned turned = 0;
		for (int side = 0; side < SIDES; side++) {
			if ((sides & Bit(side)) != 0) turned |= Bit(Turned(side, copy));
		}
		return(turned);
	}


	// The roads there are pieces for: two lanes, one lane, footpaths. In the order of their sets in halfcliff.h.
	enum class Kind : unsigned char { WIDE, NARROW, PATH };
	constexpr int KINDS = 3;

	constexpr int Cells_Wide(Kind kind)
	{
		return(kind == Kind::WIDE ? 2 : 1);
	}

	/*
	 * The pieces of a set, counted from 0: one for each way a road can be open to its sides, then four slopes by the side
	 * that lies high. Footpaths have four more, which run up to another road on a side and widen there.
	 */
	constexpr int NO_PIECE = -1;
	constexpr int SLOPES = 15;
	constexpr int MEETS = 19;
	constexpr int PATH_PIECES = 23;

	constexpr int Piece_For(unsigned open)
	{
		// Bit by bit: N, E, S, W.
		constexpr signed char PIECES[16] = {NO_PIECE, 11, 12, 2, 13, 1, 3, 7, 14, 5, 0, 6, 4, 9, 8, 10};
		return(PIECES[open & ALL_SIDES]);
	}

	constexpr bool Is_Slope(int piece)
	{
		return(piece >= SLOPES && piece < MEETS);
	}

	// The side after which a slope or a meeting piece is named.
	constexpr int Side_Of(int piece)
	{
		return(piece < SLOPES ? NO_SIDE : (piece - SLOPES) % SIDES);
	}

	constexpr unsigned Open_Sides(int piece)
	{
		if (piece >= SLOPES) return(Bit(Side_Of(piece)) | Bit(Opposite(Side_Of(piece))));
		for (unsigned open = 1; open <= ALL_SIDES; open++) {
			if (Piece_For(open) == piece) return(open);
		}
		return(0);
	}

	constexpr int Turned_Piece(int piece, int copy)
	{
		if (piece < SLOPES) return(Piece_For(Turned_Sides(Open_Sides(piece), copy)));
		return(piece - Side_Of(piece) + Turned(Side_Of(piece), copy));
	}

	struct Size
	{
		int Width;
		int Height;
	};

	// A straight piece is one cell long, every other one as long as the road is wide.
	constexpr Size Piece_Size(int piece, int wide)
	{
		unsigned const open = Open_Sides(piece);
		if (open == (Bit(EAST) | Bit(WEST))) return {1, wide};
		if (open == (Bit(NORTH) | Bit(SOUTH))) return {wide, 1};
		return {wide, wide};
	}


	// A cell as a road sees it. Cost 0 is ground no road may touch. High is the side to which a slope rises.
	struct Ground
	{
		unsigned char Cost = 0;
		signed char High = NO_SIDE;
		short Height = 0;
		bool IsWater = false;		// flat bridgeable water (Cost remains 0 so roads never drive onto water)
		bool NearBridge = false;	// within BRIDGE_APART of an existing bridge, or unsuitable for a bridge

		signed char Crossing = NO_SIDE;	// only a straight cut along this axis may cross the planned track

		bool operator==(Ground const & other) const { return((Cost == 0) == (other.Cost == 0) && High == other.High && Height == other.Height); }
	};

	// The part of a map in which a way is looked for.
	struct Field
	{
		int X = 0;
		int Y = 0;
		int Width = 0;
		int Height = 0;
		std::vector<Ground> Cells;

		Field(int x, int y, int width, int height) : X(x), Y(y), Width(width), Height(height), Cells((size_t)width * height) {}

		bool Is_In(int x, int y) const { return(x >= X && y >= Y && x < X + Width && y < Y + Height); }
		Ground & At(int x, int y) { return(Cells[(size_t)(y - Y) * Width + (x - X)]); }
		Ground Look(int x, int y) const { return(Is_In(x, y) ? Cells[(size_t)(y - Y) * Width + (x - X)] : Ground()); }
	};

	/*
	 * What a road begins or ends with, at X, Y. Side is where the road leaves it.
	 *
	 * END		an end piece on free ground
	 * MEET		a footpath's piece that widens on the far side, where it comes to another road
	 * OPEN		nothing: the first piece of the road lies here, and what lies behind it is open to it
	 * JOINT	a piece of a road of the same set, open to the sides Open, that gets one more
	 */
	struct Gate
	{
		enum class What : unsigned char { END, MEET, OPEN, JOINT };
		What Is = What::END;
		int X = 0;
		int Y = 0;
		int Side = NORTH;
		int Cost = 0;
		unsigned Open = 0;
		int Approach = 0;		// cells of an elevated road behind its end block
	};


	// The bridge tile tapers off over four cells. A junction replaces the outer square and the rest goes straight to the bank.
	constexpr Gate Bridge_Joint(int x, int y, Size size, int wide, unsigned open, int side, int cost)
	{
		int const along = (open & (Bit(EAST) | Bit(WEST))) != 0 ? size.Width : size.Height;
		if (open == Bit(WEST)) x += size.Width - wide;
		if (open == Bit(NORTH)) y += size.Height - wide;
		return {Gate::What::JOINT, x, y, side, cost, open, along - wide};
	}

	struct Piece
	{
		int X;
		int Y;
		int Number;

		bool operator==(Piece const & other) const { return(X == other.X && Y == other.Y && Number == other.Number); }
	};

	constexpr int BRIDGE_WATER_MIN = 2;		// narrow water crossing: 2..8 water cells wide
	constexpr int BRIDGE_WATER_MAX = 8;
	constexpr int BRIDGE_APART = 12;		// matches VILLAGE_BRIDGE_APART
	constexpr int BRIDGE_COST = 18;			// extra cost so short dry routes still beat bridging

	// A cardinal timber bridge planned across narrow water: covers near bank abutment, water cells, and far bank abutment.
	struct BridgeSpan
	{
		int X = 0;
		int Y = 0;
		int Width = 0;
		int Height = 0;
		int Dir = EAST;
		int WaterCells = 0;

		bool operator==(BridgeSpan const & other) const
		{
			return(X == other.X && Y == other.Y && Width == other.Width && Height == other.Height && Dir == other.Dir && WaterCells == other.WaterCells);
		}
	};

	// A road as pieces, from one end to the other. From and To are the gates it took, Length counts cells along it.
	struct Plan
	{
		Kind Is = Kind::NARROW;
		std::vector<Piece> Pieces;
		std::vector<BridgeSpan> Bridges;
		int From = -1;
		int To = -1;
		int Length = 0;
		int Cost = 0;
		char const * Refusal = nullptr;
	};

	constexpr int SLOPE_COST = 2;		// beside the cost of the ground, which is 1 where nothing speaks against a road
	constexpr int BEND_COST = 3;
	constexpr int JOINT_COST = 1;


	// A straight piece of a road that runs towards Dir. It lies across the road, X, Y being its upper corner.
	struct Cut
	{
		int X;
		int Y;
		int Dir;
	};

	// The cut by which a road leaves a bend, a junction or an end at X, Y, and where such a block lies ahead of a cut.
	constexpr Cut Cut_From(int x, int y, int side, int wide)
	{
		int const cells = side == EAST || side == SOUTH ? wide : 1;
		return {x + Step(side).X * cells, y + Step(side).Y * cells, side};
	}

	constexpr Offset Block_Ahead(Cut const & cut, int wide)
	{
		int const cells = cut.Dir == EAST || cut.Dir == SOUTH ? 1 : wide;
		return {cut.X + Step(cut.Dir).X * cells, cut.Y + Step(cut.Dir).Y * cells};
	}

	// What the cells of a rectangle cost at the dearest. 0 unless all of them are free and alike.
	inline int Dearest(Field const & field, int x, int y, int width, int height)
	{
		Ground const first = field.Look(x, y);
		int cost = first.Cost;
		for (int i = 0; i < width * height; i++) {
			Ground const ground = field.Look(x + i % width, y + i / width);
			if (ground.Cost == 0 || !(ground == first)) return(0);
			cost = std::max<int>(cost, ground.Cost);
		}
		return(cost);
	}

	// What it costs to lay a cut, 0 where none can lie. A road goes only straight up and down a slope.
	inline int Cut_Cost(Field const & field, int wide, Cut const & cut)
	{
		bool const is_x = Is_Along_X(cut.Dir);
		int const cost = Dearest(field, cut.X, cut.Y, is_x ? 1 : wide, is_x ? wide : 1);
		int const high = field.Look(cut.X, cut.Y).High;
		if (cost == 0 || (high != NO_SIDE && Is_Along_X(high) != is_x)) return(0);
		for (int lane = 0; lane < wide; lane++) {
			int const crossing = field.Look(cut.X + (is_x ? 0 : lane), cut.Y + (is_x ? lane : 0)).Crossing;
			if (crossing != NO_SIDE && (high != NO_SIDE || Is_Along_X(crossing) != is_x)) return(0);
		}
		return(cost + (high != NO_SIDE ? SLOPE_COST : 0));
	}

	// The same for a block that is no straight piece. It lies level.
	inline int Block_Cost(Field const & field, int wide, int x, int y)
	{
		for (int i = 0; i < wide * wide; i++) {
			if (field.Look(x + i % wide, y + i / wide).Crossing != NO_SIDE) return(0);
		}
		return(field.Look(x, y).High == NO_SIDE ? Dearest(field, x, y, wide, wide) * wide : 0);
	}

	// How high the ground lies at an end of a cut.
	inline int Level_At(Field const & field, Cut const & cut, int side)
	{
		Ground const ground = field.Look(cut.X, cut.Y);
		return(ground.Height + (ground.High == side ? 1 : 0));
	}

	// The cut that lies at a gate, running away from it. Its cost is 0 where the gate cannot be used.
	inline Cut Gate_Cut(Field const & field, int wide, Gate const & gate, int & cost)
	{
		cost = 0;
		if (gate.Is == Gate::What::OPEN) {
			Cut const cut = {gate.X, gate.Y, gate.Side};
			if (field.Look(gate.X, gate.Y).High == NO_SIDE) cost = Cut_Cost(field, wide, cut);
			return(cut);
		}
		Cut const cut = Cut_From(gate.X, gate.Y, gate.Side, wide);
		bool const is_joint = gate.Is == Gate::What::JOINT;
		int const block = is_joint ? JOINT_COST : Block_Cost(field, wide, gate.X, gate.Y);
		int const first = Cut_Cost(field, wide, cut);
		Ground const ground = field.Look(gate.X, gate.Y);
		if (block > 0 && first > 0 && ground.High == NO_SIDE && ground.Height == Level_At(field, cut, Opposite(gate.Side)) && !(is_joint && (gate.Open & Bit(gate.Side)) != 0)) {
			cost = block + first;
		}
		return(cut);
	}

	// Adds a block that is open to these sides. Where that is a straight road, it is as many pieces as the road is wide.
	inline void Add_Block(std::vector<Piece> & pieces, int x, int y, unsigned open, int wide)
	{
		int const piece = Piece_For(open);
		Size const size = Piece_Size(piece, wide);
		for (int by = 0; by < wide; by += size.Height) {
			for (int bx = 0; bx < wide; bx += size.Width) {
				pieces.push_back({x + bx, y + by, piece});
			}
		}
	}

	inline void Add_Gate(std::vector<Piece> & pieces, Gate const & gate, int wide)
	{
		if (gate.Is == Gate::What::END) Add_Block(pieces, gate.X, gate.Y, Bit(gate.Side), wide);
		if (gate.Is == Gate::What::MEET) pieces.push_back({gate.X, gate.Y, MEETS + Opposite(gate.Side)});
		if (gate.Is == Gate::What::JOINT) Add_Block(pieces, gate.X, gate.Y, gate.Open | Bit(gate.Side), wide);
	}

	/*
	 * Does no piece lie on another one, or beside one that is not next to it in the row? A road that comes back to itself
	 * would look like a wide one.
	 */
	inline bool Is_Plain(std::vector<Piece> const & pieces, int wide)
	{
		std::vector<std::array<int, 3>> cells;
		for (int i = 0; i < (int)pieces.size(); i++) {
			Size const size = Piece_Size(pieces[i].Number, wide);
			for (int at = 0; at < size.Width * size.Height; at++) {
				int const x = pieces[i].X + at % size.Width;
				int const y = pieces[i].Y + at / size.Width;
				for (std::array<int, 3> const & other : cells) {
					int const away = std::abs(other[0] - x) + std::abs(other[1] - y);
					if (away == 0 || (away == 1 && i - other[2] > wide)) return(false);
				}
				cells.push_back({x, y, i});
			}
		}
		return(true);
	}

	// Probes a cardinal water crossing starting one cell ahead of `cut` (at the near bank abutment):
	// cut (road) -> near_abut (flat clear bank) -> 2..8 flat water cells -> far_abut (flat clear bank) -> far_road (straight cut).
	inline bool Try_Bridge_Ahead(Field const & field, int wide, Cut const & cut, Cut & out_after, BridgeSpan & out_span)
	{
		Ground const own = field.Look(cut.X, cut.Y);
		if (own.Cost == 0 || own.High != NO_SIDE || own.Crossing != NO_SIDE || own.NearBridge) return(false);
		bool const is_x = Is_Along_X(cut.Dir);
		Offset const step = Step(cut.Dir);
		int const row_w = is_x ? 1 : wide;
		int const row_h = is_x ? wide : 1;
		int const level = own.Height;

		auto row_flat_clear = [&](int rx, int ry) {
			if (Dearest(field, rx, ry, row_w, row_h) == 0) return(false);
			for (int i = 0; i < wide; i++) {
				Ground const g = field.Look(rx + (is_x ? 0 : i), ry + (is_x ? i : 0));
				if (g.High != NO_SIDE || g.Crossing != NO_SIDE || g.Height != level || g.NearBridge) return(false);
			}
			return(true);
		};
		auto row_water = [&](int rx, int ry) {
			for (int i = 0; i < wide; i++) {
				Ground const g = field.Look(rx + (is_x ? 0 : i), ry + (is_x ? i : 0));
				if (!g.IsWater || g.Cost != 0 || g.High != NO_SIDE || g.Crossing != NO_SIDE || g.Height != level || g.NearBridge) return(false);
			}
			return(true);
		};

		int const near_x = cut.X + step.X;
		int const near_y = cut.Y + step.Y;
		if (!row_flat_clear(near_x, near_y)) return(false);

		int water = 0;
		int wx = near_x + step.X;
		int wy = near_y + step.Y;
		while (water < BRIDGE_WATER_MAX && row_water(wx, wy)) {
			water++;
			wx += step.X;
			wy += step.Y;
		}
		if (water < BRIDGE_WATER_MIN || water > BRIDGE_WATER_MAX) return(false);

		int const far_x = wx;
		int const far_y = wy;
		if (!row_flat_clear(far_x, far_y)) return(false);

		Cut const after = {far_x + step.X, far_y + step.Y, cut.Dir};
		int const after_cost = Cut_Cost(field, wide, after);
		if (after_cost == 0 || Level_At(field, after, Opposite(cut.Dir)) != level) return(false);
		if (field.Look(after.X, after.Y).NearBridge) return(false);

		int const x0 = std::min(near_x, far_x);
		int const y0 = std::min(near_y, far_y);
		int const span_len = water + 2;
		out_after = after;
		out_span = BridgeSpan{x0, y0, is_x ? span_len : wide, is_x ? wide : span_len, cut.Dir, water};
		return(true);
	}

	/*
	 * Finds the cheapest way from one of the gates to one of the others: straight pieces and bends, two bends never side
	 * by side. False without one, or when it would be longer than so many cells. Of two ways that cost the same it is
	 * always the same one: the search goes by cost, then by the order in which it found a place.
	 * When allow_water_bridges is set (and kind != PATH), cardinal crossings of 2..8 water cells between flat banks are allowed.
	 */
	inline bool Find_Way(Field const & field, Kind kind, std::vector<Gate> const & from, std::vector<Gate> const & to, int most, Plan & plan, bool allow_water_bridges = false)
	{
		struct Node
		{
			int Cost = INT_MAX;
			int Before = -1;		// a place, or below -1 the gate it began at
			int Goal = -1;
		};

		int const wide = Cells_Wide(kind);
		bool const use_bridges = allow_water_bridges && kind != Kind::PATH;
		std::vector<Node> nodes(field.Cells.size() * SIDES);
		std::priority_queue<std::array<int, 3>, std::vector<std::array<int, 3>>, std::greater<std::array<int, 3>>> open;
		int order = 0;

		auto place = [&](Cut const & cut) { return(((cut.Y - field.Y) * field.Width + (cut.X - field.X)) * SIDES + cut.Dir); };
		auto cut_at = [&](int node) {
			int const cell = node / SIDES;
			return(Cut{field.X + cell % field.Width, field.Y + cell / field.Width, node % SIDES});
		};
		auto reach = [&](Cut const & cut, int cost, int before) {
			Node & node = nodes[place(cut)];
			if (cost < node.Cost) {
				node.Cost = cost;
				node.Before = before;
				open.push({cost, order++, place(cut)});
			}
		};

		plan = Plan();
		plan.Is = kind;
		bool has_goal = false;
		for (int i = 0; i < (int)to.size(); i++) {
			int cost;
			Cut cut = Gate_Cut(field, wide, to[i], cost);
			if (cost == 0) continue;
			has_goal = true;
			cut.Dir = Opposite(cut.Dir);
			int & goal = nodes[place(cut)].Goal;
			if (goal < 0 || to[i].Cost < to[goal].Cost) goal = i;
		}
		if (!has_goal) {
			plan.Refusal = "target blocked";
			return(false);
		}
		for (int i = 0; i < (int)from.size(); i++) {
			int cost;
			Cut const cut = Gate_Cut(field, wide, from[i], cost);
			if (cost > 0) reach(cut, cost + from[i].Cost, -2 - i);
		}

		if (open.empty()) {
			plan.Refusal = "source blocked";
			return(false);
		}
		int best = INT_MAX;
		int last = -1;
		while (!open.empty() && open.top()[0] < best) {
			int const cost = open.top()[0];
			int const at = open.top()[2];
			open.pop();
			if (cost > nodes[at].Cost) continue;
			int const goal = nodes[at].Goal;
			if (goal >= 0 && cost + to[goal].Cost < best) {
				best = cost + to[goal].Cost;
				last = at;
			}

			Cut const cut = cut_at(at);
			int const level = Level_At(field, cut, cut.Dir);
			Cut const ahead = {cut.X + Step(cut.Dir).X, cut.Y + Step(cut.Dir).Y, cut.Dir};
			int const straight = Cut_Cost(field, wide, ahead);
			if (straight > 0 && Level_At(field, ahead, Opposite(ahead.Dir)) == level) reach(ahead, cost + straight, at);

			if (use_bridges && field.Look(cut.X, cut.Y).High == NO_SIDE) {
				Cut after_bridge;
				BridgeSpan span;
				if (Try_Bridge_Ahead(field, wide, cut, after_bridge, span)) {
					int const after_cost = Cut_Cost(field, wide, after_bridge);
					reach(after_bridge, cost + BRIDGE_COST + span.WaterCells * 2 + after_cost, at);
				}
			}

			Offset const block = Block_Ahead(cut, wide);
			int const bend = Block_Cost(field, wide, block.X, block.Y);
			if (bend == 0 || field.Look(block.X, block.Y).Height != level) continue;
			for (int turn = 1; turn < SIDES; turn += 2) {
				Cut const next = Cut_From(block.X, block.Y, (cut.Dir + turn) % SIDES, wide);
				int const after = Cut_Cost(field, wide, next);
				if (after > 0 && Level_At(field, next, Opposite(next.Dir)) == level) reach(next, cost + bend + BEND_COST + after, at);
			}
		}
		if (last < 0) {
			plan.Refusal = "no continuous route";
			return(false);
		}

		std::vector<int> way(1, last);
		while (nodes[way.back()].Before >= 0) way.push_back(nodes[way.back()].Before);
		std::reverse(way.begin(), way.end());
		plan.From = -2 - nodes[way[0]].Before;
		plan.To = nodes[last].Goal;
		plan.Cost = best;

		Add_Gate(plan.Pieces, from[plan.From], wide);
		plan.Length += from[plan.From].Is == Gate::What::OPEN ? 0 : wide;
		for (int i = 0; i < (int)way.size(); i++) {
			Cut const cut = cut_at(way[i]);
			if (i > 0) {
				Cut const before = cut_at(way[i - 1]);
				if (before.Dir != cut.Dir) {
					Offset const block = Block_Ahead(before, wide);
					Add_Block(plan.Pieces, block.X, block.Y, Bit(Opposite(before.Dir)) | Bit(cut.Dir), wide);
					plan.Length += wide;
				} else if (std::abs(cut.X - before.X) + std::abs(cut.Y - before.Y) > 1) {
					Cut after_bridge;
					BridgeSpan span;
					if (!Try_Bridge_Ahead(field, wide, before, after_bridge, span) || after_bridge.X != cut.X || after_bridge.Y != cut.Y) {
						return(false);
					}
					for (BridgeSpan const & prev : plan.Bridges) {
						int const gap_x = std::max(0, std::max(prev.X - (span.X + span.Width), span.X - (prev.X + prev.Width)));
						int const gap_y = std::max(0, std::max(prev.Y - (span.Y + span.Height), span.Y - (prev.Y + prev.Height)));
						if (std::max(gap_x, gap_y) < BRIDGE_APART) return(false);
					}
					plan.Bridges.push_back(span);
					plan.Length += span.WaterCells + 2;
				}
			}
			int const high = field.Look(cut.X, cut.Y).High;
			plan.Pieces.push_back({cut.X, cut.Y, high != NO_SIDE ? SLOPES + high : Piece_For(Bit(cut.Dir) | Bit(Opposite(cut.Dir)))});
			plan.Length++;
		}
		Add_Gate(plan.Pieces, to[plan.To], wide);
		plan.Length += to[plan.To].Is == Gate::What::OPEN ? 0 : wide;
		if (plan.Length > most) plan.Refusal = "too long";
		else if (!Is_Plain(plan.Pieces, wide)) plan.Refusal = "doubles back";
		return(plan.Refusal == nullptr);
	}


	// Replace the entire fading tile when the road goes on. Its inner cells are already reserved, outside the new road's length.
	inline void Join_Approach(std::vector<Piece> & pieces, Gate const & gate, int wide, bool first)
	{
		if (gate.Approach <= 0) return;
		int const dx = gate.Open == Bit(EAST) ? 1 : gate.Open == Bit(WEST) ? -1 : 0;
		int const dy = gate.Open == Bit(SOUTH) ? 1 : gate.Open == Bit(NORTH) ? -1 : 0;
		for (int n = 1; n <= gate.Approach; n++) {
			int const x = gate.X + n * dx + (dx > 0 ? wide - 1 : 0);
			int const y = gate.Y + n * dy + (dy > 0 ? wide - 1 : 0);
			pieces.insert(first ? pieces.begin() : pieces.end(), Piece{x, y, dx ? 0 : 1});
		}
	}


	// A piece where it lies on a copy of a symmetric map.
	inline Piece Turned(Piece const & piece, int wide, int center_sum, RMGSymmetry::Mode mode, int copy)
	{
		Size const size = Piece_Size(piece.Number, wide);
		RMGSymmetry::Point const at = RMGSymmetry::Transform_Footprint({piece.X, piece.Y}, size.Width, size.Height, center_sum, mode, copy);
		return {at.X, at.Y, Turned_Piece(piece.Number, copy)};
	}

	// A bridge span where it lies on a copy of a symmetric map.
	inline BridgeSpan Turned(BridgeSpan const & span, int center_sum, RMGSymmetry::Mode mode, int copy)
	{
		bool const is_swapped = (mode == RMGSymmetry::Mode::FourWay) && (copy >= 2);
		RMGSymmetry::Point const at = RMGSymmetry::Transform_Footprint({span.X, span.Y}, span.Width, span.Height, center_sum, mode, copy);
		return {at.X, at.Y, is_swapped ? span.Height : span.Width, is_swapped ? span.Width : span.Height, Turned(span.Dir, copy), span.WaterCells};
	}
}
