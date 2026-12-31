/*******************************************************************************
 *                                O P E N  T S
 *******************************************************************************
 * SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 OpenTS contributors
 *
 * See LICENSE.md for applicable additional terms and warranty disclaimers.
 ******************************************************************************/

#include "privateplay.h"
#include "relaycompare.h"

#include "p2pinvite.h"
#include "p2pservers.h"
#include "discordjoin.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <set>
#include <utility>

using namespace P2P;

namespace {

int Failures = 0;
constexpr LinkSetupType SETUP{42, 123, true};


bool Check(bool value, char const * what)
{
	if (!value) {
		std::printf("FAILED  %s\n", what);
		Failures++;
	}
	return(value);
}


// Repeat signed events on a local bus. The real carrier must still check subscriptions and signatures.
class NotesClass final : public WebSocketInterface
{
	public:
		using BusType = std::set<NotesClass *>;

		explicit NotesClass(BusType & bus) : Bus(bus) {Bus.insert(this);}
		~NotesClass(void) override {Bus.erase(this);}

		StateType State(void) override {return(StateType::OPEN);}
		std::int64_t Server_Seconds(void) const override {return(1766390400);}

		bool Send(std::string text) override
		{
			if (text.starts_with("[\"REQ\",\"")) {
				Name = text.substr(8, text.find('"', 8) - 8);
				Queue.push_back("[\"EOSE\",\"" + Name + "\"]");
			} else if (text.starts_with("[\"EVENT\",")) {
				for (auto listener : Bus) {
					if (!listener->Name.empty()) {
						listener->Queue.push_back(text.substr(0, 9) + "\"" + listener->Name + "\"," + text.substr(9));
					}
				}
			}
			return(true);
		}

		bool Receive(std::string & text) override
		{
			if (Queue.empty()) return(false);
			text = std::move(Queue.front());
			Queue.pop_front();
			return(true);
		}

	private:
		BusType & Bus;
		std::string Name;
		std::deque<std::string> Queue;
};


struct Endpoint
{
	std::string Id;
	std::string Selected;
	std::string Socket;
	RelayError Error = RelayError::NONE;
	bool Relayed = false;
	bool Silent = false;
	int Lose = 0;			// Every so many packets one goes missing.
	int Port = 0;
	bool Bridged = false;
	unsigned long Match = 0;
	int Attempts = 0;
	int Sent = 0;
	std::deque<BytesType> Queue;
};


class RelayClass final : public RelayInterface
{
	public:
		RelayClass(Endpoint & us, Endpoint & other) : Us(us), Other(other) {}

		void Tick(void) override {}
		RelayError Error(void) const override {return(Us.Error);}
		std::string_view Local_Id(void) const override {return(Us.Id);}
		bool Connected(void) const override {return(Us.Relayed);}

		bool Pair(std::string_view peer, std::string_view socket) override
		{
			Us.Selected = peer;
			Us.Socket = socket;
			return(++Us.Attempts == 1);
		}

		bool Send(ViewType bytes) override
		{
			if (!Connected() || Us.Selected != Other.Id || Us.Socket != Other.Socket) return(false);
			Us.Sent++;
			if (!Us.Silent && !(Us.Lose && Us.Sent % Us.Lose != 0)) Other.Queue.emplace_back(bytes.begin(), bytes.end());
			return(true);
		}

		bool Receive(BytesType & data) override
		{
			if (Us.Queue.empty()) return(false);
			data = std::move(Us.Queue.front());
			Us.Queue.pop_front();
			return(true);
		}

		bool Open_Room(std::string_view, std::string_view) override {return(false);}
		bool Add_Player(std::string_view, std::uint32_t, std::uint32_t) override {return(false);}
		bool Drop_Player(std::string_view) override {return(false);}
		bool Reaches(std::string_view) const override {return(false);}

		bool Open_Bridge(void) override
		{
			Check(!Us.Bridged, "one bridge");
			return(Us.Bridged = true);
		}

		int Bridge_Port(void) const override {return(Us.Bridged ? Us.Port : 0);}

		bool Hand_Over(unsigned long process) override
		{
			Us.Match = process;
			return(true);
		}

	private:
		Endpoint & Us;
		Endpoint & Other;
};


struct PairType
{
	NotesClass::BusType Bus;
	TimeType Now = 100;
	Endpoint Players[2];
	int Starts = 0;
	PrivateLinkClass Host{SETUP, Services(0)};
	PrivateLinkClass Guest{SETUP, Services(1)};

