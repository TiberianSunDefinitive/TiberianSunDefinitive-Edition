/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// What a super weapon or support power button shows when its owner cannot pay the cost. Interface
// logic only: the simulation's own refusal is in SuperClass::Discharged. A test links it alone.

#pragma once

enum SuperMoodType {
	SUPER_MOOD_CHARGING,
	SUPER_MOOD_READY,
	SUPER_MOOD_STORM,		// Held by an ion storm.
	SUPER_MOOD_HOLD,		// Suspended: on hold or without power.
	SUPER_MOOD_FUNDS		// Charged, but the owner has fewer credits than the cost.
};

struct SuperMoodInput
{
	bool Suspended;
	bool Can_Place;			// Charged and free to fire, whatever it costs.
	bool Storm_Bound;
	bool Ready;				// Charged; a storm hold or a lack of credits can still apply.
	int Cost;
	int Money;
};

inline bool Super_Unaffordable(int cost, int money)
{
	return(cost > 0 && money < cost);
}

SuperMoodType Super_Mood(SuperMoodInput const & input);

// A button waiting on credits is still charged; it is not charging again.
bool Super_Mood_Is_Charged(SuperMoodType mood);

// The ready flash starts once per charge, the first time the button is ready and payable.
// The caller stores the flag per weapon.
bool Super_Flash_Starts(bool & flashed_this_charge, SuperMoodType mood);
