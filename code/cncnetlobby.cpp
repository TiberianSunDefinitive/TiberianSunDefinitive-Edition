/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "cncnetlobby.h"

#include <algorithm>
#include <cctype>
#include <cstring>


namespace CnCNetLobbyLogic {

ChatLobbyInfoType const CHAT_LOBBIES[CHAT_LOBBY_COUNT] = {
	{"Tiberian Sun", "#cncnet-ts"},
	{"General CnCNet Chat", "#cncnet"},
	{"Tiberian Dawn", "#cncnet-td"},
	{"Red Alert", "#cncnet-ra"},
	{"Dune 2000", "#cncnet-d2k"},
	{"Yuri's Revenge", "#cncnet-yr"},
	{"Dawn of the Tiberium Age", "#cncnet-dta"},
	{"Twisted Insurrection", "#cncnet-ti"},
	{"Mental Omega", "#cncnet-mo"},
	{"YR Red-Resurrection", "#redres-lobby"},
	{"Rise of the East", "#riseoftheeast"},
	{"C&C: Reloaded", "#cncreloaded"},
};

char const * const CHAT_KEY = "ra1-derp";


static bool Tick_Reached(uint32_t now, uint32_t target)
{
	return(static_cast<int32_t>(now - target) >= 0);
}


static bool Is_Control(char ch)
{
	unsigned char const value = static_cast<unsigned char>(ch);
	return(value < 0x20 || value == 0x7F);
}


std::string First_Line(std::string_view text)
{
	std::string out;
	for (char ch : text) {
		if (ch == '\r' || ch == '\n') break;
		// CTCP and the mIRC formatting codes.
		if (!Is_Control(ch) || ch == 0x01 || ch == 0x02 || ch == 0x03 || ch == 0x0F || ch == 0x16 || ch == 0x1D || ch == 0x1F) {
			out.push_back(ch);
		}
	}
	return(out);
}


std::string Launch_Text(std::string_view text)
{
	std::string out;
	for (char ch : text) {
		if (!Is_Control(ch)) out.push_back(ch);
	}
	return(out);
}


bool Is_Room_Channel(std::string_view channel)
{
	std::string_view constexpr head = "#cncnet-ts-game";
	return(channel.size() == head.size() + 7 && channel.substr(0, head.size()) == head
		&& std::all_of(channel.begin() + head.size(), channel.end(), [](char ch) {return(ch >= '0' && ch <= '9');}));
}


bool Is_Passing_Line(std::string_view line)
{
	std::size_t const command = line.find(' ');
	std::size_t const target = command == std::string_view::npos ? command : line.find(' ', command + 1);
	if (target == std::string_view::npos || line[0] != ':') return(false);
	std::string_view const word = line.substr(command + 1, target - command - 1);
	std::string_view channel = line.substr(target + 1);
	channel = channel.substr(0, channel.find(' '));
	if (channel.substr(0, 1) == ":") channel.remove_prefix(1);
	return((word == "JOIN" || word == "PRIVMSG" || word == "NOTICE") && channel.substr(0, 1) == "#" && !Is_Room_Channel(channel));
}


bool Same_Nick(std::string const & a, std::string const & b)
{
	return(!a.empty() && _stricmp(a.c_str(), b.c_str()) == 0);
}


int Chat_Lobby_Index(std::string const & channel)
{
	for (int index = 0; index < CHAT_LOBBY_COUNT; index++) {
		if (_stricmp(channel.c_str(), CHAT_LOBBIES[index].Channel) == 0) {
			return(index);
		}
	}
	return(-1);
}


int Parse_Wait_Seconds(std::string const & text)
{
	for (size_t at = 0; at < text.size(); at++) {
		if (!std::isdigit(static_cast<unsigned char>(text[at]))) continue;
		int value = 0;
		while (at < text.size() && std::isdigit(static_cast<unsigned char>(text[at]))) {
			value = std::min(10000, value * 10 + (text[at] - '0'));
			at++;
		}
		if (value > 0) {
			return(std::clamp(value, MIN_THROTTLE_SECONDS, MAX_THROTTLE_SECONDS));
		}
	}
	return(DEFAULT_THROTTLE_SECONDS);
}


LobbyStateMachine::LobbyStateMachine(int initial_lobby) :
	ActiveLobby(initial_lobby >= 0 && initial_lobby < CHAT_LOBBY_COUNT ? initial_lobby : GENERAL_LOBBY),
	Slots(CHAT_LOBBY_COUNT)
{
	Slots[0].Wanted = true;
	Slots[ActiveLobby].Wanted = true;
}


void LobbyStateMachine::Set_Active(int index)
{
	if (index < 0 || index >= CHAT_LOBBY_COUNT) return;
	ActiveLobby = index;
	Slots[ActiveLobby].Wanted = true;
}


bool LobbyStateMachine::Switch(int index, uint32_t now, uint32_t debounce_ms)
{
	if (index < 0 || index >= CHAT_LOBBY_COUNT || index == ActiveLobby) {
		return(false);
	}

	// Cancel any channel the user clicked straight past before its debounce elapsed.
	for (int other = 1; other < CHAT_LOBBY_COUNT; other++) {
		if (other != index && Slots[other].State == LOBBY_PENDING) {
			Slots[other].State = LOBBY_IDLE;
			Slots[other].Wanted = false;
		}
	}

	ActiveLobby = index;
	LobbySlotType & slot = Slots[ActiveLobby];
	slot.Unread = false;

	if (slot.State == LOBBY_IDLE || slot.State == LOBBY_FAILED) {
		slot.State = LOBBY_PENDING;
		slot.Wanted = true;
		slot.ReadyAt = now + debounce_ms;
		slot.FailureReason.clear();
	} else if (slot.State == LOBBY_PENDING) {
		slot.ReadyAt = now + debounce_ms;
		slot.Wanted = true;
	}
	return(true);
}


std::vector<int> LobbyStateMachine::Begin_Online_Join(void)
{
	std::vector<int> due;
	Slots[0].State = LOBBY_JOINING;
	Slots[0].Wanted = true;
	Slots[0].FailureReason.clear();
	due.push_back(0);

	if (ActiveLobby > 0 && Slots[ActiveLobby].State != LOBBY_JOINED) {
		Slots[ActiveLobby].State = LOBBY_JOINING;
		Slots[ActiveLobby].Wanted = true;
		Slots[ActiveLobby].FailureReason.clear();
		due.push_back(ActiveLobby);
	}
	return(due);
}


std::vector<int> LobbyStateMachine::Poll_Due_Joins(bool online, uint32_t now)
{
	std::vector<int> due;
	for (int index = 0; index < CHAT_LOBBY_COUNT; index++) {
		LobbySlotType & slot = Slots[index];
		// The game's own lobby is what brings the connection online, so its retry cannot wait for it.
		if (!online && !(index == 0 && slot.State == LOBBY_THROTTLED)) continue;
		if (slot.State == LOBBY_PENDING && Tick_Reached(now, slot.ReadyAt)) {
			slot.State = LOBBY_JOINING;
			slot.Wanted = true;
			slot.FailureReason.clear();
			due.push_back(index);
		} else if (slot.State == LOBBY_THROTTLED && Tick_Reached(now, slot.RetryAt)) {
			if (index == ActiveLobby || index == 0) {
				slot.State = LOBBY_JOINING;
				slot.Wanted = true;
				due.push_back(index);
			} else {
				// Leave throttled retries for lobbies the user already moved away from.
				slot.State = LOBBY_IDLE;
				slot.Wanted = false;
			}
		}
	}
	return(due);
}


void LobbyStateMachine::Mark_Sending(int index)
{
	if (index < 0 || index >= CHAT_LOBBY_COUNT) return;
	if (Slots[index].State != LOBBY_JOINED) {
		Slots[index].State = LOBBY_JOINING;
		Slots[index].Wanted = true;
		Slots[index].FailureReason.clear();
	}
}


int LobbyStateMachine::On_Self_Join(std::string const & channel)
{
	int const lobby = Chat_Lobby_Index(channel);
	if (lobby < 0) return(-1);
	Slots[lobby].State = LOBBY_JOINED;
	Slots[lobby].Wanted = true;
	Slots[lobby].FailureReason.clear();
	return(lobby);
}


int LobbyStateMachine::On_Self_Leave(std::string const & channel)
{
	int const lobby = Chat_Lobby_Index(channel);
	if (lobby < 0) return(-1);
	Slots[lobby].State = LOBBY_IDLE;
	Slots[lobby].Wanted = (lobby == 0);
	return(lobby);
}


ErrorResultType LobbyStateMachine::On_Error_Numeric(
	std::string const & command,
	std::string const & channel,
	std::string const & trailing,
	uint32_t now,
	int & out_lobby,
	int & out_wait_seconds)
{
	out_lobby = Chat_Lobby_Index(channel);
	out_wait_seconds = 0;
	if (out_lobby < 0) {
		return(ERR_IGNORED);
	}

	LobbySlotType & slot = Slots[out_lobby];
	// A joined channel gets no JOIN echo on a retry, so an error for it must not unsettle it.
	if (slot.State == LOBBY_JOINED) {
		return(ERR_IGNORED);
	}
	if (command == "439") {
		out_wait_seconds = Parse_Wait_Seconds(trailing);
		slot.State = LOBBY_THROTTLED;
		slot.WaitSeconds = out_wait_seconds;
		slot.RetryAt = now + static_cast<uint32_t>(out_wait_seconds) * 1000u;
		slot.FailureReason = trailing.empty() ? std::string("Target change too fast") : trailing;
		return(ERR_THROTTLED);
	}

	if (command == "403" || command == "405" || command == "437"
		|| command == "471" || command == "473" || command == "474" || command == "475"
		|| command == "476" || command == "477" || command == "479" || command == "480") {
		slot.State = LOBBY_FAILED;
		slot.Wanted = (out_lobby == 0);
		slot.FailureReason = trailing.empty() ? command : trailing;
		return(ERR_FAILED);
	}

	return(ERR_IGNORED);
}


int LobbyStateMachine::Remaining_Wait_Seconds(int index, uint32_t now) const
{
	if (index < 0 || index >= CHAT_LOBBY_COUNT) return(0);
	LobbySlotType const & slot = Slots[index];
	if (slot.State != LOBBY_THROTTLED) return(0);
	if (Tick_Reached(now, slot.RetryAt)) return(0);
	uint32_t const remaining_ms = slot.RetryAt - now;
	return(static_cast<int>((remaining_ms + 999u) / 1000u));
}


std::string LobbyStateMachine::Cycler_Suffix(bool online, uint32_t now) const
{
	if (!online) return(std::string());
	LobbySlotType const & slot = Slots[ActiveLobby];
	switch (slot.State) {
		case LOBBY_PENDING:
		case LOBBY_JOINING:
			return("JOINING");
		case LOBBY_THROTTLED: {
			int const wait = Remaining_Wait_Seconds(ActiveLobby, now);
			return(wait > 0 ? "WAITING " + std::to_string(wait) + "S" : std::string("JOINING"));
		}
		case LOBBY_FAILED:
			return("CANNOT JOIN");
		default:
			return(std::string());
	}
}


int LobbyStateMachine::Unread_Count(void) const
{
	int count = 0;
	for (LobbySlotType const & slot : Slots) {
		if (slot.Unread) count++;
	}
	return(count);
}

}
