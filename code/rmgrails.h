/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "rmgsymmetry.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cstdint>
#include <cstdlib>
#include <queue>
#include <utility>
#include <vector>

// Pure-logic planner and validator for the random map generator's static continuous
// railway corridors (Pacific Northwest and Winter [Taiga/Tundra]).
//
// Whole numbers only; deterministic given the same Grid and candidate order.

namespace RMGRails
{
	using Point = RMGSymmetry::Point;

	constexpr unsigned int SEED_SALT = 0x5241494Cu;		// "RAIL"
	constexpr int CHANCE_PERCENT = 70;					// 65-75% chance on eligible Medium+ maps
	constexpr int MIN_LOCAL_SIDE = 60;					// Excludes Tiny/Small 50x50 maps
	constexpr int START_CLEARANCE = 16;					// Chebyshev cells kept clear of every start
	constexpr int MIN_STRAIGHT_RUN = 2;					// Straight cells required before any 45-degree turn
	constexpr int SELF_GAP_CHEBYSHEV = 3;				// >= 2 non-rail cells between non-local track cells
	constexpr int EDGE_EXTEND = 3;						// Cells past In_Local_Radar, matching Find_Edge
	constexpr int MIN_CORRIDOR_LEN = 20;				// Minimum nodes for a border-to-border line
	constexpr int MIN_LOOP_LEN = 24;					// Minimum nodes for a closed loop

	constexpr int TRUSS_BRIDGE_MIN = 3;					// 4-level gorge/basin NarrowHigh rail truss span
	constexpr int TRUSS_BRIDGE_MAX = 28;
	constexpr int TRUSS_SPAN_MAX = 6;					// Max unsupported span between piers
	constexpr int WATER_BRIDGE_MIN = 2;					// TrainBridgeSet water crossing span
	constexpr int WATER_BRIDGE_MAX = 8;
	constexpr int TUNNEL_MIN = 6;						// PNW 1-lane rail tunnel length (Sets 117/118)
	constexpr int TUNNEL_MAX = 22;

	// Heading indices match FacingType: 0=N, 1=NE, 2=E, 3=SE, 4=S, 5=SW, 6=W, 7=NW.
	constexpr int HEADING_COUNT = 8;
	constexpr int DX[HEADING_COUNT] = { 0, 1, 1, 1, 0, -1, -1, -1 };
	constexpr int DY[HEADING_COUNT] = { -1, -1, 0, 1, 1, 1, 0, -1 };

	constexpr int Wrap_Heading(int h)
	{
		return(((h % HEADING_COUNT) + HEADING_COUNT) % HEADING_COUNT);
	}

	constexpr int Opposite(int h)
	{
		return(Wrap_Heading(h + 4));
	}

	constexpr bool Is_Cardinal(int h)
	{
		return((Wrap_Heading(h) & 1) == 0);
	}

	constexpr bool Is_Diagonal(int h)
	{
		return((Wrap_Heading(h) & 1) != 0);
	}

	// Signed turn step from h1 to h2 in [-3, +4]; valid rail turns are -1, 0, +1.
	constexpr int Turn_Delta(int from_h, int to_h)
	{
		int d = Wrap_Heading(to_h) - Wrap_Heading(from_h);
		if (d > 4) d -= 8;
		if (d < -4) d += 8;
		return(d);
	}

	constexpr bool Is_Valid_Turn(int from_h, int to_h)
	{
		int const d = Turn_Delta(from_h, to_h);
		return(d >= -1 && d <= 1);
	}

	constexpr int Chebyshev(Point a, Point b)
	{
		int const dx = a.X >= b.X ? a.X - b.X : b.X - a.X;
		int const dy = a.Y >= b.Y ? a.Y - b.Y : b.Y - a.Y;
		return(dx > dy ? dx : dy);
	}

	// Medium+ map gate: at least one dimension >= Medium (step 1) and playable sides >= MIN_LOCAL_SIDE.
	constexpr bool Is_Large_Enough(int width_step, int height_step, int local_width, int local_height)
	{
		return((width_step >= 1 || height_step >= 1) && local_width >= MIN_LOCAL_SIDE && local_height >= MIN_LOCAL_SIDE);
	}

	constexpr bool Should_Generate(int roll_0_99)
	{
		return(roll_0_99 >= 0 && roll_0_99 < CHANCE_PERCENT);
	}

	/*
	 * Exact 1-based TRACKS01..12 mapping (verified against rules.ini and TRACKS01..12.SNO pixel geometry):
	 *   1 (TRACKS01): NW(7) <-> SE(3)    7 (TRACKS07): NW(7) <-> E(2)
	 *   2 (TRACKS02): NE(1) <-> SW(5)    8 (TRACKS08): NW(7) <-> S(4)
	 *   3 (TRACKS03): N(0)  <-> S(4)     9 (TRACKS09): SW(5) <-> N(0)
	 *   4 (TRACKS04): E(2)  <-> W(6)    10 (TRACKS10): SW(5) <-> E(2)
	 *   5 (TRACKS05): N(0)  <-> SE(3)   11 (TRACKS11): W(6)  <-> NE(1)
	 *   6 (TRACKS06): W(6)  <-> SE(3)   12 (TRACKS12): S(4)  <-> NE(1)
	 *
	 * Returns 1..12 for a cell entered with heading enter_h and exited with heading exit_h,
	 * or 0 if the turn is invalid (not 0 or +/-45 degrees).
	 */
	constexpr int Piece_From_Edges(int edge_a, int edge_b)
	{
		int a = Wrap_Heading(edge_a);
		int b = Wrap_Heading(edge_b);
		if (a > b) {
			int const t = a;
			a = b;
			b = t;
		}
		if (a == 3 && b == 7) return(1);	// SE <-> NW
		if (a == 1 && b == 5) return(2);	// NE <-> SW
		if (a == 0 && b == 4) return(3);	// N  <-> S
		if (a == 2 && b == 6) return(4);	// E  <-> W
		if (a == 0 && b == 3) return(5);	// N  <-> SE
		if (a == 3 && b == 6) return(6);	// SE <-> W
		if (a == 2 && b == 7) return(7);	// E  <-> NW
		if (a == 4 && b == 7) return(8);	// S  <-> NW
		if (a == 0 && b == 5) return(9);	// N  <-> SW
		if (a == 2 && b == 5) return(10);	// E  <-> SW
		if (a == 1 && b == 6) return(11);	// NE <-> W
		if (a == 1 && b == 4) return(12);	// NE <-> S
		return(0);
	}

	constexpr int Track_Piece(int enter_heading, int exit_heading)
	{
		if (!Is_Valid_Turn(enter_heading, exit_heading)) {
			return(0);
		}
		return(Piece_From_Edges(Opposite(enter_heading), exit_heading));
	}

	constexpr bool Piece_Edges(int piece, int & edge_a, int & edge_b)
	{
		switch (piece) {
			case 1:  edge_a = 3; edge_b = 7; return(true);
			case 2:  edge_a = 1; edge_b = 5; return(true);
			case 3:  edge_a = 0; edge_b = 4; return(true);
			case 4:  edge_a = 2; edge_b = 6; return(true);
			case 5:  edge_a = 0; edge_b = 3; return(true);
			case 6:  edge_a = 3; edge_b = 6; return(true);
			case 7:  edge_a = 2; edge_b = 7; return(true);
			case 8:  edge_a = 4; edge_b = 7; return(true);
			case 9:  edge_a = 0; edge_b = 5; return(true);
			case 10: edge_a = 2; edge_b = 5; return(true);
			case 11: edge_a = 1; edge_b = 6; return(true);
			case 12: edge_a = 1; edge_b = 4; return(true);
			default: return(false);
		}
	}

