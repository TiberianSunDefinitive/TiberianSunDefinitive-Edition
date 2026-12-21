/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace PlayerNormal {

constexpr bool Uses_Player_Normal(bool has_player_normal, bool is_normal_difficulty, bool is_human_player)
{
	return(has_player_normal && is_normal_difficulty && is_human_player);
}

}
