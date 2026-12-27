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

#include "weatherword.h"

// Presentation-only frame selector for WeatherForecast=yes building screen animations
// (e.g. W3N Japan live weather walls on ActiveAnimThree). Pure function of the read-only
// WeatherWord::Readout and current animation stage; never touches simulation state.
namespace WeatherForecast
{
	constexpr int BAND_CLEAR = 0;
	constexpr int BAND_OVERCAST = 1;
	constexpr int BAND_RAIN = 2;
	constexpr int BAND_STORM = 3;
	constexpr int BAND_SPORES = 4;
	constexpr int BAND_ION = 5;
	constexpr int BAND_COUNT = 6;
	constexpr int FRAMES_PER_BAND = 4;
	constexpr int MIN_FORECAST_FRAMES = BAND_COUNT * FRAMES_PER_BAND;

	constexpr int ION_IMM_SECONDS = 120;
	constexpr int FORECAST_LEAD_SECONDS = 180;

	constexpr int Band_For_Word(int word)
	{
		switch (word) {
			case WeatherWord::WORD_OVERCAST:
			case WeatherWord::WORD_FOG:
				return BAND_OVERCAST;
			case WeatherWord::WORD_LIGHT_RAIN:
			case WeatherWord::WORD_HEAVY_RAIN:
			case WeatherWord::WORD_SNOW:
			case WeatherWord::WORD_HEAVY_SNOW:
				return BAND_RAIN;
			case WeatherWord::WORD_THUNDERSTORM:
			case WeatherWord::WORD_DUST_STORM:
			case WeatherWord::WORD_BLIZZARD:
				return BAND_STORM;
			case WeatherWord::WORD_SPORES:
			case WeatherWord::WORD_EVENT:
				return BAND_SPORES;
			case WeatherWord::WORD_ION_STORM:
				return BAND_ION;
			case WeatherWord::WORD_CLEAR:
			default:
				return BAND_CLEAR;
		}
	}

	constexpr int Select_Frame(WeatherWord::Readout const & sky, int anim_stage, int usable_frames)
	{
		if (usable_frames <= 0) {
			return 0;
		}
		if (usable_frames < MIN_FORECAST_FRAMES) {
			int const wrapped = ((anim_stage % usable_frames) + usable_frames) % usable_frames;
			return wrapped;
		}

		int const sub = ((anim_stage % FRAMES_PER_BAND) + FRAMES_PER_BAND) % FRAMES_PER_BAND;
		int band = Band_For_Word(sky.Now);

		if (sky.Next != WeatherWord::WORD_NONE && sky.NextSeconds > 0) {
			int const next_band = Band_For_Word(sky.Next);
			if (sky.Next == WeatherWord::WORD_ION_STORM && sky.NextSeconds <= ION_IMM_SECONDS) {
				band = BAND_ION;
			} else if (next_band > band && sky.NextSeconds <= FORECAST_LEAD_SECONDS && sub >= 2) {
				band = next_band;
			}
		}

		int const frame = band * FRAMES_PER_BAND + sub;
		return std::clamp(frame, 0, usable_frames - 1);
	}
}
