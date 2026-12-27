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
#include <cstdint>


// How strongly an animal's own light shines (wildlight.h). For drawing only. Free of game types.
namespace WildGlow {

constexpr float LIFT = 0.35f;				// Share of the glow's colour a full emissive pixel gains in full darkness.

constexpr float ROD_IDLE = 0.35f;			// An open Ion Kite that has caught no lightning.
constexpr float ROD_FLASH = 1.5f;			// The moment it discharges.

constexpr float FLICKER_LOW = 0.45f;		// A Storm Cyst's light wanders between these two.
constexpr float FLICKER_HIGH = 1.0f;
constexpr float FLICKER_STEADY = 0.5f * (FLICKER_LOW + FLICKER_HIGH);


/// The darkness 0 .. 1 a glow answers to. `with_storm`: it also shows by day while an ion storm is on.
inline float Darkness(float night, float storm, bool with_storm)
{
	return(std::clamp(with_storm ? std::max(night, storm) : night, 0.0f, 1.0f));
}


/// The glow of a rod that has caught `strikes` of the `needed` bolts.
inline float Rod_Charge(int strikes, int needed)
{
	if (needed <= 0) {
		return(1.0f);
	}
	return(ROD_IDLE + (1.0f - ROD_IDLE) * float(std::clamp(strikes, 0, needed)) / float(needed));
}


/// <summary>
/// The glow of a rod, with the flash of its discharge.
/// </summary>
/// <param name="countdown">The vehicle's firing countdown, 2 * fire - 1 to 0; below 0 it is not firing.</param>
/// <param name="fire">Pictures of its attack.</param>
/// <param name="calm">Reduce flashes is on: no flash.</param>
inline float Rod_Factor(int strikes, int needed, int countdown, int fire, bool calm)
{
	float const charge = Rod_Charge(strikes, needed);
	if (calm || countdown < 0 || fire <= 0) {
		return(charge);
	}
	float const left = std::clamp(float(countdown) / float(std::max(2 * fire - 1, 1)), 0.0f, 1.0f);
	return(std::max(charge, charge + (ROD_FLASH - charge) * left * left));
}


inline float Hash01(std::uint32_t a, std::uint32_t b)
{
	std::uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA6Bu;
	h ^= h >> 15;
	h *= 0xC2B2AE35u;
	h ^= h >> 13;
	h *= 0x27D4EB2Fu;
	h ^= h >> 16;
	return(float(h & 0xFFFFFFu) / float(0xFFFFFFu));
}


/// Smooth noise 0 .. 1 with one new value each whole step of `at`.
inline float Noise(double at, std::uint32_t seed)
{
	double const step = std::floor(at);
	float const part = float(at - step);
	std::uint32_t const index = std::uint32_t(std::int64_t(step));
	float const low = Hash01(index, seed);
	return(low + (Hash01(index + 1u, seed) - low) * part * part * (3.0f - 2.0f * part));
}


/// <summary>
/// The irregular flicker of an animal charged by a storm. Every `id` has its own; it never repeats as a blink does.
/// </summary>
/// <param name="calm">Reduce flashes is on: the steady middle value.</param>
inline float Storm_Flicker(double seconds, std::uint32_t id, bool calm)
{
	if (calm) {
		return(FLICKER_STEADY);
	}
	float const slow = Noise(seconds * 0.83, id * 3u + 1u);
	float const middle = Noise(seconds * 2.9, id * 3u + 2u);
	float const fast = Noise(seconds * 7.7, id * 3u + 3u);
	float const mixed = 0.30f * slow + 0.40f * middle + 0.30f * fast;
	float const wide = std::clamp((mixed - 0.2f) / 0.6f, 0.0f, 1.0f);
	return(FLICKER_LOW + (FLICKER_HIGH - FLICKER_LOW) * wide);
}

}
