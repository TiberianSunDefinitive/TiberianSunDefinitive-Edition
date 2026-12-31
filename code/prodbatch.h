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

namespace ProdBatch {

inline constexpr int BATCH_SIZE = 5;
inline constexpr int MAX_OUTLIST_BATCH = 128;

inline constexpr int Produce_Count(bool is_building_type, bool shift_down) noexcept
{
	return (shift_down && !is_building_type) ? BATCH_SIZE : 1;
}

inline constexpr int Clamp_Batch_Count(int count, int cap = MAX_OUTLIST_BATCH) noexcept
{
	if (count <= 0 || cap <= 0) {
		return 0;
	}
	return std::min(count, cap);
}

enum class RightClickAction
{
	NONE,
	SUSPEND,
	ABANDON_ONE,
	ABANDON_BATCH,
	ABANDON_ALL
};

struct RightClickDecision
{
	RightClickAction Action = RightClickAction::NONE;
	int Count = 0;
	bool All = false;
};

inline constexpr RightClickDecision Resolve_Right_Click(
	bool is_building_type,
	bool has_factory,
	bool is_building_now,
	int queued_copies,
	int total_copies,
	bool shift_down,
	bool ctrl_down) noexcept
{
	int const queued = (queued_copies > 0) ? queued_copies : 0;
	int const total = (total_copies > 0) ? total_copies : 0;

	if (has_factory) {
		if (shift_down) {
			return {RightClickAction::ABANDON_ALL, Clamp_Batch_Count(total > 0 ? total : 1), true};
		}
		if (is_building_type && queued > 0) {
			if (ctrl_down) {
				return {RightClickAction::ABANDON_BATCH, Clamp_Batch_Count(std::min(BATCH_SIZE, queued)), false};
			}
			return {RightClickAction::ABANDON_ONE, 1, false};
		}
		if (is_building_now) {
			if (ctrl_down && queued > 0) {
				return {RightClickAction::ABANDON_BATCH, Clamp_Batch_Count(std::min(BATCH_SIZE, queued)), false};
			}
			return {RightClickAction::SUSPEND, 1, false};
		}
		if (ctrl_down) {
			return {RightClickAction::ABANDON_BATCH, Clamp_Batch_Count(std::min(BATCH_SIZE, total > 0 ? total : 1)), false};
		}
		return {RightClickAction::ABANDON_ONE, 1, false};
	}

	if (total <= 0) {
		return {RightClickAction::NONE, 0, false};
	}
	if (shift_down) {
		return {RightClickAction::ABANDON_ALL, Clamp_Batch_Count(total), true};
	}
	if (ctrl_down) {
		return {RightClickAction::ABANDON_BATCH, Clamp_Batch_Count(std::min(BATCH_SIZE, total)), false};
	}
	if (queued > 0) {
		return {RightClickAction::ABANDON_ONE, 1, false};
	}
	return {RightClickAction::NONE, 0, false};
}

}
