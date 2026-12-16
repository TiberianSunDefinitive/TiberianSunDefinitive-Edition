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
	// fires the other weapon; nor is a soldier already held or one immune to webs.
	constexpr bool Wanted(bool soldier, bool allied, bool immobilized, bool web_immune)
	{
		return(soldier && !allied && !immobilized && !web_immune);
	}
}