	constexpr int Transform_Piece(int piece, RMGSymmetry::Mode mode, int copy)
	{
		int a = 0;
		int b = 0;
		if (!Piece_Edges(piece, a, b)) {
			return(0);
		}
		return(Piece_From_Edges(
			RMGSymmetry::Transform_Facing(a, mode, copy),
			RMGSymmetry::Transform_Facing(b, mode, copy)));
	}

	/*
	 * MonorailSlopes (Tslope01..04) offset (0..3) for a 1-level cardinal ramp (RAMP_WEST=1..RAMP_SOUTH=4)
	 * traversed straight along its slope axis. Returns -1 if incompatible.
	 *   RAMP_WEST(1) / RAMP_EAST(3): E(2) or W(6) heading only
	 *   RAMP_NORTH(2) / RAMP_SOUTH(4): N(0) or S(4) heading only
	 */
	constexpr int Monorail_Slope_Offset(int ramp, int heading)
	{
		int const h = Wrap_Heading(heading);
		if ((ramp == 1 || ramp == 3) && (h == 2 || h == 6)) {
			return(ramp - 1);
		}
		if ((ramp == 2 || ramp == 4) && (h == 0 || h == 4)) {
			return(ramp - 1);
		}
		return(-1);
	}

	// Height change when stepping onto a cardinal 1-level ramp or off it along its axis.
	// RAMP_WEST(1): west side low (H), east side high (H+1).
	// RAMP_NORTH(2): north side low (H), south side high (H+1).
	// RAMP_EAST(3): east side low (H), west side high (H+1).
	// RAMP_SOUTH(4): south side low (H), north side high (H+1).
	constexpr bool Ramp_Matches_Approach(int ramp, int cell_height, int from_height, int heading)
	{
		if (Monorail_Slope_Offset(ramp, heading) < 0) {
			return(false);
		}
		int const h = Wrap_Heading(heading);
		// Heading climbs the ramp when moving toward its high side:
		// RAMP_WEST(1) high is E(2); RAMP_NORTH(2) high is S(4); RAMP_EAST(3) high is W(6); RAMP_SOUTH(4) high is N(0).
		constexpr int CLIMB_HEADING[5] = { -1, 2, 4, 6, 0 };
		bool const climbing = (h == CLIMB_HEADING[ramp]);
		if (climbing) {
			return(from_height == cell_height);
		}
		return(from_height == cell_height + 1);
	}

	constexpr int Ramp_Exit_Height(int ramp, int cell_height, int heading)
	{
		constexpr int CLIMB_HEADING[5] = { -1, 2, 4, 6, 0 };
		return(Wrap_Heading(heading) == CLIMB_HEADING[ramp] ? cell_height + 1 : cell_height);
	}

	// Per-cell flags in the pure-logic planning grid.
	constexpr unsigned char FLAG_IN_RADAR = 1u << 0;
	constexpr unsigned char FLAG_PLAYABLE = 1u << 1;
	constexpr unsigned char FLAG_BLOCKED  = 1u << 2;
	constexpr unsigned char FLAG_WATER    = 1u << 3;
	constexpr unsigned char FLAG_RAMP_OK  = 1u << 4;	// Cardinal ramp 1..4 with verified alternate route
	constexpr unsigned char FLAG_ROAD_EW  = 1u << 5;	// Straight flat EW road (NS rail may cross orthogonally)
	constexpr unsigned char FLAG_ROAD_NS  = 1u << 6;	// Straight flat NS road (EW rail may cross orthogonally)
	constexpr unsigned char FLAG_EDGE_OK  = 1u << 7;	// Clear edge cell outside playable bounds

	struct CellInfo
	{
		signed char Height = 0;
		unsigned char Ramp = 0;
		unsigned char Flags = 0;
		unsigned char Penalty = 0;

		bool Has(unsigned char flag) const { return((Flags & flag) != 0); }
		bool Is_Flat_Open(void) const
		{
			return(Has(FLAG_IN_RADAR) && !Has(FLAG_BLOCKED) && !Has(FLAG_WATER) && Ramp == 0);
		}
		bool Is_Road(void) const { return(Has(FLAG_ROAD_EW) || Has(FLAG_ROAD_NS)); }
		bool Can_Rail_Cross_Road(int heading) const
		{
			int const h = Wrap_Heading(heading);
			if (Has(FLAG_ROAD_EW) && !Has(FLAG_ROAD_NS)) {
				return(h == 0 || h == 4);	// NS rail crosses EW road
			}
			if (Has(FLAG_ROAD_NS) && !Has(FLAG_ROAD_EW)) {
				return(h == 2 || h == 6);	// EW rail crosses NS road
			}
			return(false);
		}
	};

	enum class JumpKind : unsigned char
	{
		TRUSS_BRIDGE = 0,		// NarrowHigh 1-track steel truss (Set 102 tiles 30..35)
		WATER_BRIDGE = 1,		// TrainBridgeSet over 4-level water channel (2..8 water cells)
		RAIL_TUNNEL  = 2		// PNW 1-lane rail tunnel (Sets 117/118, 6..22 cells)
	};

	/*
	 * A pre-validated straight cardinal obstacle transition that the corridor planner may traverse.
	 * Entry is the last regular track cell BEFORE the obstacle; Exit is the first regular track cell AFTER it.
	 * For bridges: Entry is at along=-2 (just before bank end) and Exit is at along=Gap+3 (just after far bank end).
	 * For tunnels: Entry is the cell before mouth 0's approach (OUTSIDE+1) and Exit is the cell before mouth 1's approach.
	 */
	struct ObstacleJump
	{
		JumpKind Kind = JumpKind::TRUSS_BRIDGE;
		Point Entry;
		Point Exit;
		int Heading = 2;				// Cardinal heading from Entry to Exit (0, 2, 4, 6)
		int BankHeight = 0;
		int Span = 0;					// Gap (bridges) or tube length (tunnels)
		int Cost = 0;
		int Extra = 0;					// Tunnel FurtherSet index (14=stone, 15=lit)
		Point Origin;					// Bridge anchor/origin or Mouth 0 rim corner
		Point FarOrigin;				// Mouth 1 rim corner (tunnels)
		std::array<int, 8> Piers = {};	// Pier offsets along gap (truss bridges)
		int PierCount = 0;
	};

	struct Grid
	{
		int Width = 0;
		int Height = 0;
		std::vector<CellInfo> Cells;
		std::vector<ObstacleJump> Jumps;

		void Resize(int w, int h)
		{
			Width = w;
			Height = h;
			Cells.assign((std::size_t)w * (std::size_t)h, CellInfo());
			Jumps.clear();
		}

		bool In_Bounds(int x, int y) const { return(x >= 0 && y >= 0 && x < Width && y < Height); }
		int Index(int x, int y) const { return(y * Width + x); }
		CellInfo & At(int x, int y) { return(Cells[(std::size_t)Index(x, y)]); }
		CellInfo const & At(int x, int y) const { return(Cells[(std::size_t)Index(x, y)]); }
	};

