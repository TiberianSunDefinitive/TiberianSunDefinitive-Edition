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

/// <summary>
/// Seats a room grows for AI players past the size it was made with (a Discord match room has two),
/// and gives back once a seat is free again, so the growth never leaves an open seat for a stranger.
/// </summary>
namespace CnCNetSeats
{

/// <summary>
/// A full room takes one more seat, up to the cap; the seat is counted as grown. True if the room grew.
/// </summary>
inline bool Grow(int & room_max, int & grown, int players, int cap)
{
	if (players < room_max || room_max >= cap) return(false);
	room_max++;
	grown++;
	return(true);
}


/// <summary>
/// After a seat is freed, the grown seats go back down to the room's own size or the players still in
/// it, whichever is more. True if the room's limit fell.
/// </summary>
inline bool Shrink(int & room_max, int & grown, int players)
{
	if (grown <= 0) return(false);
	int const own = room_max - grown;
	int const target = std::max(own, players);
	if (target >= room_max) return(false);
	grown -= room_max - target;
	room_max = target;
	return(true);
}

}
