/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Proportional Tiberium scatter plan for destroyed harvesters.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

namespace HarvScatter {

inline constexpr int MAX_CELLS = 9;
inline constexpr int MAX_SLOTS = 16;

struct Plan {
	std::array<int, MAX_CELLS> Cells {};
	int Count = 0;
};


/// <summary>
/// Builds a deterministic cell-assignment plan using Hamilton's largest-remainder method so each
/// carried Tiberium type scatters in proportion to its load share without favoring slot zero.
/// </summary>
inline Plan Build_Plan(int const * amounts, int slot_count, int capacity)
{
	Plan plan;
	if (amounts == nullptr || slot_count <= 0 || capacity <= 0) {
		return plan;
	}

	int const count = std::min(slot_count, MAX_SLOTS);
	long long total = 0;
	for (int i = 0; i < count; ++i) {
		if (amounts[i] > 0) {
			total += amounts[i];
		}
	}
	if (total <= 0) {
		return plan;
	}

	int const cell_count = std::min(MAX_CELLS, static_cast<int>((total * MAX_CELLS) / capacity));
	if (cell_count <= 0) {
		return plan;
	}

	std::array<int, MAX_SLOTS> base {};
	std::array<long long, MAX_SLOTS> rem {};
	int assigned = 0;
	for (int i = 0; i < count; ++i) {
		if (amounts[i] <= 0) {
			continue;
		}
		long long const scaled = static_cast<long long>(amounts[i]) * cell_count;
		base[i] = static_cast<int>(scaled / total);
		rem[i] = scaled % total;
		assigned += base[i];
	}

	while (assigned < cell_count) {
		int best = -1;
		for (int i = 0; i < count; ++i) {
			if (amounts[i] <= 0) {
				continue;
			}
			if (best < 0 || rem[i] > rem[best]) {
				best = i;
			}
		}
		if (best < 0) {
			break;
		}
		base[best]++;
		rem[best] = -1;
		assigned++;
	}

	for (int i = 0; i < count; ++i) {
		for (int n = 0; n < base[i] && plan.Count < MAX_CELLS; ++n) {
			plan.Cells[plan.Count++] = i;
		}
	}
	return plan;
}


template <std::size_t SlotCount>
inline Plan Build_Plan(std::array<int, SlotCount> const & amounts, int capacity)
{
	return Build_Plan(amounts.data(), static_cast<int>(SlotCount), capacity);
}


template <std::size_t SlotCount>
inline Plan Build_Plan(int const (&amounts)[SlotCount], int capacity)
{
	return Build_Plan(amounts, static_cast<int>(SlotCount), capacity);
}

}
