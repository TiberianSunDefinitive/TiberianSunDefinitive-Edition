/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Which harvesters a drag box or select-all-in-view leaves out (Options.BoxSelectSkipsHarvesters).
namespace GroupSelect
{
	// A harvester or Weed Eater stays out of a sweep that also holds another selectable unit. A sweep of
	// harvesters alone selects them.
	constexpr bool Skips_Harvester(bool option_on, bool is_harvester, bool sweep_has_other_unit)
	{
		return(option_on && is_harvester && sweep_has_other_unit);
	}
}
