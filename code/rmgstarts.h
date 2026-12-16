/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "seatlimit.h"

// Pure checks the random map generator applies to a set of player starts.

namespace RMGStarts
{
	struct Point
	{
		int X = 0;
		int Y = 0;
	};

	constexpr int MIN_SPACING_FLOOR = 10;

	// The generator's strict start pass keeps starts 16 cells apart, so no start it accepts is refused.
	constexpr int MIN_SPACING_CEILING = 16;

	constexpr int Integer_Sqrt(int value)
	{
		if (value <= 0) return(0);
		int root = 0;
		while ((root + 1) * (root + 1) <= value) {
			root++;
		}
		return(root);
	}

	// Least distance, in cells, kept between any two starts on a playfield of the given local size.
	constexpr int Min_Spacing(int local_width, int local_height, int num_players)
	{
		if (num_players < 1) num_players = 1;
		int const per_player = (local_width * local_height) / num_players;
		int const spacing = Integer_Sqrt(per_player) / 3;
		if (spacing < MIN_SPACING_FLOOR) return(MIN_SPACING_FLOOR);
		if (spacing > MIN_SPACING_CEILING) return(MIN_SPACING_CEILING);
		return(spacing);
	}

	// Counts the starts, from the first on, that lie in the first start's movement zone and keep
	// the spacing from every start counted before them. All starts pass when this equals count.
	inline int Count_Acceptable(Point const starts[], int const zones[], int count, int min_spacing)
	{
		if (count <= 0) return(0);
		int const min_d2 = min_spacing * min_spacing;
		int accepted[64];
		int accepted_count = 0;
		accepted[accepted_count++] = 0;
		for (int i = 1; i < count && accepted_count < 64; i++) {
			if (zones[i] != zones[0]) continue;
			bool spaced = true;
			for (int k = 0; k < accepted_count && spaced; k++) {
				int const dx = starts[i].X - starts[accepted[k]].X;
				int const dy = starts[i].Y - starts[accepted[k]].Y;
				spaced = dx * dx + dy * dy >= min_d2;
			}
			if (spaced) {
				accepted[accepted_count++] = i;
			}
		}
		return(accepted_count);
	}

	/*
	 * Most players a generated map can be set for: one per start position (eight), or, in a mode that
	 * starts every player on open ground instead of at the map's start positions (Sole Survivor), as
	 * many as the mode seats. Every machine reads the same mode, so every machine clamps alike.
	 */
	constexpr int Player_Limit(bool open_ground, int mode_max)
	{
		if (!open_ground) return(SeatLimit::START_POSITIONS);
		if (mode_max < SeatLimit::START_POSITIONS) return(SeatLimit::START_POSITIONS);
		if (mode_max > SeatLimit::MAX_SEATS) return(SeatLimit::MAX_SEATS);
		return(mode_max);
	}

	// Start positions the generator places for a player count: one per player, at most eight. A
	// count above eight (Sole Survivor only) builds the eight-player map; the mode seats the rest.
	constexpr int Start_Count(int num_players)
	{
		if (num_players > SeatLimit::START_POSITIONS) return(SeatLimit::START_POSITIONS);
		return(num_players < 0 ? 0 : num_players);
	}

	// How many seeds a fixed-seed battlefield (a tour territory) tries before it gives up: its own and the next ones.
	constexpr int FALLBACK_TRIES = 8;

	// The seed a fixed-seed battlefield tries on its attempt'th go: the seed itself first, then seeds
	// spread through 0-65535 that every machine derives alike.
	constexpr int Fallback_Seed(int seed, int attempt)
	{
		return((int)(((unsigned)seed + (unsigned)attempt * 7919u) & 0xFFFFu));
	}

	// How many times a map whose starts do not all fit is laid out again on fresh terrain before the generator gives up.
	constexpr int TERRAIN_RETRIES = 4;

	// The seed the terrain of build 'retry' is laid out from: the map's seed itself for the first build, so a map that
	// builds at once is the map it always was; then the seed plus 65536 per retry, which no seed of the panel's range
	// 0-65535 reaches. Unsigned arithmetic wraps alike on every machine.
	constexpr unsigned Terrain_Seed(int seed, int retry)
	{
		return((unsigned)seed + (unsigned)(retry < 0 ? 0 : retry) * 65536u);
	}
}
