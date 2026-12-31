/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// CnCNet inside the game. CnCNet's lobby is an IRC network: the Tiberian Sun chat channel,
// a channel where every hosted game is advertised as a CTCP "GAME" notice, and a channel per
// game room where the host and the guests trade player and game options. Matches are carried
// by CnCNet's version 2 tunnel servers and started through the spawner, as the CnCNet client
// starts them. Every message is framed as the CnCNet client frames it, so chat and the game
// list are shared with everybody on CnCNet; rooms carry this build's version, and only
// players on the same build can join them.

#include "always.h"

#include "shellcncnet.h"

#include "_keyboar.h"
#include "_rules.h"
#include "addon.h"
#include "aipersonality.h"
#include "ccfile.h"
#include "ccini.h"
#include "cncnetlobby.h"
#include "cncnetinvite.h"
#include "qrcode.h"
#include "shellp2p.h"
#include "steamfriendsopents.h"
#include "epicfriendsopents.h"
#include "cncnetpacing.h"
#include "cncnetseats.h"
#include "epiclobby.h"
#include "epicroom.h"
#include "p2pwebsocket.h"
#include "computerlevel.h"
#include "data.h"
#include "discordrpc.h"
#include "discordsocial.h"
#include "dbgprint.h"
#include "globals.h"
#include "houstype.h"
#include "init.h"
#include "keyboard.h"
#include "language/language.h"
#include "lankeys.h"
#include "lanroster.h"
#include "modemaps.h"
#include "msgloop.h"
#include "netshare.h"
#include "packetseal.h"
#include "playercolors.h"
#include "opents_build.h"
#include "preview.h"
#include "profile.h"
#include "session.h"
#include "gamemode.h"
#include "shellruletips.h"
#include "horde.h"
#include "shellholo.h"
#include "shellscreen.h"
#include "timelimit.h"
#include "shellsetup.h"
#include "spawner.h"
#include "voc.h"
#include "winstub.h"
#include "wspudp.h"
#include "xsurface.h"

#include <winsock.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <iphlpapi.h>
#include <icmpapi.h>

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "wsock32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "iphlpapi.lib")


namespace {

char const * const IRC_HOST = "irc.gamesurge.net";
unsigned short const IRC_PORTS[] = {6667, 6660, 6666, 6668, 6669};
char const * const CHAT_CHANNEL = "#cncnet-ts";
char const * const GAMES_CHANNEL = "#cncnet-ts-games";
char const * const PROTOCOL_REVISION = "B";
char const * const GAME_MODE = "Battle";
wchar_t const * const TUNNEL_LIST_HOST = L"cncnet.org";
wchar_t const * const TUNNEL_LIST_PATH = L"/master-list";
DWORD const GAME_TIMEOUT = 75000;
DWORD const BROADCAST_INTERVAL = 30000;
DWORD const SEND_SPACING = 300;
int const SEND_BURST = 10;					// GameSurge (ircu) lets a client run about ten seconds ahead, and counts two
DWORD const SEND_CREDIT_MS = 1000;			// seconds for a line and one more for every 120 characters.
DWORD const START_WAIT = 30000;				// The longest a host's page waits for the server's answer behind his start.

// The local network lobby: every machine shouts on one UDP port, and matches are played
// straight between the machines on the spawner's own port.
DWORD const LAN_HEARTBEAT = 3000;
DWORD const LAN_HEARTBEAT_SOON = 1000;		// The next one comes this soon when somebody has come into the room.
DWORD const LAN_GAME_TIMEOUT = 10000;
DWORD const LAN_BROADCAST_INTERVAL = 3000;
DWORD const LAN_NAME_GRACE = 4000;			// This long a newcomer whose name is in use takes another by itself.
DWORD const LAN_JOIN_REPEAT = 1000;			// A line can get lost, so a guest asks again,
DWORD const LAN_JOIN_WAIT = 15000;			// and gives up after this.
size_t const RELAY_HEADER = 8;				// Sender and receiver, in front of every datagram through a version 3 relay.
size_t const RELAY_DATAGRAM_MAX = 1100;		// Epic's relay helper takes no more, header included.
DWORD const EPIC_JOIN_WAIT = 45000;			// A room on an Epic relay has to be open by then, and who is let in to have a seat.
DWORD const ROOM_SECRET_INTERVAL = 30000;	// A room's Discord secret changes no more often than this.
size_t const LOG_LIMIT = 300;

// Far above what the lobby meets.
size_t const INBOX_LIMIT = 20000;			// Lines waiting for the main thread.
size_t const IRC_LINE_LIMIT = 8192;			// A line the IRC server has not ended yet.
size_t const HTTP_LIMIT = 1024 * 1024;		// The body of a web reply.
size_t const GAMES_LIMIT = 1000;			// Of this game, and as many of other games.
size_t const RELAY_LIMIT = 300;
int const ROOM_MAX = 16;			// Sole Survivor seats sixteen; every other mode refuses more than its own limit at the start.

using CnCNetLobbyLogic::CHAT_KEY;
using CnCNetLobbyLogic::CHAT_LOBBIES;
using CnCNetLobbyLogic::CHAT_LOBBY_COUNT;
using CnCNetLobbyLogic::Chat_Lobby_Index;
using CnCNetLobbyLogic::GENERAL_LOBBY;
using CnCNetLobbyLogic::Launch_Text;
using CnCNetLobbyLogic::Same_Nick;

char const * const GENERAL_CHANNEL = "#cncnet";


struct NickLess
{
	bool operator()(std::string const & a, std::string const & b) const
	{
		return(_stricmp(a.c_str(), b.c_str()) < 0);
	}
};


//---------------------------------------------------------------------------------------
// Little helpers
//---------------------------------------------------------------------------------------

std::string Game_Version(void)
{
	return(std::string("TSDEF ") + OPENTS_VERSION_DISPLAY);
}


std::string Game_Directory(void)
{
	char path[MAX_PATH] = "";
	GetModuleFileNameA(NULL, path, sizeof(path));
	char * slash = strrchr(path, '\\');
	if (slash != nullptr) slash[1] = '\0';
	return(path);
}


CnCNetSettingsType & Settings = CnCNet_Settings();
char const * const SETTINGS_SECTION = "CnCNet";




std::vector<std::string> Split(std::string const & text, char separator);


void Load_Settings(void)
{
	char text[256] = "";
	Settings.RelayMode = ConfigINI.Get_Int(SETTINGS_SECTION, "RelayMode", 0) != 0 ? 1 : 0;
	ConfigINI.Get_String(SETTINGS_SECTION, "Relay", "", text, sizeof(text));
	Settings.Relay = text;
	Settings.PingUnofficial = ConfigINI.Get_Int(SETTINGS_SECTION, "PingUnofficialRelays", 1) != 0;
	Settings.JoinQuitMessages = ConfigINI.Get_Int(SETTINGS_SECTION, "JoinQuitMessages", 1) != 0;
	Settings.HostedSound = ConfigINI.Get_Int(SETTINGS_SECTION, "HostedGameSound", 1) != 0;
	Settings.AutoConnect = ConfigINI.Get_Int(SETTINGS_SECTION, "ConnectAutomatically", 1) != 0;
	Settings.OnlyThisVersion = ConfigINI.Get_Int(SETTINGS_SECTION, "OnlyThisVersion", 0) != 0;
	Settings.RelayVersion = ConfigINI.Get_Int(SETTINGS_SECTION, "RelayVersion", 3) == 2 ? 2 : 3;
	Settings.SkipLogin = ConfigINI.Get_Int(SETTINGS_SECTION, "SkipLoginDialog", 0) != 0;
	Settings.NameConfirmed = ConfigINI.Get_Int(SETTINGS_SECTION, "NameConfirmed", 0) != 0;
	Settings.StayConnected = ConfigINI.Get_Int(SETTINGS_SECTION, "StayConnected", 1) != 0;
	Settings.WriteInstallPath = ConfigINI.Get_Int(SETTINGS_SECTION, "WritePathToRegistry", 1) != 0;
	Settings.FriendsOnlyInvites = ConfigINI.Get_Int(SETTINGS_SECTION, "FriendsOnlyInvites", 0) != 0;
	Settings.EpicInvites = ConfigINI.Get_Int(SETTINGS_SECTION, "EpicInvites", 0) != 0;
	Settings.NoMessagePopups = ConfigINI.Get_Int(SETTINGS_SECTION, "DisablePrivateMessagePopups", 0) != 0;
	Settings.AllowMessages = std::clamp((int)ConfigINI.Get_Int(SETTINGS_SECTION, "AllowPrivateMessagesFrom", 0), 0, CNCNET_MESSAGE_RULES - 1);
	Settings.LanLobbyPort = std::clamp((int)ConfigINI.Get_Int(SETTINGS_SECTION, "LanLobbyPort", 31790), 1024, 65535);
	Settings.LanGamePort = std::clamp((int)ConfigINI.Get_Int(SETTINGS_SECTION, "LanGamePort", 1234), 1024, 65535);
	char list[1024] = "";
	ConfigINI.Get_String(SETTINGS_SECTION, "ShownGames", "", list, sizeof(list));
	Settings.ShownGames.clear();
	for (std::string const & code : Split(list, ',')) if (!code.empty()) Settings.ShownGames.push_back(code);
	ConfigINI.Get_String(SETTINGS_SECTION, "Friends", "", list, sizeof(list));
	Settings.Friends.clear();
	for (std::string const & name : Split(list, ',')) if (!name.empty()) Settings.Friends.push_back(name);
	// Discord's switches belong to the whole game ([Discord]); this copy mirrors them for the lobby's settings.
	Discord_Load_Settings();
	ConfigINI.Get_String(SETTINGS_SECTION, "ChatLobby", GENERAL_CHANNEL, text, sizeof(text));
	Settings.ChatLobby = text;
	Settings.GameSort = std::clamp((int)ConfigINI.Get_Int(SETTINGS_SECTION, "GameSort", -1), -1, 4);
	Settings.GameSortDown = ConfigINI.Get_Int(SETTINGS_SECTION, "GameSortDescending", 0) != 0;
	Settings.HidePassworded = ConfigINI.Get_Int(SETTINGS_SECTION, "HidePasswordedGames", 0) != 0;
	Settings.HideFull = ConfigINI.Get_Int(SETTINGS_SECTION, "HideFullGames", 0) != 0;
	Settings.HideLocked = ConfigINI.Get_Int(SETTINGS_SECTION, "HideLockedGames", 0) != 0;
	Settings.FriendsGamesOnly = ConfigINI.Get_Int(SETTINGS_SECTION, "FriendsGamesOnly", 0) != 0;
	Settings.RoomFirestorm = ConfigINI.Get_Int(SETTINGS_SECTION, "RoomFirestorm", 1) != 0;
	Settings.LanRoomFirestorm = ConfigINI.Get_Int(SETTINGS_SECTION, "LanRoomFirestorm", 1) != 0;
	ConfigINI.Get_String(SETTINGS_SECTION, "GameSource", "", text, sizeof(text));
	Settings.GameSource = text;
}


void Save_Settings(void)
{
	auto put = [&](char const * key, std::string const & value) {ConfigINI.Put_String(SETTINGS_SECTION, key, value.c_str());};
	put("RelayMode", std::to_string(Settings.RelayMode));
	put("Relay", Settings.Relay);
	put("PingUnofficialRelays", Settings.PingUnofficial ? "1" : "0");
	put("JoinQuitMessages", Settings.JoinQuitMessages ? "1" : "0");
	put("HostedGameSound", Settings.HostedSound ? "1" : "0");
	put("ConnectAutomatically", Settings.AutoConnect ? "1" : "0");
	put("OnlyThisVersion", Settings.OnlyThisVersion ? "1" : "0");
	put("RelayVersion", std::to_string(Settings.RelayVersion));
	put("SkipLoginDialog", Settings.SkipLogin ? "1" : "0");
	put("NameConfirmed", Settings.NameConfirmed ? "1" : "0");
	put("StayConnected", Settings.StayConnected ? "1" : "0");
	put("WritePathToRegistry", Settings.WriteInstallPath ? "1" : "0");
	put("FriendsOnlyInvites", Settings.FriendsOnlyInvites ? "1" : "0");
	put("EpicInvites", Settings.EpicInvites ? "1" : "0");
	put("DisablePrivateMessagePopups", Settings.NoMessagePopups ? "1" : "0");
	put("AllowPrivateMessagesFrom", std::to_string(Settings.AllowMessages));
	put("LanLobbyPort", std::to_string(Settings.LanLobbyPort));
	put("LanGamePort", std::to_string(Settings.LanGamePort));
	auto join = [](std::vector<std::string> const & items) {
		std::string out;
		for (std::string const & item : items) out += (out.empty() ? "" : ",") + item;
		return(out);
	};
	put("ShownGames", join(Settings.ShownGames));
	put("Friends", join(Settings.Friends));
	// The lobby's Discord switches are the whole game's: both sections get them.
	DiscordSettingsType discord = Discord_Settings();
	discord.Status = Settings.DiscordStatus;
	discord.Invites = Settings.DiscordInvites;
	discord.AppId = Settings.DiscordAppId;
	Discord_Store_Settings(discord);
	put("ChatLobby", Settings.ChatLobby);
	put("GameSort", std::to_string(Settings.GameSort));
	put("GameSortDescending", Settings.GameSortDown ? "1" : "0");
	put("HidePasswordedGames", Settings.HidePassworded ? "1" : "0");
	put("HideFullGames", Settings.HideFull ? "1" : "0");
	put("HideLockedGames", Settings.HideLocked ? "1" : "0");
	put("FriendsGamesOnly", Settings.FriendsGamesOnly ? "1" : "0");
	put("RoomFirestorm", Settings.RoomFirestorm ? "1" : "0");
	put("LanRoomFirestorm", Settings.LanRoomFirestorm ? "1" : "0");
	put("GameSource", Settings.GameSource);
	if (Settings.WriteInstallPath) CnCNet_Write_Install_Path();

	// These live in the same settings the options screens keep, and go out with them. Writing the
	// file behind that copy's back would be undone by the next options save.
	Profiles.Store_Options(ConfigINI);
	CCFileClass file(CONFIG_FILE_NAME);
	ConfigINI.Save_Host_Preserving_Directives(file, false);
}


std::vector<std::string> Split(std::string const & text, char separator)
{
	std::vector<std::string> parts;
	size_t start = 0;
	while (true) {
		size_t end = text.find(separator, start);
		parts.push_back(text.substr(start, end == std::string::npos ? std::string::npos : end - start));
		if (end == std::string::npos) break;
		start = end + 1;
	}
	return(parts);
}


bool All_Digits(std::string const & text)
{
	return(!text.empty() && std::all_of(text.begin(), text.end(), [](char ch) {return(isdigit((unsigned char)ch) != 0);}));
}


/// <summary>
/// Strips the mIRC formatting codes the CnCNet client puts on chat, keeping the text.
/// </summary>
std::string Strip_Formatting(std::string const & text)
{
	std::string out;
	for (size_t at = 0; at < text.size(); at++) {
		unsigned char ch = (unsigned char)text[at];
		if (ch == 0x03) {
			int digits = 0;
			while (digits < 2 && at + 1 < text.size() && isdigit((unsigned char)text[at + 1])) { at++; digits++; }
			if (digits > 0 && at + 2 < text.size() && text[at + 1] == ',' && isdigit((unsigned char)text[at + 2])) {
				at++;
				digits = 0;
				while (digits < 2 && at + 1 < text.size() && isdigit((unsigned char)text[at + 1])) { at++; digits++; }
			}
			continue;
		}
		if (ch == 0x02 || ch == 0x0F || ch == 0x16 || ch == 0x1D || ch == 0x1F || ch == 0x01) {
			continue;
		}
		out.push_back((char)ch);
	}
	return(out);
}


/// <summary>
/// Makes a CnCNet-legal nickname of the player's name.
/// </summary>
std::string Make_Nick(char const * handle)
{
	std::string nick;
	for (char const * at = handle; at != nullptr && *at != '\0' && nick.size() < 16; at++) {
		char ch = *at;
		if (isalnum((unsigned char)ch) || strchr("[]\\`_^{|}-", ch) != nullptr) {
			nick.push_back(ch);
		}
	}
	while (!nick.empty() && (isdigit((unsigned char)nick[0]) || nick[0] == '-')) {
		nick.erase(0, 1);
	}
	return(nick.empty() ? std::string("Commander") : nick);
}


std::string Sha1_Hex(void const * data, size_t length)
{
	BCRYPT_ALG_HANDLE algorithm = nullptr;
	if (BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA1_ALGORITHM, nullptr, 0) != 0) {
		return(std::string());
	}
	unsigned char digest[20] = {};
	BCryptHash(algorithm, nullptr, 0, (PUCHAR)data, (ULONG)length, digest, sizeof(digest));
	BCryptCloseAlgorithmProvider(algorithm, 0);
	char hex[41];
	for (int index = 0; index < 20; index++) {
		snprintf(hex + index * 2, 3, "%02x", digest[index]);
	}
	return(std::string(hex, 40));
}


/// <summary>
/// Fetches a web page and hands back its body, or nothing on any failure. It blocks, so it
/// is only called from a worker thread.
/// </summary>
std::string Http_Get(wchar_t const * host, INTERNET_PORT port, wchar_t const * path, bool secure)
{
	std::string body;
	HINTERNET session = WinHttpOpen(L"OpenTS", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
	if (session == nullptr) {
		return(body);
	}
	WinHttpSetTimeouts(session, 5000, 5000, 8000, 8000);
	HINTERNET connect = WinHttpConnect(session, host, port, 0);
	if (connect != nullptr) {
		HINTERNET request = WinHttpOpenRequest(connect, L"GET", path, nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, secure ? WINHTTP_FLAG_SECURE : 0);
		if (request != nullptr) {
			if (WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) && WinHttpReceiveResponse(request, nullptr)) {
				DWORD available = 0;
				while (WinHttpQueryDataAvailable(request, &available) && available > 0) {
					if (body.size() + available > HTTP_LIMIT) {
						body.clear();
						break;
					}
					std::string chunk(available, '\0');
					DWORD read = 0;
					if (!WinHttpReadData(request, &chunk[0], available, &read) || read == 0) break;
					body.append(chunk.data(), read);
				}
			}
			WinHttpCloseHandle(request);
		}
		WinHttpCloseHandle(connect);
	}
	WinHttpCloseHandle(session);
	return(body);
}


int Ping_Address(char const * address)
{
	unsigned long target = inet_addr(address);
	if (target == INADDR_NONE) return(-1);
	HANDLE icmp = IcmpCreateFile();
	if (icmp == INVALID_HANDLE_VALUE) return(-1);
	char payload[16] = "OpenTS";
	char reply[sizeof(ICMP_ECHO_REPLY) + 64];
	int result = -1;
	if (IcmpSendEcho(icmp, target, payload, sizeof(payload), nullptr, reply, sizeof(reply), 800) > 0) {
		ICMP_ECHO_REPLY const * echo = (ICMP_ECHO_REPLY const *)reply;
		if (echo->Status == IP_SUCCESS) result = (int)echo->RoundTripTime;
	}
	IcmpCloseHandle(icmp);
	return(result);
}


// Player options travel as four bytes in one little-endian number, as the CnCNet client packs them.
int Pack_Bytes(int b0, int b1, int b2, int b3)
{
	return((int)((unsigned)(b0 & 0xFF) | ((unsigned)(b1 & 0xFF) << 8) | ((unsigned)(b2 & 0xFF) << 16) | ((unsigned)(b3 & 0xFF) << 24)));
}


void Unpack_Bytes(int value, int & b0, int & b1, int & b2, int & b3)
{
	unsigned v = (unsigned)value;
	b0 = v & 0xFF;
	b1 = (v >> 8) & 0xFF;
	b2 = (v >> 16) & 0xFF;
	b3 = (v >> 24) & 0xFF;
}


//---------------------------------------------------------------------------------------
// The houses and maps a room can use
//---------------------------------------------------------------------------------------

std::vector<int> Room_Houses(void)
{
	std::vector<int> houses;
	for (int index = 0; index < HouseTypes.Count(); index++) {
		if (HouseTypes[index]->IsMultiplay) houses.push_back(index);
	}
	return(houses);
}


std::string House_Name_Of(int side)
{
	std::vector<int> houses = Room_Houses();
	if (side <= 0 || side > (int)houses.size()) return("Random");
	return(Shell_From_Ansi(HouseTypes[houses[side - 1]]->GivenName));
}


int House_Of(int side)
{
	std::vector<int> houses = Room_Houses();
	if (houses.empty()) return(0);
	if (side <= 0 || side > (int)houses.size()) return(HouseTypes[houses[0]]->House);
	return(HouseTypes[houses[side - 1]]->House);
}


// The house a mode seats every player and computer on (Orbital Drop: GDI), or -1. The room's
// mode comes from the host, so every machine shows the same.
int Forced_House_Of(int mode)
{
	int const type = GameModes::Forced_House_Type(mode);
	return(type >= 0 && type < HouseTypes.Count() ? (int)HouseTypes[type]->House : -1);
}


std::vector<std::string> MapSha1;

// Counts every time the list of maps is read again, so the screen can drop what it drew from
// the old one.
int MapListRevision = 0;


/*
**	Puts the game a room is played as in force. Each game lists its own maps, so what was
**	worked out from the old list is dropped. Returns true if the game in force changed.
*/
bool Apply_Room_Game(bool firestorm)
{
	if (!Shell_Set_Expansion(firestorm)) return(false);
	MapSha1.clear();
	MapListRevision++;
	return(true);
}


// The scenario indices of the maps the mode at a MODES.INI index offers, in list order.
std::vector<int> Offered_Maps(int mode)
{
	std::vector<int> offered;
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		if (GameModes::Offers_Map(mode, Session.Scenarios[index])) offered.push_back(index);
	}
	return(offered);
}


bool Read_Map(int index, std::string & data)
{
	if (index < 0 || index >= Session.Scenarios.Count()) return(false);
	CCFileClass file(Session.Scenarios[index]->Get_Filename());
	if (!file.Is_Available() || !file.Open()) return(false);
	int size = file.Size();
	data.assign(std::max(size, 0), '\0');
	int got = size > 0 ? file.Read(&data[0], size) : 0;
	file.Close();
	data.resize(std::max(got, 0));
	return(!data.empty());
}


std::string Map_Sha1(int index)
{
	if (index < 0 || index >= Session.Scenarios.Count()) return(std::string());
	if ((int)MapSha1.size() != Session.Scenarios.Count()) {
		MapSha1.assign(Session.Scenarios.Count(), std::string());
	}
	if (MapSha1[index].empty()) {
		std::string data;
		if (Read_Map(index, data)) {
			MapSha1[index] = Sha1_Hex(data.data(), data.size());
		}
	}
	return(MapSha1[index]);
}


int Find_Map(std::string const & sha1)
{
	if (sha1.empty()) return(-1);
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		if (Map_Sha1(index) == sha1) return(index);
	}
	return(-1);
}


//---------------------------------------------------------------------------------------
// The IRC link
//---------------------------------------------------------------------------------------

// One line for the game thread. On the local network it carries the id of the key that signed it, this
// machine's own for what the lobby tells itself; what the link itself reports and what an IRC server
// sends has none.
struct InboxLineType
{
	std::string Text;
	std::string Key;
};


/*
**	What the IRC worker thread shares with the game thread. The worker holds its own
**	reference, so a lobby closed while it is still connecting leaves it nothing to trip on.
*/
struct LinkType
{
	std::atomic<bool> Stopping{false};
	std::atomic<SOCKET> Socket{INVALID_SOCKET};
	std::atomic<int> Failure{0};
	std::atomic<bool> KeepAlive{false};	// Away from the lobby: the link answers the server's pings itself.
	std::atomic<DWORD> Stepped{0};		// When the page last looked at the inbox.
	std::mutex InboxLock;
	std::deque<InboxLineType> Inbox;
	std::mutex SendLock;
	std::string User;
	std::string Realname;
	std::string Nick;

	// What the connection is doing, for the status window, as the CnCNet client reports it.
	std::mutex StepLock;
	std::vector<std::string> Steps;

	// The local network only.
	bool Lan = false;
	LanKeys::KeyPairClass Keys;
	unsigned Sequence = 0;
	std::vector<sockaddr_in> Broadcasts;
	std::vector<int> TestPorts;		// Test only: this copy's own port on this computer, then the other copies'.
	std::mutex PeerLock;
	LanRoster::RosterClass Roster;
	LanRoster::AddressesType Addresses;		// This machine's own.

	// A room over an Epic relay only: the relay helper's port on this machine, what it knows this lobby and those of
	// the others by, and their keys, with which only their lines count.
	int RelayPort = 0;
	std::uint32_t RelayID = 0;
	std::uint32_t RelayPeer = 0;
	std::set<std::string, std::less<>> RelayKeys;	// Under PeerLock.
	int RelayRevision = 0;
};


// Puts a line in the inbox. Once that is full the lines missed least go; false when that is not enough.
bool Link_Deliver(LinkType & link, std::string const & text, std::string const & key = std::string())
{
	std::lock_guard<std::mutex> lock(link.InboxLock);
	if (link.Inbox.size() >= INBOX_LIMIT) {
		std::erase_if(link.Inbox, [](InboxLineType const & line) {return(CnCNetLobbyLogic::Is_Passing_Line(line.Text));});
		if (link.Inbox.size() >= INBOX_LIMIT) return(false);
	}
	link.Inbox.push_back({text, key});
	while (link.KeepAlive && link.Inbox.size() > 4000) link.Inbox.pop_front();
	return(true);
}


/// <summary>
/// Sends one line to every machine on the local network, signed with this lobby's key. Each
/// carries a running number, since a machine on two networks hears a line twice.
/// </summary>
void Lan_Broadcast(LinkType & link, std::string const & line)
{
	std::lock_guard<std::mutex> lock(link.SendLock);
	SOCKET socket = link.Socket;
	if (socket == INVALID_SOCKET) return;
	std::string datagram = link.Keys.Sign(++link.Sequence, line);
	if (datagram.empty()) return;
	if (link.RelayPort != 0) {
		std::uint32_t const header[] = {link.RelayID, link.RelayPeer};
		datagram.insert(0, reinterpret_cast<char const *>(header), RELAY_HEADER);
		if (datagram.size() > RELAY_DATAGRAM_MAX) DebugString("LAN: a line of %d bytes does not fit the relay\n", (int)datagram.size());
	}
	for (sockaddr_in const & target : link.Broadcasts) {
		sendto(socket, datagram.c_str(), (int)datagram.size(), 0, (sockaddr const *)&target, sizeof(target));
	}
}


// Notes the addresses this machine has now; they can change while the lobby is open. Windows may
// take some milliseconds for it, so the link's thread asks.
void Note_Own_Addresses(LinkType & link)
{
	LanRoster::AddressesType addresses;
	if (!link.TestPorts.empty() || link.RelayPort != 0) {
		addresses.push_back(htonl(INADDR_LOOPBACK));	// Over a relay the friend is not told where this machine is.
	} else {
		ULONG size = 0;
		GetIpAddrTable(nullptr, &size, FALSE);
		std::vector<DWORD> buffer(size / sizeof(DWORD) + 1);
		MIB_IPADDRTABLE * const table = (MIB_IPADDRTABLE *)buffer.data();
		if (GetIpAddrTable(table, &size, FALSE) != NO_ERROR) return;
		for (DWORD at = 0; at < table->dwNumEntries && addresses.size() < LanRoster::ADDRESSES_MAX; at++) {
			DWORD const address = table->table[at].dwAddr;
			if (address != 0 && (address & 255) != 127) addresses.push_back(address);
		}
	}
	std::lock_guard<std::mutex> lock(link.PeerLock);
	link.Addresses = std::move(addresses);
}


LanRoster::AddressesType Own_Addresses(LinkType & link)
{
	std::lock_guard<std::mutex> lock(link.PeerLock);
	return(link.Addresses);
}


// The machine a key id belongs to: its whole key and the address it is heard from.
bool Lan_Peer(LinkType & link, std::string const & id, LanRoster::EntryType & peer)
{
	std::lock_guard<std::mutex> lock(link.PeerLock);
	LanRoster::EntryType const * found = link.Roster.By_ID(id);
	if (found == nullptr) return(false);
	peer = *found;
	return(true);
}


void Lan_Run(std::shared_ptr<LinkType> link)
{
	WSADATA data;
	if (WSAStartup(MAKEWORD(1, 1), &data) != 0) {
		link->Failure = 1;
		return;
	}

	bool const testing = !link->TestPorts.empty();
	bool const relayed = link->RelayPort != 0;
	SOCKET socket = ::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
	BOOL on = TRUE;
	sockaddr_in local = {};
	local.sin_family = AF_INET;
	local.sin_port = htons((unsigned short)(relayed ? 0 : testing ? link->TestPorts[0] : Settings.LanLobbyPort));
	local.sin_addr.s_addr = testing || relayed ? htonl(INADDR_LOOPBACK) : INADDR_ANY;
	if (socket == INVALID_SOCKET
		|| setsockopt(socket, SOL_SOCKET, SO_BROADCAST, (char const *)&on, sizeof(on)) != 0
		|| setsockopt(socket, SOL_SOCKET, SO_REUSEADDR, (char const *)&on, sizeof(on)) != 0
		|| bind(socket, (sockaddr *)&local, sizeof(local)) != 0) {
		if (socket != INVALID_SOCKET) closesocket(socket);
		link->Failure = 1;
		WSACleanup();
		return;
	}

	// The general broadcast, and each network card's own, so every network is reached.
	sockaddr_in everyone = {};
	everyone.sin_family = AF_INET;
	everyone.sin_port = htons((unsigned short)Settings.LanLobbyPort);
	everyone.sin_addr.s_addr = INADDR_BROADCAST;
	if (relayed) {
		sockaddr_in target = local;
		target.sin_port = htons((unsigned short)link->RelayPort);
		link->Broadcasts.push_back(target);
	} else if (!testing) {
		link->Broadcasts.push_back(everyone);
	}
	for (size_t at = 1; at < link->TestPorts.size(); at++) {
		sockaddr_in target = local;
		target.sin_port = htons((unsigned short)link->TestPorts[at]);
		link->Broadcasts.push_back(target);
	}
	ULONG size = 0;
	if (!testing && !relayed && GetAdaptersInfo(nullptr, &size) == ERROR_BUFFER_OVERFLOW && size > 0) {
		std::vector<char> buffer(size);
		IP_ADAPTER_INFO * adapters = (IP_ADAPTER_INFO *)buffer.data();
		if (GetAdaptersInfo(adapters, &size) == NO_ERROR) {
			for (IP_ADAPTER_INFO * adapter = adapters; adapter != nullptr; adapter = adapter->Next) {
				for (IP_ADDR_STRING * entry = &adapter->IpAddressList; entry != nullptr; entry = entry->Next) {
					unsigned long address = inet_addr(entry->IpAddress.String);
					unsigned long mask = inet_addr(entry->IpMask.String);
					if (address == 0 || address == INADDR_NONE || mask == 0) continue;
					sockaddr_in target = everyone;
					target.sin_addr.s_addr = address | ~mask;
					link->Broadcasts.push_back(target);
				}
			}
		}
	}
	link->Socket = socket;
	Note_Own_Addresses(*link);
	Link_Deliver(*link, ":lan 001 " + link->Nick + " :Local network");

	char buffer[2048];
	DWORD told = 0;
	DWORD noted = 0;
	bool other_version = false;
	LanRoster::OrderClass order;
	while (!link->Stopping) {
		std::vector<LanRoster::PendingLineType> due;
		DWORD now = 0;
		// Who has fallen silent is judged only when no line is waiting to be read.
		fd_set readable;
		timeval wait = {0, 0};
		FD_ZERO(&readable);
		FD_SET(socket, &readable);
		int ready = select(0, &readable, nullptr, nullptr, &wait);
		if (ready == 0) {
			DWORD const quiet = GetTickCount();
			if (quiet - noted >= LAN_HEARTBEAT) {
				noted = quiet;
				Note_Own_Addresses(*link);
			}
			// Nobody is given up while this window stands in the background: a player may be heard again before it is back.
			std::vector<std::string> gone;
			if ((int)(quiet - link->Stepped) < 1000) {
				std::lock_guard<std::mutex> lock(link->PeerLock);
				link->Roster.Release_Silent(quiet, gone);
			}
			for (std::string const & line : gone) Link_Deliver(*link, line);
			order.Flush_Due(quiet, due);
			if (due.empty()) {
				wait.tv_usec = order.Empty() ? 500000 : 20000;
				FD_ZERO(&readable);
				FD_SET(socket, &readable);
				ready = select(0, &readable, nullptr, nullptr, &wait);
			} else {
				now = quiet;
			}
		}
		if (ready < 0) Sleep(100);
		if (ready > 0 && due.empty()) {
			sockaddr_in from = {};
			int fromsize = sizeof(from);
			int got = recvfrom(socket, buffer, sizeof(buffer), 0, (sockaddr *)&from, &fromsize);
			if (got > 0) {
				std::string_view datagram(buffer, (size_t)got);
				if (!relayed || (from.sin_addr.s_addr == htonl(INADDR_LOOPBACK) && from.sin_port == htons((unsigned short)link->RelayPort))) {
					if (relayed) datagram.remove_prefix(std::min(datagram.size(), RELAY_HEADER));
					LanKeys::LineType line;
					if (!LanKeys::Read_Datagram(datagram, line)) {
						if (!other_version && datagram.substr(0, LanKeys::MAGIC_FAMILY.size()) == LanKeys::MAGIC_FAMILY && datagram.substr(0, LanKeys::MAGIC.size()) != LanKeys::MAGIC) {
							other_version = true;
							Link_Deliver(*link, ":lan NOTE :A computer on this network runs another version of the game. Both need the same version to play together.");
						}
					} else if (line.Key != link->Keys.Key()) {
						now = GetTickCount();
						bool fresh = false;
						std::uint32_t known = 0;
						{
							std::lock_guard<std::mutex> lock(link->PeerLock);
							if ((!relayed || link->RelayKeys.contains(line.Key))
								&& link->Roster.Is_New(line.Key, line.Number, from.sin_addr.s_addr, now)
								&& !order.Is_Held(line.Key, line.Number)) {
								fresh = true;
								known = link->Roster.Last_Number(line.Key);
							}
						}
						if (fresh && LanKeys::Is_Signed(datagram, line)) {
							std::string const text = CnCNetLobbyLogic::First_Line(line.Text);
							LanRoster::LineType parts;
							if (LanRoster::Read_Line(text, parts) && Make_Nick(parts.Name.c_str()) == parts.Name
								&& (parts.Command != "NICK" || Make_Nick(parts.First.c_str()) == parts.First)) {
								std::string const id = LanKeys::Key_ID(line.Key);
								if (!id.empty()) order.Push({line.Key, id, line.Number, from.sin_addr.s_addr, text, std::move(parts)}, known, now, due);
							}
						}
					}
				}
			}
		}
		if (now == 0) now = GetTickCount();
		order.Flush_Due(now, due);
		for (LanRoster::PendingLineType const & item : due) {
			std::string const & text = item.Text;
			std::string const & id = item.ID;
			std::vector<std::string> before;
			LanRoster::TakeType taken;
			{
				std::lock_guard<std::mutex> lock(link->PeerLock);
				taken = link->Roster.Take(item.Key, id, item.Number, item.Address, item.Parts, now, before);
			}
			for (std::string const & missed : before) Link_Deliver(*link, missed, id);
			if (taken == LanRoster::TAKE_LINE) {
				Link_Deliver(*link, text, id);
			} else if (taken == LanRoster::TAKE_OWN_NAME && now - told >= 1000) {
				told = now;
				Link_Deliver(*link, ":lan 433 " + item.Parts.Name + " :In use");
			}
		}
	}

	SOCKET left = link->Socket.exchange(INVALID_SOCKET);
	if (left != INVALID_SOCKET) closesocket(left);
	WSACleanup();
}


void Link_Send(LinkType & link, std::string const & line)
{
	std::lock_guard<std::mutex> lock(link.SendLock);
	SOCKET socket = link.Socket;
	if (socket == INVALID_SOCKET) return;
	std::string out = line + "\r\n";
	send(socket, out.c_str(), (int)out.size(), 0);
}


void Link_Step(LinkType & link, std::string const & text)
{
	std::lock_guard<std::mutex> lock(link.StepLock);
	link.Steps.push_back(text);
}


void Link_Run(std::shared_ptr<LinkType> link)
{
	WSADATA data;
	if (WSAStartup(MAKEWORD(1, 1), &data) != 0) {
		Link_Step(*link, "The network is not available.");
		link->Failure = 1;
		return;
	}

	Link_Step(*link, std::string("Looking up ") + IRC_HOST + SHELL_ELLIPSIS);
	hostent * host = gethostbyname(IRC_HOST);
	if (host == nullptr || host->h_addr_list[0] == nullptr) {
		Link_Step(*link, std::string("Could not find ") + IRC_HOST + ". Check the internet connection.");
		link->Failure = 2;
		WSACleanup();
		return;
	}
	in_addr address = *(in_addr *)host->h_addr_list[0];

	// Each port is given a few seconds, as the CnCNet client gives them, before the next.
	SOCKET socket = INVALID_SOCKET;
	unsigned short connected = 0;
	for (unsigned short port : IRC_PORTS) {
		if (link->Stopping) break;
		Link_Step(*link, std::string("Attempting connection to ") + IRC_HOST + ":" + std::to_string(port));
		SOCKET attempt = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
		if (attempt == INVALID_SOCKET) continue;
		sockaddr_in target = {};
		target.sin_family = AF_INET;
		target.sin_port = htons(port);
		target.sin_addr = address;
		u_long nonblocking = 1;
		ioctlsocket(attempt, FIONBIO, &nonblocking);
		connect(attempt, (sockaddr *)&target, sizeof(target));
		fd_set writable;
		fd_set failed;
		FD_ZERO(&writable);
		FD_ZERO(&failed);
		FD_SET(attempt, &writable);
		FD_SET(attempt, &failed);
		timeval wait = {4, 0};
		int ready = select(0, nullptr, &writable, &failed, &wait);
		if (ready > 0 && FD_ISSET(attempt, &writable)) {
			nonblocking = 0;
			ioctlsocket(attempt, FIONBIO, &nonblocking);
			socket = attempt;
			connected = port;
			break;
		}
		Link_Step(*link, std::string("Connecting to port ") + std::to_string(port) + (ready == 0 ? " timed out." : " was refused."));
		closesocket(attempt);
	}
	if (socket == INVALID_SOCKET || link->Stopping) {
		if (socket != INVALID_SOCKET) closesocket(socket);
		Link_Step(*link, "Connecting to CnCNet failed!");
		link->Failure = 3;
		WSACleanup();
		return;
	}
	link->Socket = socket;
	Link_Step(*link, std::string("Connected to ") + inet_ntoa(address) + ":" + std::to_string(connected) + ". Signing in as " + link->Nick + SHELL_ELLIPSIS);

	Link_Send(*link, "USER " + link->User + " 0 * :" + link->Realname);
	Link_Send(*link, "NICK " + link->Nick);

	std::string pending;
	char buffer[4096];
	int last_got = 0;
	bool full = false;
	while (!link->Stopping && !full && pending.size() <= IRC_LINE_LIMIT) {
		int got = recv(socket, buffer, sizeof(buffer), 0);
		last_got = got;
		if (got <= 0) break;
		pending.append(buffer, got);
		size_t end;
		while (!full && (end = pending.find('\n')) != std::string::npos) {
			std::string line = pending.substr(0, end);
			pending.erase(0, end + 1);
			if (!line.empty() && line.back() == '\r') line.pop_back();
			if (line.empty()) continue;
			// The main thread stops reading while the window is in the background, so the
			// reader answers the server's pings itself; a missed one ends the connection.
			if (line.compare(0, 5, "PING ") == 0) {
				Link_Send(*link, "PONG" + line.substr(4));
				continue;
			}
			full = !Link_Deliver(*link, line);
		}
	}

	if (!link->Stopping) {
		if (full || pending.size() > IRC_LINE_LIMIT) {
			DebugString("CnCNet: connection ended here, %s\n", full ? "too many lines were waiting" : "a line had no end");
		} else if (last_got == 0) {
			DebugString("CnCNet: the server closed the connection\n");
		} else {
			DebugString("CnCNet: connection lost (socket error %d)\n", WSAGetLastError());
		}
		link->Failure = 4;
	}
	SOCKET left = link->Socket.exchange(INVALID_SOCKET);
	if (left != INVALID_SOCKET) closesocket(left);
	WSACleanup();
}


//---------------------------------------------------------------------------------------
// Tunnels
//---------------------------------------------------------------------------------------

struct TunnelType
{
	std::string Address;
	int Port = 0;
	std::string Name;
	std::string Country;
	bool Official = false;
	int Clients = 0;
	int MaxClients = 0;
	int Ping = -1;
	int Version = 2;		// The CnCNet tunnel protocol the server speaks: 2 or 3.

	std::string Key(void) const {return(Address + ":" + std::to_string(Port));}
};


struct TunnelJobType
{
	std::mutex Lock;
	std::atomic<bool> Done{false};
	std::vector<TunnelType> Tunnels;
	std::vector<int> Ports;
	std::atomic<bool> PortsDone{false};
};


/// <summary>
/// Reads CnCNet's tunnel list and pings the likely ones, so a room uses a close version 2
/// tunnel. Each line reads address:port;country;code;name;password;clients;max clients;
/// status;latitude;longitude;version;distance.
/// </summary>
void Tunnel_Survey(std::shared_ptr<TunnelJobType> job, bool ping_unofficial)
{
	std::string body = Http_Get(TUNNEL_LIST_HOST, INTERNET_DEFAULT_HTTPS_PORT, TUNNEL_LIST_PATH, true);
	std::vector<TunnelType> tunnels;
	for (std::string line : Split(body, '\n')) {
		if (!line.empty() && line.back() == '\r') line.pop_back();
		std::vector<std::string> parts = Split(line, ';');
		if (parts.size() < 11) continue;
		std::vector<std::string> address = Split(parts[0], ':');
		if (address.size() < 2) continue;
		int version = atoi(parts[10].c_str());
		if ((version != 2 && version != 3) || parts[4] != "0") continue;
		int clients = atoi(parts[5].c_str());
		int most = atoi(parts[6].c_str());
		if (most > 0 && clients >= most) continue;
		TunnelType tunnel;
		tunnel.Address = address[0];
		tunnel.Port = atoi(address[1].c_str());
		tunnel.Name = parts[3];
		tunnel.Country = parts[1];
		tunnel.Clients = clients;
		tunnel.MaxClients = most;
		tunnel.Official = atoi(parts[7].c_str()) == 2;
		tunnel.Version = version;
		tunnels.push_back(tunnel);
		if (tunnels.size() >= RELAY_LIMIT) break;
	}

	// CnCNet's own relays are always pinged, the community's when the player allows it; the
	// pings run side by side so the list is ready in about a second.
	std::vector<std::thread> pingers;
	for (TunnelType & tunnel : tunnels) {
		if (tunnel.Official || ping_unofficial) {
			pingers.emplace_back([&tunnel]() {tunnel.Ping = Ping_Address(tunnel.Address.c_str());});
		}
	}
	for (std::thread & pinger : pingers) {
		pinger.join();
	}
	std::stable_sort(tunnels.begin(), tunnels.end(), [](TunnelType const & a, TunnelType const & b) {
		int pa = a.Ping < 0 ? 100000 : a.Ping;
		int pb = b.Ping < 0 ? 100000 : b.Ping;
		return(pa < pb);
	});

	std::lock_guard<std::mutex> lock(job->Lock);
	job->Tunnels = tunnels;
	job->Done = true;
}


/// <summary>
/// Asks a version 2 tunnel for one port per player. Each player's game talks to the tunnel
/// under its own port, which is how the tunnel tells the players apart.
/// </summary>
void Tunnel_Request_Ports(std::shared_ptr<TunnelJobType> job, std::string address, int port, int count)
{
	std::wstring host(address.begin(), address.end());
	std::wstring path = L"/request?clients=" + std::to_wstring(count);
	std::string body = Http_Get(host.c_str(), (INTERNET_PORT)port, path.c_str(), false);
	std::vector<int> ports;
	for (std::string part : Split(body, ',')) {
		part.erase(std::remove_if(part.begin(), part.end(), [](char ch) {return(!isdigit((unsigned char)ch));}), part.end());
		if (!part.empty()) ports.push_back(atoi(part.c_str()));
	}
	std::lock_guard<std::mutex> lock(job->Lock);
	job->Ports = ports;
	job->PortsDone = true;
}


//---------------------------------------------------------------------------------------
// The client: lobby, game list and rooms
//---------------------------------------------------------------------------------------

enum CnCNetStateType {
	CNC_CONNECTING,
	CNC_REGISTERING,
	CNC_ONLINE,
	CNC_FAILED,
	CNC_IDLE,		// Not connected, and not trying: the player turned connecting off or left.
};

enum RoomStateType {
	ROOM_NONE,
	ROOM_JOINING,
	ROOM_IN,
	ROOM_STARTING,
	ROOM_LAUNCH,
};

// The rule checkboxes, in the order the game options message packs them.
enum RoomCheckType {
	RC_BASES,
	RC_CRATES,
	RC_SHORT,
	RC_FOG,
	RC_BRIDGES,
	RC_REDEPLOY,
	RC_ENGINEER,
	RC_ALLIES,
	RC_TRUCE,
	RC_BUILDOFFALLY,
	RC_FIRESTORM,
	RC_BUILDQUEUES,
	RC_FRIENDLYFIRE,
	RC_SHAREDCREDITS,

	RC_COUNT
};

char const * const RoomCheckName[RC_COUNT] = {
	"Bases", "Crates", "Short game", "Fog of war", "Destroyable bridges", "MCV redeploy",
	"Multi-engineer", "Alliances", "Harvester truce", "Build off ally", "Firestorm", "Multiple build queues", "Friendly fire", "Shared credits"
};

enum RoomDropType {
	RD_CREDITS,
	RD_UNITS,
	RD_TECH,
	RD_SPEED,

	RD_COUNT
};

int const CreditSteps[] = {2500, 5000, 7500, 10000, 15000, 20000, 30000, 50000};
int const CreditStepCount = sizeof(CreditSteps) / sizeof(CreditSteps[0]);

// Someone in the lobby chat, with what the server says about them.
struct ChatUserType
{
	bool Admin = false;		// A channel operator: CnCNet staff.
	bool Voice = false;
	bool Away = false;
	bool OurBuild = false;	// Signed in from this build of the game.
	std::string Ident;
};

struct CnCNetLineType
{
	unsigned Color;
	std::string Text;
};

struct CnCNetGameType
{
	std::string Id;			// What the list keeps it by: its host's name, or the ID Epic gave it.
	std::string Host;
	std::string Room;
	std::string Channel;
	std::string Version;
	std::string Map;
	std::string Mode;
	std::string Tunnel;
	std::vector<std::string> Players;
	int MaxPlayers;
	bool Locked;
	bool Password;
	bool Closed;
	bool Loaded;
	bool Ladder;
	DWORD LastSeen;
	std::string Other;		// The code of another game this room belongs to; empty for this one.
	std::string Key;		// On the local network, the ID of the key that signs for the room.
	bool Friend = false;	// A friend of the player's Epic account is in it.
	std::string Region;		// Broad region of an Epic game's host (NA, EU, SA, APAC, ME, AF), or empty.
};

struct RoomPlayerType
{
	std::string Name;
	bool AI = false;
	int AILevel = 1;	// 0 easy, 1 medium, 2 hard, as the CnCNet client numbers them.
	int Side = 0;		// 0 random, otherwise a room house plus one.
	int Color = 0;		// 0 random, otherwise a color plus one.
	int Start = 0;		// 0 any, otherwise a start position plus one.
	int Team = 0;		// 0 none, otherwise 1 - 4.
	bool OpenSide = false;		// The start under way dealt this side,
	bool OpenColor = false;		// and this color.
	bool Ready = false;
	int Port = 0;
	unsigned TunnelId3 = 0;		// The ID a version 3 tunnel knows this player's machine by.
	std::string Key;			// On the local network, the id of the player's key,
	unsigned long Address = 0;	// and the machine's address, found at the start.
};


class CnCNetClientClass
{
	public:
		CnCNetClientClass(bool lan, bool menu = false, EpicLobbyClass * list = nullptr);
		~CnCNetClientClass(void);

		bool const Lan;
		EpicRoomClass * const Epic;		// The room over an Epic relay this lobby is for. It works as one on a local network does.
		std::string EpicOver;			// Why that room has ended, once it has.
		EpicLobbyClass * const List;	// The games at Epic, when this is their list. Nobody talks in it.
		bool NeedsSignIn = false;		// Epic wants the player to sign in himself.

		void Start(char const * handle, std::vector<int> const & testports = {});
		void Process(void);
		void Say(std::string const & text);
		void Add_Note(std::string const & text) {Add_Log(SHELL_MUTED, text);}
		void Add_Room_Note(std::string const & text) {Room_Log(SHELL_SOFT, text);}

		void Host_Room(std::string const & name, int maxplayers, std::string const & password);
		void Join_Room(CnCNetGameType const & game, std::string const & password);
		void Leave_Room(void);
		void Leave_Room_Now(void);
		void Request_Options(int index, RoomPlayerType const & wanted);
		void Toggle_Ready(void);
		void Add_AI(bool grow_room = false);
		void Remove_Player(int index);
		void Set_Map(int index);
		void Set_Check(int check, bool on);
		void Set_Drop(int drop, int value);
		void Set_Mode(int mode);
		void Set_Ruleset(int ruleset);
		void Set_Time_Limit(int minutes);
		void Set_Horde_Setup(int setup);
		bool Check_Forced(int check, bool & value) const;
		std::string Mode_Field(void) const;
		bool Can_Start(std::string & why) const;
		void Begin_Start(void);
		bool Start_Is_Out(void) const {return(StartRead || State == CNC_FAILED || (Outbox.empty() && GetTickCount() - LastSend >= START_WAIT));}
		bool Game_Joinable(CnCNetGameType const & game, std::string & why) const;
		int My_Index(void) const;
		int Human_Count(void) const;

		CnCNetStateType State;
		std::string Status;
		std::string Nick;
		// The chat on show and who is in it. The other lobbies keep theirs in Lobbies, and
		// trade places with these when the player switches to them.
		std::deque<CnCNetLineType> Log;
		std::map<std::string, ChatUserType, NickLess> Users;
		struct LobbyChatType
		{
			std::deque<CnCNetLineType> Log;
			std::map<std::string, ChatUserType, NickLess> Users;
		};
		std::vector<LobbyChatType> Lobbies;
		CnCNetLobbyLogic::LobbyStateMachine LobbyRouter;
		int Lobby;				// The lobby on show.
		unsigned ChatRevision;	// Counts every change to any lobby's chat, so the screen redraws.
		void Switch_Lobby(int index);
		void Flush_Settings(void);
		int Unread_Count(void) const;
		bool Lobby_Has_Unread(int index) const {return(LobbyRouter.Slot(index).Unread);}
		std::string Lobby_Cycler_Suffix(DWORD now) const {return(LobbyRouter.Cycler_Suffix(State == CNC_ONLINE, now));}
		void Adopt_Chat(CnCNetClientClass const & old);
		std::vector<std::string> Steps;
		bool WasOnline;
		DWORD OnlineSince;
		std::string Toast;		// A private message or invitation to show for a moment.
		DWORD ToastAt = 0;
		void Raise_Toast(std::string const & text) { Toast = text; ToastAt = GetTickCount(); }
		void Keep_Alive(bool on) {Link->KeepAlive = on;}
		void Sync_Other_Games(void);
		void Set_Tunnel(TunnelType const & tunnel);
		bool Pick_Tunnel(void);
		std::vector<TunnelType> Tunnel_List(void);
		bool Shot_Invite(void);
		void Shot_Tunnels(std::vector<TunnelType> const & tunnels) {TunnelJob->Tunnels = tunnels;}	// test only: HoloShotSet=p2a
		bool Tunnels_Ready(void) const {return(TunnelJob->Done);}
		void Refresh_Tunnels(void);
		std::map<std::string, CnCNetGameType> Games;

		std::string InviteCode;
		ULONGLONG InviteUntil = 0;
		ULONGLONG LastReply = 0;
		std::optional<CnCNetInvite::Ticket> Joining;
		std::string JoinProof;
		ULONGLONG LookupUntil = 0;
		ULONGLONG RetryInvite = 0;
		void Find_Invite(std::string const & code);
		void Check_Invite(void);
		void Handle_Invite(std::string const & from, std::string const & body);
		bool Can_Invite(void) const;
		std::string const & Make_Invite(void);
		void Clear_Invites(void);
		bool Channel_In_Use(std::string const & digits) const;

		RoomStateType Room;
		bool Host;
		std::string RoomName;
		std::string RoomChannel;
		std::string RoomKey;
		std::string RoomHost;
		std::string RoomHostKey;	// On the local network, the id of the key the room's host signs with.
		std::string RoomSecret;		// A random value only the people in a CnCNet room are told, for its Discord lobby.
		bool RoomPassworded;
		int RoomMax;
		int GrownSeats;		// Seats Add_AI added past the size the room was made with (a Discord match room).
		std::vector<RoomPlayerType> Players;
		std::deque<CnCNetLineType> RoomLog;
		bool Checks[RC_COUNT];
		int Drops[RD_COUNT];
		int Mode;			// Index into the game mode list.
		int Ruleset;		// RulesetType
		int TimeLimit;		// Minutes, 0 for none, -1 for the mode's own (GameModes::Time_Limit).
		int HordeSetup;		// Horde Defence's rows (HordeWave::Setup_Pack), -1 for the mode's own.
		int MapIndex;
		std::string MapHash;
		std::string MapName;
		int Seed;
		int GameID;
		TunnelType Tunnel;
		bool TunnelKnown;

	private:
		void Send(std::string const & line, bool urgent = false);
		void Pump_Sends(void);
		void Flush_Sends(void);
		void Shrink_Grown_Room(void);
		void Handle(std::string const & line, std::string const & key = std::string());
		void Handle_Game(std::string const & host, std::string const & text, std::string const & other = std::string(), std::string const & key = std::string(), EpicLobbyClass::GameType const * epic = nullptr);
		bool Command(std::string const & text);
		std::set<std::string> OtherChannels;
		std::deque<InboxLineType> Pending;	// Lines from the server not handled yet.
		void Handle_Room_Command(std::string const & from, std::string const & body, std::string const & key);
		void Add_Log(unsigned color, std::string const & text);
		void Lobby_Log(int lobby, unsigned color, std::string const & text);
		std::deque<CnCNetLineType> & Lobby_Lines(int lobby) {return(lobby == Lobby ? Log : Lobbies[lobby].Log);}
		std::map<std::string, ChatUserType, NickLess> & Lobby_Users(int lobby) {return(lobby == Lobby ? Users : Lobbies[lobby].Users);}
		void Send_Lobby_Join(int lobby);
		void Room_Log(unsigned color, std::string const & text);
		void Room_CTCP(std::string const & body);
		void Broadcast_Players(void);
		void Broadcast_Options(void);
		void Broadcast_Tunnel(void);
		void Broadcast_Game(void);
		void Apply_Players(std::string const & body);
		void Apply_Options(std::string const & body);
		void Apply_Seat(int index, RoomPlayerType const & wanted);
		void Clear_Ready(void);
		void Reset_Room(void);
		void Launch(void);
		bool Call_Off_Start(void);
		bool Write_Spawn(std::string & fault);
		int Free_Color(int except) const;

		// A room starts on this machine only once its player has said ready in it.
		bool SaidReady;
		bool TookBack;		// The player took that back; the host has not confirmed it yet.
		bool Agreed_To_Start(void);
		void Leave_Room_With(std::string const & why);

		// The seats and rules as the host last sent them, to tell whether a start goes with them,
		// and the start itself.
		std::string PlayersText;
		std::string OptionsText;
		std::string StartText;
		std::string State_Digest(void) const;

		// The operators of a CnCNet room's channel, from the list of names sent on joining it.
		std::set<std::string, NickLess> RoomOps;
		void Find_Room_Host(void);
		void Open_Own_Room(void);
		void Seat_Guest(std::string const & name, std::string const & key);
		void Renew_Room_Secret(void);
		DWORD RoomSecretAt;
		bool RoomSecretStale;	// Someone who knows it has left.

		std::shared_ptr<LinkType> Link;
		std::shared_ptr<TunnelJobType> TunnelJob;
		bool SurveyStarted = false;
		std::deque<std::string> Outbox;
		DWORD LastSend;
		int SendCredit;
		uint32_t LastCredit;
		bool StartRead = true;		// The server has read this host's start.
		DWORD LastBroadcast;
		bool BroadcastSoon;
		bool Joined;
		bool SettingsDirty;
		DWORD SettingsSaveAt;

		// The local network has no server: its host is a room's door, and the start hands over the match's keys.
		void Lan_Send(std::string const & line);
		void Lan_Deliver(std::string const & line);
		void Ask_To_Join(void);
		void Answer_Guest(std::string const & name, std::string const & key, std::string const & proof, std::string const & asked);
		std::string Password_Proof(std::string const & id);
		bool Lan_Rename(std::string const & nick);
		bool Everyone_Known(std::string & why, bool anew);
		std::set<std::string> KnownSeats;	// Those found in order: name and key.
		bool Hand_Over_Keys(std::string & fault);
		void Epic_Step(DWORD now);
		void Epic_Listen(void);
		void Note_Epic_Players(void);
		void Note_Accounts(void);
		void Put_Out_Strays(DWORD now);
		void List_Step(void);
		int ListRevision = 0;
		bool EpicEntered = false;
		DWORD EpicSince = 0;
		std::set<std::string> Accounted;			// Whose account name has been looked at, by key ID.
		std::map<std::string, DWORD> Strays;		// Since when somebody in the Epic room has had no seat, by key ID.
		DWORD LastHeartbeat;
		bool HeartbeatSoon = false;	// Somebody has come into the room, and needs this machine's addresses.
		DWORD JoinSince;
		DWORD LastJoinAsk;
		DWORD HostHeard = 0;		// When the room's host last said something in it.
};


CnCNetClientClass::CnCNetClientClass(bool lan, bool menu, EpicLobbyClass * list) :
	Lan(lan),
	Epic(lan && list == nullptr ? EpicRoom.get() : nullptr),
	List(list),
	State(CNC_CONNECTING),
	Status("CONNECTING"),
	Nick(),
	Log(),
	Users(),
	Lobbies(CHAT_LOBBY_COUNT),
	LobbyRouter(0),
	Lobby(0),
	ChatRevision(0),
	Steps(),
	WasOnline(false),
	OnlineSince(0),
	Games(),
	Room(ROOM_NONE),
	Host(false),
	RoomPassworded(false),
	RoomMax(8),
	GrownSeats(0),
	MapIndex(-1),
	Seed(0),
	GameID(0),
	Tunnel(),
	TunnelKnown(false),
	Link(std::make_shared<LinkType>()),
	TunnelJob(std::make_shared<TunnelJobType>()),
	Outbox(),
	LastSend(0),
	SendCredit(SEND_BURST),
	LastCredit(0),
	LastBroadcast(0),
	BroadcastSoon(false),
	Joined(false),
	SettingsDirty(false),
	SettingsSaveAt(0),
	LastHeartbeat(0),
	JoinSince(0),
	LastJoinAsk(0)
{
	Keep_Alive(menu);
	Reset_Room();

	// The local network has one chat; online, the lobby picked last time is shown again.
	if (!Lan) {
		Lobby = Chat_Lobby_Index(Settings.ChatLobby);
		if (Lobby < 0) Lobby = GENERAL_LOBBY;
	}
	LobbyRouter.Set_Active(Lobby);
}


CnCNetClientClass::~CnCNetClientClass(void)
{
	// The worker is left to finish on its own: closing the socket ends its read, and one still
	// connecting gives up when it sees the stop.
	if (Lan) {
		Lan_Broadcast(*Link, ":" + Nick + "!lan QUIT :Leaving");
	}
	Link->Stopping = true;
	SOCKET socket = Link->Socket.exchange(INVALID_SOCKET);
	if (socket != INVALID_SOCKET && Lan) {
		closesocket(socket);
	} else if (socket != INVALID_SOCKET) {
		// Saying goodbye can stall for seconds on a busy link, so it is left to a thread of its
		// own and the menu comes back at once.
		std::thread([socket]() {
			u_long nonblocking = 1;
			ioctlsocket(socket, FIONBIO, &nonblocking);
			std::string quit = "QUIT :Leaving\r\n";
			send(socket, quit.c_str(), (int)quit.size(), 0);
			shutdown(socket, 2);
			closesocket(socket);
		}).detach();
	}
}


void CnCNetClientClass::Reset_Room(void)
{
	// A guest took the host's relay; back in the lobby the player's own pick applies again.
	if (Room != ROOM_NONE && !Host) TunnelKnown = false;
	Room = ROOM_NONE;
	Host = false;
	RoomName.clear();
	RoomChannel.clear();
	RoomKey.clear();
	RoomHost.clear();
	RoomHostKey.clear();
	RoomSecret.clear();
	RoomSecretAt = 0;
	RoomSecretStale = false;
	RoomOps.clear();
	SaidReady = false;
	TookBack = false;
	PlayersText.clear();
	OptionsText.clear();
	StartText.clear();
	KnownSeats.clear();
	RoomPassworded = false;
	RoomMax = 8;
	GrownSeats = 0;
	Players.clear();
	RoomLog.clear();
	for (bool & check : Checks) check = false;
	Checks[RC_BASES] = true;
	Checks[RC_CRATES] = true;
	Checks[RC_BRIDGES] = true;
	Checks[RC_REDEPLOY] = true;
	Checks[RC_BUILDQUEUES] = true;
	Checks[RC_FRIENDLYFIRE] = true;

	// A room starts as the game this player hosted last, on this kind of lobby.
	Checks[RC_FIRESTORM] = (Lan ? Settings.LanRoomFirestorm : Settings.RoomFirestorm) && Addon_Installed(ADDON_FIRESTORM);
	if (!Link->KeepAlive) Apply_Room_Game(Checks[RC_FIRESTORM]);
	Drops[RD_CREDITS] = 3;
	Drops[RD_UNITS] = 0;
	Drops[RD_TECH] = 10;
	Drops[RD_SPEED] = 0;
	Mode = 0;
	Ruleset = RULESET_DEFINITIVE;
	TimeLimit = -1;
	HordeSetup = -1;
	MapIndex = -1;
	MapHash.clear();
	MapName.clear();
	Seed = 0;
	GameID = 0;
	BroadcastSoon = false;
	Clear_Invites();
}


void CnCNetClientClass::Start(char const * handle, std::vector<int> const & testports)
{
	Nick = Make_Nick(handle);
	Link->TestPorts = testports;

	// The CnCNet client names a machine by a short hash after the game's code.
	char computer[MAX_COMPUTERNAME_LENGTH + 1] = "";
	DWORD size = sizeof(computer);
	GetComputerNameA(computer, &size);
	std::string hash = Sha1_Hex(computer, strlen(computer));
	Link->User = std::string("ts.") + hash.substr(0, 6);
	Link->Realname = Game_Version() + " ts CnCNet";
	Link->Nick = Nick;

	if (Lan) {
		Status = "STARTING";
		Link->Lan = true;
		Link->Roster.Take_Own_Name(Nick);
		if (List) return;
		if (Epic) {
			EpicSince = GetTickCount();
			Link->Keys.Swap(Epic->Keys);
			Epic_Listen();
			return;
		}
		if (!Link->Keys.Create()) {
			Link->Failure = 5;
			return;
		}
		DebugString("LAN: listening as %s\n", Nick.c_str());
		std::thread(Lan_Run, Link).detach();
		return;
	}

	DebugString("CnCNet: connecting as %s\n", Nick.c_str());
	std::thread(Link_Run, Link).detach();
}


// The relay helper opens its port once Epic knows the room, which can take a moment.
void CnCNetClientClass::Epic_Listen(void)
{
	Link->RelayPort = Epic->Port();
	if (Link->RelayPort == 0) return;
	Link->RelayID = Epic->Own_Lobby();
	Link->RelayPeer = Epic->Receiver();
	Note_Epic_Players();
	DebugString("Epic room: listening as %s\n", Nick.c_str());
	std::thread(Lan_Run, Link).detach();
}


/// <summary>
/// Puts a line in this machine's own inbox, as the server echoes joins, parts, kicks and
/// name changes back to the one who made them.
/// </summary>
void CnCNetClientClass::Lan_Deliver(std::string const & line)
{
	Link_Deliver(*Link, line, Link->Keys.ID());
}


/// <summary>
/// Turns a line meant for an IRC server into what the local network carries. There is no
/// server to keep a room's door, so a guest asks the host to be let in, and the host
/// announces the join for it.
/// </summary>
void CnCNetClientClass::Lan_Send(std::string const & line)
{
	std::vector<std::string> words = Split(line, ' ');
	std::string const & command = words[0];
	if (command == "MODE" || command == "TOPIC" || command == "PONG" || command == "USER" || command == "QUIT") {
		return;
	}
	std::string prefix = ":" + Nick + "!lan ";
	if (command == "JOIN" && words.size() >= 2 && stricmp(words[1].c_str(), CHAT_CHANNEL) != 0 && stricmp(words[1].c_str(), GAMES_CHANNEL) != 0) {
		// The password stays on this machine, whoever joins.
		if (Host) {
			Lan_Deliver(prefix + "JOIN " + words[1]);
		} else {
			JoinSince = GetTickCount();
			Ask_To_Join();
		}
		return;
	}
	Lan_Broadcast(*Link, prefix + line);
	if (command == "JOIN" || command == "PART" || command == "KICK" || command == "NICK") {
		Lan_Deliver(prefix + line);
	}
}


/// <summary>
/// Asks a room's host on the local network to be let in. Asked again until it answers.
/// </summary>
void CnCNetClientClass::Ask_To_Join(void)
{
	LastJoinAsk = GetTickCount();
	std::string const proof = RoomPassworded ? Password_Proof(RoomHostKey) : std::string("-");
	if (proof.empty()) return;
	Lan_Broadcast(*Link, ":" + Nick + "!lan LJOIN " + RoomChannel + " " + RoomHostKey + " " + proof + " " + std::to_string(JoinSince));
}


// What stands for the room's password between this machine and the one with the given key.
std::string CnCNetClientClass::Password_Proof(std::string const & id)
{
	LanRoster::EntryType peer;
	LanKeys::SecretType secret;
	if (!Lan_Peer(*Link, id, peer) || !Link->Keys.Share(peer.Key, secret)) return(std::string());
	return(LanKeys::Password_Proof(secret, RoomChannel, RoomKey));
}


/// <summary>
/// The host answers a guest at the door, as an IRC server would: it lets it in or says why not. The
/// answer repeats the number of the question.
/// </summary>
void CnCNetClientClass::Answer_Guest(std::string const & name, std::string const & key, std::string const & proof, std::string const & asked)
{
	std::string const prefix = ":" + Nick + "!lan ";
	std::string const about = " " + name + " " + RoomChannel + " " + asked;
	auto const seat = std::find_if(Players.begin(), Players.end(), [&](RoomPlayerType const & player) {return(!player.AI && player.Key == key);});
	bool const seated = seat != Players.end();
	if (!seated && RoomPassworded) {
		std::string const wanted = Password_Proof(key);
		if (wanted.empty() || proof != wanted) {
			Lan_Broadcast(*Link, prefix + "475" + about + " :Wrong password");
			return;
		}
	}
	if (!seated && (int)Players.size() >= RoomMax) {
		Lan_Broadcast(*Link, prefix + "471" + about + " :Full");
		return;
	}
	Lan_Broadcast(*Link, prefix + "ADMIT" + about + " " + key);
	if (seated) {
		// The first answer got lost, and so may have what followed it; or he had left and comes back.
		seat->Ready = false;
		Broadcast_Options();
		Broadcast_Players();
		return;
	}
	Room_Log(SHELL_SOFT, name + " joined.");
	Seat_Guest(name, key);
	HeartbeatSoon = true;
}


// Gives a newcomer a seat in the host's room; his key is known on the local network only.
void CnCNetClientClass::Seat_Guest(std::string const & name, std::string const & key)
{
	RoomPlayerType guest;
	guest.Name = name;
	guest.Key = key;
	guest.Color = Free_Color(-1) + 1;
	Players.insert(Players.begin() + Human_Count(), guest);
	Clear_Ready();
	Broadcast_Options();
	Broadcast_Players();
	Broadcast_Tunnel();
	BroadcastSoon = true;
}


/// <summary>
/// Queues a line for the server. GameSurge drops a client that talks too fast, so lines go
/// out spaced and a room state line still waiting is replaced by a newer one; replies the
/// server is waiting on go at once.
/// </summary>
void CnCNetClientClass::Send(std::string const & line, bool urgent)
{
	if (Lan) {
		Lan_Send(line);
		return;
	}
	if (urgent) {
		Link_Send(*Link, line);
		return;
	}
	std::string const key = CnCNetPacing::Replace_Key(line);
	if (!key.empty()) {
		for (std::string & queued : Outbox) {
			if (queued.compare(0, key.size(), key) == 0) {
				queued = line;
				return;
			}
		}
	}
	Outbox.push_back(line);
}


void CnCNetClientClass::Pump_Sends(void)
{
	DWORD const now = GetTickCount();
	CnCNetPacing::Refill(SendCredit, LastCredit, (uint32_t)now, SEND_BURST, (uint32_t)SEND_CREDIT_MS);
	if (!Outbox.empty() && SendCredit > 0 && now - LastSend >= SEND_SPACING) {
		SendCredit -= CnCNetPacing::Line_Cost(Outbox.front());
		Link_Send(*Link, Outbox.front());
		Outbox.pop_front();
		LastSend = now;
	}
}


/// <summary>
/// Leaves the room without waiting on the queue, since the lobby may be closed next while the connection
/// stays: lines still queued for the room are dropped, and the room's last words (closed in the game
/// list, PART) go out at once. The main thread does not sleep; other lines keep their place.
/// </summary>
void CnCNetClientClass::Leave_Room_Now(void)
{
	if (Room == ROOM_NONE || Room == ROOM_LAUNCH) return;
	if (Lan) {
		// Nothing waits there.
		Leave_Room();
		return;
	}
	std::string const channel = RoomChannel;
	Clear_Invites();
	std::deque<std::string> waiting;
	waiting.swap(Outbox);
	Leave_Room();
	std::deque<std::string> leaving;
	leaving.swap(Outbox);
	CnCNetPacing::Drop_Left_Room(waiting, channel, leaving);
	Outbox.swap(waiting);
	// They count against the burst allowance, so the next queued line waits its turn.
	for (std::string const & line : leaving) {
		Link_Send(*Link, line);
		SendCredit -= CnCNetPacing::Line_Cost(line);
	}
}


void CnCNetClientClass::Flush_Sends(void)
{
	while (!Outbox.empty()) {
		DWORD wait = GetTickCount() - LastSend;
		if (wait < SEND_SPACING) Sleep(SEND_SPACING - wait);
		Link_Send(*Link, Outbox.front());
		Outbox.pop_front();
		LastSend = GetTickCount();
	}
}


void CnCNetClientClass::Add_Log(unsigned color, std::string const & text)
{
	Log.push_back({color, text});
	while (Log.size() > LOG_LIMIT) Log.pop_front();
	ChatRevision++;
}


/// <summary>
/// Puts a line in one lobby's chat, whether that lobby is on show or not.
/// </summary>
void CnCNetClientClass::Lobby_Log(int lobby, unsigned color, std::string const & text)
{
	std::deque<CnCNetLineType> & lines = Lobby_Lines(lobby);
	lines.push_back({color, text});
	while (lines.size() > LOG_LIMIT) lines.pop_front();
	ChatRevision++;
}


void CnCNetClientClass::Send_Lobby_Join(int lobby)
{
	if (Lan || lobby < 0 || lobby >= CHAT_LOBBY_COUNT) return;
	LobbyRouter.Mark_Sending(lobby);
	DebugString("CnCNet: sending JOIN %s (%s)\n", CHAT_LOBBIES[lobby].Name, CHAT_LOBBIES[lobby].Channel);
	Send(std::string("JOIN ") + CHAT_LOBBIES[lobby].Channel + " " + CHAT_KEY);
	if (lobby > 0) {
		Lobby_Log(lobby, SHELL_SOFT, std::string("Joining ") + CHAT_LOBBIES[lobby].Name + SHELL_ELLIPSIS);
	}
}


void CnCNetClientClass::Flush_Settings(void)
{
	if (SettingsDirty) {
		SettingsDirty = false;
		Save_Settings();
	}
}


/// <summary>
/// Shows another chat lobby. The lobby is joined the first time after a short settle delay
/// and stays joined, so coming back to it is instant and its chat is kept.
/// </summary>
void CnCNetClientClass::Switch_Lobby(int index)
{
	if (Lan || index < 0 || index >= CHAT_LOBBY_COUNT || index == Lobby) return;
	DWORD const now = GetTickCount();
	std::swap(Log, Lobbies[Lobby].Log);
	std::swap(Users, Lobbies[Lobby].Users);
	LobbyRouter.Switch(index, now);
	Lobby = LobbyRouter.Active();
	std::swap(Log, Lobbies[Lobby].Log);
	std::swap(Users, Lobbies[Lobby].Users);
	ChatRevision++;

	Settings.ChatLobby = CHAT_LOBBIES[Lobby].Channel;
	SettingsDirty = true;
	SettingsSaveAt = now + CnCNetLobbyLogic::JOIN_DEBOUNCE_MS;

	DebugString("CnCNet: switched chat lobby to %s (%s), state=%d\n",
		CHAT_LOBBIES[Lobby].Name, CHAT_LOBBIES[Lobby].Channel, (int)LobbyRouter.Slot(Lobby).State);
}


int CnCNetClientClass::Unread_Count(void) const
{
	return(LobbyRouter.Unread_Count());
}


/// <summary>
/// Takes over the chat of the connection this one replaces: every lobby's lines, and the
/// active lobby selection.
/// </summary>
void CnCNetClientClass::Adopt_Chat(CnCNetClientClass const & old)
{
	for (int index = 0; index < CHAT_LOBBY_COUNT && index < (int)old.Lobbies.size(); index++) {
		Lobby_Lines(index) = index == old.Lobby ? old.Log : old.Lobbies[index].Log;
	}
	if (!Lan && old.Lobby != Lobby && old.Lobby >= 0 && old.Lobby < CHAT_LOBBY_COUNT) {
		std::swap(Log, Lobbies[Lobby].Log);
		std::swap(Users, Lobbies[Lobby].Users);
		LobbyRouter.Set_Active(old.Lobby);
		Lobby = LobbyRouter.Active();
		std::swap(Log, Lobbies[Lobby].Log);
		std::swap(Users, Lobbies[Lobby].Users);
	}
	ChatRevision++;
}


void CnCNetClientClass::Room_Log(unsigned color, std::string const & text)
{
	RoomLog.push_back({color, text});
	while (RoomLog.size() > LOG_LIMIT) RoomLog.pop_front();
}


void CnCNetClientClass::Room_CTCP(std::string const & body)
{
	if (RoomChannel.empty()) return;
	Send("NOTICE " + RoomChannel + " :\x01" + body + "\x01");
}


/// <summary>
/// Takes another name on the local network. It is this machine's own before anybody hears of it.
/// </summary>
/// <returns>bool; False while another player there holds the name.</returns>
bool CnCNetClientClass::Lan_Rename(std::string const & nick)
{
	{
		std::lock_guard<std::mutex> lock(Link->PeerLock);
		if (!Link->Roster.Take_Own_Name(nick)) return(false);
	}
	std::string const line = ":" + Nick + "!lan NICK " + nick;
	Lan_Broadcast(*Link, line);
	Handle(line, Link->Keys.ID());
	return(true);
}


void CnCNetClientClass::Say(std::string const & text)
{
	if (text.find("TSJ2C-") != text.npos || text.find("TSJ1E-") != text.npos) {
		Raise_Toast("Share invite codes privately.");
		return;
	}
	if (!text.empty() && text[0] == '/' && Command(text)) return;
	if (State != CNC_ONLINE || text.empty()) return;
	if (Room == ROOM_IN || Room == ROOM_STARTING || Room == ROOM_LAUNCH) {
		Send("PRIVMSG " + RoomChannel + " :" + text);
		Room_Log(SHELL_GREEN, "[" + Nick + "] " + text);
		if (!Lan && DiscordSocial::Bridge_Installed() && DiscordSocial::Auth_State().Connected) {
			DiscordSocial::Room_Lobby_Send_Chat(text);
		}
		return;
	}

	CnCNetLobbyLogic::LobbySlotType const & slot = LobbyRouter.Slot(Lobby);
	if (slot.State == CnCNetLobbyLogic::LOBBY_FAILED) {
		Add_Log(SHELL_RED, std::string("Could not join this chat: ") + slot.FailureReason);
	} else if (slot.State == CnCNetLobbyLogic::LOBBY_THROTTLED) {
		int const wait = LobbyRouter.Remaining_Wait_Seconds(Lobby, GetTickCount());
		Add_Log(SHELL_AMBER, "Waiting to join this chat" + (wait > 0 ? " (" + std::to_string(wait) + "s)" : std::string()) + ".");
	} else if (slot.State != CnCNetLobbyLogic::LOBBY_JOINED) {
		Add_Log(SHELL_AMBER, "Still joining this chat. Try again in a moment.");
	} else {
		Send(std::string("PRIVMSG ") + CHAT_LOBBIES[Lobby].Channel + " :" + text);
		Add_Log(SHELL_GREEN, "[" + Nick + "] " + text);
	}
}


/// <summary>
/// Carries out a chat command: /msg, /friend, /unfriend, /invite and /help.
/// </summary>
/// <returns>bool; Was the text a command this lobby knows?</returns>
bool CnCNetClientClass::Command(std::string const & text)
{
	size_t space = text.find(' ');
	std::string verb = text.substr(1, space == std::string::npos ? std::string::npos : space - 1);
	std::string rest = space == std::string::npos ? std::string() : text.substr(space + 1);
	size_t gap = rest.find(' ');
	std::string who = rest.substr(0, gap);
	std::string after = gap == std::string::npos ? std::string() : rest.substr(gap + 1);
	for (char & ch : verb) ch = (char)tolower((unsigned char)ch);

	if (verb == "help") {
		Add_Log(SHELL_BLUE, "/msg NAME TEXT sends a private message. /friend NAME and /unfriend NAME keep your friends list. /invite NAME asks someone into your game.");
		return(true);
	}
	if (verb == "msg" || verb == "m") {
		if (who.empty() || after.empty()) { Add_Log(SHELL_AMBER, "Use /msg NAME TEXT."); return(true); }
		if (State != CNC_ONLINE) return(true);
		Send("PRIVMSG " + who + " :" + after);
		Add_Log(SHELL_GREEN, "[to " + who + "] " + after);
		return(true);
	}
	if (verb == "friend" || verb == "unfriend") {
		if (who.empty()) { Add_Log(SHELL_AMBER, "Use /" + verb + " NAME."); return(true); }
		auto found = std::find_if(Settings.Friends.begin(), Settings.Friends.end(), [&](std::string const & name) {return(_stricmp(name.c_str(), who.c_str()) == 0);});
		if (verb == "friend" && found == Settings.Friends.end()) {
			Settings.Friends.push_back(who);
			Add_Log(SHELL_BLUE, who + " is now on your friends list.");
		} else if (verb == "unfriend" && found != Settings.Friends.end()) {
			Settings.Friends.erase(found);
			Add_Log(SHELL_BLUE, who + " is off your friends list.");
		}
		Save_Settings();
		return(true);
	}
	if (verb == "invite") {
		if (who.empty()) { Add_Log(SHELL_AMBER, "Use /invite NAME."); return(true); }
		if (Room != ROOM_IN || RoomChannel.empty()) { Add_Log(SHELL_AMBER, "Host or join a game first."); return(true); }
		Send("PRIVMSG " + who + " :\x01INVITE " + RoomChannel + ";" + RoomName + ";\x01");
		Room_Log(SHELL_BLUE, "Invited " + who + ".");
		return(true);
	}
	return(false);
}


/// <summary>
/// Joins the game lists of the other games the player wants to see, and leaves the rest.
/// </summary>
void CnCNetClientClass::Sync_Other_Games(void)
{
	if (Lan || State != CNC_ONLINE) return;
	for (CnCNetOtherGameType const & other : CnCNet_Other_Games()) {
		std::string channel = other.Channel;
		for (char & ch : channel) ch = (char)tolower((unsigned char)ch);
		bool wanted = Settings.Shows_Game(other.Code);
		bool joined = OtherChannels.count(channel) > 0;
		if (wanted && !joined) {
			Send("JOIN " + channel);
			OtherChannels.insert(channel);
		} else if (!wanted && joined) {
			Send("PART " + channel);
			OtherChannels.erase(channel);
			for (auto it = Games.begin(); it != Games.end();) {
				if (it->second.Other == other.Code) it = Games.erase(it);
				else ++it;
			}
		}
	}
}


int CnCNetClientClass::Human_Count(void) const
{
	int humans = 0;
	for (RoomPlayerType const & player : Players) if (!player.AI) humans++;
	return(humans);
}


void CnCNetClientClass::Process(void)
{
	if (List) {
		List_Step();
		return;
	}
	Link->Stepped = GetTickCount();
	{
		std::lock_guard<std::mutex> lock(Link->InboxLock);
		while (!Link->Inbox.empty() && Pending.size() < INBOX_LIMIT) {
			Pending.push_back(std::move(Link->Inbox.front()));
			Link->Inbox.pop_front();
		}
	}
	{
		std::lock_guard<std::mutex> lock(Link->StepLock);
		for (std::string const & step : Link->Steps) Steps.push_back(step);
		Link->Steps.clear();
	}
	// Joining the lobby brings hundreds of lines at once; they are worked through a slice per
	// frame so the screen keeps answering.
	DWORD started = GetTickCount();
	DWORD const budget = Link->KeepAlive ? 2 : 12;
	while (!Pending.empty() && GetTickCount() - started < budget) {
		InboxLineType line = std::move(Pending.front());
		Pending.pop_front();
		Handle(line.Text, line.Key);
	}
	// A start goes out only while the connection stands, and after everything that has come in.
	if (!Lan && (!InviteCode.empty() || Joining)) Check_Invite();
	if (Link->Failure == 0 && (Room != ROOM_LAUNCH || Pending.empty())) Pump_Sends();

	int failure = Link->Failure;
	if (failure != 0 && State != CNC_FAILED) {
		State = CNC_FAILED;
		char const * const reasons[] = {"", "NETWORK UNAVAILABLE", "SERVER NOT FOUND", "COULD NOT CONNECT", "CONNECTION LOST"};
		Status = reasons[std::clamp(failure, 0, 4)];
		if (failure == 4) {
			Steps.push_back("You have disconnected from CnCNet.");
		}
		if (Lan && failure == 5) {
			Status = "NOT AVAILABLE";
			Add_Log(SHELL_RED, "Windows could not make the keys this lobby signs with, so it stays closed.");
		} else if (Lan) {
			Status = "NETWORK UNAVAILABLE";
			Add_Log(SHELL_RED, "The local network could not be opened. Another program may be using port " + std::to_string(Settings.LanLobbyPort) + ".");
		} else {
			Add_Log(SHELL_RED, "Disconnected from CnCNet: " + Status);
		}
		if (Lan) Steps.push_back(Log.back().Text);
		DebugString("CnCNet: link failed (%d)\n", failure);
		// A start that still waits here has reached nobody.
		if (Room != ROOM_LAUNCH || Call_Off_Start()) Reset_Room();
	}

	DWORD now = GetTickCount();
	if (!Lan) {
		for (int lobby : LobbyRouter.Poll_Due_Joins(State == CNC_ONLINE, now)) {
			Send_Lobby_Join(lobby);
		}
		if (SettingsDirty && static_cast<int32_t>(now - SettingsSaveAt) >= 0) {
			Flush_Settings();
		}
	}
	DWORD timeout = Lan ? LAN_GAME_TIMEOUT : GAME_TIMEOUT;
	for (auto it = Games.begin(); it != Games.end();) {
		if (now - it->second.LastSeen > timeout) it = Games.erase(it);
		else ++it;
	}

	// On the local network each machine says it is still there and at which addresses, and one that stops is gone.
	if (Lan && State == CNC_ONLINE) {
		if (now - LastHeartbeat >= (HeartbeatSoon ? LAN_HEARTBEAT_SOON : LAN_HEARTBEAT)) {
			LastHeartbeat = now;
			HeartbeatSoon = false;
			Lan_Broadcast(*Link, ":" + Nick + "!lan JOIN " + CHAT_CHANNEL + " " + LanRoster::Format_Addresses(Own_Addresses(*Link)));
		}
		if (Room == ROOM_JOINING && !Host) {
			if (now - JoinSince >= LAN_JOIN_WAIT) {
				Add_Log(SHELL_RED, "Could not join: The game did not answer.");
				Leave_Room();
			} else if (now - LastJoinAsk >= LAN_JOIN_REPEAT) {
				Ask_To_Join();
			}
		}
		// A host repeats his room's state every few seconds, so one who says nothing for so long has closed it.
		if (Room == ROOM_IN && !Host && Pending.empty() && now - HostHeard >= LAN_JOIN_WAIT) {
			Leave_Room_With("The host has closed the game.");
		}
	}

	if (Epic) Epic_Step(now);

	// The main menu needs only the game list. Relay probes wait for an open lobby.
	if (!Lan && !Link->KeepAlive && !SurveyStarted && State != CNC_IDLE && State != CNC_FAILED) {
		Refresh_Tunnels();
	}

	// The host's room takes the closest tunnel once the survey is in.
	if (!Lan && TunnelJob->Done && !TunnelKnown && (Room == ROOM_NONE || Host)) {
		Pick_Tunnel();
		if (TunnelKnown && Host && Room == ROOM_IN) {
			Broadcast_Tunnel();
			BroadcastSoon = true;
		}
	}

	// The host keeps its room on the game list.
	if (Host && Room == ROOM_IN) {
		DWORD interval = Lan ? LAN_BROADCAST_INTERVAL : BROADCAST_INTERVAL;
		DWORD soon = Lan ? 300 : 4000;
		if (now - LastBroadcast >= interval || (BroadcastSoon && now - LastBroadcast >= soon)) {
			Broadcast_Game();
			if (Lan) {
				// Lines can get lost there, so the guests hear the room's state again too.
				Broadcast_Options();
				Broadcast_Players();
			}
		}
		// A new value waits until the lines that remove somebody have gone out.
		if (RoomSecretStale && Outbox.empty() && now - RoomSecretAt >= ROOM_SECRET_INTERVAL) {
			Renew_Room_Secret();
			Broadcast_Options();
		}
	}

	// The host is waiting on the tunnel for the players' ports.
	if (Room == ROOM_STARTING && Host && TunnelJob->PortsDone) {
		std::vector<int> ports;
		{
			std::lock_guard<std::mutex> lock(TunnelJob->Lock);
			ports = TunnelJob->Ports;
		}
		TunnelJob->PortsDone = false;
		if ((int)ports.size() < Human_Count()) {
			Call_Off_Start();
			Broadcast_Players();
			std::string why;
			Room_Log(SHELL_RED, Can_Start(why) ? "The tunnel server did not answer. Try starting again." : "Somebody came in meanwhile. Everybody has to say ready again.");
			return;
		}
		std::string message = "STARTV2 " + std::to_string(GameID);
		int at = 0;
		for (RoomPlayerType & player : Players) {
			if (player.AI) continue;
			player.Port = ports[at++];
			message += ";" + player.Name + ";" + Tunnel.Address + ":" + std::to_string(player.Port);
		}
		Room_CTCP(message);
		Launch();
	}
}


/// <summary>
/// Handles one line of the lobby. On the local network the key says who signed it: another
/// machine's, this machine's own, or none for what the link itself reports. The link has already
/// seen to it that the name in front belongs to that key.
/// </summary>
void CnCNetClientClass::Handle(std::string const & raw, std::string const & key)
{
	std::string line = raw;
	std::string prefix;
	if (!line.empty() && line[0] == ':') {
		size_t space = line.find(' ');
		prefix = line.substr(1, space == std::string::npos ? std::string::npos : space - 1);
		line = space == std::string::npos ? std::string() : line.substr(space + 1);
	}
	std::string trailing;
	bool hastrailing = false;
	size_t colon = line.find(" :");
	if (colon != std::string::npos) {
		trailing = line.substr(colon + 2);
		line = line.substr(0, colon);
		hastrailing = true;
	} else if (!line.empty() && line[0] == ':') {
		trailing = line.substr(1);
		line.clear();
		hastrailing = true;
	}
	std::vector<std::string> params;
	for (std::string const & part : Split(line, ' ')) {
		if (!part.empty()) params.push_back(part);
	}
	if (params.empty()) return;
	std::string command = params[0];
	params.erase(params.begin());
	std::string from = prefix.substr(0, prefix.find('!'));
	std::string first = !params.empty() ? params[0] : (hastrailing ? trailing : std::string());

	// Nobody else speaks for this machine.
	if (Lan && Same_Nick(from, Nick) && LanRoster::Is_Network_Command(command) && key != Link->Keys.ID()) return;

	// A guest on the local network asks to be let into a room, and the room's host answers it.
	if (command == "LJOIN") {
		if (Lan && Host && Room == ROOM_IN && params.size() >= 4 && params[3].size() <= 10 && _stricmp(params[0].c_str(), RoomChannel.c_str()) == 0 && params[1] == Link->Keys.ID()) {
			Answer_Guest(from, key, params[2], params[3]);
		}
		return;
	}
	if (command == "ADMIT") {
		if (!Lan || Host || params.size() < 4 || key != RoomHostKey || _stricmp(params[1].c_str(), RoomChannel.c_str()) != 0) return;
		HostHeard = GetTickCount();
		HeartbeatSoon = true;
		if (params[3] == Link->Keys.ID()) {
			// The answer to an earlier try does not count for this one.
			if (Room == ROOM_JOINING && params[2] == std::to_string(JoinSince)) {
				Room = ROOM_IN;
				Room_Log(SHELL_BLUE, "Joined " + RoomName + ".");
			}
		} else if (Room == ROOM_IN && std::none_of(Players.begin(), Players.end(), [&](RoomPlayerType const & player) {return(!player.AI && Same_Nick(player.Name, params[0]));})) {
			Room_Log(SHELL_SOFT, params[0] + " joined.");
		}
		return;
	}
	if (command == "NOTE" && Lan) {
		Add_Log(SHELL_AMBER, trailing);
		return;
	}

	if (command == "PING") {
		Send("PONG :" + (hastrailing ? trailing : first), true);
		return;
	}
	if (command == "PONG") {
		StartRead = true;
		return;
	}

	if (command == "001") {
		if (!Lan && !first.empty() && first != "*") {
			Nick = first;
			Link->Nick = first;
		}
		State = CNC_REGISTERING;
		Status = "JOINING";
		Steps.push_back(Lan ? std::string("Listening on the local network.") : "Signed in as " + Nick + ". Joining the Tiberian Sun lobby" + SHELL_ELLIPSIS);
		if (Lan) {
			LobbyRouter.Mark_Sending(0);
			Send(std::string("JOIN ") + CHAT_CHANNEL + " " + CHAT_KEY);
			Send(std::string("JOIN ") + GAMES_CHANNEL);
		} else {
			bool sent_games = false;
			for (int lobby : LobbyRouter.Begin_Online_Join()) {
				DebugString("CnCNet: sending initial JOIN %s (%s)\n", CHAT_LOBBIES[lobby].Name, CHAT_LOBBIES[lobby].Channel);
				Send(std::string("JOIN ") + CHAT_LOBBIES[lobby].Channel + " " + CHAT_KEY);
				if (lobby == 0 && !sent_games) {
					Send(std::string("JOIN ") + GAMES_CHANNEL);
					sent_games = true;
				}
			}
		}
		return;
	}

	if (command == "433" && Lan) {
		// No server settles it: who was here first is heard again at once, and a newcomer takes another name.
		if (!Same_Nick(first, Nick)) return;
		LastHeartbeat = GetTickCount() - LAN_HEARTBEAT;
		// A guest of an Epic room goes in by himself, so his name is settled only once the host has let him in.
		bool const settled = Epic ? Epic->Host || (Room != ROOM_NONE && (Room != ROOM_JOINING || GetTickCount() - JoinSince < LAN_NAME_GRACE))
			: Room != ROOM_NONE || (State == CNC_ONLINE && GetTickCount() - OnlineSince >= LAN_NAME_GRACE);
		if (settled) return;
		Add_Log(SHELL_AMBER, "The name " + Nick + " is in use on this network.");
		std::string const stem = Nick.substr(0, 14);
		int const start = (int)(std::random_device{}() % 90);
		for (int step = 0; step < 90; step++) {
			std::string const wanted = stem + std::to_string(10 + (start + step) % 90);
			if (!Same_Nick(wanted, Nick) && Lan_Rename(wanted)) break;
		}
		return;
	}
	if (command == "433") {
		// Taken while signing in: a number is added so the connection goes ahead. Taken on a
		// change: the old name stays and the player is told.
		if (State == CNC_ONLINE) {
			Add_Log(SHELL_AMBER, "That name is taken on CnCNet. Pick another.");
			Link->Nick = Nick;
			return;
		}
		std::string taken = Nick;
		Nick = Nick.substr(0, 14) + std::to_string(10 + (GetTickCount() % 90));
		Link->Nick = Nick;
		Steps.push_back("The name " + taken + " is in use. Trying " + Nick + SHELL_ELLIPSIS);
		Send("NICK " + Nick, true);
		return;
	}
	if (command == "432") {
		Add_Log(SHELL_AMBER, "CnCNet would not accept that name. Use letters and numbers.");
		Link->Nick = Nick;
		return;
	}

	// Joining a lobby or room was refused or rate-limited by the IRC server.
	if (command == "403" || command == "405" || command == "437" || command == "439"
		|| command == "471" || command == "473" || command == "474" || command == "475"
		|| command == "476" || command == "477" || command == "479" || command == "480") {
		// On the local network only the host this player is asking can refuse him.
		if (Lan && (key != RoomHostKey || Room != ROOM_JOINING || params.size() < 3 || !Same_Nick(params[0], Nick) || _stricmp(params[1].c_str(), RoomChannel.c_str()) != 0 || params[2] != std::to_string(JoinSince))) return;
		std::string channel = params.size() >= 2 ? params[1] : std::string();
		std::string reason = hastrailing ? trailing : command;
		int lobby = -1;
		int wait_seconds = 0;
		CnCNetLobbyLogic::ErrorResultType const result = LobbyRouter.On_Error_Numeric(
			command, channel, reason, GetTickCount(), lobby, wait_seconds);
		if (result == CnCNetLobbyLogic::ERR_THROTTLED) {
			DebugString("CnCNet: IRC %s throttle on %s (%s): wait %ds (%s)\n",
				command.c_str(), CHAT_LOBBIES[lobby].Name, channel.c_str(), wait_seconds, reason.c_str());
			Lobby_Log(lobby, SHELL_AMBER, std::string("Joining ") + CHAT_LOBBIES[lobby].Name
				+ " delayed by server (" + std::to_string(wait_seconds) + "s): " + reason);
			return;
		}
		if (result == CnCNetLobbyLogic::ERR_FAILED) {
			DebugString("CnCNet: IRC %s failed to join %s (%s): %s\n",
				command.c_str(), CHAT_LOBBIES[lobby].Name, channel.c_str(), reason.c_str());
			Lobby_Log(lobby, SHELL_RED, std::string("Could not join ") + CHAT_LOBBIES[lobby].Name + ": " + reason);
			return;
		}
		if (!channel.empty()) {
			DebugString("CnCNet: IRC %s on %s: %s\n", command.c_str(), channel.c_str(), reason.c_str());
		}
		if (Room == ROOM_JOINING && (params.empty() || Same_Nick(params[0], Nick))
			&& (channel.empty() || _stricmp(channel.c_str(), RoomChannel.c_str()) == 0)) {
			char const * why = command == "475" ? "Wrong password."
				: (command == "471" ? "The game is full."
				: (command == "439" ? "Server asked to wait before joining another room."
				: (hastrailing ? trailing.c_str() : "The game is locked.")));
			std::string const refusal = std::string("Could not join: ") + why;
			Add_Log(SHELL_RED, refusal);
			if (Epic) EpicOver = refusal;
			// A question asked again may have been given a seat since.
			if (Lan) Leave_Room();
			else Reset_Room();
		}
		return;
	}

	if (command == "353" && !params.empty() && !RoomChannel.empty() && _stricmp(params.back().c_str(), RoomChannel.c_str()) == 0) {
		for (std::string const & name : Split(trailing, ' ')) {
			// The marks stand in front of the name, in any order.
			size_t const marks = name.find_first_not_of("@+%~&");
			if (marks != std::string::npos && name.find('@') < marks) RoomOps.insert(name.substr(marks));
		}
		return;
	}
	if (command == "366" && params.size() >= 2 && !RoomChannel.empty() && _stricmp(params[1].c_str(), RoomChannel.c_str()) == 0) {
		Find_Room_Host();
		return;
	}
	if (command == "353" && !params.empty()) {
		int lobby = Chat_Lobby_Index(params.back());
		if (lobby < 0) return;
		std::map<std::string, ChatUserType, NickLess> & users = Lobby_Users(lobby);
		for (std::string name : Split(trailing, ' ')) {
			bool admin = false;
			bool voice = false;
			while (!name.empty() && strchr("@+%~&", name[0]) != nullptr) {
				if (name[0] == '@' || name[0] == '~' || name[0] == '&' || name[0] == '%') admin = true;
				if (name[0] == '+') voice = true;
				name.erase(0, 1);
			}
			if (name.empty()) continue;
			ChatUserType & user = users[name];
			user.Admin = admin;
			user.Voice = voice;
		}
		ChatRevision++;
		return;
	}

	// The reply to WHO: who is away, and which client and version each person signed in with.
	if (command == "352" && params.size() >= 7) {
		int lobby = Chat_Lobby_Index(params[1]);
		if (lobby < 0) return;
		std::map<std::string, ChatUserType, NickLess> & users = Lobby_Users(lobby);
		auto found = users.find(params[5]);
		if (found != users.end()) {
			std::string const & flags = params[6];
			found->second.Away = flags.find('G') != std::string::npos;
			if (flags.find('@') != std::string::npos) found->second.Admin = true;
			if (flags.find('+') != std::string::npos) found->second.Voice = true;
			found->second.Ident = params[2];
			size_t space = trailing.find(' ');
			std::string realname = space == std::string::npos ? std::string() : trailing.substr(space + 1);
			found->second.OurBuild = realname.compare(0, Game_Version().size(), Game_Version()) == 0;
			ChatRevision++;
		}
		return;
	}

	// Staff are given and lose their operator mark with MODE.
	if (command == "MODE" && params.size() >= 3 && Chat_Lobby_Index(params[0]) >= 0) {
		std::map<std::string, ChatUserType, NickLess> & users = Lobby_Users(Chat_Lobby_Index(params[0]));
		std::string const & modes = params[1];
		bool adding = true;
		size_t target = 2;
		for (char mode : modes) {
			if (mode == '+') { adding = true; continue; }
			if (mode == '-') { adding = false; continue; }
			if ((mode == 'o' || mode == 'v') && target < params.size()) {
				auto found = users.find(params[target++]);
				if (found != users.end()) {
					if (mode == 'o') found->second.Admin = adding;
					else found->second.Voice = adding;
					ChatRevision++;
				}
			}
		}
		return;
	}

	if (command == "JOIN") {
		// This lobby's own join may have waited while it took another name.
		if (Lan && key == Link->Keys.ID()) from = Nick;
		std::string channel = first;
		int lobby = Lan ? (_stricmp(channel.c_str(), CHAT_CHANNEL) == 0 ? 0 : -1) : Chat_Lobby_Index(channel);
		if (lobby > 0) {
			std::map<std::string, ChatUserType, NickLess> & users = Lobby_Users(lobby);
			bool known = users.count(from) > 0;
			users[from];
			bool const was_joined = LobbyRouter.Slot(lobby).State == CnCNetLobbyLogic::LOBBY_JOINED;
			if (!known && !Same_Nick(from, Nick) && was_joined && Settings.JoinQuitMessages) {
				Lobby_Log(lobby, SHELL_MUTED, from + " joined.");
			}
			if (Same_Nick(from, Nick)) {
				LobbyRouter.On_Self_Join(channel);
				if (!was_joined) {
					Send("WHO " + channel);
					Lobby_Log(lobby, SHELL_BLUE, std::string("Joined ") + CHAT_LOBBIES[lobby].Name + " (" + CHAT_LOBBIES[lobby].Channel + ").");
					DebugString("CnCNet: joined chat lobby %s (%s)\n", CHAT_LOBBIES[lobby].Name, CHAT_LOBBIES[lobby].Channel);
				} else {
					ChatRevision++;
				}
			} else {
				ChatRevision++;
			}
			return;
		}
		if (lobby == 0) {
			std::map<std::string, ChatUserType, NickLess> & users = Lobby_Users(0);
			bool known = users.count(from) > 0;
			users[from];
			if (!known && !Same_Nick(from, Nick) && Joined && Settings.JoinQuitMessages) {
				Lobby_Log(0, SHELL_MUTED, from + " joined.");
			}
			if (Same_Nick(from, Nick) && !Joined) {
				LobbyRouter.On_Self_Join(channel);
				Joined = true;
				WasOnline = true;
				OnlineSince = GetTickCount();
				Steps.push_back(Lan ? std::string("Ready.") : std::string("Joined the Tiberian Sun lobby. Connected."));
				State = CNC_ONLINE;
				if (!Lan) {
					Send(std::string("WHO ") + CHAT_CHANNEL);
					Sync_Other_Games();
				}
				Status = Lan ? "READY" : "ONLINE";
				if (Lan) {
					Add_Log(SHELL_BLUE, "Looking for games on your network as " + Nick + ". Other players on this network show up here.");
				} else {
					Add_Log(SHELL_BLUE, "Online " SHELL_DOT " " + Nick);
				}
				DebugString("CnCNet: in the lobby\n");
			} else {
				ChatRevision++;
			}
			return;
		}
		if (RoomChannel.empty() || _stricmp(channel.c_str(), RoomChannel.c_str()) != 0) return;

		// On the local network a host's own word opens its room, and with ADMIT it says who comes in.
		if (Lan) {
			if (key == Link->Keys.ID() && Host && Room == ROOM_JOINING) Open_Own_Room();
			return;
		}

		// Online the names that follow this player's own join say who runs the room.
		if (Same_Nick(from, Nick) || (Host && Room == ROOM_JOINING)) return;

		Room_Log(SHELL_SOFT, from + " joined.");
		if (Host) {
			// Whoever comes in behind the start gets no seat any more.
			if ((int)Players.size() >= RoomMax || Room == ROOM_LAUNCH) {
				Send("KICK " + RoomChannel + " " + from + (Room == ROOM_LAUNCH ? " :The game has started" : " :The game is full"));
				RoomSecretStale = true;
				return;
			}
			Seat_Guest(from, std::string());
		}
		return;
	}

	if (command == "PART" || command == "KICK" || command == "QUIT") {
		if (Lan && command == "KICK" && (key != RoomHostKey || _stricmp(first.c_str(), RoomChannel.c_str()) != 0)) return;
		std::string channel = command == "QUIT" ? std::string() : first;
		std::string who = command == "KICK" && params.size() >= 2 ? params[1] : from;
		int lobby = command == "QUIT" ? -1 : Chat_Lobby_Index(channel);
		for (int index = 0; index < CHAT_LOBBY_COUNT; index++) {
			if (command != "QUIT" && index != lobby) continue;
			if (Lobby_Users(index).erase(who) > 0) {
				ChatRevision++;
				if (!Same_Nick(who, Nick) && Settings.JoinQuitMessages) {
					Lobby_Log(index, SHELL_MUTED, who + (command == "QUIT" ? " quit." : " left."));
				}
			}
			if (Same_Nick(who, Nick) && command != "QUIT" && index > 0) {
				LobbyRouter.On_Self_Leave(channel);
				Lobby_Users(index).clear();
				Lobby_Log(index, SHELL_AMBER, std::string("You are no longer in ") + CHAT_LOBBIES[index].Name + ".");
				DebugString("CnCNet: left chat lobby %s (%s) via %s\n",
					CHAT_LOBBIES[index].Name, CHAT_LOBBIES[index].Channel, command.c_str());
			}
		}
		if (command == "QUIT" || _stricmp(channel.c_str(), GAMES_CHANNEL) == 0) Games.erase(who);
		bool roomhit = command == "QUIT" || (!RoomChannel.empty() && _stricmp(channel.c_str(), RoomChannel.c_str()) == 0);
		if (!roomhit || Room == ROOM_NONE) return;
		auto const it = std::find_if(Players.begin(), Players.end(), [&](RoomPlayerType const & p) {return(!p.AI && Same_Nick(p.Name, who));});

		// A player who leaves before the start has gone out calls it off.
		bool const called_off = it != Players.end() && Call_Off_Start();
		if (Room == ROOM_LAUNCH) return;

		if (Same_Nick(who, Nick) && command == "KICK") {
			Add_Log(SHELL_RED, "You were removed from the game.");
			Reset_Room();
		} else if (!Host && Same_Nick(who, RoomHost)) {
			Add_Log(SHELL_AMBER, "The host left, so the game was closed.");
			Send("PART " + RoomChannel);
			Reset_Room();
		} else {
			if (it != Players.end()) {
				Players.erase(it);
				Room_Log(SHELL_SOFT, who + (called_off ? " left, so the start was called off." : " left."));
				if (Host) {
					if (Room == ROOM_STARTING) Room = ROOM_IN;
					Clear_Ready();
					Broadcast_Players();
					BroadcastSoon = true;
					RoomSecretStale = !Lan;
				}
			}
		}
		return;
	}

	if (command == "NICK") {
		std::string to = hastrailing ? trailing : first;
		for (int index = 0; index < CHAT_LOBBY_COUNT; index++) {
			std::map<std::string, ChatUserType, NickLess> & users = Lobby_Users(index);
			auto renamed = users.find(from);
			if (renamed != users.end()) {
				ChatUserType user = renamed->second;
				users.erase(renamed);
				users[to] = user;
			}
		}
		if (Same_Nick(from, Nick)) {
			Nick = to;
			Link->Nick = to;
			Add_Log(SHELL_BLUE, "You are now known as " + to + ".");
			if (Lan) LastHeartbeat = GetTickCount() - LAN_HEARTBEAT;
		}
		if (Lan) Games.erase(from);
		for (RoomPlayerType & player : Players) if (!player.AI && Same_Nick(player.Name, from)) player.Name = to;
		if (Same_Nick(RoomHost, from)) RoomHost = to;
		ChatRevision++;
		return;
	}

	if ((command == "PRIVMSG" || command == "NOTICE") && !params.empty()) {
		std::string target = params[0];
		bool ctcp = trailing.size() >= 2 && trailing[0] == 0x01;
		bool inroom = !RoomChannel.empty() && _stricmp(target.c_str(), RoomChannel.c_str()) == 0;
		if (ctcp) {
			std::string body = trailing.substr(1);
			if (!body.empty() && body.back() == 0x01) body.pop_back();
			std::string lower = target;
			for (char & ch : lower) ch = (char)tolower((unsigned char)ch);
			if (_stricmp(target.c_str(), GAMES_CHANNEL) == 0 && body.compare(0, 5, "GAME ") == 0) {
				Handle_Game(from, body.substr(5), std::string(), key);
			} else if (OtherChannels.count(lower) > 0 && body.compare(0, 5, "GAME ") == 0) {
				for (CnCNetOtherGameType const & other : CnCNet_Other_Games()) {
					if (_stricmp(other.Channel, target.c_str()) == 0) Handle_Game(from, body.substr(5), other.Code);
				}
			} else if (!Lan && Same_Nick(target, Nick) && (body.starts_with("TSASK2 ") || body.starts_with("TSKEY2 "))) {
				Handle_Invite(from, body);
			} else if (Same_Nick(target, Nick) && body.compare(0, 7, "INVITE ") == 0) {
				// A legacy room notice. Ignore any password supplied by older clients.
				if (Settings.FriendsOnlyInvites && !Settings.Is_Friend(from)) return;
				std::vector<std::string> parts = Split(body.substr(7), ';');
				std::string name = parts.size() >= 2 && !parts[1].empty() ? parts[1] : std::string("a game");
				Add_Log(SHELL_AMBER, from + " invited you to " + name + ". It is in the game list.");
				if (!Settings.NoMessagePopups) {
					Raise_Toast(from + " invited you to " + name);
				}
			} else if (inroom) {
				Handle_Room_Command(from, body, key);
			} else if (body.compare(0, 7, "ACTION ") == 0 && Chat_Lobby_Index(target) >= 0) {
				int lobby = Chat_Lobby_Index(target);
				Lobby_Log(lobby, SHELL_SOFT, "* " + from + " " + Strip_Formatting(body.substr(7)));
				if (lobby != Lobby) {
					LobbyRouter.Slot(lobby).Unread = true;
					ChatRevision++;
				}
			}
			return;
		}
		if (command == "PRIVMSG" && Same_Nick(target, Nick)) {
			// A private message, taken by the rule the player set.
			bool known = Users.count(from) > 0;
			for (RoomPlayerType const & player : Players) if (Same_Nick(player.Name, from)) known = true;
			int rule = Settings.AllowMessages;
			if (rule == 3 || (rule == 2 && !Settings.Is_Friend(from)) || (rule == 1 && !known)) return;
			std::string text = Strip_Formatting(trailing);
			Add_Log(SHELL_AMBER, "[from " + from + "] " + text);
			if (Room == ROOM_IN || Room == ROOM_STARTING) Room_Log(SHELL_AMBER, "[from " + from + "] " + text);
				if (!Settings.NoMessagePopups && !Link->KeepAlive) {
				Raise_Toast(from + ": " + text);
				Sound_Effect(VocClass::From_Name("Notify"), 0.5f);
			}
		} else if (command == "PRIVMSG" && Chat_Lobby_Index(target) >= 0) {
			int lobby = Chat_Lobby_Index(target);
			Lobby_Log(lobby, SHELL_WHITE, "[" + from + "] " + Strip_Formatting(trailing));
			if (lobby != Lobby) {
				LobbyRouter.Slot(lobby).Unread = true;
				ChatRevision++;
			}
		} else if (command == "PRIVMSG" && inroom) {
			Room_Log(SHELL_WHITE, "[" + from + "] " + Strip_Formatting(trailing));
		}
		return;
	}

	if (command == "ERROR") {
		DebugString("CnCNet: server error: %s\n", (hastrailing ? trailing : first).c_str());
		Link->Failure = 4;
	}
}


/// <summary>
/// The names in a CnCNet room's channel are all here. The host is the channel's operator, whoever
/// advertised the room; a room of this player's own needs him to be that.
/// </summary>
void CnCNetClientClass::Find_Room_Host(void)
{
	if (Room != ROOM_JOINING) return;
	bool const own = RoomOps.erase(Nick) > 0;
	auto host = RoomOps.find(RoomHost);
	if (host == RoomOps.end() && RoomOps.size() == 1) host = RoomOps.begin();
	if (Host ? !own : host == RoomOps.end()) {
		Add_Log(SHELL_RED, Host ? "The game could not be created. Try again." : "Could not join: The game is no longer open.");
		Leave_Room();
		return;
	}
	if (Host) {
		Open_Own_Room();
		return;
	}
	RoomHost = *host;
	Room = ROOM_IN;
	Room_Log(SHELL_BLUE, "Joined " + RoomName + ".");
}


// The room this player hosts is open, with him in its first seat.
void CnCNetClientClass::Open_Own_Room(void)
{
	Room = ROOM_IN;
	// The room is keyed and limited, as the CnCNet client sets its rooms.
	Send("MODE " + RoomChannel + " +klnNs " + RoomKey + " " + std::to_string(RoomMax));
	Send("TOPIC " + RoomChannel + " :" + PROTOCOL_REVISION + ";ts");
	RoomPlayerType me;
	me.Name = Nick;
	me.Key = RoomHostKey;
	me.Color = Free_Color(-1) + 1;
	me.Ready = true;
	Players.clear();
	Players.push_back(me);
	Broadcast_Options();
	Broadcast_Players();
	LastBroadcast = GetTickCount() - BROADCAST_INTERVAL + 3000;
	Room_Log(SHELL_BLUE, "Game created. Waiting for players.");
}


void CnCNetClientClass::Renew_Room_Secret(void)
{
	std::random_device device;
	RoomSecret.clear();
	for (int word = 0; word < 4; word++) RoomSecret += DiscordSocialLogic::Format_Hex8((uint32_t)device());
	RoomSecretAt = GetTickCount();
	RoomSecretStale = false;
}


void CnCNetClientClass::Handle_Game(std::string const & host, std::string const & text, std::string const & other, std::string const & key, EpicLobbyClass::GameType const * epic)
{
	std::vector<std::string> fields = Split(text, ';');
	if (fields.size() < 9) return;

	CnCNetGameType game;
	game.Id = epic != nullptr ? epic->Id : host;
	game.Friend = epic != nullptr && epic->Friend;
	game.Region = epic != nullptr ? epic->Region : std::string();
	game.Host = host;
	game.Version = fields[1];
	game.MaxPlayers = atoi(fields[2].c_str());
	game.Channel = fields[3];
	game.Room = fields[4];
	std::string const & flags = fields[5];
	game.Locked = flags.size() > 0 && flags[0] == '1';
	game.Password = flags.size() > 1 && flags[1] == '1';
	game.Closed = flags.size() > 2 && flags[2] == '1';
	game.Loaded = flags.size() > 3 && flags[3] == '1';
	game.Ladder = flags.size() > 4 && flags[4] == '1';
	for (std::string const & player : Split(fields[6], ',')) {
		if (!player.empty()) game.Players.push_back(player);
	}
	game.Map = fields[7];
	game.Mode = fields[8];
	game.Tunnel = fields.size() > 9 ? fields[9] : std::string();
	game.LastSeen = GetTickCount();
	game.Other = other;
	game.Key = key;

	if (game.Closed || (epic == nullptr && Same_Nick(host, Nick))) {
		Games.erase(game.Id);
		return;
	}
	bool fresh = Games.count(game.Id) == 0;
	if (fresh && std::count_if(Games.begin(), Games.end(), [&](auto const & entry) {return(entry.second.Other.empty() == other.empty());}) >= (ptrdiff_t)GAMES_LIMIT) return;
	Games[game.Id] = game;

	// A chime for a game newly hosted, but not for the list that arrives on connecting.
	bool listed = (!Settings.OnlyThisVersion || game.Version == Game_Version()) && other.empty();
	if (fresh && listed && !Link->KeepAlive && Settings.HostedSound && State == CNC_ONLINE && GetTickCount() - OnlineSince > 8000) {
		Sound_Effect(VocClass::From_Name("Notify"), 0.5f);
	}
}


/// <summary>
/// The list of games at Epic: takes over which there are and how the player's sign-in stands.
/// </summary>
void CnCNetClientClass::List_Step(void)
{
	List->Tick(GetTickCount64());
	Nick = Make_Nick(List->Own_Name().empty() ? Profiles.Name().c_str() : List->Own_Name().c_str());
	CnCNetStateType const before = State;
	P2P::RelayError error = P2P::RelayError::NONE;
	switch (List->Phase()) {
		case EpicLobbyClass::PhaseType::STARTING:
			State = CNC_CONNECTING;
			Status = "CONNECTING";
			return;
		case EpicLobbyClass::PhaseType::BROWSER:
			State = CNC_REGISTERING;
			Status = "SIGNING IN";
			return;
		case EpicLobbyClass::PhaseType::READY:
			State = CNC_ONLINE;
			Status = List->Is_Behind() ? "NO ANSWER" : "ONLINE";
			break;
		case EpicLobbyClass::PhaseType::FAILED:
			if (State == CNC_FAILED) return;
			State = CNC_FAILED;
			Games.clear();
			error = List->Error();
			// Nobody finished with Epic's page in time.
			if (before == CNC_REGISTERING && error == P2P::RelayError::LOGIN) error = P2P::RelayError::SIGN_IN;
			NeedsSignIn = error == P2P::RelayError::SIGN_IN || error == P2P::RelayError::LINK;
			Status = NeedsSignIn ? "NOT SIGNED IN" : "OFFLINE";
			switch (error) {
				case P2P::RelayError::SIGN_IN: Steps = {"Host and join games with your Epic account."}; break;
				case P2P::RelayError::LINK: Steps = {"This PC already uses another Epic account. Sign in with that one."}; break;
				case P2P::RelayError::UNAVAILABLE: Steps = {"The Epic relay helper is unavailable."}; break;
				case P2P::RelayError::CONFIG: Steps = {"The Epic developer settings are missing or incomplete."}; break;
				default: Steps = {before == CNC_ONLINE ? "The connection to Epic was lost." : "Epic could not be reached."}; break;
			}
			DebugString("Epic lobby: failed (%d)\n", (int)error);
			return;
	}
	if (before != CNC_ONLINE) OnlineSince = GetTickCount();
	if (ListRevision == List->Revision()) return;
	ListRevision = List->Revision();
	auto const & listed = List->Games();
	std::erase_if(Games, [&](auto const & entry) {
		return(std::none_of(listed.begin(), listed.end(), [&](EpicLobbyClass::GameType const & game) {return(game.Id == entry.first);}));
	});
	for (EpicLobbyClass::GameType const & game : listed) {
		size_t const at = game.Text.find(" GAME ");
		std::string const host = game.Text.substr(0, at);
		if (at != std::string::npos && Make_Nick(host.c_str()) == host) Handle_Game(host, game.Text.substr(at + 6), std::string(), std::string(), &game);
	}
}


std::vector<TunnelType> CnCNetClientClass::Tunnel_List(void)
{
	std::lock_guard<std::mutex> lock(TunnelJob->Lock);
	return(TunnelJob->Tunnels);
}


/// <summary>
/// Takes the relay the player chose, if it is on the list, or else the closest one.
/// </summary>
bool CnCNetClientClass::Pick_Tunnel(void)
{
	// Only relays that speak the protocol the player chose; the list is closest first.
	std::vector<TunnelType> tunnels;
	for (TunnelType const & tunnel : Tunnel_List()) {
		if (tunnel.Version == Settings.RelayVersion) tunnels.push_back(tunnel);
	}
	if (tunnels.empty()) return(false);
	TunnelType const * pick = &tunnels.front();
	if (Settings.RelayMode == 1) {
		for (TunnelType const & tunnel : tunnels) {
			if (tunnel.Key() == Settings.Relay) {
				pick = &tunnel;
				break;
			}
		}
	}
	Tunnel = *pick;
	TunnelKnown = true;
	return(true);
}


/// <summary>
/// Moves the game to another relay. The host tells the guests, and the game list hears it.
/// </summary>
void CnCNetClientClass::Set_Tunnel(TunnelType const & tunnel)
{
	if (Lan || (Room != ROOM_NONE && !Host) || Room == ROOM_STARTING || Room == ROOM_LAUNCH) return;
	Tunnel = tunnel;
	TunnelKnown = true;
	if (Host && Room == ROOM_IN) {
		Broadcast_Tunnel();
		Room_Log(SHELL_BLUE, "The game now uses the relay " + tunnel.Name + ".");
		Clear_Ready();
		Broadcast_Players();
		BroadcastSoon = true;
	}
}


/// <summary>
/// Reads the relay list again, for new pings or after the player's settings changed.
/// </summary>
void CnCNetClientClass::Refresh_Tunnels(void)
{
	if (Lan || (SurveyStarted && !TunnelJob->Done)) return;
	SurveyStarted = true;
	TunnelJob = std::make_shared<TunnelJobType>();
	std::thread(Tunnel_Survey, TunnelJob, Settings.PingUnofficial).detach();
}


bool CnCNetClientClass::Channel_In_Use(std::string const & digits) const
{
	std::string const channel = std::string(CHAT_CHANNEL) + "-game" + digits;
	for (auto const & entry : Games) {
		if (_stricmp(entry.second.Channel.c_str(), channel.c_str()) == 0) return(true);
	}
	return(false);
}


bool CnCNetClientClass::Game_Joinable(CnCNetGameType const & game, std::string & why) const
{
	if (State != CNC_ONLINE) { why = "NOT CONNECTED"; return(false); }
	if (Room != ROOM_NONE) { why = "ALREADY IN A GAME"; return(false); }
	if (!game.Other.empty()) {
		for (CnCNetOtherGameType const & entry : CnCNet_Other_Games()) {
			if (game.Other == entry.Code) why = Shell_Upper(entry.Name) + " ROOM";
		}
		return(false);
	}
	if (game.Version != Game_Version()) { why = "NEEDS " + Shell_Upper(game.Version.c_str()); return(false); }
	if (!CnCNetLobbyLogic::Is_Room_Channel(game.Channel)) { why = "NOT A GAME ROOM"; return(false); }
	if (game.Locked) { why = "LOCKED"; return(false); }
	if (game.Loaded) { why = "SAVED GAMES ARE NOT SUPPORTED"; return(false); }
	if ((int)game.Players.size() >= game.MaxPlayers) { why = "FULL"; return(false); }
	return(true);
}


//---------------------------------------------------------------------------------------
// Rooms
//---------------------------------------------------------------------------------------

int CnCNetClientClass::My_Index(void) const
{
	for (int index = 0; index < (int)Players.size(); index++) {
		if (!Players[index].AI && Players[index].Name == Nick) return(index);
	}
	return(-1);
}


int CnCNetClientClass::Free_Color(int except) const
{
	for (int color = 0; color < PlayerColors::COUNT; color++) {
		bool taken = false;
		for (int index = 0; index < (int)Players.size(); index++) {
			if (index != except && Players[index].Color == color + 1) taken = true;
		}
		if (!taken) return(color);
	}
	return(0);
}


static DiscordJoin::TokenType Invite_Random(void)
{
	std::random_device device;
	return(DiscordJoin::Make_Token([&device]() {return((uint32_t)device());}));
}


bool CnCNetClientClass::Can_Invite(void) const
{
	return(!Lan && State == CNC_ONLINE && Host && Room == ROOM_IN && (int)Players.size() < RoomMax);
}


void CnCNetClientClass::Clear_Invites(void)
{
	if (!InviteCode.empty()) Discord_Clear_Party();
	std::erase_if(Outbox, [](std::string const & line) {
		return(line.starts_with("PRIVMSG ") && (line.find(" :\x01TSKEY2 ") != line.npos || line.find(" :\x01TSASK2 ") != line.npos));
	});
	InviteCode.clear();
	InviteUntil = 0;
	Joining.reset();
	JoinProof.clear();
	LookupUntil = 0;
	RetryInvite = 0;
}


std::string const & CnCNetClientClass::Make_Invite(void)
{
	if (!Can_Invite()) {
		Clear_Invites();
		return(InviteCode);
	}
	auto const now = GetTickCount64();
	auto ticket = CnCNetInvite::Parse(InviteCode);
	if (ticket && now < InviteUntil && ticket->Matches(Nick, RoomChannel)) return(InviteCode);
	Clear_Invites();
	DiscordJoin::SecretType const secret{DiscordJoin::KIND_CNCNET, Invite_Random(), Network_Build_Id(), Rulesets::Lobby_Hash()};
	InviteCode = CnCNetInvite::Make(secret, Nick, RoomChannel);
	InviteUntil = now + CnCNetInvite::LIFETIME;
	return(InviteCode);
}


void CnCNetClientClass::Find_Invite(std::string const & code)
{
	if (Lan || State != CNC_ONLINE || Room != ROOM_NONE) return;
	Clear_Invites();
	auto const ticket = CnCNetInvite::Parse(code);
	if (!ticket || ticket->Secret.Build != Network_Build_Id() || ticket->Secret.Rules != Rulesets::Lobby_Hash()) {
		Raise_Toast("Check the CnCNet code, game version and rules.");
		return;
	}
	Joining = ticket;
	LookupUntil = GetTickCount64() + CnCNetInvite::LOOKUP;
	JoinProof = CnCNetInvite::Request(*Joining, Nick, Invite_Random());
	Add_Note("Looking for your friend's room" SHELL_ELLIPSIS);
}


void CnCNetClientClass::Check_Invite(void)
{
	auto const now = GetTickCount64();
	if (!InviteCode.empty() && (!Can_Invite() || now >= InviteUntil)) Clear_Invites();
	if (!Joining) return;
	if (Room != ROOM_NONE || State != CNC_ONLINE || now >= LookupUntil) {
		Clear_Invites();
		Raise_Toast("Room unavailable. Ask for a fresh invite.");
		return;
	}
	if (now < RetryInvite) return;
	for (auto const & [nick, game] : Games) {
		if (!Joining->Matches(game.Host, game.Channel) || Make_Nick(game.Host.c_str()) != game.Host) continue;
		std::string why;
		if (!Game_Joinable(game, why)) {
			Raise_Toast("Room unavailable " SHELL_DOT " " + why);
			Clear_Invites();
			return;
		}
		Send("PRIVMSG " + game.Host + " :\x01TSASK2 " + JoinProof + "\x01");
		RetryInvite = now + 4500;
		return;
	}
	RetryInvite = now + 300;
}


void CnCNetClientClass::Handle_Invite(std::string const & from, std::string const & body)
{
	if (Lan || State != CNC_ONLINE || from.empty() || Make_Nick(from.c_str()) != from) return;
	auto const now = GetTickCount64();
	if (body.starts_with("TSASK2 ") && Can_Invite() && now < InviteUntil && now - LastReply >= 500) {
		auto ticket = CnCNetInvite::Parse(InviteCode);
		if (!ticket || !ticket->Matches(Nick, RoomChannel)) return;
		std::string const reply = CnCNetInvite::Answer(*ticket, from, body.substr(7), RoomPassworded ? RoomKey : "", Invite_Random());
		if (reply.empty()) return;
		LastReply = now;
		Send("PRIVMSG " + from + " :\x01TSKEY2 " + reply + "\x01");
	} else if (body.starts_with("TSKEY2 ") && Joining && Room == ROOM_NONE && now < LookupUntil) {
		auto found = Games.find(from);
		if (found == Games.end()) return;
		auto const & game = found->second;
		if (!Joining->Matches(from, game.Channel) || game.Host != from) return;
		auto password = CnCNetInvite::Read_Answer(*Joining, Nick, JoinProof, body.substr(7));
		std::string why;
		if (!password || game.Password != !password->empty() || !Game_Joinable(game, why)) return;
		Join_Room(game, *password);
	}
}


void CnCNetClientClass::Host_Room(std::string const & name, int maxplayers, std::string const & password)
{
	if (State != CNC_ONLINE || Room != ROOM_NONE) return;
	Reset_Room();
	std::mt19937 random(GetTickCount() ^ (unsigned)GetCurrentProcessId());
	std::string digits;
	for (int tries = 0; tries < 64; ++tries) {
		digits = std::to_string(1000000 + random() % 9000000);
		if (!Channel_In_Use(digits)) break;
		digits.clear();
	}
	if (digits.empty()) {
		Add_Log(SHELL_AMBER, "Could not find an unused room channel.");
		return;
	}
	RoomChannel = std::string(CHAT_CHANNEL) + "-game" + digits;
	RoomPassworded = !password.empty();
	RoomKey = RoomPassworded ? password : Sha1_Hex(RoomChannel.data(), RoomChannel.size()).substr(0, 10);
	RoomName = name.empty() ? Nick + "'s game" : name;
	RoomMax = std::clamp(maxplayers, 2, ROOM_MAX);
	RoomHost = Nick;
	if (Lan) RoomHostKey = Link->Keys.ID();
	else Renew_Room_Secret();
	Host = true;
	Room = ROOM_JOINING;
	Seed = (int)(random() & 0x7FFFFFFF);
	if (Session.Scenarios.Count() > 0) {
		MapIndex = 0;
		MapHash = Map_Sha1(0);
		MapName = Session.Scenarios[0]->Description();
	}
	DebugString("CnCNet: hosting %s\n", RoomChannel.c_str());
	Send("JOIN " + RoomChannel + " " + RoomKey);
	Add_Log(SHELL_SOFT, "Creating " + RoomName + SHELL_ELLIPSIS);
}


void CnCNetClientClass::Join_Room(CnCNetGameType const & game, std::string const & password)
{
	std::string why;
	if (!Game_Joinable(game, why)) return;
	Reset_Room();
	RoomChannel = game.Channel;
	RoomName = game.Room;
	RoomHost = game.Host;
	RoomHostKey = game.Key;
	RoomMax = std::clamp(game.MaxPlayers, 2, ROOM_MAX);
	RoomPassworded = game.Password;
	RoomKey = game.Password ? password : Sha1_Hex(RoomChannel.data(), RoomChannel.size()).substr(0, 10);
	Host = false;
	Room = ROOM_JOINING;
	TunnelKnown = false;
	std::vector<std::string> tunnel = Split(game.Tunnel, ':');
	if (!Lan && tunnel.size() == 2 && tunnel[0] != "0.0.0.0" && atoi(tunnel[1].c_str()) > 0) {
		Tunnel = TunnelType();
		Tunnel.Address = tunnel[0];
		Tunnel.Port = atoi(tunnel[1].c_str());
		Tunnel.Name = game.Tunnel;
		TunnelKnown = true;
	}
	DebugString("CnCNet: joining %s\n", RoomChannel.c_str());
	Send("JOIN " + RoomChannel + " " + RoomKey);
	Add_Log(SHELL_SOFT, "Joining " + RoomName + SHELL_ELLIPSIS);
}


void CnCNetClientClass::Leave_Room(void)
{
	if (Room == ROOM_NONE || Room == ROOM_LAUNCH) return;
	if (Host && Room != ROOM_JOINING) {
		// The game list hears that the room has closed, so it drops it at once.
		Room = ROOM_LAUNCH;
		Broadcast_Game();
	}
	Send("PART " + RoomChannel);
	Reset_Room();
}


void CnCNetClientClass::Clear_Ready(void)
{
	for (RoomPlayerType & player : Players) {
		if (!player.AI && player.Name != RoomHost) player.Ready = false;
	}
}


/// <summary>
/// The host sends every seat: a name (or an AI's level), the team, start, color and side in
/// one packed number, and for people a ready flag and, on the local network, the id of their key.
/// </summary>
void CnCNetClientClass::Broadcast_Players(void)
{
	if (!Host) return;
	std::string message = "PO ";
	for (RoomPlayerType const & player : Players) {
		message += player.AI ? std::to_string(player.AILevel) : player.Name;
		message += ";" + std::to_string(Pack_Bytes(player.Team, player.Start, player.Color, player.Side)) + ";";
		if (player.AI) continue;
		message += player.Ready ? "1;" : "0;";
		if (Epic) {
			// Over the relay the list has to fit one datagram, which the IDs of sixteen keys would not.
			EpicRoomClass::PlayerType const * const seated = Epic->By_Key(player.Key);
			message += std::to_string(seated ? seated->Lobby : 0) + ";";
		} else if (Lan) {
			message += player.Key + ";";
		}
	}
	PlayersText = CnCNetLobbyLogic::First_Line(message.substr(3));
	Room_CTCP(message);
}


/// <summary>
/// The host sends the rules: the checkboxes packed into a number, the drop-downs, then the
/// map and match fields in the order the CnCNet client sends them.
/// </summary>
void CnCNetClientClass::Broadcast_Options(void)
{
	if (!Host) return;
	int packed = 0;
	for (int check = 0; check < RC_COUNT; check++) {
		if (Checks[check]) packed |= 1 << check;
	}
	std::string message = "GO " + std::to_string(packed);
	for (int drop = 0; drop < RD_COUNT; drop++) {
		message += ";" + std::to_string(Drops[drop]);
	}
	// The time limit goes out as the minutes the host resolved, so a guest whose MODES.INI differs plays the same limit.
	message += ";0;" + MapHash + ";" + Mode_Field() + ";7;0;2;" + std::to_string(Seed) + ";0;" + MapName + ";0;-1;" + std::to_string(GameModes::Time_Limit(Mode, TimeLimit));
	message += ";" + std::to_string(HordeSetup);
	if (!Lan) message += ";" + RoomSecret;
	OptionsText = CnCNetLobbyLogic::First_Line(message.substr(3));
	Room_CTCP(message);
}


// Stands for the seats and the rules as they were sent: equal on the host and on a guest that has both.
std::string CnCNetClientClass::State_Digest(void) const
{
	return(LanKeys::Text_Digest(PlayersText + "\n" + OptionsText));
}


void CnCNetClientClass::Broadcast_Tunnel(void)
{
	if (!Host || !TunnelKnown) return;
	Room_CTCP("CHTNL " + Tunnel.Address + ":" + std::to_string(Tunnel.Port) + ":" + std::to_string(Tunnel.Version));
}


void CnCNetClientClass::Broadcast_Game(void)
{
	LastBroadcast = GetTickCount();
	BroadcastSoon = false;
	bool full = (int)Players.size() >= RoomMax;
	bool closed = Room != ROOM_IN;
	std::string players;
	for (RoomPlayerType const & player : Players) {
		if (player.AI) continue;
		if (!players.empty()) players += ",";
		players += player.Name;
	}
	std::string tunnel = Lan ? std::string("LAN") : (TunnelKnown ? Tunnel.Address + ":" + std::to_string(Tunnel.Port) : std::string("0.0.0.0:0"));
	char flags[8];
	snprintf(flags, sizeof(flags), "%d%d%d00", full || closed ? 1 : 0, RoomPassworded ? 1 : 0, closed ? 1 : 0);
	std::string message = std::string("GAME ") + PROTOCOL_REVISION + ";" + Game_Version() + ";" + std::to_string(RoomMax) + ";" +
		RoomChannel + ";" + RoomName + ";" + flags + ";" + players + ";" + MapName + ";" + Mode_Field() + ";" + tunnel + ";0;0;" + MapHash + ";;-1";
	Send(std::string("NOTICE ") + GAMES_CHANNEL + " :\x01" + message + "\x01");
	if (Epic) Epic->Announce(RoomMax, Nick + " " + message);
}


void CnCNetClientClass::Handle_Room_Command(std::string const & from, std::string const & body, std::string const & key)
{
	size_t space = body.find(' ');
	std::string command = body.substr(0, space);
	std::string args = space == std::string::npos ? std::string() : body.substr(space + 1);

	if (Host) {
		auto it = std::find_if(Players.begin(), Players.end(), [&](RoomPlayerType const & p) {return(!p.AI && p.Name == from);});
		// Who takes his ready back before the start has gone out calls it off too.
		if (it != Players.end() && command == "R" && atoi(args.c_str()) <= 0 && Call_Off_Start()) {
			Room_Log(SHELL_SOFT, from + " is not ready any more, so the start was called off.");
		}
		if (it == Players.end() || Room != ROOM_IN || (Lan && it->Key != key)) return;

		if (command == "OR") {
			RoomPlayerType wanted = *it;
			Unpack_Bytes(atoi(args.c_str()), wanted.Side, wanted.Color, wanted.Start, wanted.Team);
			Apply_Seat((int)(it - Players.begin()), wanted);
		} else if (command == "R") {
			it->Ready = atoi(args.c_str()) > 0;
			Broadcast_Players();
		}
		return;
	}

	if (Lan ? key != RoomHostKey : from != RoomHost || Room == ROOM_JOINING) return;
	HostHeard = GetTickCount();

	if (command == "PO") {
		PlayersText = args;
		Apply_Players(args);
		// The host may have given the seat away while this window was in the background.
		if (Lan && Room == ROOM_IN && My_Index() < 0) Leave_Room_With("You have no seat in this game any more.");
	} else if (command == "GO") {
		OptionsText = args;
		Apply_Options(args);
	} else if (command == "CHTNL" && !Lan) {
		std::vector<std::string> address = Split(args, ':');
		if (address.size() >= 2) {
			Tunnel = TunnelType();
			Tunnel.Address = address[0];
			Tunnel.Port = atoi(address[1].c_str());
			Tunnel.Version = address.size() >= 3 ? atoi(address[2].c_str()) : 2;
			Tunnel.Name = Tunnel.Address + ":" + address[1];
			for (TunnelType const & known : Tunnel_List()) {
				if (known.Key() == Tunnel.Key()) Tunnel = known;
			}
			TunnelKnown = Tunnel.Port > 0;
		}
	} else if (command == "STARTV2") {
		std::vector<std::string> parts = Split(args, ';');
		if (parts.empty() || Room != ROOM_IN) return;

		// On the local network the start is sent more than once, each time after the seats and rules it goes with.
		// The list it goes with counts, whoever has closed the lobby since.
		if (Lan) {
			if (parts.back() != State_Digest() || GameID == atoi(parts[0].c_str())) return;
			Apply_Players(PlayersText);
		}
		if (!Agreed_To_Start()) return;
		for (size_t at = 1; at + 1 < parts.size(); at += 2) {
			std::vector<std::string> address = Split(parts[at + 1], ':');
			if (address.size() < 2) continue;
			if (!Lan && parts[at] == Nick && (!TunnelKnown || Tunnel.Address != address[0])) {
				Leave_Room_With("The host started the game over another relay server than the room showed.");
				return;
			}
			for (RoomPlayerType & player : Players) if (!player.AI && player.Name == parts[at]) player.Port = atoi(address[1].c_str());
		}
		GameID = atoi(parts[0].c_str());
		StartText = args;
		Launch();
	} else if (command == "STARTV3" && !Lan) {
		// The game ID, the version 3 relay, then each player's name and tunnel ID.
		std::vector<std::string> parts = Split(args, ';');
		if (parts.size() < 2 || Room != ROOM_IN) return;
		std::vector<std::string> address = Split(parts[1], ':');
		if (address.size() < 2 || !Agreed_To_Start()) return;
		if (!TunnelKnown || Tunnel.Address != address[0] || Tunnel.Port != atoi(address[1].c_str())) {
			Leave_Room_With("The host started the game over another relay server than the room showed.");
			return;
		}
		GameID = atoi(parts[0].c_str());
		Tunnel.Version = 3;
		for (size_t at = 2; at + 1 < parts.size(); at += 2) {
			for (RoomPlayerType & player : Players) {
				if (!player.AI && player.Name == parts[at]) player.TunnelId3 = (unsigned)std::strtoul(parts[at + 1].c_str(), nullptr, 10);
			}
		}
		Launch();
	}
}


void CnCNetClientClass::Apply_Players(std::string const & body)
{
	std::vector<std::string> parts;
	for (std::string const & part : Split(body, ';')) {
		if (!part.empty()) parts.push_back(part);
	}
	std::vector<RoomPlayerType> players;
	size_t at = 0;
	while (at + 1 < parts.size() && (int)players.size() < ROOM_MAX) {
		RoomPlayerType player;
		std::string const & name = parts[at];
		player.AI = All_Digits(name);
		player.AILevel = player.AI ? atoi(name.c_str()) : 0;
		player.Name = player.AI ? std::string() : name;
		Unpack_Bytes(atoi(parts[at + 1].c_str()), player.Team, player.Start, player.Color, player.Side);
		if (player.AI) {
			player.Ready = true;
			at += 2;
		} else {
			size_t const fields = Lan ? 4 : 3;
			if (at + fields > parts.size()) break;
			player.Ready = atoi(parts[at + 2].c_str()) > 0;
			if (Epic) {
				EpicRoomClass::PlayerType const * const seated = Epic->By_Lobby(std::strtoul(parts[at + 3].c_str(), nullptr, 10));
				if (seated != nullptr) player.Key = seated->KeyID;
			} else if (Lan) {
				player.Key = parts[at + 3];
			}
			at += fields;
		}
		players.push_back(player);
	}
	Players = players;
	if ((int)Players.size() > RoomMax) {
		RoomMax = std::min(ROOM_MAX, (int)Players.size());
	}
	int const me = My_Index();
	if (TookBack && me >= 0 && !Players[me].Ready) {
		SaidReady = false;
		TookBack = false;
	}
}


/// <summary>
/// A guest's game starts only when its player said ready in this room and the host's last list
/// shows that seat ready. A room that starts without it is left.
/// </summary>
bool CnCNetClientClass::Agreed_To_Start(void)
{
	int const me = My_Index();
	if (SaidReady && me >= 0 && Players[me].Ready) return(true);
	Leave_Room_With(me < 0 ? "The host started the game without you, as you had lost your seat." : "The host started the game before you were ready.");
	return(false);
}


void CnCNetClientClass::Leave_Room_With(std::string const & why)
{
	Add_Log(SHELL_AMBER, why + " You left the room.");
	Leave_Room();
}


/// <summary>
/// Does every seat of a local network room belong to the key that uses its name on this machine, or
/// used it last, and is that player's address known? Asked anew when a player says ready and when the
/// host starts. What was in order then stays so, since whoever leaves for the match gives his name back.
/// </summary>
bool CnCNetClientClass::Everyone_Known(std::string & why, bool anew)
{
	if (anew) KnownSeats.clear();
	std::lock_guard<std::mutex> lock(Link->PeerLock);
	for (RoomPlayerType const & player : Players) {
		if (player.AI) continue;
		bool const own = Same_Nick(player.Name, Nick);
		std::string const seat = player.Name + ";" + player.Key;
		LanRoster::EntryType const * const known = KnownSeats.count(seat) > 0 ? Link->Roster.By_ID(player.Key) : Link->Roster.Last_With(player.Name);
		if (!own && (known == nullptr || known->Address == 0)) {
			why = "the address of " + player.Name + " is not known.";
			return(false);
		}
		if (player.Key != (own ? Link->Keys.ID() : known->ID)) {
			why = "another computer uses the name " + player.Name + " too.";
			return(false);
		}
		KnownSeats.insert(seat);
	}
	return(true);
}


void CnCNetClientClass::Apply_Options(std::string const & body)
{
	std::vector<std::string> parts = Split(body, ';');
	if ((int)parts.size() < 1 + RD_COUNT + 9) {
		Room_Log(SHELL_RED, "The host sent rules this build cannot read.");
		return;
	}
	int packed = atoi(parts[0].c_str());
	for (int check = 0; check < RC_COUNT; check++) {
		Checks[check] = (packed & (1 << check)) != 0;
	}
	for (int drop = 0; drop < RD_COUNT; drop++) {
		Drops[drop] = atoi(parts[1 + drop].c_str());
	}
	Drops[RD_CREDITS] = std::clamp(Drops[RD_CREDITS], 0, CreditStepCount - 1);
	Drops[RD_UNITS] = std::clamp(Drops[RD_UNITS], 0, 100);
	Drops[RD_TECH] = std::clamp(Drops[RD_TECH], 1, MPLAYER_BUILD_LEVEL_MAX);
	Drops[RD_SPEED] = std::clamp(Drops[RD_SPEED], 0, 6);

	// The host's game is put in force here too; its maps are then looked through afresh.
	bool relisted = Apply_Room_Game(Checks[RC_FIRESTORM]);
	int at = 1 + RD_COUNT;
	std::string hash = parts[at + 1];

	// The mode field is "Name" on the Definitive rules and "Name [Ruleset]" otherwise. A name this
	// build does not know, such as one from the official client, plays as the standard game.
	std::string modename = parts[at + 2];
	Ruleset = RULESET_DEFINITIVE;
	size_t open = modename.rfind(" [");
	if (open != std::string::npos && !modename.empty() && modename.back() == ']') {
		Ruleset = std::max(0, Rulesets::Find(modename.substr(open + 2, modename.size() - open - 3).c_str()));
		modename.erase(open);
	}
	Mode = std::max(0, GameModes::Find(modename.c_str()));
	Seed = atoi(parts[at + 6].c_str());
	MapName = parts[at + 8];
	// The time limit follows the official client's fields; a host without it plays the mode's own.
	TimeLimit = (int)parts.size() > at + 11 ? atoi(parts[at + 11].c_str()) : -1;
	HordeSetup = (int)parts.size() > at + 12 ? atoi(parts[at + 12].c_str()) : -1;
	RoomSecret = !Lan && (int)parts.size() > at + 13 && parts[at + 13].size() == 32 ? parts[at + 13] : std::string();
	if (relisted || hash != MapHash) {
		MapHash = hash;
		MapIndex = Find_Map(MapHash);
	}
}


/// <summary>
/// The host puts a seat's new options in place, turning back a color or start position
/// someone else already holds.
/// </summary>
void CnCNetClientClass::Apply_Seat(int index, RoomPlayerType const & wanted)
{
	if (!Host || index < 0 || index >= (int)Players.size()) return;
	int houses = (int)Room_Houses().size();
	if (wanted.Side < 0 || wanted.Side > houses || wanted.Color < 0 || wanted.Color > PlayerColors::COUNT || wanted.Start < 0 || wanted.Start > MAX_START_POSITIONS || wanted.Team < 0 || wanted.Team > 4) {
		Broadcast_Players();
		return;
	}
	RoomPlayerType & player = Players[index];
	for (int other = 0; other < (int)Players.size(); other++) {
		if (other == index) continue;
		if ((wanted.Color != 0 && Players[other].Color == wanted.Color) || (wanted.Start != 0 && Players[other].Start == wanted.Start)) {
			Broadcast_Players();
			return;
		}
	}
	if (wanted.Side != player.Side || wanted.Start != player.Start || wanted.Team != player.Team) Clear_Ready();
	player.Side = wanted.Side;
	player.Color = wanted.Color;
	player.Start = wanted.Start;
	player.Team = wanted.Team;
	player.AILevel = std::clamp(wanted.AILevel, 0, 2);
	Broadcast_Players();
}


/// <summary>
/// Asks for a seat's options to change: the host changes them, a guest asks the host.
/// </summary>
void CnCNetClientClass::Request_Options(int index, RoomPlayerType const & wanted)
{
	if (Room != ROOM_IN || index < 0 || index >= (int)Players.size()) return;
	if (Host) {
		Apply_Seat(index, wanted);
	} else if (index == My_Index()) {
		Room_CTCP("OR " + std::to_string(Pack_Bytes(wanted.Side, wanted.Color, wanted.Start, wanted.Team)));
	}
}


void CnCNetClientClass::Toggle_Ready(void)
{
	int index = My_Index();
	if (index < 0 || Host || Room != ROOM_IN) return;

	// A host on an older version can still set a room to the original rules, which this machine would not play.
	if (!Players[index].Ready && !Rulesets::Offered(Ruleset)) {
		Room_Log(SHELL_RED, std::string("This room is set to the ") + Rulesets::Name(Ruleset) + " rules, which this version no longer plays, so this match cannot be joined.");
		return;
	}
	if (!Players[index].Ready && Checks[RC_FIRESTORM] && !Addon_Installed(ADDON_FIRESTORM)) {
		Room_Log(SHELL_RED, "Firestorm is not installed here, so this match cannot be joined.");
		return;
	}
	std::string why;
	if (Lan && !Players[index].Ready && !Everyone_Known(why, true)) {
		Room_Log(SHELL_RED, "You cannot be ready yet: " + why);
		return;
	}
	TookBack = Players[index].Ready;
	if (!TookBack) SaidReady = true;
	Room_CTCP(std::string("R ") + (Players[index].Ready ? "0" : "1"));
}


void CnCNetClientClass::Add_AI(bool grow_room)
{
	if (!Host || Room != ROOM_IN) return;
	if (grow_room && CnCNetSeats::Grow(RoomMax, GrownSeats, (int)Players.size(), std::min(ROOM_MAX, GameModes::At(Mode).MaxPlayers))) {
		if (!Lan && !RoomChannel.empty()) {
			Send("MODE " + RoomChannel + " +l " + std::to_string(RoomMax));
		}
		BroadcastSoon = true;
	}
	if ((int)Players.size() >= RoomMax) return;
	RoomPlayerType ai;
	ai.AI = true;
	ai.AILevel = 2;
	ai.Color = Free_Color(-1) + 1;
	ai.Ready = true;
	Players.push_back(ai);
	Broadcast_Players();
}


void CnCNetClientClass::Remove_Player(int index)
{
	if (!Host || Room != ROOM_IN || index < 0 || index >= (int)Players.size()) return;
	if (Players[index].AI) {
		Players.erase(Players.begin() + index);
		Shrink_Grown_Room();
		Broadcast_Players();
	} else if (Players[index].Name != Nick) {
		EpicRoomClass::PlayerType const * const account = Epic ? Epic->By_Key(Players[index].Key) : nullptr;
		Send("KICK " + RoomChannel + " " + Players[index].Name + " :Removed by the host");
		if (account != nullptr) Epic->Put_Out(*account);
	}
}


/// <summary>
/// Seats grown for AI players are given back when an AI is removed, so a Discord match room (no
/// password, listed on CnCNet) never gains an open seat a stranger could take. A human who leaves
/// frees a seat as in any room, so the matched player can come back.
/// </summary>
void CnCNetClientClass::Shrink_Grown_Room(void)
{
	if (!Host || !CnCNetSeats::Shrink(RoomMax, GrownSeats, (int)Players.size())) return;
	if (!Lan && !RoomChannel.empty()) {
		Send("MODE " + RoomChannel + " +l " + std::to_string(RoomMax));
	}
	BroadcastSoon = true;
}


void CnCNetClientClass::Set_Map(int index)
{
	if (!Host || Room != ROOM_IN || index < 0 || index >= Session.Scenarios.Count()) return;
	MapIndex = index;
	MapHash = Map_Sha1(index);
	MapName = Session.Scenarios[index]->Description();
	for (RoomPlayerType & player : Players) player.Start = 0;
	Clear_Ready();
	Broadcast_Options();
	Broadcast_Players();
	BroadcastSoon = true;
}


void CnCNetClientClass::Set_Check(int check, bool on)
{
	if (!Host || Room != ROOM_IN || check < 0 || check >= RC_COUNT) return;
	bool fixed = false;
	if (Check_Forced(check, fixed)) return;
	if (check == RC_FIRESTORM && on && !Addon_Installed(ADDON_FIRESTORM)) return;
	Checks[check] = on;

	// The game the room is played as: remembered for the next room, and put in force, which
	// changes the maps on offer. The map picked stays if the other game lists it too.
	if (check == RC_FIRESTORM) {
		(Lan ? Settings.LanRoomFirestorm : Settings.RoomFirestorm) = on;
		Save_Settings();
		if (Apply_Room_Game(on)) {
			MapIndex = Find_Map(MapHash);
			if (MapIndex < 0 && Session.Scenarios.Count() > 0) {
				MapIndex = 0;
				MapHash = Map_Sha1(0);
				MapName = Session.Scenarios[0]->Description();
			}
			BroadcastSoon = true;
		}
	}
	if (check == RC_SHORT && on) Checks[RC_BASES] = true;
	if (check == RC_BASES && !on) Checks[RC_SHORT] = false;
	Clear_Ready();
	Broadcast_Options();
	Broadcast_Players();
}


static int Room_Mode_Rule(int check)
{
	int rule = -1;
	switch (check) {
		case RC_BASES: rule = MODERULE_BASES; break;
		case RC_CRATES: rule = MODERULE_CRATES; break;
		case RC_SHORT: rule = MODERULE_SHORT; break;
		case RC_FOG: rule = MODERULE_FOG; break;
		case RC_BRIDGES: rule = MODERULE_BRIDGES; break;
		case RC_REDEPLOY: rule = MODERULE_REDEPLOY; break;
		case RC_ENGINEER: rule = MODERULE_ENGINEER; break;
		case RC_ALLIES: rule = MODERULE_ALLIES; break;
		case RC_TRUCE: rule = MODERULE_TRUCE; break;
		case RC_BUILDQUEUES: rule = MODERULE_BUILDQUEUES; break;
		case RC_FRIENDLYFIRE: rule = MODERULE_FRIENDLYFIRE; break;
		case RC_SHAREDCREDITS: rule = MODERULE_SHAREDCREDITS; break;
	}
	return(rule);
}


/// <summary>
/// Does the room's mode fix this rule? If so, value receives what it is fixed to.
/// </summary>
bool CnCNetClientClass::Check_Forced(int check, bool & value) const
{
	int const rule = Room_Mode_Rule(check);
	return(rule >= 0 && GameModes::Is_Forced(Mode, rule, value));
}


/// <summary>
/// The mode as the game list and the rules message carry it.
/// </summary>
std::string CnCNetClientClass::Mode_Field(void) const
{
	// The standard game on the Definitive rules keeps the name the official client knows.
	std::string field = Mode == 0 ? std::string(GAME_MODE) : std::string(GameModes::At(Mode).Name);
	if (Ruleset != RULESET_DEFINITIVE) {
		field += std::string(" [") + Rulesets::ID(Ruleset) + "]";
	}
	return(field);
}


void CnCNetClientClass::Set_Mode(int mode)
{
	if (!Host || Room != ROOM_IN || mode < 0 || mode >= GameModes::Count()) return;
	Mode = mode;
	TimeLimit = -1;
	HordeSetup = -1;

	// A mode with a short list of maps (Horde Defence) moves off a map it does not offer.
	if (MapIndex < 0 || MapIndex >= Session.Scenarios.Count() || !GameModes::Offers_Map(Mode, Session.Scenarios[MapIndex])) {
		for (int index = 0; index < Session.Scenarios.Count(); index++) {
			if (GameModes::Offers_Map(Mode, Session.Scenarios[index])) {
				MapIndex = index;
				MapHash = Map_Sha1(index);
				MapName = Session.Scenarios[index]->Description();
				for (RoomPlayerType & player : Players) player.Start = 0;
				break;
			}
		}
	}
	for (int check = 0; check < RC_COUNT; check++) {
		bool value = false;
		if (Check_Forced(check, value)) Checks[check] = value;
	}
	if (GameModes::At(Mode).Teams == MODETEAMS_NONE) {
		for (RoomPlayerType & player : Players) player.Team = 0;
	}
	Clear_Ready();
	Broadcast_Options();
	Broadcast_Players();
	BroadcastSoon = true;
}


void CnCNetClientClass::Set_Ruleset(int ruleset)
{
	if (!Host || Room != ROOM_IN || !Rulesets::Offered(ruleset)) return;
	Ruleset = ruleset;
	Clear_Ready();
	Broadcast_Options();
	Broadcast_Players();
	BroadcastSoon = true;
}


void CnCNetClientClass::Set_Horde_Setup(int setup)
{
	if (!Host || Room != ROOM_IN || !GameModes::At(Mode).Horde) return;
	HordeSetup = setup;
	if (!Horde::Setup_Versus(Mode, HordeSetup)) {
		for (RoomPlayerType & player : Players) player.Team = 0;
	}
	Clear_Ready();
	Broadcast_Options();
	Broadcast_Players();
}


void CnCNetClientClass::Set_Time_Limit(int minutes)
{
	if (!Host || Room != ROOM_IN || !GameModes::Takes_Time_Limit(Mode)) return;
	TimeLimit = minutes;
	Clear_Ready();
	Broadcast_Options();
	Broadcast_Players();
}


void CnCNetClientClass::Set_Drop(int drop, int value)
{
	if (!Host || Room != ROOM_IN || drop < 0 || drop >= RD_COUNT) return;
	Drops[drop] = value;
	Clear_Ready();
	Broadcast_Options();
	Broadcast_Players();
}


bool CnCNetClientClass::Can_Start(std::string & why) const
{
	if (Room != ROOM_IN) { why = "STARTING" SHELL_ELLIPSIS; return(false); }
	for (RoomPlayerType const & player : Players) {
		if (!player.AI && !player.Ready && player.Name != Nick) {
			why = "WAITING FOR " + Shell_Upper(player.Name.c_str());
			return(false);
		}
	}
	if (Human_Count() < 2) { why = "WAITING FOR ANOTHER PLAYER"; return(false); }
	if (MapIndex < 0) { why = "PICK A MAP"; return(false); }

	// What the mode asks of the seats.
	GameModeType const & mode = GameModes::At(Mode);
	if ((int)Players.size() > mode.MaxPlayers) {
		why = Shell_Upper(mode.Name) + " SEATS " + std::to_string(mode.MaxPlayers);
		return(false);
	}
	if (mode.Teams == MODETEAMS_FIXED) {
		unsigned teams = 0;
		for (RoomPlayerType const & player : Players) {
			if (player.Team <= 0) { why = "PUT EVERY PLAYER ON A TEAM"; return(false); }
			teams |= 1u << player.Team;
		}
		if ((teams & (teams - 1)) == 0) { why = Shell_Upper(mode.Name) + " NEEDS TWO TEAMS"; return(false); }
	}
	if (!Rulesets::Offered(Ruleset)) { why = Shell_Upper(Rulesets::Name(Ruleset)) + " RULES NO LONGER PLAYED"; return(false); }
	if (!Lan && !TunnelKnown) { why = "FINDING A RELAY SERVER" SHELL_ELLIPSIS; return(false); }
	return(true);
}


/// <summary>
/// The host settles every random choice so all machines agree on it, sends the final
/// seats, and asks the tunnel for the players' ports. The start goes out once they arrive.
/// </summary>
void CnCNetClientClass::Begin_Start(void)
{
	std::string why;
	if (!Host || !Can_Start(why)) return;
	if (Lan && !Everyone_Known(why, true)) {
		Room_Log(SHELL_RED, "The game could not be started: " + why);
		return;
	}

	std::mt19937 random(Seed ^ GetTickCount());
	int houses = (int)Room_Houses().size();
	for (RoomPlayerType & player : Players) {
		player.OpenSide = player.Side == 0;
		player.OpenColor = player.Color == 0;
		if (player.Side == 0 && houses > 0) player.Side = 1 + (int)(random() % houses);
	}
	for (int index = 0; index < (int)Players.size(); index++) {
		if (Players[index].Color == 0) Players[index].Color = Free_Color(index) + 1;
	}
	GameID = (int)(random() & 0x3FFFFFFF);
	Broadcast_Players();

	// Machines on one network play straight to each other, each on the spawner's port. Copies of the
	// game on one computer count on from there.
	if (Lan) {
		std::string seats = std::to_string(GameID);
		LanRoster::AddressesType const own = Own_Addresses(*Link);
		std::map<std::uint32_t, int> copies;
		for (RoomPlayerType & player : Players) {
			if (player.AI) continue;
			LanRoster::EntryType peer;
			Lan_Peer(*Link, player.Key, peer);
			bool const here = std::find(own.begin(), own.end(), peer.Address) != own.end();
			int const copy = copies[here ? 0 : peer.Address]++;
			player.Port = Settings.LanGamePort + (Settings.LanGamePort + copy > 65535 ? -copy : copy);
			seats += ";" + player.Name + ";0.0.0.0:" + std::to_string(player.Port);
		}

		// Lines can get lost, so the start goes out five times, each time after the seats and rules it goes with.
		for (int round = 0; round < 5; round++) {
			if (round > 0) Sleep(100);
			Broadcast_Options();
			Broadcast_Players();
			StartText = seats + ";" + State_Digest();
			Room_CTCP("STARTV2 " + StartText);
		}
		Launch();
		return;
	}

	// A version 3 relay needs nothing handed out: each machine registers itself under an ID
	// the host deals, and the relay forwards by those IDs.
	if (Tunnel.Version == 3) {
		std::string message = "STARTV3 " + std::to_string(GameID) + ";" + Tunnel.Address + ":" + std::to_string(Tunnel.Port);
		std::set<unsigned> used;
		for (RoomPlayerType & player : Players) {
			if (player.AI) continue;
			unsigned id = 0;
			while (id == 0 || used.count(id) > 0) id = (unsigned)random();
			used.insert(id);
			player.TunnelId3 = id;
			message += ";" + player.Name + ";" + std::to_string(id);
		}
		Room_CTCP(message);
		Launch();
		return;
	}

	Room = ROOM_STARTING;
	Room_Log(SHELL_BLUE, "Contacting the relay server" SHELL_ELLIPSIS);
	TunnelJob->PortsDone = false;
	std::thread(Tunnel_Request_Ports, TunnelJob, Tunnel.Address, Tunnel.Port, Human_Count()).detach();
}


// Lets the lines of those in the Epic room through and of nobody else.
void CnCNetClientClass::Note_Epic_Players(void)
{
	if (Link->RelayRevision == Epic->Revision()) return;
	Link->RelayRevision = Epic->Revision();
	std::lock_guard<std::mutex> lock(Link->PeerLock);
	Link->RelayKeys.clear();
	for (EpicRoomClass::PlayerType const & player : Epic->Others()) Link->RelayKeys.insert(player.Key);
}


/// <summary>
/// A room over an Epic relay has no lobby around it: the host's opens by itself, the others go straight in, and it is
/// over for whoever is out of it. One for two friends is over once either is.
/// </summary>
void CnCNetClientClass::Epic_Step(DWORD now)
{
	if (Room == ROOM_LAUNCH || !EpicOver.empty()) return;
	Epic->Tick();
	if (Link->RelayPort == 0) Epic_Listen();
	Note_Epic_Players();
	if (Room == ROOM_IN) {
		EpicEntered = true;
		Note_Accounts();
		if (Host) Put_Out_Strays(now);
	}
	if (EpicEntered && Room == ROOM_NONE) {
		EpicOver = Log.empty() ? std::string("The room was closed.") : Log.back().Text;
	} else if (!Epic->Is_Open()) {
		EpicOver = Epic->Why();
		if (EpicOver.empty()) EpicOver = Epic->Friends ? "Your friend left the room or the connection was lost." : "The connection to the room was lost.";
	} else if (State == CNC_FAILED) {
		EpicOver = "The game room could not be opened on this PC.";
	} else if (!EpicEntered && now - EpicSince >= EPIC_JOIN_WAIT) {
		EpicOver = Epic->Friends ? "Your friend's game did not answer. Make a new invitation."
			: Epic->Host ? "The game room could not be opened on this PC." : "The room's host did not answer.";
	} else if (State == CNC_ONLINE && Room == ROOM_NONE) {
		std::string why;
		if (Epic->Host) {
			Host_Room(Epic->Name, Epic->Seats, Epic->Password);
			return;
		}
		for (auto const & entry : Games) {
			if (entry.second.Key != Epic->HostKeyID) continue;
			if (!Game_Joinable(entry.second, why)) {
				if (!Epic->Friends) EpicOver = "The game is full or locked.";
				break;
			}
			CnCNetGameType const game = entry.second;
			Join_Room(game, Epic->Password);
			break;
		}
	}
	if (!EpicOver.empty()) DebugString("Epic room: over (%s)\n", EpicOver.c_str());
}


// Says who somebody is at Epic when he plays under another name than his account's.
void CnCNetClientClass::Note_Accounts(void)
{
	for (EpicRoomClass::PlayerType const & player : Epic->Others()) {
		auto const seat = std::find_if(Players.begin(), Players.end(), [&](RoomPlayerType const & seated) {return(!seated.AI && seated.Key == player.KeyID);});
		std::string const account = Epic->Account(player);
		if (seat == Players.end() || account.empty() || !Accounted.insert(player.KeyID).second) continue;
		if (account != seat->Name) Room_Log(SHELL_MUTED, seat->Name + " is " + account + " on Epic.");
	}
}


// Whom Epic has let in but who never takes a seat keeps others out, so the host puts him out.
void CnCNetClientClass::Put_Out_Strays(DWORD now)
{
	std::map<std::string, DWORD> strays;
	for (EpicRoomClass::PlayerType const & player : Epic->Others()) {
		if (std::any_of(Players.begin(), Players.end(), [&](RoomPlayerType const & seated) {return(!seated.AI && seated.Key == player.KeyID);})) continue;
		DWORD & since = strays[player.KeyID];
		auto const known = Strays.find(player.KeyID);
		since = known != Strays.end() ? known->second : now;
		if (now - since < EPIC_JOIN_WAIT) continue;
		Epic->Put_Out(player);
		since = now;
	}
	Strays.swap(strays);
}


/// <summary>
/// Takes back a start nobody has heard of: its ports are still being asked for, or it waits here for its turn.
/// </summary>
/// <returns>bool; Was there one? The room is open again then.</returns>
bool CnCNetClientClass::Call_Off_Start(void)
{
	if (Room != ROOM_STARTING) {
		// The start stands right in front of its PING, and STRTD right behind that.
		auto const ping = std::find(Outbox.begin(), Outbox.end(), "PING :start");
		if (Room != ROOM_LAUNCH || ping == Outbox.end() || ping == Outbox.begin()) return(false);
		Outbox.erase(ping - 1, ping + 2);
	}
	for (RoomPlayerType & player : Players) {
		if (player.OpenSide) player.Side = 0;
		if (player.OpenColor) player.Color = 0;
	}
	StartRead = true;
	Room = ROOM_IN;
	BroadcastSoon = true;
	return(true);
}


/// <summary>
/// Writes the spawner's launch file and the map, as the CnCNet client writes them.
/// </summary>
bool CnCNetClientClass::Write_Spawn(std::string & fault)
{
	if (MapIndex < 0) { fault = "the map is missing on this machine."; return(false); }
	if (!Lan && (!TunnelKnown || Tunnel.Port <= 0)) { fault = "no relay server was agreed."; return(false); }
	bool const relayed = !Lan || Epic != nullptr;
	int me = My_Index();
	if (me < 0) { fault = "this player is not in the game."; return(false); }
	std::string map;
	if (!Read_Map(MapIndex, map)) { fault = "the map could not be read."; return(false); }

	std::string directory = Game_Directory();
	FILE * file = fopen((directory + "spawnmap.ini").c_str(), "wb");
	if (file == nullptr) { fault = "spawnmap.ini could not be written."; return(false); }
	fwrite(map.data(), 1, map.size(), file);
	fclose(file);

	// The spawner orders people by color, then name; computers follow in the room's order.
	std::vector<int> order;
	for (int index = 0; index < (int)Players.size(); index++) if (!Players[index].AI) order.push_back(index);
	std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
		if (Players[a].Color != Players[b].Color) return(Players[a].Color < Players[b].Color);
		return(_stricmp(Players[a].Name.c_str(), Players[b].Name.c_str()) < 0);
	});
	for (int index = 0; index < (int)Players.size(); index++) if (Players[index].AI) order.push_back(index);

	int humans = Human_Count();
	int ais = (int)Players.size() - humans;

	file = fopen((directory + "SPAWN.INI").c_str(), "w");
	if (file == nullptr) { fault = "SPAWN.INI could not be written."; return(false); }

	auto yes = [](bool on) {return(on ? "Yes" : "No");};
	RoomPlayerType const & self = Players[me];
	fprintf(file, "[Settings]\n");
	fprintf(file, "Name=%s\n", Launch_Text(self.Name).c_str());
	fprintf(file, "Scenario=spawnmap.ini\n");
	fprintf(file, "UIGameMode=%s\n", Mode == 0 ? GAME_MODE : GameModes::At(Mode).ID);
	fprintf(file, "Ruleset=%s\n", Rulesets::ID(Ruleset));
	fprintf(file, "TimeLimit=%d\n", GameModes::Time_Limit(Mode, TimeLimit));
	fprintf(file, "HordeSetup=%d\n", HordeSetup);
	fprintf(file, "UIMapName=%s\n", Launch_Text(MapName).c_str());
	fprintf(file, "PlayerCount=%d\n", humans);
	fprintf(file, "Side=%d\n", House_Of(self.Side));
	fprintf(file, "Color=%d\n", self.Color - 1);
	fprintf(file, "AIPlayers=%d\n", ais);
	fprintf(file, "Seed=%d\n", Seed);
	fprintf(file, "GameID=%d\n", GameID);
	fprintf(file, "Host=%s\n", yes(Host));
	fprintf(file, "HostName=%s\n", Launch_Text(RoomHost).c_str());
	fprintf(file, "Port=%d\n", self.Port);
	if (relayed && Tunnel.Version == 3) {
		fprintf(file, "TunnelId=%u\n", self.TunnelId3);
	}
	fprintf(file, "Bases=%s\n", yes(Checks[RC_BASES]));
	fprintf(file, "Crates=%s\n", yes(Checks[RC_CRATES]));
	fprintf(file, "ShortGame=%s\n", yes(Checks[RC_SHORT]));
	fprintf(file, "FogOfWar=%s\n", yes(Checks[RC_FOG]));
	fprintf(file, "BridgeDestroy=%s\n", yes(Checks[RC_BRIDGES]));
	fprintf(file, "MCVRedeploy=%s\n", yes(Checks[RC_REDEPLOY]));
	fprintf(file, "MultiEngineer=%s\n", yes(Checks[RC_ENGINEER]));
	fprintf(file, "AlliesAllowed=%s\n", yes(Checks[RC_ALLIES]));
	fprintf(file, "HarvesterTruce=%s\n", yes(Checks[RC_TRUCE]));
	fprintf(file, "BuildOffAlly=%s\n", yes(Checks[RC_BUILDOFFALLY]));
	fprintf(file, "Firestorm=%s\n", yes(Checks[RC_FIRESTORM]));
	fprintf(file, "MultipleQueues=%s\n", yes(Checks[RC_BUILDQUEUES]));
	fprintf(file, "FriendlyFire=%s\n", yes(Checks[RC_FRIENDLYFIRE]));
	fprintf(file, "SharedCredits=%s\n", yes(Checks[RC_SHAREDCREDITS]));
	fprintf(file, "Credits=%d\n", CreditSteps[std::clamp(Drops[RD_CREDITS], 0, CreditStepCount - 1)]);
	fprintf(file, "UnitCount=%d\n", Drops[RD_UNITS]);
	fprintf(file, "TechLevel=%d\n", Drops[RD_TECH]);
	fprintf(file, "GameSpeed=%d\n", Drops[RD_SPEED]);
	if (relayed) {
		fprintf(file, "\n[Tunnel]\nIp=%s\nPort=%d\nVersion=%d\n", Launch_Text(Tunnel.Address).c_str(), Tunnel.Port, Tunnel.Version);
	}

	int other = 1;
	for (int index = 0; index < (int)Players.size(); index++) {
		RoomPlayerType const & player = Players[index];
		if (player.AI || index == me) continue;

		// On the local network each machine is reached at the address its lines came from.
		in_addr address;
		address.s_addr = player.Address;
		fprintf(file, "\n[Other%d]\nName=%s\nSide=%d\nColor=%d\nIp=%s\nPort=%d\n", other, Launch_Text(player.Name).c_str(), House_Of(player.Side), player.Color - 1, inet_ntoa(address), player.Port);
		if (relayed && Tunnel.Version == 3) {
			fprintf(file, "TunnelId=%u\n", player.TunnelId3);
		}
		other++;
	}

	// Computer seats are named by where they fall after the people.
	if (ais > 0) {
		std::string handicaps = "\n[HouseHandicaps]\n";
		std::string countries = "\n[HouseCountries]\n";
		std::string colors = "\n[HouseColors]\n";
		for (int at = humans; at < (int)order.size(); at++) {
			RoomPlayerType const & player = Players[order[at]];
			std::string key = "Multi" + std::to_string(at + 1) + "=";
			handicaps += key + std::to_string((int)Computer_Handicap(player.AILevel)) + "\n";
			countries += key + std::to_string(House_Of(player.Side)) + "\n";
			colors += key + std::to_string(player.Color - 1) + "\n";
		}
		fputs((handicaps + countries + colors).c_str(), file);
	}

	std::string starts;
	for (int at = 0; at < (int)order.size(); at++) {
		int start = Players[order[at]].Start;
		if (start > 0) starts += "Multi" + std::to_string(at + 1) + "=" + std::to_string(start - 1) + "\n";
	}
	if (!starts.empty()) fprintf(file, "\n[SpawnLocations]\n%s", starts.c_str());

	static char const * const _ordinals[16] = {
		"HouseAllyOne", "HouseAllyTwo", "HouseAllyThree", "HouseAllyFour",
		"HouseAllyFive", "HouseAllySix", "HouseAllySeven", "HouseAllyEight",
		"HouseAllyNine", "HouseAllyTen", "HouseAllyEleven", "HouseAllyTwelve",
		"HouseAllyThirteen", "HouseAllyFourteen", "HouseAllyFifteen", "HouseAllySixteen"
	};
	for (int at = 0; at < (int)order.size(); at++) {
		int team = Players[order[at]].Team;
		if (team == 0) continue;
		int allies = 0;
		std::string section;
		for (int with = 0; with < (int)order.size(); with++) {
			if (with == at || Players[order[with]].Team != team) continue;
			if (allies >= (int)std::size(_ordinals)) break;
			section += std::string(_ordinals[allies++]) + "=" + std::to_string(with) + "\n";
		}
		if (!section.empty()) fprintf(file, "\n[Multi%d_Alliances]\n%s", at + 1, section.c_str());
	}

	fclose(file);
	return(true);
}


/// <summary>
/// Works out the keys that cover this player's datagrams to and from each other player, and leaves
/// them for the game that is started next. The launch file does not hold them. The keys come from
/// the whole start as well, so machines that were told different starts do not reach each other.
/// </summary>
bool CnCNetClientClass::Hand_Over_Keys(std::string & fault)
{
	if (!Everyone_Known(fault, false)) return(false);
	if (Epic) {
		// The match reaches the relay helper as it would reach one of CnCNet's version 3 relays.
		Tunnel = TunnelType();
		Tunnel.Address = "127.0.0.1";
		Tunnel.Port = Epic->Port();
		Tunnel.Version = 3;
		if (Tunnel.Port == 0) {
			fault = "the Epic relay is gone.";
			return(false);
		}
	}
	std::string const & own = Link->Keys.Key();
	std::vector<PacketSeal::PeerType> peers;
	for (RoomPlayerType & player : Players) {
		if (player.AI) continue;
		if (player.Port < 1 || player.Port > 65535) {
			fault = player.Name + " was given no port.";
			return(false);
		}
		if (Epic) {
			EpicRoomClass::PlayerType const * const seated = Epic->By_Key(player.Key);
			if (seated == nullptr) {
				fault = player.Name + " is not in this room.";
				return(false);
			}
			player.TunnelId3 = seated->Match;
		}
		if (player.Name == Nick) continue;
		LanRoster::EntryType known;
		LanKeys::SecretType secret;
		if (!Lan_Peer(*Link, player.Key, known) || known.Address == 0 || !Link->Keys.Share(known.Key, secret)) {
			fault = "the address of " + player.Name + " is not known.";
			return(false);
		}
		player.Address = known.Address;
		PacketSeal::PeerType peer;
		peer.Address = known.Address;
		peer.Port = htons((unsigned short)player.Port);
		if (Epic) {
			peer.Address = player.TunnelId3;
			peer.Port = htons(TUNNEL_V3_PEER_PORT);
		}
		peer.Send = LanKeys::Match_Key(secret, StartText, own, known.Key);
		peer.Receive = LanKeys::Match_Key(secret, StartText, known.Key, own);
		if (peer.Send == LanKeys::SecretType() || peer.Receive == LanKeys::SecretType()) {
			fault = "the match's keys could not be made.";
			return(false);
		}
		peers.push_back(peer);
	}
	if (PacketSeal::Hand_Over((uint32_t)GameID, peers)) return(true);
	fault = "the match's keys could not be handed over.";
	return(false);
}


void CnCNetClientClass::Launch(void)
{
	std::string fault;
	PacketSeal::Withdraw();
	if ((Lan && !Hand_Over_Keys(fault)) || !Write_Spawn(fault)) {
		PacketSeal::Withdraw();
		GameID = 0;		// The host's next start line may try again.
		Room = ROOM_IN;
		Room_Log(SHELL_RED, "The game could not be started: " + fault);
		DebugString("CnCNet: launch failed: %s\n", fault.c_str());
		return;
	}
	if (Host) {
		// The list hears the room has closed; the guests' start goes out in front of it.
		Room = ROOM_LAUNCH;
		if (!Lan) {
			// The server drops what it has not read when the connection ends, so it is asked to answer once it is this far.
			Send("PING :start");
			StartRead = false;
			Room_Log(SHELL_BLUE, "The game is starting" SHELL_ELLIPSIS);
		}
		Room_CTCP("STRTD");
		Broadcast_Game();
	}
	Room = ROOM_LAUNCH;
	DebugString("CnCNet: match %d written for the spawner\n", GameID);
	// A host's start goes out at the server's pace, since his page stays until it has been read.
	if (StartRead) Flush_Sends();
}


//---------------------------------------------------------------------------------------
// The screen
//---------------------------------------------------------------------------------------

enum CnCNetHitType {
	CH_BACK,
	CH_GAME,
	CH_CHAT,
	CH_RETRY,
	CH_HOST,
	CH_JOIN,
	CH_CREATE_NAME,
	CH_CREATE_MAX,
	CH_CREATE_PASSWORD,
	CH_CREATE_GO,
	CH_CREATE_CANCEL,
	CH_PASSWORD_FIELD,
	CH_PASSWORD_GO,
	CH_PASSWORD_CANCEL,
	CH_LEAVE,
	CH_READY,
	CH_START,
	CH_ADD_AI,
	CH_SEAT_SIDE,
	CH_SEAT_COLOR,
	CH_SEAT_START,
	CH_SEAT_TEAM,
	CH_SEAT_AI,
	CH_START_PICK,
	CH_SEAT_REMOVE,
	CH_MAP,
	CH_MAPSCROLL,
	CH_CHECK,
	CH_DROP,
	CH_MODE,
	CH_RULESET,
	CH_BLOCK,
	CH_STATUS,
	CH_CONN_RETRY,
	CH_CONN_CLOSE,
	CH_CONN_DISCONNECT,
	CH_CONN_MENU,
	CH_CONN_SIGN_IN,
	CH_SETTINGS,
	CH_SET_TOGGLE,
	CH_SET_RELAYMODE,
	CH_SET_CHOOSE,
	CH_SET_CLOSE,
	CH_RELAY_PICK,
	CH_RELAY_CLOSE,
	CH_RELAY_REFRESH,
	CH_RELAY_SCROLL,
	CH_ROOM_RELAY,
	CH_SET_MESSAGES,
	CH_SET_GAME,
	CH_USER,
	CH_LOBBY,
	CH_LOBBY_UNREAD,
	CH_GAME_LIST,
	CH_GAME_SORT,
	CH_GAME_FILTER,
	CH_GAME_SOURCE,
	CH_GAME_SEARCH,
	CH_GAME_SEARCH_CLEAR,
	CH_GAME_CLEAR,
	CH_EXPANSION,
	CH_TIME_LIMIT,
	CH_HORDE_SETUP,		// Horde Defence's rows; arg is Horde::SetupFieldType.
	CH_INVITE,
	CH_INVITE_CLOSE,
	CH_INVITE_SERVICE,
	CH_INVITE_SEND,
	CH_INVITE_FRIEND,
	CH_INVITE_PAGE,
	CH_INVITE_LINK,
	CH_INVITE_REFRESH,
	CH_INVITE_PASTE,
	CH_INVITE_ACCEPT,
	CH_INVITE_DECLINE,
	CH_INVITE_REVOKE,
	CH_USER_LIST,
	CH_USER_SCROLL,
};

// The columns of the game list, each of which the list can be sorted by.
enum GameSortType {
	GSORT_NAME,
	GSORT_HOST,
	GSORT_MAP,
	GSORT_PLAYERS,
	GSORT_PING,

	GSORT_COUNT
};

char const * const GameSortName[GSORT_COUNT] = {"NAME", "HOST", "MAP", "PLAYERS", "PING"};

// The on and off filters over the game list, in the order they are shown.
enum GameFilterType {
	GFILTER_PASSWORD,
	GFILTER_FULL,
	GFILTER_LOCKED,
	GFILTER_VERSION,
	GFILTER_FRIENDS,

	GFILTER_COUNT
};

char const * const GameFilterName[GFILTER_COUNT] = {"NO PASSWORD", "NOT FULL", "NOT LOCKED", "MY VERSION", "FRIENDS"};

bool CnCNetSettingsType::* const GameFilterValue[GFILTER_COUNT] = {
	&CnCNetSettingsType::HidePassworded, &CnCNetSettingsType::HideFull, &CnCNetSettingsType::HideLocked,
	&CnCNetSettingsType::OnlyThisVersion, &CnCNetSettingsType::FriendsGamesOnly
};

enum OverlayType {
	OVERLAY_NONE,
	OVERLAY_CREATE,
	OVERLAY_PASSWORD,
	OVERLAY_CONNECTION,
	OVERLAY_SETTINGS,
	OVERLAY_RELAY,
	OVERLAY_INVITE,
};

// The CnCNet settings the player can change, in the order they are shown.

enum FieldType {
	FIELD_CHAT,
	FIELD_ROOM_NAME,
	FIELD_ROOM_PASSWORD,
	FIELD_JOIN_PASSWORD,
	FIELD_SEARCH,
};


struct CnCNetMenuSessionType
{
	std::string Profile;
	std::unique_ptr<CnCNetClientClass> Client;
	bool Disconnected = false;
	bool Automatic = false;
	ULONGLONG RetryAt = 0;
	ULONGLONG Deadline = 0;
};

CnCNetMenuSessionType MenuSession;


void Use_Menu_Profile(void)
{
	if (MenuSession.Profile == Profiles.Name()) return;
	MenuSession = {};
	MenuSession.Profile = Profiles.Name();
	Load_Settings();
}


// Test only (HoloShot, HoloShotSet=p2a): the next screen gets a client that never connects, and nothing is loaded.
bool _HoloShotClient = false;
bool InvitePending = false;
std::string PendingCode;

enum class InviteService { Discord, Epic, Steam, Code };

struct InviteTargetType
{
	InviteService Service;
	std::string FriendId;
	std::string Name;
};

std::optional<InviteTargetType> PendingHost;
constexpr float INVITE_WIDTH = 1680.0f;
constexpr float INVITE_HEIGHT = 932.0f;


class InvitePickerBaseClass : public ShellScreenClass
{
	protected:
		void Render_Picker(ShellCanvasClass & canvas, HoloRectType area, CnCNetClientClass const * host);
		void Picker_Click(int id, int arg);
		bool Takes_Code(void) const {return(Service == InviteService::Code || Service == InviteService::Steam);}
		void Next_Service(void) {Picker_Click(CH_INVITE_SERVICE, ((int)Service + ((GetKeyState(VK_SHIFT) & 0x8000) ? 3 : 1)) % 4);}
		bool Picker_Tick(void);
		bool Ready_To_Invite(void) const;
		bool Read_Room_Code(std::string & code);
		void Render_QR(ShellCanvasClass & canvas, std::string const & code, float x, float y, float size);

		std::string QRText;
		int QRSize = 0;
		std::vector<uint32_t> QRPixels;
		InviteService Service = InviteService::Discord;
		InviteService DrawnService = InviteService::Discord;
		HoloRectType DrawnFriends;
		int FriendPage = 0;
		std::vector<std::pair<std::string, std::string>> ShownFriends;
		std::string FriendId;
		std::string FriendName;
		std::string InviteStatus;
		bool SendingInvite = false;
		bool SendingEpic = false;
		bool WasLinked = false;
		std::string EpicStatus;
		std::vector<DiscordSocialLogic::FriendInfoType> SampleFriends;
};


class InvitePickerClass : public InvitePickerBaseClass
{
	public:
		InvitePickerClass(void)
		{
			Use_Backdrop(170);
			Use_MenuStudio_Skin();
		}

		void Shoot(void (*shoot)(void *, char const *), void * context)
		{
			for (int i = 1; i < 8; ++i) {
				DiscordSocialLogic::FriendInfoType sample;
				sample.UserId = std::to_string(i);
				sample.Username = "player" + sample.UserId;
				sample.DisplayName = "Commander " + sample.UserId;
				sample.Status = i < 4 ? "online" : "offline";
				SampleFriends.push_back(sample);
			}
			Begin();
			Shot_Modal_Frame();
			Picker_Click(CH_INVITE_FRIEND, 1);
			Shot_Modal_Frame();
			shoot(context, FriendId == "2" && !PendingHost ? "mp_friends" : "mp_friends_FAILED");
			Picker_Click(CH_INVITE_SERVICE, (int)InviteService::Epic);
			Shot_Modal_Frame();
			shoot(context, FriendId.empty() && !PendingHost ? "mp_epic" : "mp_epic_FAILED");
			Picker_Click(CH_INVITE_SERVICE, (int)InviteService::Steam);
			Shot_Modal_Frame();
			shoot(context, Ready_To_Invite() && !PendingHost ? "mp_steam" : "mp_steam_FAILED");
			End();
		}

	protected:
		float Box_Width(void) const override {return(INVITE_WIDTH);}
		float Box_Height(void) const override {return(INVITE_HEIGHT);}
		HoloRectType Navigation_Region(void) const override {return(DrawnFriends);}
		bool Tick(DWORD) override
		{
			if (!SampleFriends.empty()) return(false);
			Discord_Pump();
			OpenTSEpic::Tick();
			return(Picker_Tick());
		}

		void Render(ShellCanvasClass & canvas) override
		{
			Panel(canvas, 0, 0, Box_Width(), Box_Height());
			auto const trim = Shell_Highlight(canvas);
			canvas.Fill(0, 0, Box_Width(), 3, trim);
			canvas.Fill(0, Box_Height() - 3, Box_Width(), 3, trim);
			Render_Picker(canvas, {0, 0, Box_Width(), Box_Height()}, nullptr);
		}

		int Click(int id, int arg, int direction) override
		{
			if (direction <= 0) return(-1);
			if (id == CH_INVITE_CLOSE) return(0);
			if (id == CH_INVITE_SEND && DrawnService == Service && Ready_To_Invite()) {
				PendingHost = InviteTargetType{Service, FriendId, FriendName};
				return(1);
			}
			if (id == CH_INVITE_PASTE && DrawnService == Service && Takes_Code() && Read_Room_Code(PendingCode)) return(1);
			Picker_Click(id, arg);
			return(-1);
		}

		int Key(int code, int) override
		{
			if (code == VK_ESCAPE) return(0);
			if (code == VK_TAB) Next_Service();
			return(-1);
		}
};


// The games at Epic, for as long as their list or a room from it is open.
std::unique_ptr<EpicLobbyClass> EpicLobby;

int const SCREEN_ENTER = 3;		// What the list of games at Epic ends with once a room is to be opened.


class CnCNetScreenClass : public InvitePickerBaseClass
{
	public:
		CnCNetScreenClass(bool lan, bool list = false);
		~CnCNetScreenClass(void);

		bool const Lan;
		bool const List;		// The games at Epic, without anybody to talk to.
		bool const Epic;		// A room over an Epic relay, without a lobby.

		// Test only (-SHELLSHOT=): pictures of a hosted room of eight and of sixteen seats.
		void Shoot_Room(char const * folder);
		// Test only (HoloShot, HoloShotSet=p2a): the lobby with made-up games, users and chat, and a hosted room, on the
		// holotable (queue/w2/holopages-2520.md, part 2). Nothing connects.
		void Holo_Shoot(char const * folder, char const * scheme);

	protected:
		virtual void Render(ShellCanvasClass & canvas) override;
		virtual int Click(int id, int arg, int direction) override;
		virtual int Key(int code, int key) override;
		virtual void Drag(int id, int arg, float fraction) override;
		virtual void Wheel(int id, int arg, int steps) override;
		virtual void Select_Dropdown(int id, int arg, int value) override;
		virtual bool Tick(DWORD now) override;
		virtual int Poll(void) override;
		virtual bool Runs_Unfocused(void) const override {return(Epic || List);}	// Friends talk and players sign in to Epic in another program meanwhile.
		virtual bool Text_Active(void) const override {return(true);}
		virtual int Navigation_Page(void) const override
		{
			// Settings opens the relay list, and an invitation can open room creation.
			int const page = Showing_Room() ? 4 : 0;
			switch (Overlay) {
				case OVERLAY_NONE: return(page);
				case OVERLAY_INVITE: return(page + (Invite_Prompt() ? 3 : 2));
				case OVERLAY_CREATE: return(page + 3);
				case OVERLAY_RELAY: return(page + 2);
				default: return(page + 1);
			}
		}
		HoloRectType Navigation_Region(void) const override;
		virtual void Holo_Frame(double dt) override
		{
			if (!Holo_Page()) return;
			HoloShellClass & holo = HoloShellClass::Get();
			holo.Set_Pointer(MouseX, MouseY);
			holo.Fill_Studio_Backdrop(dt, HOLO_VIEW_RELAYS, Holo_Page_Theme(), 0.48f);
			holo.Add_Page();
			holo.Navigation_Layout().Popup = DrawnOverlay;
			PageMarquees.Pass();
		}

	private:
		void Connect(bool start);
		void Disconnect(void);
		int Enter_Room(std::unique_ptr<EpicRoomClass> room, std::string const & password);
		bool AskEpic = false;			// The player wants to sign in to Epic, or as somebody else.
		bool Showing_Room(void) const {return(Client->Room != ROOM_NONE && Client->Room != ROOM_JOINING);}
		HoloRectType Overlay_Bounds(void) const;
		HoloRectType DrawnOverlay;
		bool DrawnRoom = false;
		void Render_Lobby(ShellCanvasClass & canvas);
		void Render_Epic_Entry(ShellCanvasClass & canvas);
		void Render_Connection(ShellCanvasClass & canvas);
		void Render_Settings(ShellCanvasClass & canvas);
		void Render_Relays(ShellCanvasClass & canvas);
		void Render_Room(ShellCanvasClass & canvas);
		void Render_Overlay(ShellCanvasClass & canvas);
		void Render_Chat(ShellCanvasClass & canvas, float x, float y, float w, float h, std::deque<CnCNetLineType> const & log, char const * title);
		void Render_Preview(ShellCanvasClass & canvas, float x, float y, float w, float h);
		void Refresh_Preview(void);
		void Show_Preview(MapPreviewClass & preview);
		ModeMaps::PreviewSource PreviewSource = ModeMaps::PreviewSource::Embedded;
		DWORD PreviewPoll = 0;
		void Cycle_Seat(int id, int index, int direction);
		std::string & Field_Text(void);

		// The list of open games: what is in it, in what order, and the controls over it.
		void Build_Games(std::vector<CnCNetGameType const *> & games, int & total);
		float Render_Game_Filters(ShellCanvasClass & canvas, float x, float y, float w, int shown, int total);
		void Game_Columns(float x, float w, float * colx, float * colw) const;
		bool Filter_Chip(ShellCanvasClass & canvas, float & x, float y, float h, char const * label, bool on, int id, int arg);
		std::vector<std::string> Game_Sources(void) const;
		std::string Game_Source(void) const;
		bool Filters_Active(void) const;
		void Clear_Filters(void);
		void Filters_Changed(void);
		int Game_Ping(CnCNetGameType const & game) const;
		std::string Search;					// What the player typed to find a game by name, host or map.
		int GameScroll;
		int GameRows;
		int SelectedRow;					// Where the selected game sat in the list when it was last drawn.
		int UserScroll = 0;				// The first of the lobby's players on show, and how many are.
		int UserRows = 1;
		std::map<std::string, int> GamePings;	// The measured ping of each relay, by address:port.

		// The game in force when the lobby opened, put back when it closes, and the map list
		// the screen last drew from.
		bool EntryFirestorm;
		int SeenMapList;

		CnCNetClientClass * Client;
		std::string Chat;
		std::string Selected;
		DWORD LastTick;
		OverlayType Overlay;
		FieldType Field;
		std::string CreateName;
		std::string CreatePassword;
		int CreateMax;
		std::string JoinPassword;
		int MapScroll;
		int MapRows;
		int PreviewMap;
		int PreviewMode = -1;		// The mode the preview was read for; a mode that changes the map has its own.
		std::vector<uint32_t> PreviewPixels;
		int PreviewWidth;
		int PreviewHeight;
		MapPreviewClass::WaypointMarker Starts[MapPreviewClass::MAX_PREVIEW_WAYPOINTS];

		void Pick_Start(int start);

		// The connection window opens on its own while connecting and closes once online;
		// a dropped connection is retried a few times, as the CnCNet client retries it.
		bool AutoOpened;
		int Reconnects;
		DWORD ReconnectAt;
		int RelayScroll;
		bool RelayForSettings;
		std::string DiscordShown;
		std::string DiscordRoomLobbyKey;
		void Discord_Room_Step(DWORD now, bool & changed);
		void Invite_Step(bool & changed);
		void Open_Invites(void);
		bool Invite_Prompt(void) const;
		void Render_Invites(ShellCanvasClass & canvas);
		void Send_Invite(void);
		void Invite_Click(int id, int arg);
		void Dismiss_Offer(void);
		bool InviteAfterHost = false;
		bool LeaveArmed = false;			// Escape lit LEAVE: another one leaves the room.
		bool WaitingForRoom = false;
		bool OpeningInvites = false;
		bool FindingRoom = false;
		void Prepare_Invite(void);
		std::string PlatformOffer;
		std::string ShownOffer;
		DiscordJoin::JoinStage ShownStage = DiscordJoin::JoinStage::None;
		bool OfferFromEpic = false;
		ULONGLONG OfferUntil = 0;
};


CnCNetScreenClass::CnCNetScreenClass(bool lan, bool list) :
	Lan(lan),
	List(list),
	Epic(lan && !list && EpicRoom != nullptr),
	Client(nullptr),
	Chat(),
	Selected(),
	LastTick(0),
	Overlay(OVERLAY_NONE),
	Field(list ? FIELD_SEARCH : FIELD_CHAT),
	CreateName(),
	CreatePassword(),
	CreateMax(4),
	JoinPassword(),
	MapScroll(0),
	MapRows(8),
	PreviewMap(-2),
	PreviewPixels(),
	PreviewWidth(0),
	PreviewHeight(0),
	AutoOpened(false),
	Reconnects(0),
	ReconnectAt(0),
	RelayScroll(0),
	RelayForSettings(false),
	DiscordShown(),
	Search(),
	GameScroll(0),
	GameRows(8),
	SelectedRow(-1),
	GamePings(),
	EntryFirestorm(Addon_Enabled(ADDON_FIRESTORM)),
	SeenMapList(MapListRevision)
{
	// Test only (-SHELLSHOT=): a client that never connects, for Shoot_Room; nothing is loaded or written.
	if (Shell_Shot_Folder() != nullptr) {
		Client = new CnCNetClientClass(false);
		return;
	}
	if (_HoloShotClient) {
		Client = new CnCNetClientClass(lan);
		Use_Holotable();
		return;
	}

	// Opened from the holotable menu, the lobby and its rooms are drawn on the holotable (queue/w2/holopages-2520.md,
	// part 2); without it they are the flat pages they always were.
	Use_Holotable();

	Load_Settings();
	if (!lan && Settings.WriteInstallPath) {
		CnCNet_Write_Install_Path();
	}

	if (!lan) Use_Menu_Profile();
	if (!lan && MenuSession.Client) {
		Client = MenuSession.Client.release();
		Client->Keep_Alive(false);
		Apply_Room_Game(Client->Checks[RC_FIRESTORM]);
		Client->Sync_Other_Games();
		if (Client->State != CNC_ONLINE) {
			Overlay = OVERLAY_CONNECTION;
			AutoOpened = true;
		}
		return;
	}

	Connect(lan || Settings.AutoConnect);
	if (!lan) {
		Overlay = OVERLAY_CONNECTION;
		AutoOpened = Settings.AutoConnect;
	}
	if (List && EpicLobby->Phase() != EpicLobbyClass::PhaseType::READY) {
		Overlay = OVERLAY_CONNECTION;
		AutoOpened = true;
	}
	if (List && EpicRoom != nullptr) {
		if (!EpicRoom->Ended.empty()) Client->Raise_Toast(EpicRoom->Ended);
		EpicRoom.reset();
	}
}


CnCNetScreenClass::~CnCNetScreenClass(void)
{
	Dismiss_Offer();
	if (Client != nullptr) {
		Client->Clear_Invites();
		Client->Flush_Settings();
	}

	if (DiscordSocial::Bridge_Installed()) {
		DiscordSocial::Matchmake_Stop();
		DiscordSocial::Room_Lobby_Leave();
	}

	if (!Lan && Settings.StayConnected && Client != nullptr && Client->Room != ROOM_LAUNCH &&
			(Client->State == CNC_ONLINE || Client->State == CNC_CONNECTING || Client->State == CNC_REGISTERING) &&
			!_HoloShotClient && !Shell_Shot_Folder()) {
		Client->Keep_Alive(true);
		if (Client->Room != ROOM_NONE) {
			Client->Leave_Room_Now();
		}
		MenuSession.Client.reset(Client);
		MenuSession.Automatic = false;
		MenuSession.Deadline = GetTickCount64() + 45000;
	} else {
		delete Client;
	}
	Apply_Room_Game(EntryFirestorm);
	Discord_Clear();
}


/// <summary>
/// Makes a fresh connection, keeping the chat and the connection history of the last one.
/// </summary>
void CnCNetScreenClass::Connect(bool start)
{
	CnCNetClientClass * old = Client;
	if (old != nullptr) {
		old->Flush_Settings();
	}
	if (List && (AskEpic || EpicLobby == nullptr || EpicLobby->Phase() == EpicLobbyClass::PhaseType::FAILED)) {
		EpicLobby = std::make_unique<EpicLobbyClass>(P2P::Open_Epic_Lobby(AskEpic));
		AskEpic = false;
	}
	Client = new CnCNetClientClass(Lan, false, List ? EpicLobby.get() : nullptr);
	if (old != nullptr) {
		Client->Adopt_Chat(*old);
		Client->Steps = old->Steps;
		delete old;
	}
	if (start) {
		if (!Lan) MenuSession.Disconnected = false;
		Client->Steps.push_back(Lan ? std::string("Opening the local network") + SHELL_ELLIPSIS : std::string("Connecting to CnCNet") + SHELL_ELLIPSIS);
		Client->Start(Epic && !EpicRoom->Handle.empty() ? EpicRoom->Handle.c_str() : Profiles.Name().c_str());
	} else {
		Client->State = CNC_IDLE;
		Client->Status = "NOT CONNECTED";
		Client->Nick = CnCNet_Profile_Nick();
	}
	PreviewMap = -2;
}


// From the list of games at Epic into one of them, which has a page of its own.
int CnCNetScreenClass::Enter_Room(std::unique_ptr<EpicRoomClass> room, std::string const & password)
{
	if (!room) return(-1);
	EpicRoom = std::move(room);
	EpicRoom->Handle = Client->Nick;
	EpicRoom->Name = CreateName;
	EpicRoom->Password = password;
	return(SCREEN_ENTER);
}


void CnCNetScreenClass::Disconnect(void)
{
	if (!Lan) MenuSession.Disconnected = true;
	OpeningInvites = false;
	InvitePending = false;
	PendingHost.reset();
	PendingCode.clear();
	Client->Clear_Invites();
	Reconnects = 0;
	ReconnectAt = 0;
	Connect(false);
	Client->Steps.push_back("You have disconnected from CnCNet.");
	Client->Add_Note("You have disconnected from CnCNet.");
}


bool CnCNetScreenClass::Tick(DWORD now)
{
	if (List && Overlay == OVERLAY_NONE) Field = FIELD_SEARCH;
	size_t before = Client->Log.size() + Client->RoomLog.size() + Client->ChatRevision;
	int state = Client->State * 16 + Client->Room;
	size_t games = Client->Games.size();
	size_t steps = Client->Steps.size();
	std::string before_suffix = Client->Lobby_Cycler_Suffix(now);
	Client->Process();
	bool changed = Client->Log.size() + Client->RoomLog.size() + Client->ChatRevision != before || Client->State * 16 + Client->Room != state || Client->Games.size() != games || Client->Steps.size() != steps || Client->Lobby_Cycler_Suffix(now) != before_suffix;

	// The room changed game, and with it the maps: the list starts from its top again.
	if (SeenMapList != MapListRevision) {
		SeenMapList = MapListRevision;
		PreviewMap = -2;
		MapScroll = 0;
		changed = true;
	}

	if (PreviewMap >= 0 && PreviewMap < Session.Scenarios.Count() && PreviewMap == Client->MapIndex
		&& PreviewMode == Client->Mode && now - PreviewPoll >= 500) {
		PreviewPoll = now;
		MapPreviewClass preview;
		if (ModeMaps::Upgrade_Preview(preview, Session.Scenarios[PreviewMap]->Get_Filename(), PreviewMode, PreviewSource)) {
			Show_Preview(preview);
			changed = true;
		}
	}

	// Online: the window that opened itself to show the connecting closes again.
	if (Client->State == CNC_ONLINE) {
		Reconnects = 0;
		ReconnectAt = 0;
		if (Overlay == OVERLAY_CONNECTION && AutoOpened) {
			Overlay = OVERLAY_NONE;
			AutoOpened = false;
			changed = true;
		}
	}

	// A connection that was working and dropped is tried again, three times.
	if (!Lan && Client->State == CNC_FAILED) {
		if (Overlay == OVERLAY_NONE) {
			Overlay = OVERLAY_CONNECTION;
			AutoOpened = true;
			changed = true;
		}
		if (Client->WasOnline && ReconnectAt == 0 && Reconnects < 3) {
			ReconnectAt = now + 5000;
			Reconnects++;
			Client->Steps.push_back("Attempting to reconnect to CnCNet in 5 seconds (" + std::to_string(Reconnects) + " of 3)" + SHELL_ELLIPSIS);
			changed = true;
		} else if (ReconnectAt != 0 && (int)(now - ReconnectAt) >= 0) {
			ReconnectAt = 0;
			bool was = Client->WasOnline;
			Connect(true);
			Client->WasOnline = was;
			changed = true;
		}
	}
	if (Lan && !Epic && Client->State == CNC_FAILED && Overlay == OVERLAY_NONE && !AutoOpened) {
		Overlay = OVERLAY_CONNECTION;
		AutoOpened = true;
		changed = true;
	}

	if (Client->ToastAt != 0 && now - Client->ToastAt >= 6000) {
		Client->ToastAt = 0;
		changed = true;
	}

	// What the player is doing, for their Discord profile.
	std::string details;
	std::string where;
	if (Client->Room == ROOM_IN || Client->Room == ROOM_STARTING || Client->Room == ROOM_LAUNCH) {
		// The room name is the host's own text and may carry a name, so it is not shown.
		details = std::string(Client->Host ? "Hosting a " : "In a ") + (Epic ? (EpicRoom->Friends ? "private game" : "game") : Lan ? "local network game" : "CnCNet game");
		where = std::to_string(Client->Human_Count()) + " of " + std::to_string(Client->RoomMax) + " players";
	} else if (Client->State == CNC_ONLINE) {
		details = Epic ? (EpicRoom->Friends ? "Opening a private game" : "Opening a game") : List ? "In the Epic lobby" : Lan ? "In the local network lobby" : "In the CnCNet lobby";
		if (!Epic) where = std::to_string(Client->Games.size()) + " open games";
	} else {
		details = Epic ? (EpicRoom->Friends ? "Opening a private game" : "Opening a game") : List ? "Connecting to Epic" : Lan ? "Opening the local network" : "Connecting to CnCNet";
	}
	std::string presence = details + "|" + where;
	if (presence != DiscordShown) {
		DiscordShown = presence;
		Discord_Presence(details.c_str(), where.c_str());
	}
	Discord_Room_Step(now, changed);
	if (!Lan) Invite_Step(changed);

	// The caret blinks, and the connection window's spinner turns.
	if (now - LastTick >= 500) {
		LastTick = now;
		changed = true;
	}
	return(changed);
}


void CnCNetScreenClass::Discord_Room_Step(DWORD now, bool & changed)
{
	Discord_Pump();
	CnCNetClientClass & client = *Client;

	// Bind active online rooms to a Discord Social SDK lobby and bridge Discord lobby chat.
	if (!Lan && DiscordSocial::Bridge_Installed()) {
		if (client.Room == ROOM_IN && !client.RoomSecret.empty()) {
			std::string const lobby_secret = "TSRL2-" + client.RoomSecret + "-" + DiscordSocialLogic::Format_Hex8(Network_Build_Id());
			bool const linked = DiscordSocial::Auth_State().Connected;
			std::string const sync_key = lobby_secret + "|" + std::to_string(client.Host ? 1 : 0) + "|" +
				client.RoomName + "|" + client.MapName + "|" + GameModes::At(client.Mode).Name + "|" +
				std::to_string(client.Human_Count()) + "|" + std::to_string(client.RoomMax) + "|" + (linked ? "1" : "0");
			if (sync_key != DiscordRoomLobbyKey) {
				DiscordRoomLobbyKey = sync_key;
				DiscordSocial::Room_Lobby_Sync(
					lobby_secret,
					client.Host,
					client.RoomName,
					client.MapName,
					GameModes::At(client.Mode).Name,
					client.Human_Count(),
					client.RoomMax,
					client.Nick);
			}
			DiscordSocialLogic::RoomLobbyChatType dchat;
			while (DiscordSocial::Poll_Room_Lobby_Chat(dchat)) {
				if (!dchat.FromGame) {
					client.Add_Room_Note("[Discord] " + dchat.Author + ": " + dchat.Content);
					changed = true;
				}
			}
		} else if (!DiscordRoomLobbyKey.empty()) {
			DiscordRoomLobbyKey.clear();
			DiscordSocial::Room_Lobby_Leave();
		}

	}
}


void CnCNetScreenClass::Dismiss_Offer(void)
{
	if (OfferFromEpic && !PlatformOffer.empty()) OpenTSEpic::Respond(PlatformOffer, false);
	PlatformOffer.clear();
	ShownOffer.clear();
}


void CnCNetScreenClass::Open_Invites(void)
{
	Overlay = OVERLAY_INVITE;
	Field = FIELD_CHAT;
	InviteStatus.clear();
	ShownFriends.clear();
	FriendPage = 0;
	SendingInvite = false;
	SendingEpic = false;
	WasLinked = DiscordSocial::Auth_State().Connected;
	if (Service == InviteService::Discord && WasLinked && Discord_Invites_Enabled()) DiscordSocial::Refresh_Relationships();
}


void CnCNetScreenClass::Prepare_Invite(void)
{
	InviteAfterHost = true;
	Overlay = OVERLAY_CREATE;
	Field = FIELD_ROOM_NAME;
	if (CreateName.empty()) CreateName = Client->Nick + "'s game";
}


void CnCNetScreenClass::Send_Invite(void)
{
	auto const & code = Client->Make_Invite();
	if (code.empty()) {
		InviteStatus = "This room is no longer open.";
		return;
	}
	switch (Service) {
		case InviteService::Discord:
			SendingInvite = Discord_Share_CnCNet(code, (int)Client->Players.size(), Client->RoomMax)
				&& DiscordSocial::Send_Invite(FriendId, "Join my CnCNet game");
			InviteStatus = SendingInvite ? "Sending invitation" SHELL_ELLIPSIS : "Check your Discord connection and try again.";
			break;
		case InviteService::Steam:
			if (OpenTSSteam::Invite(code)) InviteStatus = "Choose a friend in Steam.";
			else if (!Shell_Copy_Invite(code)) InviteStatus = "Clipboard busy. Try again.";
			else InviteStatus = OpenTSSteam::Open_Chat() ? "Code copied. Paste it into your friend's Steam chat."
				: "Code copied. Open Steam and paste it to your friend.";
			break;
		case InviteService::Epic:
			SendingEpic = OpenTSEpic::Invite(FriendId, code);
			InviteStatus = SendingEpic ? "Sending invitation" SHELL_ELLIPSIS : "Epic could not start the invitation.";
			break;
		case InviteService::Code:
			InviteStatus = Shell_Copy_Invite(code) ? "Copied. Share privately with your friend." : "Clipboard busy. Try again.";
			break;
	}
}


void CnCNetScreenClass::Invite_Step(bool & changed)
{
	auto const now = GetTickCount64();
	if (InvitePending) {
		InvitePending = false;
		OpeningInvites = true;
		if (Client->State == CNC_IDLE || Client->State == CNC_FAILED) {
			Connect(true);
			Overlay = OVERLAY_CONNECTION;
			AutoOpened = true;
		}
		changed = true;
	}
	auto & client = *Client;
	if (OpeningInvites && client.State == CNC_ONLINE) {
		OpeningInvites = false;
		if (PendingHost) {
			Service = PendingHost->Service;
			FriendId = PendingHost->FriendId;
			FriendName = PendingHost->Name;
			PendingHost.reset();
			Prepare_Invite();
		} else if (PendingCode.empty()) {
			Service = InviteService::Discord;
			Open_Invites();
		} else {
			client.Find_Invite(PendingCode);
			Overlay = client.Joining ? OVERLAY_INVITE : OVERLAY_NONE;
			PendingCode.clear();
		}
		changed = true;
	}
	if (FindingRoom && !client.Joining && Overlay == OVERLAY_INVITE) {
		Overlay = OVERLAY_NONE;
		changed = true;
	}
	FindingRoom = client.Joining.has_value();
	if (WaitingForRoom && client.Room != ROOM_JOINING) {
		WaitingForRoom = false;
		if (client.Can_Invite()) {
			Open_Invites();
			Send_Invite();
		}
		changed = true;
	}
	if (client.State != CNC_ONLINE || (client.Room != ROOM_NONE && !client.Can_Invite())) {
		OpenTSEpic::Tick();
		Dismiss_Offer();
		if (Overlay == OVERLAY_INVITE) {
			Overlay = OVERLAY_NONE;
			changed = true;
		}
		return;
	}
	if (client.Room == ROOM_NONE && !client.Joining) {
		if (now >= OfferUntil && !PlatformOffer.empty()) Dismiss_Offer();
		if (PlatformOffer.empty() && !Discord_Joiner().Is_CnCNet()) {
			PlatformOffer = OpenTSSteam::Poll_Invite();
			OfferFromEpic = PlatformOffer.empty();
			if (OfferFromEpic) PlatformOffer = OpenTSEpic::Poll_Invite();
			else OpenTSEpic::Tick();
			if (!PlatformOffer.empty()) OfferUntil = now + 120000;
		} else OpenTSEpic::Tick();
	} else {
		OpenTSEpic::Tick();
		Dismiss_Offer();
	}
	using Stage = DiscordJoin::JoinStage;
	auto & joiner = Discord_Joiner();
	bool const incoming = joiner.Is_CnCNet() && (joiner.Stage() == Stage::Offer || joiner.Stage() == Stage::Invitation || joiner.Stage() == Stage::Refused);
	if (client.Room == ROOM_NONE && !client.Joining && Overlay == OVERLAY_NONE && (!PlatformOffer.empty() || incoming)) {
		Open_Invites();
		changed = true;
	}
	if (Overlay != OVERLAY_INVITE) return;
	if (!Invite_Prompt() && Picker_Tick()) changed = true;
	if (Service == InviteService::Discord) {
		if (SendingInvite && (client.InviteCode.empty() || !Discord_Invites_Enabled())) {
			InviteStatus = "Invite expired or sharing turned off.";
			SendingInvite = false;
			changed = true;
		} else if (SendingInvite && !DiscordSocial::Last_Notice().empty()) {
			InviteStatus = DiscordSocial::Last_Notice();
			SendingInvite = false;
			changed = true;
		}
	}
}


void CnCNetScreenClass::Invite_Click(int id, int arg)
{
	auto & client = *Client;
	auto & joiner = Discord_Joiner();
	using Stage = DiscordJoin::JoinStage;
	if ((id == CH_INVITE_ACCEPT || id == CH_INVITE_DECLINE) && !client.Joining) {
		if (!PlatformOffer.empty()) {
			if (ShownOffer != PlatformOffer || GetTickCount64() >= OfferUntil) return;
		} else if (ShownStage != joiner.Stage() || ShownOffer != joiner.Party_Id()) return;
	}
	if (id == CH_INVITE_DECLINE || id == CH_INVITE_CLOSE) {
		if (!PlatformOffer.empty()) Dismiss_Offer();
		else if (client.Room == ROOM_NONE && joiner.Is_CnCNet()) joiner.Cancel();
		if (client.Joining) client.Clear_Invites();
		FindingRoom = false;
		Overlay = OVERLAY_NONE;
		return;
	}
	if (id == CH_INVITE_ACCEPT && client.Room == ROOM_NONE) {
		std::string code;
		if (!PlatformOffer.empty()) {
			code.swap(PlatformOffer);
			ShownOffer.clear();
			if (OfferFromEpic && !OpenTSEpic::Respond(code, true)) {
				InviteStatus = "Epic could not confirm this invitation.";
				return;
			}
		} else if (joiner.Is_CnCNet() && Discord_Invites_Enabled()) {
			if (joiner.Stage() == Stage::Invitation) {
				if (!Discord_Review_Invite()) InviteStatus = "Could not retrieve the Discord invite.";
				return;
			}
			if (joiner.Accept_Offer(GetTickCount64())) code = joiner.Take_CnCNet_Invite(GetTickCount64());
		}
		if (!code.empty()) {
			client.Find_Invite(code);
			FindingRoom = client.Joining.has_value();
			Overlay = client.Joining ? OVERLAY_INVITE : OVERLAY_NONE;
		}
		return;
	}
	if (Invite_Prompt()) return;
	if (id == CH_INVITE_REVOKE) {
		client.Clear_Invites();
		SendingInvite = false;
		SendingEpic = false;
		InviteStatus = "Room invites revoked.";
	} else if (id == CH_INVITE_PASTE && client.Room == ROOM_NONE && DrawnService == Service && Takes_Code()) {
		std::string code;
		if (Read_Room_Code(code)) {
			client.Find_Invite(code);
			FindingRoom = client.Joining.has_value();
		}
	} else if (id == CH_INVITE_SEND && DrawnService == Service && Ready_To_Invite()) {
		if (client.Room == ROOM_NONE) Prepare_Invite();
		else if (client.Can_Invite()) Send_Invite();
	} else {
		Picker_Click(id, arg);
	}
}


bool CnCNetScreenClass::Invite_Prompt(void) const
{
	return Client->Joining || (!Client->Can_Invite() && (Discord_Joiner().Is_CnCNet() || !PlatformOffer.empty()));
}


void CnCNetScreenClass::Render_Invites(ShellCanvasClass & canvas)
{
	auto const & client = *Client;
	auto & joiner = Discord_Joiner();
	bool const hosting = client.Can_Invite();
	bool const prompt = Invite_Prompt();
	auto const [x, y, w, h] = DrawnOverlay;
	DrawnService = Service;
	DrawnFriends = {};
	Shell_Modal_Backing(canvas, x, y, w, h);
	Panel(canvas, x, y, w, h);
	if (!prompt) return(Render_Picker(canvas, DrawnOverlay, hosting ? &client : nullptr));
	Panel_Head(canvas, x, y, w, "NET", "CNCNET INVITATION", SHELL_AMBER);
	auto line = [&](float dy, int icon, std::string const & text, unsigned ink) {
		Icon(canvas, icon, x + 84.0f, y + dy + 18.0f, 18.0f, ink);
		Fit_Line(canvas, x + 130.0f, y + dy, w - 208.0f, text.c_str(), SHELL_FONT_BODY_BOLD, 32.0f, ink);
	};
	auto button = [&](float dx, float dy, float width, char const * text, int id, int arg, bool primary, bool enabled = true) {
		Button(canvas, x + dx, y + dy, width, 104.0f, text, id, arg, primary, enabled);
	};
	ShownOffer = PlatformOffer.empty() ? joiner.Party_Id() : PlatformOffer;
	ShownStage = joiner.Stage();
	bool const refused = PlatformOffer.empty() && !client.Joining && joiner.Stage() == DiscordJoin::JoinStage::Refused;
	bool const review = PlatformOffer.empty() && joiner.Stage() == DiscordJoin::JoinStage::Invitation;
	bool const busy = client.Joining || (PlatformOffer.empty() && joiner.Stage() == DiscordJoin::JoinStage::Resolving);
	if (client.Joining) line(158, SHELL_ICON_BUSY, "Finding room" SHELL_ELLIPSIS, SHELL_WHITE);
	else if (PlatformOffer.empty()) line(158, busy ? SHELL_ICON_BUSY : SHELL_ICON_PERSON, joiner.Message(), SHELL_WHITE);
	else line(158, SHELL_ICON_PERSON, OfferFromEpic ? "Join your Epic friend's room?" : "Join your Steam friend's room?", SHELL_WHITE);
	if (!InviteStatus.empty()) line(224, SHELL_ICON_WARNING, InviteStatus, SHELL_AMBER);
	button(80, h - 152, 440, refused ? "CLOSE" : (busy ? "CANCEL" : "DECLINE"), CH_INVITE_DECLINE, 0, false);
	if (!busy && !refused) button(w - 520, h - 152, 440, review ? "REVIEW" : "JOIN ROOM", CH_INVITE_ACCEPT, 0, true);
}


bool InvitePickerBaseClass::Read_Room_Code(std::string & code)
{
	auto const text = Shell_Paste_Invite();
	auto const ticket = CnCNetInvite::Parse(text);
	if (!ticket) InviteStatus = "Paste a CnCNet room code beginning with TSJ2C-.";
	else if (ticket->Secret.Build != Network_Build_Id() || ticket->Secret.Rules != Rulesets::Lobby_Hash()) {
		InviteStatus = "Your game version or rules differ.";
	} else {
		code = text;
		InviteStatus.clear();
		return(true);
	}
	return(false);
}


bool InvitePickerBaseClass::Ready_To_Invite(void) const
{
	if (Takes_Code()) return(true);
	if (FriendId.empty() || SendingInvite) return(false);
	if (Service == InviteService::Epic) {
		if (!OpenTSEpic::Connected()) return(false);
		for (auto const & f : OpenTSEpic::Friends()) if (f.Id == FriendId) return(true);
	} else if (Discord_Invites_Enabled() && DiscordSocial::Auth_State().Connected) {
		for (auto const & f : DiscordSocial::Friends()) if (f.UserId == FriendId) return(true);
	}
	return(false);
}


bool InvitePickerBaseClass::Picker_Tick(void)
{
	if (Service == InviteService::Epic) {
		auto const status = OpenTSEpic::Status();
		if (EpicStatus == status) return(false);
		EpicStatus = status;
		return(true);
	}
	if (Service != InviteService::Discord) return(false);
	bool const linked = DiscordSocial::Auth_State().Connected;
	if (!WasLinked && linked && Discord_Invites_Enabled()) DiscordSocial::Refresh_Relationships();
	bool const changed = WasLinked != linked;
	WasLinked = linked;
	return(DiscordSocial::Consume_Auth_Dirty() || DiscordSocial::Consume_Friends_Dirty() || changed);
}


void InvitePickerBaseClass::Picker_Click(int id, int arg)
{
	if (id == CH_INVITE_SERVICE) {
		if (arg < 0 || arg > (int)InviteService::Code || arg == (int)Service) return;
		Transition_Section((int)Service, arg);
		Service = static_cast<InviteService>(arg);
		WasLinked = false;
		FriendPage = 0;
		SendingInvite = false;
		SendingEpic = false;
	} else if (DrawnService != Service) {
		return;
	} else if (id == CH_INVITE_LINK) {
		if (Service == InviteService::Epic && OpenTSEpic::Available()) OpenTSEpic::Connect();
		else if (Service == InviteService::Discord && Discord_Invites_Enabled()
			&& DiscordSocialLogic::Auth_Connect_Needed(DiscordSocial::Auth_State())) DiscordSocial::Auth_Connect();
	} else if (id == CH_INVITE_REFRESH) {
		if (Service == InviteService::Discord && Discord_Invites_Enabled()) DiscordSocial::Refresh_Relationships();
	} else if (id == CH_INVITE_PAGE) {
		int const next = std::max(0, FriendPage + arg);
		Transition_Tab(FriendPage, next);
		FriendPage = next;
	} else if (id == CH_INVITE_FRIEND && arg >= 0 && arg < (int)ShownFriends.size()) {
		FriendId = ShownFriends[arg].first;
		FriendName = ShownFriends[arg].second;
		InviteStatus.clear();
		SendingEpic = false;
		return;
	} else return;
	ShownFriends.clear();
	FriendId.clear();
	FriendName.clear();
	InviteStatus.clear();
}


void InvitePickerBaseClass::Render_QR(ShellCanvasClass & canvas, std::string const & code, float x, float y, float size)
{
	float scale;
	float offx;
	float offy;
	canvas.Get_Transform(scale, offx, offy);
	int const pixels = (int)(size * scale);
	if (QRText != code || QRSize != pixels) {
		QRPixels = QRCode::Draw(code, pixels);
		QRText = code;
		QRSize = pixels;
	}
	// The skin would recolour drawn shapes and cost the picture its contrast.
	if (!QRPixels.empty()) canvas.Draw_Premultiplied(QRPixels.data(), pixels, pixels, (int)(offx + x * scale), (int)(offy + y * scale));
}


void InvitePickerBaseClass::Render_Picker(ShellCanvasClass & canvas, HoloRectType area, CnCNetClientClass const * host)
{
	auto const [x, y, w, h] = area;
	DrawnService = Service;
	ShownFriends.clear();
	Panel_Head(canvas, x, y, w, "NET", "INVITE A FRIEND", Shell_Highlight(canvas));
	Fit_Line(canvas, x + w - 50, y + 20, w - 760, host ? host->RoomName.c_str() : "CNCNET ROOM",
		SHELL_FONT_MONO, 24, SHELL_SOFT, SHELL_ALIGN_RIGHT, 0.1f);
	float const left = x + 48;
	float const top = y + 114;
	float const bx = left + 426;
	float const bw = w - 522;
	// The buttons at the foot, one size; the main one is at the right.
	float const foot = y + h - 152;
	float const mainx = x + w - 520;
	DrawnFriends = {bx, top, bw, 580};
	Motion_Panel(left, top, 390, 452);
	Motion_Panel(bx, top, bw, 580);
	static char const * const tabs[] = {"DISCORD", "EPIC GAMES", "STEAM", "ROOM CODE"};
	for (int tab = 0; tab < 4; ++tab) {
		float const ty = top + 116.0f * tab;
		bool const on = tab == (int)Service;
		bool const hover = Is_Hover(CH_INVITE_SERVICE, tab);
		auto const mark = Shell_Open_Tab(canvas, left, ty, 390, 100, on, hover);
		Fit_Line(canvas, left + 32, ty + 30, 326, tabs[tab], SHELL_FONT_BODY_BOLD, 32, on ? mark.Ink : hover ? SHELL_WHITE : SHELL_SOFT);
		Hit(left, ty, 390, 100, CH_INVITE_SERVICE, tab, SHELL_HIT_BUTTON);
	}
	auto line = [&](char const * text, unsigned ink) {
		Fit_Line(canvas, bx + bw * 0.5f, top + 162, bw - 48, text, SHELL_FONT_BODY, 32, ink, SHELL_ALIGN_CENTER);
	};
	auto action = [&](char const * text, int id, int arg, bool enabled = true) {
		Button(canvas, mainx, foot, 440, 104, text, id, arg, true, enabled);
	};
	if (Service == InviteService::Code && host && !host->InviteCode.empty()) {
		float const side = 560.0f;
		float const column = bw - side - 48.0f;
		auto note = [&](float dy, char const * text, unsigned ink) {
			Fit_Line(canvas, bx, top + dy, column, text, SHELL_FONT_BODY, 32, ink);
		};
		ULONGLONG const now = GetTickCount64();
		int const left_seconds = host->InviteUntil > now ? (int)((host->InviteUntil - now + 999) / 1000) : 0;
		char expires[32];
		snprintf(expires, sizeof(expires), "Expires in %d:%02d", left_seconds / 60, left_seconds % 60);
		note(108, "Scan with a phone camera or copy.", SHELL_WHITE);
		note(162, "Anyone with this code can enter.", SHELL_AMBER);
		note(216, expires, SHELL_SOFT);
		action("COPY ROOM CODE", CH_INVITE_SEND, 0);
		Tip(mainx, foot, 440, 104, "The QR code holds the same room code. Hide it while streaming.");
		Render_QR(canvas, host->InviteCode, bx + bw - side, top + 10, side);
	} else if (Service == InviteService::Code) {
		line("Anyone with this code can enter a passworded room.", SHELL_AMBER);
		action(host ? "COPY ROOM CODE" : "HOST & COPY CODE", CH_INVITE_SEND, 0);
		Tip(mainx, foot, 440, 104, "Share the code privately. It expires after five minutes.");
		if (!host) Button(canvas, mainx - 464, foot, 440, 104, "PASTE & JOIN", CH_INVITE_PASTE, 0, false);
	} else if (Service == InviteService::Steam) {
		bool const available = OpenTSSteam::Available();
		line(available ? "Choose a friend in the Steam overlay." : "Paste the room code into a friend's Steam chat.", SHELL_SOFT);
		action(!host ? "HOST & OPEN STEAM" : available ? "OPEN STEAM" : "COPY & OPEN STEAM", CH_INVITE_SEND, 0);
		if (!available) Tip(mainx, foot, 440, 104, "Copies a room code that expires after five minutes. Anyone with it can enter a passworded room.");
		if (!host) Button(canvas, mainx - 464, foot, 440, 104, "PASTE & JOIN", CH_INVITE_PASTE, 0, false);
	} else {
		bool const epic = Service == InviteService::Epic;
		bool const sample = !SampleFriends.empty();
		bool const enabled = sample ? !epic : epic ? OpenTSEpic::Available() : Discord_Invites_Enabled() && DiscordSocial::Bridge_Installed();
		auto const & auth = DiscordSocial::Auth_State();
		bool const linked = enabled && (sample || (epic ? OpenTSEpic::Connected() : auth.Connected));
		if (!enabled) {
			line(epic ? "Epic friends unavailable." :
				!Discord_Invites_Enabled() ? "Enable Discord invitations under Options > Online." : "Discord bridge unavailable.", SHELL_SOFT);
			action("USE ROOM CODE", CH_INVITE_SERVICE, (int)InviteService::Code);
		} else if (!linked) {
			bool const busy = !epic && !DiscordSocialLogic::Auth_Connect_Needed(auth);
			if (epic) line(OpenTSEpic::Status().c_str(), SHELL_SOFT);
			else if (!auth.LastError.empty()) line(auth.LastError.c_str(), SHELL_RED);
			action(epic ? "SIGN IN TO EPIC" : busy ? "CONNECTING" SHELL_ELLIPSIS : "CONNECT DISCORD", CH_INVITE_LINK, 0, !busy);
		} else {
			auto draw = [&](auto const & friends) {
				int const count = (int)friends.size();
				FriendPage = std::clamp(FriendPage, 0, std::max(0, (count - 1) / 5));
				bool visible = false;
				for (int i = FriendPage * 5; i < std::min(count, FriendPage * 5 + 5); ++i) {
					auto const & f = friends[i];
					bool online = false;
					std::string id;
					std::string name;
					std::string handle;
					if constexpr (requires { f.UserId; }) {
						id = f.UserId;
						name = f.DisplayName.empty() || f.DisplayName == id ? f.Username : f.DisplayName;
						if (!f.Username.empty() && name != f.Username) handle = "@" + f.Username;
						online = f.Online();
					} else {
						id = f.Id;
						name = f.Name;
						online = f.Online;
						handle = f.Status;
					}
					if (name.empty() || name == id) name = "Unnamed friend";
					ShownFriends.emplace_back(id, name);
					float const ty = top + 96.0f * (i % 5);
					bool const selected = !id.empty() && id == FriendId;
					visible |= selected;
					unsigned ink = SHELL_WHITE;
					if (selected) ink = Shell_Focus(canvas, bx, ty, bw, 86).Ink;
					else Shell_Quiet_Ground(canvas, bx, ty, bw, 86, Is_Hover(CH_INVITE_FRIEND, i % 5));
					Icon(canvas, selected ? SHELL_ICON_READY : SHELL_ICON_PERSON, bx + 46, ty + 43, 18,
						selected ? ink : online ? SHELL_GREEN : SHELL_MUTED);
					Fit_Line(canvas, bx + 92, ty + 24, handle.empty() ? bw - 126 : bw * 0.53f, name.c_str(), SHELL_FONT_BODY_BOLD, 32, ink);
					if (!handle.empty()) Fit_Line(canvas, bx + bw - 26, ty + 28, bw * 0.34f, handle.c_str(),
						SHELL_FONT_BODY, 26, selected ? ink : SHELL_SOFT, SHELL_ALIGN_RIGHT);
					Hit(bx, ty, bw, 86, CH_INVITE_FRIEND, i % 5, SHELL_HIT_BUTTON);
				}
				if (!count) line(epic ? OpenTSEpic::Status().c_str() : "No friends available.", SHELL_MUTED);
				if (count > 5) {
					Button(canvas, bx, top + 494, 232, 78, "PREV", CH_INVITE_PAGE, -1, false, FriendPage > 0);
					Button(canvas, bx + 248, top + 494, 232, 78, "NEXT", CH_INVITE_PAGE, 1, false, FriendPage * 5 + 5 < count);
					std::string const range = std::to_string(FriendPage * 5 + 1) + SHELL_EN_DASH
						+ std::to_string(std::min(count, FriendPage * 5 + 5)) + " / " + std::to_string(count);
					Digits(canvas, bx + 526, top + 514, range.c_str(), SHELL_FONT_MONO, 24, SHELL_SOFT);
				}
				if (count > 0) action(host ? "INVITE" : "HOST & INVITE", CH_INVITE_SEND, 0, visible && !SendingInvite);
			};
			if (epic) draw(OpenTSEpic::Friends());
			else {
				draw(sample ? SampleFriends : DiscordSocial::Friends());
				Button(canvas, bx + bw - 326, top + 494, 326, 78, "REFRESH", CH_INVITE_REFRESH, 0, false);
			}
		}
	}
	auto status = InviteStatus;
	if (SendingEpic && !OpenTSEpic::Status().empty()) status = OpenTSEpic::Status();
	if (status.empty() && host && host->RoomPassworded && Service != InviteService::Code) status = "Invited players skip the password.";
	if (!status.empty()) Fit_Line(canvas, left, foot - 68, w - 96, status.c_str(), SHELL_FONT_BODY, 28, SHELL_AMBER);
	Button(canvas, x + 80, foot, 440, 104, "BACK", CH_INVITE_CLOSE, 0, false);
	if (host && !host->InviteCode.empty()) {
		Button(canvas, x + 544, foot, 440, 104, "REVOKE INVITES", CH_INVITE_REVOKE, 0, false);
		Tip(x + 544, foot, 440, 104, "Disable all outstanding invitations to this room.");
	}
}


int CnCNetScreenClass::Poll(void)
{
	if (Epic && !Client->EpicOver.empty()) {
		EpicRoom->Ended = Client->EpicOver;
		return(0);
	}
	return(Client->Room == ROOM_LAUNCH && Client->Start_Is_Out() ? 2 : -1);
}


std::string & CnCNetScreenClass::Field_Text(void)
{
	switch (Field) {
		case FIELD_ROOM_NAME: return(CreateName);
		case FIELD_ROOM_PASSWORD: return(CreatePassword);
		case FIELD_JOIN_PASSWORD: return(JoinPassword);
		case FIELD_SEARCH: return(Search);
		default: return(Chat);
	}
}


void CnCNetScreenClass::Shoot_Room(char const * folder)
{
	CnCNetClientClass & client = *Client;
	client.Nick = "Commander1";
	client.RoomHost = "Commander1";
	client.RoomName = "Sixteen";
	client.Room = ROOM_IN;
	client.Host = true;
	client.Mode = std::max(0, GameModes::Find("SoleSurvivor"));
	client.MapIndex = -1;
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		char const * name = Session.Scenarios[index]->Get_Filename();
		if (name != nullptr && stricmp(name, "icecliff.map") == 0) client.MapIndex = index;
	}
	for (int const seats : {8, 16}) {
		client.RoomMax = seats;
		client.Players.clear();
		for (int seat = 0; seat < seats; seat++) {
			RoomPlayerType player;
			char name[16];
			snprintf(name, sizeof(name), "Commander%d", seat + 1);
			player.Name = name;
			player.AI = seat >= seats / 2 + 2;
			player.AILevel = seat % 3;
			player.Side = seat % 3;
			player.Color = seat + 1;
			player.Start = seat < 8 ? seat + 1 : 0;
			player.Ready = seat % 4 != 3;
			client.Players.push_back(player);
		}
		int const sizes[2][2] = {{3840, 2160}, {1920, 1080}};
		for (auto const & size : sizes) {
			char path[MAX_PATH];
			snprintf(path, sizeof(path), "%s/cncnet_room_%d_%dx%d.bmp", folder, seats, size[0], size[1]);
			Snapshot(path, size[0], size[1]);
		}
	}
}


// Offline multiplayer capture. Deliver the actual queued IRC lines between two local clients.
// A successful handoff must produce the same JOIN as typing the room password manually.
bool CnCNetClientClass::Shot_Invite(void)
{
	CnCNetClientClass guest(false, true);
	guest.State = CNC_ONLINE;
	guest.Nick = "InvitedGuest";
	RoomChannel = std::string(CHAT_CHANNEL) + "-game1000021";
	RoomPassworded = true;
	RoomKey = "SampleOnly";
	auto & game = guest.Games[Nick];
	game.Host = Nick;
	game.Room = RoomName;
	game.Channel = RoomChannel;
	game.Version = Game_Version();
	game.MaxPlayers = RoomMax;
	game.Password = true;
	guest.Find_Invite(Make_Invite());
	guest.Check_Invite();
	if (guest.Outbox.size() != 1 || !Outbox.empty()) return(false);
	std::string const request = ":" + guest.Nick + "!test " + guest.Outbox.front();
	Handle(request, {});
	if (Outbox.size() != 1 || Outbox.front().find(RoomKey) != std::string::npos) return(false);
	std::string const answer = ":" + Nick + "!test " + Outbox.front();
	guest.Handle(answer, {});
	if (guest.Room != ROOM_JOINING || guest.Outbox.size() != 1 || guest.Outbox.front() != "JOIN " + RoomChannel + " " + RoomKey) return(false);
	Clear_Invites();
	if (!Outbox.empty()) return(false);
	LastReply = 0;
	Handle(request, {});
	return(Outbox.empty() && !Make_Invite().empty());
}


void CnCNetScreenClass::Holo_Shoot(char const * folder, char const * scheme)
{
	CnCNetClientClass & client = *Client;
	client.Nick = "Commander1";
	client.State = CNC_ONLINE;
	client.Status = "ONLINE";
	char const * const rooms[] = {"Tiberium Wars Revisited, all welcome, no rush 15", "2v2 ice cliffs", "Firestorm co-op night"};
	char const * const maps[] = {"Ice Cliffs", "Grand Canyon", "Tiberium Garden"};
	char const * const modes[] = {"Battle", "Sole Survivor", "Horde Defence"};
	char const * const regions[] = {"NA", "EU", "APAC"};
	for (int index = 0; index < 3; index++) {
		CnCNetGameType game = {};
		game.Host = "Host" + std::to_string(index + 1);
		game.Id = game.Host;
		game.Friend = index == 1;
		if (List) game.Region = regions[index];
		game.Channel = std::string(CHAT_CHANNEL) + "-game100000" + std::to_string(index);
		game.Room = rooms[index];
		game.Version = Game_Version();
		game.Map = maps[index];
		game.Mode = modes[index];
		game.Players = {game.Host, "Guest"};
		game.MaxPlayers = 4 + index * 2;
		game.Password = index == 1;
		client.Games[game.Host] = game;
	}
	for (char const * name : {"Commander1", "Host1", "Host2", "Host3", "Guest", "Moderator"}) {
		ChatUserType user;
		user.OurBuild = true;
		user.Admin = std::strcmp(name, "Moderator") == 0;
		client.Users[name] = user;
	}
	client.Log.push_back({SHELL_MUTED, "Welcome to the lobby."});
	client.Log.push_back({SHELL_WHITE, "Host1: a game is open, all welcome"});

	char const * const page = List ? "epic" : Lan ? "lan" : "cncnet";
	Holo_Shot_Page(folder, page, scheme, [](ShellScreenClass & screen, void *) {
		CnCNetScreenClass & self = static_cast<CnCNetScreenClass &>(screen);
		// A game chosen (the focus mark) with its facts in the right-hand panel, and a filter turned on.
		self.Selected = "Host2";
		self.Chat = "Anyone for a second round";
		self.Shot_Hover(CH_GAME_FILTER, 0);
		self.Client->Raise_Toast(self.List ? "The host has closed the game." : "Moderator: the next cup starts on Saturday");
	}, nullptr, "selected");
	Client->ToastAt = 0;
	if (List) {
		Holo_Shot_Page(folder, page, scheme, [](ShellScreenClass & screen, void *) {
			CnCNetScreenClass & self = static_cast<CnCNetScreenClass &>(screen);
			self.Overlay = OVERLAY_CREATE;
			self.Field = FIELD_ROOM_NAME;
			self.CreateName = "Commander1's game";
		}, nullptr, "create");
		auto const window = [](ShellScreenClass & screen, void *) {static_cast<CnCNetScreenClass &>(screen).Overlay = OVERLAY_CONNECTION;};
		Holo_Shot_Page(folder, page, scheme, window, nullptr, "account");
		Selected.clear();
		client.Games.clear();
		client.State = CNC_REGISTERING;
		client.Status = "SIGNING IN";
		Holo_Shot_Page(folder, page, scheme, window, nullptr, "browser");
		client.State = CNC_FAILED;
		client.Status = "NOT SIGNED IN";
		client.NeedsSignIn = true;
		client.Steps = {"Host and join games with your Epic account."};
		Holo_Shot_Page(folder, page, scheme, window, nullptr, "sign_in");
		return;
	}
	if (Lan) return;
	// The windows over the lobby, with a field being typed in.
	TunnelType relay;
	relay.Address = "192.0.2.1";
	std::vector<TunnelType> relays;
	for (int index = 0; index < 5; index++) {
		relay.Port = 50000 + index;
		relay.Name = "Relay " + std::to_string(index + 1);
		relay.Country = "Testland";
		relay.Official = index == 0;
		relay.Clients = 12 * index;
		relay.MaxClients = 200;
		relay.Ping = 30 + index * 45;
		relay.Version = index % 2 == 0 ? 3 : 2;
		relays.push_back(relay);
	}
	client.Shot_Tunnels(relays);
	client.Steps = {"Connecting to CnCNet" SHELL_ELLIPSIS, "Signed in as Commander1.", "Joined the Tiberian Sun lobby. Connected."};
	Holo_Shot_Page(folder, "cncnet", scheme, [](ShellScreenClass & screen, void *) {
		static_cast<CnCNetScreenClass &>(screen).Overlay = OVERLAY_CONNECTION;
	}, nullptr, "connection");
	Holo_Shot_Page(folder, "cncnet", scheme, [](ShellScreenClass & screen, void *) {
		static_cast<CnCNetScreenClass &>(screen).Overlay = OVERLAY_RELAY;
	}, nullptr, "relays");
	Holo_Shot_Page(folder, "cncnet", scheme, [](ShellScreenClass & screen, void *) {
		CnCNetScreenClass & self = static_cast<CnCNetScreenClass &>(screen);
		self.Overlay = OVERLAY_CREATE;
		self.Field = FIELD_ROOM_NAME;
		self.CreateName = "Commander1's game";
	}, nullptr, "create");
	Field = FIELD_CHAT;
	Holo_Shot_Page(folder, "cncnet", scheme, [](ShellScreenClass & screen, void *) {
		static_cast<CnCNetScreenClass &>(screen).Overlay = OVERLAY_SETTINGS;
	}, nullptr, "settings");
	Overlay = OVERLAY_NONE;
	Holo_Shot_Page(folder, "cncnet", scheme, [](ShellScreenClass & screen, void *) {
		auto & self = static_cast<CnCNetScreenClass &>(screen);
		self.Service = InviteService::Code;
		self.Overlay = OVERLAY_INVITE;
	}, nullptr, "invite");
	Overlay = OVERLAY_NONE;

	// A room this player hosts, with the first seat's colour list open.
	client.RoomHost = "Commander1";
	client.RoomName = "Firestorm co-op night";
	client.Room = ROOM_IN;
	client.Host = true;
	client.RoomMax = 8;
	client.Players.clear();
	for (int seat = 0; seat < 6; seat++) {
		RoomPlayerType player;
		player.Name = seat == 0 ? "Commander1" : "Commander" + std::to_string(seat + 1);
		player.AI = seat >= 4;
		player.Side = seat % 3;
		player.Color = seat + 1;
		player.Start = seat + 1;
		player.Ready = seat % 3 != 2;
		client.Players.push_back(player);
	}
	for (int index = 0; index < Session.Scenarios.Count(); index++) {
		char const * name = Session.Scenarios[index]->Get_Filename();
		if (name != nullptr && stricmp(name, "icecliff.map") == 0) client.MapIndex = index;
	}
	Holo_Shot_Page(folder, "room", scheme, [](ShellScreenClass & screen, void *) {
		static_cast<CnCNetScreenClass &>(screen).Click(CH_SEAT_COLOR, 0, 1);
	}, nullptr, "colour_list");
	if (Holo_Shot_Logos()) {
		HoloShellClass::Get().Freeze(Holo_Shot_Clock());
		Begin();
		Holo_Shot_Passes(30);
		Chat.clear();
		Field = FIELD_CHAT;
		Key(VK_ESCAPE, VK_ESCAPE);
		bool passed = client.Room == ROOM_IN && LeaveArmed;
		Holo_Shot_Passes(4, true);
		Holo_Shot_Still(folder, "logos_room_escape");
		Key(VK_BACK, VK_BACK);
		passed = passed && !LeaveArmed;
		Key(VK_ESCAPE, VK_ESCAPE);
		passed = passed && client.Room == ROOM_IN;
		Key(VK_ESCAPE, VK_ESCAPE);
		DebugString("HoloInput: logos %s: one Escape lights LEAVE, a second leaves the room: %s\n", scheme, passed && client.Room == ROOM_NONE ? "ok" : "FAILED");
		End();
	}
	if (Holo_Shot_Multiplayer()) {
		Overlay = OVERLAY_NONE;
		bool const passed = client.Shot_Invite();
		Holo_Shot_Page(folder, "room", scheme, [](ShellScreenClass & screen, void *) {
			auto & self = static_cast<CnCNetScreenClass &>(screen);
			self.Service = InviteService::Code;
			self.Overlay = OVERLAY_INVITE;
		}, nullptr, passed ? "password_invite" : "invite_FAILED");
	}
}


void Holo_Shoot_CnCNet_Pages(char const * folder, char const * scheme)
{
	// Never deleted: the screen's destructor writes settings and clears Discord, which a picture must not.
	_HoloShotClient = true;
	CnCNetScreenClass * online = new CnCNetScreenClass(false);
	CnCNetScreenClass * lan = new CnCNetScreenClass(true);
	CnCNetScreenClass * epic = new CnCNetScreenClass(true, true);
	_HoloShotClient = false;
	online->Holo_Shoot(folder, scheme);
	lan->Holo_Shoot(folder, scheme);
	epic->Holo_Shoot(folder, scheme);
}


void Shoot_CnCNet_Rooms(char const * folder)
{
	// Never deleted: the screen's destructor writes settings and clears Discord, which a picture must not.
	CnCNetScreenClass * screen = new CnCNetScreenClass(false);
	screen->Shoot_Room(folder);
}


HoloRectType CnCNetScreenClass::Overlay_Bounds(void) const
{
	auto box = [](float w, float h) -> HoloRectType {
		return {(SHELL_DESIGN_WIDTH - w) / 2.0f, (SHELL_DESIGN_HEIGHT - h) / 2.0f, w, h};
	};
	switch (Overlay) {
		case OVERLAY_CREATE: return box(1400.0f, 760.0f);
		case OVERLAY_PASSWORD: return box(1400.0f, 520.0f);
		case OVERLAY_CONNECTION: return box(1640.0f, List ? 460.0f : 1000.0f);
		case OVERLAY_SETTINGS: return box(2200.0f, Lan ? 680.0f : 1160.0f);
		case OVERLAY_RELAY: return box(2400.0f, 1500.0f);
		case OVERLAY_INVITE: return box(INVITE_WIDTH, Invite_Prompt() ? 464.0f : INVITE_HEIGHT);
		default: return {};
	}
}


HoloRectType CnCNetScreenClass::Navigation_Region(void) const
{
	HoloRectType const next = Overlay_Bounds();
	if (Showing_Room() != DrawnRoom || (next.W == 0 && DrawnOverlay.W == 0)) {
		return ShellScreenClass::Navigation_Region();
	}
	if (next.W == 0) return DrawnOverlay;
	if (DrawnOverlay.W == 0) return next;
	if (Overlay == OVERLAY_INVITE && next.W == DrawnOverlay.W && next.H == DrawnOverlay.H) {
		if (DrawnFriends.W > 0) return DrawnFriends;
		return next;
	}
	// Settings and the relay list share a centre but differ in size.
	return {std::min(next.X, DrawnOverlay.X), std::min(next.Y, DrawnOverlay.Y),
		std::max(next.W, DrawnOverlay.W), std::max(next.H, DrawnOverlay.H)};
}


void CnCNetScreenClass::Render(ShellCanvasClass & canvas)
{
	if (Shell_Shot_Folder() != nullptr) {
		Render_Room(canvas);
		return;
	}
	DrawnRoom = Showing_Room();
	DrawnOverlay = Overlay_Bounds();
	if (!DrawnRoom && Epic) {
		Render_Epic_Entry(canvas);
	} else if (!DrawnRoom) {
		Render_Lobby(canvas);
	} else {
		Render_Room(canvas);
	}
	if (Overlay != OVERLAY_NONE) {
		Clear_Tips();
		Render_Overlay(canvas);
	}

	// A private message or invitation, shown for a few seconds over the top of the screen.
	if (Client->ToastAt != 0 && GetTickCount() - Client->ToastAt < 6000) {
		float tw = 1800.0f;
		// Clear of the header's status tiles, of which the lobby and the room both have three.
		float tx = Header_Tiles_X(std::vector<ShellTileType>(3)) - 24.0f - tw;
		float ty = 110.0f;
		// On the holotable the page's scrolling lines are put on the page first, so this box covers them.
		if (Holo_Drawing(canvas)) PageMarquees.Flush(canvas);
		Shell_Popup_Ground(canvas, tx, ty, tw, 100.0f);
		PageLogos.Cover(tx, ty, tw, 100.0f);
		canvas.Fill(tx, ty, 12.0f, 100.0f, SHELL_AMBER);
		Icon(canvas, SHELL_ICON_PERSON, tx + 60.0f, ty + 50.0f, 18.0f, SHELL_AMBER);
		Marquee(canvas, tx + 100.0f, ty + 32.0f, tw - 140.0f, Client->Toast.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, SHELL_WHITE);
	}
}


void CnCNetScreenClass::Render_Chat(ShellCanvasClass & canvas, float x, float y, float w, float h, std::deque<CnCNetLineType> const & log, char const * title)
{
	Panel(canvas, x, y, w, h);
	float top = Panel_Head(canvas, x, y, w, "MSG", title, SHELL_GREEN);
	float inputh = 84.0f;
	float inputy = y + h - 24.0f - inputh;
	float lineh = 44.0f;
	int fit = std::max(1, (int)((inputy - 24.0f - (top + 20.0f)) / lineh));
	std::vector<std::pair<unsigned, std::string>> lines;
	for (auto it = log.rbegin(); it != log.rend() && (int)lines.size() < fit; ++it) {
		std::vector<std::string> wrapped = Shell_Wrap(canvas, it->Text.c_str(), SHELL_FONT_BODY, 28.0f, w - 80.0f);
		for (auto line = wrapped.rbegin(); line != wrapped.rend() && (int)lines.size() < fit; ++line) {
			lines.push_back({it->Color, *line});
		}
	}
	float ly = inputy - 24.0f - lineh;
	for (auto const & line : lines) {
		canvas.Text(x + 40.0f, ly, line.second.c_str(), SHELL_FONT_BODY, 28.0f, line.first);
		ly -= lineh;
	}
	bool online = Client->State == CNC_ONLINE;
	bool active = online && Field == FIELD_CHAT && Overlay == OVERLAY_NONE;
	Shell_Entry_Ground(canvas, x + 24.0f, inputy, w - 48.0f, inputh, active, Is_Hover(CH_CHAT, 0));
	if (Chat.empty()) {
		// Clear of the typing mark.
		canvas.Text(x + 72.0f, inputy + 24.0f, online ? "MESSAGE" : "OFFLINE", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	}
	float tw = Fit_Field(canvas, x + 52.0f, inputy + 22.0f, w - 140.0f, Chat.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_WHITE);
	if (active && (GetTickCount() / 500) % 2 == 0) {
		canvas.Fill(x + 56.0f + tw, inputy + 18.0f, 3.0f, inputh - 36.0f, Shell_Highlight(canvas));
	}
	if (online) {
		float const end = x + w - 56.0f;
		float const mid = inputy + inputh * 0.5f + 4.0f;
		unsigned const ink = Chat.empty() ? SHELL_MUTED : Shell_Highlight(canvas);
		canvas.Line(end, mid - 20, end, mid, 3, ink);
		canvas.Line(end, mid, end - 30, mid, 3, ink);
		canvas.Line(end - 30, mid, end - 19, mid - 11, 3, ink);
		canvas.Line(end - 30, mid, end - 19, mid + 11, 3, ink);
	}
	Hit(x + 24.0f, inputy, w - 48.0f, inputh, CH_CHAT, 0);
}


// Shown for the moment it takes until both are in the room.
void CnCNetScreenClass::Render_Epic_Entry(ShellCanvasClass & canvas)
{
	Header(canvas, "GAME ROOM", "", {{"RELAY", "EPIC", SHELL_GREEN, SHELL_BLACK, SHELL_ICON_ONLINE}});
	float const y = SHELL_BODY_Y + 60.0f;
	Icon(canvas, SHELL_ICON_BUSY, SHELL_MARGIN + 34.0f, y + 26.0f, 26.0f, SHELL_AMBER);
	canvas.Text(SHELL_MARGIN + 92.0f, y, EpicRoom->Host ? "Opening the room" SHELL_ELLIPSIS : EpicRoom->Friends ? "Joining your friend's room" SHELL_ELLIPSIS : "Joining the room" SHELL_ELLIPSIS,
		SHELL_FONT_BODY_BOLD, 40.0f, SHELL_WHITE);
	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "LEAVE", CH_BACK, 0, false);
}


void CnCNetScreenClass::Render_Lobby(ShellCanvasClass & canvas)
{
	CnCNetClientClass const & client = *Client;
	unsigned statecolor = client.State == CNC_ONLINE ? SHELL_GREEN : (client.State == CNC_FAILED ? SHELL_RED : SHELL_AMBER);
	int stateicon = client.State == CNC_ONLINE ? SHELL_ICON_ONLINE : (client.State == CNC_FAILED || client.State == CNC_IDLE ? SHELL_ICON_OFFLINE : SHELL_ICON_BUSY);
	if (client.State == CNC_IDLE) statecolor = SHELL_MUTED;
	std::string linkvalue = client.Status;
	if (client.Room == ROOM_JOINING) {
		linkvalue = "JOINING";
		stateicon = SHELL_ICON_BUSY;
		statecolor = SHELL_AMBER;
	}
	std::vector<ShellTileType> tiles = {
		{Lan ? "ON NETWORK" : "IN LOBBY", std::to_string(client.Users.size()), SHELL_WHITE, SHELL_BLACK, SHELL_ICON_PERSON},
		{"OPEN GAMES", std::to_string(client.Games.size()), SHELL_WHITE, SHELL_BLACK, SHELL_ICON_HOST},
		{List ? "EPIC" : Lan ? "LAN" : "CNCNET", linkvalue, statecolor, SHELL_BLACK, stateicon, CH_STATUS},
	};
	if (List) tiles.erase(tiles.begin());
	if (List) {
		Header(canvas, "EPIC", "", tiles);
	} else if (Lan) {
		Header(canvas, "LAN", "", tiles);
	} else {
		Header(canvas, "CNCNET", "", tiles);
	}

	float top = SHELL_BODY_Y;
	float height = SHELL_FOOT_Y - 40.0f - top;

	// Games, thinned out and put in order as the player asked.
	std::vector<CnCNetGameType const *> games;
	int total = 0;
	Build_Games(games, total);

	float gx = SHELL_MARGIN;
	float gw = List ? 2904.0f : 1680.0f;
	Panel(canvas, gx, top, gw, height);
	float y = Panel_Head(canvas, gx, top, gw, "GMS", "OPEN GAMES", SHELL_AMBER) + 12.0f;
	y = Render_Game_Filters(canvas, gx, y, gw, (int)games.size(), total);

	float rowh = 104.0f;
	float listh = top + height - 12.0f - y;
	GameRows = std::max(1, (int)(listh / rowh));

	// The selected game stays where it is on the screen when the list around it changes order.
	int at = -1;
	for (int index = 0; index < (int)games.size(); index++) {
		if (games[index]->Id == Selected) at = index;
	}
	if (at >= 0 && SelectedRow >= 0 && at != SelectedRow && SelectedRow >= GameScroll && SelectedRow < GameScroll + GameRows) {
		GameScroll += at - SelectedRow;
	}
	SelectedRow = at;

	// A game the list no longer holds, gone or filtered out as it filled up, is not kept selected.
	if (at < 0 && !Selected.empty()) Selected.clear();
	GameScroll = std::clamp(GameScroll, 0, std::max(0, (int)games.size() - GameRows));
	Hit(gx, y, gw, listh, CH_GAME_LIST, 0);

	if (games.empty()) {
		if (total > 0) {
			// Games are open, but the filters hide every one of them.
			canvas.Text(gx + gw / 2.0f, y + 60.0f, "NO MATCHING GAMES", SHELL_FONT_MONO, 22.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
			float cw = canvas.Measure("CLEAR FILTERS", SHELL_FONT_MONO, 20.0f, 0.12f) + 48.0f;
			float chipx = gx + (gw - cw) / 2.0f;
			Filter_Chip(canvas, chipx, y + 116.0f, 56.0f, "CLEAR FILTERS", false, CH_GAME_CLEAR, 1);
		} else {
			char const * note = client.State != CNC_ONLINE ? "OFFLINE" : client.List != nullptr && !client.List->Is_Listed() ? "LOOKING FOR GAMES" SHELL_ELLIPSIS : "NO OPEN GAMES";
			Icon(canvas, client.State == CNC_ONLINE ? SHELL_ICON_HOST : SHELL_ICON_OFFLINE, gx + gw / 2.0f, y + 30.0f, 18.0f, SHELL_MUTED);
			canvas.Text(gx + gw / 2.0f, y + 60.0f, note, SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_CENTER, 0.14f);
		}
	}

	float colx[GSORT_COUNT];
	float colw[GSORT_COUNT];
	Game_Columns(gx, gw, colx, colw);
	for (int row = 0; row < GameRows && GameScroll + row < (int)games.size(); row++) {
		CnCNetGameType const * game = games[GameScroll + row];
		bool ours = game->Version == Game_Version() && game->Other.empty();
		bool selected = game->Id == Selected;
		int key = (int)std::hash<std::string>()(game->Id) & 0x7FFFFFFF;
		bool hover = Is_Hover(CH_GAME, key);
		// The selected game is drawn with the focus mark (queue/w2/holopages-2520.md item 9).
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, gx + 12.0f, y, gw - 24.0f, rowh - 8.0f);
		} else if (hover) {
			Shell_Quiet_Ground(canvas, gx + 12.0f, y, gw - 24.0f, rowh - 8.0f, false);
		}
		if (row + 1 < GameRows && GameScroll + row + 1 < (int)games.size()) Shell_Row_Rule(canvas, gx + 40.0f, y + rowh - 5.0f, gw - 80.0f);
		unsigned ink = selected ? mark.Ink : (ours ? SHELL_WHITE : SHELL_MUTED);
		unsigned sub = selected ? mark.InkSoft : SHELL_MUTED;

		// The name, with a padlock before it if the game wants a password.
		float namex = colx[GSORT_NAME];
		float namew = colw[GSORT_NAME];
		if (game->Password) {
			Icon(canvas, SHELL_ICON_LOCK, namex + 12.0f, y + 32.0f, 13.0f, selected ? mark.Ink : SHELL_AMBER);
			namex += 36.0f;
			namew -= 36.0f;
		}
		if (selected) {
			Marquee(canvas, namex, y + 14.0f, namew, game->Room.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, ink);
		} else {
			Fit_Line(canvas, namex, y + 14.0f, namew, game->Room.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, ink);
		}

		// The host, picked out if a friend.
		bool mate = List ? game->Friend : Settings.Is_Friend(game->Host);
		Fit_Line(canvas, colx[GSORT_HOST], y + 17.0f, colw[GSORT_HOST], game->Host.c_str(), SHELL_FONT_BODY, 26.0f,
			selected ? mark.Ink : (mate ? SHELL_AMBER : (ours ? SHELL_SOFT : SHELL_MUTED)));

		Fit_Line(canvas, colx[GSORT_MAP], y + 17.0f, colw[GSORT_MAP], game->Map.empty() ? "No map" : game->Map.c_str(), SHELL_FONT_BODY, 26.0f,
			selected ? mark.Ink : (ours ? SHELL_SOFT : SHELL_MUTED));

		char count[32];
		snprintf(count, sizeof(count), "%d/%d", (int)game->Players.size(), game->MaxPlayers);
		canvas.Text(colx[GSORT_PLAYERS] + colw[GSORT_PLAYERS], y + 16.0f, count, SHELL_FONT_MONO, 26.0f, ink, SHELL_ALIGN_RIGHT);

		if (!Lan) {
			int ping = Game_Ping(*game);
			std::string text = ping >= 0 ? std::to_string(ping) + " MS" : std::string(SHELL_EN_DASH);
			unsigned pingink = selected ? mark.Ink : (ping < 0 ? SHELL_MUTED : (ping < 80 ? SHELL_GREEN : (ping < 160 ? SHELL_AMBER : SHELL_RED)));
			Digits(canvas, colx[GSORT_PING] + colw[GSORT_PING], y + 19.0f, text.c_str(), SHELL_FONT_MONO, 22.0f, pingink, SHELL_ALIGN_RIGHT);
		} else if (List) {
			std::string const text = game->Region.empty() ? std::string(SHELL_EN_DASH) : game->Region;
			bool const same = !game->Region.empty() && client.List != nullptr && game->Region == client.List->Own_Region();
			unsigned const regink = selected ? mark.Ink : (game->Region.empty() ? SHELL_MUTED : (same ? SHELL_GREEN : SHELL_SOFT));
			canvas.Text(colx[GSORT_PING] + colw[GSORT_PING], y + 19.0f, text.c_str(), SHELL_FONT_MONO, 22.0f, regink, SHELL_ALIGN_RIGHT, 0.10f);
		}

		// Underneath: the mode on the left, and what kind of game it is on the right.
		std::string flags = ours ? "TSDEF " : "OTHER VERSION ";
		if (!game->Other.empty()) {
			flags = Shell_Upper(game->Other.c_str()) + " ";
		}
		if ((int)game->Players.size() >= game->MaxPlayers) flags += "FULL ";
		else if (game->Locked) flags += "LOCKED ";
		if (game->Loaded) flags += "SAVED ";
		if (game->Ladder) flags += "LADDER ";
		flags.pop_back();		// No trailing space: the tag ends on its column.
		float flagw = canvas.Text(gx + gw - 40.0f, y + 62.0f, flags.c_str(), SHELL_FONT_MONO, 18.0f, selected ? mark.Ink : (ours ? SHELL_GREEN : SHELL_AMBER), SHELL_ALIGN_RIGHT, 0.12f);
		if (!game->Mode.empty()) {
			Fit_Line(canvas, colx[GSORT_NAME], y + 60.0f, gw - 120.0f - flagw, Shell_Upper(game->Mode.c_str()).c_str(), SHELL_FONT_MONO, 20.0f, sub, SHELL_ALIGN_LEFT, 0.1f);
		}
		Hit(gx + 12.0f, y, gw - 24.0f, rowh - 8.0f, CH_GAME, key);
		y += rowh;
	}

	// A marker down the side shows where in a long list the rows on show are.
	if ((int)games.size() > GameRows) {
		float tracky = top + height - 12.0f - listh;
		float barh = std::max(40.0f, listh * GameRows / (float)games.size());
		float bary = tracky + (listh - barh) * GameScroll / (float)std::max(1, (int)games.size() - GameRows);
		canvas.Fill(gx + gw - 10.0f, bary, 4.0f, barh, SHELL_RULE2);
	}

	float cx = gx + gw + 24.0f;
	float cw = List ? -24.0f : 1200.0f;
	if (!List) Render_Chat(canvas, cx, top, cw, height, client.Log, Lan ? "NETWORK CHAT" : "");
	if (!Lan) {
		// The chat lobby on show, switched with the arrows as the CnCNet client's channel box
		// switches it. Other lobbies with something new are counted beside it; clicking the
		// count goes to the next of them.
		int unread = client.Unread_Count();
		float badgew = unread > 0 ? 200.0f : 0.0f;
		// The lobby's name starts where a panel's heading would.
		float sx = cx + (Holo_Drawing(canvas) ? 12.0f : 24.0f);
		float sw = 600.0f;
		CnCNetLobbyLogic::ChatLobbyInfoType const & lobby = CHAT_LOBBIES[client.Lobby];
		std::string label = std::string(lobby.Name) + "  " SHELL_DOT "  " + lobby.Channel;
		std::string const suffix = client.Lobby_Cycler_Suffix(GetTickCount());
		if (!suffix.empty()) label += "  " SHELL_DOT "  " + suffix;
		Cycler(canvas, sx, top + 6.0f, sw, 56.0f, label.c_str(), CH_LOBBY, 0);
		if (unread > 0) {
			float bx = cx + cw - 12.0f - badgew;
			bool hover = Is_Hover(CH_LOBBY_UNREAD, 0);
			unsigned noteink = SHELL_BLACK;
			if (hover) {
				noteink = Shell_Focus(canvas, bx, top + 6.0f, badgew, 56.0f).Ink;
			} else {
				canvas.Fill(bx, top + 6.0f, badgew, 56.0f, Shell_Highlight(canvas));
			}
			std::string note = std::to_string(unread) + " NEW";
			canvas.Text(bx + badgew / 2.0f, top + 22.0f, note.c_str(), SHELL_FONT_MONO, 22.0f, noteink, SHELL_ALIGN_CENTER, 0.14f);
			Hit(bx, top + 6.0f, badgew, 56.0f, CH_LOBBY_UNREAD, 0);
		}
	}

	float px = cx + cw + 24.0f;
	float pw = SHELL_MARGIN + SHELL_CONTENT_W - px;
	Panel(canvas, px, top, pw, height);
	auto found = client.Games.find(Selected);
	bool can_join = false;
	float listtop = top;
	if (found != client.Games.end()) {
		CnCNetGameType const & game = found->second;
		std::string why;
		can_join = client.Game_Joinable(game, why);
		float py = Panel_Head(canvas, px, top, pw, "GME", "GAME", SHELL_BLUE) + 24.0f;
		// Names come from other players: whatever they send, the lobby's list below keeps some rows.
		std::vector<std::string> roomlines = Shell_Wrap(canvas, game.Room.c_str(), SHELL_FONT_DISPLAY, 30.0f, pw - 64.0f);
		if (roomlines.size() > 4) roomlines.resize(4);
		for (std::string const & line : roomlines) {
			canvas.Text(px + 32.0f, py, line.c_str(), SHELL_FONT_DISPLAY, 30.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.04f);
			py += 46.0f;
		}
		py += 16.0f;
		struct {char const * Label; std::string Value;} const facts[] = {
			{"HOST", game.Host},
			{"MAP", game.Map},
			{"MODE", game.Mode},
			{"VERSION", game.Version},
		};
		for (auto const & fact : facts) {
			canvas.Text(px + 32.0f, py, fact.Label, SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			Marquee(canvas, px + 32.0f, py + 26.0f, pw - 64.0f, fact.Value.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
			py += 78.0f;
		}
		if (List) {
			canvas.Text(px + 32.0f, py, "REGION", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			Marquee(canvas, px + 32.0f, py + 26.0f, pw - 64.0f, game.Region.empty() ? SHELL_EN_DASH : game.Region.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
			py += 78.0f;
		}
		canvas.Text(px + 32.0f, py, "PLAYERS", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		py += 34.0f;
		// A game of more than eight lists its players in two columns, so the lobby's list keeps its room.
		int const seated = std::min((int)game.Players.size(), ROOM_MAX);
		int const across = seated > 8 ? 2 : 1;
		float const namew = (pw - 64.0f) / across;
		for (int index = 0; index < seated; index++) {
			Fit_Line(canvas, px + 32.0f + (index % across) * namew, py + (index / across) * 40.0f, namew - 8.0f, game.Players[index].c_str(), SHELL_FONT_BODY, 26.0f, SHELL_WHITE);
		}
		py += (seated + across - 1) / across * 40.0f;
		if (!can_join && client.Room != ROOM_JOINING) {
			Icon(canvas, SHELL_ICON_WARNING, px + 46.0f, py + 24.0f, 14.0f, SHELL_AMBER);
			Marquee(canvas, px + 76.0f, py + 12.0f, pw - 108.0f, why.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_AMBER, 0.12f);
			py += 52.0f;
		}
		listtop = py + 16.0f;
	}

	if (List && found == client.Games.end()) {
		canvas.Text(px + pw / 2.0f, top + height - listh + 48.0f, "NO GAME SELECTED", SHELL_FONT_MONO, 22.0f, SHELL_RULE2, SHELL_ALIGN_CENTER, 0.14f);
	}

	// The lobby's players, under the chosen game's details when there are any.
	if (!List) {
		std::string heading = std::string("PLAYERS") + "  " SHELL_DOT "  " + std::to_string(client.Users.size());
		float py = Panel_Head(canvas, px, listtop, pw, "USR", heading.c_str(), SHELL_BLUE) + 20.0f;

		// Staff first, then players on this build, then everyone else, as the CnCNet client
		// sorts its list.
		std::vector<std::pair<std::string, ChatUserType>> users(client.Users.begin(), client.Users.end());
		std::stable_sort(users.begin(), users.end(), [](auto const & a, auto const & b) {
			if (a.second.Admin != b.second.Admin) return(a.second.Admin);
			bool fa = Settings.Is_Friend(a.first);
			bool fb = Settings.Is_Friend(b.first);
			if (fa != fb) return(fa);
			if (a.second.OurBuild != b.second.OurBuild) return(a.second.OurBuild);
			return(_stricmp(a.first.c_str(), b.first.c_str()) < 0);
		});
		float const userrowh = 46.0f;
		int const count = (int)users.size();
		UserRows = std::max(1, (int)((top + height - 12.0f - py) / userrowh));
		UserScroll = std::clamp(UserScroll, 0, std::max(0, count - UserRows));
		float const listy = py;
		Hit(px, listy, pw, UserRows * userrowh, CH_USER_LIST, 0);
		for (int row = 0; row < UserRows && UserScroll + row < count; row++) {
			auto const & entry = users[UserScroll + row];
			ChatUserType const & user = entry.second;
			bool me = Same_Nick(entry.first, client.Nick);
			int icon = user.Admin ? SHELL_ICON_SHIELD : (Settings.Is_Friend(entry.first) ? SHELL_ICON_HOST : SHELL_ICON_PERSON);
			unsigned ink = user.Admin ? SHELL_AMBER : (me ? Shell_Highlight(canvas) : (user.OurBuild ? SHELL_WHITE : SHELL_SOFT));
			if (user.Away) ink = SHELL_MUTED;
			if (!me && Is_Hover(CH_USER, (int)(std::hash<std::string>()(entry.first) & 0x7FFFFFFF))) {
				Shell_Quiet_Ground(canvas, px + 12.0f, py - 4.0f, pw - 24.0f, 44.0f, true);
			}
			Icon(canvas, icon, px + 46.0f, py + 17.0f, 13.0f, ink);
			char const * role = user.Admin ? "ADMIN" : (user.Away ? "AWAY" : (user.OurBuild ? "TSDEF" : (user.Voice ? "VOICE" : "")));
			float rolew = *role != '\0' ? canvas.Measure(role, SHELL_FONT_MONO, 16.0f, 0.12f) + 16.0f : 0.0f;
			Fit_Line(canvas, px + 72.0f, py, pw - 112.0f - rolew, entry.first.c_str(), SHELL_FONT_BODY, 26.0f, ink);
			if (*role != '\0') {
				canvas.Text(px + pw - 32.0f, py + 6.0f, role, SHELL_FONT_MONO, 16.0f, user.Admin ? SHELL_AMBER : (user.OurBuild ? SHELL_GREEN : SHELL_MUTED), SHELL_ALIGN_RIGHT, 0.12f);
			}
			if (!me) {
				Hit(px + 12.0f, py - 4.0f, pw - 24.0f, 44.0f, CH_USER, (int)(std::hash<std::string>()(entry.first) & 0x7FFFFFFF));
			}
			py += userrowh;
		}
		if (count > UserRows) {
			float const trackh = UserRows * userrowh;
			float const thumb = std::max(48.0f, trackh * UserRows / count);
			float const ty = listy + (trackh - thumb) * (UserScroll / (float)(count - UserRows));
			canvas.Fill(px + pw - 12.0f, listy, 8.0f, trackh, SHELL_RULE);
			canvas.Fill(px + pw - 12.0f, ty, 8.0f, thumb, Is_Hover(CH_USER_SCROLL, 0) ? Shell_Highlight(canvas) : SHELL_SOFT);
			Hit(px + pw - 24.0f, listy, 32.0f, trackh, CH_USER_SCROLL, 0, SHELL_HIT_DRAG);
		}
	}

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "MAIN MENU", CH_BACK, 0, false);
	float bx = SHELL_MARGIN + 464.0f;

	// The server may have added a suffix when the profile name was taken.
	{
		float const nw = 500.0f;
		Shell_Quiet_Ground(canvas, bx, SHELL_FOOT_Y, nw, SHELL_FOOT_H, false);
		Icon(canvas, SHELL_ICON_PERSON, bx + 48.0f, SHELL_FOOT_Y + SHELL_FOOT_H / 2.0f, 20.0f, Shell_Highlight(canvas));
		canvas.Text(bx + 94.0f, SHELL_FOOT_Y + 18.0f, List ? "PLAYER" : "PROFILE", SHELL_FONT_MONO, 18.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		Marquee(canvas, bx + 94.0f, SHELL_FOOT_Y + 50.0f, nw - 122.0f, client.Nick.c_str(), SHELL_FONT_BODY_BOLD, 32.0f, SHELL_WHITE);
		bx += nw + 24.0f;
	}

	if (!List) {
		Button(canvas, bx, SHELL_FOOT_Y, 400.0f, SHELL_FOOT_H, "SETTINGS", CH_SETTINGS, 0, false, true, SHELL_ICON_SETTINGS);
		bx += 424.0f;
	}
	if (!List && (client.State == CNC_FAILED || client.State == CNC_IDLE)) {
		Button(canvas, bx, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, Lan ? "RETRY" : "CONNECT", CH_RETRY, 0, false);
		bx += 464.0f;
	}
	float right = SHELL_MARGIN + SHELL_CONTENT_W;
	bool const can_host = client.State == CNC_ONLINE && client.Room == ROOM_NONE;
	if (!Lan) {
		Button(canvas, bx, SHELL_FOOT_Y, 600.0f, SHELL_FOOT_H, "INVITE A FRIEND", CH_INVITE, 0, false, can_host, SHELL_ICON_PERSON);
	}
	Button(canvas, right - SHELL_MAIN_W, SHELL_FOOT_Y, SHELL_MAIN_W, SHELL_FOOT_H, client.Room == ROOM_JOINING ? "JOINING" SHELL_ELLIPSIS : "JOIN", CH_JOIN, 0, true, can_join);
	Button(canvas, right - SHELL_MAIN_W - 24.0f - SHELL_SECOND_W, SHELL_FOOT_Y, SHELL_SECOND_W, SHELL_FOOT_H, "HOST GAME", CH_HOST, 0, false, can_host, SHELL_ICON_HOST);
}


/*
**	Is one piece of text inside another, whatever the case of either?
*/
static bool Text_Holds(std::string const & text, std::string const & part)
{
	if (part.empty()) return(true);
	auto found = std::search(text.begin(), text.end(), part.begin(), part.end(), [](char a, char b) {
		return(toupper((unsigned char)a) == toupper((unsigned char)b));
	});
	return(found != text.end());
}


/*
**	The sources the game list can be narrowed to: everything, this game's own rooms, and each
**	of the other games whose rooms the player has asked to see.
*/
std::vector<std::string> CnCNetScreenClass::Game_Sources(void) const
{
	std::vector<std::string> sources;
	sources.push_back(std::string());
	if (Lan) return(sources);
	for (CnCNetOtherGameType const & other : CnCNet_Other_Games()) {
		if (!Settings.Shows_Game(other.Code)) continue;
		if (sources.size() == 1) sources.push_back("ts");
		sources.push_back(other.Code);
	}
	return(sources);
}


/*
**	The source the list is narrowed to right now. A remembered source that is no longer on
**	offer, its game being switched off since, counts as none.
*/
std::string CnCNetScreenClass::Game_Source(void) const
{
	std::vector<std::string> sources = Game_Sources();
	if (std::find(sources.begin(), sources.end(), Settings.GameSource) == sources.end()) {
		return(std::string());
	}
	return(Settings.GameSource);
}


bool CnCNetScreenClass::Filters_Active(void) const
{
	if (!Search.empty() || !Game_Source().empty()) return(true);
	for (int filter = 0; filter < GFILTER_COUNT; filter++) {
		if (Settings.*(GameFilterValue[filter])) return(true);
	}
	return(false);
}


void CnCNetScreenClass::Clear_Filters(void)
{
	Search.clear();
	Settings.GameSource.clear();
	for (int filter = 0; filter < GFILTER_COUNT; filter++) {
		Settings.*(GameFilterValue[filter]) = false;
	}
	if (Field == FIELD_SEARCH && !List) Field = FIELD_CHAT;
}


/*
**	After the player changes a filter the list starts from its top, and a selected game the
**	filters now hide is let go, so that JOIN never acts on a game that is not on show.
*/
void CnCNetScreenClass::Filters_Changed(void)
{
	GameScroll = 0;
	SelectedRow = -1;
	if (Selected.empty()) return;

	std::vector<CnCNetGameType const *> games;
	int total = 0;
	Build_Games(games, total);
	for (CnCNetGameType const * game : games) {
		if (game->Id == Selected) return;
	}
	Selected.clear();
}


/*
**	The ping to the relay a game is played through, or -1 if it has not been measured.
*/
int CnCNetScreenClass::Game_Ping(CnCNetGameType const & game) const
{
	auto found = GamePings.find(game.Tunnel);
	return(found != GamePings.end() ? found->second : -1);
}


/*
**	Gathers the games the filters let through, in the order the player sorted them by. With no
**	column picked, games that can be joined come first, the fullest of them at the top.
*/
void CnCNetScreenClass::Build_Games(std::vector<CnCNetGameType const *> & games, int & total)
{
	games.clear();
	total = 0;

	GamePings.clear();
	if (!Lan) {
		for (TunnelType const & tunnel : Client->Tunnel_List()) {
			GamePings[tunnel.Key()] = tunnel.Ping;
		}
	}

	std::string source = Game_Source();
	for (auto const & entry : Client->Games) {
		CnCNetGameType const & game = entry.second;
		total++;
		bool full = (int)game.Players.size() >= game.MaxPlayers;
		if (Settings.OnlyThisVersion && (game.Version != Game_Version() || !game.Other.empty())) continue;
		if (Settings.HidePassworded && game.Password) continue;
		if (Settings.HideFull && full) continue;

		// A full game is announced as locked too; only a game locked with seats left, or one
		// loaded from a save, counts as locked here.
		if (Settings.HideLocked && (game.Loaded || (game.Locked && !full))) continue;
		if (Settings.FriendsGamesOnly) {
			bool mate = List ? game.Friend : Settings.Is_Friend(game.Host);
			for (std::string const & player : game.Players) {
				if (!List && Settings.Is_Friend(player)) mate = true;
			}
			if (!mate) continue;
		}
		if (!source.empty() && (source == "ts" ? !game.Other.empty() : game.Other != source)) continue;
		if (!Search.empty() && !Text_Holds(game.Room, Search) && !Text_Holds(game.Host, Search) && !Text_Holds(game.Map, Search)
			&& !(List && Text_Holds(game.Region, Search))) continue;
		games.push_back(&game);
	}

	// The local network has no ping or region column, so a sort kept from another lobby means nothing there.
	int column = (Lan && !List && Settings.GameSort == GSORT_PING) ? -1 : Settings.GameSort;
	bool down = Settings.GameSortDown;
	auto open = [](CnCNetGameType const * game) {
		return(game->Version == Game_Version() && game->Other.empty() && !game->Locked && !game->Loaded && (int)game->Players.size() < game->MaxPlayers);
	};
	std::sort(games.begin(), games.end(), [&](CnCNetGameType const * a, CnCNetGameType const * b) {
		int order = 0;
		switch (column) {
			case GSORT_NAME:
				order = _stricmp(a->Room.c_str(), b->Room.c_str());
				break;
			case GSORT_HOST:
				order = _stricmp(a->Host.c_str(), b->Host.c_str());
				break;
			case GSORT_MAP:
				order = _stricmp(a->Map.c_str(), b->Map.c_str());
				break;
			case GSORT_PLAYERS:
				order = (int)a->Players.size() - (int)b->Players.size();
				if (order == 0) order = a->MaxPlayers - b->MaxPlayers;
				break;
			case GSORT_PING: {
				if (List) {
					// Games with no region go last whichever way the column runs; own region comes first when ascending.
					if (a->Region.empty() != b->Region.empty()) return(b->Region.empty());
					std::string_view const own = Client->List != nullptr ? std::string_view(Client->List->Own_Region()) : std::string_view();
					if (!own.empty()) {
						bool const ma = a->Region == own;
						bool const mb = b->Region == own;
						if (ma != mb) {
							order = ma ? -1 : 1;
							break;
						}
					}
					order = _stricmp(a->Region.c_str(), b->Region.c_str());
					break;
				}
				// A relay with no ping measured goes last whichever way the column runs.
				int pa = Game_Ping(*a);
				int pb = Game_Ping(*b);
				if ((pa < 0) != (pb < 0)) return(pb < 0);
				order = pa - pb;
				break;
			}
			default: {
				bool oa = open(a);
				bool ob = open(b);
				if (oa != ob) return(oa);
				if (a->Players.size() != b->Players.size()) return(a->Players.size() > b->Players.size());
				order = _stricmp(a->Room.c_str(), b->Room.c_str());
				if (order != 0) return(order < 0);
				return(a->Id < b->Id);
			}
		}
		if (order != 0) return(down ? order > 0 : order < 0);

		// Equal games keep one fixed order, so the list does not shuffle as it updates.
		return(a->Id < b->Id);
	});
}


/*
**	Where the columns of the game list sit. The local network has no relays, so no ping column.
*/
void CnCNetScreenClass::Game_Columns(float x, float w, float * colx, float * colw) const
{
	float gap = 28.0f;
	float left = x + 40.0f;
	float right = x + w - 40.0f;
	bool const has_right = !Lan || List;
	colw[GSORT_PING] = has_right ? 130.0f : 0.0f;
	colx[GSORT_PING] = right - colw[GSORT_PING];
	colw[GSORT_PLAYERS] = 150.0f;
	colx[GSORT_PLAYERS] = colx[GSORT_PING] - (has_right ? gap : 0.0f) - colw[GSORT_PLAYERS];
	float rest = colx[GSORT_PLAYERS] - gap - left - gap * 2.0f;
	// The name takes what the host and the map leave.
	colw[GSORT_HOST] = List ? 380.0f : Lan ? 270.0f : 232.0f;
	colw[GSORT_MAP] = List ? 760.0f : Lan ? 382.0f : 330.0f;
	colw[GSORT_NAME] = rest - colw[GSORT_HOST] - colw[GSORT_MAP];
	colx[GSORT_NAME] = left;
	colx[GSORT_HOST] = colx[GSORT_NAME] + colw[GSORT_NAME] + gap;
	colx[GSORT_MAP] = colx[GSORT_HOST] + colw[GSORT_HOST] + gap;
}


/*
**	A small labelled chip that is either on or off. It moves x on past itself, ready for the
**	next one.
*/
bool CnCNetScreenClass::Filter_Chip(ShellCanvasClass & canvas, float & x, float y, float h, char const * label, bool on, int id, int arg)
{
	float cw = canvas.Measure(label, SHELL_FONT_MONO, 20.0f, 0.12f) + 48.0f;
	bool hover = Is_Hover(id, arg);
	// A filter that is on wears the focus mark (queue/w2/holopages-2520.md item 9).
	ShellFocusInkType const mark = Shell_Open_Tab(canvas, x, y, cw, h, on, hover);
	canvas.Text(x + cw / 2.0f, y + h / 2.0f - 12.0f, label, SHELL_FONT_MONO, 20.0f, on ? mark.Ink : (hover ? SHELL_WHITE : SHELL_SOFT), SHELL_ALIGN_CENTER, 0.12f);
	Hit(x, y, cw, h, id, arg);
	x += cw + 10.0f;
	return(hover);
}


/*
**	The controls over the game list: the search box and the count, the filters, and the column
**	headings that sort it. Returns where the list itself starts.
*/
float CnCNetScreenClass::Render_Game_Filters(ShellCanvasClass & canvas, float x, float y, float w, int shown, int total)
{
	bool filtered = Filters_Active();

	// The search box. A click puts the keyboard in it; Escape, Enter or a click on the chat
	// line takes the keyboard back to the chat.
	float sx = x + 24.0f;
	float sw = 640.0f;
	float sh = 60.0f;
	bool active = Field == FIELD_SEARCH && Overlay == OVERLAY_NONE;
	bool over = Is_Hover(CH_GAME_SEARCH, 0);
	Shell_Entry_Ground(canvas, sx, y, sw, sh, active, over);
	unsigned const lens = active ? Shell_Highlight(canvas) : SHELL_MUTED;
	canvas.Ellipse_Outline(sx + 32.0f, y + 27.0f, 12.0f, 12.0f, 3.0f, lens);
	canvas.Line(sx + 41.0f, y + 36.0f, sx + 52.0f, y + 47.0f, 3.0f, lens);
	if (Search.empty()) {
		canvas.Text(sx + 74.0f, y + 20.0f, active ? (List ? "NAME, HOST, MAP OR REGION" : "NAME, HOST OR MAP") : "SEARCH GAMES", SHELL_FONT_MONO, 20.0f, SHELL_RULE2, SHELL_ALIGN_LEFT, 0.14f);
	}
	float tw = Fit_Field(canvas, sx + 74.0f, y + 13.0f, sw - 170.0f, Search.c_str(), SHELL_FONT_BODY, 26.0f, SHELL_WHITE);
	if (active && (GetTickCount() / 500) % 2 == 0) {
		canvas.Fill(sx + 78.0f + tw, y + 12.0f, 3.0f, sh - 24.0f, Shell_Highlight(canvas));
	}
	Hit(sx, y, sw, sh, CH_GAME_SEARCH, 0);
	if (!Search.empty()) {
		// A cross at the end of the box empties it.
		bool crossover = Is_Hover(CH_GAME_SEARCH_CLEAR, 0);
		float cx = sx + sw - 32.0f;
		float cy = y + sh / 2.0f;
		unsigned crossink = crossover ? SHELL_WHITE : SHELL_MUTED;
		float line1[] = {cx - 9.0f, cy - 9.0f, cx + 9.0f, cy + 9.0f};
		float line2[] = {cx - 9.0f, cy + 9.0f, cx + 9.0f, cy - 9.0f};
		canvas.Polyline(line1, 2, 3.0f, crossink);
		canvas.Polyline(line2, 2, 3.0f, crossink);
		Hit(sx + sw - 64.0f, y, 64.0f, sh, CH_GAME_SEARCH_CLEAR, 0);
	}

	// How many of the open games are on show.
	char count[48];
	if (shown != total) {
		snprintf(count, sizeof(count), "%d OF %d GAME%s", shown, total, total == 1 ? "" : "S");
	} else {
		snprintf(count, sizeof(count), "%d GAME%s", total, total == 1 ? "" : "S");
	}
	canvas.Text(sx + sw + 28.0f, y + 20.0f, count, SHELL_FONT_MONO, 20.0f, shown != total ? Shell_Highlight(canvas) : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	if (filtered) {
		float cw = canvas.Measure("CLEAR FILTERS", SHELL_FONT_MONO, 20.0f, 0.12f) + 48.0f;
		float chipx = x + w - 24.0f - cw;
		Filter_Chip(canvas, chipx, y, sh, "CLEAR FILTERS", false, CH_GAME_CLEAR, 0);
	}
	y += sh + 10.0f;

	// The filters, and beside them which game's rooms to list where others are listed too.
	float chiph = 52.0f;
	float chipx = x + 24.0f;
	for (int filter = 0; filter < GFILTER_COUNT; filter++) {
		Filter_Chip(canvas, chipx, y, chiph, GameFilterName[filter], Settings.*(GameFilterValue[filter]), CH_GAME_FILTER, filter);
	}
	std::vector<std::string> sources = Game_Sources();
	float sourcew = x + w - 24.0f - chipx - 6.0f;
	if (sources.size() > 1 && sourcew >= 320.0f) {
		std::string source = Game_Source();
		std::string label = "ALL GAMES";
		if (source == "ts") {
			label = "TIBERIAN SUN";
		} else if (!source.empty()) {
			label = Shell_Upper(source.c_str());
			for (CnCNetOtherGameType const & other : CnCNet_Other_Games()) {
				if (source == other.Code) label = Shell_Upper(other.Name);
			}
		}
		Cycler(canvas, chipx + 6.0f, y, sourcew, chiph, label.c_str(), CH_GAME_SOURCE, 0);
	}
	y += chiph + 12.0f;

	// The column headings: a click sorts by the column, another turns the order round, and a
	// third goes back to joinable games first.
	float headh = 48.0f;
	float colx[GSORT_COUNT];
	float colw[GSORT_COUNT];
	Game_Columns(x, w, colx, colw);
	for (int column = 0; column < GSORT_COUNT; column++) {
		if (colw[column] <= 0.0f) continue;
		bool chosen = Settings.GameSort == column;
		bool hover = Is_Hover(CH_GAME_SORT, column);
		bool rightward = column == GSORT_PLAYERS || column == GSORT_PING;
		unsigned ink = chosen ? SHELL_WHITE : (hover ? SHELL_SOFT : SHELL_MUTED);
		char const * const heading = (column == GSORT_PING && List) ? "REGION" : GameSortName[column];
		float labelw = canvas.Measure(heading, SHELL_FONT_MONO, 18.0f, 0.14f);
		float labelx = rightward ? colx[column] + colw[column] - labelw : colx[column];
		canvas.Text(labelx, y + 16.0f, heading, SHELL_FONT_MONO, 18.0f, ink, SHELL_ALIGN_LEFT, 0.14f);
		if (chosen) {
			// An arrowhead beside the heading points the way the column runs.
			float ax = rightward ? labelx - 22.0f : labelx + labelw + 20.0f;
			float ay = y + 25.0f;
			float tip = Settings.GameSortDown ? 6.0f : -6.0f;
			float arrow[] = {ax - 8.0f, ay - tip, ax, ay + tip, ax + 8.0f, ay - tip};
			canvas.Polyline(arrow, 3, 3.0f, Shell_Highlight(canvas));
		}
		Hit(colx[column] - 12.0f, y + 2.0f, colw[column] + 24.0f, headh, CH_GAME_SORT, column);
	}
	y += headh + 2.0f;
	Shell_Row_Rule(canvas, x + 40.0f, y, w - 80.0f);
	return(y + 10.0f);
}


void CnCNetScreenClass::Refresh_Preview(void)
{
	if (PreviewMap == Client->MapIndex && PreviewMode == Client->Mode) return;
	PreviewMap = Client->MapIndex;
	PreviewMode = Client->Mode;
	PreviewPixels.clear();
	PreviewWidth = PreviewHeight = 0;
	for (MapPreviewClass::WaypointMarker & start : Starts) start.Valid = false;
	if (PreviewMap < 0 || PreviewMap >= Session.Scenarios.Count()) return;

	MapPreviewClass preview;
	char const * filename = Session.Scenarios[PreviewMap]->Get_Filename();
	PreviewSource = ModeMaps::PreviewSource::Embedded;
	if (!ModeMaps::Upgrade_Preview(preview, filename, Client->Mode, PreviewSource)) {
		preview.Read_INI_Preview(filename);
	}
	Show_Preview(preview);
}


void CnCNetScreenClass::Show_Preview(MapPreviewClass & preview)
{
	memcpy(Starts, preview.Waypoints, sizeof(Starts));
	XSurface * surface = preview.Get_Preview_Surface();
	if (surface == nullptr || surface->Bytes_Per_Pixel() != 2 || surface->Get_Width() <= 0 || surface->Get_Height() <= 0) return;
	uint8_t const * base = (uint8_t const *)surface->Lock();
	if (base == nullptr) return;
	PreviewWidth = surface->Get_Width();
	PreviewHeight = surface->Get_Height();
	PreviewPixels.assign((size_t)PreviewWidth * PreviewHeight, 0xFF000000u);
	bool is565 = Shell_Surface_Is_565();
	int stride = surface->Stride();
	for (int y = 0; y < PreviewHeight; y++) {
		uint16_t const * row = (uint16_t const *)(base + y * stride);
		uint32_t * out = &PreviewPixels[(size_t)y * PreviewWidth];
		for (int x = 0; x < PreviewWidth; x++) {
			unsigned p = row[x];
			unsigned r, g, b;
			if (is565) {
				r = (p >> 11) & 0x1F; g = (p >> 5) & 0x3F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 2) | (g >> 4); b = (b << 3) | (b >> 2);
			} else {
				r = (p >> 10) & 0x1F; g = (p >> 5) & 0x1F; b = p & 0x1F;
				r = (r << 3) | (r >> 2); g = (g << 3) | (g >> 2); b = (b << 3) | (b >> 2);
			}
			out[x] = 0xFF000000u | (r << 16) | (g << 8) | b;
		}
	}
	surface->Unlock();
}


void CnCNetScreenClass::Render_Preview(ShellCanvasClass & canvas, float x, float y, float w, float h)
{
	Panel(canvas, x, y, w, h);
	Refresh_Preview();
	float infoh = 100.0f;
	float ax = x + 24.0f;
	float ay = y + 24.0f;
	float aw = w - 48.0f;
	float ah = h - infoh - 48.0f;
	bool missing = Client->MapIndex < 0 && !Client->MapHash.empty();
	if (!PreviewPixels.empty()) {
		float scale = std::min(aw / PreviewWidth, ah / PreviewHeight);
		float dw = PreviewWidth * scale;
		float dh = PreviewHeight * scale;
		float dx = ax + (aw - dw) / 2.0f;
		float dy = ay + (ah - dh) / 2.0f;
		canvas.Draw_Pixels(PreviewPixels.data(), PreviewWidth, PreviewHeight, dx, dy, dw, dh);

		// Corner viewfinder L-brackets (#E5E9CE) over map preview.
		if (Holo_Drawing(canvas)) {
			for (int ix : {-1, 1}) {
				for (int iy : {-1, 1}) {
					float const cx_b = ix > 0 ? dx + dw + 8.0f : dx - 8.0f;
					float const cy_b = iy > 0 ? dy + dh + 8.0f : dy - 8.0f;
					float const br[6] = {cx_b - ix * 44.0f, cy_b, cx_b, cy_b, cx_b, cy_b - iy * 32.0f};
					canvas.Polyline(br, 3, 3.8f, 0xE5E9CEu);
				}
			}
		}

		// The start positions, each in the colour of the player who has claimed it. A click
		// claims a free one for this player, or gives back the one they hold.
		CnCNetClientClass const & client = *Client;
		bool open = client.Room == ROOM_IN;
		int me = client.My_Index();
		for (int index = 0; index < MapPreviewClass::MAX_PREVIEW_WAYPOINTS; index++) {
			if (!Starts[index].Valid) continue;
			float wx = dx + Starts[index].NormX * dw;
			float wy = dy + Starts[index].NormY * dh;
			int holder = -1;
			for (int seat = 0; seat < (int)client.Players.size(); seat++) {
				if (client.Players[seat].Start == index + 1) holder = seat;
			}
			bool mine = holder >= 0 && holder == me;
			bool pickable = open && me >= 0 && (holder < 0 || mine);
			bool hover = pickable && Is_Hover(CH_START_PICK, index);
			float const r = 22.0f;
			float const patch = r + 3.0f;
			char label[8];
			snprintf(label, sizeof(label), "%d", index + 1);
			if (holder >= 0) {
				RoomPlayerType const & player = client.Players[holder];
				unsigned color = player.Color > 0 ? Shell_Colorref_To_RGB(PlayerColorTable[std::clamp(player.Color - 1, 0, PlayerColors::COUNT - 1)]) : SHELL_WHITE;
				if (Holo_Drawing(canvas)) {
					canvas.Ellipse(wx, wy, patch, patch, 0x010605u, 224);
					canvas.Ellipse_Outline(wx, wy, r, r, mine ? 4.5f : 3.2f, mine ? SHELL_WHITE : color);
					canvas.Text(wx, wy - 12.0f, label, SHELL_FONT_MONO, 22.0f, color, SHELL_ALIGN_CENTER);
				} else {
					if (mine) {
						canvas.Fill(wx - patch, wy - patch, patch * 2.0f, patch * 2.0f, SHELL_WHITE);
					} else {
						Shell_Popup_Ground(canvas, wx - patch, wy - patch, patch * 2.0f, patch * 2.0f);
					}
					canvas.Fill(wx - r + 1.0f, wy - r + 1.0f, r * 2.0f - 2.0f, r * 2.0f - 2.0f, color);
					canvas.Text(wx, wy - 15.0f, label, SHELL_FONT_MONO, 22.0f, SHELL_BLACK, SHELL_ALIGN_CENTER);
				}
				std::string name = player.AI ? std::string("AI") : player.Name;
				// On the holotable the name is never cut: it shrinks, then scrolls in its label (Fit_Line).
				bool const holo = Holo_Drawing(canvas);
				if (!holo) name = Fit(canvas, name.c_str(), SHELL_FONT_MONO, 18.0f, 220.0f, 0.08f);
				float tw = std::min(canvas.Measure(name.c_str(), SHELL_FONT_MONO, 18.0f, 0.08f), 220.0f) + 20.0f;
				float tx = std::clamp(wx - tw / 2.0f, dx, dx + dw - tw);
				float ty = wy + r + 8.0f > dy + dh - 34.0f ? wy - r - 42.0f : wy + r + 8.0f;
				Shell_Popup_Ground(canvas, tx, ty, tw, 32.0f);
				unsigned const nameink = Shell_Popup_Ink(canvas, color);
				if (holo) {
					Fit_Line(canvas, tx + 10.0f, ty + 6.0f, tw - 20.0f, name.c_str(), SHELL_FONT_MONO, 18.0f, nameink, SHELL_ALIGN_LEFT, 0.08f);
				} else {
					canvas.Text(tx + 10.0f, ty + 6.0f, name.c_str(), SHELL_FONT_MONO, 18.0f, nameink, SHELL_ALIGN_LEFT, 0.08f);
				}
			} else {
				if (Holo_Drawing(canvas)) {
					canvas.Ellipse(wx, wy, patch, patch, hover ? SHELL_WHITE : 0x010605u, hover ? 255 : 224);
					if (!hover) canvas.Ellipse_Outline(wx, wy, r, r, 3.2f, 0xD8E0DBu, 165);
				} else if (hover) {
					canvas.Fill(wx - patch, wy - patch, patch * 2.0f, patch * 2.0f, SHELL_WHITE);
				} else {
					Shell_Popup_Ground(canvas, wx - patch, wy - patch, patch * 2.0f, patch * 2.0f);
				}
				canvas.Text(wx, wy - 15.0f, label, SHELL_FONT_MONO, 22.0f, hover ? SHELL_BLACK : SHELL_WHITE, SHELL_ALIGN_CENTER);
			}
			if (pickable) {
				Hit(wx - r - 8.0f, wy - r - 8.0f, r * 2.0f + 16.0f, r * 2.0f + 16.0f, CH_START_PICK, index);
			}
		}
	} else {
		canvas.Text(ax + aw / 2.0f, ay + ah / 2.0f - 20.0f, missing ? "YOU DO NOT HAVE THIS MAP" : "NO PREVIEW", SHELL_FONT_DISPLAY, 28.0f, missing ? SHELL_RED : SHELL_MUTED, SHELL_ALIGN_CENTER, 0.1f);
	}
	std::string const name = Client->MapName.empty() ? std::string("NO MAP YET") : Shell_From_Ansi(Client->MapName.c_str());
	if (Client->MapName.empty()) {
		canvas.Text(x + 32.0f, y + h - infoh + 34.0f, name.c_str(), SHELL_FONT_DISPLAY, 28.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.06f);
	} else {
		Fit_Line(canvas, x + 32.0f, y + h - infoh + 34.0f, w - 64.0f, name.c_str(), SHELL_FONT_DISPLAY, 28.0f, SHELL_WHITE, SHELL_ALIGN_LEFT, 0.06f);
	}
}


void CnCNetScreenClass::Render_Room(ShellCanvasClass & canvas)
{
	CnCNetClientClass const & client = *Client;
	bool host = client.Host;
	bool open = client.Room == ROOM_IN;
	int ready = 0;
	int humans = 0;
	for (RoomPlayerType const & player : client.Players) {
		if (player.AI) continue;
		humans++;
		if (player.Ready || player.Name == client.RoomHost) ready++;
	}
	char counts[16];
	snprintf(counts, sizeof(counts), "%d / %d", ready, humans);
	std::string tunnel = !client.TunnelKnown ? std::string("FINDING") : (client.Tunnel.Name.empty() ? client.Tunnel.Address : client.Tunnel.Name);
	std::string tunnelvalue = Shell_Upper(tunnel.c_str());
	if (client.TunnelKnown) {
		tunnelvalue += client.Tunnel.Version == 3 ? " " SHELL_DOT " V3" : " " SHELL_DOT " V2";
	}
	if (client.TunnelKnown && client.Tunnel.Ping >= 0) {
		tunnelvalue += " " SHELL_DOT " " + std::to_string(client.Tunnel.Ping) + " MS";
	}
	std::vector<ShellTileType> tiles = {
		{"READY", counts, SHELL_WHITE, SHELL_BLACK, ready == humans && humans > 1 ? SHELL_ICON_READY : SHELL_ICON_WAITING},
		Epic ? ShellTileType{"RELAY", "EPIC", SHELL_GREEN, SHELL_BLACK, SHELL_ICON_ONLINE}
			: Lan ? ShellTileType{"NETWORK", "LOCAL", SHELL_GREEN, SHELL_BLACK, SHELL_ICON_ONLINE}
			: ShellTileType{"RELAY", tunnelvalue, client.TunnelKnown ? SHELL_GREEN : SHELL_AMBER, SHELL_BLACK, client.TunnelKnown ? SHELL_ICON_ONLINE : SHELL_ICON_BUSY},
	};
	std::string const code = Shell_Upper(client.RoomName.c_str());
	Header(canvas, host ? "HOSTING" : "GAME ROOM", code.c_str(), tiles);

	float top = SHELL_BODY_Y;
	float height = SHELL_FOOT_Y - 40.0f - top;
	float lx = SHELL_MARGIN;
	float lw = 980.0f;
	float mx = lx + lw + 24.0f;
	float mw = 1700.0f;
	float rx = mx + mw + 24.0f;
	float rw = SHELL_MARGIN + SHELL_CONTENT_W - rx;

	// The map, and for the host the list to pick from.
	float previewh = host ? 718.0f : height;
	Render_Preview(canvas, lx, top, lw, previewh);
	if (host) {
		float my = top + previewh + 24.0f;
		float mh = height - previewh - 24.0f;
		Panel(canvas, lx, my, lw, mh);
		float list = Panel_Head(canvas, lx, my, lw, "MAP", "MAPS", SHELL_AMBER) + 8.0f;
		float rowh = 60.0f;
		float listh = my + mh - 12.0f - list;
		MapRows = std::max(1, (int)(listh / rowh));
		std::vector<int> const offered = Offered_Maps(client.Mode);
		int count = (int)offered.size();
		MapScroll = std::clamp(MapScroll, 0, std::max(0, count - MapRows));
		Hit(lx, list, lw, listh, CH_MAPSCROLL, -1);
		for (int row = 0; row < MapRows && MapScroll + row < count; row++) {
			int index = offered[MapScroll + row];
			float ry = list + row * rowh;
			bool selected = index == client.MapIndex;
			// The host's map wears the focus mark (queue/w2/holopages-2520.md item 9).
			ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
			if (selected) {
				mark = Shell_Focus(canvas, lx + 12.0f, ry, lw - 48.0f, rowh - 4.0f);
			} else if (Is_Hover(CH_MAP, index)) {
				Shell_Quiet_Ground(canvas, lx + 12.0f, ry, lw - 48.0f, rowh - 4.0f, false);
			}
			if (row + 1 < MapRows && MapScroll + row + 1 < count) Shell_Row_Rule(canvas, lx + 24.0f, ry + rowh - 3.0f, lw - 72.0f);
			Fit_Line(canvas, lx + 32.0f, ry + 12.0f, lw - 100.0f, Shell_From_Ansi(Session.Scenarios[index]->Description()).c_str(), SHELL_FONT_BODY, 26.0f,
				selected ? mark.Ink : SHELL_WHITE);
			Hit(lx + 12.0f, ry, lw - 48.0f, rowh - 4.0f, CH_MAP, index);
		}
		if (count > MapRows) {
			float trackh = MapRows * rowh;
			float thumb = std::max(48.0f, trackh * MapRows / count);
			float ty = list + (trackh - thumb) * (MapScroll / (float)(count - MapRows));
			canvas.Fill(lx + lw - 24.0f, list, 8.0f, trackh, SHELL_RULE);
			canvas.Fill(lx + lw - 24.0f, ty, 8.0f, thumb, Is_Hover(CH_MAPSCROLL, 0) ? Shell_Highlight(canvas) : SHELL_SOFT);
			Hit(lx + lw - 36.0f, list, 32.0f, trackh, CH_MAPSCROLL, 0, SHELL_HIT_DRAG);
		}
	}

	// Seats. A room of more than eight takes shorter rows with smaller cyclers; the chat below gives up the room.
	bool const tight = client.RoomMax > 8;
	float const rowh = tight ? 48.0f : 72.0f;
	float seath = 70.0f + 56.0f + std::max(client.RoomMax, 8) * rowh + 16.0f;
	Panel(canvas, mx, top, mw, seath);
	float sy = Panel_Head(canvas, mx, top, mw, "PLY", "PLAYERS", SHELL_WHITE);
	struct {char const * Title; float X; float W;} const columns[] = {
		{"PLAYER", 0.0f, 460.0f}, {"SIDE", 460.0f, 360.0f}, {"TEAM", 820.0f, 200.0f}, {"START", 1020.0f, 200.0f}, {"COLOR", 1220.0f, 300.0f},
	};
	int const forced = Forced_House_Of(client.Mode);
	std::string forcedname;
	for (int type = 0; forced >= 0 && type < HouseTypes.Count(); type++) {
		if (HouseTypes[type]->House == forced) forcedname = Shell_From_Ansi(HouseTypes[type]->GivenName);
	}
	std::string const forcedtitle = "SIDE " SHELL_DOT " " + Shell_Upper(forcedname.c_str()) + " ONLY";
	for (auto const & column : columns) {
		bool const lock = forced >= 0 && &column == &columns[1];
		canvas.Text(mx + column.X + 32.0f, sy + 16.0f, lock ? forcedtitle.c_str() : column.Title, SHELL_FONT_MONO, 20.0f, lock ? SHELL_AMBER : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	}
	sy += 56.0f;
	int me = client.My_Index();
	for (int index = 0; index < (int)client.Players.size(); index++) {
		RoomPlayerType const & player = client.Players[index];
		float ry = sy + index * rowh;
		float ch = rowh - 16.0f;
		if (index > 0) Shell_Row_Rule(canvas, mx + 24.0f, ry - 9.0f, mw - 48.0f);
		auto cycle = [&](float cx, float cy, float cw, float chh, char const * value, int id, int arg, bool enabled, unsigned swatch = 0xFFFFFFFF, int logo = -1) {
			if (tight) {
				Compact_Cycler(canvas, cx, cy, cw, chh, value, id, arg, enabled, swatch, logo);
			} else {
				Cycler(canvas, cx, cy, cw, chh, value, id, arg, enabled, swatch, logo);
			}
		};
		bool mine = index == me;
		bool editable = open && (mine || (host && player.AI));
		if (player.AI) {
			char const * const levels[3] = {"Easy AI", "Medium AI", "Hard AI"};
			Icon(canvas, SHELL_ICON_COMPUTER, mx + 46.0f, ry + ch / 2.0f, 14.0f, SHELL_MUTED);
			cycle(mx + 76.0f, ry, columns[0].W - 92.0f, ch, levels[std::clamp(player.AILevel, 0, 2)], CH_SEAT_AI, index, host && open);
			Tip(mx + 76.0f, ry, columns[0].W - 92.0f, ch, AIPersonality::Level_Tip(std::clamp(player.AILevel, 0, 2)));	// styles-2432
		} else {
			bool is_host = player.Name == client.RoomHost;
			int icon = is_host ? SHELL_ICON_HOST : (player.Ready ? SHELL_ICON_READY : SHELL_ICON_WAITING);
			unsigned iconink = is_host ? SHELL_BLUE : (player.Ready ? SHELL_GREEN : SHELL_MUTED);
			Icon(canvas, icon, mx + 46.0f, ry + ch / 2.0f, 14.0f, iconink);
			float const namesize = tight ? 24.0f : 28.0f;
			Marquee(canvas, mx + 76.0f, ry + ch / 2.0f - namesize * 0.6f, columns[0].W - 230.0f, player.Name.c_str(), SHELL_FONT_BODY_BOLD, namesize, mine ? Shell_Highlight(canvas) : SHELL_WHITE);
			char const * state = is_host ? "HOST" : (player.Ready ? "READY" : "NOT READY");
			canvas.Text(mx + columns[0].W - 24.0f, ry + ch / 2.0f - 10.0f, state, SHELL_FONT_MONO, 18.0f, iconink, SHELL_ALIGN_RIGHT, 0.12f);
		}
		bool const random_side = forced < 0 && (player.Side <= 0 || player.Side > (int)Room_Houses().size());
		int const shown_side = forced >= 0 ? forced : (random_side ? -1 : House_Of(player.Side));
		std::string side = forced >= 0 ? forcedname : House_Name_Of(player.Side);
		int const side_logo = shown_side == HOUSE_GOOD ? SPIN_GDI : (shown_side == HOUSE_BAD ? SPIN_NOD : -1);
		cycle(mx + columns[1].X + 16.0f, ry, columns[1].W - 32.0f, ch, side.c_str(), CH_SEAT_SIDE, index, editable && forced < 0, random_side ? SHELL_PANEL2 : 0xFFFFFFFF, side_logo);
		if (random_side) {
			float const box = tight ? std::min(30.0f, ch - 12.0f) : 36.0f;
			float const cx = mx + columns[1].X + 16.0f + (tight ? 40.0f : SHELL_CYCLER_ARROW) + box * 0.5f;
			canvas.Text(cx, ry + ch * 0.5f - 14.0f, "?", SHELL_FONT_BODY_BOLD, 23.0f, SHELL_MUTED, SHELL_ALIGN_CENTER);
		}
		char const * colorname = player.Color > 0 ? Player_Color_Name(std::clamp(player.Color - 1, 0, PlayerColors::COUNT - 1)) : "Random";
		Dropdown(canvas, mx + columns[4].X + 16.0f, ry, columns[4].W - 32.0f, ch, colorname, CH_SEAT_COLOR, index, editable,
			player.Color > 0 ? Shell_Colorref_To_RGB(PlayerColorTable[std::clamp(player.Color - 1, 0, PlayerColors::COUNT - 1)]) : 0xFFFFFFFF, tight ? 24.0f : 28.0f);
		std::string start = player.Start > 0 ? std::to_string(player.Start) : std::string("Any");
		cycle(mx + columns[3].X + 16.0f, ry, columns[3].W - 32.0f, ch, start.c_str(), CH_SEAT_START, index, editable);
		char const * const teams[5] = {SHELL_EN_DASH, "A", "B", "C", "D"};
		// Horde Defence in co-op has every seat on one side: the column says so.
		bool const coop = GameModes::At(client.Mode).Horde && !Horde::Setup_Versus(client.Mode, client.HordeSetup);
		cycle(mx + columns[2].X + 16.0f, ry, columns[2].W - 32.0f, ch, coop ? "CO-OP" : teams[std::clamp(player.Team, 0, 4)], CH_SEAT_TEAM, index, editable && !coop);
		if (host && !mine && open) {
			Button(canvas, mx + mw - 150.0f, ry, 120.0f, ch, SHELL_TIMES, CH_SEAT_REMOVE, index, false);
		}
	}
	Render_Chat(canvas, mx, top + seath + 24.0f, mw, height - seath - 24.0f, client.RoomLog, "ROOM");

	// Rules.
	Panel(canvas, rx, top, rw, height);
	float ry = Panel_Head(canvas, rx, top, rw, "RUL", host ? "RULES" : "HOST'S RULES", SHELL_AMBER) + 20.0f;
	std::string drops[RD_COUNT] = {
		std::to_string(CreditSteps[std::clamp(client.Drops[RD_CREDITS], 0, CreditStepCount - 1)]),
		std::to_string(client.Drops[RD_UNITS]),
		std::to_string(client.Drops[RD_TECH]),
		std::to_string(6 - std::clamp(client.Drops[RD_SPEED], 0, 6)) + " / 6",
	};
	int const creditcap = GameModes::Start_Credits_Cap(client.Mode);
	if (creditcap > 0 && CreditSteps[std::clamp(client.Drops[RD_CREDITS], 0, CreditStepCount - 1)] > creditcap) {
		drops[RD_CREDITS] = std::to_string(creditcap) + " CAP";
	}
	int const starttech = Horde::Start_Tech(client.Mode, client.Drops[RD_TECH]);
	if (starttech < client.Drops[RD_TECH]) {
		drops[RD_TECH] = std::to_string(starttech) + " TO " + std::to_string(client.Drops[RD_TECH]);
	}
	char const * const droplabels[RD_COUNT] = {"Credits", "Starting units", "Tech level", "Game speed"};

	char const * const droptips[RD_COUNT] = {ShellRuleTips::CREDITS, ShellRuleTips::UNITS, ShellRuleTips::TECH, ShellRuleTips::SPEED};
	auto drop_row = [&](int drop) {
		Tip(rx + 32.0f, ry, rw - 64.0f, 70.0f, droptips[drop]);
		canvas.Text(rx + 32.0f, ry + 14.0f, droplabels[drop], SHELL_FONT_BODY, 26.0f, SHELL_WHITE);
		if (host) {
			Cycler(canvas, rx + rw * 0.5f, ry, rw * 0.5f - 32.0f, 56.0f, drops[drop].c_str(), CH_DROP, drop, open);
		} else {
			canvas.Text(rx + rw - 32.0f, ry + 16.0f, drops[drop].c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
		}
		Shell_Row_Rule(canvas, rx + 32.0f, ry + 62.0f, rw - 64.0f);
		ry += 70.0f;
	};

	// The mode and the game lead the rules they shape.
	{
		bool firestorm = client.Checks[RC_FIRESTORM];
		bool expansion = Addon_Installed(ADDON_FIRESTORM);
		bool const timed = GameModes::Takes_Time_Limit(client.Mode);
		char const * const picklabels[3] = {"Mode", "Game", "Time limit"};
		int const pickids[3] = {CH_MODE, CH_EXPANSION, CH_TIME_LIMIT};
		char const * const picktips[] = {ShellRuleTips::Mode(GameModes::At(client.Mode)), ShellRuleTips::GAME, ShellRuleTips::Time_Limit(timed)};
		std::string pickvalues[3] = {GameModes::At(client.Mode).Name, firestorm ? "Firestorm" : "Tiberian Sun",
			timed ? TimeLimit::Label(GameModes::Time_Limit(client.Mode, client.TimeLimit)) : std::string("Mode's own")};
		bool const missing[3] = {false, firestorm && !expansion, false};
		for (int pick = 0; pick < 3; pick++) {
			Tip(rx + 32.0f, ry, rw - 64.0f, 70.0f, picktips[pick]);
			if (missing[pick]) pickvalues[pick] += " " SHELL_EN_DASH " not installed";
			canvas.Text(rx + 32.0f, ry + 14.0f, picklabels[pick], SHELL_FONT_BODY, 26.0f, SHELL_WHITE);
			if (host) {
				Cycler(canvas, rx + rw * 0.5f, ry, rw * 0.5f - 32.0f, 56.0f, pickvalues[pick].c_str(), pickids[pick], 0, open && (pick != 1 || expansion) && (pick != 2 || timed));
			} else {
				canvas.Text(rx + rw - 32.0f, ry + 16.0f, Shell_Upper(pickvalues[pick].c_str()).c_str(), SHELL_FONT_MONO, 22.0f,
					missing[pick] ? SHELL_RED : SHELL_WHITE, SHELL_ALIGN_RIGHT);
			}
			Shell_Row_Rule(canvas, rx + 32.0f, ry + 62.0f, rw - 64.0f);
			ry += 70.0f;
		}
		drop_row(RD_SPEED);
		if (GameModes::At(client.Mode).Horde) {
			char const * const hordelabels[3] = {"Horde difficulty", "Levels", "Teams"};
			for (int field = Horde::SETUP_DIFFICULTY; field <= Horde::SETUP_TEAMS; field++) {
				Tip(rx + 32.0f, ry, rw - 64.0f, 70.0f, ShellRuleTips::HORDE[field]);
				char const * value = Horde::Setup_Text(client.Mode, client.HordeSetup, field);
				canvas.Text(rx + 32.0f, ry + 14.0f, hordelabels[field], SHELL_FONT_BODY, 26.0f, SHELL_WHITE);
				if (host) {
					Cycler(canvas, rx + rw * 0.5f, ry, rw * 0.5f - 32.0f, 56.0f, value, CH_HORDE_SETUP, field, open);
				} else {
					canvas.Text(rx + rw - 32.0f, ry + 16.0f, Shell_Upper(value).c_str(), SHELL_FONT_MONO, 22.0f, SHELL_WHITE, SHELL_ALIGN_RIGHT);
				}
				Shell_Row_Rule(canvas, rx + 32.0f, ry + 62.0f, rw - 64.0f);
				ry += 70.0f;
			}
		}
	}
	for (int drop : {RD_CREDITS, RD_UNITS, RD_TECH}) {
		drop_row(drop);
	}
	ry += 10.0f;
	// The rows move closer together when they would not all fit at the usual pitch, as in the LAN lobby.
	int const checkrows = RC_COUNT - 1;		// Firestorm is picked above.
	float const checkpitch = std::clamp((top + height - 56.0f - ry) / (checkrows - 1), 42.0f, 58.0f);
	for (int check = 0; check < RC_COUNT; check++) {
		// The game is picked above, with the mode.
		if (check == RC_FIRESTORM) continue;
		if (ry + 56.0f > top + height) break;
		bool fixed_value = false;
		bool const fixed = client.Check_Forced(check, fixed_value);
		int const rule = Room_Mode_Rule(check);
		if (rule >= 0) {
			Tip(rx + 32.0f, ry, rw - 64.0f, checkpitch, ShellRuleTips::Rule(rule, fixed).c_str());
		} else if (check == RC_BUILDOFFALLY) {
			Tip(rx + 32.0f, ry, rw - 64.0f, checkpitch, "Place buildings next to allied structures that extend your build area.");
		}
		if (host) {
			Checkbox(canvas, rx + 32.0f, ry, rw - 64.0f, RoomCheckName[check], client.Checks[check], CH_CHECK, check, !fixed);
		} else {
			canvas.Text(rx + 32.0f, ry + 4.0f, RoomCheckName[check], SHELL_FONT_BODY, 26.0f, SHELL_SOFT);
			canvas.Text(rx + rw - 32.0f, ry + 6.0f, client.Checks[check] ? "ON" : "OFF", SHELL_FONT_MONO, 22.0f, client.Checks[check] ? Shell_Highlight(canvas) : SHELL_MUTED, SHELL_ALIGN_RIGHT);
		}
		ry += checkpitch;
	}

	Button(canvas, SHELL_MARGIN, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "LEAVE", CH_LEAVE, 0, LeaveArmed, open);
	float right = SHELL_MARGIN + SHELL_CONTENT_W;
	if (host && !Lan) {
		Button(canvas, SHELL_MARGIN + 928.0f, SHELL_FOOT_Y, 600.0f, SHELL_FOOT_H, "INVITE A FRIEND", CH_INVITE, 0, false, client.Can_Invite(), SHELL_ICON_PERSON);
	}
	if (host) {
		std::string why;
		bool can = client.Can_Start(why);
		Button(canvas, right - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, open ? "START GAME" : "STARTING" SHELL_ELLIPSIS, CH_START, 0, true, can);
		int const ai_seats = client.RoomMax;
		float const addx = SHELL_MARGIN + (Lan ? 464.0f : 1552.0f);
		Button(canvas, addx, SHELL_FOOT_Y, SHELL_SECOND_W, SHELL_FOOT_H, "ADD AI", CH_ADD_AI, 0, false, open && (int)client.Players.size() < ai_seats);
		if (!Lan) {
			Button(canvas, SHELL_MARGIN + 464.0f, SHELL_FOOT_Y, 440.0f, SHELL_FOOT_H, "RELAY SERVER", CH_ROOM_RELAY, 0, false, open && Client->Tunnels_Ready());
		}
		if (!can && open) {
			float const end = right - SHELL_MAIN_W - 24.0f;
			float const available = end - (addx + SHELL_SECOND_W) - 72.0f;
			float const tw = Fit_Line(canvas, end, SHELL_FOOT_Y + 44.0f, available, why.c_str(), SHELL_FONT_MONO, 20.0f, SHELL_AMBER, SHELL_ALIGN_RIGHT, 0.12f);
			Icon(canvas, SHELL_ICON_BUSY, end - tw - 30.0f, SHELL_FOOT_Y + 56.0f, 13.0f, SHELL_AMBER);
		}
	} else {
		bool mine_ready = me >= 0 && client.Players[me].Ready;
		bool have_map = client.MapIndex >= 0;
		Button(canvas, right - 560.0f, SHELL_FOOT_Y, 560.0f, SHELL_FOOT_H, !open ? "STARTING" SHELL_ELLIPSIS : (mine_ready ? "NOT READY" : "READY"), CH_READY, 0, !mine_ready, open && have_map);
		if (!have_map && !client.MapHash.empty()) {
			canvas.Text(right - 600.0f, SHELL_FOOT_Y + 44.0f, "YOU DO NOT HAVE THE HOST'S MAP", SHELL_FONT_MONO, 20.0f, SHELL_RED, SHELL_ALIGN_RIGHT, 0.12f);
		}
	}
}


/// <summary>
/// The connection window: what the connection is doing, step by step, as the CnCNet client
/// reports it in its lobby, with what can be done about it.
/// </summary>
void CnCNetScreenClass::Render_Connection(ShellCanvasClass & canvas)
{
	CnCNetClientClass const & client = *Client;
	auto const [bx, by, bw, bh] = DrawnOverlay;
	Shell_Modal_Backing(canvas, bx, by, bw, bh);
	Panel(canvas, bx, by, bw, bh);
	Panel_Head(canvas, bx, by, bw, "NET", List ? "EPIC GAMES" : Lan ? "LOCAL NETWORK" : "CNCNET CONNECTION", SHELL_GREEN);

	int icon = SHELL_ICON_BUSY;
	unsigned ink = SHELL_AMBER;
	std::string headline = List ? "CONNECTING TO EPIC" : Lan ? "OPENING THE LOCAL NETWORK" : "CONNECTING TO CNCNET";
	std::string detail = "This takes a few seconds.";
	if (List && client.State == CNC_ONLINE) {
		icon = SHELL_ICON_ONLINE;
		ink = SHELL_GREEN;
		headline = "CONNECTED";
		detail = "Signed in as " + (client.List == nullptr || client.List->Own_Name().empty() ? client.Nick : client.List->Own_Name()) + ".";
	} else if (List && client.State == CNC_FAILED && client.NeedsSignIn) {
		icon = SHELL_ICON_PERSON;
		headline = "SIGN IN TO EPIC";
		detail = client.Steps.back();
	} else if (client.State == CNC_ONLINE) {
		icon = SHELL_ICON_ONLINE;
		ink = SHELL_GREEN;
		headline = Lan ? "READY" : "CONNECTED";
		detail = (Lan ? "Listening on the local network as " : "Signed in to CnCNet as ") + client.Nick + ", with " + std::to_string(client.Users.size()) + (Lan ? " on the network." : " in the lobby.");
	} else if (client.State == CNC_IDLE) {
		icon = SHELL_ICON_OFFLINE;
		ink = SHELL_MUTED;
		headline = "NOT CONNECTED";
		detail = "Connect to chat and to host or join games.";
	} else if (client.State == CNC_FAILED) {
		icon = ReconnectAt != 0 ? SHELL_ICON_BUSY : SHELL_ICON_OFFLINE;
		ink = ReconnectAt != 0 ? SHELL_AMBER : SHELL_RED;
		headline = ReconnectAt != 0 ? "RECONNECTING" : "CONNECTION FAILED";
		detail = ReconnectAt != 0
			? "Trying again in " + std::to_string(std::max<int>(0, (int)(ReconnectAt - GetTickCount()) / 1000 + 1)) + " seconds."
			: (client.Steps.empty() ? client.Status : client.Steps.back());
	} else if (client.State == CNC_REGISTERING) {
		headline = "SIGNING IN";
		if (List) detail = "Sign in on Epic's page in your web browser.";
	}

	Icon(canvas, icon, bx + 100.0f, by + 160.0f, 34.0f, ink);
	canvas.Text(bx + 160.0f, by + 118.0f, headline.c_str(), SHELL_FONT_DISPLAY, 40.0f, ink, SHELL_ALIGN_LEFT, 0.08f);
	Marquee(canvas, bx + 160.0f, by + 178.0f, bw - 220.0f, detail.c_str(), SHELL_FONT_BODY, 28.0f, SHELL_SOFT);

	float footy = by + bh - 152.0f;
	if (List) {
		bool const online = client.State == CNC_ONLINE;
		bool const failed = client.State == CNC_FAILED;
		bool const ask = online || client.NeedsSignIn;
		Button(canvas, bx + 80.0f, footy, 440.0f, 104.0f, online ? "SWITCH ACCOUNT" : failed ? "MAIN MENU" : "CANCEL", online ? CH_CONN_SIGN_IN : CH_CONN_MENU, 0, false);
		if (online) Button(canvas, bx + bw - 520.0f, footy, 440.0f, 104.0f, "CLOSE", CH_CONN_CLOSE, 0, true);
		else if (failed) Button(canvas, bx + bw - 520.0f, footy, 440.0f, 104.0f, ask ? "SIGN IN" : "TRY AGAIN", ask ? CH_CONN_SIGN_IN : CH_CONN_RETRY, 0, true);
		return;
	}

	// The history, newest at the bottom.
	float lx = bx + 60.0f;
	float ly = by + 260.0f;
	float lw = bw - 120.0f;
	float lh = bh - 260.0f - 190.0f;
	Motion_Panel(lx, by + 100.0f, lw, ly - by - 100.0f);
	Motion_Panel(lx, ly, lw, lh);
	Shell_Quiet_Ground(canvas, lx, ly, lw, lh);
	float rowh = 44.0f;
	int fit = (int)((lh - 32.0f) / rowh);
	int first = std::max(0, (int)client.Steps.size() - fit);
	float ry = ly + 20.0f;
	for (int index = first; index < (int)client.Steps.size(); index++) {
		bool last = index == (int)client.Steps.size() - 1;
		Fit_Line(canvas, lx + 28.0f, ry, lw - 80.0f, client.Steps[index].c_str(), SHELL_FONT_MONO, 22.0f, last ? SHELL_WHITE : SHELL_MUTED, SHELL_ALIGN_LEFT, 0.04f);
		ry += rowh;
	}

	if (client.State == CNC_ONLINE) {
		if (!Lan) {
			Button(canvas, bx + 80.0f, footy, 440.0f, 104.0f, "DISCONNECT", CH_CONN_DISCONNECT, 0, false);
		}
		Button(canvas, bx + bw - 520.0f, footy, 440.0f, 104.0f, "CLOSE", CH_CONN_CLOSE, 0, true);
	} else if (client.State == CNC_FAILED || client.State == CNC_IDLE) {
		Button(canvas, bx + 80.0f, footy, 440.0f, 104.0f, "MAIN MENU", CH_CONN_MENU, 0, false);
		Button(canvas, bx + bw - 984.0f, footy, 440.0f, 104.0f, "CLOSE", CH_CONN_CLOSE, 0, false);
		Button(canvas, bx + bw - 520.0f, footy, 440.0f, 104.0f, client.State == CNC_IDLE ? "CONNECT" : "TRY AGAIN", CH_CONN_RETRY, 0, true);
	} else {
		Button(canvas, bx + 80.0f, footy, 440.0f, 104.0f, "CANCEL", CH_CONN_DISCONNECT, 0, false);
		Button(canvas, bx + bw - 520.0f, footy, 440.0f, 104.0f, "HIDE", CH_CONN_CLOSE, 0, false);
	}
}


/// <summary>
/// The player's CnCNet settings, laid out after the CnCNet client's own CnCNet options.
/// </summary>
void CnCNetScreenClass::Render_Settings(ShellCanvasClass & canvas)
{
	auto const [bx, by, bw, bh] = DrawnOverlay;
	Shell_Modal_Backing(canvas, bx, by, bw, bh);
	Panel(canvas, bx, by, bw, bh);
	Panel_Head(canvas, bx, by, bw, "SET", Lan ? "LOCAL NETWORK SETTINGS" : "CNCNET SETTINGS", SHELL_AMBER);

	std::vector<CnCNetToggleType> const & toggles = CnCNet_Toggles();
	float y = by + 110.0f;
	for (int index = 0; index < (int)toggles.size(); index++) {
		CnCNetToggleType const & row = toggles[index];
		if (Lan && row.Online) continue;
		if (row.Value == &CnCNetSettingsType::PingUnofficial) continue;		// A SUN.INI key only, as the relay protocol is.
		Checkbox(canvas, bx + 70.0f, y, 1080.0f, row.Label, Settings.*(row.Value), CH_SET_TOGGLE, index, row.Available);
		Tip(bx + 62.0f, y - 16.0f, 1080.0f, 76.0f, row.Note);
		y += 76.0f;
	}
	Motion_Panel(bx + 70.0f, by + 110.0f, 1080.0f, y - by - 110.0f);

	if (!Lan) {
		// The relay that carries the games this player hosts.
		float cx = bx + 1180.0f;
		float cy = by + 120.0f;
		Motion_Panel(cx, cy, 940.0f, 330.0f);
		canvas.Text(cx, cy, "RELAY MODE FOR GAMES YOU HOST", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		char const * const modes[2] = {"Closest relay (automatic)", "A relay I choose"};
		Cycler(canvas, cx, cy + 36.0f, 940.0f, 72.0f, modes[Settings.RelayMode], CH_SET_RELAYMODE, 0);

		std::string chosen = "None chosen yet";
		for (TunnelType const & tunnel : Client->Tunnel_List()) {
			if (tunnel.Key() == Settings.Relay) {
				chosen = tunnel.Name + (tunnel.Ping >= 0 ? "  " SHELL_DOT "  " + std::to_string(tunnel.Ping) + " ms" : std::string());
			}
		}
		if (Settings.RelayMode == 1) {
			canvas.Text(cx, cy + 140.0f, "CHOSEN RELAY", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
			Marquee(canvas, cx, cy + 176.0f, 560.0f, chosen.c_str(), SHELL_FONT_BODY_BOLD, 28.0f, SHELL_WHITE);
			Button(canvas, cx + 600.0f, cy + 150.0f, 340.0f, 80.0f, "CHOOSE", CH_SET_CHOOSE, 0, false, Client->Tunnels_Ready());
		}

		float ny = cy + 364.0f;
		Motion_Panel(cx, ny, 940.0f, by + bh - 170.0f - ny);
		canvas.Text(cx, ny, "ALLOW PRIVATE MESSAGES FROM", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		Cycler(canvas, cx, ny + 36.0f, 940.0f, 72.0f, CnCNet_Message_Rule(Settings.AllowMessages), CH_SET_MESSAGES, 0);

		ny += 160.0f;
		canvas.Text(cx, ny, "SHOW GAME ROOMS FROM", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		ny += 40.0f;
		Checkbox(canvas, cx, ny, 460.0f, "Tiberian Sun", true, CH_BLOCK, 0);
		std::vector<CnCNetOtherGameType> const & games = CnCNet_Other_Games();
		for (int index = 0; index < (int)games.size(); index++) {
			int slot = index + 1;
			Checkbox(canvas, cx + (slot % 2) * 480.0f, ny + (slot / 2) * 76.0f, 460.0f, games[index].Name, Settings.Shows_Game(games[index].Code), CH_SET_GAME, index);
		}
	} else {
		// The ports, which only change from the options screen while the lobby is closed.
		float cx = bx + 1260.0f;
		float cy = by + 120.0f;
		Motion_Panel(cx, cy, bw - 1320.0f, 124.0f);
		char text[64];
		snprintf(text, sizeof(text), "LOBBY UDP %d  " SHELL_DOT "  MATCHES UDP %d", Settings.LanLobbyPort, Settings.LanGamePort);
		canvas.Text(cx, cy, "PORTS", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		canvas.Text(cx, cy + 40.0f, text, SHELL_FONT_MONO, 24.0f, SHELL_SOFT, SHELL_ALIGN_LEFT, 0.1f);
		canvas.Text(cx, cy + 90.0f, "Change them in Options, Online.", SHELL_FONT_BODY, 22.0f, SHELL_MUTED);
	}

	Button(canvas, bx + bw - 520.0f, by + bh - 152.0f, 440.0f, 104.0f, "DONE", CH_SET_CLOSE, 0, true);
}


/// <summary>
/// The relay list, closest first, to choose the server that carries a game.
/// </summary>
void CnCNetScreenClass::Render_Relays(ShellCanvasClass & canvas)
{
	auto const [bx, by, bw, bh] = DrawnOverlay;
	Shell_Modal_Backing(canvas, bx, by, bw, bh);
	Panel(canvas, bx, by, bw, bh);
	Panel_Head(canvas, bx, by, bw, "RLY", "RELAY SERVERS", SHELL_GREEN);

	struct {char const * Title; float X;} const columns[] = {
		{"SERVER", 0.0f}, {"COUNTRY", 1000.0f}, {"PING", 1400.0f}, {"PLAYERS", 1660.0f}, {"PROTOCOL", 1980.0f},
	};
	float top = by + 100.0f;
	for (auto const & column : columns) {
		canvas.Text(bx + 80.0f + column.X, top, column.Title, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	}
	float listy = top + 50.0f;
	float rowh = 68.0f;
	float listh = bh - 150.0f - 170.0f;
	Motion_Panel(bx + 24.0f, top, bw - 48.0f, listy + listh - top);
	int rows = (int)(listh / rowh);
	std::vector<TunnelType> tunnels = Client->Tunnel_List();
	RelayScroll = std::clamp(RelayScroll, 0, std::max(0, (int)tunnels.size() - rows));
	Hit(bx, listy, bw, listh, CH_RELAY_SCROLL, -1);
	std::string current = RelayForSettings ? Settings.Relay : Client->Tunnel.Key();
	for (int row = 0; row < rows && RelayScroll + row < (int)tunnels.size(); row++) {
		int index = RelayScroll + row;
		TunnelType const & tunnel = tunnels[index];
		float ry = listy + row * rowh;
		bool selected = tunnel.Key() == current;
		// The relay in use wears the focus mark (queue/w2/holopages-2520.md item 9).
		ShellFocusInkType mark = {SHELL_BLACK, SHELL_RULE, SHELL_WHITE};
		if (selected) {
			mark = Shell_Focus(canvas, bx + 24.0f, ry, bw - 48.0f, rowh - 6.0f);
		} else if (Is_Hover(CH_RELAY_PICK, index)) {
			Shell_Quiet_Ground(canvas, bx + 24.0f, ry, bw - 48.0f, rowh - 6.0f, true);
		}
		if (row + 1 < rows && index + 1 < (int)tunnels.size()) Shell_Row_Rule(canvas, bx + 56.0f, ry + rowh - 4.0f, bw - 112.0f);
		unsigned ink = selected ? mark.Ink : SHELL_WHITE;
		Icon(canvas, tunnel.Official ? SHELL_ICON_SHIELD : SHELL_ICON_NONE, bx + 56.0f, ry + rowh / 2.0f - 3.0f, 12.0f, selected ? mark.Ink : SHELL_GREEN);
		Fit_Line(canvas, bx + 80.0f, ry + 14.0f, 940.0f, tunnel.Name.c_str(), SHELL_FONT_BODY, 26.0f, ink);
		Fit_Line(canvas, bx + 1080.0f, ry + 14.0f, 380.0f, tunnel.Country.c_str(), SHELL_FONT_BODY, 26.0f, selected ? mark.Ink : SHELL_SOFT);
		std::string ping = tunnel.Ping >= 0 ? std::to_string(tunnel.Ping) + " ms" : std::string(SHELL_EN_DASH);
		unsigned pingink = selected ? mark.Ink : (tunnel.Ping < 0 ? SHELL_MUTED : (tunnel.Ping < 80 ? SHELL_GREEN : (tunnel.Ping < 160 ? SHELL_AMBER : SHELL_RED)));
		Digits(canvas, bx + 1480.0f, ry + 16.0f, ping.c_str(), SHELL_FONT_MONO, 24.0f, pingink);
		std::string load = std::to_string(tunnel.Clients) + " / " + std::to_string(tunnel.MaxClients);
		canvas.Text(bx + 1740.0f, ry + 16.0f, load.c_str(), SHELL_FONT_MONO, 24.0f, selected ? mark.Ink : SHELL_SOFT);
		canvas.Text(bx + 2060.0f, ry + 16.0f, tunnel.Version == 3 ? "V3" : "V2", SHELL_FONT_MONO, 24.0f, selected ? mark.Ink : (tunnel.Version == 3 ? SHELL_GREEN : SHELL_MUTED));
		Hit(bx + 24.0f, ry, bw - 48.0f, rowh - 6.0f, CH_RELAY_PICK, index);
	}
	if (tunnels.empty()) {
		canvas.Text(bx + bw / 2.0f, listy + 120.0f, Client->Tunnels_Ready() ? "NO RELAY SERVERS ANSWERED" : "READING THE RELAY LIST" SHELL_ELLIPSIS, SHELL_FONT_MONO, 24.0f, SHELL_MUTED, SHELL_ALIGN_CENTER, 0.14f);
	}

	Icon(canvas, SHELL_ICON_SHIELD, bx + 76.0f, by + bh - 98.0f, 12.0f, SHELL_GREEN);
	canvas.Text(bx + 100.0f, by + bh - 112.0f, "RUN BY CNCNET", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
	Button(canvas, bx + bw - 984.0f, by + bh - 152.0f, 440.0f, 104.0f, "PING AGAIN", CH_RELAY_REFRESH, 0, false, Client->Tunnels_Ready());
	Button(canvas, bx + bw - 520.0f, by + bh - 152.0f, 440.0f, 104.0f, "CLOSE", CH_RELAY_CLOSE, 0, true);
}


void CnCNetScreenClass::Render_Overlay(ShellCanvasClass & canvas)
{
	Darken_Page(canvas, 170);
	Hit(0.0f, 0.0f, (float)SHELL_DESIGN_WIDTH, (float)SHELL_DESIGN_HEIGHT, CH_BLOCK, 0);
	switch (Overlay) {
		case OVERLAY_CONNECTION: Render_Connection(canvas); return;
		case OVERLAY_SETTINGS: Render_Settings(canvas); return;
		case OVERLAY_RELAY: Render_Relays(canvas); return;
		case OVERLAY_INVITE: Render_Invites(canvas); return;
		default: break;
	}
	auto const [bx, by, bw, bh] = DrawnOverlay;
	char const * const titles[] = {"", "HOST A GAME", "PASSWORD"};
	Shell_Modal_Backing(canvas, bx, by, bw, bh);
	Panel(canvas, bx, by, bw, bh);
	Panel_Head(canvas, bx, by, bw, "NEW", titles[Overlay], SHELL_AMBER);
	if (Overlay == OVERLAY_CREATE && InviteAfterHost && !FriendName.empty()) {
		Fit_Line(canvas, bx + bw - 60, by + 20, bw - 640, FriendName.c_str(), SHELL_FONT_BODY_BOLD, 30, SHELL_SOFT, SHELL_ALIGN_RIGHT);
	}

	auto field = [&](float y, char const * label, std::string const & text, FieldType which, int id, bool secret) {
		canvas.Text(bx + 60.0f, y, label, SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		bool active = Field == which;
		Shell_Entry_Ground(canvas, bx + 60.0f, y + 32.0f, bw - 120.0f, 80.0f, active, Is_Hover(id, 0));
		std::string shown = secret ? std::string(text.size(), '*') : text;
		float tw = Holo_Drawing(canvas) ? Fit_Field(canvas, bx + 88.0f, y + 52.0f, bw - 176.0f, shown.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, SHELL_WHITE)
			: canvas.Text(bx + 88.0f, y + 52.0f, shown.c_str(), SHELL_FONT_BODY_BOLD, 30.0f, SHELL_WHITE);
		if (active && (GetTickCount() / 500) % 2 == 0) {
			canvas.Fill(bx + 92.0f + tw, y + 48.0f, 3.0f, 48.0f, Shell_Highlight(canvas));
		}
		Hit(bx + 60.0f, y + 32.0f, bw - 120.0f, 80.0f, id, 0);
	};

	if (Overlay == OVERLAY_CREATE) {
		field(by + 110.0f, "GAME NAME", CreateName, FIELD_ROOM_NAME, CH_CREATE_NAME, false);
		field(by + 260.0f, "PASSWORD (OPTIONAL)", CreatePassword, FIELD_ROOM_PASSWORD, CH_CREATE_PASSWORD, true);
		canvas.Text(bx + 60.0f, by + 410.0f, "PLAYERS", SHELL_FONT_MONO, 20.0f, SHELL_MUTED, SHELL_ALIGN_LEFT, 0.14f);
		std::string most = std::to_string(CreateMax);
		Cycler(canvas, bx + 60.0f, by + 442.0f, 420.0f, 72.0f, most.c_str(), CH_CREATE_MAX, 0);
		std::string tunnel = Lan ? "LOCAL NETWORK" : "FINDING RELAY" SHELL_ELLIPSIS;
		if (!Lan && Client->TunnelKnown) {
			tunnel = "TUNNEL " + Shell_Upper(Client->Tunnel.Name.c_str());
			if (Client->Tunnel.Ping >= 0) tunnel += "  " SHELL_DOT "  " + std::to_string(Client->Tunnel.Ping) + " MS";
		}
		if (!List) Fit_Line(canvas, bx + 540.0f, by + 466.0f, bw - 620.0f, tunnel.c_str(), SHELL_FONT_MONO, 20.0f, Lan || Client->TunnelKnown ? SHELL_GREEN : SHELL_AMBER, SHELL_ALIGN_LEFT, 0.12f);
		Button(canvas, bx + 80.0f, by + bh - 152.0f, 440.0f, 104.0f, "CANCEL", CH_CREATE_CANCEL, 0, false);
		Button(canvas, bx + bw - 520.0f, by + bh - 152.0f, 440.0f, 104.0f, InviteAfterHost ? (Service == InviteService::Code ? "HOST & COPY" : "HOST & INVITE") : "CREATE", CH_CREATE_GO, 0, true, Client->State == CNC_ONLINE);
	} else {
		field(by + 120.0f, "THIS GAME NEEDS A PASSWORD", JoinPassword, FIELD_JOIN_PASSWORD, CH_PASSWORD_FIELD, true);
		Button(canvas, bx + 80.0f, by + bh - 152.0f, 440.0f, 104.0f, "CANCEL", CH_PASSWORD_CANCEL, 0, false);
		Button(canvas, bx + bw - 520.0f, by + bh - 152.0f, 440.0f, 104.0f, "JOIN", CH_PASSWORD_GO, 0, true, !JoinPassword.empty());
	}
}


void CnCNetScreenClass::Cycle_Seat(int id, int index, int direction)
{
	CnCNetClientClass & client = *Client;
	if (index < 0 || index >= (int)client.Players.size()) return;
	RoomPlayerType player = client.Players[index];
	bool mine = index == client.My_Index();
	if (!mine && !(client.Host && player.AI)) return;

	auto taken = [&](int value, bool color) {
		if (value == 0) return(false);
		for (int other = 0; other < (int)client.Players.size(); other++) {
			if (other != index && (color ? client.Players[other].Color : client.Players[other].Start) == value) return(true);
		}
		return(false);
	};

	int houses = (int)Room_Houses().size();
	switch (id) {
		case CH_SEAT_SIDE:
			if (Forced_House_Of(client.Mode) >= 0) return;
			player.Side = (player.Side + direction + houses + 1) % (houses + 1);
			break;
		case CH_SEAT_COLOR:
			do player.Color = (player.Color + direction + PlayerColors::COUNT + 1) % (PlayerColors::COUNT + 1); while (taken(player.Color, true));
			break;
		case CH_SEAT_START:
		{
			// Only the starts the map has, when its preview says which those are.
			bool known = false;
			for (MapPreviewClass::WaypointMarker const & start : Starts) known = known || start.Valid;
			auto missing = [&](int value) {return(known && value > 0 && !Starts[value - 1].Valid);};
			int tries = 0;
			do player.Start = (player.Start + direction + 9) % 9; while ((taken(player.Start, false) || missing(player.Start)) && ++tries < 9);
		}
			break;
		case CH_SEAT_TEAM:
			if (GameModes::At(client.Mode).Horde && !Horde::Setup_Versus(client.Mode, client.HordeSetup)) return;
			player.Team = (player.Team + direction + 5) % 5;
			break;
		case CH_SEAT_AI:
			player.AILevel = (player.AILevel + direction + 3) % 3;
			break;
	}
	client.Request_Options(index, player);
}


/// <summary>
/// Claims a start position on the map for this player, or gives it back when they already
/// hold it.
/// </summary>
void CnCNetScreenClass::Pick_Start(int start)
{
	CnCNetClientClass & client = *Client;
	int me = client.My_Index();
	if (me < 0 || client.Room != ROOM_IN) return;
	RoomPlayerType player = client.Players[me];
	if (player.Start == start) {
		player.Start = 0;
	} else {
		for (int other = 0; other < (int)client.Players.size(); other++) {
			if (other != me && client.Players[other].Start == start) return;
		}
		player.Start = start;
	}
	client.Request_Options(me, player);
}


void CnCNetScreenClass::Drag(int id, int arg, float fraction)
{
	LeaveArmed = false;
	if (id == CH_MAPSCROLL && arg == 0) {
		MapScroll = (int)(fraction * std::max(0, (int)Offered_Maps(Client->Mode).size() - MapRows) + 0.5f);
	}
	if (id == CH_USER_SCROLL) {
		UserScroll = (int)(fraction * std::max(0, (int)Client->Users.size() - UserRows) + 0.5f);
	}
}


void CnCNetScreenClass::Wheel(int id, int arg, int steps)
{
	LeaveArmed = false;
	if (id == CH_RELAY_SCROLL || id == CH_RELAY_PICK) {
		RelayScroll = std::max(0, RelayScroll - steps * 3);
		return;
	}
	if (id == CH_MAP || id == CH_MAPSCROLL) {
		MapScroll = std::clamp(MapScroll - steps * 3, 0, std::max(0, (int)Offered_Maps(Client->Mode).size() - MapRows));
	}
	if (id == CH_GAME || id == CH_GAME_LIST) {
		// The render keeps this inside the list; the selected row no longer holds its place.
		GameScroll = std::max(0, GameScroll - steps * 2);
		SelectedRow = -1;
	}
	if (id == CH_USER || id == CH_USER_LIST || id == CH_USER_SCROLL) {
		UserScroll = std::clamp(UserScroll - steps * 3, 0, std::max(0, (int)Client->Users.size() - UserRows));
	}
	if (id == CH_SEAT_COLOR) {
		Cycle_Seat(id, arg, -steps);
	}
}


void CnCNetScreenClass::Select_Dropdown(int id, int arg, int value)
{
	if (id != CH_SEAT_COLOR || Client == nullptr) {
		return;
	}
	CnCNetClientClass & client = *Client;
	if (client.Room != ROOM_IN || arg < 0 || arg >= (int)client.Players.size()) {
		return;
	}
	RoomPlayerType player = client.Players[arg];
	bool const mine = (arg == client.My_Index());
	if (!mine && !(client.Host && player.AI)) {
		return;
	}
	if (value < 0 || value > PlayerColors::COUNT) {
		return;
	}
	if (value > 0) {
		for (int other = 0; other < (int)client.Players.size(); ++other) {
			if (other != arg && client.Players[other].Color == value) {
				return;
			}
		}
	}
	player.Color = value;
	client.Request_Options(arg, player);
}


int CnCNetScreenClass::Click(int id, int arg, int direction)
{
	CnCNetClientClass & client = *Client;
	LeaveArmed = false;
	if (Overlay == OVERLAY_INVITE) {
		if (direction > 0) Invite_Click(id, arg);
		return(-1);
	}

	if (Overlay != OVERLAY_NONE) {
		switch (id) {
			case CH_CONN_CLOSE:
				Overlay = OVERLAY_NONE;
				AutoOpened = false;
				break;
			case CH_CONN_SIGN_IN:
			case CH_CONN_RETRY:
				AskEpic = id == CH_CONN_SIGN_IN;
				Reconnects = 0;
				ReconnectAt = 0;
				Connect(true);
				AutoOpened = true;
				break;
			case CH_CONN_DISCONNECT:
				Disconnect();
				AutoOpened = false;
				break;
			case CH_CONN_MENU:
				return(0);
			case CH_SET_TOGGLE: {
				std::vector<CnCNetToggleType> const & toggles = CnCNet_Toggles();
				if (arg >= 0 && arg < (int)toggles.size() && toggles[arg].Available) {
					bool & value = Settings.*(toggles[arg].Value);
					value = !value;
					Save_Settings();
					if (toggles[arg].Value == &CnCNetSettingsType::DiscordStatus || toggles[arg].Value == &CnCNetSettingsType::DiscordInvites) {
						DiscordShown.clear();
						Discord_Refresh();
					}
				}
				break;
			}
			case CH_SET_MESSAGES:
				Settings.AllowMessages = (Settings.AllowMessages + direction + CNCNET_MESSAGE_RULES) % CNCNET_MESSAGE_RULES;
				Save_Settings();
				break;
			case CH_SET_GAME: {
				std::vector<CnCNetOtherGameType> const & games = CnCNet_Other_Games();
				if (arg < 0 || arg >= (int)games.size()) break;
				auto found = std::find(Settings.ShownGames.begin(), Settings.ShownGames.end(), std::string(games[arg].Code));
				if (found != Settings.ShownGames.end()) Settings.ShownGames.erase(found);
				else Settings.ShownGames.push_back(games[arg].Code);
				Save_Settings();
				client.Sync_Other_Games();
				break;
			}
			case CH_SET_RELAYMODE:
				Settings.RelayMode = 1 - Settings.RelayMode;
				Save_Settings();
				if (client.Room == ROOM_NONE) {
					client.Pick_Tunnel();
				}
				break;
			case CH_SET_CHOOSE:
				Overlay = OVERLAY_RELAY;
				RelayForSettings = true;
				RelayScroll = 0;
				break;
			case CH_SET_CLOSE:
				Overlay = OVERLAY_NONE;
				Save_Settings();
				break;
			case CH_RELAY_PICK: {
				std::vector<TunnelType> tunnels = client.Tunnel_List();
				if (arg < 0 || arg >= (int)tunnels.size()) break;
				if (RelayForSettings) {
					Settings.Relay = tunnels[arg].Key();
					Settings.RelayMode = 1;
					Save_Settings();
					if (client.Room == ROOM_NONE) client.Set_Tunnel(tunnels[arg]);
					Overlay = OVERLAY_SETTINGS;
				} else {
					client.Set_Tunnel(tunnels[arg]);
					Overlay = OVERLAY_NONE;
				}
				break;
			}
			case CH_RELAY_REFRESH:
				client.Refresh_Tunnels();
				break;
			case CH_RELAY_CLOSE:
				Overlay = RelayForSettings ? OVERLAY_SETTINGS : OVERLAY_NONE;
				break;
			case CH_CREATE_NAME: Field = FIELD_ROOM_NAME; break;
			case CH_CREATE_PASSWORD: Field = FIELD_ROOM_PASSWORD; break;
			case CH_PASSWORD_FIELD: Field = FIELD_JOIN_PASSWORD; break;
			case CH_CREATE_MAX: CreateMax = 2 + ((CreateMax - 2 + direction + ROOM_MAX - 1) % (ROOM_MAX - 1)); break;
			case CH_CREATE_CANCEL:
			case CH_PASSWORD_CANCEL:
				InviteAfterHost = false;
				CreatePassword.clear();
				JoinPassword.clear();
				Overlay = OVERLAY_NONE;
				Field = FIELD_CHAT;
				break;
			case CH_CREATE_GO:
				if (direction < 0 || client.State != CNC_ONLINE) break;
				if (InviteAfterHost && !Ready_To_Invite()) {
					InviteAfterHost = false;
					CreatePassword.clear();
					Open_Invites();
					InviteStatus = "Choose an available friend.";
					break;
				}
				if (List) return(Enter_Room(EpicLobby->Host(CreateMax), CreatePassword));
				client.Host_Room(CreateName, CreateMax, CreatePassword);
				CreatePassword.clear();
				WaitingForRoom = InviteAfterHost && client.Room == ROOM_JOINING;
				InviteAfterHost = false;
				Overlay = OVERLAY_NONE;
				Field = FIELD_CHAT;
				PreviewMap = -2;
				break;
			case CH_PASSWORD_GO: {
				auto found = client.Games.find(Selected);
				if (found != client.Games.end() && !JoinPassword.empty()) {
					if (List) return(Enter_Room(EpicLobby->Join(Selected), JoinPassword));
					client.Join_Room(found->second, JoinPassword);
					PreviewMap = -2;
				}
				Overlay = OVERLAY_NONE;
				Field = FIELD_CHAT;
				break;
			}
		}
		return(-1);
	}

	switch (id) {
		case CH_BACK:
			return(0);

		case CH_RETRY:
			Reconnects = 0;
			ReconnectAt = 0;
			Connect(true);
			Overlay = Lan ? OVERLAY_NONE : OVERLAY_CONNECTION;
			AutoOpened = true;
			break;

		case CH_STATUS:
			Overlay = OVERLAY_CONNECTION;
			AutoOpened = false;
			break;

		case CH_SETTINGS:
			Overlay = OVERLAY_SETTINGS;
			break;

		case CH_ROOM_RELAY:
			if (!client.Host || client.Room != ROOM_IN) break;
			Overlay = OVERLAY_RELAY;
			RelayForSettings = false;
			RelayScroll = 0;
			break;

		case CH_CHAT:
			Field = FIELD_CHAT;
			break;

		case CH_GAME_SEARCH:
			if (client.Room == ROOM_NONE) Field = FIELD_SEARCH;
			break;

		case CH_GAME_SEARCH_CLEAR:
			Search.clear();
			Filters_Changed();
			break;

		case CH_GAME_FILTER:
			if (arg < 0 || arg >= GFILTER_COUNT) break;
			Settings.*(GameFilterValue[arg]) = !(Settings.*(GameFilterValue[arg]));
			Save_Settings();
			Filters_Changed();
			break;

		case CH_GAME_SOURCE: {
			std::vector<std::string> sources = Game_Sources();
			int count = (int)sources.size();
			int at = (int)(std::find(sources.begin(), sources.end(), Game_Source()) - sources.begin());
			if (at >= count) at = 0;
			Settings.GameSource = sources[(at + (direction < 0 ? -1 : 1) + count) % count];
			Save_Settings();
			Filters_Changed();
			break;
		}

		case CH_GAME_CLEAR:
			Clear_Filters();
			Save_Settings();
			Filters_Changed();
			break;

		case CH_GAME_SORT: {
			if (arg < 0 || arg >= GSORT_COUNT) break;

			// Players start from the fullest game, the other columns from A or the lowest.
			bool first = arg == GSORT_PLAYERS;
			if (Settings.GameSort != arg) {
				Settings.GameSort = arg;
				Settings.GameSortDown = first;
			} else if (Settings.GameSortDown == first) {
				Settings.GameSortDown = !first;
			} else {
				Settings.GameSort = -1;
				Settings.GameSortDown = false;
			}
			Save_Settings();
			break;
		}

		case CH_LOBBY:
			client.Switch_Lobby((client.Lobby + (direction < 0 ? -1 : 1) + CHAT_LOBBY_COUNT) % CHAT_LOBBY_COUNT);
			break;

		case CH_LOBBY_UNREAD:
			for (int step = 1; step < CHAT_LOBBY_COUNT; step++) {
				int index = (client.Lobby + step) % CHAT_LOBBY_COUNT;
				if (client.Lobby_Has_Unread(index)) {
					client.Switch_Lobby(index);
					break;
				}
			}
			break;

		case CH_USER:
			// Clicking a name starts a private message to them.
			for (auto const & entry : client.Users) {
				if (((int)std::hash<std::string>()(entry.first) & 0x7FFFFFFF) == arg) {
					Chat = "/msg " + entry.first + " ";
					Field = FIELD_CHAT;
					break;
				}
			}
			break;

		case CH_GAME:
			for (auto const & entry : client.Games) {
				if (((int)std::hash<std::string>()(entry.first) & 0x7FFFFFFF) == arg) {
					Selected = Selected == entry.first ? std::string() : entry.first;
					break;
				}
			}
			break;

		case CH_HOST:
			InviteAfterHost = false;
			if (client.State != CNC_ONLINE || client.Room != ROOM_NONE) break;
			Overlay = OVERLAY_CREATE;
			Field = FIELD_ROOM_NAME;
			if (CreateName.empty()) CreateName = client.Nick + "'s game";
			break;

		case CH_JOIN: {
			auto found = client.Games.find(Selected);
			std::string why;
			if (found == client.Games.end() || !client.Game_Joinable(found->second, why)) break;
			if (found->second.Password) {
				Overlay = OVERLAY_PASSWORD;
				Field = FIELD_JOIN_PASSWORD;
				JoinPassword.clear();
			} else {
				if (List) return(Enter_Room(EpicLobby->Join(Selected), std::string()));
				client.Join_Room(found->second, std::string());
				PreviewMap = -2;
			}
			break;
		}

		case CH_INVITE:
			if (direction > 0 && !Lan && client.State == CNC_ONLINE && (client.Room == ROOM_NONE || client.Can_Invite())) Open_Invites();
			break;

		case CH_LEAVE:
			client.Leave_Room_Now();
			if (Epic) return(0);
			PreviewMap = -2;
			break;

		case CH_READY:
			client.Toggle_Ready();
			break;

		case CH_START:
			client.Begin_Start();
			break;

		case CH_ADD_AI:
			client.Add_AI();
			break;

		case CH_SEAT_SIDE:
		case CH_SEAT_START:
		case CH_SEAT_TEAM:
		case CH_SEAT_AI:
			Cycle_Seat(id, arg, direction);
			break;

		case CH_SEAT_COLOR:
			if (direction > 0) {
				if (client.Room == ROOM_IN && arg >= 0 && arg < (int)client.Players.size()) {
					RoomPlayerType const & player = client.Players[arg];
					bool const mine = (arg == client.My_Index());
					if (mine || (client.Host && player.AI)) {
						unsigned mask = 0;
						for (int other = 0; other < (int)client.Players.size(); ++other) {
							if (other != arg && client.Players[other].Color > 0 && client.Players[other].Color <= PlayerColors::COUNT) {
								mask |= (1u << (client.Players[other].Color - 1));
							}
						}
						Open_Dropdown(CH_SEAT_COLOR, arg, player.Color,
							Shell_Color_Dropdown_Options(true, 0, 1, mask, player.Color));
					}
				}
			} else {
				Cycle_Seat(id, arg, direction);
			}
			break;

		case CH_START_PICK:
			Pick_Start(arg + 1);
			break;

		case CH_SEAT_REMOVE:
			client.Remove_Player(arg);
			break;

		case CH_MAP:
			client.Set_Map(arg);
			break;

		case CH_CHECK:
			if (arg >= 0 && arg < RC_COUNT) client.Set_Check(arg, !client.Checks[arg]);
			break;

		case CH_EXPANSION:
			client.Set_Check(RC_FIRESTORM, !client.Checks[RC_FIRESTORM]);
			break;

		case CH_MODE: {
			int count = GameModes::Count();
			client.Set_Mode((std::clamp(client.Mode, 0, count - 1) + (direction < 0 ? -1 : 1) + count) % count);
			break;
		}

		case CH_RULESET: {
			// Rulesets whose files are not installed are passed over.
			int ruleset = std::clamp(client.Ruleset, 0, RULESET_COUNT - 1);
			for (int tries = 0; tries < RULESET_COUNT; tries++) {
				ruleset = (ruleset + (direction < 0 ? -1 : 1) + RULESET_COUNT) % RULESET_COUNT;
				if (Rulesets::Available(ruleset)) break;
			}
			client.Set_Ruleset(ruleset);
			break;
		}

		case CH_TIME_LIMIT:
			client.Set_Time_Limit(TimeLimit::Next(GameModes::Time_Limit(client.Mode, client.TimeLimit), direction < 0 ? -1 : 1));
			break;

		case CH_HORDE_SETUP:
			client.Set_Horde_Setup(Horde::Next_Setup(client.Mode, client.HordeSetup, arg, direction));
			break;

		case CH_DROP: {
			if (arg < 0 || arg >= RD_COUNT) break;
			int value = client.Drops[arg];
			switch (arg) {
				case RD_CREDITS: value = (value + direction + CreditStepCount) % CreditStepCount; break;
				case RD_UNITS: value = (value + direction + 11) % 11; break;
				case RD_TECH: value = 1 + ((value - 1 + direction + 10) % 10); break;
				case RD_SPEED: value = (value - direction + 7) % 7; break;
			}
			client.Set_Drop(arg, value);
			break;
		}
	}
	return(-1);
}


int CnCNetScreenClass::Key(int code, int key)
{
	bool const leave = LeaveArmed;
	LeaveArmed = false;
	if (Overlay == OVERLAY_INVITE) {
		if (code == VK_ESCAPE) Invite_Click(CH_INVITE_CLOSE, 0);
		if (code == VK_TAB && !Invite_Prompt()) Next_Service();
		return(-1);
	}
	// The windows without a text field take only Escape and Enter.
	if (Overlay == OVERLAY_CONNECTION || Overlay == OVERLAY_SETTINGS || Overlay == OVERLAY_RELAY) {
		// Without the sign-in there is nothing behind the window.
		if (List && Overlay == OVERLAY_CONNECTION && Client->State != CNC_ONLINE) return(code == VK_ESCAPE ? 0 : -1);
		if (code == VK_ESCAPE || code == VK_RETURN) {
			if (Overlay == OVERLAY_RELAY && RelayForSettings) {
				Overlay = OVERLAY_SETTINGS;
			} else {
				Overlay = OVERLAY_NONE;
				AutoOpened = false;
				Save_Settings();
			}
		}
		return(-1);
	}

	// The search box belongs to the lobby's game list; inside a room the keyboard is the chat's.
	if (Field == FIELD_SEARCH && (Overlay != OVERLAY_NONE || Client->Room != ROOM_NONE)) {
		Field = FIELD_CHAT;
	}

	std::string & text = Field_Text();
	switch (code) {
		case VK_ESCAPE:
			if (Overlay != OVERLAY_NONE) {
				InviteAfterHost = false;
				CreatePassword.clear();
				JoinPassword.clear();
				Overlay = OVERLAY_NONE;
				Field = FIELD_CHAT;
				return(-1);
			}

			// Escape leaves the search box, keeping what was typed; the next one acts as usual.
			if (Field == FIELD_SEARCH && !List) {
				Field = FIELD_CHAT;
				return(-1);
			}
			if (List && !Search.empty()) {
				Search.clear();
				Filters_Changed();
				return(-1);
			}
			if (!Chat.empty()) {
				Chat.clear();
				return(-1);
			}
			// A chosen game's details close before Escape leaves the lobby.
			if (Client->Room == ROOM_NONE && !Selected.empty()) {
				Selected.clear();
				return(-1);
			}
			// The first one in a room only lights LEAVE, as it moves to QUIT on the main menu: a stray press never
			// closes a room on its guests.
			if (Showing_Room() && !leave) {
				LeaveArmed = true;
				return(-1);
			}
			if (Client->Room != ROOM_NONE) {
				Client->Leave_Room_Now();
				if (Epic) return(0);
				PreviewMap = -2;
				return(-1);
			}
			return(0);

		case VK_TAB:
			if (Overlay == OVERLAY_CREATE) Field = Field == FIELD_ROOM_NAME ? FIELD_ROOM_PASSWORD : FIELD_ROOM_NAME;

			// In the lobby, Tab moves the keyboard between the chat line and the search box.
			if (Overlay == OVERLAY_NONE && Client->Room == ROOM_NONE) Field = Field == FIELD_SEARCH && !List ? FIELD_CHAT : FIELD_SEARCH;
			return(-1);

		case VK_RETURN:
			if (Overlay == OVERLAY_CREATE) return(Click(CH_CREATE_GO, 0, 1));
			if (Overlay == OVERLAY_PASSWORD) return(Click(CH_PASSWORD_GO, 0, 1));
			if (List) return(Selected.empty() ? -1 : Click(CH_JOIN, 0, 1));
			if (Field == FIELD_SEARCH) {
				Field = FIELD_CHAT;
				return(-1);
			}
			if (!Chat.empty()) {
				Client->Say(Chat);
				Chat.clear();
			}
			return(-1);

		case VK_BACK:
			if (!text.empty()) {
				text.pop_back();
				if (Field == FIELD_SEARCH) Filters_Changed();
			}
			return(-1);
	}
	char ch = Keyboard->To_ASCII((KeyNumType)key);
	size_t limit = Field == FIELD_CHAT ? 300 : 40;

	// Names and passwords travel in fields marked off by semicolons and spaces, so those are kept out.
	bool allowed = (unsigned char)ch >= 32 && ch != 127;
	if (Field != FIELD_CHAT && ch == ';') allowed = false;
	if ((Field == FIELD_ROOM_PASSWORD || Field == FIELD_JOIN_PASSWORD) && ch == ' ') allowed = false;
	if (allowed && text.size() < limit) {
		text.push_back(ch);
		if (Field == FIELD_SEARCH) Filters_Changed();
	}
	return(-1);
}

}


/// <summary>
/// Runs the CnCNet lobby in the game.
/// </summary>
/// <returns>Returns with 2 when a match is written out for the spawner, 0 if the player went
/// back, or -1 if the shell cannot draw.</returns>
int Shell_Network_Lobby(bool lan)
{
	if (!Shell_Dialogs_Available()) {
		return(-1);
	}

	CnCNetScreenClass screen(lan);
	return(screen.Run());
}


void Shell_Invite_Holo_Shoot(void (*shoot)(void *, char const *), void * context)
{
	InvitePickerClass screen;
	screen.Shoot(shoot, context);
}


bool Shell_Pick_Invite(void)
{
	if (!Shell_Dialogs_Available()) return(false);
	Shell_CnCNet_Invite(false);
	InvitePickerClass picker;
	InvitePending = picker.Run() == 1;
	return(InvitePending);
}


void Shell_CnCNet_Invite(bool on, std::string const & code)
{
	PendingHost.reset();
	InvitePending = on;
	PendingCode = on ? code : std::string();
}


/// <summary>
/// Test only: links two copies of the game through a simulated Epic relay, tools/netsoak/epichub.py at this port of
/// the machine, up to the open room. The invitation passes through a file and the host lets the other copy in.
/// </summary>
static bool Link_Test_Room(bool host, int port, std::string const & path)
{
	P2P::LinkSetupType setup;
	setup.Build = Network_Build_Id();
	setup.Rules = Rulesets::Lobby_Hash();
	std::string const notes = "ws://127.0.0.1:" + std::to_string(port);
	auto link = std::make_unique<P2P::PrivateLinkClass>(setup, P2P::PrivateServicesType{P2P::Open_Epic_Relay,
		[notes](std::string const &) {return(P2P::Open_Web_Socket(notes));}, GetTickCount64});
	auto room = std::make_unique<FriendRoomClass>(host);
	bool opening = false;
	P2P::PrivatePhase seen = P2P::PrivatePhase::IDLE;
	DWORD const started = GetTickCount();
	if (host && !link->Host()) return(false);
	while (!Spawner_Background_Quit() && !Spawner_Background_Wait_Expired(started)) {
		Windows_Message_Handler();
		Sleep(10);
		if (link->Phase() == P2P::PrivatePhase::IDLE) {
			char text[256] = "";
			if (FILE * file = fopen(path.c_str(), "r")) {
				if (fgets(text, sizeof(text), file) == nullptr) text[0] = '\0';
				fclose(file);
			}
			if (text[0] != '\0' && !link->Join(text)) return(false);
			continue;
		}
		link->Tick();
		P2P::PrivatePhase const phase = link->Phase();
		if (phase != seen) DebugString("[LANROOM] Epic link phase %d %s\n", (int)phase, link->Error_Text());
		if (phase == P2P::PrivatePhase::FAILED) return(false);
		if (phase == P2P::PrivatePhase::WAITING && seen != phase) {
			std::string const draft = path + ".new";
			if (FILE * file = fopen(draft.c_str(), "w")) {
				fputs(link->Invite().c_str(), file);
				fclose(file);
				MoveFileA(draft.c_str(), path.c_str());
			}
		}
		seen = phase;
		if (phase == P2P::PrivatePhase::APPROVAL) link->Accept();
		if (phase == P2P::PrivatePhase::CONNECTED && !opening && (host || !link->Room_Key().empty())) opening = room->Open(*link);
		if (phase == P2P::PrivatePhase::ROOM) {
			room->Take(std::move(link));
			EpicRoom = std::move(room);
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Test only: opens an Epic room for more than two copies of the game over the simulated relay. A folder stands in
/// for the group: each copy leaves a file there, named by its ID, with its key, and the host's ID is in a file "host".
/// </summary>
static bool Group_Test_Room(bool host, int seats, std::string const & folder)
{
	auto read = [](std::string const & path) {
		char text[256] = "";
		if (FILE * file = fopen(path.c_str(), "r")) {
			if (fgets(text, sizeof(text), file) == nullptr) text[0] = '\0';
			fclose(file);
		}
		return(std::string(text));
	};
	auto write = [](std::string const & path, std::string const & text) {
		if (FILE * file = fopen((path + ".new").c_str(), "w")) {
			fputs(text.c_str(), file);
			fclose(file);
			MoveFileA((path + ".new").c_str(), path.c_str());
		}
	};
	auto members = [folder, read, looked = DWORD(0), found = GroupRoomClass::MembersType()](void) mutable {
		if (GetTickCount() - looked < 250) return(found);
		looked = GetTickCount();
		found.clear();
		WIN32_FIND_DATAA entry;
		HANDLE const search = FindFirstFileA((folder + "\\*.key").c_str(), &entry);
		if (search == INVALID_HANDLE_VALUE) return(found);
		do found.push_back({std::string(entry.cFileName).substr(0, 32), read(folder + "\\" + entry.cFileName)});
		while (FindNextFileA(search, &entry));
		FindClose(search);
		return(found);
	};

	DWORD const started = GetTickCount();
	std::string hostid;
	while (!host && hostid.empty()) {
		if (Spawner_Background_Quit() || Spawner_Background_Wait_Expired(started)) return(false);
		Windows_Message_Handler();
		Sleep(50);
		hostid = read(folder + "\\host");
	}
	auto room = std::make_unique<GroupRoomClass>(P2P::Open_Epic_Relay(), members, hostid);
	room->Seats = std::max(seats, 8);
	bool told = false;
	while (!Spawner_Background_Quit() && !Spawner_Background_Wait_Expired(started)) {
		Windows_Message_Handler();
		Sleep(10);
		room->Tick();
		if (!room->Is_Open()) return(false);
		if (!told && !room->Local_Id().empty()) {
			told = true;
			write(folder + "\\" + room->Local_Id() + ".key", room->Keys.Key());
			if (host) write(folder + "\\host", room->Local_Id());
		}
		if (room->Port() != 0 && (int)room->Others().size() + 1 >= seats) {
			DebugString("[LANROOM] Epic room of %d, %d reached at once\n", (int)room->Others().size() + 1, room->Reached());
			EpicRoom = std::move(room);
			return(true);
		}
	}
	return(false);
}


/// <summary>
/// Test only: opens an Epic room through the list of games at the simulated Epic, as the pages do: the host puts his
/// game on it and the others take the first one they can join.
/// </summary>
static bool Lobby_Test_Room(bool host, int seats, std::string const & password)
{
	EpicLobby = std::make_unique<EpicLobbyClass>(P2P::Open_Epic_Lobby(false));
	CnCNetClientClass list(true, false, EpicLobby.get());
	DWORD const started = GetTickCount();
	while (EpicRoom == nullptr && !Spawner_Background_Quit() && !Spawner_Background_Wait_Expired(started)) {
		Windows_Message_Handler();
		Sleep(10);
		list.Process();
		if (list.State == CNC_FAILED) return(false);
		if (list.State != CNC_ONLINE) continue;
		std::string why;
		if (host) EpicRoom = EpicLobby->Host(std::max(seats, 8));
		for (auto const & entry : list.Games) {
			if (EpicRoom == nullptr && list.Game_Joinable(entry.second, why)) EpicRoom = EpicLobby->Join(entry.first);
		}
	}
	if (EpicRoom == nullptr) return(false);
	DebugString("[LANROOM] %s is %s at Epic\n", host ? "the host" : "a guest", list.Nick.c_str());
	EpicRoom->Name = "Test room";
	EpicRoom->Password = password;
	return(true);
}


/// <summary>
/// Test only (SPAWN.INI [Benchmark] LanRoom= of a background run): goes through the local network
/// lobby without a screen, as a room's host or as a guest, until the room has written the launch
/// file that takes this one's place.
/// </summary>
/// <returns>bool; Is there a launch file to go on with? True at once when no such run was asked for.</returns>
bool Shell_LAN_Room_Run(void)
{
	if (!Spawner_Background()) return(true);
	CCFileClass file("SPAWN.INI");
	if (!file.Is_Available()) return(true);
	CCINIClass ini;
	ini.Load(file, false);
	file.Close();
	std::string const role = ini.Get_String("Benchmark", "LanRoom");
	bool const host = role == "host";
	if (!host && role != "join") return(true);

	std::string const password = ini.Get_String("Benchmark", "LanRoomPassword");
	std::string const map = ini.Get_String("Benchmark", "LanRoomMap");
	std::string const mode = ini.Get_String("Benchmark", "LanRoomMode");
	int const seats = std::clamp(ini.Get_Int("Benchmark", "LanRoomSeats", 2), 2, ROOM_MAX);
	std::vector<int> ports;
	for (std::string const & port : Split(ini.Get_String("Benchmark", "LanRoomPorts"), ',')) if (!port.empty()) ports.push_back(atoi(port.c_str()));

	// The match is tested as this file says, so these sections move into the room's.
	std::string tests;
	for (char const * section : {"Benchmark", "Soak"}) {
		tests += std::string("\n[") + section + "]\n";
		for (int index = 0; index < ini.Entry_Count(section); index++) {
			std::string const entry = ini.Get_Entry(section, index);
			if (entry.compare(0, 7, "LanRoom") != 0) tests += entry + "=" + ini.Get_String(section, entry.c_str()) + "\n";
		}
	}

	Prepare_Side_Roster();
	Session.Read_Scenario_Descriptions();
	Load_Settings();
	int const epic = ini.Get_Int("Benchmark", "LanRoomEpic", 0);
	std::string const group = ini.Get_String("Benchmark", "LanRoomGroup");
	if (epic > 0 && !(ini.Get_Int("Benchmark", "LanRoomLobby", 0) > 0 ? Lobby_Test_Room(host, seats, password)
		: group.empty() ? Link_Test_Room(host, epic, ini.Get_String("Benchmark", "LanRoomInvite")) : Group_Test_Room(host, seats, group))) {
		DebugString("[LANROOM] %s got no Epic link\n", role.c_str());
		return(false);
	}
	DebugString("[LANROOM] %s opens the lobby\n", role.c_str());
	{
		CnCNetClientClass client(true);
		client.Start(ini.Get_String("Settings", "Name", "Tester").c_str(), ports);
		DWORD const started = GetTickCount();
		DWORD acted = started;
		size_t told = 0;
		size_t room_told = 0;
		std::string why;
		while (client.Room != ROOM_LAUNCH && client.State != CNC_FAILED && !Spawner_Background_Quit() && !Spawner_Background_Wait_Expired(started)) {
			client.Process();
			Windows_Message_Handler();
			Sleep(10);
			for (; told < client.Log.size(); told++) DebugString("[LANROOM] lobby: %s\n", client.Log[told].Text.c_str());
			room_told = std::min(room_told, client.RoomLog.size());
			for (; room_told < client.RoomLog.size(); room_told++) DebugString("[LANROOM] room: %s\n", client.RoomLog[room_told].Text.c_str());
			if (client.State != CNC_ONLINE || GetTickCount() - acted < 500) continue;
			acted = GetTickCount();

			why.clear();
			int const me = client.My_Index();
			if (!client.EpicOver.empty()) break;
			if (client.Epic && client.Room == ROOM_NONE) continue;
			if (client.Room == ROOM_NONE && host) {
				client.Host_Room("Test room", seats, password);
			} else if (client.Room == ROOM_NONE) {
				for (auto const & entry : client.Games) {
					if (!client.Game_Joinable(entry.second, why)) continue;
					CnCNetGameType const game = entry.second;
					client.Join_Room(game, password);
					break;
				}
			} else if (client.Room == ROOM_IN && !host) {
				if (me >= 0 && !client.Players[me].Ready) client.Toggle_Ready();
			} else if (client.Room == ROOM_IN && !mode.empty() && _stricmp(GameModes::At(client.Mode).ID, mode.c_str()) != 0) {
				int index = GameModes::Count() - 1;
				while (index > 0 && _stricmp(GameModes::At(index).ID, mode.c_str()) != 0) index--;
				if (index == 0) {
					DebugString("[LANROOM] there is no mode %s\n", mode.c_str());
					return(false);
				}
				client.Set_Mode(index);
			} else if (client.Room == ROOM_IN) {
				int wanted = map.empty() ? client.MapIndex : -1;
				for (int index = 0; !map.empty() && index < Session.Scenarios.Count(); index++) {
					if (_stricmp(Session.Scenarios[index]->Get_Filename(), map.c_str()) == 0) wanted = index;
				}
				if (wanted < 0) {
					DebugString("[LANROOM] the room's list has no map %s\n", map.c_str());
					return(false);
				}
				if (wanted != client.MapIndex) {
					client.Set_Map(wanted);
				} else if (client.Human_Count() == seats && client.Can_Start(why)) {
					client.Begin_Start();
				}
			}
		}
		if (client.Room != ROOM_LAUNCH) {
			DebugString("[LANROOM] %s did not get to a match (room %d, %s) %s\n", role.c_str(), (int)client.Room, client.Status.c_str(), why.c_str());
			return(false);
		}
	}
	if (EpicRoom) {
		bool const carried = EpicRoom->Hand_Over(GetCurrentProcessId());
		Shell_Epic_Close();
		if (!carried) {
			DebugString("[LANROOM] the relay helper did not take the match\n");
			return(false);
		}
	}

	FILE * launch = fopen((Game_Directory() + "SPAWN.INI").c_str(), "a");
	if (launch == nullptr) return(false);
	fputs(tests.c_str(), launch);
	fclose(launch);
	PacketSeal::Take_Over();
	DebugString("[LANROOM] %s goes on to the match\n", role.c_str());
	return(true);
}


/// <summary>
/// The games at Epic. The list and the room the player goes into from it take turns, on one sign-in.
/// </summary>
/// <returns>Returns as Shell_Network_Lobby does; the match then goes with EpicRoom.</returns>
int Shell_Epic_Lobby(void)
{
	if (!Shell_Dialogs_Available()) return(-1);
	int result = 0;
	do {
		if (EpicLobby) EpicLobby->Leave();
		{
			CnCNetScreenClass list(true, true);
			result = list.Run();
		}
		if (result != SCREEN_ENTER) break;
		CnCNetScreenClass room(true);
		result = room.Run();
	} while (result == 0);
	if (result != 2) Shell_Epic_Close();
	return(result);
}


void Shell_Epic_Close(void)
{
	EpicRoom.reset();
	EpicLobby.reset();
}


int Shell_Epic_Room(void)
{
	return(EpicRoom ? Shell_Network_Lobby(true) : 0);
}


void Shell_CnCNet_Shoot(char const * folder)
{
	Shoot_CnCNet_Rooms(folder);
}


void Shell_CnCNet_Holo_Shoot(char const * folder, char const * scheme)
{
	Holo_Shoot_CnCNet_Pages(folder, scheme);
}


int Shell_CnCNet_Lobby(void)
{
	return(Shell_Network_Lobby(false));
}


std::string CnCNet_Profile_Nick(void)
{
	return(Make_Nick(Profiles.Name().c_str()));
}


CnCNetMenuStatusType CnCNet_Menu_Update(void)
{
	if (Spawner_Background() || Spawner_Is_Active() || Profiles.Name().empty()) return(CnCNetMenuStatusType{});
	Use_Menu_Profile();
	auto & client = MenuSession.Client;
	if (!Settings.StayConnected || (MenuSession.Automatic && !Settings.AutoConnect)) {
		client.reset();
		return(CnCNetMenuStatusType{});
	}

	ULONGLONG const now = GetTickCount64();
	if (!client) {
		if (!Settings.AutoConnect || MenuSession.Disconnected || now < MenuSession.RetryAt) return(CnCNetMenuStatusType{});
		client = std::make_unique<CnCNetClientClass>(false, true);
		client->Start(MenuSession.Profile.c_str());
		MenuSession.Automatic = true;
		MenuSession.Deadline = now + 45000;
	}

	client->Process();
	if (client->State != CNC_ONLINE) {
		if (client->State != CNC_FAILED && now < MenuSession.Deadline) return(CnCNetMenuStatusType{CnCNetMenuStatusType::CONNECTING});
		client.reset();
		MenuSession.RetryAt = now + 60000;
		return(CnCNetMenuStatusType{});
	}

	int count = 0;
	std::string why;
	for (auto const & entry : client->Games) {
		if (client->Game_Joinable(entry.second, why)) count++;
	}
	return(CnCNetMenuStatusType{CnCNetMenuStatusType::ONLINE, count});
}


void CnCNet_Menu_Close(void)
{
	MenuSession.Client.reset();
}


CnCNetSettingsType & CnCNet_Settings(void)
{
	static CnCNetSettingsType _settings;
	return(_settings);
}


void CnCNet_Load_Settings(void)
{
	Load_Settings();
}


static std::shared_ptr<TunnelJobType> RelaySurvey;


void CnCNet_Survey_Relays(void)
{
	Load_Settings();
	auto const job = std::make_shared<TunnelJobType>();
	RelaySurvey = job;
	std::thread([job, unofficial = Settings.PingUnofficial]() {
		auto const found = std::make_shared<TunnelJobType>();
		Tunnel_Survey(found, unofficial);
		// One reply can be slow by chance, so the relays that answered are asked twice more.
		std::vector<std::thread> pingers;
		for (TunnelType & tunnel : found->Tunnels) {
			if (tunnel.Ping < 0) continue;
			pingers.emplace_back([&tunnel]() {
				for (int count = 0; count < 2; count++) {
					int const ping = Ping_Address(tunnel.Address.c_str());
					if (ping >= 0) tunnel.Ping = std::min(tunnel.Ping, ping);
				}
			});
		}
		for (std::thread & pinger : pingers) pinger.join();
		std::lock_guard<std::mutex> lock(job->Lock);
		job->Tunnels = std::move(found->Tunnels);
		job->Done = true;
	}).detach();
}


bool CnCNet_Surveyed_Relays(std::vector<CnCNetRelayType> & relays)
{
	if (!RelaySurvey || !RelaySurvey->Done) return(false);
	std::lock_guard<std::mutex> lock(RelaySurvey->Lock);
	relays.clear();
	for (TunnelType const & tunnel : RelaySurvey->Tunnels) {
		if (tunnel.Ping >= 0 && tunnel.Version == Settings.RelayVersion) {
			relays.push_back({tunnel.Address, tunnel.Port, tunnel.Name, tunnel.Country, tunnel.Ping});
		}
	}
	return(true);
}


void CnCNet_Choose_Relay(CnCNetRelayType const & relay)
{
	Settings.Relay = relay.Address + ":" + std::to_string(relay.Port);
	Settings.RelayMode = 1;
	Save_Settings();
}


bool CnCNet_Is_Chosen_Relay(CnCNetRelayType const & relay)
{
	return(Settings.RelayMode == 1 && Settings.Relay == relay.Address + ":" + std::to_string(relay.Port));
}


void CnCNet_Save_Settings(void)
{
	Save_Settings();
}


bool CnCNetSettingsType::Is_Friend(std::string const & name) const
{
	for (std::string const & entry : Friends) {
		if (_stricmp(entry.c_str(), name.c_str()) == 0) return(true);
	}
	return(false);
}


bool CnCNetSettingsType::Shows_Game(std::string const & code) const
{
	return(std::find(ShownGames.begin(), ShownGames.end(), code) != ShownGames.end());
}


std::vector<CnCNetToggleType> const & CnCNet_Toggles(void)
{
	static std::vector<CnCNetToggleType> const _toggles = {
		{"Connect automatically", "Sign in when you open CnCNet, or on the main menu with Stay connected.", &CnCNetSettingsType::AutoConnect, true, false},
		{"Stay connected outside the lobby", "Show open games on the main menu. Your profile name stays visible on CnCNet.", &CnCNetSettingsType::StayConnected, true, false},
		{"Ping unofficial relay servers", "Measure the community's relays as well as CnCNet's own.", &CnCNetSettingsType::PingUnofficial, true, false},
		{"Write the game's folder to the registry", "Lets other games' CnCNet clients join this game's rooms.", &CnCNetSettingsType::WriteInstallPath, true, false},
		{"Show detailed status in Discord", "Share mode, map or mission, and time on your Discord profile.", &CnCNetSettingsType::DiscordStatus, true, false},
		{"Discord invites", "Invite friends to CnCNet or Private Play. Requires Discord status.", &CnCNetSettingsType::DiscordInvites, true, false},
		{"Show join and quit messages", "Say in the lobby chat when players come and go.", &CnCNetSettingsType::JoinQuitMessages, false, true},
		{"Sound when a game is hosted", "A chime when a new game appears in the list.", &CnCNetSettingsType::HostedSound, false, true},
		{"Only show games I can join", "Hide rooms from other versions and other games.", &CnCNetSettingsType::OnlyThisVersion, false, true},
		{"No pop-ups for private messages", "Private messages still go to the chat.", &CnCNetSettingsType::NoMessagePopups, false, true},
		{"Game invitations from friends only", "Ignore invitations from anyone not on your friends list.", &CnCNetSettingsType::FriendsOnlyInvites, false, true},
	};
	return(_toggles);
}


std::vector<CnCNetOtherGameType> const & CnCNet_Other_Games(void)
{
	static std::vector<CnCNetOtherGameType> const _games = {
		{"dta", "Dawn of the Tiberium Age", "#cncnet-dta-games"},
		{"ti", "Twisted Insurrection", "#cncnet-ti-games"},
		{"mo", "Mental Omega", "#cncnet-mo-games"},
		{"rr", "YR Red-Resurrection", "#redres-games"},
		{"re", "Rise of the East", "#rote-games"},
		{"cncr", "C&C: Reloaded", "#cncreloaded-games"},
		{"yr", "Yuri's Revenge", "#cncnet-yr-games"},
	};
	return(_games);
}


char const * CnCNet_Message_Rule(int rule)
{
	char const * const rules[CNCNET_MESSAGE_RULES] = {"Everyone", "Current channel", "Friends", "Nobody"};
	return(rules[std::clamp(rule, 0, CNCNET_MESSAGE_RULES - 1)]);
}


void CnCNet_Write_Install_Path(void)
{
	// The key is the owner's, not the test folder's.
	if (Spawner_Background()) return;
	std::string folder = Game_Directory();
	if (!folder.empty() && folder.back() == '\\') folder.pop_back();
	HKEY key = nullptr;
	if (RegCreateKeyExA(HKEY_CURRENT_USER, "SOFTWARE\\TiberianSun", 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) == ERROR_SUCCESS) {
		RegSetValueExA(key, "InstallPath", 0, REG_SZ, (BYTE const *)folder.c_str(), (DWORD)folder.size() + 1);
		RegCloseKey(key);
	}
}


int Shell_LAN_Lobby_Port(void)
{
	return(Settings.LanLobbyPort);
}


int Shell_LAN_Game_Port(void)
{
	return(Settings.LanGamePort);
}
