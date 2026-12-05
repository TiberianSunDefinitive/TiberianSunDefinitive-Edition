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

// How many seats a match, a map and a lobby offer. Plain arithmetic, shared by the screens and
// the launch checks so they agree.
namespace SeatLimit
{
	constexpr int MAX_SEATS = 16;			// MAX_PLAYERS: the most any mode seats.
	constexpr int START_POSITIONS = 8;		// MAX_START_POSITIONS: numbered starts a map can declare.
	constexpr int DEFAULT_SEATS = 8;		// DEFAULT_MAX_PLAYERS: a mode's seats unless it says more.

	/*
	 * Seats a match on a map can hold. A map seats one player per numbered start position (all
	 * eight when it names none) unless the mode starts the players past them on open ground; the
	 * mode's own limit always holds.
	 */
	constexpr int Seats(int map_starts, int mode_max, bool open_ground)
	{
		int const starts = map_starts > 0 ? std::min(map_starts, START_POSITIONS) : START_POSITIONS;
		int const seats = open_ground ? mode_max : std::min(starts, mode_max);
		return(std::clamp(seats, 1, MAX_SEATS));
	}

	// Seat rows a setup table lists: eight as always, or every seat of a mode that holds more.
	constexpr int Table_Seats(int mode_max)
	{
		return(std::clamp(mode_max, DEFAULT_SEATS, MAX_SEATS));
	}

	// A table of more rows than this is drawn in two columns.
	constexpr int ONE_COLUMN_ROWS = 9;

	constexpr int Table_Columns(int rows)
	{
		return(rows > ONE_COLUMN_ROWS ? 2 : 1);
	}

	constexpr int Rows_Per_Column(int rows)
	{
		int const columns = Table_Columns(rows);
		return((rows + columns - 1) / columns);
	}

	/*
	 * Most players a hosted network game takes in: the rules' limit, or the host's mode's when
	 * it seats more.
	 */
	constexpr int Join_Limit(int rules_max, int mode_max)
	{
		return(std::clamp(std::max(rules_max, mode_max), 1, MAX_SEATS));
	}
}
