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

/*
 * The endless round of a plant that lives: terrain types with LivingRound=<seconds> show their body frames one after the other, each
 * blended into the next, on the clock of the picture (RenderInterp::Game_Seconds). Where in the round a plant is and how long its round
 * takes hang on its cell alone, so neighbours never beat together. Pure picture: the simulation neither reads nor saves any of this
 * (terrain.cpp, tests/livinground).
 */
namespace LivingRound {

inline constexpr double VARY = 0.12;			// The most by which a round is longer or shorter than the rules say.
inline constexpr double LEAST_SECONDS = 0.5;
inline constexpr double MOST_SECONDS = 600.0;


struct Moment
{
	int Frame = 0;
	int Next = 0;			// The one it turns into,
	float Share = 0.0f;		// and how far it has, 0 .. 1.
};


constexpr double Seconds_Of(double rules)
{
	return(rules > 0.0 ? std::clamp(rules, LEAST_SECONDS, MOST_SECONDS) : 0.0);
}


inline double Part(double value)
{
	return(value - std::floor(value));
}


// Where in its round a plant is when the clock starts, 0 .. 1. Cells side by side lie at least a sixth of a round apart.
inline double Start_Of(int cell_x, int cell_y)
{
	return(Part(cell_x * 0.41421356 + cell_y * 0.23606798));
}


inline double Period_Of(double seconds, int cell_x, int cell_y)
{
	std::uint32_t bits = ((std::uint32_t)cell_x * 0x9E3779B1u) ^ ((std::uint32_t)cell_y * 0x85EBCA77u);
	bits = (bits ^ (bits >> 15)) * 0x2C1B3C6Du;
	bits = (bits ^ (bits >> 12)) * 0x297A2D39u;
	bits ^= bits >> 15;
	return(seconds * (1.0 + VARY * ((bits % 2001) / 1000.0 - 1.0)));
}


// What a plant of so many body frames shows at a moment of the clock.
inline Moment At(double clock, double seconds, int frames, int cell_x, int cell_y)
{
	Moment moment;
	if (frames < 2 || seconds <= 0.0) {
		return(moment);
	}
	double const place = Part(clock / Period_Of(seconds, cell_x, cell_y) + Start_Of(cell_x, cell_y)) * frames;
	moment.Frame = std::clamp((int)place, 0, frames - 1);
	moment.Next = (moment.Frame + 1) % frames;
	moment.Share = (float)std::clamp(place - moment.Frame, 0.0, 1.0);
	return(moment);
}

}