	/*
	 * Which part of the open ground every cell belongs to, -1 for a cell no track can lie on. Two cells of different parts are
	 * never joined, and most of the pairs of portals on a broken map lie in different ones.
	 */
	inline std::vector<int> Parts_Of(Grid const & grid)
	{
		std::vector<int> parts(grid.Cells.size(), -1);
		std::vector<int> line;
		auto is_open = [&grid](int x, int y) {
			return(grid.In_Bounds(x, y) && grid.At(x, y).Has(FLAG_IN_RADAR) && !grid.At(x, y).Has(FLAG_BLOCKED) && !grid.At(x, y).Has(FLAG_WATER));
		};
		int count = 0;
		for (int first = 0; first < (int)parts.size(); first++) {
			if (parts[(std::size_t)first] >= 0 || !is_open(first % grid.Width, first / grid.Width)) {
				continue;
			}
			parts[(std::size_t)first] = count;
			line.assign(1, first);
			while (!line.empty()) {
				int const at = line.back();
				line.pop_back();
				int const x = at % grid.Width;
				int const y = at / grid.Width;
				auto join = [&](int nx, int ny) {
					if (is_open(nx, ny) && parts[(std::size_t)grid.Index(nx, ny)] < 0) {
						parts[(std::size_t)grid.Index(nx, ny)] = count;
						line.push_back(grid.Index(nx, ny));
					}
				};
				for (int h = 0; h < HEADING_COUNT; h++) {
					int const nx = x + DX[h];
					int const ny = y + DY[h];
					if (is_open(nx, ny) && grid.At(nx, ny).Height - grid.At(x, y).Height <= 1 && grid.At(x, y).Height - grid.At(nx, ny).Height <= 1) {
						join(nx, ny);
					}
				}
			}
			count++;
		}
		// A bridge or a tunnel joins the parts at its two ends.
		for (bool changed = true; changed;) {
			changed = false;
			for (ObstacleJump const & jump : grid.Jumps) {
				if (!grid.In_Bounds(jump.Entry.X, jump.Entry.Y) || !grid.In_Bounds(jump.Exit.X, jump.Exit.Y)) continue;
				int const a = parts[(std::size_t)grid.Index(jump.Entry.X, jump.Entry.Y)];
				int const b = parts[(std::size_t)grid.Index(jump.Exit.X, jump.Exit.Y)];
				if (a < 0 || b < 0 || a == b) continue;
				for (int & part : parts) {
					if (part == b) part = a;
				}
				changed = true;
			}
		}
		return(parts);
	}

	enum class NodeKind : unsigned char
	{
		FLAT = 0,
		MONORAIL_SLOPE = 1,
		ROAD_CROSSING = 2,
		OBSTACLE_ENTRY = 3,
		OBSTACLE_EXIT = 4
	};

	struct TrackNode
	{
		Point At;
		int EnterHeading = 0;
		int ExitHeading = 0;
		int Piece = 0;					// 1..12 (TRACKS01..12); 0 on MonorailSlope
		NodeKind Kind = NodeKind::FLAT;
		int RampOffset = -1;			// 0..3 for MonorailSlopes when Kind == MONORAIL_SLOPE
		int JumpIndex = -1;				// Index into Corridor::UsedJumps when Kind == OBSTACLE_ENTRY
	};

	struct Corridor
	{
		bool IsClosedLoop = false;
		std::vector<TrackNode> Nodes;
		std::vector<ObstacleJump> UsedJumps;
	};

	struct PlanResult
	{
		std::vector<Corridor> Corridors;

		bool Is_Valid(void) const { return(!Corridors.empty()); }
		void Clear(void) { Corridors.clear(); }
	};

	// The first cell of a plan that is closed now, for the log. False where every one is open.
	inline bool Find_Closed(PlanResult const & plan, Grid const & grid, Point & closed)
	{
		for (Corridor const & cor : plan.Corridors) {
			for (TrackNode const & node : cor.Nodes) {
				if (!grid.In_Bounds(node.At.X, node.At.Y) || grid.At(node.At.X, node.At.Y).Has(FLAG_BLOCKED) || grid.At(node.At.X, node.At.Y).Has(FLAG_WATER)
					|| (grid.At(node.At.X, node.At.Y).Is_Road() && !grid.At(node.At.X, node.At.Y).Can_Rail_Cross_Road(node.EnterHeading))) {
					closed = node.At;
					return(true);
				}
			}
		}
		return(false);
	}

	// Constraints optionally restricting A* to a half-plane or quadrant for symmetric routing.
	struct SearchBounds
	{
		bool RestrictHalfPlane = false;
		bool KeepLowerSum = true;		// x + y < center_sum - margin (or > center_sum + margin)
		bool RestrictQuadrant = false;	// FourWay canonical quadrant: x - y >= margin && x + y <= center_sum - margin
		int CenterSum = 0;
		int SeamMargin = SELF_GAP_CHEBYSHEV;
		int MaxTrussJumps = 1;
		int MaxExpansions = 45000;
		Point AllowStart;				// Exempt start/goal neighborhood from seam margin
		Point AllowGoal;
		int ExemptRadius = 3;

		bool Allows(int x, int y) const
		{
			Point const p{ x, y };
			if (Chebyshev(p, AllowStart) <= ExemptRadius || Chebyshev(p, AllowGoal) <= ExemptRadius) {
				return(true);
			}
			if (RestrictQuadrant) {
				return((x - y) >= SeamMargin && (x + y) <= CenterSum - SeamMargin);
			}
			if (RestrictHalfPlane) {
				if (KeepLowerSum) {
					return((x + y) <= CenterSum - SeamMargin);
				}
				return((x + y) >= CenterSum + SeamMargin);
			}
			return(true);
		}
	};

	// Octile heuristic in tenths of a cell (10 cardinal, 14 diagonal).
	inline int Octile_Heuristic(Point a, Point b)
	{
		int const dx = std::abs(a.X - b.X);
		int const dy = std::abs(a.Y - b.Y);
		int const lo = dx < dy ? dx : dy;
		int const hi = dx > dy ? dx : dy;
		return(10 * (hi - lo) + 14 * lo);
	}

