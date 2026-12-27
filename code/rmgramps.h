/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure integer placement, symmetry, validation and foot-walk helpers for curved ramps (set 128).
// Header-only with no engine includes so unit tests and engine code share the exact same math.

#pragma once

#include "rampcorners.h"
#include "rmgramps_tables.h"
#include "rmgsymmetry.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <vector>

namespace RMGRamps
{
	struct GridRect
	{
		int X = 0;
		int Y = 0;
		int W = 0;
		int H = 0;

		constexpr bool Is_Valid() const { return W > 0 && H > 0; }
		constexpr bool Contains(int x, int y) const { return x >= X && x < X + W && y >= Y && y < Y + H; }
		constexpr bool Overlaps(GridRect const & o) const
		{
			return X < o.X + o.W && X + W > o.X && Y < o.Y + o.H && Y + H > o.Y;
		}
		constexpr GridRect Expanded(int margin) const
		{
			return GridRect{X - margin, Y - margin, W + 2 * margin, H + 2 * margin};
		}
	};

	// Proposal weights from plan-pnw-ramps.md section 5 (full earth shapes 0..3).
	constexpr int WEIGHT_SWEEP = 3;
	constexpr int WEIGHT_WIDE_SWEEP = 2;
	constexpr int WEIGHT_S_BEND = 3;
	constexpr int WEIGHT_CLIMB = 2;

	constexpr bool Ramp_Kind_Is_Straight(RMGSymmetry::RampKind kind)
	{
		return kind == RMGSymmetry::RampKind::South
			|| kind == RMGSymmetry::RampKind::East
			|| kind == RMGSymmetry::RampKind::North
			|| kind == RMGSymmetry::RampKind::West;
	}

	constexpr int Ramp_Kind_To_Side(RMGSymmetry::RampKind kind)
	{
		switch (kind) {
		case RMGSymmetry::RampKind::South: return SIDE_S;
		case RMGSymmetry::RampKind::East:  return SIDE_E;
		case RMGSymmetry::RampKind::North: return SIDE_N;
		case RMGSymmetry::RampKind::West:  return SIDE_W;
		default: return -1;
		}
	}

	// True when both endpoints of a straight ramp lie on one cliff line (no diagonal jog).
	constexpr bool Has_No_Jog(RMGSymmetry::RampSpec const & spec)
	{
		switch (spec.Kind) {
		case RMGSymmetry::RampKind::South:
		case RMGSymmetry::RampKind::North:
			return spec.C1.Y == spec.C2.Y && spec.C1.X != spec.C2.X;
		case RMGSymmetry::RampKind::East:
		case RMGSymmetry::RampKind::West:
			return spec.C1.X == spec.C2.X && spec.C1.Y != spec.C2.Y;
		default:
			return false;
		}
	}

	// Converts a straight unjogged RampSpec into (side, final_cliff_anchor_line, mid_along).
	// Matches plan-pnw-ramps.md section 5:
	//   S: y = cell1.Y + 2, E: x = cell1.X + 2, N: y = cell1.Y - 1, W: x = cell1.X - 1.
	constexpr bool Anchor_From_Ramp_Spec(RMGSymmetry::RampSpec const & spec, int & out_side, int & out_anchor_line, int & out_mid_along)
	{
		if (!Has_No_Jog(spec)) {
			return false;
		}
		out_side = Ramp_Kind_To_Side(spec.Kind);
		switch (spec.Kind) {
		case RMGSymmetry::RampKind::South:
			out_anchor_line = spec.C1.Y + 2;
			out_mid_along = (std::min(spec.C1.X, spec.C2.X) + std::max(spec.C1.X, spec.C2.X)) / 2;
			return true;
		case RMGSymmetry::RampKind::East:
			out_anchor_line = spec.C1.X + 2;
			out_mid_along = (std::min(spec.C1.Y, spec.C2.Y) + std::max(spec.C1.Y, spec.C2.Y)) / 2;
			return true;
		case RMGSymmetry::RampKind::North:
			out_anchor_line = spec.C1.Y - 1;
			out_mid_along = (std::min(spec.C1.X, spec.C2.X) + std::max(spec.C1.X, spec.C2.X)) / 2;
			return true;
		case RMGSymmetry::RampKind::West:
			out_anchor_line = spec.C1.X - 1;
			out_mid_along = (std::min(spec.C1.Y, spec.C2.Y) + std::max(spec.C1.Y, spec.C2.Y)) / 2;
			return true;
		default:
			return false;
		}
	}

