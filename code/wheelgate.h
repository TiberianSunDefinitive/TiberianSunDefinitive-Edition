/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace WheelGate {

inline bool Allow_Sidebar_Wheel_Command(
	bool game_active,
	bool scenario_active,
	bool tactical_active,
	bool has_player,
	bool movie_playing,
	bool input_locked)
{
	return(game_active && scenario_active && tactical_active && has_player && !movie_playing && !input_locked);
}

}
