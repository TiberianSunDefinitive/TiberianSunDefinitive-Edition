/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

// What the XWIS lobby knows after the sign-in: channel list, the users of the joined channel, the
// chat, and a game start. It is fed one parsed line at a time. See xwisproto.h for how much of
// each line is established.

#pragma once

#include "xwisproto.h"

#include <deque>
#include <string>
#include <vector>


namespace Xwis {

struct ChannelEntryType
{
	std::string Name;
	int Users = 0;
	std::string Topic;
	bool Lobby = false;
};

struct UserEntryType
{
	std::string Nick;
	bool Owner = false;
};

struct ChatEntryType
{
	std::string From;
	std::string Text;
	bool Action = false;
	bool Private = false;
	bool Notice = false;
};

struct StartPlayerType
{
	std::string Nick;
	std::string Address;
};

// What GAMESTART hands over; a stand-in form (see Wire_Steps).
struct GameStartType
{
	int GameID = 0;
	std::string Channel;
	std::vector<StartPlayerType> Players;
};

bool Is_Lobby_Channel(std::string const & name);
bool Is_Dotted_Address(std::string const & text);

class LobbyModelType
{
	public:
		static size_t const CHAT_LIMIT = 300;

		// Bounds on what a server can make the model hold.
		static size_t const CHANNEL_LIMIT = 2000;
		static size_t const USER_LIMIT = 1000;

		void Reset(std::string const & self);
		void Apply(LineType const & line);

		std::string const & Self(void) const {return(Self_);}
		std::string const & Joined(void) const {return(Joined_);}
		bool Is_In_Game(void) const {return(!Joined_.empty() && !Is_Lobby_Channel(Joined_));}
		bool Listing(void) const {return(Listing_);}
		bool Is_Owner(void) const;
		std::vector<ChannelEntryType> const & Channels(void) const {return(Channels_);}
		std::vector<UserEntryType> const & Users(void) const {return(Users_);}
		std::deque<ChatEntryType> const & Chat(void) const {return(Chat_);}

		// The start message for the joined game channel, once it has arrived; cleared by the call.
		bool Take_Game_Start(GameStartType & start);

		void Begin_List(void);
		void Local_Say(std::string const & text, bool action);

	private:
		void Add_Chat(ChatEntryType const & entry);
		void Remove_User(std::string const & nick);

		std::string Self_;
		std::string Joined_;
		bool Listing_ = false;
		bool HaveStart = false;
		GameStartType Start;
		std::vector<ChannelEntryType> Channels_;
		std::vector<ChannelEntryType> Building;
		std::vector<UserEntryType> Users_;
		std::vector<UserEntryType> NamesBuilding;
		std::deque<ChatEntryType> Chat_;
};

// The stand-in start message: "GAMESTART <channel> <id> :nick=address,nick=address".
bool Parse_Game_Start(LineType const & line, GameStartType & start);

}
