/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 ******************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <cstdint>

/// <summary>
/// The rules that keep the Tiberium lifeforms (floaters, fiends, visceroids) from being heard
/// all over the map: a sound is only made when its place is near the view, and a herd is held
/// to a few starts at a time. It knows nothing of the game: the caller gives it places in
/// leptons, pixels outside the view and the time in milliseconds. Presentation only.
/// </summary>
namespace LifeSound {

	/// How far outside the view, in pixels on either axis, a lifeform can be and still be heard.
	int const EARSHOT_PIXELS = 360;

	/// Shortest time between two starts of the same sound.
	uint32_t const SAME_GAP_MS = 700;

	/// Shortest time between two starts close to each other (one herd).
	uint32_t const HERD_GAP_MS = 1100;

	/// How close, in leptons, two places must be to count as one herd (six cells).
	int const HERD_RADIUS = 6 * 256;

	/// Most starts in one window, from anywhere.
	int const WINDOW_STARTS = 3;
	uint32_t const WINDOW_MS = 2000;

	/// Is a place this far outside the view (0 = on screen) near enough to be heard?
	inline bool Within_Earshot(float dx, float dy, int margin = EARSHOT_PIXELS)
	{
		return(dx <= (float)margin && dy <= (float)margin);
	}

	struct Start {
		int Sound = -1;				// -1: unused.
		int X = 0;
		int Y = 0;
		uint32_t At = 0;
	};

	struct Limiter {
		std::array<Start, 8> Recent;
		int Next = 0;
	};

	/// <summary>
	/// Decides whether a lifeform sound may start now, and records it if so. It is refused when
	/// the same sound started too recently, when another start within the herd radius was too
	/// recent, or when the window already holds its starts.
	/// </summary>
	inline bool Allow(Limiter & limiter, int sound, int x, int y, uint32_t now_ms)
	{
		int in_window = 0;
		for (Start const & s : limiter.Recent) {
			if (s.Sound < 0) continue;
			uint32_t const age = now_ms - s.At;
			if (age > WINDOW_MS) continue;
			in_window++;
			if (s.Sound == sound && age < SAME_GAP_MS) return(false);
			long long const dx = (long long)s.X - x;
			long long const dy = (long long)s.Y - y;
			if (age < HERD_GAP_MS && dx * dx + dy * dy <= (long long)HERD_RADIUS * HERD_RADIUS) return(false);
		}
		if (in_window >= WINDOW_STARTS) return(false);

		Start & slot = limiter.Recent[(size_t)limiter.Next];
		limiter.Next = (limiter.Next + 1) % (int)limiter.Recent.size();
		slot.Sound = sound;
		slot.X = x;
		slot.Y = y;
		slot.At = now_ms;
		return(true);
	}

	/// Lifeform one-shots play on the spatial effects bus (Bus 1), never the ambient bus (Bus 0).
	bool const LIFEFORM_BUS_AMBIENT = false;

	/// Single volume trim applied to lifeform one-shots (EffectsOther).
	inline float Lifeform_Trim(float effects_other)
	{
		return(std::clamp(effects_other, 0.0f, 1.0f));
	}

	inline void Reset(Limiter & limiter)
	{
		limiter = Limiter();
	}
}