	/*
	 * Tangent-constrained 8-direction A* planner over state (x, y, heading_8, straight_run, used_truss).
	 * - Enforces 0 or +/-45 degree turns only when straight_run >= MIN_STRAIGHT_RUN.
	 * - Supports cardinal 1-level ramps (FLAG_RAMP_OK), orthogonal road crossings, and pre-registered ObstacleJumps.
	 * - Start cell is entered with start_heading and initial straight_run = MIN_STRAIGHT_RUN (or 0 for open lead).
	 * - Goal cell must be reached with goal_heading (or any heading if goal_heading < 0) and straight_run >= goal_min_run.
	 */
	inline bool Plan_Path(
		Grid const & grid,
		Point start,
		int start_heading,
		Point goal,
		int goal_heading,
		int goal_min_run,
		SearchBounds const & bounds,
		std::vector<TrackNode> & out_nodes,
		std::vector<ObstacleJump> & out_jumps,
		int start_run = MIN_STRAIGHT_RUN)
	{
		out_nodes.clear();
		out_jumps.clear();
		if (!grid.In_Bounds(start.X, start.Y) || !grid.In_Bounds(goal.X, goal.Y)) {
			return(false);
		}
		if (!grid.At(start.X, start.Y).Is_Flat_Open() || !grid.At(goal.X, goal.Y).Is_Flat_Open()) {
			return(false);
		}
		start_heading = Wrap_Heading(start_heading);
		if (goal_heading >= 0) {
			goal_heading = Wrap_Heading(goal_heading);
		}
		start_run = std::clamp(start_run, 0, MIN_STRAIGHT_RUN);
		goal_min_run = std::clamp(goal_min_run, 0, MIN_STRAIGHT_RUN);

		// Build adjacency index from entry cell -> jump indices.
		int const total_cells = grid.Width * grid.Height;
		std::vector<int> jump_head((std::size_t)total_cells, -1);
		std::vector<int> jump_next(grid.Jumps.size(), -1);
		for (int i = 0; i < (int)grid.Jumps.size(); i++) {
			Point const ep = grid.Jumps[(std::size_t)i].Entry;
			if (!grid.In_Bounds(ep.X, ep.Y)) {
				continue;
			}
			int const idx = grid.Index(ep.X, ep.Y);
			jump_next[(std::size_t)i] = jump_head[(std::size_t)idx];
			jump_head[(std::size_t)idx] = i;
		}

		// State id: (((cell_idx * 8 + heading) * 3 + run) * 2 + truss_used)
		constexpr int RUNS = MIN_STRAIGHT_RUN + 1;
		constexpr int STATES_PER_CELL = HEADING_COUNT * RUNS * 2;
		auto encode = [&](int cell_idx, int h, int run, int truss_used) -> int {
			return(((cell_idx * HEADING_COUNT + h) * RUNS + run) * 2 + truss_used);
		};

		int const state_count = total_cells * STATES_PER_CELL;
		std::vector<int> best_g((std::size_t)state_count, INT_MAX);
		std::vector<int> parent_state((std::size_t)state_count, -1);
		std::vector<int> parent_jump((std::size_t)state_count, -1);

		struct OpenNode
		{
			int F;
			int G;
			int State;
			bool operator>(OpenNode const & rhs) const
			{
				if (F != rhs.F) return(F > rhs.F);
				if (G != rhs.G) return(G > rhs.G);
				return(State > rhs.State);
			}
		};

		std::priority_queue<OpenNode, std::vector<OpenNode>, std::greater<OpenNode>> pq;
		int const start_state = encode(grid.Index(start.X, start.Y), start_heading, start_run, 0);
		best_g[(std::size_t)start_state] = 0;
		pq.push({ Octile_Heuristic(start, goal), 0, start_state });

		int goal_state = -1;
		int expansions = 0;
		constexpr int TURN_COST = 16;
		constexpr int ROAD_CROSS_COST = 18;
		constexpr int RAMP_COST = 12;

		while (!pq.empty() && expansions < bounds.MaxExpansions) {
			OpenNode const cur = pq.top();
			pq.pop();
			if (cur.G != best_g[(std::size_t)cur.State]) {
				continue;
			}
			expansions++;

			int const truss_used = cur.State & 1;
			int const t1 = cur.State >> 1;
			int const run = t1 % RUNS;
			int const t2 = t1 / RUNS;
			int const h = t2 % HEADING_COUNT;
			int const cell_idx = t2 / HEADING_COUNT;
			int const cx = cell_idx % grid.Width;
			int const cy = cell_idx / grid.Width;

			if (cx == goal.X && cy == goal.Y && run >= goal_min_run && (goal_heading < 0 || h == goal_heading)) {
				goal_state = cur.State;
				break;
			}

			CellInfo const & cinfo = grid.Cells[(std::size_t)cell_idx];
			bool const cur_is_ramp = (cinfo.Ramp >= 1 && cinfo.Ramp <= 4);
			bool const cur_is_road = cinfo.Is_Road();

			// 1. Regular 1-cell transitions (0 or +/-45 degree turns).
			for (int dh = -1; dh <= 1; dh++) {
				if (dh != 0) {
					if (run < MIN_STRAIGHT_RUN || cur_is_ramp || cur_is_road) {
						continue;
					}
				}
				int const nh = Wrap_Heading(h + dh);
				int const nx = cx + DX[nh];
				int const ny = cy + DY[nh];
				if (!grid.In_Bounds(nx, ny) || !bounds.Allows(nx, ny)) {
					continue;
				}
				int const nidx = grid.Index(nx, ny);
				CellInfo const & ninfo = grid.Cells[(std::size_t)nidx];
				if (!ninfo.Has(FLAG_IN_RADAR) || ninfo.Has(FLAG_BLOCKED) || ninfo.Has(FLAG_WATER)) {
					continue;
				}
				// Outside playable area only allowed on FLAG_EDGE_OK cells (entering/exiting edge stubs).
				if (!ninfo.Has(FLAG_PLAYABLE) && !ninfo.Has(FLAG_EDGE_OK)) {
					continue;
				}

				int const expected_height = cur_is_ramp ? Ramp_Exit_Height(cinfo.Ramp, cinfo.Height, h) : (int)cinfo.Height;
				int step_cost = Is_Diagonal(nh) ? 14 : 10;
				int nrun = (dh == 0 && !cur_is_road && !cur_is_ramp) ? std::min(run + 1, MIN_STRAIGHT_RUN) : 0;

				if (ninfo.Ramp == 0) {
					if (ninfo.Height != expected_height) {
						continue;
					}
					if (ninfo.Is_Road()) {
						// Only cardinal straight rail may cross an orthogonal straight road after MIN_STRAIGHT_RUN,
						// or step directly across the second lane of a 2-cell wide NRD2 road.
						int const px = cx - DX[h];
						int const py = cy - DY[h];
						bool const second_lane_of_wide_road = cur_is_road
							&& cinfo.Can_Rail_Cross_Road(nh)
							&& (!grid.In_Bounds(px, py) || !grid.At(px, py).Is_Road());
						if (dh != 0 || cur_is_ramp || (!second_lane_of_wide_road && run < MIN_STRAIGHT_RUN) || !ninfo.Can_Rail_Cross_Road(nh)) {
							continue;
						}
						step_cost += ROAD_CROSS_COST;
						nrun = 0;	// Force straight continuation after road crossing
					}
				} else {
					// Cardinal 1-level ramp -> MonorailSlopes: straight only, aligned with ramp, not after a turn/road/ramp.
					if (dh != 0 || cur_is_ramp || cur_is_road || run < MIN_STRAIGHT_RUN) {
						continue;
					}
					if (!ninfo.Has(FLAG_RAMP_OK) || !Ramp_Matches_Approach(ninfo.Ramp, ninfo.Height, expected_height, nh)) {
						continue;
					}
					step_cost += RAMP_COST;
					nrun = 0;		// Must stay straight leaving the ramp
				}

				if (dh != 0) {
					step_cost += TURN_COST;
				}
				step_cost += (int)ninfo.Penalty * 2;

				int const ng = cur.G + step_cost;
				int const nstate = encode(nidx, nh, nrun, truss_used);
				if (ng < best_g[(std::size_t)nstate]) {
					best_g[(std::size_t)nstate] = ng;
					parent_state[(std::size_t)nstate] = cur.State;
					parent_jump[(std::size_t)nstate] = -1;
					int const nf = ng + Octile_Heuristic(Point{ nx, ny }, goal);
					pq.push({ nf, ng, nstate });
				}
			}

			// 2. Cardinal obstacle jumps (bridges and PNW rail tunnels) from a straight flat approach.
			if (!cur_is_ramp && !cur_is_road && run >= MIN_STRAIGHT_RUN && Is_Cardinal(h)) {
				for (int ji = jump_head[(std::size_t)cell_idx]; ji >= 0; ji = jump_next[(std::size_t)ji]) {
					ObstacleJump const & jump = grid.Jumps[(std::size_t)ji];
					if (jump.Heading != h) {
						continue;
					}
					if (jump.Kind == JumpKind::TRUSS_BRIDGE && truss_used >= bounds.MaxTrussJumps) {
						continue;
					}
					if (!grid.In_Bounds(jump.Exit.X, jump.Exit.Y) || !bounds.Allows(jump.Exit.X, jump.Exit.Y)) {
						continue;
					}
					CellInfo const & einfo = grid.At(jump.Exit.X, jump.Exit.Y);
					if (!einfo.Is_Flat_Open() || einfo.Is_Road() || einfo.Height != jump.BankHeight) {
						continue;
					}
					int const ntruss = (jump.Kind == JumpKind::TRUSS_BRIDGE) ? 1 : truss_used;
					int const ng = cur.G + jump.Cost;
					// Exit with run=0 so track continues straight for >= MIN_STRAIGHT_RUN cells off the bridge/tunnel.
					int const nstate = encode(grid.Index(jump.Exit.X, jump.Exit.Y), h, 0, ntruss);
					if (ng < best_g[(std::size_t)nstate]) {
						best_g[(std::size_t)nstate] = ng;
						parent_state[(std::size_t)nstate] = cur.State;
						parent_jump[(std::size_t)nstate] = ji;
						int const nf = ng + Octile_Heuristic(jump.Exit, goal);
						pq.push({ nf, ng, nstate });
					}
				}
			}
		}

		if (goal_state < 0) {
			return(false);
		}

		// Reconstruct state chain from start to goal.
		struct RawStep
		{
			Point At;
			int Heading;
			int JumpIdx;
		};
		std::vector<RawStep> chain;
		for (int st = goal_state; st >= 0; st = parent_state[(std::size_t)st]) {
			int const t1 = st >> 1;
			int const t2 = t1 / RUNS;
			int const h = t2 % HEADING_COUNT;
			int const cidx = t2 / HEADING_COUNT;
			chain.push_back({ Point{ cidx % grid.Width, cidx / grid.Width }, h, parent_jump[(std::size_t)st] });
		}
		std::reverse(chain.begin(), chain.end());
		if (chain.size() < 2) {
			return(false);
		}

		// Convert chain into TrackNodes with exact EnterHeading, ExitHeading, Piece, and UsedJumps.
		out_nodes.reserve(chain.size());
		for (std::size_t i = 0; i < chain.size(); i++) {
			TrackNode node;
			node.At = chain[i].At;
			node.EnterHeading = chain[i].Heading;
			node.ExitHeading = (i + 1 < chain.size()) ? chain[i + 1].Heading : chain[i].Heading;

			CellInfo const & info = grid.At(node.At.X, node.At.Y);
			if (i + 1 < chain.size() && chain[i + 1].JumpIdx >= 0) {
				node.Kind = NodeKind::OBSTACLE_ENTRY;
				node.JumpIndex = (int)out_jumps.size();
				out_jumps.push_back(grid.Jumps[(std::size_t)chain[i + 1].JumpIdx]);
				node.Piece = Track_Piece(node.EnterHeading, node.ExitHeading);
			} else if (chain[i].JumpIdx >= 0) {
				node.Kind = NodeKind::OBSTACLE_EXIT;
				node.Piece = Track_Piece(node.EnterHeading, node.ExitHeading);
			} else if (info.Ramp >= 1 && info.Ramp <= 4) {
				node.Kind = NodeKind::MONORAIL_SLOPE;
				node.RampOffset = Monorail_Slope_Offset(info.Ramp, node.EnterHeading);
				node.Piece = 0;
			} else if (info.Is_Road()) {
				node.Kind = NodeKind::ROAD_CROSSING;
				node.Piece = Track_Piece(node.EnterHeading, node.ExitHeading);
			} else {
				node.Kind = NodeKind::FLAT;
				node.Piece = Track_Piece(node.EnterHeading, node.ExitHeading);
			}
			if (node.Kind != NodeKind::MONORAIL_SLOPE && node.Piece == 0) {
				out_nodes.clear();
				out_jumps.clear();
				return(false);
			}
			out_nodes.push_back(node);
		}
		return(true);
	}

