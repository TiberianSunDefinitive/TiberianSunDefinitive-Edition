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

#include <string>

// Returns 1 to start the game, 0 if the player backed out, or -1 if the shell cannot run and
// the dialog should be used instead.
int Shell_Skirmish_Setup(void);
// The next Shell_Skirmish_Setup starts the profile's saved setup at once (the holotable menu's quick action).
// false drops a request that was not taken.
void Shell_Skirmish_Request_Quick_Start(bool on = true);
// Shell_Skirmish_Setup is the map editor's page while this is on. Only the main menu changes it, so the page is also
// what a battle of the editor returns to.
void Shell_Live_Play_Page(bool on);
bool Shell_Live_Play_Page(void);
// True while the map editor's last launch asked for a mission (GAME_NORMAL); fills difficulty (0..2).
bool Shell_Live_Play_Mission(int & difficulty);
// The game speed that belongs in the player's settings. The map editor has one of its own.
// The profile's saved skirmish setup, as the setup screen's Load_Setup reads it: false with none.
bool Shell_Skirmish_Saved_Setup(std::string & map, int & credits);

// Puts the game a match is to be played as in force: Firestorm, or Tiberian Sun alone. The
// lobbies call this when their own choice of game changes. The list of multiplayer maps is
// read again, since each game has its own. Returns true if anything changed.
bool Shell_Set_Expansion(bool firestorm);

// Returns false if the shell cannot run and the dialog should be used instead.
bool Shell_Options_Setup(void);

// Test only (-SHELLSHOT=): writes v2 Options Developer & Test/Bench modal snapshots.
void Shell_Options_Shoot(char const * folder);
// Test only (HoloShot, HoloShotSet=options): every page of Options on the holotable, then the options saved.
void Shell_Options_Holo_Shoot(char const * folder);
void Shell_Options_Updater_Holo_Shoot(char const * folder);
// Test only (HoloShot, HoloShotSet=optprev): the Options pages with their preview pictures and the key editor, used as a
// player would, and a run of one film. Nothing is saved.
void Shell_Options_Preview_Shoot(char const * folder);
void Shell_Options_Preview_Match_Shoot(void);
// Test only (HoloShot, HoloShotSet=p1): the pilot pages on the holotable (queue/w2/holopages-2520.md).
void Shell_Pages_Holo_Shoot(char const * folder, char const * scheme);
// Test only (HoloShot, HoloShotSet=p1): the holotable turned off on the Options page; it is released afterwards.
void Shell_Pages_Holo_Off_Shoot(char const * folder);
// Test only (HoloShot, HoloShotSet=unbox): Options and Skirmish with their hovered, open and typed-in states.
void Shell_Pages_Open_Shoot(char const * folder, char const * scheme, bool options);
// Test only (HoloShot, HoloShotSet=s3001w/s3001l): Options as the player opens it over a running match.
void Shell_Options_Match_Shoot(void);
// Test only (HoloShot, HoloShotSet=r6): Options and Skirmish with their focus marks (queue/w2/holoshell-2500-r6.md).
void Shell_Pages_Round6_Shoot(char const * folder, char const * scheme);

// Starts listing the display's modes in the background, so the options screen opens at once.
void Shell_Prefetch_Display_Modes(void);

// Runs the settings screen over a game in progress. Returns false if the shell cannot draw.
bool Shell_Game_Settings(void);

// Runs the hotkey editor. Returns false if the shell cannot draw.
bool Shell_Hotkey_Editor(void);

// Runs the read-only hotkey help sheet. Returns false if the shell cannot draw.
bool Shell_Hotkey_Help(void);

// Test only (-SHELLSHOT=): pictures of the hotkey editor with the quick save and quick load rows picked.
void Shell_Hotkeys_Shoot(char const * folder);

// Test only (HoloShot, HoloShotSet=p2c; queue/w2/holopages-2520.md, part 2): the editor on the holotable as opened (from the
// menu here; the player opens it from Options) and with the next command chosen, with its pass times.
void Shell_Hotkeys_Holo_Shoot(char const * folder, char const * scheme);
