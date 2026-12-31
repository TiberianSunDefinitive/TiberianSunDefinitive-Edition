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
#include <vector>

// Runs the CnCNet lobby in the game. Returns 2 when a match has been written out for the
// spawner (SPAWN.INI and spawnmap.ini), 0 if the player went back, or -1 if the shell
// cannot draw.
int Shell_CnCNet_Lobby(void);

// The same lobby for games on the local network, played straight between the machines.
int Shell_Network_Lobby(bool lan);

struct CnCNetMenuStatusType
{
	enum StateType { OFFLINE, CONNECTING, ONLINE } State = OFFLINE;
	int OpenGames = 0;
	bool operator==(CnCNetMenuStatusType const &) const = default;
};

std::string CnCNet_Profile_Nick(void);
CnCNetMenuStatusType CnCNet_Menu_Update(void);
void CnCNet_Menu_Close(void);

// Selects a friend or room code before opening the lobby.
bool Shell_Pick_Invite(void);

// Follows a reviewed CnCNet invitation on the next lobby visit, or clears a pending one.
void Shell_CnCNet_Invite(bool on, std::string const & code = {});

// The player's online preferences, shared by the lobbies and the options screen and kept in
// SUN.INI under [CnCNet].
struct CnCNetSettingsType
{
	int RelayMode = 0;				// 0 the closest relay, 1 the one the player chose.
	std::string Relay;				// The chosen relay, as address:port.
	bool PingUnofficial = true;		// Ping the community's relays as well as CnCNet's own.
	bool JoinQuitMessages = true;	// Say in the lobby chat when someone comes or goes.
	bool HostedSound = true;		// Chime when a new game appears.
	bool AutoConnect = true;		// Connect when opening the lobby or the main menu with StayConnected.
	bool OnlyThisVersion = false;	// List only games this build can join.
	int RelayVersion = 3;			// The relay protocol picked automatically: 3, or 2 for legacy.
	bool SkipLogin = false;			// Kept for versions that prompt for a nickname.
	bool NameConfirmed = false;
	bool StayConnected = true;		// Keep the CnCNet connection while away from the lobby.
	bool WriteInstallPath = true;	// Record where the game is, so other games' clients can join its rooms.
	bool DiscordStatus = true;		// Show what the player is doing in Discord.
	bool DiscordInvites = true;		// Allow Discord invitations to CnCNet rooms and Epic Private Play.
	bool FriendsOnlyInvites = false;	// Take game invitations from friends only.
	bool EpicInvites = false;		// Sign in to Epic in the menus, so Epic friends can invite the player.
	bool NoMessagePopups = false;	// Private messages go to the chat without a notice.
	int AllowMessages = 0;			// Private messages from 0 everyone, 1 the current channel, 2 friends, 3 nobody.
	std::vector<std::string> ShownGames;	// Other games, by code, whose rooms are listed too.
	std::vector<std::string> Friends;
	int LanLobbyPort = 31790;		// UDP port the local network lobby talks on.
	int LanGamePort = 1234;			// UDP port local network matches are played on.
	std::string DiscordAppId;		// The Discord application the status is shown under.
	std::string ChatLobby;			// The chat channel the lobby showed last, joined again next time.

	// How the list of open games is ordered and thinned out.
	int GameSort = -1;				// The column the games are sorted by (GameSortType), or -1 for joinable games first.
	bool GameSortDown = false;		// Sorted from the highest down rather than the lowest up.
	bool HidePassworded = false;	// Leave out games that need a password.
	bool HideFull = false;			// Leave out games with no seat left.
	bool HideLocked = false;		// Leave out games that are locked or already under way.
	bool FriendsGamesOnly = false;	// List only games a friend hosts or sits in.
	bool RoomFirestorm = true;		// Rooms hosted on CnCNet are played as Firestorm rather than Tiberian Sun alone.
	bool LanRoomFirestorm = true;	// The same for rooms hosted on the local network.
	std::string GameSource;			// Empty for every game listed, "ts" for this game's own, or another game's code.

	bool Is_Friend(std::string const & name) const;
	bool Shows_Game(std::string const & code) const;
};

// The on and off settings, in the order both settings screens show them.
struct CnCNetToggleType
{
	char const * Label;
	char const * Note;
	bool CnCNetSettingsType::* Value;
	bool Online;					// Means nothing on the local network.
	bool Lobby;						// Shown with the lobby settings rather than the connection ones.
	bool Available = true;			// False parks the setting: it is greyed out and cannot change.
};
std::vector<CnCNetToggleType> const & CnCNet_Toggles(void);

// Other games on CnCNet whose rooms can be listed beside this game's.
struct CnCNetOtherGameType
{
	char const * Code;
	char const * Name;
	char const * Channel;
};
std::vector<CnCNetOtherGameType> const & CnCNet_Other_Games(void);

// "Everyone", "Current channel", "Friends" or "Nobody".
char const * CnCNet_Message_Rule(int rule);
int const CNCNET_MESSAGE_RULES = 4;

// Records the game's folder under HKCU\SOFTWARE\TiberianSun, as the CnCNet client does, when
// the player allows it.
void CnCNet_Write_Install_Path(void);

CnCNetSettingsType & CnCNet_Settings(void);
void CnCNet_Load_Settings(void);
void CnCNet_Save_Settings(void);

// CnCNet's relays of the protocol the player uses, pinged from this PC, the nearest first.
struct CnCNetRelayType
{
	std::string Address;
	int Port = 0;
	std::string Name;
	std::string Country;
	int Ping = 0;
};
// Starts reading and pinging the relays; the result follows within a few seconds.
void CnCNet_Survey_Relays(void);
bool CnCNet_Surveyed_Relays(std::vector<CnCNetRelayType> & relays);
// Games this player hosts use this relay from now on.
void CnCNet_Choose_Relay(CnCNetRelayType const & relay);
bool CnCNet_Is_Chosen_Relay(CnCNetRelayType const & relay);

// The ports the local network lobby and its matches use, from the settings.
int Shell_LAN_Lobby_Port(void);
int Shell_LAN_Game_Port(void);

// Test only (SPAWN.INI [Benchmark] LanRoom= of a background run): goes through the local network lobby without a
// screen. Returns false when it did not get as far as a launch file; true at once when no such run was asked for.
bool Shell_LAN_Room_Run(void);

// The room that EpicRoom holds. Returns as Shell_Network_Lobby does.
int Shell_Epic_Room(void);
// The list of games at Epic and the rooms joined from it. EpicRoom holds the room of a match that is to start.
int Shell_Epic_Lobby(void);
// Lets go of that room and of the list.
void Shell_Epic_Close(void);
// Test only (-SHELLSHOT=): pictures of a hosted CnCNet room of eight and sixteen seats; never connects.
void Shell_CnCNet_Shoot(char const * folder);
// Test only (HoloShotSet=multiplayer), with a simulated friends list.
void Shell_Invite_Holo_Shoot(void (*shoot)(void *, char const *), void * context);
// Test only (HoloShot, HoloShotSet=p2a): the CnCNet and LAN lobbies and a room on the holotable, made-up data.
void Shell_CnCNet_Holo_Shoot(char const * folder, char const * scheme);
