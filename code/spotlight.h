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
 * The modes a player can set on their own Light Tower (blight.cpp, EventClass::LIGHT_MODE): circle (360 default:
 * the beam turns round the tower and hunts the nearest enemy), one sweep per cardinal direction (north, east,
 * south, west across the front arc), and hold/stop (stays where it points). Clicking the selected tower or
 * pressing Deploy steps to the next one. The mode is the light's idle behaviour, which the light already
 * saves and checks.
 */
namespace Spotlight {

	// True for any sweep mode: legacy scenario sweep or one of the four cardinal sweeps.
	inline bool Is_Sweep(int behavior)
	{
		return behavior == LIGHT_BEHAVIOR_SWEEP
			|| (behavior >= LIGHT_BEHAVIOR_SWEEP_NORTH && behavior <= LIGHT_BEHAVIOR_SWEEP_WEST);
	}

	// True for the 6 modes a player may set: circle (360), the four cardinal sweeps, and hold (stop).
	inline bool Is_Player_Mode(int behavior)
	{
		return behavior == LIGHT_BEHAVIOR_CIRCLE
			|| (behavior >= LIGHT_BEHAVIOR_SWEEP_NORTH && behavior <= LIGHT_BEHAVIOR_SWEEP_WEST)
			|| behavior == LIGHT_BEHAVIOR_HOLD;
	}

	// True when a light tower in idle behaviour `idle` may step into the player mode cycle, including
	// scenario or older-save towers in legacy SWEEP.
	inline bool Can_Step_From(int idle)
	{
		return Is_Player_Mode(idle) || idle == LIGHT_BEHAVIOR_SWEEP;
	}

	// The mode after idle behaviour `idle`: circle -> sweep north -> east -> south -> west -> hold -> circle.
	// Legacy SWEEP steps into sweep north. -1 for a light a player may not change.
	inline int Next_Mode(int idle)
	{
		switch (idle) {
			case LIGHT_BEHAVIOR_CIRCLE: return LIGHT_BEHAVIOR_SWEEP_NORTH;
			case LIGHT_BEHAVIOR_SWEEP: return LIGHT_BEHAVIOR_SWEEP_NORTH;
			case LIGHT_BEHAVIOR_SWEEP_NORTH: return LIGHT_BEHAVIOR_SWEEP_EAST;
			case LIGHT_BEHAVIOR_SWEEP_EAST: return LIGHT_BEHAVIOR_SWEEP_SOUTH;
			case LIGHT_BEHAVIOR_SWEEP_SOUTH: return LIGHT_BEHAVIOR_SWEEP_WEST;
			case LIGHT_BEHAVIOR_SWEEP_WEST: return LIGHT_BEHAVIOR_HOLD;
			case LIGHT_BEHAVIOR_HOLD: return LIGHT_BEHAVIOR_CIRCLE;
			default: return -1;
		}
	}

	// Screen/map-edge compass direction (Dir256) for a cardinal sweep, or -1 otherwise:
	// North = DIR_NW (224, screen up), East = DIR_NE (32, screen right),
	// South = DIR_SE (96, screen down), West = DIR_SW (160, screen left).
	inline int Sweep_Dir256(int behavior)
	{
		switch (behavior) {
			case LIGHT_BEHAVIOR_SWEEP_NORTH: return 224;
			case LIGHT_BEHAVIOR_SWEEP_EAST: return 32;
			case LIGHT_BEHAVIOR_SWEEP_SOUTH: return 96;
			case LIGHT_BEHAVIOR_SWEEP_WEST: return 160;
			default: return -1;
		}
	}

	// The state word the tower's hover label shows after its name, or nullptr for the default (circle).
	inline char const * State_Word(int idle)
	{
		switch (idle) {
			case LIGHT_BEHAVIOR_SWEEP: return "sweep";
			case LIGHT_BEHAVIOR_SWEEP_NORTH: return "sweep north";
			case LIGHT_BEHAVIOR_SWEEP_EAST: return "sweep east";
			case LIGHT_BEHAVIOR_SWEEP_SOUTH: return "sweep south";
			case LIGHT_BEHAVIOR_SWEEP_WEST: return "sweep west";
			case LIGHT_BEHAVIOR_HOLD: return "stop";
			default: return nullptr;
		}
	}
}
