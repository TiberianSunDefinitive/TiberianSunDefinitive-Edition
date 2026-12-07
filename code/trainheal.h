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


/*
**	Pure self-healing predicate shared between TechnoClass::Should_Self_Heal_Now()
**	and standalone unit tests.
**
**	Standard self-healing (INI SelfHealing=yes or ABILITY_SELF_HEAL) stops once HealthRatio
**	climbs above ConditionYellow. Trains (IsTrain=yes) qualify automatically and slowly
**	auto-heal all the way up to 100% MaxStrength.
*/
namespace TechnoSelfHeal
{
	inline int Heal_Interval_Ticks(double repair_rate, int ticks_per_minute)
	{
		return(std::max(1, static_cast<int>(repair_rate * ticks_per_minute)));
	}


	inline bool Should_Heal_Now(
		bool is_train,
		bool is_self_healing,
		bool has_self_heal_ability,
		int strength,
		int max_strength,
		double health_ratio,
		double condition_yellow,
		long frame,
		double repair_rate,
		int ticks_per_minute)
	{
		if (strength <= 0 || strength >= max_strength) {
			return(false);
		}
		if (!is_train && !is_self_healing && !has_self_heal_ability) {
			return(false);
		}
		int const interval = Heal_Interval_Ticks(repair_rate, ticks_per_minute);
		if ((frame % interval) != 0) {
			return(false);
		}
		if (is_train) {
			return(true);
		}
		return(health_ratio <= condition_yellow);
	}
}
