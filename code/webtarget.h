/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Which targets an object armed with a web weapon (Webby=yes) spends it on. Everything else gets the other weapon.
namespace WebTarget
{
	// Ground cells, vehicles, structures and allied soldiers are never webbed, so a forced attack on them
	// fires the other weapon; nor is a soldier already held or one immune to webs. Scripted campaign
	// attack-waypoint teams keep stock web targeting on plain ground and allied soldiers so cutscene
	// paralysis triggers still fire.
	constexpr bool Wanted(bool soldier, bool allied, bool immobilized, bool web_immune,
		bool scripted_ground = false, bool allow_allied = false)
	{
		if (soldier) {
			return((allow_allied || !allied) && !immobilized && !web_immune);
		}
		return(scripted_ground);
	}
}
