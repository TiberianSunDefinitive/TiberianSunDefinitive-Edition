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
#include <cmath>


/*
 * Shape of an aircraft's lingering contrail over its life (shaderfx.cpp Draw_Contrails). Ages are in simulation ticks,
 * lengths in leptons, widths in view pixels. Pure render logic; the simulation never reads it.
 */
namespace Contrail
{
	static constexpr float LIFE_TICKS = 210.0f;		// 14 seconds at the normal 15 ticks a second, less at faster game speeds.
	static constexpr float FORM_TICKS = 2.5f;		// The vapour condenses over this long, just behind the exhaust.
	static constexpr float HOLD = 0.12f;			// Share of the life before the fade starts.
	static constexpr float SPREAD_PX = 15.0f;		// Half width gained over a life ...
	static constexpr float STIR_SPREAD_PX = 5.0f;	// ... and by vapour an aircraft flew through.
	static constexpr float SPEED_MIN = 10.0f;		// Leptons per tick: no contrail below, full strength from SPEED_FULL.
	static constexpr float SPEED_FULL = 26.0f;
	static constexpr float STEP_MAX = 96.0f;		// Longest piece of a straight trail ...
	static constexpr float STEP_MIN = 40.0f;		// ... and shortest in a turn.
	static constexpr float TURN_COS = 0.9925f;		// A turn past about 7 degrees ends the piece.
	static constexpr float WANDER = 62.0f;			// Leptons the line meanders to each side by the end of its life.
	static constexpr float STIR_REACH = 190.0f;		// Leptons from an aircraft's path within which it stirs the vapour.
	static constexpr float STIR_PUSH = 15.0f;		// Leptons per tick given to vapour on that path ...
	static constexpr float STIR_DRAG = 0.90f;		// ... and the share of it left a tick later.

	inline float Smooth(float a, float b, float x)
	{
		float const t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
		return(t * t * (3.0f - 2.0f * t));
	}

	// Share of full strength at an age: forms, holds, then thins as it spreads, to nothing at LIFE_TICKS.
	inline float Fade(float age)
	{
		if (age <= 0.0f || age >= LIFE_TICKS) {
			return(0.0f);
		}
		float const u = age / LIFE_TICKS;
		float const left = std::min((1.0f - u) / (1.0f - HOLD), 1.0f);
		return(Smooth(0.0f, FORM_TICKS, age) * left * (1.0f - 0.35f * Smooth(0.0f, 0.5f, u)));
	}

	// Half width in pixels from the exhaust's own, with stir 0..1 (Stir).
	inline float Half_Width(float age, float exhaust, float stir)
	{
		float const u = std::clamp(age / LIFE_TICKS, 0.0f, 1.0f);
		return(exhaust + SPREAD_PX * std::pow(u, 0.75f) + STIR_SPREAD_PX * stir);
	}

	/*
	 * How far the vapour has meandered at 'dist' pixels along the trail: side in leptons to starboard, up in leptons. An
	 * aircraft's two trails (mirror +1 and -1) swing toward and away from each other, as a wake's pair of vortices does.
	 */
	inline void Wander(float dist, float age, float phase, float mirror, float & side, float & up)
	{
		float const grown = WANDER * Smooth(0.04f, 1.0f, age / LIFE_TICKS);
		float const slow = age * 0.006f;
		side = grown * (mirror * 0.62f * std::sin(dist * 0.041f + phase) + 0.38f * std::sin(dist * 0.093f + phase * 2.3f + slow));
		up = grown * (0.55f * std::sin(dist * 0.047f + phase * 1.7f - slow) + 0.25f * std::sin(dist * 0.117f + phase * 3.1f));
	}

	// Share of the vapour that has left the line as loose puffs: by age, or at once where an aircraft tore it.
	inline float Loose(float age, float stir)
	{
		return(std::max(Smooth(0.22f, 0.68f, age / LIFE_TICKS), Smooth(0.08f, 0.45f, stir)));
	}

	struct Push
	{
		float X = 0.0f, Y = 0.0f, Z = 0.0f;		// Leptons per tick.
		float Stir = 0.0f;						// 0..1, how torn it is.
	};

	// What an aircraft flying from (fx, fy, fz) to (tx, ty, tz) does to vapour at (px, py, pz): dragged along, thrown aside, torn.
	inline Push Stir(float fx, float fy, float fz, float tx, float ty, float tz, float px, float py, float pz)
	{
		Push out;
		float const dx = tx - fx, dy = ty - fy, dz = tz - fz;
		float const len2 = dx * dx + dy * dy + dz * dz;
		if (len2 < 1.0f) {
			return(out);
		}
		float const at = std::clamp(((px - fx) * dx + (py - fy) * dy + (pz - fz) * dz) / len2, 0.0f, 1.0f);
		float const ox = px - (fx + dx * at), oy = py - (fy + dy * at), oz = pz - (fz + dz * at);
		float const off = std::sqrt(ox * ox + oy * oy + oz * oz);
		if (off >= STIR_REACH) {
			return(out);
		}
		float const near_k = 1.0f - off / STIR_REACH;
		float const k = near_k * near_k * (3.0f - 2.0f * near_k);
		float const len = std::sqrt(len2);
		float const away = 0.8f * STIR_PUSH * k / std::max(off, 20.0f);
		out.X = STIR_PUSH * k * dx / len + ox * away;
		out.Y = STIR_PUSH * k * dy / len + oy * away;
		out.Z = STIR_PUSH * k * dz / len + oz * away - 0.35f * STIR_PUSH * k;	// The downwash.
		out.Stir = k;
		return(out);
	}

	inline float Speed_Strength(float speed)
	{
		return(Smooth(SPEED_MIN, SPEED_FULL, speed));
	}

	// True when a trail needs a new point: (dx, dy, dz) is the way flown since the last one, (px, py) the piece before it.
	inline bool Needs_Point(float dx, float dy, float dz, float px, float py)
	{
		float const flat = std::sqrt(dx * dx + dy * dy);
		if (flat * flat + dz * dz >= STEP_MAX * STEP_MAX) {
			return(true);
		}
		float const before = std::sqrt(px * px + py * py);
		if (flat < STEP_MIN || before < 1.0f) {
			return(false);
		}
		return((dx * px + dy * py) < TURN_COS * flat * before);
	}
}
