/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Unit tests for deterministic dropship LZ selection, sibling-ship spacing,
// exit-cell preference, and anti-bobbing slide/scatter rules (code/droplz.h).

#include "droplz.h"

#include <cstdio>
#include <vector>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

} // namespace

int main()
{
	using namespace DropLZ;

	// 1. Open apron: two sibling ships land at least PREFERRED_SHIP_SPACING cells apart.
	{
		std::vector<CellCoord> reserved;
		CellCoord first{}, second{};
		auto open_probe = [](int x, int y) {
			return (x >= 0 && x < 40 && y >= 0 && y < 40) ? CELL_OPEN_WITH_EXIT : CELL_IMPASSABLE;
		};
		Check(Find_Best_LZ(CellCoord{20, 20}, reserved, MAX_SEARCH_RADIUS, true, open_probe, first), "first ship finds open anchor");
		Check(first == CellCoord{20, 20}, "first ship picks exact clear anchor");
		reserved.push_back(first);
		Check(Find_Best_LZ(CellCoord{20, 20}, reserved, MAX_SEARCH_RADIUS, true, open_probe, second), "second ship finds clear spot");
		Check(Chebyshev_Distance(first, second) >= PREFERRED_SHIP_SPACING, "second ship keeps >= 3 cells away from first ship");
	}

	// 2. Exit-cell preference: skips a 1-cell walled pocket in favour of an open cell with exit.
	{
		std::vector<CellCoord> reserved;
		CellCoord picked{};
		auto pocket_probe = [](int x, int y) {
			if (x == 10 && y == 10) return CELL_OPEN_NO_EXIT;
			if (x == 12 && y == 10) return CELL_OPEN_WITH_EXIT;
			return CELL_IMPASSABLE;
		};
		Check(Find_Best_LZ(CellCoord{10, 10}, reserved, MAX_SEARCH_RADIUS, true, pocket_probe, picked), "finds open cell with exit");
		Check(picked == CellCoord{12, 10}, "prefers cell with an open passenger exit over trapped pocket");
	}

	// 3. Crowded friendly apron: falls back to friendly-foot-only cell rather than impassable rock.
	{
		std::vector<CellCoord> reserved;
		CellCoord picked{};
		auto crowded_probe = [](int x, int y) {
			if (x == 10 && y == 10) return CELL_IMPASSABLE; // Cliff/building at exact anchor.
			if (x == 11 && y == 10) return CELL_FRIENDLY_FOOT_ONLY;
			return CELL_IMPASSABLE;
		};
		Check(Find_Best_LZ(CellCoord{10, 10}, reserved, MAX_SEARCH_RADIUS, true, crowded_probe, picked), "falls back to scatterable friendly cell");
		Check(picked == CellCoord{11, 10}, "picks friendly-occupied passable cell instead of impassable anchor");
		Check(!Find_Best_LZ(CellCoord{10, 10}, reserved, MAX_SEARCH_RADIUS, false, crowded_probe, picked), "strict airborne search refuses occupied cell");
	}

	// 4. Out-of-bounds / unplayable edge rejection: finds nearest in-bounds playable cell.
	{
		std::vector<CellCoord> reserved;
		CellCoord picked{};
		auto edge_probe = [](int x, int y) {
			return (x >= 2 && y >= 2) ? CELL_OPEN_WITH_EXIT : CELL_IMPASSABLE;
		};
		Check(Find_Best_LZ(CellCoord{0, 0}, reserved, MAX_SEARCH_RADIUS, true, edge_probe, picked), "moves off unplayable map border");
		Check(picked == CellCoord{2, 2}, "selects closest playable cell inside border");
	}

	// 5. Tight choke: relaxes spacing from 3 to 2 to 1 when only nearby cells exist.
	{
		std::vector<CellCoord> reserved = { CellCoord{10, 10} };
		CellCoord picked{};
		auto tight_probe = [](int x, int y) {
			return (x >= 9 && x <= 11 && y == 10) ? CELL_OPEN_WITH_EXIT : CELL_IMPASSABLE;
		};
		Check(Find_Best_LZ(CellCoord{10, 10}, reserved, MAX_SEARCH_RADIUS, false, tight_probe, picked), "relaxes spacing in tight choke");
		Check(picked != CellCoord{10, 10} && Chebyshev_Distance(picked, CellCoord{10, 10}) == 1, "still avoids colliding on exact same cell");
	}

	// 6. Anti-bobbing slide rule: airborne dropship slides instead of taking off to cruise height.
	{
		Check(Should_Slide_Instead_Of_Takeoff(true, true, AIRBORNE_SLIDE_HEIGHT + 1, 0), "airborne descending dropship slides laterally");
		Check(!Should_Slide_Instead_Of_Takeoff(true, true, AIRBORNE_SLIDE_HEIGHT, 0), "low dropship uses full takeoff to clear ground");
		Check(!Should_Slide_Instead_Of_Takeoff(true, false, 300, 0), "non-landing dropship does not trigger slide path");
		Check(!Should_Slide_Instead_Of_Takeoff(false, true, 300, 0), "regular helicopters keep classic takeoff behaviour");
	}

	// 7. Friendly-scatter grace rule: waits while approaching or above commit altitude, relocates below.
	{
		Check(Should_Wait_For_Friendly_Scatter(true, true, true, 200, false), "approaching dropship gives scattered allies time to clear");
		Check(Should_Wait_For_Friendly_Scatter(true, true, true, LANDING_COMMIT_HEIGHT + 1, true), "high descending dropship keeps descending while allies scatter");
		Check(!Should_Wait_For_Friendly_Scatter(true, true, true, LANDING_COMMIT_HEIGHT, true), "low descending dropship relocates if allies still block at commit height");
		Check(!Should_Wait_For_Friendly_Scatter(true, false, true, 200, false), "hard obstacles immediately trigger relocation");
		Check(!Should_Wait_For_Friendly_Scatter(false, true, true, 200, false), "non-dropship aircraft do not wait");
	}

	if (Failures != 0) {
		std::printf("%d check(s) failed\n", Failures);
		return(1);
	}
	std::printf("all checks passed\n");
	return(0);
}
