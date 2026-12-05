/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#ifndef RAINDOUSE_H
#define RAINDOUSE_H

/*
 * Rain against fire (simulation). rain is the weather director's falling rain, 0..1024
 * (IonStormClass::Sim_Rain_Level: a pure function of the game frame, the weather seed and the
 * scenario's [Weather] options, the same on every peer). In proportion to it a burning animation
 * burns through its loops faster, does less damage, and a burning tree sets fewer of its neighbours
 * alight. Integer only; the one draw is a hash of synchronised values, never the game's random numbers.
 */

#include <algorithm>
#include <cstdint>

namespace RainDouse
{

// Extra loops burned for each loop at full rain, percent: a fire lasts a seventh as long, so a downpour puts a
// burning tree out (about 1.5 minutes instead of 10) before it burns down, while light rain only shortens it.
inline constexpr int SHORTEN_PERCENT = 600;
inline constexpr int DAMAGE_CUT_PERCENT = 50;	// Share of a fire's damage full rain takes away.
inline constexpr int SPREAD_CUT_PERCENT = 75;	// Share of a burning tree's chance to light a neighbour full rain takes away.


inline uint32_t Hash(uint32_t a, uint32_t b)
{
	uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
	h ^= h >> 15;
	h *= 0x2C1B3C6Du;
	h ^= h >> 12;
	h *= 0x297A2D39u;
	h ^= h >> 15;
	return h;
}


/// <summary>
/// Loops a fire animation loses on top of the one it just finished: rain x SHORTEN_PERCENT, the
/// fraction settled by a hash of the animation's id and the frame.
/// </summary>
inline int Extra_Loops(int rain, uint32_t id, uint32_t frame)
{
	int const q = std::clamp(rain, 0, 1024) * SHORTEN_PERCENT / 100;	// 1/1024 loops.
	int extra = q / 1024;
	if (static_cast<int>(Hash(id, frame) & 1023u) < q % 1024) {
		extra++;
	}
	return extra;
}


/// <summary>
/// What is left of a fire's damage (or of a tree's chance to spread its fire), 1/1024 units.
/// </summary>
inline int Damage_Scale(int rain)
{
	return 1024 - std::clamp(rain, 0, 1024) * DAMAGE_CUT_PERCENT / 100;
}


inline int Spread_Scale(int rain)
{
	return 1024 - std::clamp(rain, 0, 1024) * SPREAD_CUT_PERCENT / 100;
}

}

#endif
