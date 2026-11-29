/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The order pairs ask for colour table slots in, so a full frame leaves no group without one.

#include "slotorder.h"

#include <cstdio>


namespace {

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

}


int main()
{
	{
		std::vector<size_t> const order = Slot_Request_Order({});
		Check(order.empty(), "no demands, no requests");
	}
	{
		// Tile tints of group 0 are busy; the infantry remap (group 1) and the flag drawer (group 2) are rare and come last.
		std::vector<SlotDemand> const demands = { {0, 50}, {0, 40}, {0, 30}, {1, 2}, {0, 20}, {2, 1} };
		std::vector<size_t> const order = Slot_Request_Order(demands);
		Check(order.size() == demands.size(), "every pair is requested once");
		Check(order[0] == 0 && order[1] == 3 && order[2] == 5, "the busiest pair of each group comes first, groups in order of appearance");
		bool seen[6] = {};
		bool once = true;
		for (size_t index : order) {
			once = once && index < 6 && !seen[index];
			seen[index] = true;
		}
		Check(once, "no pair is requested twice");
		Check(order[3] == 1 && order[4] == 2 && order[5] == 4, "the rest follow by descending count");
	}
	{
		// With room for as many slots as groups, none is left without, however many pairs crowd in front.
		std::vector<SlotDemand> demands;
		for (int i = 0; i < 400; ++i) {
			demands.push_back({0, 400 - i});
		}
		demands.push_back({1, 1});
		demands.push_back({2, 1});
		std::vector<size_t> const order = Slot_Request_Order(demands);
		bool group1 = false;
		bool group2 = false;
		for (size_t i = 0; i < 3; ++i) {
			group1 = group1 || demands[order[i]].Group == 1;
			group2 = group2 || demands[order[i]].Group == 2;
		}
		Check(group1 && group2, "a rare group is within the first requests, not behind 400 busy pairs");
	}
	{
		std::vector<SlotDemand> const demands = { {0, 5}, {0, 5}, {0, 5} };
		std::vector<size_t> const order = Slot_Request_Order(demands);
		Check(order.size() == 3 && order[0] == 0 && order[1] == 1 && order[2] == 2, "ties keep their original order");
	}
	std::printf(Failures == 0 ? "all ok\n" : "%d failed\n", Failures);
	return Failures == 0 ? 0 : 1;
}
