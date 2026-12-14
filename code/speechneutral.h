/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include "vox.hh"

// Loose recordings that replace a stock announcer line whose recording names one player number.
namespace SpeechNeutralLogic {

struct NeutralLine {
	VoxType Voice;
	bool Cabal;
	char const * Name;
};

// CABAL's stock takes say "Player 1 was defeated" and "Player One has resigned"; EVA's name nobody.
inline constexpr NeutralLine LINES[] = {
	{VOX_PLAYER_WAS_DEFEATED, true, "VOX_PLAYER_WAS_DEFEATED"},
	{VOX_PLAYER_HAS_RESIGNED, true, "VOX_PLAYER_HAS_RESIGNED"},
};


/// <summary>
/// Fetches the file stem of the neutral recording for a line in one voice.
/// </summary>
/// <returns>Returns with the stem (Speech\&lt;voice&gt;\&lt;stem&gt;.wav), or nullptr when the line has none in that voice.</returns>
inline char const * Name_For(VoxType voice, bool cabal)
{
	for (NeutralLine const & line : LINES) {
		if (line.Voice == voice && line.Cabal == cabal) {
			return(line.Name);
		}
	}
	return(nullptr);
}


/// <summary>
/// Does the neutral recording play in place of the stock one? It needs a neutral line for the
/// mounted voice, the new announcer lines option on and the file present; otherwise the stock line plays.
/// </summary>
inline bool Use_Neutral(VoxType voice, bool cabal, bool new_lines_on, bool file_present)
{
	return(new_lines_on && file_present && Name_For(voice, cabal) != nullptr);
}

}
