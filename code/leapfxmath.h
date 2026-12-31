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

#include "cliffleap.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace LeapFXMath
{
	struct Body
	{
		float Pitch = 0.0f;		// Radians, nose up.
		float Roll = 0.0f;		// Radians.
		float Lift = 0.0f;		// Screen pixels the body stands above its shadow.
		float Height = 1.0f;	// Height of a sprite body about its feet, 1 = the art.
	};

	constexpr float CRASH_TICKS = 18.0f;		// The bump after a drop has died away by then,
	constexpr float CRASH_MS = 600.0f;			// and in no less real time than this.
	constexpr float CRASH_PITCH = 0.34f;
	constexpr float CRASH_ROLL = 0.10f;
	constexpr float CRASH_HOP_PX = 5.0f;
	constexpr float CRASH_HOP2_PX = 1.6f;
	constexpr float RUNUP_PITCH = 0.07f;		// The nose lifts this far as the run-up gathers speed.
	constexpr float TILT_TICKS = 2.5f;			// A hull goes over from the run-up into the fall, and slaps from the fall into the bump, in this time.

	constexpr float SPRING_TICKS = 14.0f;		// The give of the legs after a landing.
	constexpr float CROUCH = 0.09f;				// Height lost gathering for the leap.
	constexpr float STRETCH = 0.03f;			// Height gained as the legs push off.
	constexpr float GIVE = 0.19f;				// Landing give before damping; the body loses about a tenth of its height.
	constexpr float PUSH_SHARE = 0.45f;			// Share of the flight the legs stay extended.

	constexpr float LEGS_READY = 0.8f;			// Share of the lead by which a machine with legs is all the way down.
	constexpr float LEGS_TICKS = 2.5f;			// Its feet leave the ground, and find it again, in this time.
	constexpr float LEGS_GIVE = 0.6f;			// Share of its crouch the legs give by at a landing of power 1.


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


	// How far the way of a leap points up at a tick of it, radians.
	inline float Way_Pitch(CliffLeap::Flight const & flight, CliffLeap::Point const & from, CliffLeap::Point const & to, int tick)
	{
		CliffLeap::Point const before = CliffLeap::Position(flight, from, to, tick - 1);
		CliffLeap::Point const after = CliffLeap::Position(flight, from, to, tick + 1);
		int const dx = std::abs(after.X - before.X);
		int const dy = std::abs(after.Y - before.Y);
		int const run = std::max(std::max(dx, dy) + std::min(dx, dy) / 2, 1);
		return(std::clamp(std::atan2((float)(after.Z - before.Z), (float)run), -0.6f, 0.6f));
	}


	// The pitch of a hull t ticks into a leap: on the ground its body's own, in the air that of its way.
	inline float Hull_Pitch(float own, float t, CliffLeap::Flight const & flight, CliffLeap::Point const & from, CliffLeap::Point const & to)
	{
		float const lead = (float)flight.Lead;
		float const land = (float)flight.Ticks();
		float const share = std::min(Smooth((t - lead) / TILT_TICKS), 1.0f - std::clamp((t - land) / TILT_TICKS, 0.0f, 1.0f));
		if (share <= 0.0f) {
			return(own);
		}
		// At its first and its last tick half of the way lies on the ground.
		float const at = std::clamp(t, lead + 1.0f, std::max(land - 1.0f, lead + 1.0f));
		int const tick = (int)at;
		float way = Way_Pitch(flight, from, to, tick);
		if (at > (float)tick) {
			way += (Way_Pitch(flight, from, to, tick + 1) - way) * (at - (float)tick);
		}
		return(own + (way - own) * share);
	}


	// How far a hull is raised that comes down with its nose first, so that it stands on it instead of driving it into the ground: its middle is
	// height over the ground, its front wheels are front ahead of that. All in one unit.
	inline float Nose_Rise(float pitch, float height, float front)
	{
		return(std::max(front * std::sin(-pitch) - height, 0.0f));
	}


	// How fast the bump after a drop goes on once the hull has slapped down, 1 = with the ticks, for ticks of tick_ms (0 = not known).
	inline float Crash_Pace(float tick_ms)
	{
		float const rest = CRASH_MS - TILT_TICKS * tick_ms;
		float const ticks = CRASH_TICKS - TILT_TICKS;
		return((tick_ms <= 0.0f || ticks * tick_ms >= rest) ? 1.0f : ticks * tick_ms / rest);
	}


	// Where in the bump it is t ticks after it hit the ground.
	inline float Crash_Time(float t, float pace)
	{
		return(t <= TILT_TICKS ? t : TILT_TICKS + (t - TILT_TICKS) * pace);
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


	// How a machine whose legs move by themselves (a 3D model, vehicle3d.h) stands or hangs in its leap.
	struct Legs
	{
		float Crouch = 0.0f;	// 0 .. 1
		float Air = 0.0f;		// 0 = the feet are on the ground, 1 = they hang from the body.
		float Leap = 0.5f;		// 0 .. 1 of the flight behind it.
		bool Flies = false;		// It is off the ground.
	};


	// t ticks into a spring leap: down between the planted feet over lead, then off and through the air.
	inline Legs Spring_Legs(float t, int lead, int air)
	{
		Legs legs;
		float const since = t - (float)lead;
		if (since < 0.0f) {
			legs.Crouch = std::clamp(t / (LEGS_READY * (float)lead), 0.0f, 1.0f);
			return(legs);
		}
		legs.Flies = true;
		legs.Air = std::min(since / LEGS_TICKS, 1.0f);
		legs.Crouch = (lead > 0) ? 1.0f - legs.Air : 0.0f;
		legs.Leap = std::min(since / (float)std::max(air, 1), 1.0f);
		return(legs);
	}


	// t ticks after a spring landing: the feet take the ground, the legs give and stretch again.
	inline Legs Spring_Legs_Land(float t, float power)
	{
		Legs legs;
		if (t < 0.0f || t >= SPRING_TICKS) {
			return(legs);
		}
		legs.Air = 1.0f - std::min(t / LEGS_TICKS, 1.0f);
		legs.Leap = 1.0f;
		legs.Crouch = LEGS_GIVE * power * Smooth(t / LEGS_TICKS) * (1.0f - Smooth((t - LEGS_TICKS) / (SPRING_TICKS - LEGS_TICKS)));
		return(legs);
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
