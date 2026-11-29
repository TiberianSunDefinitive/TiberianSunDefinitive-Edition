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
#include <string>

/*
 * The arithmetic of the match time limit (gamemode.cpp), free of engine types so that
 * tests/timelimit runs it alone: the lobby's choices and the warning marks. The team table and
 * the decision at time up are DiscArena::Team_Table and DiscArena::Decide (discarena.h).
 */
namespace TimeLimit
{
	inline constexpr int Choices[] = {0, 5, 10, 15, 20, 30, 45, 60};
	inline constexpr int CHOICE_COUNT = (int)(sizeof(Choices) / sizeof(Choices[0]));

	// The most minutes a mode's TimeLimit= may give.
	inline constexpr int MAX_MINUTES = 180;

	/// The lobby choice after minutes (step > 0) or before it (step < 0), wrapping round. A value
	/// that is not a choice, such as a mode's own default, moves to the next choice that way.
	inline int Next(int minutes, int step)
	{
		if (step >= 0) {
			for (int choice : Choices) {
				if (choice > minutes) return(choice);
			}
			return(Choices[0]);
		}
		for (int at = CHOICE_COUNT - 1; at >= 0; at--) {
			if (Choices[at] < minutes) return(Choices[at]);
		}
		return(Choices[CHOICE_COUNT - 1]);
	}

	/// Did the clock pass the mark (mark_ms before the end) between two looks? Never for a limit
	/// no longer than the mark, so a five-minute limit still warns at one minute but a match does
	/// not warn at its own start.
	inline bool Crossed(long long before, long long after, long long end, long long limit, long long mark_ms)
	{
		return(limit > mark_ms && before < end - mark_ms && after >= end - mark_ms);
	}

	/// What the lobby shows for a limit: "Off" or "20 min".
	inline std::string Label(int minutes)
	{
		if (minutes <= 0) return("Off");
		char text[16];
		std::snprintf(text, sizeof(text), "%d min", minutes);
		return(text);
	}
}
