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
#include <cstdint>

/*
 * Pure slot-management rules for multi-pad aircraft structures (e.g., 4-pad GDI/Nod Heliport).
 * Keeps slot assignment, capacity counting, and post-load slot matching free of engine headers
 * so unit tests compile standalone.
 */
namespace MultiDock
{
	constexpr int MAX_SLOTS = 8;

	struct Offset
	{
		int X = 0;
		int Y = 0;
	};

	inline int Clamp_Capacity(int docks)
	{
		return std::clamp(docks, 1, MAX_SLOTS);
	}

	inline bool Is_Multi_Dock(int docks)
	{
		return docks > 1;
	}

	inline int Slot_Capacity_Contribution(int building_quantity, int number_of_docks)
	{
		if (building_quantity <= 0) {
			return 0;
		}
		return building_quantity * Clamp_Capacity(number_of_docks);
	}

	template<typename T>
	inline int Find_Slot(T * const * slots, int cap, void const * obj)
	{
		if (slots == nullptr || obj == nullptr) {
			return -1;
		}
		int const limit = Clamp_Capacity(cap);
		for (int i = 0; i < limit; i++) {
			if (slots[i] == obj) {
				return i;
			}
		}
		return -1;
	}

	template<typename T>
	inline int Find_Free_Slot(T * const * slots, int cap)
	{
		if (slots == nullptr) {
			return -1;
		}
		int const limit = Clamp_Capacity(cap);
		for (int i = 0; i < limit; i++) {
			if (slots[i] == nullptr) {
				return i;
			}
		}
		return -1;
	}

	template<typename T>
	inline int Count_Occupied(T * const * slots, int cap)
	{
		if (slots == nullptr) {
			return 0;
		}
		int const limit = Clamp_Capacity(cap);
		int count = 0;
		for (int i = 0; i < limit; i++) {
			if (slots[i] != nullptr) {
				count++;
			}
		}
		return count;
	}

	template<typename T>
	inline bool Has_Free_Slot(T * const * slots, int cap, void const * requester = nullptr)
	{
		if (requester != nullptr && Find_Slot(slots, cap, requester) >= 0) {
			return true;
		}
		return Find_Free_Slot(slots, cap) >= 0;
	}

	template<typename T>
	inline int Assign_Slot(T ** slots, int cap, T * obj, int preferred_slot = -1)
	{
		if (slots == nullptr || obj == nullptr) {
			return -1;
		}
		int const existing = Find_Slot(slots, cap, obj);
		if (existing >= 0) {
			return existing;
		}
		int const limit = Clamp_Capacity(cap);
		if (preferred_slot >= 0 && preferred_slot < limit && slots[preferred_slot] == nullptr) {
			slots[preferred_slot] = obj;
			return preferred_slot;
		}
		int const free_slot = Find_Free_Slot(slots, limit);
		if (free_slot >= 0) {
			slots[free_slot] = obj;
		}
		return free_slot;
	}

	template<typename T>
	inline int Assign_Closest_Free_Slot(
		T ** slots,
		int cap,
		T * obj,
		int obj_x,
		int obj_y,
		int center_x,
		int center_y,
		Offset const * offsets)
	{
		if (slots == nullptr || obj == nullptr) {
			return -1;
		}
		int const existing = Find_Slot(slots, cap, obj);
		if (existing >= 0) {
			return existing;
		}
		int const limit = Clamp_Capacity(cap);
		int best = -1;
		std::int64_t best_dist = -1;
		for (int i = 0; i < limit; i++) {
			if (slots[i] != nullptr) {
				continue;
			}
			int const sx = center_x + (offsets != nullptr ? offsets[i].X : 0);
			int const sy = center_y + (offsets != nullptr ? offsets[i].Y : 0);
			std::int64_t const dx = static_cast<std::int64_t>(obj_x) - static_cast<std::int64_t>(sx);
			std::int64_t const dy = static_cast<std::int64_t>(obj_y) - static_cast<std::int64_t>(sy);
			std::int64_t const d2 = dx * dx + dy * dy;
			if (best < 0 || d2 < best_dist) {
				best = i;
				best_dist = d2;
			}
		}
		if (best >= 0) {
			slots[best] = obj;
		}
		return best;
	}

	template<typename T>
	inline int Release_Slot(T ** slots, int cap, void const * obj)
	{
		int const idx = Find_Slot(slots, cap, obj);
		if (idx >= 0) {
			slots[idx] = nullptr;
		}
		return idx;
	}

	template<typename T>
	inline T * Primary_Occupant(T * const * slots, int cap)
	{
		if (slots == nullptr) {
			return nullptr;
		}
		int const limit = Clamp_Capacity(cap);
		for (int i = 0; i < limit; i++) {
			if (slots[i] != nullptr) {
				return slots[i];
			}
		}
		return nullptr;
	}
}
