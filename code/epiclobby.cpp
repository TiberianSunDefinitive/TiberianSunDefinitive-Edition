/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "epiclobby.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <utility>

namespace {

constexpr std::uint64_t SEARCH_PAUSE = 10000;
constexpr char NOT_OPENED[] = "Epic did not open the game. Try again.";
constexpr char NOT_LISTED[] = "That game is no longer open.";
constexpr char HOST_GONE[] = "The host has closed the game.";


// Takes the first word off a line.
std::string_view Next(std::string_view & line)
{
	std::string_view const word = line.substr(0, line.find(' '));
	line.remove_prefix(std::min(line.size(), word.size() + 1));
	return(word);
}


bool Is_Player(std::string_view id)
{
	return(id.size() == 32 && id.find_first_not_of("0123456789abcdef") == id.npos);
}


bool Valid_Region(std::string_view region)
{
	return(region == "NA" || region == "SA" || region == "EU" || region == "ME" || region == "AF" || region == "APAC");
}


bool Read_Byte(std::string_view digits, char & byte)
{
	unsigned value = 0;
	auto const end = digits.data() + digits.size();
	if (digits.size() != 2 || std::from_chars(digits.data(), end, value, 16).ptr != end) return(false);
	byte = static_cast<char>(value);
	return(true);
}


std::string Read_Name(std::string_view digits)
{
	std::string name;
	for (std::size_t at = 0; at < digits.size(); at += 2) {
		char byte = 0;
		if (!Read_Byte(digits.substr(at, 2), byte)) return(std::string());
		name += byte;
	}
	return(name);
}


std::string Escape(std::string_view text)
{
	std::string wire;
	for (char const byte : text) {
		if (byte >= ' ' && byte <= '~' && byte != '%') {
			wire += byte;
		} else {
			char code[4];
			std::snprintf(code, sizeof(code), "%%%02X", static_cast<unsigned char>(byte));
			wire += code;
		}
	}
	return(wire);
}


// Another player's text has no business with control characters. One that has them stays as it came.
std::string Unescape(std::string_view wire)
{
	std::string text;
	for (std::size_t at = 0; at < wire.size(); at++) {
		char byte = wire[at];
		if (byte == '%') {
			if (!Read_Byte(wire.substr(at + 1, 2), byte) || static_cast<unsigned char>(byte) < ' ') return(std::string(wire));
			at += 2;
		}
		text += byte;
	}
	return(text);
}

}


EpicLobbyClass::PhaseType EpicLobbyClass::Phase(void) const
{
	if (Error() != P2P::RelayError::NONE) return(PhaseType::FAILED);
	if (!Relay->Local_Id().empty()) return(PhaseType::READY);
	return(Browser ? PhaseType::BROWSER : PhaseType::STARTING);
}


void EpicLobbyClass::Tick(std::uint64_t now)
{
	Relay->Tick();
	bool const asked = Searching;
	std::string line;
	while (Relay->Hear(line)) Hear(line);
	if (asked && !Searching) NextSearch = now + SEARCH_PAUSE;
	if (Phase() == PhaseType::READY && !Playing && !Searching && now >= NextSearch) Searching = Relay->Tell("SEARCH");
}


