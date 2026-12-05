/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 network lobby. It is drawn over the LAN lobby dialogs, which keep running hidden
// underneath and do all of the talking to the other machines.

#pragma once

// Every chat and system line the lobby prints, kept for the v2 lobby to show.
void Shell_Lobby_Log(int color, char const * text);

void Shell_Lobby_Begin(void);
void Shell_Lobby_Frame(void);
void Shell_Lobby_End(bool starting);
bool Shell_Lobby_Active(void);

// Test only (-SHELLSHOT=): pictures of the lobby with eight and sixteen players, no network.
void Shell_Lobby_Shoot(char const * folder);
