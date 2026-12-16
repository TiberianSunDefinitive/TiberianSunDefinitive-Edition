/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

// The body motion of a cliff leap as drawn (leapfx.cpp): curves over game ticks, presentation only. Free of engine
// types so that tests/leapfxmath can check them.

#include <algorithm>
#include <cmath>

namespace LeapFXMath
{
	struct Body
	{
		float Pitch = 0.0f;		// Radians, nose up.
		float Roll = 0.0f;		// Radians.
		float Lift = 0.0f;		// Screen pixels the body stands above its shadow.
		float Height = 1.0f;	// Height of a sprite body about its feet, 1 = the art.
	};

	constexpr float CRASH_TICKS = 18.0f;		// The bump after a drop has died away by then.
	constexpr float CRASH_PITCH = 0.34f;
	constexpr float CRASH_ROLL = 0.10f;
	constexpr float CRASH_HOP_PX = 5.0f;
	constexpr float CRASH_HOP2_PX = 1.6f;
	constexpr float RUNUP_PITCH = 0.07f;		// The nose lifts this far as the run-up gathers speed.

	constexpr float SPRING_TICKS = 14.0f;		// The give of the legs after a landing.
	constexpr float CROUCH = 0.09f;				// Height lost gathering for the leap.
	constexpr float STRETCH = 0.03f;			// Height gained as the legs push off.
	constexpr float GIVE = 0.19f;				// Landing give before damping; the body loses about a tenth of its height.
	constexpr float PUSH_SHARE = 0.45f;			// Share of the flight the legs stay extended.


	inline float Smooth(float x)
	{
		x = std::clamp(x, 0.0f, 1.0f);
		return(x * x * (3.0f - 2.0f * x));
	}


	inline float Hop(float t, float start, float length)
	{
		float const x = (t - start) / length;
		return(x <= 0.0f || x >= 1.0f ? 0.0f : 4.0f * x * (1.0f - x));
	}


	// How hard a landing is, from the height fallen: 0.5 for a short hop, 1 for a four-level cliff, 1.25 at most.
	inline float Power(int fall_leptons, int level_leptons)
	{
		return(std::clamp((float)fall_leptons / (4.0f * (float)std::max(level_leptons, 1)), 0.5f, 1.25f));
	}


	// How much of a cliff's shade on the ground below reaches a leaper t ticks into its leap: the shade where it stood is
	// gone by take-off (a run-up ends at the cell's edge), the shade where it lands comes in over the last of the fall.
	inline float Ground_Shade(float t, int lead, int air)
	{
		float const ground = 1.0f - Smooth(t / (float)std::max(lead, 1));
		return(std::max(ground, Smooth(((t - (float)lead) / (float)std::max(air, 1) - 0.7f) / 0.3f)));
	}


	// The run-up before a drop: t ticks into lead.
	inline Body Run_Up(float t, int lead)
	{
		Body body;
		body.Pitch = (lead > 0) ? RUNUP_PITCH * Smooth(t / (float)lead) : 0.0f;
		return(body);
	}


	// t ticks after a drop hit the ground: the nose digs in, the body bounces off and settles. side is -1 or 1.
	inline Body Crash(float t, float power, float side)
	{
		Body body;
		if (t < 0.0f || t >= CRASH_TICKS) {
			return(body);
		}
		float const fade = 1.0f - Smooth(t / CRASH_TICKS);
		body.Pitch = -CRASH_PITCH * power * std::exp(-t / 4.5f) * std::cos(t * 0.75f) * fade;
		body.Roll = side * CRASH_ROLL * power * std::exp(-t / 5.0f) * std::sin(t * 0.9f) * fade;
		body.Lift = power * (CRASH_HOP_PX * Hop(t, 0.5f, 6.5f) + CRASH_HOP2_PX * Hop(t, 7.0f, 4.0f));
		return(body);
	}


	// t ticks into a spring leap: crouch over lead, then a short stretch as it leaves the ground.
	inline Body Spring_Flight(float t, int lead)
	{
		Body body;
		if (t <= 0.0f) {
			return(body);
		}
		float const crouch = (float)std::max(lead, 1);
		if (t < crouch) {
			body.Height = 1.0f - CROUCH * Smooth(t / (crouch * 0.8f));
		} else {
			float const since = t - crouch;
			float const release = Smooth(since / 2.0f);
			body.Height = 1.0f - CROUCH * (1.0f - release) + STRETCH * release * (1.0f - Smooth((since - 2.0f) / 6.0f));
		}
		return(body);
	}


	// t ticks after a spring landing: the legs give, push back a little past rest and settle.
	inline Body Spring_Land(float t, float power)
	{
		Body body;
		if (t < 0.0f || t >= SPRING_TICKS) {
			return(body);
		}
		float const fade = 1.0f - Smooth(t / SPRING_TICKS);
		body.Height = 1.0f - GIVE * power * std::sin(t * 0.55f) * std::exp(-t / 4.0f) * fade;
		return(body);
	}
}
