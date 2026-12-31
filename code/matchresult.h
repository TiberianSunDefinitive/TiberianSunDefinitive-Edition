/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Who won a multiplayer or skirmish match, read from the houses that are still standing, and
// how the end of it is told to the local seat. Nothing here writes game state or draws a
// random number; a spectator is never given a victory or a defeat of its own.

#pragma once

#include "vox.hh"

#include <string>
#include <vector>

struct MatchResultType
{
	bool Observer = false;				// The local seat watches; it has no verdict.
	bool LocalWon = false;				// A playing seat that is still undefeated.
	std::vector<int> Winners;			// Heap IDs of the undefeated playing houses, in house order.
	std::string Headline;				// "Player wins", "Player and Bob win", "The horde wins" or "Draw".
};

/// Reads the result from the houses as they stand now.
void Match_Result(MatchResultType & result);

/// Tells the local seat how the match ended: an observer gets a banner naming the winners,
/// a winning player the victory banner and line. Safe to call more than once for one ending. A
/// player whose own fall ended the match keeps the banner of the defeat.
void Match_Announce_End(bool local_fell);

/// The line the local seat hears for its own win or loss: the King of the Hill line when the hill
/// was won by holding it, else VOX_YOU_ARE_VICTORIOUS or VOX_YOU_HAVE_LOST. The choice holds for the
/// ending, so a second call cannot swap the new line for the original in the queue.
VoxType Match_End_Voice(bool won);
