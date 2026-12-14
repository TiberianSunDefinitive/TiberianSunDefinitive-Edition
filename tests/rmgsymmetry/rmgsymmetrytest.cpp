/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Verifies the coordinate, footprint, facing, ramp, and canonical orbit invariants
// used by symmetric random map generation.

#include "rmgsymmetry.h"

#include <cstdio>
#include <set>
#include <utility>


namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

bool Same_Point(RMGSymmetry::Point a, RMGSymmetry::Point b)
{
	return(a.X == b.X && a.Y == b.Y);
}

bool Same_Ramp(RMGSymmetry::RampSpec const & a, RMGSymmetry::RampSpec const & b)
{
	return(a.Kind == b.Kind && Same_Point(a.C1, b.C1) && Same_Point(a.C2, b.C2));
}

}


int main()
{
	Check(RMGSymmetry::Default_For_Players(2) == RMGSymmetry::Mode::Rot180, "2-player defaults to 180-degree symmetry");
	Check(RMGSymmetry::Default_For_Players(4) == RMGSymmetry::Mode::Rot180, "4-player defaults to 180-degree symmetry");
	Check(RMGSymmetry::Default_For_Players(3) == RMGSymmetry::Mode::None, "3-player defaults to Off");
	Check(RMGSymmetry::Default_For_Players(6) == RMGSymmetry::Mode::None, "6-player defaults to Off");
	Check(RMGSymmetry::Default_For_Players(8) == RMGSymmetry::Mode::None, "8-player defaults to Off");

	Check(RMGSymmetry::Copy_Count(RMGSymmetry::Mode::None) == 1, "Off uses 1 copy");
	Check(RMGSymmetry::Copy_Count(RMGSymmetry::Mode::Rot180) == 2, "180-degree uses 2 copies");
	Check(RMGSymmetry::Copy_Count(RMGSymmetry::Mode::FourWay) == 4, "4-way uses 4 copies");

	Check(RMGSymmetry::Unmirrored_Starts(RMGSymmetry::Mode::None, 3) == 0, "Off has no unmirrored start to warn of");
	Check(RMGSymmetry::Unmirrored_Starts(RMGSymmetry::Mode::Rot180, 3) == 1, "180-degree with 3 players leaves one alone");
	Check(RMGSymmetry::Unmirrored_Starts(RMGSymmetry::Mode::Rot180, 4) == 0, "180-degree with 4 players pairs every start");
	Check(RMGSymmetry::Unmirrored_Starts(RMGSymmetry::Mode::FourWay, 2) == 0, "4-way with 2 players is one 180-degree pair");
	Check(RMGSymmetry::Unmirrored_Starts(RMGSymmetry::Mode::FourWay, 6) == 0, "4-way with 6 players is a group of 4 and a pair");
	Check(RMGSymmetry::Unmirrored_Starts(RMGSymmetry::Mode::FourWay, 7) == 1, "4-way with 7 players leaves one alone");

	Check(RMGSymmetry::Clamp_Mode(-5) == RMGSymmetry::Mode::None, "negative symmetry mode clamped");
	Check(RMGSymmetry::Clamp_Mode(99) == RMGSymmetry::Mode::FourWay, "oversize symmetry mode clamped");
	Check(RMGSymmetry::Clamp_Mode((int)RMGSymmetry::Mode::FourWay) == RMGSymmetry::Mode::FourWay, "valid 4-way mode preserved");

	{
		int const lw = 75;
		int const lh = 75;
		int const csum = RMGSymmetry::Center_Sum(lw, lh);
		Check(csum == 165, "Center_Sum matches LocalWidth + LocalHeight + 15");

		bool inv_180 = true;
		bool group_4way = true;
		bool canonical_unique = true;

		for (int y = 20; y < 130; y += 5) {
			for (int x = 20; x < 130; x += 5) {
				RMGSymmetry::Point const p{x, y};
				RMGSymmetry::Point const r = RMGSymmetry::Transform_Cell(p, csum, RMGSymmetry::Mode::Rot180, 1);
				if (!Same_Point(RMGSymmetry::Transform_Cell(r, csum, RMGSymmetry::Mode::Rot180, 1), p)) {
					inv_180 = false;
				}

				RMGSymmetry::Point q[4];
				int canon_hits = 0;
				RMGSymmetry::Point const expected_canon = RMGSymmetry::Canonical_Cell(p, csum, RMGSymmetry::Mode::FourWay);
				std::set<std::pair<int, int>> distinct;
				for (int k = 0; k < 4; k++) {
					q[k] = RMGSymmetry::Transform_Cell(p, csum, RMGSymmetry::Mode::FourWay, k);
					if (!Same_Point(RMGSymmetry::Transform_Cell(q[k], csum, RMGSymmetry::Mode::FourWay, k), p)) {
						group_4way = false;
					}
					if (!Same_Point(RMGSymmetry::Canonical_Cell(q[k], csum, RMGSymmetry::Mode::FourWay), expected_canon)) {
						canonical_unique = false;
					}
					if (distinct.insert(std::make_pair(q[k].X, q[k].Y)).second) {
						if (RMGSymmetry::Is_Canonical_Cell(q[k], csum, RMGSymmetry::Mode::FourWay)) {
							canon_hits++;
						}
					}
				}
				if (canon_hits != 1) {
					canonical_unique = false;
				}
				if (!Same_Point(RMGSymmetry::Transform_Cell(q[1], csum, RMGSymmetry::Mode::FourWay, 2), q[3])) {
					group_4way = false;
				}
			}
		}

		Check(inv_180, "180-degree cell transform is an involution");
		Check(group_4way, "4-way cell transforms form Klein four-group");
		Check(canonical_unique, "every orbit has exactly one canonical representative");
	}

	{
		// Exact footprint mapping for asymmetric 3x2 buildings under 180 and square 2x2 buildings under 4-way.
		int const csum = RMGSymmetry::Center_Sum(60, 80);
		RMGSymmetry::Point const base{45, 55};
		RMGSymmetry::Point const rot = RMGSymmetry::Transform_Footprint(base, 3, 2, csum, RMGSymmetry::Mode::Rot180, 1);
		std::set<std::pair<int, int>> expected_rot;
		std::set<std::pair<int, int>> actual_rot;
		for (int dy = 0; dy < 2; dy++) {
			for (int dx = 0; dx < 3; dx++) {
				RMGSymmetry::Point const m = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{base.X + dx, base.Y + dy}, csum, RMGSymmetry::Mode::Rot180, 1);
				expected_rot.insert(std::make_pair(m.X, m.Y));
				actual_rot.insert(std::make_pair(rot.X + dx, rot.Y + dy));
			}
		}
		Check(expected_rot == actual_rot, "3x2 building footprint maps cell-for-cell under 180-degree");

		RMGSymmetry::Point const wf{50, 62};
		bool quad_ok = true;
		for (int copy = 0; copy < 4; copy++) {
			RMGSymmetry::Point const anchor = RMGSymmetry::Transform_Footprint(wf, 2, 2, csum, RMGSymmetry::Mode::FourWay, copy);
			std::set<std::pair<int, int>> exp_set;
			std::set<std::pair<int, int>> act_set;
			for (int dy = 0; dy < 2; dy++) {
				for (int dx = 0; dx < 2; dx++) {
					RMGSymmetry::Point const m = RMGSymmetry::Transform_Cell(RMGSymmetry::Point{wf.X + dx, wf.Y + dy}, csum, RMGSymmetry::Mode::FourWay, copy);
					exp_set.insert(std::make_pair(m.X, m.Y));
					act_set.insert(std::make_pair(anchor.X + dx, anchor.Y + dy));
				}
			}
			if (exp_set != act_set) quad_ok = false;
		}
		Check(quad_ok, "2x2 factory footprint maps cell-for-cell under all 4-way copies");
	}

	{
		bool facing_ok = true;
		for (int f = 0; f < 8; f++) {
			int const r = RMGSymmetry::Transform_Facing(f, RMGSymmetry::Mode::Rot180, 1);
			if (RMGSymmetry::Transform_Facing(r, RMGSymmetry::Mode::Rot180, 1) != f) facing_ok = false;
			int const s = RMGSymmetry::Transform_Facing(f, RMGSymmetry::Mode::FourWay, 2);
			int const rs = RMGSymmetry::Transform_Facing(s, RMGSymmetry::Mode::FourWay, 1);
			if (rs != RMGSymmetry::Transform_Facing(f, RMGSymmetry::Mode::FourWay, 3)) facing_ok = false;
			if (RMGSymmetry::Transform_Facing(s, RMGSymmetry::Mode::FourWay, 2) != f) facing_ok = false;
		}
		Check(RMGSymmetry::Transform_Facing(0, RMGSymmetry::Mode::FourWay, 2) == 6
			&& RMGSymmetry::Transform_Facing(2, RMGSymmetry::Mode::FourWay, 2) == 4
			&& RMGSymmetry::Transform_Facing(1, RMGSymmetry::Mode::FourWay, 2) == 5, "X<->Y swaps N/W, E/S, and NE/SW");
		Check(facing_ok, "facing transforms obey 4-way group laws");
	}

	{
		int const csum = RMGSymmetry::Center_Sum(75, 75);
		RMGSymmetry::RampSpec const samples[8] = {
			{RMGSymmetry::RampKind::North, {54, 49}, {46, 49}},
			{RMGSymmetry::RampKind::East, {51, 54}, {51, 46}},
			{RMGSymmetry::RampKind::South, {46, 51}, {54, 51}},
			{RMGSymmetry::RampKind::West, {49, 46}, {49, 54}},
			{RMGSymmetry::RampKind::CornerNE, {55, 55}, {45, 45}},
			{RMGSymmetry::RampKind::CornerSE, {45, 55}, {55, 45}},
			{RMGSymmetry::RampKind::CornerSW, {45, 45}, {55, 55}},
			{RMGSymmetry::RampKind::CornerNW, {55, 45}, {45, 55}}
		};
		bool ramp_inv = true;
		bool ramp_group = true;
		for (RMGSymmetry::RampSpec const & s : samples) {
			RMGSymmetry::RampSpec const r1 = RMGSymmetry::Transform_Ramp(s, csum, RMGSymmetry::Mode::Rot180, 1);
			if (!Same_Ramp(RMGSymmetry::Transform_Ramp(r1, csum, RMGSymmetry::Mode::Rot180, 1), s)) ramp_inv = false;
			RMGSymmetry::RampSpec const xy = RMGSymmetry::Transform_Ramp(s, csum, RMGSymmetry::Mode::FourWay, 2);
			if (!Same_Ramp(RMGSymmetry::Transform_Ramp(xy, csum, RMGSymmetry::Mode::FourWay, 2), s)) ramp_group = false;
			RMGSymmetry::RampSpec const b = RMGSymmetry::Transform_Ramp(xy, csum, RMGSymmetry::Mode::FourWay, 1);
			if (!Same_Ramp(b, RMGSymmetry::Transform_Ramp(s, csum, RMGSymmetry::Mode::FourWay, 3))) ramp_group = false;
		}
		Check(ramp_inv, "all 8 ramp builders are 180-degree involutions");
		Check(ramp_group, "all 8 ramp builders obey 4-way X<->Y group closure");
	}

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