	PairType(void)
	{
		Players[0].Id.assign(32, '1');
		Players[1].Id.assign(32, '2');
	}

	PrivateServicesType Services(int index)
	{
		return {
			[this, index]() {
				Starts++;
				return(std::make_unique<RelayClass>(Players[index], Players[1 - index]));
			},
			[this](std::string const & url) {
				Check(std::ranges::any_of(Note_Server_List(), [&](auto const & server) {return(server.Url == url);}), "known servers only");
				return(std::make_unique<NotesClass>(Bus));
			},
			[this]() {return(Now);}
		};
	}

	void Advance(TimeType duration)
	{
		for (TimeType end = Now + duration; Now < end; Now += 50) {
			Host.Tick();
			Guest.Tick();
		}
	}

	bool Request(void)
	{
		Check(Host.Host() && !Host.Accept(), "no premature approval");
		Advance(1000);
		if (!Check(Host.Phase() == PrivatePhase::WAITING, "host ready")) return(false);
		auto code = Host.Invite();
		Check(code.starts_with("TSJ1E-") && !Parse_Invite(code), "direct parser refuses the private code");
		Check(!PrivateLinkClass::Valid_Invite(code, {41, 123}) && !PrivateLinkClass::Valid_Invite(code, {42, 124}), "version and rules checked");
		auto const party = DiscordJoin::Private_Party(code, SETUP.Build, SETUP.Rules);
		Check(DiscordJoin::Party_Json(party).find(code) != std::string::npos, "host can publish the waiting ticket");
		auto event = DiscordJoin::Parse_Event("{\"evt\":\"ACTIVITY_JOIN\",\"data\":{\"secret\":\"" + code + "\"}}");
		DiscordJoin::JoinMachine joiner;
		joiner.Set_Local(SETUP.Build, SETUP.Rules);
		Check(joiner.On_Join_Event(event.Secret, Now) && Starts == 1, "receiving a Discord invitation cannot start guest login");
		Check(joiner.Accept_Offer(Now) && Starts == 1, "opening the invite still waits for Request to Join");
		Check(Guest.Join(joiner.Take_Private_Invite(Now)) && Starts == 2, "Discord ticket starts only a private request");
		Advance(5000);
		Check(Host.Confirmation().size() == 8 && Host.Confirmation() == Guest.Confirmation(), "confirmation survives retransmission");
		Check(Host.Invite().empty() && !Guest.Accept(), "one request and only the host may accept");
		Check(Players[0].Attempts == 0 && Players[1].Attempts == 0, "no pairing before approval");
		return(Check(Host.Phase() == PrivatePhase::APPROVAL && Guest.Phase() == PrivatePhase::ASKING, "waiting for explicit approval"));
	}

