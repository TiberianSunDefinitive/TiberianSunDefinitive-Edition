/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Rounding of the cell tint that objects are drawn with (scheme.cpp Converter_For_Tint).
enum { OBJECT_TINT_STEP = 50 };

/// <summary>
/// Returns a tint channel (thousandths, 1000 is unchanged) clamped to 0 .. 2000 and rounded to the
/// nearest OBJECT_TINT_STEP, so nearby shades share one converter.
/// </summary>
inline int Object_Tint_Quantize(int value)
{
	if (value < 0) {
		value = 0;
	}
	if (value > 2000) {
		value = 2000;
	}
	return((value + OBJECT_TINT_STEP / 2) / OBJECT_TINT_STEP * OBJECT_TINT_STEP);
}

/// <summary>
/// Returns the brightness at which an object drawn with a cell's lit tint is as bright as it would be under the
/// scenario's own tint, so a lamp changes its colour and not its light.
/// </summary>
/// <param name="brightness">The cell's light before any tint is folded into it.</param>
/// <param name="tile_brightness">The ground's light, with the tint's strength folded in. Never exceeded.</param>
/// <param name="scen_red">The scenario's tint, in thousandths.</param>
/// <param name="red">The cell's lit tint, scaled to a strongest channel of 1000.</param>
inline int Object_Lamp_Brightness(int brightness, int tile_brightness, int scen_red, int scen_green, int scen_blue, int red, int green, int blue)
{
	long long const own = 299LL * scen_red + 587LL * scen_green + 114LL * scen_blue;
	long long const lit = 299LL * red + 587LL * green + 114LL * blue;
	if (lit <= 0 || own <= 0 || brightness <= 0) {
		return(tile_brightness);
	}
	long long const even = brightness * own / lit;
	// Without a lamp the two agree to a rounding step, and the ground's value stands.
	return(even + 4 >= tile_brightness ? tile_brightness : static_cast<int>(even));
}
