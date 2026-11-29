/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "supercost.h"

SuperMoodType Super_Mood(SuperMoodInput const & input)
{
	if (input.Suspended) {
		return(SUPER_MOOD_HOLD);
	}
	if (input.Ready && input.Storm_Bound) {
		return(SUPER_MOOD_STORM);
	}
	if (input.Can_Place) {
		return(Super_Unaffordable(input.Cost, input.Money) ? SUPER_MOOD_FUNDS : SUPER_MOOD_READY);
	}
	return(SUPER_MOOD_CHARGING);
}


bool Super_Mood_Is_Charged(SuperMoodType mood)
{
	return(mood == SUPER_MOOD_READY || mood == SUPER_MOOD_FUNDS);
}


bool Super_Flash_Starts(bool & flashed_this_charge, SuperMoodType mood)
{
	if (!Super_Mood_Is_Charged(mood)) {
		flashed_this_charge = false;
		return(false);
	}
	if (mood == SUPER_MOOD_READY && !flashed_this_charge) {
		flashed_this_charge = true;
		return(true);
	}
	return(false);
}
