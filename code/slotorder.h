/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <cstddef>
#include <vector>

// Colour table slots of the GPU sprite pass (gpusprite.cpp). When a frame needs more
// (drawer, remap) pairs than there are slots, the order the pairs ask for slots decides who
// is left without. Pairs in one group can stand in for each other at a slightly different
// tint, so every group must hold a slot before any group holds a second.

struct SlotDemand
{
	int Group;		// Pairs of one group can borrow each other's slot.
	int Count;		// Sprites that draw with the pair this frame.
};

// The demands' indices in the order they should ask for a slot: the busiest pair of each group
// first (groups in order of first appearance), then the others by descending count, ties in
// their original order. Each index appears once.
inline std::vector<size_t> Slot_Request_Order(std::vector<SlotDemand> const & demands)
{
	std::vector<size_t> order;
	std::vector<int> groups;
	std::vector<size_t> best;
	for (size_t i = 0; i < demands.size(); ++i) {
		size_t g = 0;
		while (g < groups.size() && groups[g] != demands[i].Group) {
			++g;
		}
		if (g == groups.size()) {
			groups.push_back(demands[i].Group);
			best.push_back(i);
		} else if (demands[i].Count > demands[best[g]].Count) {
			best[g] = i;
		}
	}
	order = best;
	std::vector<size_t> rest;
	for (size_t i = 0; i < demands.size(); ++i) {
		if (std::find(best.begin(), best.end(), i) == best.end()) {
			rest.push_back(i);
		}
	}
	std::stable_sort(rest.begin(), rest.end(), [&](size_t a, size_t b) { return demands[a].Count > demands[b].Count; });
	order.insert(order.end(), rest.begin(), rest.end());
	return order;
}
