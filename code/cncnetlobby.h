/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// Pure state machine and IRC channel helpers for switching CnCNet chat lobbies.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>


namespace CnCNetLobbyLogic {

struct ChatLobbyInfoType
{
	char const * Name;
	char const * Channel;
};

int const CHAT_LOBBY_COUNT = 12;
int const GENERAL_LOBBY = 1;
uint32_t const JOIN_DEBOUNCE_MS = 450;
int const DEFAULT_THROTTLE_SECONDS = 15;
int const MIN_THROTTLE_SECONDS = 5;
int const MAX_THROTTLE_SECONDS = 120;

extern ChatLobbyInfoType const CHAT_LOBBIES[CHAT_LOBBY_COUNT];
extern char const * const CHAT_KEY;

enum LobbyJoinStateType {
	LOBBY_IDLE = 0,
	LOBBY_PENDING,		// Waiting for fast-cycling debounce or CNC_ONLINE before sending JOIN.
	LOBBY_JOINING,		// JOIN sent; waiting for server JOIN echo or error numeric.
	LOBBY_THROTTLED,	// Server sent 439 target-change throttle; waiting until RetryAt.
	LOBBY_JOINED,
	LOBBY_FAILED,
};

struct LobbySlotType
{
	LobbyJoinStateType State = LOBBY_IDLE;
	bool Wanted = false;
	bool Unread = false;
	uint32_t ReadyAt = 0;
	uint32_t RetryAt = 0;
	int WaitSeconds = 0;
	std::string FailureReason;
};

enum ErrorResultType {
	ERR_IGNORED = 0,
	ERR_THROTTLED,
	ERR_FAILED,
};

bool Same_Nick(std::string const & a, std::string const & b);
int Chat_Lobby_Index(std::string const & channel);
int Parse_Wait_Seconds(std::string const & text);

// The first line of a received message, keeping no control characters but those chat formatting uses.
std::string First_Line(std::string_view text);

// A text without control characters, fit to be one value in the launch file.
std::string Launch_Text(std::string_view text);

// Is this the channel of a room as this client names its own: "#cncnet-ts-game" and seven digits?
bool Is_Room_Channel(std::string_view channel);

// Who comes to a lobby's channels and what is said there. Of all received lines these are missed least.
bool Is_Passing_Line(std::string_view line);

class LobbyStateMachine
{
	public:
		explicit LobbyStateMachine(int initial_lobby = GENERAL_LOBBY);

		int Active(void) const {return(ActiveLobby);}
		void Set_Active(int index);
		LobbySlotType const & Slot(int index) const {return(Slots[index]);}
		LobbySlotType & Slot(int index) {return(Slots[index]);}

		bool Switch(int index, uint32_t now, uint32_t debounce_ms = JOIN_DEBOUNCE_MS);
		std::vector<int> Begin_Online_Join(void);
		std::vector<int> Poll_Due_Joins(bool online, uint32_t now);
		void Mark_Sending(int index);
		int On_Self_Join(std::string const & channel);
		int On_Self_Leave(std::string const & channel);
		ErrorResultType On_Error_Numeric(std::string const & command, std::string const & channel, std::string const & trailing, uint32_t now, int & out_lobby, int & out_wait_seconds);

		std::string Cycler_Suffix(bool online, uint32_t now) const;
		int Remaining_Wait_Seconds(int index, uint32_t now) const;
		int Unread_Count(void) const;

	private:
		int ActiveLobby;
		std::vector<LobbySlotType> Slots;
};

}
