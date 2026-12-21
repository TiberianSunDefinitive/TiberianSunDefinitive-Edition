/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace OmniFireTurret {

constexpr bool Should_Rotate_For_Target(bool is_omnifire_weapon)
{
	return(!is_omnifire_weapon);
}

constexpr bool Should_Hold_Turret_On_Target(bool has_target, bool is_omnifire_weapon)
{
	return(has_target && !is_omnifire_weapon);
}

}
