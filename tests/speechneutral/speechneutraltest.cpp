/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The choice between CABAL's stock defeat and resignation lines, which name "Player 1", and the
// neutral recordings that replace them when their files are present.

#include "speechneutral.h"

#include <cstdio>
#include <cstring>


namespace {

using namespace SpeechNeutralLogic;

int Failures = 0;


void Check(bool condition, char const * what)
{
	std::printf("%-72s %s\n", what, condition ? "ok" : "FAILED");
	if (!condition) {
		Failures++;
	}
}


bool Same(char const * a, char const * b)
{
	return(a != nullptr && b != nullptr && std::strcmp(a, b) == 0);
}


void Test_Cabal_Defeat_And_Resign(void)
{
	Check(Use_Neutral(VOX_PLAYER_WAS_DEFEATED, true, true, true), "CABAL defeat plays the neutral line when its file is present");
	Check(Use_Neutral(VOX_PLAYER_HAS_RESIGNED, true, true, true), "CABAL resignation plays the neutral line when its file is present");
	Check(!Use_Neutral(VOX_PLAYER_WAS_DEFEATED, true, true, false), "CABAL defeat keeps the stock line without the file");
	Check(!Use_Neutral(VOX_PLAYER_HAS_RESIGNED, true, true, false), "CABAL resignation keeps the stock line without the file");
	Check(!Use_Neutral(VOX_PLAYER_WAS_DEFEATED, true, false, true), "new announcer lines off keeps the stock defeat line");
	Check(!Use_Neutral(VOX_PLAYER_HAS_RESIGNED, true, false, true), "new announcer lines off keeps the stock resignation line");
}


void Test_Eva_Keeps_Stock(void)
{
	// EVA's stock takes already say "Player was defeated" and "Player has resigned".
	Check(!Use_Neutral(VOX_PLAYER_WAS_DEFEATED, false, true, true), "EVA defeat always plays the stock line");
	Check(!Use_Neutral(VOX_PLAYER_HAS_RESIGNED, false, true, true), "EVA resignation always plays the stock line");
	Check(Name_For(VOX_PLAYER_WAS_DEFEATED, false) == nullptr, "EVA has no neutral defeat file name");
	Check(Name_For(VOX_PLAYER_HAS_RESIGNED, false) == nullptr, "EVA has no neutral resignation file name");
}


void Test_Other_Lines_Untouched(void)
{
	VoxType const others[] = {VOX_YOU_HAVE_RESIGNED, VOX_YOU_HAVE_LOST, VOX_YOU_ARE_VICTORIOUS, VOX_NONE, VOX_KOTH_DEFEAT};
	for (VoxType const voice : others) {
		Check(!Use_Neutral(voice, true, true, true) && !Use_Neutral(voice, false, true, true), "a line without a neutral recording is never replaced");
	}
}


void Test_File_Names(void)
{
	Check(Same(Name_For(VOX_PLAYER_WAS_DEFEATED, true), "VOX_PLAYER_WAS_DEFEATED"), "CABAL defeat file is Speech\\CABAL\\VOX_PLAYER_WAS_DEFEATED.wav");
	Check(Same(Name_For(VOX_PLAYER_HAS_RESIGNED, true), "VOX_PLAYER_HAS_RESIGNED"), "CABAL resignation file is Speech\\CABAL\\VOX_PLAYER_HAS_RESIGNED.wav");
	Check(sizeof(LINES) / sizeof(LINES[0]) == 2, "exactly the two CABAL lines are replaceable");
}

}


int main(void)
{
	Test_Cabal_Defeat_And_Resign();
	Test_Eva_Keeps_Stock();
	Test_Other_Lines_Untouched();
	Test_File_Names();

	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
