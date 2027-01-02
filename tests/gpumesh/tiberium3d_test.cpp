/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "meshpose.h"
#include "tiberium3d.h"
#include <cstdio>

int Tiberium3D_Tests()
{
	using namespace GpuMeshPose;
	int failed = 0;
	auto check = [&](bool ok, char const * what) {
		if (!ok) { ++failed; std::printf("Tiberium: %s\n", what); }
	};
	using Tiberium3D::Visual_Species;
	check(Visual_Species(TIBERIUM_RIPARIUS, "Blue") == 0, "Riparius stays green");
	check(Visual_Species(TIBERIUM_VINIFERA, "Red") == 1, "Vinifera stays blue");
	check(Visual_Species(TIBERIUM_CRUENTUS, nullptr) == 1, "stock Cruentus");
	check(Visual_Species(TIBERIUM_CRUENTUS, "NeonBlue") == 1, "blue Cruentus");
	check(Visual_Species(TIBERIUM_CRUENTUS, "DarkRed") == 2, "red overrides Cruentus");
	check(Visual_Species(TIBERIUM_ABOREUS, nullptr) == 0, "stock Aboreus");
	check(Visual_Species(TIBERIUM_ABOREUS, "Cyan") == 1, "cyan Aboreus");
	check(Visual_Species(TIBERIUM_ABOREUS, "BLUE") == 1, "blue Aboreus");
	check(Visual_Species(TIBERIUM_ABOREUS, "RED") == 2, "red Aboreus");
	int const root[] = {-1};
	check(Find_Rig(1, root, [](int) { return "ROOT"; }) == RIG_TIBERIUM, "root");
	check(Find_Rig(1, root, [](int) { return "hull"; }) == RIG_VEHICLE, "vehicle");
	for (int species = 0; species < 3; ++species) {
		int seen = 0;
		for (int i = -64; i < 64; ++i) {
			auto const a = Evaluate_Tiberium_Cluster(i, 13, species, 1, 0, 0, false, false, true);
			auto const b = Evaluate_Tiberium_Cluster(i, 13, species, 11, 2, 1, true, true, false);
			check(a.Variant == b.Variant && a.Yaw == b.Yaw && a.Yaw >= 0 && a.Yaw < 2*PI_F, "stable orientation");
			seen |= 1 << a.Variant;
		}
		check(seen == (species == 2 ? 3 : 15), "variant coverage");
	}
	float previous = 0;
	for (int i = 0; i <= 11; ++i) {
		float const s = Evaluate_Tiberium_Cluster(2, 3, 0, i, 0, 0, false, false, true).Scale;
		check(s > previous && s >= 0.32f && s <= 1 && (i || s == 0.32f), "growth");
		previous = s;
	}
	check(previous == 1, "mature");
	for (int ramp = 1; ramp <= 4; ++ramp) {
		auto const p = Evaluate_Tiberium_Cluster(1, 2, 0, 1, ramp, 0, false, false, true);
		auto const m = p.Tilt.M;
		float const d = m[0]*(m[5]*m[10]-m[6]*m[9]) - m[1]*(m[4]*m[10]-m[6]*m[8]) + m[2]*(m[4]*m[9]-m[5]*m[8]);
		check(std::abs(d-1) < 0.0001f && m[10] < 1, "proper ramp rotation");
	}
	auto light = [](float night, bool ion, bool fog, bool glow) {
		return Evaluate_Tiberium_Cluster(1, 2, 0, 1, 0, night, ion, fog, glow).FixtureScale;
	};
	float const day = light(0, false, false, true);
	check(light(1, false, false, true) > day && light(0, true, false, true) < day
		&& light(0, false, true, true) < day && light(1, false, false, false) == 0, "emission");

	// Shroud visibility: flat ground (classic vs soft-shroud 1-cell border skirt, zero deep-shroud leak).
	{
		auto const flat_edge = [](int x, int y) { return x <= 20 && y <= 20; };
		check(Tiberium3D::Visible_Near_Shroud(20, 20, 0, false, flat_edge), "flat mapped cell visible (classic)");
		check(!Tiberium3D::Visible_Near_Shroud(21, 20, 0, false, flat_edge), "flat unmapped neighbor hidden (classic)");
		check(Tiberium3D::Visible_Near_Shroud(21, 20, 0, true, flat_edge), "flat straight border skirt visible (soft shroud)");
		check(Tiberium3D::Visible_Near_Shroud(21, 21, 0, true, flat_edge), "flat diagonal corner skirt visible (soft shroud)");
		check(!Tiberium3D::Visible_Near_Shroud(22, 20, 0, true, flat_edge), "flat cell 2 tiles in shroud hidden (soft shroud)");
		check(!Tiberium3D::Visible_Near_Shroud(22, 22, 0, true, flat_edge), "flat diagonal 2 tiles in shroud hidden (soft shroud)");
	}

	// Shroud visibility: elevated terrain (Height = 2 -> apparent (-1,-1); Height = 4 -> apparent (-2,-2)).
	{
		auto const only_at = [](int ox, int oy) {
			return [ox, oy](int x, int y) { return x == ox && y == oy; };
		};
		// Height=2 cell (30,30) sits over apparent Z=0 cell (29,29): visible as soon as (29,29) is mapped, even though raw (30,30) is unmapped.
		check(Tiberium3D::Visible_Near_Shroud(30, 30, 2, false, only_at(29, 29)), "height-2 cell visible when apparent (x-1,y-1) mapped");
		check(!Tiberium3D::Visible_Near_Shroud(30, 30, 2, false, only_at(30, 30)), "height-2 cell hidden when only raw (x,y) mapped (classic)");
		check(Tiberium3D::Visible_Near_Shroud(30, 30, 2, true, only_at(28, 28)), "height-2 cell enters soft-shroud skirt at (x-2,y-2)");
		check(!Tiberium3D::Visible_Near_Shroud(30, 30, 2, true, only_at(27, 27)), "height-2 cell stays hidden 2 tiles past apparent cell");

		// Height=4 cell (30,30) sits over apparent Z=0 cell (28,28).
		check(Tiberium3D::Visible_Near_Shroud(30, 30, 4, false, only_at(28, 28)), "height-4 cell visible when apparent (x-2,y-2) mapped");
		check(!Tiberium3D::Visible_Near_Shroud(30, 30, 4, false, only_at(29, 29)), "height-4 cell hidden when only (x-1,y-1) mapped (classic)");
		check(Tiberium3D::Visible_Near_Shroud(30, 30, 4, true, only_at(27, 28)), "height-4 cell enters soft-shroud skirt 1 cell from apparent");
		check(!Tiberium3D::Visible_Near_Shroud(30, 30, 4, true, only_at(30, 30)), "height-4 cell hidden when only raw (x,y) mapped (2 cells from apparent)");

		// Odd height (Height=1) straddles apparent (29,29) and (30,30): classic checks both; soft skirt covers union of both 3x3 rings.
		check(Tiberium3D::Visible_Near_Shroud(30, 30, 1, false, only_at(29, 29)), "height-1 cell visible via upper apparent cell");
		check(Tiberium3D::Visible_Near_Shroud(30, 30, 1, false, only_at(30, 30)), "height-1 cell visible via lower apparent cell");
		check(Tiberium3D::Visible_Near_Shroud(30, 30, 1, true, only_at(28, 28)), "height-1 soft skirt covers NW of upper apparent cell");
		check(Tiberium3D::Visible_Near_Shroud(30, 30, 1, true, only_at(31, 31)), "height-1 soft skirt covers SE of lower apparent cell");
		check(Tiberium3D::Visible_Near_Shroud(30, 30, 1, true, only_at(31, 29)), "height-1 soft skirt covers NE of lower apparent cell");
		check(!Tiberium3D::Visible_Near_Shroud(30, 30, 1, true, only_at(28, 31)), "height-1 soft skirt excludes far SW corner outside both 3x3 rings");
		check(!Tiberium3D::Visible_Near_Shroud(30, 30, 1, true, only_at(31, 28)), "height-1 soft skirt excludes far NE corner outside both 3x3 rings");
		check(!Tiberium3D::Visible_Near_Shroud(30, 30, 1, true, only_at(32, 32)), "height-1 stays hidden 2 tiles SE of lower apparent cell");
	}

	// Shroud dependent propagation: changing Z=0 cell (sx,sy) visits SE elevated cells and NW raised top-edge stand-ins.
	{
		auto const in_local = [](int x, int y, bool height_aware) {
			if (x < 0 || y < 0 || x >= 64 || y >= 64) return false;
			return !height_aware || (x + y >= 10);
		};
		bool hit_self = false, hit_h2 = false, hit_h4 = false, hit_top1 = false, hit_top2 = false, hit_out = false;
		int count = 0;
		Tiberium3D::For_Each_Shroud_Dependent(5, 5, 64, in_local, [&](int cx, int cy) {
			++count;
			if (cx == 5 && cy == 5) hit_self = true;
			if (cx == 6 && cy == 6) hit_h2 = true;
			if (cx == 7 && cy == 7) hit_h4 = true;
			if (cx == 4 && cy == 4) hit_top1 = true;
			if (cx == 3 && cy == 3) hit_top2 = true;
			if (cx < 0 || cy < 0 || cx >= 64 || cy >= 64) hit_out = true;
		});
		// (5,5) has x+y=10 (first mappable row); (4,4)..(0,0) are 5 raised top-edge cells, plus (5,5)..(21,21) = 17 SE cells -> 22 total.
		check(hit_self && hit_h2 && hit_h4 && hit_top1 && hit_top2 && !hit_out && count == 22,
			"shroud dependent walk covers self, SE elevated cells, and NW raised top-edge stand-ins");

		// Near SE map boundary: stops cleanly at map_side without out-of-bounds visits.
		int edge_count = 0;
		bool edge_oob = false;
		Tiberium3D::For_Each_Shroud_Dependent(62, 61, 64, in_local, [&](int cx, int cy) {
			++edge_count;
			if (cx < 0 || cy < 0 || cx >= 64 || cy >= 64) edge_oob = true;
		});
		check(edge_count == 2 && !edge_oob, "shroud dependent walk clamps cleanly at map boundary");
	}
	return failed;
}
