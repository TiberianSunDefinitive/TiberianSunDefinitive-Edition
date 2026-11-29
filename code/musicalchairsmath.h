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
#include <cstdint>

/*
 * The arithmetic of the Musical Chairs mode (musicalchairs.cpp), free of engine types so that
 * tests/musicalchairs runs it alone: the mode's own random stream, the swap permutation and the
 * shrinking swap gap. Every function depends only on its arguments, in integers, so every
 * machine of a network game gets the same answer.
 */
namespace MusicalChairsMath
{
	constexpr int MAX_SEATS = 32;
	constexpr int REDRAWS = 32;

	/// Advances the stream and returns its next value (a 32-bit linear congruential step, high bits).
	inline std::uint32_t Next(std::uint32_t & state)
	{
		state = state * 1664525u + 1013904223u;
		return(state >> 8);
	}

	/// A value from lo to hi inclusive; lo when the range is empty.
	inline int Range(std::uint32_t & state, int lo, int hi)
	{
		if (hi <= lo) return(lo);
		std::uint32_t const span = (std::uint32_t)(hi - lo) + 1u;
		return(lo + (int)(Next(state) % span));
	}

	/// Is the permutation one in which no seat keeps its own place?
	inline bool Is_Derangement(int const * perm, int count)
	{
		for (int seat = 0; seat < count; seat++) {
			if (perm[seat] == seat) return(false);
		}
		return(true);
	}

	/// Fills perm[0..count) with a permutation in which no seat keeps its place: perm[seat] is the
	/// seat whose holdings it takes. Fisher-Yates, redrawn while a seat keeps its place, at most
	/// REDRAWS times, then a rotation by one. Fewer than two seats leave everything in place.
	inline void Derange(std::uint32_t & state, int count, int * perm)
	{
		count = std::clamp(count, 0, MAX_SEATS);
		for (int seat = 0; seat < count; seat++) perm[seat] = seat;
		if (count < 2) return;
		for (int draw = 0; draw < REDRAWS; draw++) {
			for (int seat = 0; seat < count; seat++) perm[seat] = seat;
			for (int seat = count - 1; seat > 0; seat--) {
				std::swap(perm[seat], perm[Range(state, 0, seat)]);
			}
			if (Is_Derangement(perm, count)) return;
		}
		for (int seat = 0; seat < count; seat++) perm[seat] = (seat + 1) % count;
	}

	// The gap between swaps, in game frames: drawn from Lo to Hi, the range shrinking after each swap.
	struct GapType
	{
		int Lo;
		int Hi;
	};

	/// The range after a swap: both ends times permille / 1000, never below the floor's ends and
	/// never growing. Hi stays at least Lo.
	inline GapType Shrink(GapType gap, int permille, GapType floor)
	{
		permille = std::clamp(permille, 0, 1000);
		GapType next;
		next.Lo = std::max(floor.Lo, (int)((long long)gap.Lo * permille / 1000));
		next.Hi = std::max(floor.Hi, (int)((long long)gap.Hi * permille / 1000));
		next.Lo = std::min(next.Lo, gap.Lo);
		next.Hi = std::max(std::min(next.Hi, gap.Hi), next.Lo);
		return(next);
	}
}
