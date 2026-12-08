/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 skirmish setup and options screens. They replace the owner-draw dialogs whenever the
// vector shell is in use, and fill in the session and options exactly as those dialogs did.

#pragma once

// Returns 1 to start the game, 0 if the player backed out, or -1 if the shell cannot run and
// the dialog should be used instead.
int Shell_Skirmish_Setup(void);

// Routes the next Shell_Skirmish_Setup invocation into dedicated Sole Survivor setup mode.
void Shell_Set_Sole_Survivor_Entry(bool sole_survivor);

// Puts the game a match is to be played as in force: Firestorm, or Tiberian Sun alone. The
// lobbies call this when their own choice of game changes. The list of multiplayer maps is
// read again, since each game has its own. Returns true if anything changed.
bool Shell_Set_Expansion(bool firestorm);

// Returns false if the shell cannot run and the dialog should be used instead.
bool Shell_Options_Setup(void);

// Test only (-SHELLSHOT=): writes v2 Options Developer & Test/Bench modal snapshots.
void Shell_Options_Shoot(char const * folder);

// Starts listing the display's modes in the background, so the options screen opens at once.
void Shell_Prefetch_Display_Modes(void);

// Runs the settings screen over a game in progress. Returns false if the shell cannot draw.
bool Shell_Game_Settings(void);

// Runs the hotkey editor. Returns false if the shell cannot draw.
bool Shell_Hotkey_Editor(void);
