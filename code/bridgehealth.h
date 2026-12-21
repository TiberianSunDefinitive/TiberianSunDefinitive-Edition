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
#include <cmath>

namespace BridgeHealth {

struct HitOutcome
{
	int RemainingHealth;
	bool TriggerDamageStep;
};

// Accumulates bridge damage against max_health scaled by armor_modifier.
// Returning TriggerDamageStep resets RemainingHealth to max_health for the next state.
inline HitOutcome Apply_Hit(int current_health, int max_health, int raw_damage, double armor_modifier, bool is_ion_cannon)
{
	int const safe_max = std::max(1, max_health);
	int const start_hp = (current_health > 0) ? current_health : safe_max;
	if (is_ion_cannon) {
		return(HitOutcome{safe_max, true});
	}
	if (raw_damage <= 0) {
		return(HitOutcome{start_hp, false});
	}
	double const mod = std::isfinite(armor_modifier) ? armor_modifier : 1.0;
	if (mod <= 0.0) {
		return(HitOutcome{start_hp, false});
	}
	double const scaled = double(raw_damage) * mod;
	int const dmg = (scaled < 1.0) ? 1 : (scaled >= double(INT_MAX) ? INT_MAX : static_cast<int>(scaled));
	if (dmg >= start_hp) {
		return(HitOutcome{safe_max, true});
	}
	return(HitOutcome{start_hp - dmg, false});
}

}
