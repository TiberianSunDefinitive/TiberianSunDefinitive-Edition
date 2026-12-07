/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Regression coverage for #267 (harvester multi-type Tiberium scatter proportions and capacity guard).

#include "harvscatter.h"

#include <array>
#include <cstdio>

namespace {

int Failures = 0;

void Check(bool condition, char const * what)
{
	std::printf("%-76s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

std::array<int, 4> Count_Slots(HarvScatter::Plan const & plan)
{
	std::array<int, 4> counts {};
	for (int i = 0; i < plan.Count; ++i) {
		if (plan.Cells[i] >= 0 && plan.Cells[i] < 4) {
			counts[plan.Cells[i]]++;
		}
	}
	return counts;
}

}

int main(void)
{
	using namespace HarvScatter;

	// Capacity <= 0 or total <= 0 never divides by zero.
	{
		std::array<int, 4> const load = { 10, 5, 0, 0 };
		Check(Build_Plan(load, 0).Count == 0, "zero capacity produces empty scatter plan safely");
		Check(Build_Plan(load, -20).Count == 0, "negative capacity produces empty scatter plan safely");

		std::array<int, 4> const empty = { 0, 0, 0, 0 };
		Check(Build_Plan(empty, 20).Count == 0, "zero total load scatters nothing");
	}

	// Single non-zero type on a higher slot does not bias toward slot 0.
	{
		std::array<int, 4> const load = { 0, 0, 20, 0 };
		Plan const plan = Build_Plan(load, 20);
		auto const counts = Count_Slots(plan);
		Check(plan.Count == 9 && counts[0] == 0 && counts[2] == 9, "full single-type slot-2 load fills all 9 cells with slot 2");
	}

	// Partial load scales linearly down to int(total * 9 / capacity).
	{
		std::array<int, 4> const load = { 0, 10, 0, 0 };
		Plan const plan = Build_Plan(load, 20);
		auto const counts = Count_Slots(plan);
		Check(plan.Count == 4 && counts[1] == 4, "half capacity load scatters 4 cells of slot 1");
	}

	// 50/50 split of 9 cells uses deterministic largest-remainder tie-break (lower slot first).
	{
		std::array<int, 4> const load = { 10, 10, 0, 0 };
		Plan const plan = Build_Plan(load, 20);
		auto const counts = Count_Slots(plan);
		Check(plan.Count == 9 && counts[0] == 5 && counts[1] == 4 && counts[2] == 0 && counts[3] == 0,
			"equal two-slot load splits 9 cells as 5 and 4 deterministically");
	}

	// Exact integer ratio 1:2 across 9 cells yields 3 and 6.
	{
		std::array<int, 4> const load = { 1, 2, 0, 0 };
		Plan const plan = Build_Plan(load, 3);
		auto const counts = Count_Slots(plan);
		Check(plan.Count == 9 && counts[0] == 3 && counts[1] == 6, "1:2 load ratio splits 9 cells as 3 and 6");
	}

	// Equal 4-way split distributes 9 cells as 3,2,2,2.
	{
		std::array<int, 4> const load = { 1, 1, 1, 1 };
		Plan const plan = Build_Plan(load, 4);
		auto const counts = Count_Slots(plan);
		Check(plan.Count == 9 && counts[0] == 3 && counts[1] == 2 && counts[2] == 2 && counts[3] == 2,
			"four-way equal load splits 9 cells as 3, 2, 2, 2");
	}

	// Hamilton largest remainder awards minority slot its share without exceeding total count.
	{
		std::array<int, 4> const load = { 10, 100, 0, 0 };
		Plan const plan = Build_Plan(load, 110);
		auto const counts = Count_Slots(plan);
		Check(plan.Count == 9 && counts[0] == 1 && counts[1] == 8, "10:100 load awards minority slot 1 cell by largest remainder");
	}

	// Zero-amount slot stays excluded even when total cells are rounded.
	{
		std::array<int, 4> const load = { 0, 1, 1, 0 };
		Plan const plan = Build_Plan(load, 2);
		auto const counts = Count_Slots(plan);
		Check(plan.Count == 9 && counts[0] == 0 && counts[1] == 5 && counts[2] == 4 && counts[3] == 0,
			"zero-amount slot never receives remainder cells");
	}

	// Over-capacity input is capped at MAX_CELLS (9) and stays deterministic.
	{
		int const load[4] = { 5, 15, 0, 0 };
		Plan const a = Build_Plan(load, 10);
		Plan const b = Build_Plan(load, 10);
		Check(a.Count == 9 && a.Cells == b.Cells, "over-capacity load caps at 9 cells deterministically");
	}

	std::printf("%d failure(s)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
