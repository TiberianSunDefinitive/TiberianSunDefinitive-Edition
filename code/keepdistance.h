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

/*
 * How fast a vehicle may go behind another one that goes the same way (FootClass::Speed_Behind). A cell is free to the next in line as soon
 * as the one in it sets out, so a faster vehicle would run up to the tail of a slower one, stop, and do it again in every cell. It takes on
 * the speed of the one ahead instead, a little more than a step of its route behind it.
 *
 * It never comes to a stand by this alone: it has booked the cell it is on its way to, and must get there.
 *
 * Lengths are leptons, speeds leptons a tick. Whole numbers and divisions only: every machine in a network game must come to the same speed.
 */
namespace KeepDistance
{

inline constexpr int SLACK = 96;		// More than a step between them: the next cell is free when it gets there, and most hulls are about a cell long.
inline constexpr int CLOSES_IN = 12;	// Ticks over which it makes up distance.
inline constexpr int DROPS_IN = 6;		// Ticks over which it gives it up.
inline constexpr int STOPS_IN = 8;		// The same behind one that stands.
inline constexpr int CREEP = 2;
inline constexpr int LEAST_STEP = 3;	// For mechs and hovercraft: their steps are rounded down, one lepton a tick would be none.


// gap is from middle to middle, step the length of its own step, ahead the speed of the one ahead away from it.
constexpr int Allowed(int gap, int step, int ahead)
{
	if (ahead <= 0) {
		return(std::max(CREEP, (gap - step) / STOPS_IN));
	}
	int const over = gap - step - SLACK;
	return(std::max({ 1, (ahead + 1) / 2, ahead + over / (over > 0 ? CLOSES_IN : DROPS_IN) }));
}


// Is it worth going round the one ahead? By their top speeds: a group that sets out together stays together.
constexpr bool Is_Faster(int own, int ahead)
{
	return(own * 8 > ahead * 9);
}


// It brakes, it does not stop dead: at most a fifth of the speed it had in the last tick. speed is what it would go now.
constexpr int Brake(int before, int speed, int allowed)
{
	return(std::min(speed, std::max(allowed, before - std::max(1, before / 5))));
}

}
