/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Builds the spawner's launch file (SPAWN.INI) for an XWIS game. XWIS hands every player's
// address out at the start, so the match is played peer to peer, each machine on the spawner's
// port, the same way a local network match is. No game headers.

#pragma once

#include <string>
#include <vector>


namespace Xwis {

struct SpawnPlayerType
{
	std::string Name;
	std::string Address;	// Dotted IPv4; ignored for the local player.
	int Port = 1234;
	int Side = 0;			// A house id.
	int Color = 0;			// 0 based.
};

struct SpawnRoomType
{
	std::string Self;
	bool Host = false;
	std::string HostName;	// The Name of the host's seat in Players; empty when it is not known.
	int GameID = 0;
	int Seed = 0;
	std::string MapName;
	std::vector<SpawnPlayerType> Players;	// Every human, the local player included.

	int Credits = 10000;
	int UnitCount = 0;
	int TechLevel = 8;
	int GameSpeed = 1;
	bool Bases = true;
	bool Crates = true;
	bool ShortGame = true;
	bool FogOfWar = false;
	bool BridgeDestroy = true;
	bool MCVRedeploy = true;
	bool MultiEngineer = false;
	bool AlliesAllowed = true;
	bool HarvesterTruce = false;
	bool FriendlyFire = true;
	bool Firestorm = true;
};

// False, with fault set, when the room cannot be played: fewer than two players, the local
// player missing, a bad address or port.
bool Build_Spawn_Ini(SpawnRoomType const & room, std::string & ini, std::string & fault);

}
