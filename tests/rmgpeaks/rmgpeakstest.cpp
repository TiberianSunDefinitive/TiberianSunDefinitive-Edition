/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Checks the rules for Pacific Northwest high mountain massifs and glaciers (wave 8400):
// upper scenery reach clamping (16 -> 312 px, 25 -> 540 px), RMGEdge::Is_Seen parity,
// sparse populated tile tables for Cascades / Olympics / Garibaldi, height limits,
// no-tree band (-39..39), weighted family picker skipping unavailable families, and
// RMGMountain::Kind::PEAK block parsing.

#include "rmgpeaks.h"

#include <cstdint>
#include <cstdio>
#include <set>

using namespace RMGPeaks;

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-96s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) Failures++;
}

void Check_Upper_Reach_Clamp()
{
	using namespace MapBounds;
	int const LX = 9, LW = 64, LH = 72;
	int const W = LW + 2 * LX;

	Box const play16 = Play_Area(W, LX, 16, LW, LH);
	Box const map16 = Map_Area(W, LH + 16 + 12);
	Check(SCENERY_REACH[SIDE_TOP] == 540, "upper SCENERY_REACH constant is 540 px");
	Check(Scenery_Reach(play16, map16, SIDE_TOP) == 312, "legacy 16-cell upper margin clamps strictly to 312 px");

	Box const play25 = Play_Area(W, LX, 25, LW, LH);
	Box const map25 = Map_Area(W, LH + 25 + 12);
	Check(Scenery_Reach(play25, map25, SIDE_TOP) == 540, "25-cell upper margin reaches full 540 px");

	Box const play5 = Play_Area(W, 2, 5, LW, LH);
	Box const map5 = Map_Area(W, LH + 5 + 7);
	Check(Scenery_Reach(play5, map5, SIDE_TOP) == 60, "5-cell classic upper margin stays 60 px");

	Box const play17 = Play_Area(W, LX, 17, LW, LH);
	Box const map17 = Map_Area(W, LH + 17 + 12);
	Check(Scenery_Reach(play17, map17, SIDE_TOP) == 17 * TILE_H - SCENERY_KEEP, "margins above 16 cells scale up cleanly to 540 px");

	// RMGEdge::Is_Seen parity on legacy 16-cell margin (312 + 72 = 384 px -> row 31 is seen, row 32 is not).
	RMGEdge::Past p31;
	p31.Above = 31;
	RMGEdge::Past p32;
	p32.Above = 32;
	Check(RMGEdge::Is_Seen(p31, RMGEdge::TREE_RISE) && !RMGEdge::Is_Seen(p32, RMGEdge::TREE_RISE),
		"RMGEdge::Is_Seen defaults to legacy 312 px upper reach (row 31 seen, 32 hidden)");
	Check(RMGEdge::Is_Seen(p31, RMGEdge::TREE_RISE, 312) && !RMGEdge::Is_Seen(p32, RMGEdge::TREE_RISE, 312),
		"RMGEdge::Is_Seen with 312 px upper reach matches legacy edge woods");

	// On a 25-cell massif margin (540 + 72 = 612 px -> row 50 is seen, row 51 is not).
	RMGEdge::Past p50;
	p50.Above = 50;
	RMGEdge::Past p51;
	p51.Above = 51;
	Check(RMGEdge::Is_Seen(p50, RMGEdge::TREE_RISE, 540) && !RMGEdge::Is_Seen(p51, RMGEdge::TREE_RISE, 540),
		"RMGEdge::Is_Seen with 540 px upper reach shows rows through 50 (51 hidden)");
}

void Check_Populated_Tiles()
{
	std::set<int> const expected_cascades = { 49, 50, 51, 53, 54, 55, 56, 57, 58, 61, 62, 63, 65 };
	std::set<int> const expected_olympics = { 67, 68, 79, 80, 81, 82, 85, 86, 87, 88, 91, 92, 93, 94 };
	std::set<int> const expected_garibaldi = { 97, 98, 99, 100, 103, 104, 105, 106, 109, 110, 111, 112, 113, 114 };
	std::set<int> const expected_gaps = {
		52, 59, 60, 64, 66,
		69, 70, 71, 72, 73, 74, 75, 76, 77, 78,
		83, 84, 89, 90, 95, 96, 101, 102, 107, 108,
	};

	auto check_family = [](Family fam, std::set<int> const & expected, char const * label) {
		FamilySpec const & spec = Spec_Of(fam);
		std::set<int> actual;
		bool bounds_ok = true;
		for (int i = 0; i < spec.TileCount; i++) {
			TileSpec const & t = spec.Tiles[i];
			actual.insert(t.Place);
			bounds_ok = bounds_ok && t.Width >= 1 && t.Width <= 16 && t.Height >= 1 && t.Height <= 16
				&& Family_Of_Place(t.Place) == fam && Is_Populated_Place(t.Place) && !Is_Sparse_Gap(t.Place);
		}
		Check(actual == expected && bounds_ok && spec.TileCount == (int)expected.size(), label);
	};

	check_family(Family::CASCADES, expected_cascades, "cascades has exact 13 populated tiles within 16x16");
	check_family(Family::OLYMPICS, expected_olympics, "olympics has exact 14 populated tiles within 16x16");
	check_family(Family::GARIBALDI, expected_garibaldi, "garibaldi has exact 14 populated tiles within 16x16");

	bool gaps_ok = true;
	int gap_count = 0;
	for (int p = PLACE_FIRST; p <= PLACE_USED_MAX; p++) {
		bool const should_be_gap = expected_gaps.count(p) != 0;
		gaps_ok = gaps_ok && (Is_Sparse_Gap(p) == should_be_gap) && (Is_Populated_Place(p) == !should_be_gap);
		if (should_be_gap) gap_count++;
	}
	Check(gaps_ok && gap_count == 25, "all 25 sparse gaps inside 49..114 are identified as unpopulated");
	Check(Is_Sparse_Gap(115) && Is_Sparse_Gap(120) && !Is_Peak_Place(48) && !Is_Peak_Place(121),
		"places 115..120 stay free gaps; 48 and 121 are outside peak range");
}

