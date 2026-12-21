/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace BurstSound {

// Play Report= only on the first shot of a burst when SingleBurstReport= is enabled.
inline constexpr bool Should_Play_Report(
	bool single_burst_report,
	int weapon_burst,
	int pre_shot_burst_index,
	bool is_tertiary_slot = false) noexcept
{
	if (!single_burst_report || is_tertiary_slot || weapon_burst <= 1) {
		return true;
	}
	return pre_shot_burst_index <= 0 || (pre_shot_burst_index % weapon_burst) == 0;
}

}
