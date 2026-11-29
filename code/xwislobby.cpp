/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "xwislobby.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>


namespace Xwis {

bool Is_Lobby_Channel(std::string const & name)
{
	size_t skip = !name.empty() && name[0] == '#' ? 1 : 0;
	return(name.compare(skip, std::strlen(LOBBY_PREFIX), LOBBY_PREFIX) == 0);
}


bool Is_Dotted_Address(std::string const & text)
{
	int parts = 0;
	size_t at = 0;
	while (at <= text.size()) {
		size_t end = text.find('.', at);
		if (end == std::string::npos) end = text.size();
		std::string part = text.substr(at, end - at);
		if (part.empty() || part.size() > 3) return(false);
		for (char c : part) if (c < '0' || c > '9') return(false);
		if (std::atoi(part.c_str()) > 255) return(false);
		parts++;
		at = end + 1;
	}
	return(parts == 4);
}


void LobbyModelType::Reset(std::string const & self)
{
	*this = LobbyModelType();
	Self_ = self;
}


void LobbyModelType::Begin_List(void)
{
	Building.clear();
	Listing_ = true;
}


void LobbyModelType::Add_Chat(ChatEntryType const & entry)
{
	Chat_.push_back(entry);
	while (Chat_.size() > CHAT_LIMIT) Chat_.pop_front();
}


void LobbyModelType::Local_Say(std::string const & text, bool action)
{
	ChatEntryType entry;
	entry.From = Self_;
	entry.Text = text;
	entry.Action = action;
	Add_Chat(entry);
}


void LobbyModelType::Remove_User(std::string const & nick)
{
	Users_.erase(std::remove_if(Users_.begin(), Users_.end(), [&](UserEntryType const & user) {return(Same_Nick(user.Nick, nick));}), Users_.end());
}


bool LobbyModelType::Is_Owner(void) const
{
	for (UserEntryType const & user : Users_) if (Same_Nick(user.Nick, Self_)) return(user.Owner);
	return(false);
}


bool LobbyModelType::Take_Game_Start(GameStartType & start)
{
	if (!HaveStart) return(false);
	start = Start;
	HaveStart = false;
	return(true);
}


bool Parse_Game_Start(LineType const & line, GameStartType & start)
{
	if (line.Command != "GAMESTART" || line.Params.size() < 3) return(false);
	start = GameStartType();
	start.Channel = line.Params[0];
	start.GameID = std::atoi(line.Params[1].c_str());
	std::string const & list = line.Params[2];
	size_t at = 0;
	while (at < list.size()) {
		size_t end = list.find(',', at);
		if (end == std::string::npos) end = list.size();
		std::string item = list.substr(at, end - at);
		size_t eq = item.find('=');
		if (eq == std::string::npos) return(false);
		StartPlayerType player;
		player.Nick = item.substr(0, eq);
		player.Address = item.substr(eq + 1);
		if (!Is_Valid_Nick(player.Nick) || !Is_Dotted_Address(player.Address)) return(false);
		start.Players.push_back(player);
		at = end + 1;
	}
	return(start.Players.size() >= 2);
}


void LobbyModelType::Apply(LineType const & line)
{
	std::string const & cmd = line.Command;
	auto param = [&](size_t index) -> std::string {return(index < line.Params.size() ? line.Params[index] : std::string());};

	if (cmd == "322") {
		ChannelEntryType entry;
		entry.Name = param(1);
		entry.Users = std::atoi(param(2).c_str());
		entry.Topic = param(3);
		entry.Lobby = Is_Lobby_Channel(entry.Name);
		if (!entry.Name.empty() && Building.size() < CHANNEL_LIMIT) Building.push_back(entry);
	} else if (cmd == "323") {
		Channels_ = Building;
		Building.clear();
		Listing_ = false;
	} else if (cmd == "353") {
		for (size_t at = 0, text_size = param(3).size(); at < text_size;) {
			size_t end = param(3).find(' ', at);
			if (end == std::string::npos) end = text_size;
			std::string name = param(3).substr(at, end - at);
			at = end + 1;
			UserEntryType user;
			while (!name.empty() && (name[0] == '@' || name[0] == '+')) {
				if (name[0] == '@') user.Owner = true;
				name.erase(0, 1);
			}
			user.Nick = name;
			if (!user.Nick.empty() && NamesBuilding.size() < USER_LIMIT) NamesBuilding.push_back(user);
		}
	} else if (cmd == "366") {
		Users_ = NamesBuilding;
		NamesBuilding.clear();
	} else if (cmd == "JOIN") {
		std::string nick = Prefix_Nick(line.Prefix);
		if (Same_Nick(nick, Self_)) {
			Joined_ = param(0);
			Users_.clear();
			NamesBuilding.clear();
		} else if (param(0) == Joined_) {
			Remove_User(nick);
			UserEntryType user;
			user.Nick = nick;
			if (Users_.size() < USER_LIMIT) Users_.push_back(user);
		}
	} else if (cmd == "PART") {
		std::string nick = Prefix_Nick(line.Prefix);
		if (Same_Nick(nick, Self_)) {
			if (param(0) == Joined_) {
				Joined_.clear();
				Users_.clear();
			}
		} else if (param(0) == Joined_) {
			Remove_User(nick);
		}
	} else if (cmd == "QUIT") {
		Remove_User(Prefix_Nick(line.Prefix));
	} else if (cmd == "PRIVMSG" || cmd == "NOTICE") {
		ChatEntryType entry;
		entry.From = Prefix_Nick(line.Prefix);
		entry.Text = param(1);
		entry.Notice = cmd == "NOTICE";
		entry.Private = Same_Nick(param(0), Self_);
		if (entry.Text.size() > 8 && entry.Text.compare(0, 8, "\x01" "ACTION ") == 0) {
			entry.Action = true;
			entry.Text = entry.Text.substr(8);
			if (!entry.Text.empty() && entry.Text.back() == '\x01') entry.Text.pop_back();
		}
		if (!entry.Text.empty()) Add_Chat(entry);
	} else if (cmd == "GAMESTART") {
		GameStartType parsed;
		if (Parse_Game_Start(line, parsed) && Is_In_Game() && parsed.Channel == Joined_) {
			Start = parsed;
			HaveStart = true;
		}
	}
}

}
