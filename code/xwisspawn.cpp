/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "xwisspawn.h"

#include "xwislobby.h"

#include <algorithm>
#include <cstring>


namespace Xwis {

bool Build_Spawn_Ini(SpawnRoomType const & room, std::string & ini, std::string & fault)
{
	ini.clear();
	if (room.Players.size() < 2) { fault = "a game needs at least two players."; return(false); }

	// The spawner orders people by color, then name.
	std::vector<SpawnPlayerType> order = room.Players;
	std::stable_sort(order.begin(), order.end(), [](SpawnPlayerType const & a, SpawnPlayerType const & b) {
		if (a.Color != b.Color) return(a.Color < b.Color);
		return(_stricmp(a.Name.c_str(), b.Name.c_str()) < 0);
	});

	SpawnPlayerType const * self = nullptr;
	for (SpawnPlayerType const & player : order) {
		if (_stricmp(player.Name.c_str(), room.Self.c_str()) == 0) self = &player;
		if (player.Port < 1024 || player.Port > 65535) { fault = "a player's port is not usable."; return(false); }
	}
	if (self == nullptr) { fault = "this player is not in the game."; return(false); }
	for (SpawnPlayerType const & player : order) {
		if (&player != self && !Is_Dotted_Address(player.Address)) {
			fault = "the address of " + player.Name + " is not known.";
			return(false);
		}
	}

	auto yes = [](bool on) {return(on ? "Yes" : "No");};
	auto number = [](int value) {return(std::to_string(value));};
	std::string out = "[Settings]\n";
	out += "Name=" + self->Name + "\n";
	out += "Scenario=spawnmap.ini\n";
	out += "UIMapName=" + room.MapName + "\n";
	out += "PlayerCount=" + number((int)order.size()) + "\n";
	out += "Side=" + number(self->Side) + "\n";
	out += "Color=" + number(self->Color) + "\n";
	out += "AIPlayers=0\n";
	out += "Seed=" + number(room.Seed) + "\n";
	out += "GameID=" + number(room.GameID) + "\n";
	out += std::string("Host=") + yes(room.Host) + "\n";
	if (!room.HostName.empty()) out += "HostName=" + room.HostName + "\n";
	out += "Port=" + number(self->Port) + "\n";
	out += std::string("Bases=") + yes(room.Bases) + "\n";
	out += std::string("Crates=") + yes(room.Crates) + "\n";
	out += std::string("ShortGame=") + yes(room.ShortGame) + "\n";
	out += std::string("FogOfWar=") + yes(room.FogOfWar) + "\n";
	out += std::string("BridgeDestroy=") + yes(room.BridgeDestroy) + "\n";
	out += std::string("MCVRedeploy=") + yes(room.MCVRedeploy) + "\n";
	out += std::string("MultiEngineer=") + yes(room.MultiEngineer) + "\n";
	out += std::string("AlliesAllowed=") + yes(room.AlliesAllowed) + "\n";
	out += std::string("HarvesterTruce=") + yes(room.HarvesterTruce) + "\n";
	out += std::string("FriendlyFire=") + yes(room.FriendlyFire) + "\n";
	out += std::string("Firestorm=") + yes(room.Firestorm) + "\n";
	out += "Credits=" + number(room.Credits) + "\n";
	out += "UnitCount=" + number(room.UnitCount) + "\n";
	out += "TechLevel=" + number(room.TechLevel) + "\n";
	out += "GameSpeed=" + number(room.GameSpeed) + "\n";

	int other = 1;
	for (SpawnPlayerType const & player : order) {
		if (&player == self) continue;
		out += "\n[Other" + number(other) + "]\n";
		out += "Name=" + player.Name + "\n";
		out += "Side=" + number(player.Side) + "\n";
		out += "Color=" + number(player.Color) + "\n";
		out += "Ip=" + player.Address + "\n";
		out += "Port=" + number(player.Port) + "\n";
		other++;
	}
	ini = out;
	return(true);
}

}
