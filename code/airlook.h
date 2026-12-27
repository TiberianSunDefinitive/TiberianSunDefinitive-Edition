/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

namespace AirLook {

/// <summary>
/// Reports whether an object in LAYER_AIR or LAYER_TOP should refresh sight during
/// All_To_Look and Constrained_Look. Non-aircraft airborne units have no SightTimer
/// of their own, while aircraft honor AircraftLookPerCell=.
/// </summary>
inline bool Should_Look_From_Air_Layer(bool is_aircraft, bool aircraft_look_per_cell)
{
	return(!is_aircraft || aircraft_look_per_cell);
}

}
