/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Terrain light scaling and activation helpers (#377).

#pragma once

#include <cmath>

namespace TerrainLight {

inline constexpr int DEFAULT_VISIBILITY = 5000;
inline constexpr int DEFAULT_INTENSITY = 0;
inline constexpr int DEFAULT_TINT = 1000;

inline int Scale_Light_Float(double value, int normal_light)
{
	return(std::isfinite(value) ? static_cast<int>(std::llround(value * static_cast<double>(normal_light))) : 0);
}

inline bool Should_Emit_Light(bool is_light_enabled, int light_intensity, int light_visibility)
{
	return(is_light_enabled && light_intensity > 0 && light_visibility > 0);
}

inline bool Has_Non_Default_Light_Config(bool is_light_enabled, int visibility, int intensity, int red_tint, int green_tint, int blue_tint)
{
	return(is_light_enabled
		|| visibility != DEFAULT_VISIBILITY
		|| intensity != DEFAULT_INTENSITY
		|| red_tint != DEFAULT_TINT
		|| green_tint != DEFAULT_TINT
		|| blue_tint != DEFAULT_TINT);
}

}
