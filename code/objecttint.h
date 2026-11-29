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