	// Transforms an ObstacleJump under symmetry (Rot180 or FourWay).
	inline ObstacleJump Transform_Jump(ObstacleJump const & src, int center_sum, RMGSymmetry::Mode mode, int copy)
	{
		if (mode == RMGSymmetry::Mode::None || copy == 0) {
			return(src);
		}
		ObstacleJump dst = src;
		dst.Entry = RMGSymmetry::Transform_Cell(src.Entry, center_sum, mode, copy);
		dst.Exit = RMGSymmetry::Transform_Cell(src.Exit, center_sum, mode, copy);
		dst.Heading = RMGSymmetry::Transform_Facing(src.Heading, mode, copy);

		if (src.Kind == JumpKind::TRUSS_BRIDGE) {
			// Truss bridge footprint: EW is (Gap+4) x 3 anchored at At=(Origin.X, Origin.Y) with Area at (At.X-1, At.Y).
			// NS is 3 x (Gap+4) with Area at (At.X, At.Y-1).
			bool const src_ew = (src.Heading == 2 || src.Heading == 6);
			bool const dst_ew = (dst.Heading == 2 || dst.Heading == 6);
			int const area_x = src_ew ? src.Origin.X - 1 : src.Origin.X;
			int const area_y = src_ew ? src.Origin.Y : src.Origin.Y - 1;
			int const area_w = src_ew ? src.Span + 4 : 3;
			int const area_h = src_ew ? 3 : src.Span + 4;
			Point const t = RMGSymmetry::Transform_Footprint(Point{ area_x, area_y }, area_w, area_h, center_sum, mode, copy);
			dst.Origin = dst_ew ? Point{ t.X + 1, t.Y } : Point{ t.X, t.Y + 1 };
			// If crossing direction reversed along the same axis, flip pier offsets across the gap (1..Span).
			bool const flipped = (copy == 1 || copy == 3);
			if (flipped && dst.PierCount > 0) {
				for (int i = 0; i < dst.PierCount; i++) {
					dst.Piers[(std::size_t)i] = src.Span - src.Piers[(std::size_t)(src.PierCount - 1 - i)];
				}
			}
		} else if (src.Kind == JumpKind::WATER_BRIDGE) {
			// TrainBridgeSet footprint: EW is (Span+4) x 5 with Area at (Origin.X-1, Origin.Y-2);
			// NS is 5 x (Span+4) with Area at (Origin.X-2, Origin.Y-1). Origin is first anchor on track centerline.
			bool const src_ew = (src.Heading == 2 || src.Heading == 6);
			bool const dst_ew = (dst.Heading == 2 || dst.Heading == 6);
			int const area_x = src_ew ? src.Origin.X - 1 : src.Origin.X - 2;
			int const area_y = src_ew ? src.Origin.Y - 2 : src.Origin.Y - 1;
			int const area_w = src_ew ? src.Span + 4 : 5;
			int const area_h = src_ew ? 5 : src.Span + 4;
			Point const t = RMGSymmetry::Transform_Footprint(Point{ area_x, area_y }, area_w, area_h, center_sum, mode, copy);
			dst.Origin = dst_ew ? Point{ t.X + 1, t.Y + 2 } : Point{ t.X + 2, t.Y + 1 };
		} else if (src.Kind == JumpKind::RAIL_TUNNEL) {
			// Tunnel rim is 1x3 (EW) or 3x1 (NS).
			bool const src_ew = (src.Heading == 2 || src.Heading == 6);
			int const rw = src_ew ? 1 : 3;
			int const rh = src_ew ? 3 : 1;
			dst.Origin = RMGSymmetry::Transform_Footprint(src.Origin, rw, rh, center_sum, mode, copy);
			dst.FarOrigin = RMGSymmetry::Transform_Footprint(src.FarOrigin, rw, rh, center_sum, mode, copy);
		}
		return(dst);
	}