void Check_No_Tree_Band_And_Height()
{
	Check(Is_No_Tree_Column(0, 0, 1) && Is_No_Tree_Column(-39, 0, 14) && Is_No_Tree_Column(39, 0, 25),
		"no-tree band covers columns -39..39 on rows beyond the upper edge");
	Check(!Is_No_Tree_Column(-40, 0, 14) && !Is_No_Tree_Column(40, 0, 14) && !Is_No_Tree_Column(0, 0, 0),
		"columns outside -39..39 and playable rows are not suppressed");
	Check(Is_No_Tree_Column(10 - 39, 10, 5) && Is_No_Tree_Column(10 + 39, 10, 5) && !Is_No_Tree_Column(10 + 40, 10, 5),
		"no-tree band shifts with the summit column");

	Check(Fits_Height(30, 4) && Fits_Height(30, 5) && !Fits_Height(30, 6),
		"cascades height 30 fits ground <= 5 and rejects >= 6");
	Check(Fits_Height(26, 9) && !Fits_Height(26, 10) && Fits_Height(27, 8) && !Fits_Height(27, 9),
		"olympics (26) and garibaldi (27) enforce summit + ground <= 35");

	MapBounds::CellArea const area = MapBounds::Play_Cells(118, 9, 25, 100, 100);
	int sx = 0, sy = 0;
	Summit_Cell(area, 4, 0, sx, sy);
	RMGEdge::Past const past = RMGEdge::Past_Of(area, sx, sy, 4);
	Check(past.Above == EDGE_ROW && past.Is_Outside(), "Summit_Cell sits exactly 14 rows beyond FirstRow");

	RMGEdge::Margins m;
	Check(Has_Peak_Margin(100, 100, 511, m) && m.Top == 25 && m.Side == 9 && m.Bottom == 12,
		"100x100 map fits 25-cell upper margin within 511 sum");
	Check(!Has_Peak_Margin(480, 480, 999, m), "480x480 map rejects 25-cell upper margin when sum exceeds limit");
}

void Check_Weight_Picker_And_Kind()
{
	int const weights[3] = { DEFAULT_CASCADES_WEIGHT, DEFAULT_OLYMPICS_WEIGHT, DEFAULT_GARIBALDI_WEIGHT };
	bool const all_on[3] = { true, true, true };
	int counts[3] = {};
	for (int r = 0; r < 100; r++) {
		Family const f = Pick_Family(weights, all_on, [r](int, int) { return r; });
		if ((int)f >= 0 && (int)f < 3) counts[(int)f]++;
	}
	Check(counts[0] == 40 && counts[1] == 35 && counts[2] == 25, "weight picker distributes 40 / 35 / 25 across 0..99");

	bool const only_pilot[3] = { true, false, false };
	Check(Pick_Family(weights, only_pilot, [](int, int hi) { return hi; }) == Family::CASCADES,
		"weight picker skips unavailable families and picks only loaded pilot");

	bool const no_cascades[3] = { false, true, true };
	int seen_hi = -1;
	Family const f2 = Pick_Family(weights, no_cascades, [&seen_hi](int, int hi) { seen_hi = hi; return hi; });
	Check(seen_hi == 59 && f2 == Family::GARIBALDI, "weight picker sums only available family weights (35 + 25 = 60)");

	bool const none[3] = { false, false, false };
	Check(Pick_Family(weights, none, [](int, int) { return 0; }) == Family::NONE,
		"weight picker returns NONE when no family is available");

	RMGMountain::Block blk;
	Check(RMGMountain::Read_Block(49, "peak,-,-,1", blk) && blk.What == RMGMountain::Kind::PEAK && blk.Joints == 0 && blk.Water == 0,
		"RMGMountain::Read_Block accepts Kind::PEAK entries");
	Check(!RMGMountain::Read_Block(49, "peak,W,-,1", blk), "Kind::PEAK rejects joints");
}

}

int main()
{
	Check_Upper_Reach_Clamp();
	Check_Populated_Tiles();
	Check_No_Tree_Band_And_Height();
	Check_Weight_Picker_And_Kind();
	std::printf("%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
