/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <algorithm>

/*
 * The day of a theatre (presentation only; tests/daylift): its control file may give the true-colour art it brings of its own, the ground, the
 * overlays and the terrain objects, more light and contrast by day. Towards night both go back to nothing (day_lift.sh).
 */
struct DayLiftStruct
{
	static constexpr float MIDDLE = 70.0f / 255.0f;		// The brightness the contrast turns round, and
	static constexpr float HELD_FROM = 200.0f / 255.0f;	// the one above which a channel rises by
	static constexpr float HELD = 0.6f;					// this share only.

	float Gain = 1.0f;			// [Look] DayGain and
	float Contrast = 1.0f;		// DayContrast.

	/// Keeps what the control file says in the range a picture bears.
	void Set(float gain, float contrast)
	{
		Gain = std::clamp(gain, 0.5f, 2.0f);
		Contrast = std::clamp(contrast, 0.5f, 2.0f);
	}

	bool Is_On(void) const
	{
		return Gain != 1.0f || Contrast != 1.0f;
	}

	/// What the shaders take at a share of the day (0 night .. 1 day): gain, contrast, the share above HELD_FROM, MIDDLE. Three ones change nothing.
	void Row(float day, float out[4]) const
	{
		float const share = Is_On() ? std::clamp(day, 0.0f, 1.0f) : 0.0f;
		out[0] = 1.0f + (Gain - 1.0f) * share;
		out[1] = 1.0f + (Contrast - 1.0f) * share;
		out[2] = 1.0f + (HELD - 1.0f) * share;
		out[3] = MIDDLE;
	}

	/// The colour in such a row's light, as day_lift.sh has it.
	static void Apply(float const (&row)[4], float (&rgb)[3])
	{
		for (float & c : rgb) {
			c *= row[0];
		}
		float const y = std::max(0.299f * rgb[0] + 0.587f * rgb[1] + 0.114f * rgb[2], 1.0f / 255.0f);
		float const scale = std::max(row[3] + (y - row[3]) * row[1], 0.0f) / y;
		for (float & c : rgb) {
			c *= scale;
			c -= std::max(c - HELD_FROM, 0.0f) * (1.0f - row[2]);
		}
	}
};

extern DayLiftStruct TheaterDayLift;		// Of the theatre whose tiles are loaded (isotype.cpp).
