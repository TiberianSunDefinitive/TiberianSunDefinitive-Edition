/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "epicroom.h"

#include <algorithm>
#include <charconv>
#include <utility>

EpicRoomClass::PlayerType const * EpicRoomClass::By_Key(std::string const & id) const
{
	if (id.empty()) return(nullptr);
	if (Own.KeyID == id) return(&Own);
	auto const found = std::find_if(Players.begin(), Players.end(), [&](PlayerType const & player) {return(player.KeyID == id);});
	return(found != Players.end() ? &*found : nullptr);
}


EpicRoomClass::PlayerType const * EpicRoomClass::By_Lobby(std::uint32_t lobby) const
{
	if (lobby == 0) return(nullptr);
	if (Own.Lobby == lobby) return(&Own);
	auto const found = std::find_if(Players.begin(), Players.end(), [&](PlayerType const & player) {return(player.Lobby == lobby);});
	return(found != Players.end() ? &*found : nullptr);
}


FriendRoomClass::FriendRoomClass(bool host)
{
	Host = host;
	Friends = true;
	Own.Lobby = host ? 1 : 2;
	Own.Match = host ? 3 : 4;
	Everyone = host ? 2 : 1;
}


void FriendRoomClass::Take(std::unique_ptr<P2P::PrivateLinkClass> link)
{
	Link = std::move(link);
	Own.KeyID = Keys.ID();
	std::string const & key = Link->Room_Key();
	Players = {{std::string(), key, LanKeys::Key_ID(key), Everyone, Host ? 4u : 3u}};
	HostKeyID = Host ? Own.KeyID : Players.front().KeyID;
	Changes++;
}


GroupRoomClass::GroupRoomClass(std::shared_ptr<P2P::RelayInterface> relay, std::function<MembersType(void)> members, std::string const & host) :
	Relay(std::move(relay)),
	Members(std::move(members)),
	HostId(host)
{
	Host = host.empty();
	Everyone = 0xffffffff;
	Over = !Keys.Create();
	Own.KeyID = Keys.ID();
}


// Everybody works out the same two numbers for a player, different ones in every room.
void GroupRoomClass::Number(PlayerType & player) const
{
	std::string const digest = LanKeys::Text_Digest(HostKeyID + player.Id);
	std::uint32_t number = 0;
	if (digest.size() >= 8) std::from_chars(digest.data(), digest.data() + 8, number, 16);
	player.Lobby = (number & 0x3ffffffe) | 0x40000000;
	player.Match = player.Lobby | 1;
}


// The room's name on Epic's side comes from the host's key, so a guest waits for that.
void GroupRoomClass::Enter(void)
{
	Own.Id = Local_Id();
	if (Own.Id.empty()) return;
	if (Host) {
		HostId = Own.Id;
		HostKeyID = Own.KeyID;
	} else {
		for (MemberType const & member : Members()) if (member.Id == HostId) HostKeyID = LanKeys::Key_ID(member.Key);
		if (HostKeyID.empty()) return;
	}
	Number(Own);
	Entered = true;
	Over = !Relay->Open_Room(HostId, HostKeyID);
}


void GroupRoomClass::Follow(void)
{
	MembersType const members = Members();
	if (members == Known) return;
	Known = members;
	Changes++;
	std::erase_if(Players, [&](PlayerType const & player) {
		bool const stays = std::find(members.begin(), members.end(), MemberType{player.Id, player.Key}) != members.end();
		if (!stays) Relay->Drop_Player(player.Id);
		return(!stays);
	});
	for (MemberType const & member : members) {
		if (member.Id == Own.Id || Players.size() + 1 >= PLAYERS_MAX) continue;
		PlayerType player{member.Id, member.Key, LanKeys::Key_ID(member.Key)};
		Number(player);
		if (player.KeyID.empty() || By_Key(player.KeyID) || By_Lobby(player.Lobby)) continue;
		if (Relay->Add_Player(player.Id, player.Lobby, player.Match)) Players.push_back(player);
	}
	if (!Host && !By_Key(HostKeyID)) Over = true;
}


void GroupRoomClass::Tick(void)
{
	Relay->Tick();
	if (!Is_Open()) return;
	if (!Entered) Enter();
	if (Entered && !Over) Follow();
}


int GroupRoomClass::Reached(void) const
{
	return((int)std::count_if(Players.begin(), Players.end(), [this](PlayerType const & player) {return(Relay->Reaches(player.Id));}));
}
