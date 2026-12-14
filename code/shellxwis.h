/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#pragma once

#include <string>

// Runs the XWIS lobby: sign in or create an account, then the lobbies, games and chat.
// Returns 2 when a match has been written out for the spawner (SPAWN.INI and spawnmap.ini),
// 0 if the player went back, or -1 if the shell cannot draw.
int Shell_Xwis_Lobby(void);
// Test only (HoloShot, HoloShotSet=p2a): the XWIS sign-in page on the holotable, then its account page.
void Shell_Xwis_Holo_Shoot(char const * folder, char const * scheme);

// SUN.INI [XWIS]. Server addresses are empty until set: the project names none. The nickname
// and password are never kept here.
struct XwisSettingsType
{
	std::string ServerListHost;		// The server list service. Not used yet: see Wire_Steps.
	int ServerListPort = 0;
	std::string ChatHost;			// The lobby server the screen signs in to.
	int ChatPort = 0;
	std::string RegisterUrl;		// The page the Create account step opens on request.
	bool Remember = false;			// Keep the sign-in, sealed for this Windows user.
	bool AllowUnfinished = false;	// Send the stand-in lines for steps the service's wire form is unknown for.
};

XwisSettingsType & Xwis_Settings(void);
void Xwis_Load_Settings(void);
void Xwis_Save_Settings(void);
