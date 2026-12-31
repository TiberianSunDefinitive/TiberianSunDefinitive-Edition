/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "epicroom.h"

#include <cstdio>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <utility>

namespace {

using MembersType = GroupRoomClass::MembersType;


void Check(bool pass, char const * test)
{
	if (!pass) {
		std::fprintf(stderr, "FAILED %s\n", test);
		std::exit(1);
	}
}


// What the helper has been told.
struct HelperType
{
	std::string Local;
	std::string Host;
	std::string Socket;
	std::map<std::string, std::pair<std::uint32_t, std::uint32_t>> Players;
	std::set<std::string> Reached;
	int Added = 0;
	P2P::RelayError Error = P2P::RelayError::NONE;
};


class RelayClass final : public P2P::RelayInterface
{
	public:
		explicit RelayClass(HelperType & helper) : Helper(helper) {}

		void Tick(void) override {}
		P2P::RelayError Error(void) const override {return(Helper.Error);}
		std::string_view Local_Id(void) const override {return(Helper.Local);}
		bool Pair(std::string_view, std::string_view) override {return(false);}
		bool Connected(void) const override {return(false);}
		bool Send(P2P::ViewType) override {return(false);}
		bool Receive(P2P::BytesType &) override {return(false);}
		bool Open_Bridge(void) override {return(false);}
		int Bridge_Port(void) const override {return(Helper.Host.empty() ? 0 : 4321);}
		bool Hand_Over(unsigned long) override {return(true);}

		bool Open_Room(std::string_view host, std::string_view socket) override
		{
			Check(Helper.Host.empty(), "one room");
			Helper.Host = host;
			Helper.Socket = socket;
			return(true);
		}

		bool Add_Player(std::string_view id, std::uint32_t lobby, std::uint32_t match) override
		{
			Helper.Added++;
			Check(id != Helper.Local && lobby && match && lobby != match, "two numbers for each other player");
			return(Helper.Players.emplace(id, std::pair(lobby, match)).second);
		}

		bool Drop_Player(std::string_view id) override {return(Helper.Players.erase(std::string(id)) > 0);}
		bool Reaches(std::string_view id) const override {return(Helper.Reached.contains(std::string(id)));}

	private:
		HelperType & Helper;
};


std::string Id(int number)
{
	char text[40];
	std::snprintf(text, sizeof(text), "%032x", number);
	return(text);
}


struct SeatType
{
	SeatType(int number, MembersType const & group, std::string const & host) :
		Room(std::make_unique<RelayClass>(Helper), [&group]() {return(group);}, host)
	{
		Helper.Local = Id(number);
	}

	HelperType Helper;
	GroupRoomClass Room;
};


void Test_Group(void)
{
	MembersType group;
	SeatType host(1, group, "");
	SeatType guest(2, group, Id(1));
	SeatType third(3, group, Id(1));
	Check(host.Room.Host && !guest.Room.Host && host.Room.Is_Open() && host.Room.Port() == 0, "before anybody is there");
	guest.Room.Tick();
	Check(guest.Helper.Host.empty() && guest.Room.Is_Open(), "a guest waits for the host's key");

	group = {{Id(1), host.Room.Keys.Key()}, {Id(2), guest.Room.Keys.Key()}, {Id(3), third.Room.Keys.Key()}};
	for (SeatType * seat : {&host, &guest, &third}) seat->Room.Tick();
	Check(host.Helper.Host == Id(1) && guest.Helper.Host == Id(1) && !host.Helper.Socket.empty()
		&& host.Helper.Socket == guest.Helper.Socket && host.Helper.Socket == third.Helper.Socket, "one room on Epic's side");
	Check(host.Helper.Players.size() == 2 && host.Helper.Players[Id(3)] == guest.Helper.Players[Id(3)]
		&& host.Helper.Players[Id(2)] == third.Helper.Players[Id(2)] && host.Helper.Players[Id(2)].first == guest.Room.Own_Lobby(),
		"everybody has the same numbers for a player");
	Check(guest.Room.HostKeyID == host.Room.Keys.ID() && host.Room.HostKeyID == host.Room.Keys.ID(), "whose room it is");
	auto const * const seated = guest.Room.By_Key(third.Room.Keys.ID());
	Check(seated && seated == guest.Room.By_Lobby(third.Room.Own_Lobby()) && seated->Match == host.Helper.Players[Id(3)].second, "a player by key and by number");
	Check(guest.Room.By_Key(guest.Room.Keys.ID())->Lobby == guest.Room.Own_Lobby() && !guest.Room.By_Key("") && !guest.Room.By_Lobby(0), "and this one too");

	int const revision = host.Room.Revision();
	host.Room.Tick();
	Check(host.Room.Revision() == revision && host.Helper.Added == 2, "nothing is said twice");
	host.Helper.Reached = {Id(2), Id(9)};
	Check(host.Room.Reached() == 1, "who is reached");

	// The third leaves and comes back with the key of a new lobby.
	SeatType again(3, group, Id(1));
	group.pop_back();
	host.Room.Tick();
	Check(host.Helper.Players.size() == 1 && host.Room.Others().size() == 1 && !host.Room.By_Key(third.Room.Keys.ID()), "a player leaves");
	group.push_back({Id(3), again.Room.Keys.Key()});
	host.Room.Tick();
	group.back().Key = third.Room.Keys.Key();
	host.Room.Tick();
	Check(host.Helper.Added == 4 && host.Helper.Players.size() == 2 && host.Room.By_Key(third.Room.Keys.ID()), "a player with another key");

	Check(host.Room.Revision() > revision, "changes are counted");
	group.erase(group.begin());
	guest.Room.Tick();
	Check(!guest.Room.Is_Open(), "without its host the room is over");
	third.Helper.Error = P2P::RelayError::LOST;
	Check(!third.Room.Is_Open(), "and without the relay");
}


void Test_Full(void)
{
	MembersType group;
	SeatType host(1, group, "");
	std::map<int, std::unique_ptr<LanKeys::KeyPairClass>> keys;
	group.push_back({Id(1), host.Room.Keys.Key()});
	for (int number = 2; number <= 18; ++number) {
		auto & key = keys[number] = std::make_unique<LanKeys::KeyPairClass>();
		Check(key->Create(), "keys");
		group.push_back({Id(number), key->Key()});
	}
	group[4].Key = group[3].Key;
	host.Room.Tick();
	Check(host.Room.Others().size() == 15 && host.Helper.Players.size() == 15 && !host.Helper.Players.contains(Id(5)), "fifteen others, each with a key of his own");
}

}


int main(void)
{
	Test_Group();
	Test_Full();
	std::puts("epicroom passed");
	return(0);
}