void EpicLobbyClass::Hear(std::string_view line)
{
	std::string_view const verb = Next(line);
	if (verb == "SIGNIN") {
		Browser = true;
	} else if (verb == "ME") {
		if (std::string const name = Read_Name(line); !name.empty()) OwnName = name;
	} else if (verb == "REGION") {
		if (Valid_Region(line)) OwnRegion = line;
		else if (line == "-") OwnRegion.clear();
	} else if (verb == "GAME") {
		GameType game;
		game.Id = Next(line);
		game.Host = Next(line);
		std::string_view const members = Next(line);
		auto const end = members.data() + members.size();
		bool const counted = std::from_chars(members.data(), end, game.Members).ptr == end && game.Members > 0;
		game.Friend = Next(line) == "1";
		if (!counted || game.Id.empty() || !Is_Player(game.Host) || line.empty()) return;
		game.Text = Unescape(line);
		Coming.push_back(std::move(game));
	} else if (verb == "GAMEREGION") {
		std::string_view const id = Next(line);
		if (id.empty() || !Valid_Region(line)) return;
		for (auto it = Coming.rbegin(); it != Coming.rend(); ++it) {
			if (it->Id == id) {
				it->Region = line;
				break;
			}
		}
	} else if (verb == "LISTED" || verb == "UNLISTED") {
		Searching = false;
		Behind = verb == "UNLISTED";
		if (!Behind) {
			Listed = true;
			if (Coming != List) Changes++;
			List = std::move(Coming);
		}
		Coming.clear();
	}
	if (!Playing) return;

	if (verb == "REFUSED") {
		// Trying again does not help whoever the host has put out.
		bool const barred = line == "EOS_Lobby_NoPermission" || line == "EOS_Lobby_NotAllowed";
		Close(line == "EOS_Lobby_TooManyPlayers" ? "The game is full." : line == "EOS_NotFound" ? NOT_LISTED : barred ? "You cannot join this game." : NOT_OPENED);
	} else if (verb == "CLOSED") {
		Close(line == "KICKED" ? "The host removed you from the game." : line == "CLOSED" ? HOST_GONE : "Epic lost the connection to the game.");
	} else if (verb == "MEMBER" || verb == "NAME" || verb == "GONE") {
		std::string const id(Next(line));
		auto const member = std::find_if(InGame.begin(), InGame.end(), [&](MemberType const & entry) {return(entry.Id == id);});
		bool const known = member != InGame.end();
		if (verb == "MEMBER") {
			if (known || !Is_Player(id) || LanKeys::Key_ID(line).empty()) return;
			// Whoever comes second with a key has copied it and would hide its owner from later guests.
			bool const copied = id != Relay->Local_Id()
				&& (line == Key || std::any_of(InGame.begin(), InGame.end(), [&](MemberType const & entry) {return(entry.Key == line);}));
			InGame.push_back({id, std::string(line), std::string()});
			if (copied) Put_Out(id);
		} else if (known && verb == "NAME") {
			member->Name = Read_Name(line);
		} else if (known) {
			InGame.erase(member);
			if (id == HostId) Close(HOST_GONE);
		}
	}
}


// The first reason is the true one.
void EpicLobbyClass::Close(std::string_view why)
{
	if (WhyClosed.empty()) WhyClosed = why;
}


std::unique_ptr<EpicRoomClass> EpicLobbyClass::Open(std::string const & host)
{
	auto room = std::make_unique<LobbyRoomClass>(*this, Relay, host);
	Key = room->Keys.Key();
	HostId = host;
	Playing = true;
	if (!room->Is_Open()) Close(NOT_OPENED);
	return(room);
}


std::unique_ptr<EpicRoomClass> EpicLobbyClass::Host(int seats)
{
	Leave();
	auto room = Open(std::string());
	room->Seats = seats;
	return(room);
}


std::unique_ptr<EpicRoomClass> EpicLobbyClass::Join(std::string const & id)
{
	Leave();
	auto const game = std::find_if(List.begin(), List.end(), [&](GameType const & entry) {return(entry.Id == id);});
	if (game == List.end()) {
		Close(NOT_LISTED);
		return(nullptr);
	}
	auto room = Open(game->Host);
	if (WhyClosed.empty() && !Relay->Tell("JOIN " + id + " " + Key)) Close(NOT_OPENED);
	return(room);
}


void EpicLobbyClass::Leave(void)
{
	if (Playing) Relay->Leave_Room();
	Playing = Searching = false;
	NextSearch = 0;
	Told.clear();
	InGame.clear();
	WhyClosed.clear();
}


void EpicLobbyClass::Announce(int seats, std::string const & text)
{
	if (!Playing || !HostId.empty() || !WhyClosed.empty()) return;
	std::string const wire = Escape(text);
	if (wire.empty() || wire.size() > TEXT_MAX) return;
	// Epic lists no full game, so it lets in one more than there are seats.
	std::string const most = std::to_string(std::clamp(seats + 1, 2, static_cast<int>(GroupRoomClass::PLAYERS_MAX))) + " ";
	std::string const news = most + wire;
	if (news != Told && Relay->Tell(Told.empty() ? "HOST " + most + Key + " " + wire : "TELL " + news)) Told = news;
}


void EpicLobbyClass::Put_Out(std::string const & id)
{
	if (Playing && HostId.empty()) Relay->Tell("KICK " + id);
}


LobbyRoomClass::LobbyRoomClass(EpicLobbyClass & lobby, std::shared_ptr<P2P::RelayInterface> relay, std::string const & host) :
	GroupRoomClass(std::move(relay), [&lobby]() {
		MembersType members;
		for (auto const & member : lobby.Members()) members.push_back({member.Id, member.Key});
		return(members);
	}, host),
	Lobby(lobby)
{
}


// Epic's word on who is in the game comes first, so that the room follows it at once.
void LobbyRoomClass::Tick(void)
{
	using namespace std::chrono;
	Lobby.Tick(static_cast<std::uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count()));
	GroupRoomClass::Tick();
}


std::string LobbyRoomClass::Account(PlayerType const & player) const
{
	if (player.Id == Own.Id) return(Lobby.Own_Name());
	for (auto const & member : Lobby.Members()) if (member.Id == player.Id) return(member.Name);
	return(std::string());
}
