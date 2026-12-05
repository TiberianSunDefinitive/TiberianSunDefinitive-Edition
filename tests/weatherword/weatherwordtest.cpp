/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The HUD weather readout's pure logic (weatherword.h).

#include "weatherword.h"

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

static bool Eta_Is(int seconds, char const * expected)
{
	char text[32];
	WeatherWord::Format_Eta(text, sizeof(text), seconds);
	return(std::strcmp(text, expected) == 0);
}

static WeatherWord::Levels Make(int cloud, int precip, int ion, int dust, bool snow)
{
	WeatherWord::Levels l;
	l.Cloud = cloud;
	l.Precip = precip;
	l.Ion = ion;
	l.Dust = dust;
	l.Snow = snow;
	return(l);
}

int main()
{
	using namespace WeatherWord;

	// The director's system targets (ion.cpp Weather_Type_Targets) at their weakest and strongest.
	Check(Classify(Make(0, 0, 0, 0, false)) == WORD_CLEAR, "clear system is clear");
	Check(Classify(Make(700, 0, 0, 0, false)) == WORD_OVERCAST, "overcast system is overcast");
	Check(Classify(Make(850, 420 * 640 / 1024, 0, 0, false)) == WORD_LIGHT_RAIN, "weakest light rain is light rain");
	Check(Classify(Make(850, 420, 0, 0, false)) == WORD_LIGHT_RAIN, "strongest light rain is light rain");
	Check(Classify(Make(1024, 1024 * 640 / 1024, 0, 0, false)) == WORD_HEAVY_RAIN, "weakest heavy rain is heavy rain");
	Check(Classify(Make(1024, 1024, 0, 0, false)) == WORD_HEAVY_RAIN, "strongest heavy rain is heavy rain");
	Check(Classify(Make(850, 420, 0, 0, true)) == WORD_SNOW, "light system on snow is snow");
	Check(Classify(Make(1024, 1024, 0, 0, true)) == WORD_HEAVY_SNOW, "heavy system on snow is heavy snow");
	Check(Classify(Make(250, 0, 0, 1024 * 640 / 1024, false)) == WORD_DUST_STORM, "weakest dust storm is a dust storm");
	Check(Classify(Make(1024, 880, 0, 1024, true)) == WORD_BLIZZARD, "blizzard targets are a blizzard");
	Check(Classify(Make(1024, 750, 1024, 0, false)) == WORD_ION_STORM, "ion system is an ion storm");

	Levels regular = Make(1024, 1024, 1024, 0, false);
	regular.IonIsStorm = false;
	Check(Classify(regular) == WORD_THUNDERSTORM, "regular storm is a thunderstorm");

	Levels raging = Make(0, 0, 0, 0, false);
	raging.IonActive = true;
	Check(Classify(raging) == WORD_ION_STORM, "a raging gameplay storm wins over clear levels");

	// Fades between systems follow the thresholds of Weather_AI.
	Check(Classify(Make(500, 40, 0, 0, false)) == WORD_OVERCAST, "precipitation at 40 is not yet rain");
	Check(Classify(Make(500, 41, 0, 0, false)) == WORD_LIGHT_RAIN, "precipitation past 40 is rain");
	Check(Classify(Make(1024, 900, 0, 400, false)) == WORD_HEAVY_RAIN, "rain heavier than the dust is rain");
	Check(Classify(Make(399, 0, 0, 0, false)) == WORD_CLEAR, "thin cloud is clear");

	Levels fog = Make(0, 0, 0, 0, false);
	fog.FogPermille = 240;
	Check(Classify(fog) == WORD_FOG, "a foggy dawn is fog");
	fog.FogPermille = 79;
	Check(Classify(fog) == WORD_CLEAR, "a thin veil is not fog");
	fog.FogPermille = 240;
	fog.Event = true;
	Check(Classify(fog) == WORD_EVENT, "an environment event is named over fog");
	Levels rain_event = Make(850, 420, 0, 0, false);
	rain_event.Event = true;
	Check(Classify(rain_event) == WORD_LIGHT_RAIN, "the director's rain is named over an event");

	Levels spores = Make(0, 0, 0, 0, false);
	spores.Spores = true;
	Check(Classify(spores) == WORD_SPORES, "pinned spores are spores");
	spores.Snow = true;
	Check(Classify(spores) == WORD_CLEAR, "no spores on snow, as Weather_AI");

	for (int word = WORD_CLEAR; word < WORD_EVENT; word++) {
		Check(Label(word)[0] != '\0' && Name(word)[0] != '\0', "every plain word has a label and a name");
	}
	Check(Label(WORD_EVENT)[0] == '\0' && Label(WORD_NONE)[0] == '\0', "event and none have no fixed label");

	char upper[8];
	Upper(upper, sizeof(upper), "Ground mist");
	Check(std::strcmp(upper, "GROUND ") == 0, "upper case is cut to the buffer");

	Check(Eta_Is(0, "now"), "zero seconds is now");
	Check(Eta_Is(-5, "now"), "a past change is now");
	Check(Eta_Is(1, "in 5 s"), "seconds round up to fives");
	Check(Eta_Is(45, "in 45 s"), "45 seconds");
	Check(Eta_Is(60, "in 1 min"), "one minute");
	Check(Eta_Is(61, "in 2 min"), "minutes round up");
	Check(Eta_Is(3600, "in 1 h 0 min"), "an hour");
	Check(Eta_Is(3725, "in 1 h 3 min"), "an hour and a bit");

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
