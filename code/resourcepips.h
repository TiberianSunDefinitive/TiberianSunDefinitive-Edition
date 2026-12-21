/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "pip.hh"

#include <algorithm>
#include <array>

namespace ResourcePips {

inline constexpr int MAX_STORAGE_SLOTS = 32;
inline constexpr int DEFAULT_WEED_PIP_INDEX = PIP_GREEN;
inline constexpr int HD_MAX_PIP_INDEX = PIP_BLUE;

inline constexpr int Default_Pip_Index(int slot) noexcept
{
	return (slot == 0) ? static_cast<int>(PIP_GREEN) : static_cast<int>(PIP_BLUE);
}

inline constexpr int Default_Pip_Draw_Order(int slot) noexcept
{
	return (slot == 0) ? 1 : 0;
}

struct TypeSlot
{
	int Amount = 0;
	int PipIndex = PIP_GREEN;
	int DrawOrder = 0;
};

struct DrawPlan
{
	int SlotCount = 0;
	std::array<int, MAX_STORAGE_SLOTS> PipIndex{};
	std::array<int, MAX_STORAGE_SLOTS> PipCount{};
};

inline int Compute_Total_Pips(int total_amount, int capacity, int max_pips) noexcept
{
	if (total_amount <= 0 || capacity <= 0 || max_pips <= 0) {
		return 0;
	}
	return std::clamp(
		static_cast<int>(static_cast<double>(max_pips) * (static_cast<double>(total_amount) / static_cast<double>(capacity)) + 0.5),
		0,
		max_pips);
}

inline DrawPlan Allocate_Pips(TypeSlot const * slots, int slot_count, int total_pips) noexcept
{
	DrawPlan plan{};
	int const n = std::clamp(slot_count, 0, MAX_STORAGE_SLOTS);
	if (slots == nullptr || n <= 0 || total_pips <= 0) {
		return plan;
	}

	long long total_amount = 0;
	for (int i = 0; i < n; i++) {
		if (slots[i].Amount > 0) {
			total_amount += slots[i].Amount;
		}
	}
	if (total_amount <= 0) {
		return plan;
	}

	std::array<int, MAX_STORAGE_SLOTS> order{};
	for (int i = 0; i < n; i++) {
		order[i] = i;
	}
	std::stable_sort(order.begin(), order.begin() + n, [slots](int a, int b) {
		if (slots[a].DrawOrder != slots[b].DrawOrder) {
			return slots[a].DrawOrder < slots[b].DrawOrder;
		}
		return a < b;
	});

	std::array<int, MAX_STORAGE_SLOTS> counts{};
	std::array<long long, MAX_STORAGE_SLOTS> rems{};
	int assigned = 0;
	for (int k = 0; k < n; k++) {
		int const idx = order[k];
		long long const amt = (slots[idx].Amount > 0) ? slots[idx].Amount : 0;
		long long const num = static_cast<long long>(total_pips) * amt;
		counts[k] = static_cast<int>(num / total_amount);
		rems[k] = num % total_amount;
		assigned += counts[k];
	}

	// Largest-remainder tie-break follows sorted (DrawOrder, slot) order to match TibMix::Split_Pips.
	int remaining = total_pips - assigned;
	while (remaining > 0) {
		int best = -1;
		long long best_rem = -1;
		for (int k = 0; k < n; k++) {
			if (rems[k] > best_rem) {
				best_rem = rems[k];
				best = k;
			}
		}
		if (best < 0 || best_rem <= 0) {
			break;
		}
		counts[best]++;
		rems[best] = -1;
		remaining--;
	}

	plan.SlotCount = n;
	for (int k = 0; k < n; k++) {
		plan.PipIndex[k] = slots[order[k]].PipIndex;
		plan.PipCount[k] = counts[k];
	}
	return plan;
}

struct ResolvedPip
{
	bool UseHd = false;
	int Frame = PIP_EMPTY;
};

inline constexpr ResolvedPip Resolve_Pip_Frame(int raw_index, int shape_frame_count, bool hd_active) noexcept
{
	if (raw_index == PIP_EMPTY) {
		if (hd_active) {
			return {true, PIP_EMPTY};
		}
		if (shape_frame_count > 0) {
			return {false, PIP_EMPTY};
		}
		return {false, -1};
	}

	if (raw_index > PIP_EMPTY && raw_index <= HD_MAX_PIP_INDEX) {
		if (hd_active) {
			return {true, raw_index};
		}
		if (shape_frame_count > 0 && raw_index < shape_frame_count) {
			return {false, raw_index};
		}
		return (shape_frame_count > 0) ? ResolvedPip{false, std::min(static_cast<int>(PIP_GREEN), shape_frame_count - 1)} : ResolvedPip{false, -1};
	}

	if (raw_index > HD_MAX_PIP_INDEX && shape_frame_count > 0 && raw_index < shape_frame_count) {
		return {false, raw_index};
	}

	if (hd_active) {
		return {true, PIP_GREEN};
	}
	return (shape_frame_count > 0) ? ResolvedPip{false, std::min(static_cast<int>(PIP_GREEN), shape_frame_count - 1)} : ResolvedPip{false, -1};
}

}
