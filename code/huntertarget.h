/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace HunterTarget {

constexpr bool Is_Legal_Hunter_Target(bool is_human_attacker, bool is_legal_target, bool is_borrowed_dropship, bool is_ai_legal_target)
{
	return((is_legal_target || is_borrowed_dropship) && (is_human_attacker || is_ai_legal_target));
}

}
