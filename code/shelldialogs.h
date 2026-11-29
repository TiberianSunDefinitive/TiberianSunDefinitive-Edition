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
int Shell_Abort_Dialog(void);
void Shell_Version_Dialog(void);
