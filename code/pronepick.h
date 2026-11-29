/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The decisions of the Prone order (proneorder.h), kept free of game state so they can be tested.
namespace PronePick
{
	enum ToggleType {
		TOGGLE_NONE,		// Nothing selected can hold prone.
		TOGGLE_HOLD,
		TOGGLE_RELEASE,
	};

	enum LampType {
		LAMP_OFF,
		LAMP_HALF,			// Some of the soldiers that can hold do.
		LAMP_ON,
	};

	// What pressing the order does: if any selected soldier that can hold is not holding, all hold; otherwise all release.
	constexpr ToggleType Toggle(int eligible, int holding)
	{
		if (eligible <= 0) {
			return(TOGGLE_NONE);
		}
		return((holding < eligible) ? TOGGLE_HOLD : TOGGLE_RELEASE);
	}

	constexpr LampType Lamp(int eligible, int holding)
	{
		if (eligible <= 0 || holding <= 0) {
			return(LAMP_OFF);
		}
		return((holding >= eligible) ? LAMP_ON : LAMP_HALF);
	}

	// The distance inside which an automatic scan with acquisition range `range` notices a held soldier: `percent` of
	// it, never less than `floor` (point-blank) and never more than `range`.
	constexpr int Detection_Range(int range, int percent, int floor)
	{
		if (percent >= 100 || range <= floor) {
			return(range);
		}
		int const reduced = (percent <= 0) ? 0 : (int)((long long)range * percent / 100);
		return((reduced < floor) ? floor : reduced);
	}
}
