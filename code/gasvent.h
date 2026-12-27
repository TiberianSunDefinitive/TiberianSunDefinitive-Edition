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
 * Ground vents that let off a puff of Tiberium gas now and then: terrain types with GasVent=yes, tuned by [GasVents] in the theatre's control
 * file or in a map. A soldier without protection loses a little strength in a puff and never all of it. When a vent puffs is a pure function of
 * the frame number and its cell, in whole numbers. Nothing is saved and no random number is drawn, so every machine and every loaded game
 * agrees, and the picture (gasfx.cpp) shows the very puffs that hurt (gasvents.cpp, tests/gasvent).
 */
namespace GasVent {

inline constexpr int FRAMES_PER_SECOND = 15;				// TICKS_PER_SECOND.
inline constexpr int PUFF_FRAMES = 4 * FRAMES_PER_SECOND;	// How long a puff hurts,
inline constexpr int FIRST_HIT = FRAMES_PER_SECOND / 2;		// once a second, the first time when the gas has come out.
inline constexpr int LEVEL_HALF = 52;						// Half a height level in leptons.


struct Settings
{
	int Damage = 0;		// Strength a soldier loses each second of a puff; 0 turns the vents off.
	int Rate = 45;		// Seconds from one puff of a vent to the next, on average.
	int Reach = 307;	// Leptons round the middle of the vent's cell.
	int Floor = 30;		// Percent of its strength a soldier always keeps.
};


// A puff has to be over before the next one can begin, which the lowest rate sees to.
constexpr Settings Sanitize(Settings s)
{
	s.Damage = std::clamp(s.Damage, 0, 1000);
	s.Rate = std::clamp(s.Rate, 10, 3600);
	s.Reach = std::clamp(s.Reach, 0, 5 * 256);
	s.Floor = std::clamp(s.Floor, 1, 100);
	return(s);
}


constexpr uint32_t Mix(uint32_t h)
{
	h ^= h >> 16;
	h *= 0x7FEB352Du;
	h ^= h >> 15;
	h *= 0x846CA68Bu;
	h ^= h >> 16;
	return(h);
}


/*
 * Frames since the vent in this cell began its latest puff, below 0 before the first one of a stretch. Every stretch of Rate seconds holds one
 * puff, which begins somewhere in its first half: from one to the next it takes 0.5 to 1.5 times Rate.
 */
constexpr int Since_Puff(int frame, int cell_x, int cell_y, int rate)
{
	uint32_t const place = Mix(uint32_t(cell_x) * 73856093u ^ uint32_t(cell_y) * 19349663u);
	int64_t const stretch = int64_t(rate) * FRAMES_PER_SECOND;
	int64_t const now = int64_t(frame) + int64_t(place % uint32_t(stretch));
	uint32_t const turn = uint32_t(now / stretch);
	int64_t const begin = int64_t(Mix(place ^ turn * 0x9E3779B1u) % uint32_t(stretch / 2 + 1));
	int64_t const since = now % stretch - begin;
	return(since >= 0 ? int(since) : -1);
}


/// Is this one of the moments at which a puff hurts, so many frames after it began?
constexpr bool Is_Hit(int since)
{
	return(since >= 0 && since < PUFF_FRAMES && since % FRAMES_PER_SECOND == FIRST_HIT);
}


/// Does the gas reach a point so many leptons from the vent? It stays on the vent's own level: nobody on a bridge over it, up a slope or in the air breathes it.
constexpr bool Is_In_Reach(int dx, int dy, int dz, int reach)
{
	return(dz > -LEVEL_HALF && dz < LEVEL_HALF && int64_t(dx) * dx + int64_t(dy) * dy <= int64_t(reach) * reach);
}


struct Breather
{
	bool IsInfantry = false;
	bool IsCyborg = false;
	bool IsTiberiumSafe = false;	// Tiberium cannot hurt it, or heals it.
	bool IsAnimal = false;			// Lives here.
};


constexpr bool Is_Hurt(Breather const & who)
{
	return(who.IsInfantry && !who.IsCyborg && !who.IsTiberiumSafe && !who.IsAnimal);
}


/// Strength one hit takes: never below the share every soldier keeps.
constexpr int Loss(int strength, int max_strength, Settings const & s)
{
	int const kept = int((int64_t(max_strength) * s.Floor + 99) / 100);
	return(std::clamp(strength - kept, 0, s.Damage));
}

}
