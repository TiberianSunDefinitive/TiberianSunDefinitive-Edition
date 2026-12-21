/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace CrateTally {

constexpr bool Should_Count_Pickup(bool is_non_campaign, bool has_tracker)
{
	return(is_non_campaign && has_tracker);
}

}
