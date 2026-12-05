/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The HUD clock readout's pure logic (clockface.h).

#include "clockface.h"

#include <cstdio>
#include <cstring>

static int Failures = 0;

static void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}

static bool Text_Is(int minutes, char const * expected)
{
	char text[8];
	ClockFace::Format_Time_Of_Day(text, minutes);
	return(std::strcmp(text, expected) == 0);
}

int main()
{
	using namespace ClockFace;

	Check(Minutes_From_Phase(0) == 0, "phase 0 is midnight");
	Check(Minutes_From_Phase(PHASE_UNITS / 2) == 12 * 60, "half a day is noon");
	Check(Minutes_From_Phase(PHASE_UNITS / 4) == 6 * 60, "a quarter day is 06:00");
	Check(Minutes_From_Phase((7 * PHASE_UNITS) / 24) == 7 * 60 || Minutes_From_Phase((7 * PHASE_UNITS) / 24) == 7 * 60 - 1, "an hour phase lands on that hour");
	Check(Minutes_From_Phase(PHASE_UNITS - 1) == MINUTES_PER_DAY - 1, "the last phase is 23:59");
	Check(Minutes_From_Phase(PHASE_UNITS) == 0, "a full turn wraps to midnight");
	Check(Minutes_From_Phase(PHASE_UNITS + PHASE_UNITS / 2) == 12 * 60, "a turn and a half is noon");
	Check(Minutes_From_Phase(-1) == MINUTES_PER_DAY - 1, "a negative phase wraps backwards");

	int previous = -1;
	bool rising = true;
	for (int phase = 0; phase < PHASE_UNITS; phase += 7) {
		int const minutes = Minutes_From_Phase(phase);
		if (minutes < previous || minutes < 0 || minutes >= MINUTES_PER_DAY) {
			rising = false;
		}
		previous = minutes;
	}
	Check(rising, "minutes rise through the day and stay in range");

	Check(Text_Is(0, "00:00"), "midnight formats as 00:00");
	Check(Text_Is(9 * 60 + 5, "09:05"), "single digits are padded");
	Check(Text_Is(23 * 60 + 59, "23:59"), "the last minute formats as 23:59");
	Check(Text_Is(MINUTES_PER_DAY, "00:00"), "a minute past the day wraps to 00:00");
	Check(Text_Is(NO_TIME, "--:--"), "no time of day formats as dashes");

	Check(Minutes_From_Hour(0) == 0, "start hour 0 is midnight");
	Check(Minutes_From_Hour(23) == 23 * 60, "start hour 23 is 23:00");
	Check(Minutes_From_Hour(24) == NO_TIME, "start hour 24 is no time");
	Check(Minutes_From_Hour(-1) == NO_TIME, "no start hour is no time");

	Check(Is_Daytime(6 * 60) && Is_Daytime(17 * 60 + 59), "06:00 to 17:59 is day");
	Check(!Is_Daytime(18 * 60) && !Is_Daytime(5 * 60 + 59) && !Is_Daytime(0), "18:00 to 05:59 is night");

	Check(Clamp(MODE_MATCH) == MODE_MATCH && Clamp(MODE_TIME_OF_DAY) == MODE_TIME_OF_DAY, "known modes stay as they are");
	Check(Clamp(-3) == MODE_MATCH && Clamp(MODE_COUNT) == MODE_MATCH, "unknown modes fall back to the match timer");
	Check(Next(MODE_MATCH) == MODE_TIME_OF_DAY, "a click on the match timer shows the game clock");
	Check(Next(MODE_TIME_OF_DAY) == MODE_MATCH, "a click on the game clock shows the match timer");
	Check(Next(99) == MODE_TIME_OF_DAY, "a bad stored mode steps from the match timer");

	Check(std::strcmp(Label(MODE_MATCH, nullptr), "MATCH") == 0, "the match face is labelled MATCH");
	Check(std::strcmp(Label(MODE_MATCH, "BLIZZARD"), "MATCH") == 0, "the match face never takes the weather word");
	Check(std::strcmp(Label(MODE_TIME_OF_DAY, "BLIZZARD"), "BLIZZARD") == 0, "the clock face is labelled with the weather");
	Check(std::strcmp(Label(MODE_TIME_OF_DAY, "CLEAR"), "CLEAR") == 0, "clear weather is named too");
	Check(std::strcmp(Label(MODE_TIME_OF_DAY, ""), "CLOCK") == 0, "the clock face without weather is labelled CLOCK");
	Check(std::strcmp(Label(MODE_TIME_OF_DAY, nullptr), "CLOCK") == 0, "the clock face with no weather word is labelled CLOCK");
	Check(std::strcmp(Label(99, "FOG"), "MATCH") == 0, "a bad stored mode labels the match timer");
	return(Failures == 0 ? 0 : 1);
}