	// Mirrors an entire Corridor under symmetry (preserving traversal order).
	inline Corridor Mirror_Corridor(Corridor const & src, int center_sum, RMGSymmetry::Mode mode, int copy)
	{
		if (mode == RMGSymmetry::Mode::None || copy == 0) {
			return(src);
		}
		Corridor dst;
		dst.IsClosedLoop = src.IsClosedLoop;
		dst.Nodes.reserve(src.Nodes.size());
		dst.UsedJumps.reserve(src.UsedJumps.size());
		for (ObstacleJump const & jump : src.UsedJumps) {
			dst.UsedJumps.push_back(Transform_Jump(jump, center_sum, mode, copy));
		}
		for (TrackNode const & n : src.Nodes) {
			TrackNode m = n;
			m.At = RMGSymmetry::Transform_Cell(n.At, center_sum, mode, copy);
			m.EnterHeading = RMGSymmetry::Transform_Facing(n.EnterHeading, mode, copy);
			m.ExitHeading = RMGSymmetry::Transform_Facing(n.ExitHeading, mode, copy);
			if (m.Kind == NodeKind::MONORAIL_SLOPE) {
				// Transform ramp 1..4: W(1)->E(3), N(2)->S(4) under Rot180; W(1)<->N(2), E(3)<->S(4) under swap XY!
				constexpr int RAMP_ROT180[5] = { 0, 3, 4, 1, 2 };
				constexpr int RAMP_SWAP[5]   = { 0, 2, 1, 4, 3 };
				int r = n.RampOffset + 1;
				if (copy == 1) r = RAMP_ROT180[r];
				else if (copy == 2) r = RAMP_SWAP[r];
				else if (copy == 3) r = RAMP_ROT180[RAMP_SWAP[r]];
				m.RampOffset = r - 1;
				m.Piece = 0;
			} else {
				m.Piece = Track_Piece(m.EnterHeading, m.ExitHeading);
			}
			dst.Nodes.push_back(m);
		}
		return(dst);
	}

	// Reverses a corridor's traversal direction (preserving the exact same physical track pieces and jumps).
	inline Corridor Reverse_Corridor(Corridor const & src)
	{
		Corridor dst;
		dst.IsClosedLoop = src.IsClosedLoop;
		dst.Nodes.reserve(src.Nodes.size());
		for (int i = (int)src.Nodes.size() - 1; i >= 0; i--) {
			TrackNode n = src.Nodes[(std::size_t)i];
			int const old_enter = n.EnterHeading;
			int const old_exit = n.ExitHeading;
			n.EnterHeading = Opposite(old_exit);
			n.ExitHeading = Opposite(old_enter);
			n.JumpIndex = -1;
			if (n.Kind == NodeKind::OBSTACLE_ENTRY) {
				n.Kind = NodeKind::OBSTACLE_EXIT;
			} else if (n.Kind == NodeKind::OBSTACLE_EXIT) {
				n.Kind = NodeKind::OBSTACLE_ENTRY;
				// Original OBSTACLE_ENTRY was at i - 1 in src.
				if (i > 0 && src.Nodes[(std::size_t)(i - 1)].JumpIndex >= 0) {
					ObstacleJump rev = src.UsedJumps[(std::size_t)src.Nodes[(std::size_t)(i - 1)].JumpIndex];
					std::swap(rev.Entry, rev.Exit);
					rev.Heading = Opposite(rev.Heading);
					if (rev.Kind == JumpKind::RAIL_TUNNEL) {
						std::swap(rev.Origin, rev.FarOrigin);
					}
					n.JumpIndex = (int)dst.UsedJumps.size();
					dst.UsedJumps.push_back(rev);
				}
			}
			if (n.Kind != NodeKind::MONORAIL_SLOPE) {
				n.Piece = Track_Piece(n.EnterHeading, n.ExitHeading);
			}
			dst.Nodes.push_back(n);
		}
		return(dst);
	}

	// Appends a second corridor onto a first when first.Nodes.back().At == second.Nodes.front().At (skipping the duplicate joint)
	// or when they are 1 step apart along matching headings.
	inline bool Join_Corridors(Corridor & first, Corridor const & second, bool close_loop = false)
	{
		if (first.Nodes.empty() || second.Nodes.empty()) {
			return(false);
		}
		TrackNode & tail = first.Nodes.back();
		TrackNode const & head = second.Nodes.front();
		bool const same_cell = (tail.At == head.At);
		if (same_cell) {
			if (!Is_Valid_Turn(tail.EnterHeading, head.ExitHeading)) {
				return(false);
			}
			tail.ExitHeading = head.ExitHeading;
			if (tail.Kind != NodeKind::MONORAIL_SLOPE) {
				tail.Piece = Track_Piece(tail.EnterHeading, tail.ExitHeading);
			}
			if (head.Kind == NodeKind::OBSTACLE_ENTRY && head.JumpIndex >= 0) {
				tail.Kind = NodeKind::OBSTACLE_ENTRY;
				tail.JumpIndex = (int)first.UsedJumps.size();
				first.UsedJumps.push_back(second.UsedJumps[(std::size_t)head.JumpIndex]);
			}
		} else {
			int const dx = head.At.X - tail.At.X;
			int const dy = head.At.Y - tail.At.Y;
			if (dx != DX[tail.ExitHeading] || dy != DY[tail.ExitHeading] || head.EnterHeading != tail.ExitHeading) {
				return(false);
			}
		}

		std::size_t const start_idx = same_cell ? 1 : 0;
		std::size_t const end_idx = (close_loop && second.Nodes.back().At == first.Nodes.front().At) ? second.Nodes.size() - 1 : second.Nodes.size();
		for (std::size_t i = start_idx; i < end_idx; i++) {
			TrackNode n = second.Nodes[i];
			if (n.JumpIndex >= 0) {
				int const mapped = (int)first.UsedJumps.size();
				first.UsedJumps.push_back(second.UsedJumps[(std::size_t)n.JumpIndex]);
				n.JumpIndex = mapped;
			}
			first.Nodes.push_back(n);
		}
		if (close_loop) {
			TrackNode & last = first.Nodes.back();
			TrackNode & first_node = first.Nodes.front();
			if (last.At == first_node.At) {
				first.Nodes.pop_back();
			}
			TrackNode & wrap_tail = first.Nodes.back();
			if (first_node.At.X - wrap_tail.At.X != DX[wrap_tail.ExitHeading]
				|| first_node.At.Y - wrap_tail.At.Y != DY[wrap_tail.ExitHeading]
				|| first_node.EnterHeading != wrap_tail.ExitHeading) {
				return(false);
			}
			first.IsClosedLoop = true;
		}
		return(true);
	}

