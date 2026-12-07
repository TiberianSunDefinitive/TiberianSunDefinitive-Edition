/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The apparent shroud lookup may differ from the simulation's lookup only on the raised cells
// near the top of the map that the reveal code never maps.

#include "shroudproxy.h"

#include <cstdio>


namespace {

int Failures = 0;

constexpr int W = 64;
constexpr int H = 64;
constexpr int RAISED_CORNER = 10;		// Cells with x + y below this lie outside the height-aware rectangle.


void Check(bool condition, char const * what)
{
	std::printf("%-64s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool In_Local(int x, int y, bool height_aware)
{
	if (x < 0 || y < 0 || x >= W || y >= H) {
		return(false);
	}
	return(!height_aware || x + y >= RAISED_CORNER);
}


// Only cells the reveal code can reach are ever mapped, and only some of those.
bool Mapped(int x, int y)
{
	if (!In_Local(x, y, true)) {
		return(false);
	}
	return(((x * 7 + y * 13) % 5) != 0);
}


bool Own_Flag(int x, int y)
{
	return(Mapped(x, y));
}


bool Stand_In_Flag(int x, int y)
{
	ShroudProxy::Stand_In(x, y, In_Local);
	return(Mapped(x, y));
}


// The lookup as the original engine wrote it, the second cell taken with Adjacent_Cell(FACING_SE).
bool Original_Hidden(int cx, int cy, int level_height)
{
	if ((level_height & 1) != 0) {
		int offset = level_height / 2 + 1;
		if (Mapped(cx - offset, cy - offset)) {
			return(false);
		}
		if (!Mapped(cx - offset + 1, cy - offset + 1)) {
			return(true);
		}
	} else {
		int offset = level_height / 2;
		if (!Mapped(cx - offset, cy - offset)) {
			return(true);
		}
	}
	return(false);
}


bool Stands_For_Itself(int x, int y)
{
	int sx = x;
	int sy = y;
	ShroudProxy::Stand_In(sx, sy, In_Local);
	return(sx == x && sy == y);
}

}


int main()
{
	int x = 20;
	int y = 20;
	ShroudProxy::Stand_In(x, y, In_Local);
	Check(x == 20 && y == 20, "a cell the reveal code reaches stands for itself");

	x = -3;
	y = 5;
	ShroudProxy::Stand_In(x, y, In_Local);
	Check(x == -3 && y == 5, "a cell off the map stands for itself");

	x = 2;
	y = 3;
	ShroudProxy::Stand_In(x, y, In_Local);
	Check(x == 5 && y == 6, "a raised top cell takes the first reachable cell down the diagonal");

	x = 0;
	y = 0;
	ShroudProxy::Stand_In(x, y, In_Local);
	Check(x == 5 && y == 5, "the top corner cell walks five steps");

	bool original_matches = true;
	bool differs_only_on_raised = true;
	bool differs_somewhere = false;
	for (int level = 0; level <= 8; level++) {
		for (int cy = 0; cy < H; cy++) {
			for (int cx = 0; cx < W; cx++) {
				bool const classic = ShroudProxy::Is_Hidden(cx, cy, level, Own_Flag);
				bool const apparent = ShroudProxy::Is_Hidden(cx, cy, level, Stand_In_Flag);
				if (classic != Original_Hidden(cx, cy, level)) {
					original_matches = false;
				}
				if (classic != apparent) {
					differs_somewhere = true;
					int const offset = (level & 1) != 0 ? level / 2 + 1 : level / 2;
					int const ax = cx - offset;
					int const ay = cy - offset;
					bool const own = Stands_For_Itself(ax, ay) && ((level & 1) == 0 || Stands_For_Itself(ax + 1, ay + 1));
					if (own) {
						differs_only_on_raised = false;
					}
				}
			}
		}
	}
	Check(original_matches, "the shared lookup with own flags is the original lookup");
	Check(differs_only_on_raised, "apparent and simulation answers differ only on raised top cells");
	Check(differs_somewhere, "the apparent answer does differ near the top edge");

	bool inside_shown = true;
	bool outside_hidden = true;
	bool raised_top_shown = true;
	for (int level = 0; level <= 8; level++) {
		for (int cy = -4; cy < H + 4; cy++) {
			for (int cx = -4; cx < W + 4; cx++) {
				bool const off = ShroudProxy::Is_Off_Map(cx, cy, level, In_Local);
				bool const flat_inside = In_Local(cx, cy, false);
				if (level == 0 && flat_inside && off) {
					if (cx + cy >= RAISED_CORNER) {
						inside_shown = false;
					} else {
						raised_top_shown = false;
					}
				}
				if (level == 0 && !flat_inside && !off) {
					outside_hidden = false;
				}
			}
		}
	}
	Check(inside_shown, "an observer is shown every cell of the playable map");
	Check(raised_top_shown, "an observer is shown raised top cells through their stand-in");
	Check(outside_hidden, "an observer is shown nothing past the edge of the map");

	// ACCESS.MAP model: PlayWidth=100, LocalSize=(2,4,96,90), flat left half (Height=0) vs
	// elevated right plateau and bottom cliff (Height=4).
	{
		constexpr int PLAY_W = 100;
		constexpr int LOC_X = 2;
		constexpr int LOC_Y = 4;
		constexpr int LOC_W = 96;
		constexpr int LOC_H = 90;

		auto height_at = [](int cx, int cy) -> int {
			return((cx - cy >= 0) ? 4 : 0);
		};
		auto in_local_access = [&](int cx, int cy, bool height_aware) -> bool {
			int const h = height_aware ? height_at(cx, cy) : 0;
			return(cx + cy > PLAY_W + 2 * LOC_Y + h
				&& cx + cy <= PLAY_W + 2 * (LOC_Y + LOC_H + 1) + h
				&& cx - cy < 2 * (LOC_X + LOC_W) - PLAY_W
				&& cy - cx < PLAY_W - 2 * LOC_X);
		};

		// 1. Verify flat radar bounds: 182 rows (109..290), 0 bottom overhang, vs 186 height-aware rows.
		int flat_min_sum = 10000;
		int flat_max_sum = -1;
		int height_max_sum = -1;
		int flat_min_diff = 10000;
		int flat_max_diff = -10000;
		for (int cy = 0; cy < 200; cy++) {
			for (int cx = 0; cx < 200; cx++) {
				if (in_local_access(cx, cy, false)) {
					if (cx + cy < flat_min_sum) flat_min_sum = cx + cy;
					if (cx + cy > flat_max_sum) flat_max_sum = cx + cy;
					if (cx - cy < flat_min_diff) flat_min_diff = cx - cy;
					if (cx - cy > flat_max_diff) flat_max_diff = cx - cy;
				}
				if (in_local_access(cx, cy, true)) {
					if (cx + cy > height_max_sum) height_max_sum = cx + cy;
				}
			}
		}
		int const flat_rows = flat_max_sum - flat_min_sum + 1;
		int const flat_width = flat_max_diff - flat_min_diff + 2;
		Check(flat_min_sum == PLAY_W + 2 * LOC_Y + 1 && flat_rows == 2 * (LOC_H + 1) && flat_rows == 182,
			"ACCESS.MAP flat radar bounds have 182 rows and 0 bottom overhang");
		Check(flat_width == 2 * LOC_W && height_max_sum == flat_max_sum + 4,
			"ACCESS.MAP flat radar width is 2*LocalW while height-aware overhangs 4 rows");

		// 2. Verify ObiWan (reveal_all) sees the Height=4 top plateau (109 <= x+y <= 112),
		//    and stays Unexplored outside flat bounds (x+y <= 108 or bottom overhang x+y >= 291).
		bool obiwan_top_plateau_ok = true;
		for (int cy = 0; cy < 150; cy++) {
			for (int cx = 0; cx < 150; cx++) {
				if (cx - cy >= 0 && cx - cy < 96 && cx + cy >= 109 && cx + cy <= 112) {
					auto const vis = ShroudProxy::Radar_Cell_Visibility(
						cx, cy, true, true, in_local_access,
						[](int, int) { return(ShroudProxy::RadarCellFlags{}); });
					if (vis != ShroudProxy::RadarVisibility::Visible) {
						obiwan_top_plateau_ok = false;
					}
				}
			}
		}
		Check(obiwan_top_plateau_ok, "ObiWan sees every cell of Height=4 top plateau on minimap");

		auto const top_outside = ShroudProxy::Radar_Cell_Visibility(
			54, 54, true, true, in_local_access,
			[](int, int) { return(ShroudProxy::RadarCellFlags{}); });
		auto const bottom_overhang = ShroudProxy::Radar_Cell_Visibility(
			146, 145, true, true, in_local_access,
			[](int, int) { return(ShroudProxy::RadarCellFlags{true, true, true, true}); });
		Check(top_outside == ShroudProxy::RadarVisibility::Unexplored
			&& bottom_overhang == ShroudProxy::RadarVisibility::Unexplored,
			"ObiWan hides cells above top edge and bottom overhang outside flat LocalRect");

		// 3. Verify shroud/fog on Height=4 top plateau follows the stand-in cell x+y=113.
		int sx = 55;
		int sy = 54;	// x+y = 109 on Height=4 plateau
		bool const resolved_109 = ShroudProxy::Resolve_Radar_Cell(sx, sy, in_local_access);
		Check(resolved_109 && sx == 57 && sy == 56 && sx + sy == 113,
			"Height=4 top plateau cell x+y=109 resolves to stand-in x+y=113");

		int sx2 = 56;
		int sy2 = 55;	// x+y = 111 on Height=4 plateau
		bool const resolved_111 = ShroudProxy::Resolve_Radar_Cell(sx2, sy2, in_local_access);
		Check(resolved_111 && sx2 == 57 && sy2 == 56 && sx2 + sy2 == 113,
			"Height=4 top plateau cell x+y=111 resolves to stand-in x+y=113");

		int overhang_x = 146;
		int overhang_y = 145;	// x+y = 291 on Height=4 bottom cliff (in_local(true) but !in_local(false))
		Check(!ShroudProxy::Resolve_Radar_Cell(overhang_x, overhang_y, in_local_access),
			"Bottom cliff overhang cell x+y=291 is rejected by Resolve_Radar_Cell");

		ShroudProxy::RadarCellFlags cell_113_flags = {};
		auto read_access_flags = [&](int fx, int fy) -> ShroudProxy::RadarCellFlags {
			if (fx == 57 && fy == 56) {
				return(cell_113_flags);
			}
			return(ShroudProxy::RadarCellFlags{});
		};

		auto const vis_unmapped = ShroudProxy::Radar_Cell_Visibility(55, 54, false, true, in_local_access, read_access_flags);
		cell_113_flags = {true, false, false, false};
		auto const vis_explored = ShroudProxy::Radar_Cell_Visibility(55, 54, false, true, in_local_access, read_access_flags);
		auto const vis_explored_111 = ShroudProxy::Radar_Cell_Visibility(56, 55, false, true, in_local_access, read_access_flags);
		cell_113_flags = {true, false, true, false};
		auto const vis_visible = ShroudProxy::Radar_Cell_Visibility(55, 54, false, true, in_local_access, read_access_flags);
		Check(vis_unmapped == ShroudProxy::RadarVisibility::Unexplored
			&& vis_explored == ShroudProxy::RadarVisibility::Explored
			&& vis_explored_111 == ShroudProxy::RadarVisibility::Explored
			&& vis_visible == ShroudProxy::RadarVisibility::Visible,
			"Top plateau minimap visibility tracks stand-in cell x+y=113 (unexplored/fog/visible)");

		// 4. Verify Radar_Cell step-up refresh from (57,56) (x+y=113) visits (56,55) and (55,54) only.
		int visited_up = 0;
		for (int k = 1; k <= ShroudProxy::MAX_STEPS; k++) {
			int const ux = 57 - k;
			int const uy = 56 - k;
			if (!in_local_access(ux, uy, false) || in_local_access(ux, uy, true)) {
				break;
			}
			visited_up++;
		}
		Check(visited_up == 2, "Step-up refresh from x+y=113 visits both stood-in rows (111 and 109)");
	}

	std::printf("\n%s\n", Failures == 0 ? "All checks passed." : "Some checks FAILED.");
	return(Failures == 0 ? 0 : 1);
}
