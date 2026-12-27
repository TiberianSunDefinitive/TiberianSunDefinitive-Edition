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


// Frame layout of a sprite vehicle with Habitat=: per facing the walk block, the standing loop, the attack and the hide
// block, then the death frames once. As many shadow frames follow. Free of game types.
namespace WildFrames {

constexpr int STAND_TICKS = 4;		// Game frames per picture of the standing loop.
constexpr int HIDE_TICKS = 4;		// Game frames per step into or out of the hide block.


inline constexpr int Start_Stand(int facings, int walk)
{
	return(facings * walk);
}


inline constexpr int Start_Firing(int facings, int walk, int stand)
{
	return(facings * (walk + stand));
}


inline constexpr int Start_Hide(int facings, int walk, int stand, int fire)
{
	return(facings * (walk + stand + fire));
}


inline constexpr int Start_Death(int facings, int walk, int stand, int fire, int hide)
{
	return(facings * (walk + stand + fire + hide));
}


/// The picture of the standing loop. `phase` keeps a pack from moving in step.
inline constexpr int Stand_Step(unsigned frame, unsigned phase, int stand)
{
	return(stand > 1 ? int((frame / STAND_TICKS + phase) % unsigned(stand)) : 0);
}


/// <summary>
/// The picture of an attack, first to last, from the countdown a vehicle runs while it fires (2 * frames - 1 to 0).
/// </summary>
inline constexpr int Fire_Step(int countdown, int fire)
{
	return(fire > 0 ? std::clamp(fire - 1 - countdown / 2, 0, fire - 1) : 0);
}


/// <summary>
/// One tick of going into or coming out of hiding.
/// </summary>
/// <param name="depth">0 is up; `hide` is hidden and shows the last picture of the block.</param>
inline constexpr int Next_Depth(int depth, bool to_hide, unsigned frame, int hide)
{
	if (hide <= 0) {
		return(0);
	}
	if (frame % HIDE_TICKS != 0) {
		return(std::clamp(depth, 0, hide));
	}
	return(std::clamp(depth + (to_hide ? 1 : -1), 0, hide));
}


/// The picture of the hide block for a depth above 0.
inline constexpr int Hide_Step(int depth, int hide)
{
	return(std::clamp(depth - 1, 0, std::max(hide - 1, 0)));
}

}
