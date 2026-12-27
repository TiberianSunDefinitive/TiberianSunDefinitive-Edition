/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Pure integer geometry and slot helpers for random map generator symmetry.
// Supports Off, 180-degree rotation around the diamond center, and 4-way
// symmetry combining 180-degree rotation with X <-> Y reflection.

namespace RMGSymmetry
{
	enum class Mode
	{
		None = 0,
		Rot180 = 1,
		FourWay = 2,
		Count = 3
	};

	struct Point
	{
		int X = 0;
		int Y = 0;

		constexpr bool operator==(Point const & rhs) const { return(X == rhs.X && Y == rhs.Y); }
		constexpr bool operator!=(Point const & rhs) const { return(!(*this == rhs)); }
	};

	// The diamond coordinate sum that aligns the 180-degree midpoint with the playable bounds. LocalRect begins at
	// (2, 5) on most generated maps, and further in where the land goes on beyond its edge.
	constexpr int Center_Sum(int local_width, int local_height, int local_x = 2, int local_y = 5)
	{
		return(local_width + local_height + 2 * local_x + 2 * local_y + 1);
	}

	constexpr int Copy_Count(Mode mode)
	{
		switch (mode) {
			case Mode::Rot180: return(2);
			case Mode::FourWay: return(4);
			default: return(1);
		}
	}

	constexpr Mode Default_For_Players(int num_players)
	{
		return((num_players == 2 || num_players == 4) ? Mode::Rot180 : Mode::None);
	}

	// Starts a symmetric map leaves without a mirrored twin. The generator places starts in groups of
	// four (4-way, while four remain) or two, so only an odd player count leaves one start alone.
	constexpr int Unmirrored_Starts(Mode mode, int num_players)
	{
		return((mode != Mode::None && num_players > 0 && (num_players % 2) != 0) ? 1 : 0);
	}

	// Starts a 4-way map mirrors only onto each other, for want of two more: those of 2 players, and 2 of 6.
	constexpr int Paired_Starts(Mode mode, int num_players)
	{
		return((mode == Mode::FourWay && num_players > 0 && num_players % 4 >= 2) ? 2 : 0);
	}

	constexpr Mode Clamp_Mode(int raw)
	{
		if (raw <= 0) return(Mode::None);
		if (raw >= (int)Mode::Count) return(Mode::FourWay);
		return((Mode)raw);
	}

	constexpr Point Transform_Cell(Point p, int center_sum, Mode mode, int copy)
	{
		switch (copy) {
			default:
			case 0:
				return(p);
			case 1:
				return(mode == Mode::None ? p : Point{center_sum - p.X, center_sum - p.Y});
			case 2:
				return(mode == Mode::FourWay ? Point{p.Y, p.X} : p);
			case 3:
				return(mode == Mode::FourWay ? Point{center_sum - p.Y, center_sum - p.X} : p);
		}
	}

	// Maps a W x H top-left anchor under symmetry. Copies 2 and 3 (X <-> Y swap) are valid
	// only when the caller verifies the footprint itself is symmetric across X <-> Y.
	constexpr Point Transform_Footprint(Point anchor, int w, int h, int center_sum, Mode mode, int copy)
	{
		switch (copy) {
			default:
			case 0:
				return(anchor);
			case 1:
				return(mode == Mode::None ? anchor : Point{center_sum - anchor.X - (w - 1), center_sum - anchor.Y - (h - 1)});
			case 2:
				return(mode == Mode::FourWay ? Point{anchor.Y, anchor.X} : anchor);
			case 3:
				return(mode == Mode::FourWay ? Point{center_sum - anchor.Y - (h - 1), center_sum - anchor.X - (w - 1)} : anchor);
		}
	}

	constexpr Point Canonical_Cell(Point p, int center_sum, Mode mode)
	{
		if (mode == Mode::None) {
			return(p);
		}
		int const copies = Copy_Count(mode);
		Point best = p;
		for (int k = 1; k < copies; k++) {
			Point const c = Transform_Cell(p, center_sum, mode, k);
			int const cs = c.X + c.Y;
			int const bs = best.X + best.Y;
			if (cs < bs || (cs == bs && (c.X < best.X || (c.X == best.X && c.Y < best.Y)))) {
				best = c;
			}
		}
		return(best);
	}

	constexpr bool Is_Canonical_Cell(Point p, int center_sum, Mode mode)
	{
		return(mode == Mode::None || p == Canonical_Cell(p, center_sum, mode));
	}

	// Facing order matches FacingType: 0=N, 1=NE, 2=E, 3=SE, 4=S, 5=SW, 6=W, 7=NW.
	constexpr int Transform_Facing(int facing, Mode mode, int copy)
	{
		constexpr int swap_xy_facing[8] = {6, 5, 4, 3, 2, 1, 0, 7};
		int const f = ((facing % 8) + 8) % 8;
		switch (copy) {
			default:
			case 0: return(f);
			case 1: return(mode == Mode::None ? f : (f + 4) % 8);
			case 2: return(mode == Mode::FourWay ? swap_xy_facing[f] : f);
			case 3: return(mode == Mode::FourWay ? (swap_xy_facing[f] + 4) % 8 : f);
		}
	}

	enum class RampKind
	{
		North = 0,
		East,
		South,
		West,
		CornerNE,
		CornerSE,
		CornerSW,
		CornerNW
	};

	struct RampSpec
	{
		RampKind Kind = RampKind::South;
		Point C1;
		Point C2;
	};

	constexpr RampSpec Transform_Ramp(RampSpec const & spec, int center_sum, Mode mode, int copy)
	{
		if (mode == Mode::None || copy == 0) {
			return(spec);
		}
		if (copy == 1) {
			RampKind rk = spec.Kind;
			switch (spec.Kind) {
				case RampKind::North: rk = RampKind::South; break;
				case RampKind::South: rk = RampKind::North; break;
				case RampKind::East:  rk = RampKind::West;  break;
				case RampKind::West:  rk = RampKind::East;  break;
				case RampKind::CornerNE: rk = RampKind::CornerSW; break;
				case RampKind::CornerSW: rk = RampKind::CornerNE; break;
				case RampKind::CornerSE: rk = RampKind::CornerNW; break;
				case RampKind::CornerNW: rk = RampKind::CornerSE; break;
			}
			return(RampSpec{rk, Transform_Cell(spec.C1, center_sum, Mode::Rot180, 1), Transform_Cell(spec.C2, center_sum, Mode::Rot180, 1)});
		}
		if (mode != Mode::FourWay) {
			return(spec);
		}
		auto swap_spec = [](RampSpec const & s) -> RampSpec {
			RampKind rk = s.Kind;
			switch (s.Kind) {
				case RampKind::North: rk = RampKind::West; break;
				case RampKind::West:  rk = RampKind::North; break;
				case RampKind::South: rk = RampKind::East; break;
				case RampKind::East:  rk = RampKind::South; break;
				case RampKind::CornerSE: rk = RampKind::CornerSE; break;
				case RampKind::CornerNW: rk = RampKind::CornerNW; break;
				case RampKind::CornerNE: rk = RampKind::CornerSW; break;
				case RampKind::CornerSW: rk = RampKind::CornerNE; break;
			}
			return(RampSpec{rk, Point{s.C2.Y, s.C2.X}, Point{s.C1.Y, s.C1.X}});
		};
		RampSpec const swapped = swap_spec(spec);
		if (copy == 2) {
			return(swapped);
		}
		return(Transform_Ramp(swapped, center_sum, Mode::Rot180, 1));
	}
}
