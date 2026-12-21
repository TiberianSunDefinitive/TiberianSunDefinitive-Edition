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

namespace TiberiumHeal {

inline constexpr int USE_DEFAULT_STEP = -1;

constexpr int Sanitize_Heal_Amount(int value)
{
	return((value < 0) ? USE_DEFAULT_STEP : value);
}

constexpr int Effective_Heal_Step(bool tib_allows_heal, int tib_heal_amount, int unit_repair_step)
{
	if (!tib_allows_heal) {
		return(0);
	}
	if (tib_heal_amount >= 0) {
		return(tib_heal_amount);
	}
	return(std::max(unit_repair_step, 1));
}

constexpr bool Is_Heal_Tick(int frame, int interval_ticks)
{
	return(interval_ticks > 0 && (frame % interval_ticks) == 0);
}

constexpr int Apply_Heal_Step(int strength, int max_strength, int step)
{
	if (strength <= 0 || max_strength <= 0 || strength >= max_strength || step <= 0) {
		return(strength);
	}
	return(std::min(max_strength, strength + step));
}

}