	bool Link(void)
	{
		if (!Request()) return(false);
		Check(Host.Accept() && !Host.Accept(), "approved once");
		Advance(1000);
		Check(Players[0].Selected == Players[1].Id && Players[1].Selected == Players[0].Id, "paired with expected IDs");
		Check(Players[0].Socket.size() == 32 && Players[0].Socket == Players[1].Socket, "fresh shared socket");
		Check(Players[0].Sent == 0 && Players[1].Sent == 0 && !Guest.Send(BytesType{5}), "nothing sent without relay confirmation");
		Players[0].Relayed = Players[1].Relayed = true;
		Players[0].Silent = Players[1].Silent = true;
		Advance(1500);
		Check(Host.Phase() == PrivatePhase::LINKING && Guest.Phase() == PrivatePhase::LINKING, "relay alone does not prove a link");
		Players[0].Silent = Players[1].Silent = false;
		Advance(2000);
		Check(Bus.empty(), "notes stop after encrypted round trips");
		return(Check(Host.Phase() == PrivatePhase::CONNECTED && Guest.Phase() == PrivatePhase::CONNECTED, "connected"));
	}
};


void Test_Data(void)
{
	PairType pair;
	if (!pair.Link()) return;
	auto & host = pair.Host;
	auto & guest = pair.Guest;
	BytesType data(PrivateLinkClass::MAX_DATA, 42);
	Check(!host.Send({}) && !host.Send(BytesType(data.size() + 1)), "packet bounds");
	auto & inbox = pair.Players[1].Queue;
	if (!Check(host.Send(data) && !inbox.empty(), "max packet sent")) return;
	auto packet = inbox.back();
	Check(packet.size() == 1100 && std::search(packet.begin(), packet.end(), data.begin(), data.end()) == packet.end(), "encrypted on relay");
	inbox.back()[0] ^= 128;
	inbox.push_back(packet);
	inbox.push_back(packet);
	BytesType read;
	guest.Tick();
	Check(guest.Receive(read) && read == data && !guest.Receive(read), "drop changed and duplicate datagrams");
	Check(guest.Send(data), "other direction");
	host.Tick();
	Check(host.Receive(read) && read == data, "bidirectional");
	pair.Players[0].Error = RelayError::POLICY;
	pair.Advance(15000);
	Check(host.Phase() == PrivatePhase::FAILED && guest.Phase() == PrivatePhase::FAILED, "policy mismatch stops link and other end times out");
	Check(!host.Host() && !host.Send(data) && !guest.Send(data) && pair.Starts == 2, "no fallback or retry");
}


void Test_Failures(void)
{
	PairType invalid;
	InviteType invite;
	invite.ServerIds = {1};
	invite.HostKey.fill(1);
	invite.Secret.fill(2);
	invite.Build = SETUP.Build;
	invite.Rules = SETUP.Rules;
	auto edited = Format_Invite(invite, InviteKind::EPIC);
	edited.replace(0, 6, "TSJ1P-");
	Check(!Parse_Invite(edited), "a changed prefix cannot turn a private invite into a direct one");
	edited = Format_Invite(invite);
	edited.replace(0, 6, "TSJ1E-");
	Check(!PrivateLinkClass::Valid_Invite(edited, SETUP), "a changed prefix cannot turn a direct invite into a private one");
	Check(!invalid.Guest.Join(Format_Invite(invite)) && invalid.Starts == 0 && invalid.Bus.empty(), "direct invite refused before login");
	invite.CustomServer = "other.example";
	Check(Format_Invite(invite, InviteKind::EPIC).empty(), "private invitations cannot direct players to custom servers");
	invite.CustomServer.clear();
	invite.ServerIds = {255};
	Check(!PrivateLinkClass::Valid_Invite(Format_Invite(invite, InviteKind::EPIC), SETUP), "unknown servers refused");

	PairType missing;
	missing.Players[0].Error = RelayError::UNAVAILABLE;
	Check(!missing.Host.Host() && missing.Bus.empty(), "no helper stops before signalling");
	PairType waiting;
	waiting.Players[0].Id.clear();
	waiting.Host.Host();
	waiting.Now += 66000;
	waiting.Host.Tick();
	Check(waiting.Host.Phase() == PrivatePhase::FAILED && waiting.Bus.empty(), "login timeout");
	PairType expiry;
	if (expiry.Request()) {
		expiry.Now += 91000;
		Check(!expiry.Host.Accept() && expiry.Host.Phase() == PrivatePhase::FAILED && expiry.Players[0].Attempts == 0, "expired approval never pairs");
	}
	PairType lost;
	if (lost.Link()) {
		lost.Players[0].Relayed = false;
		lost.Host.Tick();
		Check(lost.Host.Phase() == PrivatePhase::FAILED, "loss of relayed status closes the link");
	}
}


void Test_Round_Trip(void)
{
	PairType pair;
	Check(pair.Host.Round_Trip() == -1, "no round trip before the link");
	if (!pair.Link()) return;
	pair.Advance(12000);
	// The host ticks first, so its question comes back one step of the simulated clock later.
	Check(pair.Host.Round_Trip() == 50 && pair.Guest.Round_Trip() == 50, "round trip measured on both sides");
	int const sent = pair.Players[0].Sent;
	pair.Advance(10000);
	Check(pair.Players[0].Sent - sent <= 22, "questions slow down after the measurement");
}


void Test_Room(void)
{
	std::string const keys[] = {std::string(128, 'a'), std::string(127, 'b') + "0"};
	for (int lose : {0, 3}) {
		PairType pair;
		Check(!pair.Host.Open_Room(keys[0]), "no room before the link");
		if (!pair.Link()) return;
		for (auto & player : pair.Players) player.Lose = lose;
		pair.Players[0].Port = 5000;
		Check(!pair.Host.Open_Room("ab") && !pair.Host.Open_Room(std::string(128, 'x')) && !pair.Players[0].Bridged, "a room needs a key");
		Check(pair.Host.Open_Room(keys[0]) && !pair.Host.Open_Room(keys[0]), "one room");
		pair.Advance(2000);
		Check(pair.Guest.Room_Key() == keys[0] && pair.Host.Room_Key().empty(), "the guest hears of the room");
		Check(pair.Host.Phase() == PrivatePhase::CONNECTED && !pair.Host.Room_Port(), "the host waits for the guest");
		Check(pair.Guest.Open_Room(keys[1]), "the guest comes along");
		pair.Advance(2000);
		Check(pair.Host.Phase() == PrivatePhase::ROOM && pair.Host.Room_Key() == keys[1] && pair.Host.Room_Port() == 5000, "the host is in the room");
		Check(pair.Guest.Phase() == PrivatePhase::CONNECTED && !pair.Guest.Room_Port(), "not without the guest's port");
		pair.Players[1].Port = 6000;
		pair.Advance(2000);
		Check(pair.Guest.Phase() == PrivatePhase::ROOM && pair.Guest.Room_Port() == 6000, "the guest is in the room");
		int const sent = pair.Players[0].Sent + pair.Players[1].Sent;
		pair.Advance(10000);
		Check(pair.Players[0].Sent + pair.Players[1].Sent == sent, "the link is quiet once both are there");
		pair.Now += 3600000;
		pair.Advance(1000);
		Check(pair.Host.Phase() == PrivatePhase::ROOM && pair.Guest.Phase() == PrivatePhase::ROOM, "a game left in the background keeps its room");
		Check(pair.Host.Hand_Over(77) && pair.Players[0].Match == 77 && pair.Host.Phase() == PrivatePhase::FAILED && !pair.Host.Hand_Over(77), "handed over once");
		pair.Players[1].Error = RelayError::LOST;
		pair.Advance(100);
		Check(pair.Guest.Phase() == PrivatePhase::FAILED && !pair.Guest.Hand_Over(78) && !pair.Players[1].Match, "a lost relay ends the room");
	}
}


void Test_Relays(void)
{
	using namespace RelayCompare;
	Check(Parse_Address("1.2.3.255") == 0x010203FFu, "address read");
	for (char const * bad : {"", "1.2.3", "1.2.3.256", "1.2.3.4.5", "1.2.3.x", "1..2.3", "-1.2.3.4"}) Check(!Parse_Address(bad), "bad address refused");

	std::vector<PingType> const mine{{1, 50, 20}, {2, 50, 5}, {3, 50, 40}, {4, 51, 1}};
	std::vector<PingType> const theirs{{3, 50, 10}, {2, 50, 90}, {1, 50, 25}, {4, 50, 1}};
	auto const bytes = Write_Pings(mine);
	auto const read = Read_Pings(bytes);
	Check(read && read->size() == 4 && read->front() == mine[3] && read->back() == mine[2], "pings survive the link, nearest first");
	for (std::size_t size = 0; size < bytes.size(); size++) Check(!Read_Pings(ViewType(bytes).first(size)), "cut message refused");
	auto longer = bytes;
	longer.push_back(0);
	Check(!Read_Pings(longer), "long message refused");
	Check(Read_Pings(Write_Pings({}))->empty(), "no relay answered");
	auto const full = Write_Pings(std::vector<PingType>(300, PingType{0xFFFFFFFFu, 0xFFFF, 0xFFFF}));
	Check(full.size() <= PrivateLinkClass::MAX_DATA && Read_Pings(full)->size() == LIMIT, "message fits one datagram");

	auto const routes = Rank(mine, theirs);
	Check(routes.size() == 3 && routes[0].Mine.Address == 1 && routes[0].Total() == 45 && routes[1].Total() == 50 && routes[2].Total() == 95,
		"shared relays by what both players see");
	Check(Judge(-1, routes) == VerdictType::UNKNOWN && Judge(40, {}) == VerdictType::UNKNOWN, "nothing to compare");
	Check(Judge(30, routes) == VerdictType::EPIC && Judge(60, routes) == VerdictType::CNCNET
		&& Judge(31, routes) == VerdictType::EVEN && Judge(59, routes) == VerdictType::EVEN, "verdict");
}

}


int main(void)
{
	Test_Data();
	Test_Failures();
	Test_Round_Trip();
	Test_Room();
	Test_Relays();
	std::printf("%d failure(s)\n", Failures);
	return(Failures == 0 ? 0 : 1);
}
