/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace HouseFilter {

constexpr bool Contains(int value, int const * list, int count)
{
	if (list == nullptr || count <= 0) {
		return(false);
	}
	for (int i = 0; i < count; i++) {
		if (list[i] == value) {
			return(true);
		}
	}
	return(false);
}

// Evaluates ForbiddenHouses= (takes precedence) and RequiredHouses= against a house's acting country.
constexpr bool Is_House_Allowed(int acting_house_id, int const * required, int required_count, int const * forbidden, int forbidden_count)
{
	if (forbidden_count > 0 && Contains(acting_house_id, forbidden, forbidden_count)) {
		return(false);
	}
	if (required_count > 0) {
		return(Contains(acting_house_id, required, required_count));
	}
	return(true);
}

}
