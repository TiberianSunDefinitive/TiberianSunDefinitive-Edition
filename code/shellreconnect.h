/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 screen shown when a network game waits on a player who has stopped answering. It only
// draws the view the wait loop hands it and reports what the player chose; the loop keeps the
// network, the timers and the vote rule.

#pragma once

#include "reconnectview.h"

enum ShellReconnectChoiceType {
	SHELL_RECONNECT_NONE = 0,
	SHELL_RECONNECT_LEAVE = 1,
	SHELL_RECONNECT_VOTE = 100			// Plus the row of the player to vote out.
};

// Puts the screen up over the match. False when the shell cannot draw, so the old dialog is used.
bool Shell_Reconnect_Begin(void);

bool Shell_Reconnect_Is_Open(void);

// Test only (-SHELLSHOT=): pictures of the screen with eight and sixteen players.
void Shell_Reconnect_Shoot(char const * folder);

// Gives the screen its turn without waiting: it takes the view, the input and draws once.
int Shell_Reconnect_Step(ReconnectView::View const & view);

void Shell_Reconnect_End(void);
