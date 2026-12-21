/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 dialogs that open over the front end or a running game: message boxes, the in-game
// options menu and the abort prompt. Each returns -1 when the shell cannot draw, so the
// caller falls back to the owner-draw dialog.

#pragma once

int Shell_Message_Box(char const * message, char const * b1, char const * b2, char const * b3, int defresponse);
int Shell_Game_Options(void);
// Test only (HoloShotSet=hudtrial): opens the in-game pause menu over the live match and saves a still.
void Shell_Game_Menu_Shoot(char const * name);
void Shell_Holo_Shot_Prompt(char const * message, void (*shoot)(void *), void * context);
int Shell_Abort_Dialog(void);
void Shell_Version_Dialog(void);
// Test only (HoloShot, HoloShotSet=p2c): the version box as a window over the holotable menu; shoot takes the menu's still.
void Shell_Version_Holo_Shoot(void (*shoot)(void *, char const *), void * context);