	/*
	 * Strict invariant validator for a planned/stamped rail plan:
	 *  1. Non-empty, every corridor has >= MIN_CORRIDOR_LEN (or MIN_LOOP_LEN) nodes.
	 *  2. Degree-2 continuity: every consecutive pair steps by DX/DY[ExitHeading] (or matches an ObstacleJump),
	 *     and EnterHeading of next == ExitHeading of current.
	 *  3. Turns: only 0 or +/-45 degrees, and >= MIN_STRAIGHT_RUN straight cells before and after every turn.
	 *  4. Piece integrity: every non-slope node maps to valid TRACKS01..12; every slope node has Piece == 0
	 *     and RampOffset in 0..3 matching its cardinal axis.
	 *  5. Self-spacing & cross-corridor spacing: >= 2 non-rail cells (Chebyshev >= SELF_GAP_CHEBYSHEV == 3)
	 *     between any two non-local track cells (distance along track >= 3, or across different corridors),
	 *     and never adjacent (Chebyshev <= 1) for distance along track == 2.
	 *  6. Start clearance: every track cell is Chebyshev >= START_CLEARANCE (16) from every start location.
	 *  7. Road crossings: cardinal straight only, orthogonal to road axis.
	 *  8. Zero partial tracks, zero spurs/junctions/dead ends inside playable area.
	 */
	inline bool Validate_Plan(
		PlanResult const & plan,
		Grid const & grid,
		std::vector<Point> const & starts,
		int max_total_truss = 4)
	{
		if (plan.Corridors.empty()) {
			return(false);
		}

		int total_truss = 0;
		for (std::size_t ci = 0; ci < plan.Corridors.size(); ci++) {
			Corridor const & cor = plan.Corridors[ci];
			int const n = (int)cor.Nodes.size();
			if (n < (cor.IsClosedLoop ? MIN_LOOP_LEN : MIN_CORRIDOR_LEN)) {
				return(false);
			}

			// Count truss bridges.
			for (ObstacleJump const & jump : cor.UsedJumps) {
				if (jump.Kind == JumpKind::TRUSS_BRIDGE) {
					total_truss++;
				}
			}
			if (total_truss > max_total_truss) {
				return(false);
			}

			// Check border-to-border endpoints lie outside playable area (or closed loop wraps cleanly).
			if (!cor.IsClosedLoop) {
				if (!grid.In_Bounds(cor.Nodes.front().At.X, cor.Nodes.front().At.Y)
					|| !grid.In_Bounds(cor.Nodes.back().At.X, cor.Nodes.back().At.Y)) {
					return(false);
				}
				if (grid.At(cor.Nodes.front().At.X, cor.Nodes.front().At.Y).Has(FLAG_PLAYABLE)
					|| grid.At(cor.Nodes.back().At.X, cor.Nodes.back().At.Y).Has(FLAG_PLAYABLE)) {
					return(false);
				}
			}

			// Per-node checks and step continuity.
			for (int i = 0; i < n; i++) {
				TrackNode const & node = cor.Nodes[(std::size_t)i];
				if (!grid.In_Bounds(node.At.X, node.At.Y)) {
					return(false);
				}
				CellInfo const & info = grid.At(node.At.X, node.At.Y);
				if (!info.Has(FLAG_IN_RADAR) || info.Has(FLAG_BLOCKED) || info.Has(FLAG_WATER)) {
					return(false);
				}
				if (!Is_Valid_Turn(node.EnterHeading, node.ExitHeading)) {
					return(false);
				}

				// Start clearance >= 16 cells.
				for (Point const & st : starts) {
					if (Chebyshev(node.At, st) < START_CLEARANCE) {
						return(false);
					}
				}

				// Piece & kind checks.
				if (node.Kind == NodeKind::MONORAIL_SLOPE) {
					if (node.Piece != 0 || node.EnterHeading != node.ExitHeading
						|| node.RampOffset < 0 || node.RampOffset > 3
						|| Monorail_Slope_Offset(info.Ramp, node.EnterHeading) != node.RampOffset) {
						return(false);
					}
				} else {
					if (node.Piece < 1 || node.Piece > 12 || node.Piece != Track_Piece(node.EnterHeading, node.ExitHeading)) {
						return(false);
					}
					if (node.Kind == NodeKind::ROAD_CROSSING || info.Is_Road()) {
						if (node.EnterHeading != node.ExitHeading || !Is_Cardinal(node.EnterHeading) || !info.Can_Rail_Cross_Road(node.EnterHeading)) {
							return(false);
						}
						// Require a 2-cell straight flat buffer along the rail around every grade crossing
						// (no rail curves TRACKS05..12 or slopes/obstacle transitions within MIN_STRAIGHT_RUN cells).
						for (int k = 1; k <= MIN_STRAIGHT_RUN; k++) {
							int const prev_i = cor.IsClosedLoop ? (i - k + n) % n : i - k;
							int const next_i = cor.IsClosedLoop ? (i + k) % n : i + k;
							if (prev_i >= 0) {
								TrackNode const & p = cor.Nodes[(std::size_t)prev_i];
								if (p.EnterHeading != p.ExitHeading || p.Kind == NodeKind::MONORAIL_SLOPE
									|| p.Kind == NodeKind::OBSTACLE_ENTRY || p.Kind == NodeKind::OBSTACLE_EXIT) {
									return(false);
								}
							}
							if (next_i < n) {
								TrackNode const & q = cor.Nodes[(std::size_t)next_i];
								if (q.EnterHeading != q.ExitHeading || q.Kind == NodeKind::MONORAIL_SLOPE
									|| q.Kind == NodeKind::OBSTACLE_ENTRY || q.Kind == NodeKind::OBSTACLE_EXIT) {
									return(false);
								}
							}
						}
					}
				}

				// Turn tangent spacing: if this node turns, require >= MIN_STRAIGHT_RUN straight nodes before and after.
				if (node.EnterHeading != node.ExitHeading) {
					if (node.Kind != NodeKind::FLAT) {
						return(false);
					}
					for (int k = 1; k <= MIN_STRAIGHT_RUN; k++) {
						int const prev_i = cor.IsClosedLoop ? (i - k + n) % n : i - k;
						int const next_i = cor.IsClosedLoop ? (i + k) % n : i + k;
						if (prev_i >= 0) {
							TrackNode const & p = cor.Nodes[(std::size_t)prev_i];
							if (p.EnterHeading != p.ExitHeading) {
								return(false);
							}
						}
						if (next_i < n) {
							TrackNode const & q = cor.Nodes[(std::size_t)next_i];
							if (q.EnterHeading != q.ExitHeading) {
								return(false);
							}
						}
					}
				}

				// Next-node step check.
				if (cor.IsClosedLoop || i + 1 < n) {
					TrackNode const & next = cor.Nodes[(std::size_t)((i + 1) % n)];
					if (next.EnterHeading != node.ExitHeading) {
						return(false);
					}
					if (node.Kind == NodeKind::OBSTACLE_ENTRY) {
						if (node.JumpIndex < 0 || node.JumpIndex >= (int)cor.UsedJumps.size()) {
							return(false);
						}
						ObstacleJump const & jump = cor.UsedJumps[(std::size_t)node.JumpIndex];
						if (jump.Entry != node.At || jump.Exit != next.At || jump.Heading != node.ExitHeading) {
							return(false);
						}
					} else {
						if (next.At.X != node.At.X + DX[node.ExitHeading] || next.At.Y != node.At.Y + DY[node.ExitHeading]) {
							return(false);
						}
					}
				}
			}

			// Self-spacing check: >= 2 non-rail cells (Chebyshev >= 3) between non-local nodes.
			for (int i = 0; i < n; i++) {
				for (int j = i + 1; j < n; j++) {
					int step_dist = j - i;
					if (cor.IsClosedLoop) {
						step_dist = std::min(step_dist, n - step_dist);
					}
					int const d = Chebyshev(cor.Nodes[(std::size_t)i].At, cor.Nodes[(std::size_t)j].At);
					if (d == 0) {
						return(false);
					}
					if (step_dist == 2 && d <= 1) {
						return(false);
					}
					if (step_dist >= 3 && d < SELF_GAP_CHEBYSHEV) {
						return(false);
					}
				}
			}
		}

		// Cross-corridor spacing check: distinct symmetric corridors must stay >= 2 non-rail cells apart.
		for (std::size_t a = 0; a < plan.Corridors.size(); a++) {
			for (std::size_t b = a + 1; b < plan.Corridors.size(); b++) {
				for (TrackNode const & na : plan.Corridors[a].Nodes) {
					for (TrackNode const & nb : plan.Corridors[b].Nodes) {
						if (Chebyshev(na.At, nb.At) < SELF_GAP_CHEBYSHEV) {
							return(false);
						}
					}
				}
			}
		}

		return(true);
	}

