/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace AIRepairRules {

/// <summary>
/// Reports whether a newly placed building starts with automatic AI repair enabled.
/// </summary>
inline bool Should_Enable_AI_Repair(bool is_human, bool is_campaign, bool is_multiplay_passive, bool scenario_init, bool ai_repair_base_nodes)
{
	if (is_human) {
		return(false);
	}
	if (!is_campaign) {
		return(!is_multiplay_passive);
	}
	// Forced placement by Create Building At also sets ScenarioInit.
	return(!scenario_init && ai_repair_base_nodes);
}

}
