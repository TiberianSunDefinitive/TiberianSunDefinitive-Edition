/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "blight.hh"

/*
 * The modes a player can set on their own Light Tower (blight.cpp, EventClass::LIGHT_MODE): circle (the default:
 * the beam turns round the tower and hunts the nearest enemy), sweep (it swings across the arc in front of the
 * tower) and hold (it stays where it points). Clicking the selected tower or pressing Deploy steps to the next one.
 * The mode is the light's idle behaviour, which the light already saves and checks.
 */
namespace Spotlight {

	// True for a behaviour a player may set: circle, sweep or hold.
	inline bool Is_Player_Mode(int behavior)
	{
		return behavior == LIGHT_BEHAVIOR_CIRCLE || behavior == LIGHT_BEHAVIOR_SWEEP || behavior == LIGHT_BEHAVIOR_HOLD;
	}

	// The mode after idle behaviour `idle`: circle, sweep, hold, circle again. -1 for a light a player may not
	// change (switched off by its scenario, or none at all).
	inline int Next_Mode(int idle)
	{
		switch (idle) {
			case LIGHT_BEHAVIOR_CIRCLE: return LIGHT_BEHAVIOR_SWEEP;
			case LIGHT_BEHAVIOR_SWEEP: return LIGHT_BEHAVIOR_HOLD;
			case LIGHT_BEHAVIOR_HOLD: return LIGHT_BEHAVIOR_CIRCLE;
			default: return -1;
		}
	}

	// The state word the tower's hover label shows after its name, or nullptr for the default (circle).
	inline char const * State_Word(int idle)
	{
		switch (idle) {
			case LIGHT_BEHAVIOR_SWEEP: return "sweep";
			case LIGHT_BEHAVIOR_HOLD: return "hold";
			default: return nullptr;
		}
	}
}