	// Same 1-cell shift from a half-cliff Ramp.Line (last row/col of the top plateau) to the piece anchor line.
	constexpr int Anchor_Line_From_Half_Edge(int side, int top_edge_line)
	{
		return (side == SIDE_S || side == SIDE_E) ? (top_edge_line + 2) : (top_edge_line - 1);
	}

	// Computes piece top-left origin in map cells from the final cliff anchor line and along-cliff midpoint.
	constexpr void Compute_Origin(PieceInfo const & piece, int anchor_line, int mid_along, int & out_ox, int & out_oy)
	{
		if (piece.Side == SIDE_S || piece.Side == SIDE_N) {
			out_ox = mid_along - (piece.RoomX + piece.RoomAcross / 2);
			out_oy = anchor_line - piece.AnchorY;
		} else {
			out_ox = anchor_line - piece.AnchorX;
			out_oy = mid_along - (piece.RoomY + piece.RoomDown / 2);
		}
	}

	// Transforms copy 0's piece top-left origin using RMGSymmetry::Transform_Footprint so every copy aligns cell-for-cell.
	constexpr void Transform_Origin(PieceInfo const & piece0, int ox0, int oy0, int center_sum, RMGSymmetry::Mode mode, int copy, int & out_ox, int & out_oy)
	{
		RMGSymmetry::Point const pt = RMGSymmetry::Transform_Footprint(
			RMGSymmetry::Point{ox0, oy0}, piece0.Across, piece0.Down, center_sum, mode, copy);
		out_ox = pt.X;
		out_oy = pt.Y;
	}

	constexpr GridRect Piece_Box_Rect(PieceInfo const & piece, int ox, int oy)
	{
		return GridRect{ox, oy, piece.Across, piece.Down};
	}

	constexpr GridRect Piece_Room_Rect(PieceInfo const & piece, int ox, int oy)
	{
		return GridRect{ox + piece.RoomX, oy + piece.RoomY, piece.RoomAcross, piece.RoomDown};
	}

	constexpr bool Is_Map_High_Side(PieceInfo const & piece, int ox, int oy, int mx, int my)
	{
		return Is_High_Side(piece, mx - ox, my - oy);
	}

	constexpr int Shape_Weight(int shape)
	{
		switch (shape) {
		case SHAPE_SWEEP:      return WEIGHT_SWEEP;
		case SHAPE_WIDE_SWEEP: return WEIGHT_WIDE_SWEEP;
		case SHAPE_S_BEND:     return WEIGHT_S_BEND;
		case SHAPE_CLIMB:      return WEIGHT_CLIMB;
		default:               return 0;
		}
	}

	// Gates placement on loaded tile count and forbids Hillside Climb as the sole ramp between two regions.
	constexpr bool Shape_Allowed(int shape, int ramps_on_pair, int loaded_count)
	{
		if (shape < 0 || shape >= 4) {
			return false;
		}
		if (Is_Road_Shape(shape) || !Are_Earth_Pieces_Populated(loaded_count)) {
			return false;
		}
		if (Piece_Index(shape, 3, 1) >= loaded_count) {
			return false;
		}
		if (shape == SHAPE_CLIMB && ramps_on_pair <= 1) {
			return false;
		}
		return true;
	}

	// One in three eligible straight ramps stays straight (roll in [0, 2]).
	constexpr bool Should_Stay_Straight(int roll_0_to_2)
	{
		return roll_0_to_2 == 0;
	}

