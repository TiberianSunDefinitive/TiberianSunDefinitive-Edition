/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// The front end remembers how the last skirmish went: who played, the result, a still of
// the battlefield, and the player's running record. Everything lives in LASTGAME.INI and
// LASTGAME.BMP beside the executable; neither is read by the simulation.

#pragma once

#include <cstdint>
#include <vector>

int const LAST_GAME_MAX_PLAYERS = 16;

struct LastGamePlayerType
{
	char Name[32];
	bool IsGDI;
	unsigned Color;
	bool IsLocal;
	bool Survived;
	int Kills;
	int Lost;
	int Harvested;
	int Spent;
};

struct LastGameType
{
	bool IsValid;
	char Map[96];
	bool Won;
	int Seconds;
	bool Firestorm;
	char When[32];
	int PlayerCount;
	LastGamePlayerType Players[LAST_GAME_MAX_PLAYERS];

	int Played;
	int Wins;
	int Losses;

	// Positive for a run of wins, negative for a run of losses.
	int Streak;
};

void Last_Game_Request_Snapshot(void);
void Last_Game_Record(bool won);
bool Last_Game_Load(LastGameType & game);
bool Last_Game_Load_Snapshot(std::vector<uint32_t> & pixels, int & width, int & height);
