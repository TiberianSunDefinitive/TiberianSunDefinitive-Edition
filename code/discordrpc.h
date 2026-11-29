/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The player's status on Discord (Rich Presence), sent to a Discord app running on the same
// machine over its local pipe. Only the application ID and the activity text and start time
// given here are sent: no player name, file path or network address. Nothing happens without
// Discord running, with [CnCNet] DiscordStatus=0 (the Online page's Discord switch) or in a background test run.

#pragma once

#include "discordjoin.h"

#include <ctime>

// False parks the integration: the Discord switch is greyed out and nothing is sent.
constexpr bool Discord_Available = true;

// The application the status is shown under; [CnCNet] DiscordAppId overrides it.
constexpr char const DISCORD_DEFAULT_APP_ID[] = "1571700625933213778";

// Shows what the player is doing. Started is the time the elapsed clock counts from, 0 for none.
// Repeating the current status costs nothing; the pipe work is done on a thread of its own.
void Discord_Presence(char const * details, char const * state, time_t started = 0);

// Takes the status down.
void Discord_Clear(void);

// Shows the player in the menus, keeping a menus status already shown (such as one connected to CnCNet).
void Discord_Menus(void);

// Sends the current status again after the player's switch changed.
void Discord_Refresh(void);

// A room others can join: shows its size and capacity as the Discord party. With joinable, the
// presence carries the join secret for the room token; a guest passes false and shows the party
// only. Nothing is sent unless both Discord switches are on.
void Discord_Set_Party(char kind, DiscordJoin::TokenType const & token, int size, int max, bool joinable);
void Discord_Clear_Party(void);

// Moves what Discord sent (a friend's Join, a request to join) into the join state and the request
// list. Called on the main thread by the menu and the lobbies.
void Discord_Pump(void);
DiscordJoin::JoinMachine & Discord_Joiner(void);
DiscordJoin::RequestBook & Discord_Requests(void);

// Answers the oldest request to join: true lets the friend in, false refuses.
void Discord_Answer_Request(bool accept);

// Takes the status down before the game closes, waiting a moment for it to reach Discord.
void Discord_Shutdown(void);
