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
#include <climits>
#include <cstdint>

namespace TiberiumStorage {

constexpr bool Pays_Directly(bool tiberium_storage_enabled, bool is_campaign, bool is_human, bool ai_bound_by_storage)
{
	return(!tiberium_storage_enabled || (!is_campaign && !is_human && !ai_bound_by_storage));
}

constexpr bool Should_Warn_Silos_Needed(bool tiberium_storage_enabled, int capacity, int stored_tiberium)
{
	return(tiberium_storage_enabled && (capacity - stored_tiberium) < 30 && capacity > 50);
}

constexpr bool Harvester_Waits_For_Storage(bool tiberium_storage_enabled, bool is_human, bool ai_bound_by_storage)
{
	return(tiberium_storage_enabled && (is_human || ai_bound_by_storage));
}

constexpr int Add_Credits(int current_credits, int bails, int credit_value)
{
	if (bails <= 0 || credit_value <= 0) {
		return(current_credits);
	}
	int64_t const total = int64_t(current_credits) + int64_t(bails) * int64_t(credit_value);
	return(int(std::clamp<int64_t>(total, 0, INT_MAX)));
}

}
