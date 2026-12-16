/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>

// Waypoint letter names, kept free of game state so they can be tested: A to Z, AA to ZZ, AAA and so on.
namespace WaypointName
{
	/// The number of waypoints a scenario can hold, 0 to 32766.
	inline constexpr int COUNT = 32767;

	/// The waypoints saves and maps held before the count was raised.
	inline constexpr int LEGACY_COUNT = 101;

	inline constexpr int LETTERS = 26;

	/// <returns>The name, or an empty string for a number that is no waypoint.</returns>
	inline std::string From_Number(int number)
	{
		std::string name;
		if (number < 0 || number >= COUNT) {
			return(name);
		}
		for (int rest = number + 1; rest > 0; rest = (rest - 1) / LETTERS) {
			name.insert(name.begin(), (char)('A' + (rest - 1) % LETTERS));
		}
		return(name);
	}

	/// <returns>The waypoint number, or -1 for text that names no waypoint.</returns>
	inline int To_Number(char const * text)
	{
		int number = 0;
		char const * at = text;
		for (; at != nullptr && ((*at >= 'A' && *at <= 'Z') || (*at >= 'a' && *at <= 'z')); at++) {
			number = number * LETTERS + ((*at & 0x1F) - 1) + 1;
			if (number > COUNT) {
				return(-1);
			}
		}
		if (number == 0) {
			return(-1);
		}
		for (; *at != '\0'; at++) {
			if (*at != ' ' && *at != '\t' && *at != '\r' && *at != '\n') {
				return(-1);
			}
		}
		return(number - 1);
	}

	/// <returns>The number of a [Waypoints] entry, or -1 when the entry is no plain waypoint number.</returns>
	inline int Entry_Number(char const * text)
	{
		if (text == nullptr || *text == '\0' || (text[0] == '0' && text[1] != '\0')) {
			return(-1);
		}
		int number = 0;
		for (char const * at = text; *at != '\0'; at++) {
			if (*at < '0' || *at > '9') {
				return(-1);
			}
			number = number * 10 + (*at - '0');
			if (number >= COUNT) {
				return(-1);
			}
		}
		return(number);
	}
}