	// Weighted pick among fitting full earth shapes (0..3). Never repeats last_shape if another fits.
	template<class Roll>
	int Pick_Shape(bool const fits[4], int last_shape, Roll && roll)
	{
		int fit_count = 0;
		for (int s = 0; s < 4; s++) {
			if (fits[s]) {
				fit_count++;
			}
		}
		if (fit_count == 0) {
			return -1;
		}
		bool const avoid_last = (fit_count > 1 && last_shape >= 0 && last_shape < 4 && fits[last_shape]);
		int total = 0;
		int fallback = -1;
		for (int s = 0; s < 4; s++) {
			if (!fits[s] || (avoid_last && s == last_shape)) {
				continue;
			}
			total += Shape_Weight(s);
			fallback = s;
		}
		if (total <= 0) {
			return fallback;
		}
		int ticket = roll(1, total);
		for (int s = 0; s < 4; s++) {
			if (!fits[s] || (avoid_last && s == last_shape)) {
				continue;
			}
			ticket -= Shape_Weight(s);
			if (ticket <= 0) {
				return s;
			}
		}
		return fallback;
	}

	// Engine step rule (foot.cpp Can_Reach): level, or +/-1 level if the lower cell is a ramp.
	constexpr bool Can_Reach(int h1, int r1, int h2, int r2)
	{
		int const d = h2 - h1;
		if (d == 0) return true;
		if (d == 1) return r1 != 0;
		if (d == -1) return r2 != 0;
		return false;
	}

	// Walks connected lane cells of a curved ramp piece from subtile down to the lowest reachable lane cell
	// and returns its map height (base_height + min_local_height). Used by rmgholes.cpp Foot_Of_Way.
	inline int Walk_To_Foot_Height(int piece, int subtile, int map_height)
	{
		CellEntry const * const start = Find_Cell(piece, subtile);
		if (start == nullptr) {
			return map_height;
		}
		int const base = map_height - static_cast<int>(start->Height);
		if (start->Lane == 0) {
			return base;
		}
		PieceInfo const & info = PIECES[piece];
		int const count = static_cast<int>(info.CellCount);
		int const first = static_cast<int>(info.CellFirst);
		int const start_idx = static_cast<int>(start - &CELLS[first]);
		int const w = static_cast<int>(info.Across);
		int const h = static_cast<int>(info.Down);
		int grid_idx[256];
		std::fill_n(grid_idx, std::min(w * h, 256), -1);
		for (int i = 0; i < count; i++) {
			CellEntry const & e = CELLS[first + i];
			int const slot = static_cast<int>(e.Y) * w + static_cast<int>(e.X);
			if (slot >= 0 && slot < 256) {
				grid_idx[slot] = i;
			}
		}
		bool seen[256] = {};
		int queue[256];
		int qh = 0;
		int qt = 0;
		seen[start_idx] = true;
		queue[qt++] = start_idx;
		int min_h = static_cast<int>(start->Height);
		while (qh < qt) {
			int const cur_i = queue[qh++];
			CellEntry const & cur = CELLS[first + cur_i];
			if (cur.Height < min_h) {
				min_h = static_cast<int>(cur.Height);
			}
			for (int dy = -1; dy <= 1; dy++) {
				for (int dx = -1; dx <= 1; dx++) {
					if (dx == 0 && dy == 0) continue;
					int const nx = static_cast<int>(cur.X) + dx;
					int const ny = static_cast<int>(cur.Y) + dy;
					if (nx < 0 || ny < 0 || nx >= w || ny >= h) continue;
					int const slot = ny * w + nx;
					if (slot < 0 || slot >= 256) continue;
					int const ni = grid_idx[slot];
					if (ni < 0 || seen[ni]) continue;
					CellEntry const & nxt = CELLS[first + ni];
					if (nxt.Lane == 0) continue;
					if (!Can_Reach(cur.Height, cur.Ramp, nxt.Height, nxt.Ramp)) continue;
					seen[ni] = true;
					queue[qt++] = ni;
				}
			}
		}
		return base + min_h;
	}
}
