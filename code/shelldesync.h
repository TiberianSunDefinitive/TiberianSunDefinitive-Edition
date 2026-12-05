/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The v2 out-of-sync screen of a network game. It only draws what the desync dialog hands it
// and reports what the player chose; the dialog keeps the decision and the network.

#pragma once

#include <string>
#include <vector>

enum ShellDesyncPlayerStateType {
	SHELL_DESYNC_IN_STEP,
	SHELL_DESYNC_OUT_OF_STEP,
	SHELL_DESYNC_LEFT
};

struct ShellDesyncPlayerType
{
	std::string Name;
	bool Host = false;
	int State = SHELL_DESYNC_IN_STEP;
};

struct ShellDesyncViewType
{
	bool Host = false;				// Does this machine decide?
	bool CanLoad = false;			// Is there a saved game of the match to load?
	bool Counting = false;			// Is a load counting down?
	bool QuitReady = true;			// May a waiting player leave yet?
	int QuitSeconds = 0;			// Seconds until a waiting player may leave.
	std::string Countdown;			// The countdown line while a load is pending.
	float CountdownLeft = 0.0f;		// The share of the countdown still to run, 0 to 1.
	int Frame = 0;					// The frame the match went out of step on.
	std::vector<ShellDesyncPlayerType> Players;
	std::vector<std::string> Chat;
	std::string ReportPath;			// Where the sync report was written, or empty.
	std::string Diverged;			// The part of the game that differed first (units, credits, power, ore), or empty.
};

enum ShellDesyncChoiceType {
	SHELL_DESYNC_NONE = 0,
	SHELL_DESYNC_LOAD,
	SHELL_DESYNC_CONTINUE,
	SHELL_DESYNC_QUIT
};

// Puts the screen up over the match. False when the shell cannot draw, so the old dialog is used.
bool Shell_Desync_Begin(void);

// Gives the screen its turn: it takes the view, the input and draws. Lines the player sent
// are added to chat. Returns what the player chose, or SHELL_DESYNC_NONE.
int Shell_Desync_Step(ShellDesyncViewType const & view, std::vector<std::string> & chat);

void Shell_Desync_End(void);

// Test only (-SHELLSHOT=): pictures of the screen with eight and sixteen players.
void Shell_Desync_Shoot(char const * folder);

// What the dialog says about who is out of step, in plain words, for the screen and the log.
std::string Shell_Desync_Summary(ShellDesyncViewType const & view);
