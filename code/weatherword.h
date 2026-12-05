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

// The weather word the HUD shows beside the clock (hud.cpp Paint_Clock), and the forecast line of its tooltip.
// Presentation only: every function here is pure and nothing reads or writes simulation state.
namespace WeatherWord
{
	enum Word
	{
		WORD_NONE = 0,			// Nothing to show (no scenario).
		WORD_CLEAR,
		WORD_OVERCAST,
		WORD_LIGHT_RAIN,
		WORD_HEAVY_RAIN,
		WORD_SNOW,
		WORD_HEAVY_SNOW,
		WORD_THUNDERSTORM,		// A regular storm: the storm look without the gameplay ion storm.
		WORD_ION_STORM,
		WORD_DUST_STORM,
		WORD_BLIZZARD,
		WORD_FOG,
		WORD_SPORES,
		WORD_EVENT,				// One of the environment's own events (atmosphere.h); its name comes from there.
		WORD_COUNT
	};

	// The director's levels (ion.cpp), each 0 .. 1024, and what else decides the word.
	struct Levels
	{
		int Cloud = 0;
		int Precip = 0;
		int Ion = 0;
		int Dust = 0;
		bool Snow = false;			// Snow theater: precipitation is snow and the storm channel a blizzard.
		bool IonIsStorm = true;		// Ion levels are a gameplay ion storm, not a regular storm.
		bool IonActive = false;		// A gameplay ion storm is raging, whatever the levels say.
		int FogPermille = 0;		// The director's morning or pinned fog veil, 0 .. 1000.
		bool Spores = false;		// [Weather] Type=Spores.
		bool Event = false;			// An environment event is strong enough to name.
	};

	// What the HUD shows: the weather now and the next change the director's schedule already holds.
	struct Readout
	{
		int Now = WORD_NONE;
		int Event = 0;				// Atmosphere::Kind when Now is WORD_EVENT.
		int Next = WORD_NONE;		// WORD_NONE when no change is known.
		int NextSeconds = 0;		// Game seconds until Next.
	};

	constexpr int ION_LEVEL = 200;			// The levels at which ion.cpp Weather_AI changes CurrentWeather.
	constexpr int DUST_LEVEL = 300;
	constexpr int PRECIP_LEVEL = 40;
	constexpr int HEAVY_PRECIP = 530;		// Between a light system's 420 and a heavy one's 635 at their weakest.
	constexpr int OVERCAST_CLOUD = 400;		// An overcast system is 700, a dust storm's sky 250.
	constexpr int FOG_PERMILLE = 80;		// A foggy dawn peaks at 240, a pinned fog is 300.

	constexpr Word Classify(Levels const & l)
	{
		if (l.IonActive) {
			return(WORD_ION_STORM);
		}
		if (l.Ion > ION_LEVEL) {
			return(l.IonIsStorm ? WORD_ION_STORM : WORD_THUNDERSTORM);
		}
		if (l.Dust > DUST_LEVEL && (l.Snow || l.Dust >= l.Precip)) {
			return(l.Snow ? WORD_BLIZZARD : WORD_DUST_STORM);
		}
		if (l.Precip > PRECIP_LEVEL) {
			bool const heavy = l.Precip >= HEAVY_PRECIP;
			if (l.Snow) {
				return(heavy ? WORD_HEAVY_SNOW : WORD_SNOW);
			}
			return(heavy ? WORD_HEAVY_RAIN : WORD_LIGHT_RAIN);
		}
		if (l.Spores && !l.Snow) {
			return(WORD_SPORES);
		}
		if (l.Event) {
			return(WORD_EVENT);
		}
		if (l.FogPermille >= FOG_PERMILLE) {
			return(WORD_FOG);
		}
		return(l.Cloud >= OVERCAST_CLOUD ? WORD_OVERCAST : WORD_CLEAR);
	}

	// Upper case, for the HUD line. WORD_EVENT and WORD_NONE give "".
	constexpr char const * Label(int word)
	{
		switch (word) {
			case WORD_CLEAR:		return("CLEAR");
			case WORD_OVERCAST:		return("OVERCAST");
			case WORD_LIGHT_RAIN:	return("LIGHT RAIN");
			case WORD_HEAVY_RAIN:	return("HEAVY RAIN");
			case WORD_SNOW:			return("SNOW");
			case WORD_HEAVY_SNOW:	return("HEAVY SNOW");
			case WORD_THUNDERSTORM:	return("THUNDERSTORM");
			case WORD_ION_STORM:	return("ION STORM");
			case WORD_DUST_STORM:	return("DUST STORM");
			case WORD_BLIZZARD:		return("BLIZZARD");
			case WORD_FOG:			return("FOG");
			case WORD_SPORES:		return("SPORES");
			default:				return("");
		}
	}

	// Sentence case, for the tooltip. WORD_EVENT and WORD_NONE give "".
	constexpr char const * Name(int word)
	{
		switch (word) {
			case WORD_CLEAR:		return("Clear");
			case WORD_OVERCAST:		return("Overcast");
			case WORD_LIGHT_RAIN:	return("Light rain");
			case WORD_HEAVY_RAIN:	return("Heavy rain");
			case WORD_SNOW:			return("Snow");
			case WORD_HEAVY_SNOW:	return("Heavy snow");
			case WORD_THUNDERSTORM:	return("Thunderstorm");
			case WORD_ION_STORM:	return("Ion storm");
			case WORD_DUST_STORM:	return("Dust storm");
			case WORD_BLIZZARD:		return("Blizzard");
			case WORD_FOG:			return("Fog");
			case WORD_SPORES:		return("Tiberium spores");
			default:				return("");
		}
	}

	// Copies text in upper case into a buffer of the given size.
	inline void Upper(char * out, int size, char const * text)
	{
		int at = 0;
		for (; text != nullptr && text[at] != '\0' && at + 1 < size; at++) {
			char const c = text[at];
			out[at] = (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
		}
		if (size > 0) {
			out[at] = '\0';
		}
	}

	// How far off a change is, from game seconds: "in 40 s" under a minute, then "in N min" rounded up, then
	// "in N h M min". Negative or zero gives "now".
	inline void Format_Eta(char * text, int size, int seconds)
	{
		if (seconds <= 0) {
			std::snprintf(text, size, "now");
		} else if (seconds < 60) {
			std::snprintf(text, size, "in %d s", ((seconds + 4) / 5) * 5);
		} else {
			int const minutes = (seconds + 59) / 60;
			if (minutes < 60) {
				std::snprintf(text, size, "in %d min", minutes);
			} else {
				std::snprintf(text, size, "in %d h %d min", minutes / 60, minutes % 60);
			}
		}
	}
}
