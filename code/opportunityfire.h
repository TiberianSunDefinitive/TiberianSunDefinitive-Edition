/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace OpportunityFire {

constexpr bool Allows_Scan(bool has_opportunity_fire, bool has_existing_target, bool can_passive_acquire, bool is_suicide_team)
{
	return(has_opportunity_fire && !has_existing_target && can_passive_acquire && !is_suicide_team);
}

}