	struct RailPropPlacement
	{
		Point At;
		Point TrackCell;
		char const * TypeName = nullptr;
		bool IsOverheadOnTrack = false;
	};

	/*
	 * Deterministic palindrome-symmetric electrification & wayside signal planner for THEATER_TOKYO corridors:
	 *  - Places overhead occ=0 catenary masts & portal gantries (JPRC01/03 on Piece 4 EW track; JPRC01B/03B on Piece 3 NS track)
	 *    directly on straight flat track cells >= 2 cells clear of curves, slopes, road crossings, and bridge/tunnel portals.
	 *  - Places wayside 3-aspect LED railway signals (JPRC05 / JPRC05B) on the LHT verge 2 cells ahead of grade crossings
	 *    and bridge/tunnel portals.
	 */
	inline std::vector<RailPropPlacement> Plan_Tokyo_Rail_Electrification(PlanResult const & plan)
	{
		std::vector<RailPropPlacement> props;
		for (Corridor const & cor : plan.Corridors) {
			int const n = (int)cor.Nodes.size();
			if (n <= 0) continue;

			std::vector<unsigned char> catenary_ok((std::size_t)n, 0);
			for (int i = 0; i < n; ++i) {
				TrackNode const & nd = cor.Nodes[(std::size_t)i];
				if (nd.Kind != NodeKind::FLAT || nd.EnterHeading != nd.ExitHeading || (nd.Piece != 3 && nd.Piece != 4)) {
					continue;
				}
				bool clear_buffer = true;
				for (int k = -2; k <= 2; ++k) {
					if (k == 0) continue;
					int const j = cor.IsClosedLoop ? ((i + k + n) % n) : (i + k);
					if (j < 0 || j >= n) continue;
					TrackNode const & nb = cor.Nodes[(std::size_t)j];
					if (nb.Kind != NodeKind::FLAT || nb.EnterHeading != nd.EnterHeading || nb.ExitHeading != nd.ExitHeading || nb.Piece != nd.Piece) {
						clear_buffer = false;
						break;
					}
				}
				if (clear_buffer) {
					catenary_ok[(std::size_t)i] = 1;
				}
			}

			// Walk maximal straight runs in catenary_ok and emit palindrome-symmetric masts/portals every ~4 cells.
			// For closed loops that are 100% catenary_ok (rare due to 45-deg curves), start at a non-ok cell when possible.
			int rotate_start = 0;
			if (cor.IsClosedLoop) {
				for (int i = 0; i < n; ++i) {
					if (!catenary_ok[(std::size_t)i]) {
						rotate_start = (i + 1) % n;
						break;
					}
				}
			}

			auto emit_overhead = [&](int node_idx, bool is_gantry) {
				TrackNode const & nd = cor.Nodes[(std::size_t)node_idx];
				bool const is_ew = (nd.Piece == 4);
				char const * const name = is_gantry
					? (is_ew ? "JPRC03" : "JPRC03B")
					: (is_ew ? "JPRC01" : "JPRC01B");
				props.push_back(RailPropPlacement{ nd.At, nd.At, name, true });
			};

			int pos = 0;
			while (pos < n) {
				int const i0 = (rotate_start + pos) % n;
				if (!catenary_ok[(std::size_t)i0]) {
					++pos;
					continue;
				}
				std::vector<int> run_indices;
				int const piece0 = cor.Nodes[(std::size_t)i0].Piece;
				while (pos < n) {
					int const ic = (rotate_start + pos) % n;
					if (!catenary_ok[(std::size_t)ic] || cor.Nodes[(std::size_t)ic].Piece != piece0) {
						break;
					}
					run_indices.push_back(ic);
					++pos;
				}
				int const L = (int)run_indices.size();
				int lo = 0;
				int hi = L - 1;
				int step_num = 0;
				while (lo <= hi) {
					int const span = hi - lo;
					bool const gantry = ((step_num % 3) == 1);
					if (span == 0) {
						emit_overhead(run_indices[(std::size_t)lo], gantry);
						break;
					}
					if (span == 1) {
						break;
					}
					if (span == 2) {
						emit_overhead(run_indices[(std::size_t)(lo + 1)], gantry);
						break;
					}
					emit_overhead(run_indices[(std::size_t)lo], gantry);
					emit_overhead(run_indices[(std::size_t)hi], gantry);
					if (span == 6) {
						emit_overhead(run_indices[(std::size_t)(lo + 3)], !gantry);
						break;
					}
					lo += 4;
					hi -= 4;
					++step_num;
				}
			}

			// Wayside 3-aspect LED railway signals (JPRC05 / JPRC05B) 2 cells ahead of road crossings & bridge/tunnel portals.
			auto lht_verge = [](Point p, int travel_heading) -> Point {
				int const h = Wrap_Heading(travel_heading);
				if (h == 2) return(Point{ p.X, p.Y - 1 });	// E -> left is N
				if (h == 6) return(Point{ p.X, p.Y + 1 });	// W -> left is S
				if (h == 4) return(Point{ p.X + 1, p.Y });	// S -> left is E
				return(Point{ p.X - 1, p.Y });				// N -> left is W
			};
			auto try_wayside_signal = [&](int idx_approach, int travel_heading) {
				if (idx_approach < 0 || idx_approach >= n) return;
				TrackNode const & ap = cor.Nodes[(std::size_t)idx_approach];
				if (ap.Kind != NodeKind::FLAT || ap.EnterHeading != ap.ExitHeading || (ap.Piece != 3 && ap.Piece != 4)) return;
				Point const verge = lht_verge(ap.At, travel_heading);
				for (RailPropPlacement const & prev : props) {
					if (!prev.IsOverheadOnTrack && Chebyshev(prev.At, verge) <= 2) {
						return;
					}
				}
				props.push_back(RailPropPlacement{ verge, ap.At, (ap.Piece == 4) ? "JPRC05" : "JPRC05B", false });
			};

			for (int i = 0; i < n; ++i) {
				TrackNode const & nd = cor.Nodes[(std::size_t)i];
				bool const is_hazard = (nd.Kind == NodeKind::ROAD_CROSSING
					|| nd.Kind == NodeKind::OBSTACLE_ENTRY
					|| nd.Kind == NodeKind::OBSTACLE_EXIT);
				if (!is_hazard) continue;

				// Forward approach (2 cells before i, traveling along EnterHeading).
				int const back2 = cor.IsClosedLoop ? ((i - 2 + n) % n) : (i - 2);
				int const back1 = cor.IsClosedLoop ? ((i - 1 + n) % n) : (i - 1);
				if (back1 >= 0 && back1 < n && cor.Nodes[(std::size_t)back1].Kind != NodeKind::ROAD_CROSSING) {
					try_wayside_signal(back2, nd.EnterHeading);
				}
				// Reverse-direction approach (2 cells after i, traveling along Opposite(ExitHeading)).
				int const fwd2 = cor.IsClosedLoop ? ((i + 2) % n) : (i + 2);
				int const fwd1 = cor.IsClosedLoop ? ((i + 1) % n) : (i + 1);
				if (fwd1 >= 0 && fwd1 < n && cor.Nodes[(std::size_t)fwd1].Kind != NodeKind::ROAD_CROSSING) {
					try_wayside_signal(fwd2, Opposite(nd.ExitHeading));
				}
			}
		}
		return(props);
	}
}
