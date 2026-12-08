/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include "speed.hh"

/// <summary>
/// Water-entry splash eligibility for units. Presentation only.
/// </summary>
namespace WaterSplash {

	/// Hovering units float above water and do not trigger shoreline water-entry splashes.
	inline bool Should_Skip_Unit_Water_Entry(SpeedType speed, bool is_hover_locomotor)
	{
		return(speed == SPEED_HOVER || is_hover_locomotor);
	}
}
