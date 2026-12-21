/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Sea state: one smoothed 0 (calm) .. 1 (storm) value for the water's look, derived from the
// weather. Presentation only: nothing here is saved, hashed or read by the simulation, and no
// random numbers are used. The visual constants that turn the value into waves, foam and colour
// are in gputerrain.h GpuWaterLook (SEA_*); this header holds only the pure logic.

#pragma once

#include <algorithm>
#include <cmath>

namespace SeaState {

// How strongly each weather input raises the target (a full input gives this much).
constexpr float WIND_WEIGHT = 0.45f;		// The wind storm's gust level (IonStormClass::Render_Wind_Storm).
constexpr float RAIN_WEIGHT = 0.55f;	// Falling rain: a downpour alone is a rough, not a stormy, sea.
constexpr float ION_WEIGHT = 0.9f;		// An ion storm at full strength.
constexpr float DUST_WEIGHT = 0.5f;		// A dust storm is wind that the wind storm gives way to.

// Easing, in game frames (15 per second): the sea builds over about 6 s and settles over about 10 s.
constexpr float RISE_FRAMES = 90.0f;
constexpr float FALL_FRAMES = 150.0f;
constexpr float JUMP_FRAMES = 120.0f;	// A clock jump of this many frames or more (or backwards) restarts at the target.

// The wave clock runs this much faster at full sea state (extra clock frames per frame).
constexpr float TIME_GAIN = 0.38f;
constexpr float TIME_WRAP = 1000000.0f;	// Extra clock wraps here, as the water clock itself does.

struct Inputs
{
	float Wind = 0.0f;		// 0..1
	float Rain = 0.0f;		// Falling rain 0..1.
	float Ion = 0.0f;		// Ion storm strength 0..1.
	float Dust = 0.0f;		// Dust storm strength 0..1.
};

struct Easer
{
	float Level = 0.0f;		// The eased sea state 0..1.
	float Offset = 0.0f;	// Extra wave clock accumulated while the sea ran faster than calm.
	float Clock = -1.0f;	// The clock of the last step; negative before the first.
};

inline float Clamp01(float v)
{
	return std::clamp(v, 0.0f, 1.0f);
}

/// The sea state the weather asks for: the inputs combine as independent chances of a rough sea.
inline float Target(Inputs const & in)
{
	float const calm = (1.0f - Clamp01(in.Wind) * WIND_WEIGHT) * (1.0f - Clamp01(in.Rain) * RAIN_WEIGHT)
		* (1.0f - Clamp01(in.Ion) * ION_WEIGHT) * (1.0f - Clamp01(in.Dust) * DUST_WEIGHT);
	return Clamp01(1.0f - calm);
}

/// Moves the eased level toward target over the clock (game frames, still while paused). Returns the level.
inline float Step(Easer & e, float target, float clock)
{
	target = Clamp01(target);
	float dt = 0.0f;
	bool restart = false;
	if (e.Clock < 0.0f) {
		restart = true;
	} else if (clock >= e.Clock) {
		dt = clock - e.Clock;
		restart = dt >= JUMP_FRAMES;
	} else {
		restart = (e.Clock - clock) >= 0.5f * JUMP_FRAMES;
	}
	e.Clock = clock;
	if (restart) {
		e.Level = target;
		return e.Level;
	}
	float const tau = (target > e.Level) ? RISE_FRAMES : FALL_FRAMES;
	e.Level += (target - e.Level) * (1.0f - std::exp(-dt / tau));
	if (target <= 0.0f && e.Level < 0.002f) {
		e.Level = 0.0f;
	}
	e.Offset = std::fmod(e.Offset + dt * TIME_GAIN * e.Level, TIME_WRAP);
	return e.Level;
}

/// Share of the sea state a pixel gets by the size of the water body round it: body is the largest
/// shore distance within reach (cells), open water 1, rivers and ponds river_share.
inline float Local(float level, float body, float fetch_lo, float fetch_hi, float river_share)
{
	float const u = std::clamp((body - fetch_lo) / std::max(fetch_hi - fetch_lo, 0.0001f), 0.0f, 1.0f);
	float const s = u * u * (3.0f - 2.0f * u);
	return level * (river_share + (1.0f - river_share) * s);
}

}	// namespace SeaState
