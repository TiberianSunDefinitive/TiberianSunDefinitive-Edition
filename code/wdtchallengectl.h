/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The tour challenge of the battle in play (wdtchallenge.h): named once the battle runs, judged when it is
// decided, shown on the score screen and handed to the tour record. Observation only: nothing here writes game
// state, draws a random number or sends anything, so a battle plays the same with or without a challenge.

#pragma once

#include "wdtchallenge.h"

#include <string>

// Can an aircraft be built at this tech level under the loaded rules? True when no rules are loaded.
bool WDT_Challenge_Aircraft_At(int tech);

// Once a game frame: names the battle's challenge on the message line a moment after the battle (or a load of
// it) starts.
void WDT_Challenge_Sample(void);

// A saved game has replaced the battle: its challenge is named again.
void WDT_Challenge_Match_Loaded(void);

// The battle is decided (won or lost) for the local player. Call after the match's achievements and before
// the score screen; only the first call of a battle counts.
void WDT_Challenge_Judge(bool won);

// The score screen's line for the battle just judged, in two parts: "Challenge met" or "Challenge missed", and
// "Win within 18 minutes (12:41)". False when the battle had no challenge or the game in play is no tour battle.
bool WDT_Challenge_Score_Note(std::string & head, std::string & rest);

// Does the battle in play carry a challenge? For the score screen to keep room for its line.
bool WDT_Challenge_In_Play(void);

// The tour slot whose challenge the battle just judged met, once; -1 when none.
int WDT_Challenge_Take_Met(void);

// Test only (HoloShotSet=w3300b): logs the battle's challenge and the facts it would be judged from if the battle
// were won now, without judging it or changing anything.
void WDT_Challenge_Probe(void);
