/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "theater.hh"

#include <algorithm>

// The light of an ion storm in a theatre with a storm of its own, for maps that give none ([Lighting] Ion...).

namespace StormLight
{
	// The colour of the storm, in percent a channel as the scenario keeps it.
	struct Tint
	{
		int Red;
		int Green;
		int Blue;
	};

	constexpr Tint OLIVE = {130, 134, 42};		// The Pacific Northwest: a sick yellow-olive.

	constexpr Tint const * For_Theater(TheaterType theater)
	{
		return(theater == THEATER_PACIFICNW ? &OLIVE : nullptr);
	}

	/*
	 * Such a storm does not dye the picture one colour. What is lit takes the light of the yellow sky, the rest keeps a
	 * slate shadow, and plants fade, so that Tiberium and the colours of the houses stand out.
	 */
	struct SplitLook
	{
		static constexpr float LIGHT[3] = {168.0f, 152.0f, 74.0f};	// Sulphur and ochre, on ridges and water ...
		static constexpr float LIGHT_GAIN = 2.15f;					// ... and how much it adds to their brightness ...
		static constexpr float MOST = 0.70f;						// ... up to this one.
		static constexpr float SHADE[3] = {58.0f, 63.0f, 52.0f};	// Slate and olive, everywhere else.
		static constexpr float SHADE_GAIN = 1.05f;
		static constexpr float FROM = 0.10f;						// Brightness of the picture in the storm from which on the light begins ...
		static constexpr float TO = 0.34f;							// ... and from which on it is full, by day ...
		static constexpr float NIGHT_RANGE = 0.45f;					// ... and the share of both that holds at night.
		static constexpr float FADE = 0.55f;						// How much of its own colour the picture gives up.
		static constexpr float STRONG_GAIN = 1.2f;					// Colours too strong to be a plant's keep theirs and gain this much.
		static constexpr float WATER[3] = {5.75f, 5.1f, 1.9f};		// The sky in the water, over that of grey weather.

		// Brings a colour to brightness 1, times a gain.
		static void Level(float const colour[3], float gain, float out[3])
		{
			float const luma = 0.299f * colour[0] + 0.587f * colour[1] + 0.114f * colour[2];
			for (int c = 0; c < 3; c++) {
				out[c] = colour[c] / luma * gain;
			}
		}

		// Share of the day's brightness from which on something counts as lit, where night is 0 (day) to 1.
		static constexpr float Range(float night)
		{
			return(1.0f - (1.0f - NIGHT_RANGE) * std::clamp(night, 0.0f, 1.0f));
		}
	};

	// How bright the storm is on a map of this ambient light, both in percent. No storm of a dark map goes black.
	constexpr int Ambient(int map_ambient)
	{
		return(std::clamp(std::clamp(map_ambient, 0, 1000) * 3 / 5, 30, 60));
	}

	/*
	 * Is a storm of this colour the theatre's own? Its bolts, flashes and clouds then follow. A map's file may bring
	 * the numbers back a percent off.
	 */
	constexpr bool Is_Theaters(TheaterType theater, int red, int green, int blue)
	{
		Tint const * const own = For_Theater(theater);
		auto is_near = [](int a, int b) { return(a >= b - 2 && a <= b + 2); };
		return(own != nullptr && is_near(red, own->Red) && is_near(green, own->Green) && is_near(blue, own->Blue));
	}
}
