/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace AirSalvo {

inline constexpr int DEFAULT_HOVER_SHOTS = 2;
inline constexpr int DEFAULT_STRAFE_SHOTS = 5;

/// <summary>
/// Returns how many shots or strafing attempts one round of aircraft ammunition covers.
/// </summary>
constexpr int Effective_Shots(int configured_salvo, bool is_strafe)
{
	return(configured_salvo > 0 ? configured_salvo : (is_strafe ? DEFAULT_STRAFE_SHOTS : DEFAULT_HOVER_SHOTS));
}

/// <summary>
/// Returns the shots remaining in a salvo immediately after its opening shot fires.
/// </summary>
constexpr int Remaining_After_First_Shot(int configured_salvo, bool is_strafe)
{
	int const total = Effective_Shots(configured_salvo, is_strafe);
	return(total > 1 ? total - 1 : 0);
}

/// <summary>
/// Deducts one round for a completed or aborted salvo while preserving negative unlimited ammunition.
/// </summary>
constexpr void Spend_Pending_Ammo(bool & is_to_spend_ammo, int & ammo)
{
	if (is_to_spend_ammo) {
		is_to_spend_ammo = false;
		if (ammo > 0) {
			ammo--;
		}
	}
}

}
