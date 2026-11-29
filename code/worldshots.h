/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// Voice allocation and group loudness of the game's own one-shot effects (gun reports) on the spatial effects bus.
// Pure: no engine types, and the random inputs come from the caller's render-side generator.

#include <algorithm>
#include <cmath>
#include <cstdint>


namespace WorldShots
{
	// A copy younger than this is still in its report; older copies are its decaying tail.
	int const FRESH_MS = 200;

	// The cap on all copies of one sound, head and tail, as a multiple of the cap on fresh copies.
	int const TAIL_FACTOR = 3;

	// A fresh copy younger than this is never cut for a newer one: two reports this close add nothing.
	int const STEAL_MIN_MS = 40;

	// Each report starts up to this late, so copies queued in one update do not start on the same sample.
	int const START_JITTER_MS = 12;

	// Each report's level is varied up to this many decibels either way.
	float const LEVEL_JITTER_DB = 1.5f;

	// The level of a typical report at the middle of the view; the loudness ceiling is matched to the old linear
	// budget there.
	float const TYPICAL_LEVEL = 0.5f;


	// A sound longer than this many report windows is weighed against its own length, so a long explosion still counts
	// in its body while a gun report of the same age is all tail.
	int const LENGTH_WINDOWS = 8;


	// How much of a copy's starting level it still has at this age: 1 in its report, falling off through its tail.
	// `length_ms` is the sample's length when known (0 = a gun report's window).
	inline float Age_Weight(int64_t age_ms, int64_t length_ms = 0)
	{
		if (age_ms <= 0) {
			return(1.0f);
		}
		int64_t const window = std::max<int64_t>(FRESH_MS, length_ms / LENGTH_WINDOWS);
		float const t = (float)age_ms / (float)window;
		return(1.0f / (1.0f + t * t));
	}


	struct Copy
	{
		int64_t AgeMs = 0;
		float Level = 0.0f;		// Its audibility when it started.
	};


	enum class Verdict
	{
		Play,		// Room for it as it is.
		Steal,		// Room once the victim is faded out.
		Drop		// Every candidate is too new to cut.
	};


	struct Choice
	{
		Verdict What = Verdict::Play;
		int Victim = -1;		// Index into the copies when What is Steal.
	};


	// Decides whether a new copy of a sound may start when `count` copies of it are already playing. `limit` caps
	// the fresh copies (0 = no cap); TAIL_FACTOR times it caps all of them. The victim is the copy with the least
	// age-weighted level, so the oldest and quietest goes first.
	inline Choice Make_Room(Copy const * copies, int count, int limit)
	{
		Choice choice;
		if (limit <= 0 || copies == nullptr || count <= 0) {
			return(choice);
		}

		int fresh = 0;
		for (int i = 0; i < count; i++) {
			if (copies[i].AgeMs < FRESH_MS) fresh++;
		}
		bool const fresh_full = fresh >= limit;
		bool const all_full = count >= limit * TAIL_FACTOR;
		if (!fresh_full && !all_full) {
			return(choice);
		}

		float best = 0.0f;
		for (int i = 0; i < count; i++) {
			Copy const & c = copies[i];
			// At the fresh cap only a fresh copy frees a fresh place.
			if (fresh_full && c.AgeMs >= FRESH_MS) continue;
			if (c.AgeMs < STEAL_MIN_MS) continue;
			float const score = c.Level * Age_Weight(c.AgeMs);
			if (choice.Victim < 0 || score < best || (score == best && c.AgeMs > copies[choice.Victim].AgeMs)) {
				best = score;
				choice.Victim = i;
			}
		}
		choice.What = (choice.Victim >= 0) ? Verdict::Steal : Verdict::Drop;
		return(choice);
	}


	// Level multiplier for one report from a uniform random number in [0, 1).
	inline float Level_Variation(float r01)
	{
		float const db = (std::clamp(r01, 0.0f, 1.0f) * 2.0f - 1.0f) * LEVEL_JITTER_DB;
		return(std::pow(10.0f, db / 20.0f));
	}


	// Start delay of one report, milliseconds, from a uniform random number in [0, 1).
	inline int Start_Delay_Ms(float r01)
	{
		return(std::clamp((int)(std::clamp(r01, 0.0f, 1.0f) * (float)(START_JITTER_MS + 1)), 0, START_JITTER_MS));
	}


	// The loudness ceiling of the effects bus for its [World] Budget, which was a ceiling on the plain sum of
	// levels: both agree when copies of a typical report reach it.
	inline float Loudness_Ceiling(float budget)
	{
		return(std::sqrt(std::max(budget, 0.0f) * TYPICAL_LEVEL));
	}


	// Adds one sound to a running sum of squares; the bus's loudness is the root of the sum. Copies of a report do
	// not play in step, so they add in power, not in amplitude.
	inline void Accumulate(float & sum_squares, float level, float weight)
	{
		float const a = std::max(level, 0.0f) * std::clamp(weight, 0.0f, 1.0f);
		sum_squares += a * a;
	}


	// What every sound on the bus is scaled by for this loudness: 1 below the ceiling, holding the whole group at
	// the ceiling above it.
	inline float Wanted_Scale(float loudness, float ceiling)
	{
		return((loudness > ceiling && loudness > 0.0f) ? ceiling / loudness : 1.0f);
	}


	// One update's step of the bus scale toward the wanted one: quick down so a burst never clips, slow back up so
	// the group does not pump between shots.
	inline float Step_Scale(float now, float want)
	{
		float const rate = (want < now) ? 0.5f : 0.1f;
		return(now + (want - now) * rate);
	}
}
