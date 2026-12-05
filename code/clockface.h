/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <cstdio>

// What the HUD's clock readout shows (hud.cpp Paint_Clock). The readout has one face at a time and a click on the
// match timer steps to the next. A new face is a new Mode value, a case in Label and Value, and nothing else.
// Presentation only: every function here is pure and nothing reads or writes simulation state.
namespace ClockFace
{
	enum Mode
	{
		MODE_MATCH = 0,			// Elapsed match time, T+HH:MM:SS.
		MODE_TIME_OF_DAY,		// The in-world time of day of the day and night cycle, HH:MM.
		MODE_COUNT
	};

	constexpr int PHASE_UNITS = 65536;			// The day and night cycle's phase: a day is 0 .. 65535.
	constexpr int MINUTES_PER_DAY = 24 * 60;
	constexpr int NO_TIME = -1;

	// A stored value as a valid mode; anything unknown is the match timer.
	constexpr int Clamp(int mode)
	{
		return((mode >= 0 && mode < MODE_COUNT) ? mode : MODE_MATCH);
	}

	// The face after this one, wrapping to the first.
	constexpr int Next(int mode)
	{
		return((Clamp(mode) + 1) % MODE_COUNT);
	}

	// Minute of the day, 0 .. 1439, from a day phase. The phase wraps, so a negative or overlarge one still lands in a day.
	constexpr int Minutes_From_Phase(int phase)
	{
		long long const wrapped = ((static_cast<long long>(phase) % PHASE_UNITS) + PHASE_UNITS) % PHASE_UNITS;
		return(static_cast<int>(wrapped * MINUTES_PER_DAY / PHASE_UNITS));
	}

	// Minute of the day for a start hour, or NO_TIME when the hour is not 0 .. 23.
	constexpr int Minutes_From_Hour(int hour)
	{
		return((hour >= 0 && hour < 24) ? hour * 60 : NO_TIME);
	}

	// Day is 06:00 to 17:59, which picks the sun glyph over the moon.
	constexpr bool Is_Daytime(int minutes)
	{
		return(minutes >= 6 * 60 && minutes < 18 * 60);
	}

	// "HH:MM" on a 24 hour face; NO_TIME gives "--:--". The buffer holds at least 6 characters.
	inline void Format_Time_Of_Day(char * text, int minutes)
	{
		if (minutes < 0) {
			std::snprintf(text, 6, "--:--");
			return;
		}
		minutes %= MINUTES_PER_DAY;
		std::snprintf(text, 6, "%02d:%02d", minutes / 60, minutes % 60);
	}

	// Short caption over the face: MATCH, or on the game clock the weather word (nullptr or "" gives CLOCK). The
	// weather belongs to the game clock and never sits over the computer's time beside it.
	constexpr char const * Label(int mode, char const * weather)
	{
		if (Clamp(mode) == MODE_TIME_OF_DAY) {
			return((weather != nullptr && weather[0] != '\0') ? weather : "CLOCK");
		}
		return("MATCH");
	}

	// The next mode's name, for the hover hint.
	constexpr char const * Name(int mode)
	{
		return(Clamp(mode) == MODE_TIME_OF_DAY ? "Game clock" : "Match time");
	}
}
