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

#include "rmgheights.h"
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
	Check(RMGSymmetry::Paired_Starts(RMGSymmetry::Mode::FourWay, 2) == 2 && RMGSymmetry::Paired_Starts(RMGSymmetry::Mode::FourWay, 6) == 2, "4-way with 2 or 6 players says so of the pair");
	Check(RMGSymmetry::Paired_Starts(RMGSymmetry::Mode::FourWay, 4) == 0 && RMGSymmetry::Paired_Starts(RMGSymmetry::Mode::FourWay, 8) == 0, "4-way with 4 or 8 players has only groups of four");
	Check(RMGSymmetry::Paired_Starts(RMGSymmetry::Mode::Rot180, 6) == 0 && RMGSymmetry::Paired_Starts(RMGSymmetry::Mode::None, 2) == 0, "180-degree is made of pairs, and Off has none");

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

	{
		// Healthy 4-level transitions stay untouched.
		RMGHeights::Grid clean;
		clean.Set_Size(20, 20);
		for (int y = 0; y < 20; y++) {
			for (int x = 0; x < 20; x++) {
				int const i = clean.Index(x, y);
				clean.Valid[i] = 1;
				clean.Height[i] = (x < 6) ? 0 : (x < 14 ? 4 : 8);
			}
		}
		bool const moved_clean = RMGHeights::Separate_Steep(clean, RMGSymmetry::Mode::Rot180, 19);
		Check(!moved_clean && !RMGHeights::Has_Steep_Jump(clean), "grid with only 4-level transitions stays untouched");

		// Rot180 seam with 8 meeting 0 (seed 405 geometry) terraces symmetrically with >= 4 cells of height 4.
		RMGHeights::Grid seam;
		seam.Set_Size(32, 32);
		int const csum = 31;
		for (int y = 0; y < 32; y++) {
			for (int x = 0; x < 32; x++) {
				int const i = seam.Index(x, y);
				seam.Valid[i] = 1;
				if (x + y <= csum / 2 * 2) {
					seam.Height[i] = (x > y) ? 8 : 0;
				}
			}
		}
		for (int y = 0; y < 32; y++) {
			for (int x = 0; x < 32; x++) {
				if (!RMGSymmetry::Is_Canonical_Cell({x, y}, csum, RMGSymmetry::Mode::Rot180)) continue;
				RMGSymmetry::Point const twin = RMGSymmetry::Transform_Cell({x, y}, csum, RMGSymmetry::Mode::Rot180, 1);
				seam.Height[seam.Index(twin.X, twin.Y)] = seam.Height[seam.Index(x, y)];
			}
		}
		Check(RMGHeights::Has_Steep_Jump(seam), "mirrored 0/8 halves produce a steep seam before separation");
		bool const moved_seam = RMGHeights::Separate_Steep(seam, RMGSymmetry::Mode::Rot180, csum);
		bool sym_kept = true;
		int min_dist_8_to_0 = 99;
		for (int y = 0; y < 32; y++) {
			for (int x = 0; x < 32; x++) {
				RMGSymmetry::Point const twin = RMGSymmetry::Transform_Cell({x, y}, csum, RMGSymmetry::Mode::Rot180, 1);
				if (seam.Height[seam.Index(x, y)] != seam.Height[seam.Index(twin.X, twin.Y)]) sym_kept = false;
				if (seam.Height[seam.Index(x, y)] == 8) {
					for (int ny = 0; ny < 32; ny++) {
						for (int nx = 0; nx < 32; nx++) {
							if (seam.Height[seam.Index(nx, ny)] == 0) {
								int const d = std::max(std::abs(x - nx), std::abs(y - ny));
								if (d < min_dist_8_to_0) min_dist_8_to_0 = d;
							}
						}
					}
				}
			}
		}
		Check(moved_seam && !RMGHeights::Has_Steep_Jump(seam), "Separate_Steep eliminates every >4-level jump on Rot180 seam");
		Check(sym_kept, "Separate_Steep preserves exact Rot180 height symmetry");
		Check(min_dist_8_to_0 >= RMGHeights::TERRACE_BUFFER + 1, "height 8 and height 0 stay at least 4 cells apart");

		// Multi-tier 12-to-0 jump converges cleanly with fixed water cells untouched.
		RMGHeights::Grid multi;
		multi.Set_Size(24, 10);
		for (int y = 0; y < 10; y++) {
			for (int x = 0; x < 24; x++) {
				int const i = multi.Index(x, y);
				multi.Valid[i] = 1;
				if (x < 4) {
					multi.Height[i] = 0;
					multi.Fixed[i] = 1;
				} else {
					multi.Height[i] = 12;
				}
			}
		}
		bool const moved_multi = RMGHeights::Separate_Steep(multi, RMGSymmetry::Mode::None, 0);
		bool water_kept = true;
		for (int y = 0; y < 10; y++) {
			for (int x = 0; x < 4; x++) {
				if (multi.Height[multi.Index(x, y)] != 0) water_kept = false;
			}
		}
		Check(moved_multi && !RMGHeights::Has_Steep_Jump(multi) && water_kept, "multi-tier 12-to-0 jump terraces without moving fixed water");

		// Rot180 0|8|8|8|12|12 must lower 12->8 once (not double-lower 12->8->4 across twins).
		RMGHeights::Grid rot12;
		rot12.Set_Size(24, 24);
		int const csum12 = 23;
		for (int y = 0; y < 24; y++) {
			for (int x = 0; x < 24; x++) {
				int const i = rot12.Index(x, y);
				rot12.Valid[i] = 1;
				int const s = x + y;
				if (s <= 11) {
					rot12.Height[i] = 0;
				} else if (s <= 14) {
					rot12.Height[i] = 8;
				} else if (s <= 23) {
					rot12.Height[i] = 12;
				}
			}
		}
		for (int y = 0; y < 24; y++) {
			for (int x = 0; x < 24; x++) {
				if (!RMGSymmetry::Is_Canonical_Cell({x, y}, csum12, RMGSymmetry::Mode::Rot180)) continue;
				RMGSymmetry::Point const twin = RMGSymmetry::Transform_Cell({x, y}, csum12, RMGSymmetry::Mode::Rot180, 1);
				rot12.Height[rot12.Index(twin.X, twin.Y)] = rot12.Height[rot12.Index(x, y)];
			}
		}
		RMGHeights::Separate_Steep(rot12, RMGSymmetry::Mode::Rot180, csum12);
		bool rot12_sym = true;
		for (int y = 0; y < 24; y++) {
			for (int x = 0; x < 24; x++) {
				RMGSymmetry::Point const twin = RMGSymmetry::Transform_Cell({x, y}, csum12, RMGSymmetry::Mode::Rot180, 1);
				if (rot12.Height[rot12.Index(x, y)] != rot12.Height[rot12.Index(twin.X, twin.Y)]) rot12_sym = false;
			}
		}
		Check(!RMGHeights::Has_Steep_Jump(rot12) && rot12_sym, "Rot180 0/8/12 profile lowers once per orbit without creating 4/12 jumps");

		// FourWay self-symmetric diagonals (x==y and x+y==csum) with 0/8/12 must not double-step.
		RMGHeights::Grid fw;
		fw.Set_Size(21, 21);
		int const csum_fw = 20;
		for (int y = 0; y < 21; y++) {
			for (int x = 0; x < 21; x++) {
				int const i = fw.Index(x, y);
				fw.Valid[i] = 1;
				int const dist_center = std::max(std::abs(x - 10), std::abs(y - 10));
				fw.Height[i] = (dist_center <= 2) ? 12 : ((dist_center <= 5) ? 8 : 0);
			}
		}
		RMGHeights::Separate_Steep(fw, RMGSymmetry::Mode::FourWay, csum_fw);
		bool fw_sym = true;
		for (int y = 0; y < 21; y++) {
			for (int x = 0; x < 21; x++) {
				for (int copy = 1; copy < 4; copy++) {
					RMGSymmetry::Point const pt = RMGSymmetry::Transform_Cell({x, y}, csum_fw, RMGSymmetry::Mode::FourWay, copy);
					if (fw.Height[fw.Index(x, y)] != fw.Height[fw.Index(pt.X, pt.Y)]) fw_sym = false;
				}
			}
		}
		Check(!RMGHeights::Has_Steep_Jump(fw) && fw_sym, "FourWay diagonal and center cells do not double-step");

		// Narrow land strip between fixed high water (12) and fixed low water (0) must converge cleanly.
		RMGHeights::Grid squeeze;
		squeeze.Set_Size(12, 8);
		for (int y = 0; y < 8; y++) {
			for (int x = 0; x < 12; x++) {
				int const i = squeeze.Index(x, y);
				squeeze.Valid[i] = 1;
				if (x < 4) {
					squeeze.Height[i] = 12;
					squeeze.Fixed[i] = 1;
				} else if (x >= 8) {
					squeeze.Height[i] = 0;
					squeeze.Fixed[i] = 1;
				} else {
					squeeze.Height[i] = 0;
				}
			}
		}
		RMGHeights::Separate_Steep(squeeze, RMGSymmetry::Mode::None, 0);
		Check(!RMGHeights::Has_Steep_Jump(squeeze)
			&& squeeze.Height[squeeze.Index(0, 4)] == 12 && squeeze.Height[squeeze.Index(10, 4)] == 0,
			"Step B caps raises near lower fixed water without oscillating");

		// Vertical (+1,+1) and horizontal (+1,-1) staircase cliffs are broken symmetrically.
		RMGHeights::Grid stairs;
		stairs.Set_Size(36, 36);
		int const csum_s = 35;
		for (int y = 0; y < 36; y++) {
			for (int x = 0; x < 36; x++) {
				int const i = stairs.Index(x, y);
				stairs.Valid[i] = 1;
				stairs.Height[i] = (x + y <= csum_s) ? ((x - y >= 0) ? 4 : 0) : 0;
			}
		}
		for (int y = 0; y < 36; y++) {
			for (int x = 0; x < 36; x++) {
				if (!RMGSymmetry::Is_Canonical_Cell({x, y}, csum_s, RMGSymmetry::Mode::Rot180)) continue;
				RMGSymmetry::Point const twin = RMGSymmetry::Transform_Cell({x, y}, csum_s, RMGSymmetry::Mode::Rot180, 1);
				stairs.Height[stairs.Index(twin.X, twin.Y)] = stairs.Height[stairs.Index(x, y)];
			}
		}
		bool const broke_stairs = RMGHeights::Break_Staircase_Cliffs(stairs, RMGSymmetry::Mode::Rot180, csum_s);
		bool stairs_sym = true;
		for (int y = 0; y < 36; y++) {
			for (int x = 0; x < 36; x++) {
				RMGSymmetry::Point const twin = RMGSymmetry::Transform_Cell({x, y}, csum_s, RMGSymmetry::Mode::Rot180, 1);
				if (stairs.Height[stairs.Index(x, y)] != stairs.Height[stairs.Index(twin.X, twin.Y)]) stairs_sym = false;
			}
		}
		Check(broke_stairs && stairs_sym && !RMGHeights::Has_Steep_Jump(stairs),
			"Break_Staircase_Cliffs breaks long diagonal cliffs symmetrically without steep jumps");
	}

	std::printf("%s\n", Failures == 0 ? "PASS" : "FAIL");
	return(Failures == 0 ? 0 : 1);
}
